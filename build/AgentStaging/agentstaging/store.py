"""Durable state with compare-and-set writes (spec §6b).

Two backends share one interface:
- FileStore: a directory of JSON files (tests, sandbox, local dry runs).
- AzureTableStore: Azure Table Storage over REST with an Entra bearer token (production until the adogit
  migration; removed in phase 2).
- AdoGitStore (adogit_store.py): JSON files on a branch of a private Azure Repos Git repository, over the
  Azure DevOps Git REST API.

Tables used: state (singletons), incidents, lkg, audit, promotions, locks.
"""

import hashlib
import json
import os
from pathlib import Path
import time
import urllib.error
import urllib.parse
import urllib.request
import uuid


class ConflictError(Exception):
    """The record changed since it was read (or already exists on create)."""


class Stored:
    __slots__ = ("value", "etag")

    def __init__(self, value, etag):
        self.value = value
        self.etag = etag


class Store:
    def get(self, table: str, key: str):
        """Return Stored or None."""
        raise NotImplementedError

    def create(self, table: str, key: str, value: dict) -> str:
        """Create; raise ConflictError if the key exists. Returns the etag."""
        raise NotImplementedError

    def replace(self, table: str, key: str, value: dict, etag: str) -> str:
        """Replace only if the stored etag matches; raise ConflictError otherwise."""
        raise NotImplementedError

    def list(self, table: str, prefix: str = ""):
        """Return [(key, Stored)] sorted by key."""
        raise NotImplementedError

    def tables(self):
        """Names of the tables that hold records (at least the known ones for backends that can't enumerate)."""
        return list(TABLES)

    def append(self, table: str, value: dict, at: str) -> str:
        """Append-only insert with a sortable unique key. Returns the key."""
        key = f"{at}-{time.time_ns():020d}-{uuid.uuid4().hex[:8]}"
        self.create(table, key, value)
        return key

    def update(self, table: str, key: str, mutate, default=None, retries: int = 5):
        """Read-modify-write with CAS retries. `mutate(dict) -> dict`. Returns the new value."""
        for _ in range(retries):
            current = self.get(table, key)
            if current is None:
                if default is None:
                    raise KeyError(f"{table}/{key}")
                value = mutate(json.loads(json.dumps(default)))
                try:
                    self.create(table, key, value)
                    return value
                except ConflictError:
                    continue
            value = mutate(json.loads(json.dumps(current.value)))
            try:
                self.replace(table, key, value, current.etag)
                return value
            except ConflictError:
                continue
        raise ConflictError(f"{table}/{key}: too many concurrent updates")


def _etag(value) -> str:
    return hashlib.sha256(json.dumps(value, sort_keys=True).encode()).hexdigest()[:16]


def _safe(key: str) -> str:
    return urllib.parse.quote(key, safe="")


class FileStore(Store):
    def __init__(self, root):
        self.root = Path(root)

    def _path(self, table, key):
        return self.root / table / (_safe(key) + ".json")

    def _locked(self, path):
        lock = path.with_suffix(".lock")
        lock.parent.mkdir(parents=True, exist_ok=True)
        for _ in range(200):
            try:
                return os.open(lock, os.O_CREAT | os.O_EXCL | os.O_WRONLY), lock
            except (FileExistsError, PermissionError):  # Windows: lock pending delete
                time.sleep(0.01)
        raise ConflictError(f"lock timeout on {path}")

    def get(self, table, key):
        path = self._path(table, key)
        for _ in range(200):
            if not path.exists():
                return None
            try:
                value = json.loads(path.read_text(encoding="utf-8"))
                return Stored(value, _etag(value))
            except (PermissionError, json.JSONDecodeError):  # concurrent os.replace on Windows
                time.sleep(0.01)
        raise ConflictError(f"{table}/{key}: unreadable")

    def _write(self, table, key, value, expect):
        path = self._path(table, key)
        handle, lock = self._locked(path)
        try:
            exists = path.exists()
            if expect is None and exists:
                raise ConflictError(f"{table}/{key} exists")
            if expect is not None:
                if not exists:
                    raise ConflictError(f"{table}/{key} missing")
                if _etag(json.loads(path.read_text(encoding="utf-8"))) != expect:
                    raise ConflictError(f"{table}/{key} changed")
            tmp = path.with_suffix(".tmp")
            tmp.write_text(json.dumps(value, indent=2, sort_keys=True), encoding="utf-8")
            for attempt in range(200):
                try:
                    os.replace(tmp, path)
                    break
                except PermissionError:  # a reader holds the file open on Windows
                    if attempt == 199:
                        raise
                    time.sleep(0.01)
            return _etag(value)
        finally:
            os.close(handle)
            os.unlink(lock)

    def create(self, table, key, value):
        return self._write(table, key, value, None)

    def replace(self, table, key, value, etag):
        return self._write(table, key, value, etag)

    def tables(self):
        return sorted(p.name for p in self.root.iterdir() if p.is_dir()) if self.root.exists() else []

    def list(self, table, prefix=""):
        folder = self.root / table
        if not folder.exists():
            return []
        out = []
        for path in sorted(folder.glob("*.json")):
            key = urllib.parse.unquote(path.stem)
            if key.startswith(prefix):
                value = json.loads(path.read_text(encoding="utf-8"))
                out.append((key, Stored(value, _etag(value))))
        return out


