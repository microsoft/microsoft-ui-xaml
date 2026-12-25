from pathlib import Path
import json
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import cli, config, miniyaml  # noqa: E402

try:
    import yaml
except ImportError:  # pragma: no cover
    yaml = None


class MiniYamlTests(unittest.TestCase):
    @unittest.skipIf(yaml is None, "PyYAML not installed")
    def test_matches_pyyaml_on_area_owners(self):
        text = (config.REPO_ROOT / config.AREA_OWNERS_PATH).read_text(encoding="utf-8")
        self.assertEqual(miniyaml.safe_load(text), yaml.safe_load(text))

    def test_subset(self):
        text = """
# header
areas:
  - id: P1   # trailing comment
    name: 'Core: parser # not a comment'
    reviewers: [alice, "bob"]
    tier: 2
    paths:
      - a/**
      - b/*.h
  - id: P2
    reviewers: []
other: true
"""
        self.assertEqual(miniyaml.safe_load(text), {
            "areas": [{"id": "P1", "name": "Core: parser # not a comment", "reviewers": ["alice", "bob"], "tier": 2,
                       "paths": ["a/**", "b/*.h"]},
                      {"id": "P2", "reviewers": []}],
            "other": True})

    def test_unsupported_syntax_is_an_error(self):
        for text in ("a: &anchor 1\n", "a: |\n  text\n", "a: {b: 1}\n", "a:\n\t- x\n"):
            with self.assertRaises(ValueError, msg=text):
                miniyaml.safe_load(text)


class JsonBomTests(unittest.TestCase):
    def test_read_json_accepts_bom(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp, "plan.json")
            path.write_bytes(b"\xef\xbb\xbf" + json.dumps({"run": True}).encode("utf-8"))
            self.assertEqual(cli._read_json(path), {"run": True})


if __name__ == "__main__":
    unittest.main()
