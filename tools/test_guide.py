"""Exercise the guide and Orin checks in an isolated Git repository."""

import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GUIDE = "docs/USER_GUIDE.md"


class GuideHookTest(unittest.TestCase):
    def git(self, *args, ok=True, reason=GUIDE):
        result = subprocess.run(["git", *args], cwd=self.repo, capture_output=True)
        message = (result.stdout + result.stderr).decode("utf-8", "replace")
        self.assertEqual(result.returncode == 0, ok, message)
        if not ok:
            self.assertIn(reason, message)

    def test_staged_snapshot(self):
        logs = ROOT / "log"
        logs.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="guide-", dir=logs) as tmp:
            self.repo = Path(tmp)
            self.git("init", "-q")
            self.git("config", "user.name", "Guide test")
            self.git("config", "user.email", "guide@example.invalid")
            self.git("config", "commit.gpgSign", "false")
            self.git("config", "core.hooksPath", ".githooks")
            shutil.copytree(ROOT / "orin_ws/src", self.repo / "orin_ws/src", copy_function=shutil.copyfile)
            for name in [GUIDE, ".gitattributes", ".gitignore", "tools/check.py", "tools/check_orin.py",
                         "references/manifest.json", ".githooks/pre-commit"]:
                dest = self.repo / name
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(ROOT / name, dest)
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
            # Staging an illegal driver and then restoring it only in the
            # worktree must not hide the staged change, or vice versa.
            driver = self.repo / "orin_ws/src/turn_on_wheeltec_robot/src/wheeltec_robot.cpp"
            clean = driver.read_bytes()
            modified = clean.replace(b"Sampling_Time =", b"Sampling_Time = 2 *", 1)
            self.assertNotEqual(clean, modified)
            driver.write_bytes(modified)
            self.git("add", str(driver))
            driver.write_bytes(clean)
            self.git("commit", "-qm", "Changed index", ok=False, reason="Orin index")
            self.git("add", str(driver))
            driver.write_bytes(modified)
            self.git("commit", "-qm", "Changed worktree", ok=False, reason="Orin worktree")
            driver.write_bytes(clean)
            self.git("commit", "-qm", "Commit staged guide despite later edits")


if __name__ == "__main__":
    unittest.main()
