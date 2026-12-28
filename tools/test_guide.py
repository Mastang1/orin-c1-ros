"""Exercise the staged manual policy in an isolated Git repository."""

import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GUIDE = "docs/USER_GUIDE.md"


class GuideHookTest(unittest.TestCase):
    def git(self, *args, ok=True):
        result = subprocess.run(["git", *args], cwd=self.repo, capture_output=True)
        message = (result.stdout + result.stderr).decode("utf-8", "replace")
        self.assertEqual(result.returncode == 0, ok, message)
        if not ok:
            self.assertIn(GUIDE, message)

    def test_staged_snapshot(self):
        with tempfile.TemporaryDirectory() as tmp:
            self.repo = Path(tmp)
            self.git("init", "-q")
            self.git("config", "user.name", "Guide test")
            self.git("config", "user.email", "guide@example.invalid")
            self.git("config", "commit.gpgSign", "false")
            self.git("config", "core.hooksPath", ".githooks")
            for name in [GUIDE, "tools/check.py", ".githooks/pre-commit"]:
                dest = self.repo / name
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(ROOT / name, dest)
            hook = self.repo / ".githooks/pre-commit"
            hook.chmod(0o755)
            self.git("add", ".")
            self.git("commit", "-qm", "Add guide")

            guide = self.repo / GUIDE
            original = guide.read_text(encoding="utf-8")
            (self.repo / "change.txt").write_text("change\n", encoding="utf-8")
            self.git("add", "change.txt")
            self.git("commit", "-qm", "No guide", ok=False)
            guide.write_text(original + "\nUpdated installation steps.\n", encoding="utf-8")
            self.git("commit", "-qm", "Guide not staged", ok=False)
            self.git("rm", "--cached", GUIDE)
            self.git("commit", "-qm", "Guide removed", ok=False)
            for label, content in [
                ("Empty change", original + "\n"),
                ("Date only", re.sub(r"\d{4}-\d{2}-\d{2}", "2099-01-01", original)),
                ("Missing section", original.replace("## 回退", "## Removed")),
            ]:
                guide.write_text(content, encoding="utf-8")
                self.git("add", GUIDE)
                self.git("commit", "-qm", label, ok=False)
            guide.write_text(original + "\nUpdated installation steps.\n", encoding="utf-8")
            self.git("add", GUIDE)
            guide.write_text(original, encoding="utf-8")
            self.git("commit", "-qm", "Commit staged guide despite later edits")


if __name__ == "__main__":
    unittest.main()