_KEY_ESCAPES = (("~", "~~"), ("/", "~s"), ("\\", "~b"), ("#", "~h"), ("?", "~q"), ("\t", "~t"), ("\n", "~n"))


def encode_table_key(key: str) -> str:
    """Azure Table forbids / \\ # ? and control characters in keys; escape them reversibly with '~'."""
    out = []
    for ch in key:
        out.append(next((enc for raw, enc in _KEY_ESCAPES if raw == ch), ch))
    return "".join(out)


def decode_table_key(key: str) -> str:
    out, i = [], 0
    while i < len(key):
        if key[i] == "~" and i + 1 < len(key):
            pair = key[i:i + 2]
            out.append(next((raw for raw, enc in _KEY_ESCAPES if enc == pair), pair))
            i += 2
        else:
            out.append(key[i])
            i += 1
    return "".join(out)


class AzureTableStore(Store):
    """Azure Table Storage. Each entity: PartitionKey=table, RowKey=key, Data=<json>.

    A string property holds at most 64 KiB, so longer JSON continues in Data1, Data2, ... (entity limit 1 MiB).
    All logical tables share one physical table (`physical_table`) so a single role
    assignment (Storage Table Data Contributor) is enough.
    """

    API_VERSION = "2020-12-06"
    CHUNK_CHARS = 30000
    MAX_ENTITY_BYTES = 1024 * 1024

    def __init__(self, account: str, physical_table: str, token_provider):
        self.base = f"https://{account}.table.core.windows.net"
        self.table = physical_table
        self.token_provider = token_provider

    def _request(self, method, url, body=None, headers=None):
        all_headers = {
            "Authorization": f"Bearer {self.token_provider()}",
            "x-ms-version": self.API_VERSION,
            "Accept": "application/json;odata=nometadata",
            "Content-Type": "application/json",
            "x-ms-date": time.strftime("%a, %d %b %Y %H:%M:%S GMT", time.gmtime()),
        }
        all_headers.update(headers or {})
        data = json.dumps(body).encode() if body is not None else None
        request = urllib.request.Request(url, data=data, method=method, headers=all_headers)
        try:
            with urllib.request.urlopen(request, timeout=30) as response:
                text = response.read().decode() or "{}"
                return response.status, json.loads(text), response.headers
        except urllib.error.HTTPError as error:
            if error.code in (409, 412):
                raise ConflictError(f"{method} {url}: HTTP {error.code}") from error
            if error.code == 404:
                return 404, None, {}
            detail = error.read().decode("utf-8", "replace")[:500] if error.fp else ""
            raise RuntimeError(f"{method} {url}: HTTP {error.code} {detail}") from error

    def _entity(self, table, key, value):
        data = json.dumps(value, sort_keys=True)
        chunks = [data[i:i + self.CHUNK_CHARS] for i in range(0, len(data), self.CHUNK_CHARS)] or [""]
        entity = {"PartitionKey": encode_table_key(table), "RowKey": encode_table_key(key), "Data": chunks[0]}
        entity.update({f"Data{i}": chunk for i, chunk in enumerate(chunks[1:], 1)})
        size = self._entity_bytes(entity)
        if size > self.MAX_ENTITY_BYTES:
            raise ValueError(f"{table}/{key}: {size} bytes exceed the {self.MAX_ENTITY_BYTES}-byte table entity limit")
        return entity

    @staticmethod
    def _entity_bytes(entity):
        """Stored size per the Table service data model: UTF-16 keys and strings plus fixed per-property overhead."""
        size = 4 + (len(entity["PartitionKey"]) * 2 + 2) + (len(entity["RowKey"]) * 2 + 2)
        for name, value in entity.items():
            if name not in ("PartitionKey", "RowKey"):
                size += 8 + len(name) * 2 + 2 + 4 + len(value.encode("utf-16-le"))
        return size

    @staticmethod
    def _value(entity):
        parts, i = [entity["Data"]], 1
        while f"Data{i}" in entity:
            parts.append(entity[f"Data{i}"])
            i += 1
        return json.loads("".join(parts))

    def _entity_url(self, table, key):
        pk = encode_table_key(table).replace("'", "''")
        rk = encode_table_key(key).replace("'", "''")
        return f"{self.base}/{self.table}(PartitionKey='{_safe(pk)}',RowKey='{_safe(rk)}')"

    def get(self, table, key):
        status, body, headers = self._request("GET", self._entity_url(table, key))
        if status == 404 or body is None:
            return None
        return Stored(self._value(body), headers.get("ETag", "") or body.get("odata.etag", ""))

    def create(self, table, key, value):
        entity = self._entity(table, key, value)
        _, _, headers = self._request("POST", f"{self.base}/{self.table}", entity, {"Prefer": "return-no-content"})
        return headers.get("ETag", "")

    def replace(self, table, key, value, etag):
        entity = self._entity(table, key, value)
        _, _, headers = self._request("PUT", self._entity_url(table, key), entity, {"If-Match": etag})
        return headers.get("ETag", "")

    def _query(self, base_url):
        url = base_url
        while url:
            _, body, headers = self._request("GET", url)
            yield from (body or {}).get("value", [])
            next_pk = headers.get("x-ms-continuation-NextPartitionKey")
            next_rk = headers.get("x-ms-continuation-NextRowKey") or ""
            url = (f"{base_url}&NextPartitionKey={urllib.parse.quote(next_pk)}"
                   f"&NextRowKey={urllib.parse.quote(next_rk)}") if next_pk else None

    def list(self, table, prefix=""):
        quoted_table = encode_table_key(table).replace("'", "''")
        flt = f"PartitionKey eq '{quoted_table}'"
        if prefix:
            quoted = encode_table_key(prefix).replace("'", "''")
            flt += f" and RowKey ge '{quoted}' and RowKey lt '{quoted}\uffff'"
        out = [(decode_table_key(entity["RowKey"]), Stored(self._value(entity), entity.get("odata.etag", "")))
               for entity in self._query(f"{self.base}/{self.table}()?$filter={urllib.parse.quote(flt)}")]
        return sorted(out, key=lambda item: item[0])

    def tables(self):
        """Scans every entity's PartitionKey: for the one-off store-copy, not the pipelines."""
        return sorted({decode_table_key(entity["PartitionKey"])
                       for entity in self._query(f"{self.base}/{self.table}()?$select=PartitionKey")})


