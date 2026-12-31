"""WSL acceptance for the standalone C++11 application using only the local Stub."""
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
STUB = ROOT / "src/ipcs_new_stub"
APP = (ROOT / "controller_ws/recipes-ros-controller/src/controller_gateway"
       / "southbound_transport/ipcs/stub_test")
BINARY = APP / "build/stub_test"


class ChannelTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        # Always select the repo Stub even in a shell with a Yocto SDK configured.
        env = {key: os.environ[key] for key in ("PATH", "HOME") if key in os.environ}
        subprocess.run(["make", "-C", APP, "-j2", f"IPCS_SRC={STUB}",
                        "CFLAGS=-O2 -Werror", "CXXFLAGS=-O2 -Werror"],
                       env=env, check=True, timeout=60)

    def invoke(self, instance, channel, payload=None, *, loopback=True, expected=0):
        cmd = [BINARY, "--instance", str(instance), "--channel", str(channel), "--wait-ms", "0"]
        if payload is not None:
            cmd.extend(["--hex", payload])
        proc = subprocess.run(cmd, env={**os.environ, "IPCS_STUB_LOOPBACK": str(int(loopback))},
                              capture_output=True, text=True, timeout=5)
        self.assertEqual(proc.returncode, expected, proc.stderr)
        if expected:
            self.assertNotIn("ipcsShmInit", proc.stdout)
        else:
            self.assertIn("[stub] ipcsShmInit instances=2", proc.stdout)
            self.assertTrue(proc.stdout.endswith("[stub] ipcsShmFree\n"))
        return proc.stdout

    def test_only_uio_archive_requested(self):
        # GNU make -n still runs recursive make. Reject default or module targets.
        with tempfile.TemporaryDirectory(dir=BINARY.parent) as src:
            uio = Path(src) / "mpu/os_uio"
            uio.mkdir(parents=True)
            (uio / "Makefile").write_text(
                "ifneq ($(MAKECMDGOALS),libipc-shm.a)\n"
                "$(error Expected only libipc-shm.a)\nendif\n"
                "libipc-shm.a:\n\t@echo requested-archive\n", encoding="utf-8")
            result = subprocess.run(["make", "-n", "-C", APP, f"IPCS_SRC={src}"],
                                    env={"PATH": os.environ["PATH"]}, check=True,
                                    stdout=subprocess.PIPE, text=True, timeout=10)
            self.assertIn("requested-archive", result.stdout)

    def test_all_channels_and_callbacks(self):
        for instance, count in enumerate((5, 4)):
            for channel in range(count):
                with self.subTest(instance=instance, channel=channel):
                    output = self.invoke(instance, channel, "00 ff 80 0A")
                    data = bytes.fromhex("00 FF 80 0A")
                    if channel == 0:
                        data = data.ljust(256, b"\0")
                    frame = (f"instance={instance} channel={channel} size={len(data)} "
                             f"hex={data.hex(' ').upper()}")
                    for direction in ("RX", "TX"):
                        self.assertEqual(output.splitlines().count(f"{direction} {frame}"), 1)
                    self.assertEqual(output.count("ipcsShmReleaseBuf"), int(channel != 0))

    def test_maximum_sizes(self):
        for instance, channel, limit in [(0, 0, 256), (0, 1, 2048), (0, 2, 4096),
                                         (0, 3, 1024), (1, 3, 4096)]:
            with self.subTest(instance=instance, channel=channel):
                output = self.invoke(instance, channel, "5a" * limit)
                self.assertIn(f"RX instance={instance} channel={channel} size={limit}", output)
                self.invoke(instance, channel, "5A" * (limit + 1), expected=2)

    def test_invalid_input_before_open(self):
        for instance, channel in [(-1, 0), (2, 0), (256, 0), (0, 5), (1, 4), (1, "x")]:
            self.invoke(instance, channel, expected=2)
        for invalid in ("", " ", "F", "AA B", "B B", "0x00", "FG"):
            self.invoke(0, 1, invalid, expected=2)

    def test_no_implicit_transmit_or_feedback(self):
        output = self.invoke(1, 2)
        self.assertNotIn("TX ", output)
        self.assertNotIn("RX ", output)
        frame = "7B 00 00 00 C8 00 00 FF 9C D0 7D"
        output = self.invoke(0, 1, frame, loopback=False)
        self.assertIn("TX instance=0 channel=1 size=11 hex=" + frame, output)
        self.assertNotIn("RX ", output)

    def test_shutdown(self):
        cmd = [BINARY, "--instance", "1", "--channel", "1", "--hex", "12", "--wait-ms", "2000"]
        with subprocess.Popen(cmd, stdout=subprocess.PIPE, text=True) as proc:
            self.assertIn("[stub] ipcsShmInit", proc.stdout.readline())
            proc.send_signal(signal.SIGTERM)
            output, _ = proc.communicate(timeout=1)
            self.assertEqual(proc.returncode, 0)
            self.assertIn("ipcsShmFree", output)


if __name__ == "__main__":
    unittest.main()
