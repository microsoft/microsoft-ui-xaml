import base64
import hashlib
import io
import json
import os
from pathlib import Path
import re
import sys
import tempfile
import unittest
from unittest import mock
import urllib.error
import urllib.parse
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import cli  # noqa: E402
from agentstaging.adogit_store import AdoGitStore, ZERO_ID, auth_header, blob_id, parse_adogit_spec  # noqa: E402
from agentstaging.store import ConflictError, FileStore, copy_store, open_store  # noqa: E402

REF = "refs/heads/state"
BASE = "/org/proj/_apis/git/repositories/repo/"
SPEC = "adogit://dev.azure.com/org/proj/repo/refs/heads/state"


class FakeAzureRepos:
    """In-memory Azure DevOps Git REST API: refs, commits, trees, blobs (single and zip) and pushes."""

    def __init__(self):
        self.blobs, self.trees, self.commits = {}, {}, {}
        self.refs = {"refs/heads/state-old": "f" * 40}  # matches the prefix filter but is not the store's branch
        self.calls = []
        self.before_push = None  # hook: simulate another writer just before a push is applied
        self.push_override = None  # an HTTP status or body to answer pushes with instead of applying them

    def _tree_id(self, entries):
        tree = hashlib.sha1(json.dumps(entries, sort_keys=True).encode()).hexdigest()
        self.trees[tree] = entries
        return tree

    def apply(self, old, changes, comment="other writer"):
        """Apply a push's changes on top of commit `old` (None: a new branch). Returns the new commit or an HTTP code."""
        root = dict(self.trees[self.commits[old]["tree"]]) if old else {}
        for change in changes:
            folder, name = change["item"]["path"].lstrip("/").split("/", 1)
            sub = dict(self.trees[root[folder][1]]) if folder in root else {}
            if (change["changeType"] == "add") == (name in sub):
                return 400  # add of an existing file or edit of a missing one
            data = base64.b64decode(change["newContent"]["content"])
            self.blobs[blob_id(data)] = data
            sub[name] = ["blob", blob_id(data)]
            root[folder] = ["tree", self._tree_id(sub)]
        commit = hashlib.sha1(f"{old}{comment}{len(self.commits)}".encode()).hexdigest()
        self.commits[commit] = {"tree": self._tree_id(root), "parents": [old] if old else []}
        return commit

    def write(self, files):
        """Push {path: value} directly, as another writer would."""
        head = self.refs.get(REF)
        tree = self.trees[self.commits[head]["tree"]] if head else {}
        changes = []
        for path, value in files.items():
            folder, name = path.split("/", 1)
            exists = folder in tree and name in self.trees[tree[folder][1]]
            changes.append({"changeType": "edit" if exists else "add", "item": {"path": "/" + path},
                            "newContent": {"content": base64.b64encode(json.dumps(value).encode()).decode()}})
        self.refs[REF] = self.apply(head, changes)

    def __call__(self, request, timeout=None):
        method = request.get_method()
        parts = urllib.parse.urlsplit(request.full_url)
        query = dict(urllib.parse.parse_qsl(parts.query))
        assert parts.netloc == "dev.azure.com" and parts.path.startswith(BASE), request.full_url
        assert query.get("api-version") == "7.1", request.full_url
        path = parts.path[len(BASE):]
        body = json.loads(request.data) if request.data else None
        self.calls.append((method, path))
        result = self._route(method, path, query, body)
        if isinstance(result, int):
            raise urllib.error.HTTPError(request.full_url, result, "error", {}, io.BytesIO(b'{"message":"TF401028"}'))
        return _Response(result)

    def _route(self, method, path, query, body):
        if method == "GET" and path == "refs":
            prefix = "refs/" + query["filter"]
            return {"value": [{"name": n, "objectId": c} for n, c in sorted(self.refs.items()) if n.startswith(prefix)]}
        if method == "GET" and path.startswith("commits/"):
            commit = self.commits.get(path.split("/")[1])
            return {"commitId": path.split("/")[1], "treeId": commit["tree"]} if commit else 404
        if method == "GET" and path.startswith("trees/"):
            entries = self.trees.get(path.split("/")[1])
            if entries is None:
                return 404
            return {"treeEntries": [{"relativePath": n, "gitObjectType": t, "objectId": o}
                                    for n, (t, o) in sorted(entries.items())]}
        if method == "GET" and path.startswith("blobs/"):
            assert query.get("$format") == "octetstream"
            return self.blobs.get(path.split("/")[1], 404)
        if method == "POST" and path == "blobs":
            buffer = io.BytesIO()
            with zipfile.ZipFile(buffer, "w") as archive:
                for blob in body:
                    archive.writestr(blob, self.blobs[blob])
            return buffer.getvalue()
        if method == "POST" and path == "pushes":
            if self.push_override is not None:
                return self.push_override
            if self.before_push:
                self.before_push()
            (update,), (commit,) = body["refUpdates"], body["commits"]
            current = self.refs.get(update["name"], ZERO_ID)
            if update["oldObjectId"] != current:
                return 409
            new = self.apply(None if current == ZERO_ID else current, commit["changes"], commit["comment"])
            if isinstance(new, int):
                return new
            self.refs[update["name"]] = new
            return {"commits": [{"commitId": new}], "refUpdates": [{"name": update["name"], "newObjectId": new}]}
        raise AssertionError(f"unexpected {method} {path}")