TABLES = ("state", "incidents", "lkg", "runs", "promotions", "requests", "audit", "adotasks", "probes", "escapes",
          "locks")


def snapshot(store: Store, root, tables=TABLES) -> "FileStore":
    """Copy the store into a scratch FileStore so dry runs never write real state."""
    scratch = FileStore(root)
    for table in tables:
        for key, stored in store.list(table):
            scratch.create(table, key, stored.value)
    return scratch


def copy_store(source: Store, dest: Store, tables=None, dry_run=False, batch=200) -> dict:
    """Copy every record from source to dest; records already equal are left alone, so reruns are no-ops.

    A record that differs is replaced with compare-and-set on dest's etag. Returns counts per outcome.
    """
    counts = {"created": 0, "replaced": 0, "unchanged": 0}
    writes = []
    for table in tables or sorted(set(TABLES) | set(source.tables())):
        existing = dict(dest.list(table))
        for key, stored in source.list(table):
            current = existing.get(key)
            if current is not None and current.value == stored.value:
                counts["unchanged"] += 1
                continue
            counts["replaced" if current else "created"] += 1
            writes.append((table, key, stored.value, current.etag if current else None))
    if dry_run:
        return counts
    put_many = getattr(dest, "put_many", None)
    for start in range(0, len(writes), batch):
        chunk = writes[start:start + batch]
        if put_many:
            put_many(chunk, f"store-copy: {len(chunk)} records")
            continue
        for table, key, value, etag in chunk:
            if etag is None:
                dest.create(table, key, value)
            else:
                dest.replace(table, key, value, etag)
    return counts


def open_store(spec: str, token_provider=None) -> Store:
    """`file:<dir>`, `adogit://<host>/<organization>/<project>/<repository>/refs/heads/<branch>` or
    `azuretable:<account>/<table>`."""
    kind, _, rest = spec.partition(":")
    if kind == "file":
        return FileStore(rest)
    if kind == "adogit":
        from .adogit_store import AdoGitStore, parse_adogit_spec

        host, org, project, repo, ref = parse_adogit_spec(rest)
        if token_provider is None:
            raise ValueError("adogit store needs an Azure DevOps token provider")
        return AdoGitStore(org, project, repo, ref, token_provider, host=host)
    if kind == "azuretable":
        account, _, table = rest.partition("/")
        if token_provider is None:
            raise ValueError("azuretable store needs a token provider")
        return AzureTableStore(account, table or "agentstaging", token_provider)
    raise ValueError(f"unknown store spec {spec!r}")
