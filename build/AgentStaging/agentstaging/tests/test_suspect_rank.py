from pathlib import Path
import json
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import cli  # noqa: E402
from agentstaging.suspect_rank import RankError, rank  # noqa: E402


def pr(number, files, **extra):
    return {"pr": number, "sha": f"s{number}", "files": files, **extra}


class RankTests(unittest.TestCase):
    def test_build_error_in_changed_file_ranks_first(self):
        data = {"prs": [pr(1, ["dxaml/xcp/core/Foo.cpp"]), pr(2, ["controls/dev/Bar/Bar.cpp"])],
                "build_errors": [{"file": "D:\\a\\s\\controls\\dev\\Bar\\Bar.cpp".replace("\\", "/"), "line": 7}]}
        result = rank(data)
        self.assertEqual([r["pr"] for r in result["ranked"]], [2, 1])
        self.assertEqual(result["ranked"][0]["score"], 100)
        self.assertIn("Bar.cpp:7", result["ranked"][0]["reasons"][0])

    def test_declared_test_and_stack_symbol_signals(self):
        data = {"prs": [pr(1, ["dxaml/xcp/core/UIElement.cpp"]), pr(2, ["x/Other.cpp"], tests=["NavTests::Basic"])],
                "failures": [{"test": "NavTests::Basic::Go", "stack": ["CUIElement::Measure+0x10"]}]}
        by_pr = {r["pr"]: r for r in rank(data)["ranked"]}
        self.assertEqual(by_pr[2]["score"], 60)
        self.assertEqual(by_pr[1]["score"], 30)

    def test_zero_score_prs_kept_later_merge_first(self):
        result = rank({"prs": [pr(1, ["a/x.cpp"]), pr(2, ["b/y.cpp"])]})
        self.assertEqual([r["pr"] for r in result["ranked"]], [2, 1])
        self.assertEqual(result["status"], "ranked")
        self.assertEqual(rank({"prs": []})["status"], "no-suspects")

    def test_rejects_duplicate_and_unknown_fields(self):
        with self.assertRaises(RankError):
            rank({"prs": [pr(1, ["a"]), pr(1, ["b"])]})
        with self.assertRaises(RankError):
            rank({"prs": [], "extra": 1})


class RankSuspectsCommandTests(unittest.TestCase):
    def run_cli(self, payload):
        with tempfile.TemporaryDirectory() as tmp:
            src, out = Path(tmp, "in.json"), Path(tmp, "out.json")
            src.write_text(payload, encoding="utf-8")
            code = cli.main(["rank-suspects", "--input", str(src), "--out", str(out)])
            return code, json.loads(out.read_text(encoding="utf-8-sig"))

    def test_writes_ranking(self):
        code, result = self.run_cli(json.dumps({"prs": [pr(5, ["a/b.cpp"])]}))
        self.assertEqual((code, [r["pr"] for r in result["ranked"]]), (0, [5]))

    def test_invalid_input_is_incomplete_not_fatal(self):
        code, result = self.run_cli("{not json")
        self.assertEqual((code, result["status"], result["ranked"]), (0, "incomplete", []))


if __name__ == "__main__":
    unittest.main()