class _Response:
    status = 200

    def __init__(self, body):
        self._raw = body if isinstance(body, bytes) else json.dumps(body).encode()

    def __enter__(self):
        return self

    def __exit__(self, *_):
        return False

    def read(self):
        return self._raw


def _once(action):
    state = {"done": False}

    def hook():
        if not state["done"]:
            state["done"] = True
            action()
    return hook


class AdoGitStoreTests(unittest.TestCase):
    def setUp(self):
        self.ado = FakeAzureRepos()
        self.store = AdoGitStore("org", "proj", "repo", REF, lambda: "token", opener=self.ado, sleep=lambda _: None)

    def count(self, method, prefix):
        return sum(1 for m, p in self.ado.calls if m == method and p.startswith(prefix))

    def test_first_write_creates_the_branch(self):
        self.assertIsNone(self.store.get("state", "pipeline"), "a prefix-matching branch is not the store's")
        etag = self.store.create("state", "pipeline", {"a": 1})
        self.assertIn(REF, self.ado.refs)
        self.assertEqual(self.ado.commits[self.ado.refs[REF]]["parents"], [])
        stored = self.store.get("state", "pipeline")
        self.assertEqual((stored.value, stored.etag), ({"a": 1}, etag))

    def test_create_twice_conflicts(self):
        self.store.create("state", "pipeline", {"a": 1})
        with self.assertRaises(ConflictError):
            self.store.create("state", "pipeline", {"a": 2})

    def test_a_save_needs_a_confirmed_push(self):
        # An unavailable repository (404) or an unconfirmed push must fail the write, never report it saved.
        for answer in (404, {}, {"refUpdates": [{"name": REF, "newObjectId": ZERO_ID}]}):
            self.ado.push_override = answer
            with self.assertRaises(RuntimeError):
                self.store.create("state", "pipeline", {"a": 1})
        self.ado.push_override = None
        self.assertIsNone(self.store.get("state", "pipeline"))

    def test_replace_with_stale_or_missing_etag_conflicts(self):
        self.store.create("state", "k", {"a": 1})
        stale = self.store.get("state", "k").etag
        self.store.replace("state", "k", {"a": 2}, stale)
        with self.assertRaises(ConflictError):
            self.store.replace("state", "k", {"a": 3}, stale)
        with self.assertRaises(ConflictError):
            self.store.replace("state", "missing", {"a": 3}, stale)
        self.assertEqual(self.store.get("state", "k").value, {"a": 2})

    def test_stale_head_on_another_record_retries_without_losing_either_write(self):
        self.store.create("state", "a", {"n": 1})
        self.ado.before_push = _once(lambda: self.ado.write({"state/b.json": {"n": 2}}))
        self.store.replace("state", "a", {"n": 10}, self.store.get("state", "a").etag)
        self.assertEqual(self.count("POST", "pushes"), 3, "create, the rejected push (TF401028), the retry")
        self.assertEqual({k: s.value for k, s in self.store.list("state")}, {"a": {"n": 10}, "b": {"n": 2}})

    def test_stale_head_on_the_same_record_conflicts_and_update_retries(self):
        self.store.create("state", "counter", {"n": 0})
        self.ado.before_push = _once(lambda: self.ado.write({"state/counter.json": {"n": 5}}))
        with self.assertRaises(ConflictError):
            self.store.replace("state", "counter", {"n": 1}, self.store.get("state", "counter").etag)
        self.ado.before_push = _once(lambda: self.ado.write({"state/counter.json": {"n": 7}}))
        self.assertEqual(self.store.update("state", "counter", lambda v: dict(v, n=v["n"] + 1)), {"n": 8})
        self.assertEqual(self.store.get("state", "counter").value, {"n": 8})

    def test_concurrent_branch_creation_retries_on_top_of_the_winner(self):
        self.ado.before_push = _once(lambda: self.ado.write({"lkg/x.json": {"x": 1}}))
        self.store.create("state", "pipeline", {"a": 1})
        self.assertEqual(self.store.tables(), ["lkg", "state"])
        self.assertEqual(self.store.get("lkg", "x").value, {"x": 1})

    def test_branch_that_keeps_moving_raises_conflict(self):
        self.store.create("state", "a", {"n": 1})
        self.ado.before_push = lambda: self.ado.write({"other/b.json": {}})
        with self.assertRaises(ConflictError):
            self.store.create("state", "b", {"n": 1})

    def test_list_append_and_keys_with_slashes(self):
        k1 = self.store.append("audit", {"i": 1}, "2026-12-11T10:00:00Z")
        k2 = self.store.append("audit", {"i": 2}, "2026-12-11T10:00:01Z")
        self.store.create("lkg", "staging-lkg/20261211-0900", {"x": 1})
        self.store.create("lkg", "staging-lkg/20261211-0800", {"x": 2})
        self.store.create("lkg", "other", {"x": 3})
        self.assertEqual([k for k, _ in self.store.list("audit")], [k1, k2])
        self.assertEqual([k for k, _ in self.store.list("lkg", "staging-lkg/")],
                         ["staging-lkg/20261211-0800", "staging-lkg/20261211-0900"])
        self.assertEqual(self.store.get("lkg", "staging-lkg/20261211-0900").value, {"x": 1})

    def test_list_downloads_uncached_blobs_in_one_zip(self):
        self.ado.write({f"lkg/{i}.json": {"i": i} for i in range(5)})
        self.assertEqual([s.value["i"] for _, s in self.store.list("lkg")], list(range(5)))
        self.assertEqual(self.count("POST", "blobs"), 1)
        self.assertEqual(self.count("GET", "blobs/"), 0)

    def test_reads_are_cached_by_object_id(self):
        self.ado.write({"state/pipeline.json": {"a": 1}})
        self.store.get("state", "pipeline")
        before = len(self.ado.calls)
        stored = self.store.get("state", "pipeline")
        self.assertEqual(len(self.ado.calls) - before, 1, "only the ref is re-read")
        stored.value["a"] = 99
        self.assertEqual(self.store.get("state", "pipeline").value, {"a": 1}, "callers can't change the cache")

    def test_put_many_is_one_push(self):
        self.store.put_many([("a", "1", {"x": 1}, None), ("b", "2", {"x": 2}, None)])
        self.assertEqual(self.count("POST", "pushes"), 1)
        self.assertEqual(self.store.tables(), ["a", "b"])


