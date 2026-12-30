"""Run with python3 in WSL after building controller_ws. Uses no hardware or Git."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
LAYER = ROOT / "controller_ws/recipes-ros-controller"
SCRIPTS = LAYER / "controller_gateway/files/offline"
PREFIX = ROOT / "controller_ws/install/controller_gateway"
NODE = PREFIX / "lib/controller_gateway/controller_gateway_node"
VERSION = ET.parse(PREFIX / "share/controller_gateway/package.xml").findtext("version")


class OfflineTest(unittest.TestCase):
    def setUp(self):
        scratch = ROOT / ".wsl"
        scratch.mkdir(exist_ok=True)
        work = tempfile.TemporaryDirectory(dir=scratch, prefix="offline-test-")
        self.addCleanup(work.cleanup)
        self.work = Path(work.name)
        self.target = self.work / "test root"
        self.env = dict(os.environ, CONTROLLER_ROOT=str(self.target))
        self.bundle = self.pack("first")

    def pack(self, name, changed=False):
        stage = self.work / name
        scripts = SCRIPTS
        if changed:
            scripts = shutil.copytree(SCRIPTS, stage / "scripts")
            with (scripts / "README.md").open("a", encoding="utf-8") as readme:
                readme.write("\nNew build\n")
        subprocess.run([sys.executable, "-B", scripts / "make_bundle.py", PREFIX, NODE,
                        VERSION, os.uname().machine, stage], check=True, capture_output=True)
        folder = "controller-gateway-" + VERSION
        archive = folder + ".tar.gz"
        subprocess.run(["sha256sum", "-c", archive + ".sha256"], cwd=stage,
                       check=True, capture_output=True)
        subprocess.run(["tar", "-xzf", archive], cwd=stage, check=True)
        return stage / folder

    def script(self, action, *args, bundle=None, fail=False):
        result = subprocess.run(["sh", f"./{action}.sh", *args], env=self.env,
                                cwd=bundle or self.bundle, text=True, capture_output=True)
        self.assertEqual(result.returncode != 0, fail, result.stderr + result.stdout)

    def test_repeat_upgrade_rollback_remove(self):
        self.script("install")
        link = self.target / "current"
        first = os.readlink(link)
        self.script("install")
        self.assertEqual(os.readlink(link), first)
        second = self.pack("second", changed=True)
        self.script("install", bundle=second)
        self.assertNotEqual(os.readlink(link), first)
        self.script("install", "--activate", first)
        self.script("uninstall", bundle=second)
        self.assertEqual(os.readlink(link), first)
        subprocess.run(["sh", "-ec", '. "$CONTROLLER_ROOT/setup.sh"; . "$CONTROLLER_ROOT/setup.sh"; '
                        'test "$AMENT_PREFIX_PATH" = "$CONTROLLER_ROOT/current:/base"'],
                       env=dict(self.env, AMENT_PREFIX_PATH="/base"), check=True)
        self.script("uninstall", first)
        self.assertFalse(list(self.target.iterdir()))

    def test_corruption_is_rejected_before_switch(self):
        self.script("install")
        first = os.readlink(self.target / "current")
        (self.bundle / "payload/lib/controller_gateway/controller_gateway_node").write_bytes(b"oops")
        self.script("install", fail=True)
        self.assertEqual(os.readlink(self.target / "current"), first)
        self.script("uninstall", first)

    def test_protect_foreign_files_and_links(self):
        self.target.mkdir()
        current = self.target / "current"
        current.symlink_to(self.work)
        self.script("install", fail=True)
        self.assertEqual(current.resolve(), self.work)
        current.unlink()
        self.script("install")
        foreign = current / "private.txt"
        foreign.write_text("keep")
        self.script("uninstall", fail=True)
        self.assertEqual(foreign.read_text(), "keep")
        self.script("install", "--activate", "../first", fail=True)
        self.script("uninstall", "..", fail=True)

    def test_reproducible_and_arch_guard(self):
        second = self.pack("again")
        a, b = (p.with_name(p.name + ".tar.gz") for p in (self.bundle, second))
        self.assertEqual(a.read_bytes(), b.read_bytes())
        other = "aarch64" if os.uname().machine == "x86_64" else "x86_64"
        result = subprocess.run([sys.executable, "-B", SCRIPTS / "make_bundle.py",
                                 PREFIX, NODE, VERSION, other, self.work], capture_output=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(b"ELF", result.stderr)


if __name__ == "__main__":
    unittest.main()
