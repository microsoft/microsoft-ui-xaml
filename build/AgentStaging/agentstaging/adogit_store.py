"""State store on a branch of a private Azure Repos Git repository (spec §6b), over the Azure DevOps Git REST API.

Spec: `adogit://dev.azure.com/<organization>/<project>/<repository>/refs/heads/<branch>` (URL-encode spaces as %20).
The values come from variable `AgentStagingStore`; nothing here names a real repository. The branch tip's tree holds
`<table>/<quoted key>.json`.

Concurrency: a record's etag is its blob object id. Every write is one push whose refUpdate carries the head it read
as oldObjectId, so Azure DevOps applies it only if the branch has not moved (native compare-and-set; a stale head
fails with HTTP 409, TF401028). The store then re-reads the head and checks the record's object id again: an unchanged
record is retried on the new head (writers to different records never conflict), a changed one raises ConflictError
(Store.update re-reads and retries). The first write creates the branch (oldObjectId all zeros).

Calls: a read is 1 GET of the ref, plus the commit, root tree, table tree and blob, each cached by object id for the
life of the process. list() downloads uncached blobs in one zip per 100. A write is 1 push.

Recovery and retention: every earlier state is a commit on the branch (docs/agent-staging/runbooks.md).
"""

import base64
import hashlib
import io
import json
import random
import time
import urllib.error
import urllib.parse
import urllib.request
import zipfile

from .store import ConflictError, Store, Stored, _safe

API_VERSION = "7.1"
ZERO_ID = "0" * 40
BLOB_BATCH = 100
REF_RETRIES = 20
HTTP_RETRIES = 3


class _Rejected(Exception):
    """HTTP 409 from a push: the branch moved since it was read (TF401028), or it already exists."""


def blob_id(data: bytes) -> str:
    """The Git object id of a blob with this content (what Azure Repos stores for it)."""
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()


def encode_record(value) -> bytes:
    return (json.dumps(value, indent=2, sort_keys=True) + "\n").encode("utf-8")


def parse_adogit_spec(rest: str):
    """`//<host>/<organization>/<project>/<repository>/refs/heads/<branch>` -> (host, org, project, repo, ref)."""
    parts = rest.lstrip("/").split("/", 4)
    if len(parts) < 5 or not all(parts[:4]):
        raise ValueError("adogit store spec must be adogit://<host>/<organization>/<project>/<repository>/refs/heads/"
                         f"<branch>, got {rest!r}")
    host, org, project, repo, ref = (urllib.parse.unquote(p) for p in parts)
    segments = ref.split("/")
    if segments[:2] != ["refs", "heads"] or len(segments) < 3 or not all(segments):
        raise ValueError(f"adogit store ref must be refs/heads/<branch>, got {ref!r}")
    return host, org, project, repo, ref


def auth_header(token: str) -> str:
    """Bearer for Entra tokens and System.AccessToken (JWTs); Basic for a personal access token."""
    if token.count(".") == 2:
        return f"Bearer {token}"
    return "Basic " + base64.b64encode(f":{token}".encode()).decode()