class SpecTests(unittest.TestCase):
    def test_parse(self):
        self.assertEqual(parse_adogit_spec("//dev.azure.com/org/My%20Project/repo/refs/heads/state"),
                         ("dev.azure.com", "org", "My Project", "repo", "refs/heads/state"))

    def test_rejects_non_branch_refs_and_short_specs(self):
        for rest in ("//dev.azure.com/org/proj/repo/refs/tags/x", "//dev.azure.com/org/proj/repo/refs/heads",
                     "//dev.azure.com/org/proj/repo", "//dev.azure.com/org/proj/repo/state"):
            with self.assertRaises(ValueError, msg=rest):
                parse_adogit_spec(rest)

    def test_open_store_needs_a_token(self):
        with self.assertRaises(ValueError):
            open_store(SPEC)
        self.assertIsInstance(open_store(SPEC, token_provider=lambda: "t"), AdoGitStore)

    def test_auth_header(self):
        self.assertEqual(auth_header("a.b.c"), "Bearer a.b.c")
        self.assertEqual(auth_header("pat"), "Basic " + base64.b64encode(b":pat").decode())

    def test_cli_token_prefers_the_job_token_and_ignores_unexpanded_macros(self):
        env = {"SYSTEM_ACCESSTOKEN": "job-token", "ADO_TOKEN": "", "AGENT_STAGING_STORE_TOKEN": "$(AGENT_STAGING_STORE_TOKEN)"}
        with mock.patch.dict(os.environ, env):
            self.assertEqual(cli._open_store(SPEC).token_provider(), "job-token")
        with mock.patch.dict(os.environ, {"SYSTEM_ACCESSTOKEN": "", "ADO_TOKEN": "", "AGENT_STAGING_STORE_TOKEN": "local"}):
            self.assertEqual(cli._open_store(SPEC).token_provider(), "local")
        with mock.patch.dict(os.environ, {"SYSTEM_ACCESSTOKEN": "", "ADO_TOKEN": "",
                                          "AGENT_STAGING_STORE_TOKEN": "$(AGENT_STAGING_STORE_TOKEN)"}):
            with self.assertRaises(ValueError):
                cli._open_store(SPEC)


class StoreCopyTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.source = FileStore(Path(self.tmp.name, "src"))
        self.source.create("state", "pipeline", {"frozen": False})
        self.source.create("lkg", "staging-lkg/1", {"sha": "a"})
        self.source.create("merges", "2026-12-11-1", {"pr": 1})  # not in TABLES: found by tables()

    def test_copy_to_adogit_is_idempotent_and_batched(self):
        ado = FakeAzureRepos()
        dest = AdoGitStore("org", "proj", "repo", REF, lambda: "t", opener=ado, sleep=lambda _: None)
        self.assertEqual(copy_store(self.source, dest), {"created": 3, "replaced": 0, "unchanged": 0})
        self.assertEqual(len(ado.commits), 1, "one push for the batch")
        self.assertEqual(copy_store(self.source, dest), {"created": 0, "replaced": 0, "unchanged": 3})
        self.assertEqual(len(ado.commits), 1, "a rerun writes nothing")
        self.source.update("state", "pipeline", lambda v: dict(v, frozen=True))
        self.assertEqual(copy_store(self.source, dest)["replaced"], 1)
        self.assertEqual(dest.get("state", "pipeline").value, {"frozen": True})
        self.assertEqual(dest.get("merges", "2026-12-11-1").value, {"pr": 1})

    def test_cli_store_copy_and_dry_run(self):
        dest_dir = Path(self.tmp.name, "dst")
        argv = ["store-copy", "--from", f"file:{self.source.root}", "--to", f"file:{dest_dir}"]
        with mock.patch("sys.stdout", new_callable=io.StringIO) as out:
            self.assertEqual(cli.main(argv + ["--dry-run"]), 0)
        self.assertIn("would copy 3 new", out.getvalue())
        self.assertFalse(dest_dir.exists())
        with mock.patch("sys.stdout", new_callable=io.StringIO):
            self.assertEqual(cli.main(argv), 0)
        self.assertEqual(FileStore(dest_dir).get("lkg", "staging-lkg/1").value, {"sha": "a"})


class PipelineTemplateTests(unittest.TestCase):
    """The store variable alone switches backends: the Azure token step does nothing for an adogit store."""

    def setUp(self):
        root = Path(__file__).resolve().parents[2]
        self.text = (root / "Templates" / "WinUI-Staging-AgentStagingCli-Steps.yml").read_text(encoding="utf-8")

    def test_azure_token_step_skips_adogit_stores(self):
        match = re.search(r"displayName: 'Get state store token'\n(.*?)(?=\n- |\Z)", self.text, re.S)
        step = match.group(1)
        self.assertIn("not(startsWith(variables['AgentStagingStore'], 'adogit:'))", step)
        self.assertIn("StartsWith('azuretable:')", step)
        self.assertLess(step.index("exit 0"), step.index("az account get-access-token"))

    def test_scripts_get_the_job_token(self):
        self.assertIn("SYSTEM_ACCESSTOKEN: $(System.AccessToken)", self.text)

    def test_no_package_install(self):
        self.assertNotIn("pip install", self.text)


if __name__ == "__main__":
    unittest.main()
