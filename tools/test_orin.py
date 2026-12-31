"""Exercise the proposed port and illegal changes entirely in memory."""

import tempfile
import unittest
from pathlib import Path

from check_orin import (
    CMAKE, DRIVER, EDITS, HEADER, MANIFEST, PORT_CPP, PORT_H, PORT_INCLUDE,
    ROOT, STUB_FILES, STUB_ROOT, check_local_ipcs, verify, working_files,
)


def fixtures():
    original = working_files(ROOT)
    if verify(original) == "ros-port":
        for path, edits in EDITS.items():
            for _, old, new in edits:
                original[path] = original[path].replace(new, old, 1)
        del original[PORT_H], original[PORT_CPP]
    candidate = original.copy()
    for path, edits in EDITS.items():
        for number, old, new in edits:
            lines = candidate[path].splitlines(keepends=True)
            assert lines[number - 1].count(old) == 1
            lines[number - 1] = lines[number - 1].replace(old, new, 1)
            candidate[path] = b"".join(lines)
    doc = (ROOT / "docs/ORIN_DESIGN.md").read_text(encoding="utf-8")
    candidate[PORT_H] = doc.split("```cpp\n", 1)[1].split("```", 1)[0].encode()
    # Test only the boundary. An include cannot establish runtime correctness.
    candidate[PORT_CPP] = PORT_INCLUDE + b"\n"
    return original, candidate


class OrinBoundaryTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.original, cls.port = fixtures()

    def rejected(self, files, path, old, new, reason):
        data = files[path].replace(old, new, 1)
        self.assertNotEqual(data, files[path], path)
        with self.assertRaisesRegex(ValueError, reason):
            verify({**files, path: data})

    def test_optional_ipcs_reference_is_local_only(self):
        logs = ROOT / "log"
        logs.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="ipcs-layout-", dir=logs) as tmp:
            root = Path(tmp)
            check_local_ipcs(root)
            header = root / "src/ipcs_new/ipcs_cores/mpu/ipc-shm.h"
            header.parent.mkdir(parents=True)
            with self.assertRaisesRegex(ValueError, "ipc-shm.h"):
                check_local_ipcs(root)
            header.touch()
            check_local_ipcs(root)
            with self.assertRaisesRegex(ValueError, "超出许可范围"):
                verify({**self.port, header.relative_to(root).as_posix(): b""})
            (root / "src/turn_on_wheeltec_robot").mkdir()
            with self.assertRaisesRegex(ValueError, "只允许"):
                check_local_ipcs(root)

    def test_standalone_ipcs_stub_is_scoped(self):
        stub_files = {f"{STUB_ROOT}/{name}": b"fixture" for name in STUB_FILES}
        self.assertEqual(verify({**self.port, **stub_files}), "ros-port")
        with self.assertRaisesRegex(ValueError, "超出许可范围"):
            verify({**self.port, **stub_files, f"{STUB_ROOT}/extra.cpp": b""})
        (ROOT / "log").mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="stub-layout-", dir=ROOT / "log") as tmp:
            root = Path(tmp)
            for name in stub_files:
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.touch()
            check_local_ipcs(root)
            (root / STUB_ROOT / "package.xml").touch()
            with self.assertRaisesRegex(ValueError, "非预期"):
                check_local_ipcs(root)

    def test_only_complete_snapshots(self):
        self.assertEqual(verify(self.original), "vendor")
        self.assertEqual(verify(self.port), "ros-port")
        for path in [*EDITS, PORT_H, PORT_CPP]:
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, "替换不完整"):
                partial = self.port.copy()
                if path in EDITS:
                    partial[path] = self.original[path]
                else:
                    del partial[path]
                verify(partial)

    def test_all_ten_write_sites_are_frozen(self):
        text = self.port[DRIVER]
        sites = [i for i, line in enumerate(text.splitlines(), 1) if b"Stm32_Serial.write(" in line]
        self.assertEqual(sites, [83, 130, 179, 216, 426, 446, 474, 492, 880, 907])
        for i in sites:
            lines = text.splitlines(keepends=True)
            self.assertIn(b"sizeof (Send_Data.tx)", lines[i - 1])
            lines[i - 1] = lines[i - 1].replace(b"sizeof (Send_Data.tx)", b"10")
            with self.subTest(line=i), self.assertRaisesRegex(ValueError, "之外的改动"):
                verify({**self.port, DRIVER: b"".join(lines)})

    def test_read_guard_does_not_open_the_line_to_other_edits(self):
        allowed = EDITS[DRIVER][0][2]
        self.rejected(self.port, DRIVER, allowed, allowed + b" count++;", "之外的改动")
        self.rejected(self.port, DRIVER, allowed, allowed.replace(b"!= 1", b"== 1"), ":513")

    def test_business_and_build_logic(self):
        for path, old, new in [
            (DRIVER, b">0.01", b">0.02"),
            (DRIVER, b"Sampling_Time =", b"Sampling_Time = 2 *"),
            (DRIVER, b"rclcpp::spin_some", b"rclcpp::spin"),
            (DRIVER, b"Stm32_Serial.close();", b""),
            (DRIVER, b"^= data[i]", b"+= data[i]"),
            (DRIVER, b"simpleTimeout(2000)", b"simpleTimeout(1)"),
            (HEADER, b"SEND_DATA_SIZE    11", b"SEND_DATA_SIZE    10"),
            (CMAKE, b"add_executable(ImuProcessor", b"add_executable(Other"),
        ]:
            with self.subTest(fragment=old):
                self.rejected(self.port, path, old, new, "之外的改动")

    def test_other_packages_and_file_set(self):
        for prefix in ("orin_ws/src/stepper_arm/", "orin_ws/src/depend/", "orin_ws/src/wheeltec_robot_msg/"):
            path = next(p for p in self.port if p.startswith(prefix))
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, "非通信文件"):
                verify({**self.port, path: self.port[path] + b"\n"})
        with self.assertRaisesRegex(ValueError, "文件缺失"):
            verify({k: v for k, v in self.port.items() if k != DRIVER})
        for extra in ("orin_ws/src/extra.cpp", "src/extra.cpp"):
            with self.subTest(path=extra), self.assertRaisesRegex(ValueError, "超出许可范围"):
                verify({**self.port, extra: b""})

    def test_manifest_and_new_interface(self):
        with self.assertRaisesRegex(ValueError, "改清单"):
            verify({**self.port, MANIFEST: self.port[MANIFEST] + b" "})
        self.rejected(self.port, PORT_H, b"#pragma once", b"#define private public", "公开声明")
        self.rejected(self.port, PORT_CPP, PORT_INCLUDE, b"", "接口头文件")


if __name__ == "__main__":
    unittest.main()
