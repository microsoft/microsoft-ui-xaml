import ast
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]


class StandardLibraryOnlyTests(unittest.TestCase):
    """The staging controller runs where packages can't be installed: agentstaging and its scripts import only the
    Python standard library."""

    def test_no_third_party_imports(self):
        files = [p for p in (ROOT / "agentstaging").glob("*.py")] + list((ROOT / "scripts").glob("*.py"))
        self.assertTrue(files)
        local = {p.stem for p in files}
        offenders = []
        for path in files:
            for node in ast.walk(ast.parse(path.read_text(encoding="utf-8"), str(path))):
                if isinstance(node, ast.Import):
                    names = [alias.name for alias in node.names]
                elif isinstance(node, ast.ImportFrom) and node.level == 0:
                    names = [node.module]
                else:
                    continue
                for name in names:
                    top = name.split(".")[0]
                    if top not in local | {"agentstaging"} and top not in sys.stdlib_module_names:
                        offenders.append(f"{path.relative_to(ROOT)}:{node.lineno}: {name}")
        self.assertEqual(offenders, [])


if __name__ == "__main__":
    unittest.main()
