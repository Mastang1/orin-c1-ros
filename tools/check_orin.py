"""Check the complete Orin source tree against the 20261210 vendor import."""

import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]
MANIFEST = "references/manifest.json"
# Exact manifest from a25ef67aa457f9fe1e3be1fea6e77b10f3ae46b0. No Git history needed.
MANIFEST_SHA = "2d70517b4bee3dfb4cc3626e598cc3c8e5e569fc123393acfaf60c4d2433f016"
ORIN_SRC = "orin_ws/src"
STUB_ROOT = "src/ipcs_new_stub"
STUB_FILES = {
    "ipcs_cores/mpu/ipc-shm.h",
    "mpu/os_uio/Makefile",
    "mpu/os_uio/ipc-shm-stub.c",
}
STUB_OUTPUTS = {"mpu/os_uio/libipc-shm.a", "mpu/os_uio/ipc-shm-stub.o"}
BASE = ORIN_SRC + "/turn_on_wheeltec_robot/"
DRIVER = BASE + "src/wheeltec_robot.cpp"
HEADER = BASE + "include/turn_on_wheeltec_robot/wheeltec_robot.h"
CMAKE = BASE + "CMakeLists.txt"
PORT_H = BASE + "include/turn_on_wheeltec_robot/ros_frame_port.hpp"
PORT_CPP = BASE + "src/ros_frame_port.cpp"
# The public declaration in docs/ORIN_DESIGN.md, UTF-8, LF, final newline.
PORT_H_SHA = "c890a946837dc69bc6b8aee6fd9eab9140c4d74f320b82a1b5c4dd5b7e00adc0"
PORT_INCLUDE = b'#include "turn_on_wheeltec_robot/ros_frame_port.hpp"'
# Only these literal substitutions are allowed. Match the full original file
# after undoing them in memory, including all comments and line endings.
EDITS = {
    HEADER: (
        (21, b"#include <serial/serial.h>", PORT_INCLUDE),
        (203, b"serial::Serial Stm32_Serial;", b"r680a::RosFramePort Stm32_Serial;"),
    ),
    DRIVER: (
        (513, b"Stm32_Serial.read(Receive_Data_Pr,sizeof(Receive_Data_Pr));",
         b"if (Stm32_Serial.read(Receive_Data_Pr,sizeof(Receive_Data_Pr)) != 1) return false;"),
    ),
    CMAKE: (
        (61, b"add_executable(wheeltec_robot_node src/wheeltec_robot.cpp src/Quaternion_Solution.cpp)",
         b"add_executable(wheeltec_robot_node src/wheeltec_robot.cpp src/Quaternion_Solution.cpp src/ros_frame_port.cpp)"),
    ),
}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def imported_path(path):
    """The immutable vendor manifest uses the original ZIP member paths."""
    return "orin_ws/" + path if path.startswith("src/") else path


def verify(files):
    if sha(files.get(MANIFEST, b"")) != MANIFEST_SHA:
        raise ValueError(f"{MANIFEST} 与 a25ef67 不一致，不能通过改清单放行源码")
    expected = {
        imported_path(f["path"]): f["sha256"] for f in json.loads(files[MANIFEST])["files"]
        if f["path"].startswith("src/")
    }
    changed = set()
    for path, digest in expected.items():
        if path not in files:
            raise ValueError(f"Orin 原始文件缺失 {path}")
        data = files[path]
        if sha(data) == digest:
            continue
        if path not in EDITS:
            raise ValueError(f"禁止修改 Orin 非通信文件 {path}")
        lines = data.splitlines(keepends=True)
        for number, old, new in EDITS[path]:
            if len(lines) < number or lines[number - 1].count(new) != 1:
                raise ValueError(f"{path}:{number} 只允许约定的 Serial 接口替换")
            lines[number - 1] = lines[number - 1].replace(new, old, 1)
        if sha(b"".join(lines)) != digest:
            raise ValueError(f"{path} 含 Serial 接口之外的改动，请与 a25ef67 逐字节比对")
        changed.add(path)

    stub = {f"{STUB_ROOT}/{name}" for name in STUB_FILES}
    if stub.intersection(files) and not stub.issubset(files):
        raise ValueError("IPCS Stub 文件不完整")
    added = set(files) - set(expected) - {MANIFEST} - stub
    unexpected = added - {PORT_H, PORT_CPP}
    if unexpected:
        raise ValueError(f"Orin 新增文件超出许可范围 {sorted(unexpected)}")
    if not (added or changed):
        return "vendor"
    if added != {PORT_H, PORT_CPP} or changed != set(EDITS):
        missing = (set(EDITS) - changed) | ({PORT_H, PORT_CPP} - added)
        raise ValueError(f"Serial 替换不完整，缺少约定改动 {sorted(missing)}")
    if sha(files[PORT_H]) != PORT_H_SHA:
        raise ValueError(f"{PORT_H} 必须与 docs/ORIN_DESIGN.md 中的公开声明完全一致")
    if PORT_INCLUDE not in files[PORT_CPP].splitlines():
        raise ValueError(f"{PORT_CPP} 未包含指定的通信接口头文件")
    return "ros-port"