class AdoGitStore(Store):
    def __init__(self, org, project, repo, ref, token_provider, host="dev.azure.com", opener=None, sleep=time.sleep):
        q = lambda s: urllib.parse.quote(s, safe="")  # noqa: E731
        self.ref = ref
        self.base = f"https://{host}/{q(org)}/{q(project)}/_apis/git/repositories/{q(repo)}"
        self.token_provider = token_provider
        self.opener = opener or urllib.request.urlopen
        self.sleep = sleep
        self._commit_trees = {}
        self._trees = {}
        self._blobs = {}

    # ------------------------------------------------------------ HTTP

    def _url(self, path, **query):
        query["api-version"] = API_VERSION
        return f"{self.base}/{path}?{urllib.parse.urlencode(query)}"

    def _request(self, method, url, body=None, accept="application/json", raw=False):
        """Decoded JSON (raw bytes with raw=True), or None for a GET that answers 404. 409 raises _Rejected; 429/5xx
        and network errors retry. Azure DevOps answers a bad credential with 203 and a sign-in page, which is an error
        here."""
        headers = {"Authorization": auth_header(self.token_provider() or ""), "Accept": accept,
                   "User-Agent": "winui-agent-staging"}
        data = None
        if body is not None:
            data = json.dumps(body).encode("utf-8")
            headers["Content-Type"] = "application/json"
        for attempt in range(HTTP_RETRIES + 1):
            request = urllib.request.Request(url, data=data, method=method, headers=headers)
            try:
                with self.opener(request, timeout=60) as response:
                    if response.status == 203:
                        raise RuntimeError(f"{method} {url}: HTTP 203 (credential rejected)")
                    payload = response.read()
                if raw:
                    return payload
                return json.loads(payload) if payload else None
            except urllib.error.HTTPError as error:
                detail = error.read().decode("utf-8", "replace")[:300] if error.fp else ""
                error.close()
                if error.code == 404 and method == "GET":
                    return None  # a missing ref, commit, tree or blob; never a write
                if error.code == 409:
                    raise _Rejected(f"HTTP 409 {detail}") from None
                if (error.code == 429 or error.code >= 500) and attempt < HTTP_RETRIES:
                    self.sleep(2 ** attempt)
                    continue
                raise RuntimeError(f"{method} {url}: HTTP {error.code} {detail}") from None
            except urllib.error.URLError as error:
                if attempt < HTTP_RETRIES:
                    self.sleep(2 ** attempt)
                    continue
                raise RuntimeError(f"{method} {url}: {error.reason}") from None

    # ------------------------------------------------------------ reads

    def _head(self):
        body = self._request("GET", self._url("refs", filter=self.ref[len("refs/"):])) or {}
        # The filter is a prefix match: refs/heads/state also matches refs/heads/state-old.
        return next((r["objectId"] for r in body.get("value", []) if r.get("name") == self.ref), None)

    def _root(self, commit):
        if commit not in self._commit_trees:
            body = self._request("GET", self._url(f"commits/{commit}"))
            if not body:
                raise RuntimeError(f"{self.ref}: commit {commit} not found")
            self._commit_trees[commit] = body["treeId"]
        return self._commit_trees[commit]

    def _tree(self, tree):
        if tree not in self._trees:
            body = self._request("GET", self._url(f"trees/{tree}"))
            if not body:
                raise RuntimeError(f"{self.ref}: tree {tree} not found")
            self._trees[tree] = {e["relativePath"]: (e["gitObjectType"], e["objectId"])
                                 for e in body.get("treeEntries", [])}
        return self._trees[tree]

    def _entries(self, commit, table):
        """{key: blob id} for one table at `commit`."""
        if commit is None:
            return {}
        kind, tree = self._tree(self._root(commit)).get(table, ("", ""))
        if kind != "tree":
            return {}
        return {urllib.parse.unquote(name[:-len(".json")]): blob
                for name, (entry_kind, blob) in self._tree(tree).items()
                if entry_kind == "blob" and name.endswith(".json")}

    def _blob(self, blob):
        if blob not in self._blobs:
            data = self._request("GET", self._url(f"blobs/{blob}", **{"$format": "octetstream"}),
                                 accept="application/octet-stream", raw=True)
            if data is None:
                raise RuntimeError(f"{self.ref}: blob {blob} not found")
            self._blobs[blob] = data
        # Parse on every read so a caller that mutates a value never changes the cache.
        return json.loads(self._blobs[blob])

    def _prefetch(self, blobs):
        """Download uncached blobs as zips of up to 100; anything missing falls back to one GET per blob."""
        missing = sorted({b for b in blobs if b not in self._blobs})
        for start in range(0, len(missing), BLOB_BATCH):
            batch = missing[start:start + BLOB_BATCH]
            try:
                data = self._request("POST", self._url("blobs"), batch, accept="application/zip", raw=True)
                with zipfile.ZipFile(io.BytesIO(data or b"")) as archive:
                    for name in archive.namelist():
                        if name in batch:
                            self._blobs[name] = archive.read(name)
            except (RuntimeError, _Rejected, zipfile.BadZipFile):
                pass

    def get(self, table, key):
        blob = self._entries(self._head(), table).get(key)
        return Stored(self._blob(blob), blob) if blob else None

    def list(self, table, prefix=""):
        entries = sorted((k, b) for k, b in self._entries(self._head(), table).items() if k.startswith(prefix))
        self._prefetch(b for _, b in entries)
        return [(key, Stored(self._blob(blob), blob)) for key, blob in entries]

    def tables(self):
        head = self._head()
        if head is None:
            return []
        return sorted(name for name, (kind, _) in self._tree(self._root(head)).items() if kind == "tree")

    # ------------------------------------------------------------ writes

    def _push(self, writes, message):
        """Write [(table, key, value, expect)] in one push. expect: None (must not exist) or an etag (must match).
        Returns the new etags in order."""
        encoded = [(table, key, f"/{table}/{_safe(key)}.json", encode_record(value)) for table, key, value, _ in writes]
        etags = [blob_id(data) for *_, data in encoded]
        for attempt in range(REF_RETRIES):
            head = self._head()
            changes = []
            for (table, key, path, data), (_, _, _, expect) in zip(encoded, writes):
                current = self._entries(head, table).get(key)
                if expect is None and current is not None:
                    raise ConflictError(f"{table}/{key} exists")
                if expect is not None and current != expect:
                    raise ConflictError(f"{table}/{key} {'missing' if current is None else 'changed'}")
                changes.append({"changeType": "add" if current is None else "edit", "item": {"path": path},
                                "newContent": {"content": base64.b64encode(data).decode(),
                                               "contentType": "base64encoded"}})
            body = {"refUpdates": [{"name": self.ref, "oldObjectId": head or ZERO_ID}],
                    "commits": [{"comment": message, "changes": changes}]}
            try:
                result = self._request("POST", self._url("pushes"), body)
            except _Rejected:
                # Another writer moved (or created) the branch; re-read it and re-check the etags.
                self.sleep(random.uniform(0, min(2.0, 0.1 * 2 ** attempt)))
                continue
            # A save is reported only once Azure DevOps confirms the branch moved to the new commit.
            updates = (result or {}).get("refUpdates") or []
            if not any(u.get("name") == self.ref and u.get("newObjectId") not in (None, "", ZERO_ID) for u in updates):
                raise RuntimeError(f"{self.ref}: push was not confirmed ({str(result)[:200]})")
            for (*_, data), etag in zip(encoded, etags):
                self._blobs.setdefault(etag, data)
            return etags
        raise ConflictError(f"{self.ref}: the branch kept moving ({REF_RETRIES} attempts)")

    def create(self, table, key, value):
        return self._push([(table, key, value, None)], f"create {table}/{key}")[0]

    def replace(self, table, key, value, etag):
        return self._push([(table, key, value, etag)], f"replace {table}/{key}")[0]

    def put_many(self, writes, message="store-copy"):
        """Write [(table, key, value, expect)] atomically in one push (expect as for create/replace)."""
        return self._push(list(writes), message) if writes else []