def require_plain(path):
    if path.is_symlink() or getattr(path, "is_junction", lambda: False)():
        raise ValueError(f"工作区校验不允许符号链接或目录联接 {path}")


def check_local_ipcs(root):
    """Keep the driver local and only allow the standalone Stub next to it."""
    src = root / "src"
    if not os.path.lexists(src):
        return
    require_plain(src)
    if not src.is_dir() or any(p.name not in {"ipcs_new", "ipcs_new_stub"} for p in src.iterdir()):
        raise ValueError("根目录 src/ 只允许 ipcs_new/ 和 ipcs_new_stub/")
    driver = src / "ipcs_new"
    if os.path.lexists(driver):
        path = driver
        require_plain(path)
        for name in ("ipcs_cores", "mpu", "ipc-shm.h"):
            path = path / name
            require_plain(path)
        if not path.is_file():
            raise ValueError("本地参考目录缺少 src/ipcs_new/ipcs_cores/mpu/ipc-shm.h")

    stub = root / STUB_ROOT
    if os.path.lexists(stub):
        require_plain(stub)
        found = set()
        for path in stub.rglob("*"):
            require_plain(path)
            name = path.relative_to(stub).as_posix()
            if path.is_dir() and any(f.startswith(name + "/") for f in STUB_FILES):
                continue
            if not path.is_file() or name not in STUB_FILES | STUB_OUTPUTS:
                raise ValueError(f"IPCS Stub 目录出现非预期内容 {name}")
            found.add(name)
        if not STUB_FILES.issubset(found):
            raise ValueError("IPCS Stub 文件不完整")


def working_files(root):
    check_local_ipcs(root)
    for path in (root / "references", root / MANIFEST, root / "orin_ws", root / ORIN_SRC):
        require_plain(path)
    files = {MANIFEST: (root / MANIFEST).read_bytes()}

    def fail(error):
        raise error

    for parent, dirs, names in os.walk(root / ORIN_SRC, onerror=fail):
        for name in dirs:
            require_plain(Path(parent) / name)
        for name in names:
            path = Path(parent) / name
            require_plain(path)
            if path.parent.name == "__pycache__" and path.suffix == ".pyc":
                continue
            if not path.is_file():
                raise ValueError(f"非普通文件 {path}")
            files[path.relative_to(root).as_posix()] = path.read_bytes()
    return files


def require_windows_git():
    if os.name != "nt" or os.getenv("WSL_DISTRO_NAME") or os.getenv("WSL_INTEROP"):
        raise ValueError("Use Git for Windows from Windows PowerShell only.")


def staged_files(root):
    require_windows_git()
    # Use the hook's active index (including GIT_INDEX_FILE for partial commits).
    def git(*args, data=None):
        result = subprocess.run(["git", *args], cwd=root, input=data, capture_output=True)
        if result.returncode:
            raise ValueError(result.stderr.decode("utf-8", "replace").strip())
        return result.stdout

    objects = {}
    for row in git("ls-files", "--stage", "-z", "--", MANIFEST, "src", ORIN_SRC).split(b"\0"):
        if not row:
            continue
        meta, name = row.split(b"\t", 1)
        mode, oid, stage = meta.split()
        path = name.decode("utf-8")
        if mode != b"100644" or stage != b"0":
            raise ValueError(f"暂存区模式或合并状态异常 {path}")
        objects[path] = oid
    data = b"".join(oid + b"\n" for oid in objects.values())
    stream = io.BytesIO(git("cat-file", "--batch", data=data))
    files = {}
    for path, oid in objects.items():
        info = stream.readline().split()
        if len(info) != 3 or info[:2] != [oid, b"blob"]:
            raise ValueError(f"无法读取暂存内容 {path}")
        files[path] = stream.read(int(info[2]))
        if stream.read(1) != b"\n":
            raise ValueError(f"暂存内容截断 {path}")
    return files


def check_orin(staged=False):
    label = "index" if staged else "worktree"
    try:
        state = verify(staged_files(ROOT) if staged else working_files(ROOT))
    except (ValueError, OSError) as error:
        raise ValueError(f"Orin {label} / {error}") from error
    print(f"Orin {label}: {state}, source boundary OK (a25ef67)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--staged", action="store_true", help="仅检查 Git 暂存快照")
    args = parser.parse_args()
    try:
        check_orin(args.staged)
    except ValueError as error:
        sys.exit(f"FAIL: {error}")
