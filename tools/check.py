"""Check the R680A working tree and optionally compare it to the import."""
import argparse
import hashlib
import json
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path
from zipfile import ZipFile

from check_orin import ORIN_SRC, check_orin, imported_path, require_plain, require_windows_git

ROOT = Path(__file__).resolve().parents[1]
REF = ROOT / "references"
IGNORED = {".git", "__pycache__", "build", "install", "log"}
ORIGINAL_PACKAGES = {
    "turn_on_wheeltec_robot", "stepper_arm", "wheeltec_robot_msg",
    "ackermann_msgs", "serial",
}
IPC_DEPENDENCY = re.compile(
    r"(?im)^\s*(?:#\s*include|import |from |find_package|add_subdirectory|"
    r"target_link_libraries|fetchcontent_declare|<\w*depend>)[^\n]*ipc[-_]shm"
)


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def digest(stream):
    result = hashlib.sha256()
    for chunk in iter(lambda: stream.read(1024 * 1024), b""):
        result.update(chunk)
    return result.hexdigest()


def check_execution_hooks():
    config = json.loads((ROOT / ".codex/hooks.json").read_text(encoding="utf-8"))
    script = "tools/require_model.py"
    for name in ("UserPromptSubmit", "PreToolUse"):
        groups = config["hooks"][name]
        require(any(
            not group.get("matcher")
            and hook.get("type") == "command" and not hook.get("async")
            and all(script in hook.get(key, "") for key in ("command", "commandWindows"))
            for group in groups for hook in group["hooks"]
        ), f"缺少同步执行前检查 {name}")

    def expect(payload, code):
        result = subprocess.run(
            [sys.executable, "-I", "-S", str(ROOT / script)],
            input=payload if isinstance(payload, bytes) else json.dumps(payload).encode(),
            capture_output=True, timeout=10,
        )
        require(result.returncode == code, f"执行前检查用例失败 {payload!r}")

    prompt = {"hook_event_name": "UserPromptSubmit", "model": "gpt-6.3-astra"}
    shell = dict(prompt, hook_event_name="PreToolUse", tool_name="Bash",
                 tool_input={"command": "git status"})
    for event in (prompt, shell):
        expect(event, 0)
        expect(dict(event, model="gpt-6.3-astra-other"), 2)
        expect({k: v for k, v in event.items() if k != "model"}, 2)
    expect(b"{", 2)
    for tool in ("request_user_input_async", "request_permissions", "apply_patch"):
        expect(dict(shell, tool_name=tool), 0)
    for tool in ("mcp__cua_repl__js", "mcp__node_repl__js", "computer_use", None):
        expect(dict(shell, tool_name=tool), 2)
    expect(dict(shell, tool_input={"command": "import pyautogui"}), 2)
    print("Model and CLI policy fixtures OK (offline)")


GUIDE = "docs/USER_GUIDE.md"
GUIDE_SECTIONS = ("功能与边界", "目录与文档", "构建与安装", "运行与验证", "目标板部署", "回退", "更新记录")


def check_guide(body):
    sections = re.split(r"(?m)^## +", body)[1:]
    contents = {s.partition("\n")[0].strip(): s.partition("\n")[2].strip() for s in sections}
    for title in GUIDE_SECTIONS:
        require(contents.get(title), f"{GUIDE} 缺少非空章节「{title}」")


def check_staged_guide():
    """Inspect the Git index, including partial staging, without touching the worktree."""
    require_windows_git()

    def git(*args):
        result = subprocess.run(["git", *args], cwd=ROOT, capture_output=True)
        if result.returncode:
            raise ValueError(result.stderr.decode("utf-8", errors="replace").strip())
        return result.stdout

    diff = ("diff", "--cached", "--no-renames")
    if not git(*diff, "--name-only", "-z"):
        return
    status = git(*diff, "--name-status", "--", GUIDE).split(b"\t", 1)[0]
    require(status in (b"A", b"M"), f"请同步更新使用手册并执行 git add {GUIDE}")
    staged = git("show", ":" + GUIDE).decode("utf-8")
    check_guide(staged)
    if status == b"M":
        previous = git("show", "HEAD:" + GUIDE).decode("utf-8")
        def content(text):
            return re.sub(r"\d{4}-\d{2}-\d{2}|\s+", "", text)

        require(content(previous) != content(staged),
                f"请在 {GUIDE} 中说明本次变化，不能只改日期或空白字符")


def check_docs():
    check_guide((ROOT / GUIDE).read_text(encoding="utf-8"))
    docs = [ROOT / "AGENTS.md", ROOT / "progress.md", *sorted((ROOT / "docs").glob("*.md"))]
    for doc in docs:
        body = doc.read_text(encoding="utf-8")
        for link in re.findall(r"\]\(([^)]+)\)", body):
            if "://" not in link:
                require((doc.parent / link.split("#")[0]).exists(), f"{doc.name} -> {link}")
    features = json.loads((ROOT / "features.json").read_text(encoding="utf-8"))["features"]
    ids = {f["id"] for f in features}
    require(len(ids) == len(features) and "local_loop" in ids, "功能编号重复或缺失")
    for item in features:
        require(item["status"] and item["evidence"], item["id"])


def check_packages():
    names = {}
    layer = ROOT / "controller_ws/recipes-ros-controller"
    controller = layer / "src"
    ipcs = controller / "controller_gateway/southbound_transport/ipcs"
    driver_users = {
        ipcs / "stub_test/main.cpp", ipcs / "stub_test/compat/ipc-types.h",
        ipcs / "src/ipcs_transport.cpp", ipcs / "test/test_ipcs_transport.cpp",
    }
    require_plain(layer)
    require(not (layer.parent / "src").exists(), "旧 controller_ws/src 与配方源码不能共存")
    for local in (ROOT / "log", ROOT / ".wsl", ROOT / ".wsl/deps"):
        require_plain(local)
    for workspace, source in ((layer.parent, controller), ((ROOT / ORIN_SRC).parent, ROOT / ORIN_SRC)):
        require_plain(workspace)
        require_plain(source)
        require(source.is_dir(), f"缺少本地源码 {source}")
        for output in ("build", "install", "log"):
            require_plain(workspace / output)
    for path in sorted(p for tree in (ROOT / ORIN_SRC, controller) for p in tree.rglob("*")):
        # Windows cannot stat WSL links such as log/latest in ignored output.
        if IGNORED.intersection(path.relative_to(ROOT).parts) or not path.is_file():
            continue
        if path.name == "package.xml":
            package = ET.parse(path).getroot()
            name = package.findtext("name")
            require(name and name not in names, f"包名重复或为空 {path}")
            if controller in path.parents:
                require(name == "controller_gateway", f"主控板只接受独立帧包 {path}")
                deps = {e.text for e in package if e.tag.endswith("depend")}
                require({"rclcpp", "std_msgs"} <= deps and not ORIGINAL_PACKAGES.intersection(deps),
                        f"主控板包缺少 ROS 2 依赖或引入整车依赖 {path}")
            names[name] = path
        if path.name in ("package.xml", "CMakeLists.txt") or path.suffix in (
            ".cpp", ".cc", ".h", ".hpp", ".py", ".cmake",
        ):
            body = path.read_text(encoding="utf-8-sig", errors="replace")
            if path not in driver_users:
                require(not IPC_DEPENDENCY.search(body), f"检测到 IPC-SHM 依赖 {path}")
    require(ORIGINAL_PACKAGES <= names.keys(), f"缺失包 {ORIGINAL_PACKAGES - names.keys()}")
    require(names.get("controller_gateway") == controller / "controller_gateway/package.xml",
            "主控板包位置错误或缺失")
    package = ET.parse(names["controller_gateway"]).getroot()
    version = package.findtext("version")
    folder = layer / "controller_gateway"
    recipe = folder / f"controller-gateway_{version}.bb"
    test_recipe = layer / "ipcs-stub-test/ipcs-stub-test_0.1.0.bb"
    require(set(layer.glob("*/*.bb")) == {recipe, test_recipe}, "主控板配方位置或版本不符")
    for name in ("make_bundle.py", "manage.py", "install.sh", "uninstall.sh", "setup.sh", "README.md"):
        path = folder / "files/offline" / name
        require_plain(path)
        require(path.is_file(), f"缺少控制端离线交付文件 {name}")
    require((REF / "COLCON_IGNORE").is_file(), "参考目录缺少 COLCON_IGNORE")
    print("ROS packages:", ", ".join(sorted(names)))


def check_files(manifest, baseline, archives):
    expected = {}
    verified = 0
    for item in manifest["files"]:
        rel = imported_path(item["path"])
        require(rel not in expected, f"重复清单项 {rel}")
        expected[rel] = item
        if baseline or not rel.startswith(ORIN_SRC + "/"):
            with (ROOT / rel).open("rb") as stream:
                require(digest(stream) == item["sha256"], f"文件内容有变化 {rel}")
            verified += 1
    if baseline:
        actual = {
            p.relative_to(ROOT).as_posix() for p in (ROOT / ORIN_SRC).rglob("*")
            if p.is_file() and not IGNORED.intersection(p.relative_to(ROOT).parts)
        }
        delta = actual ^ {p for p in expected if p.startswith(ORIN_SRC + "/")}
        require(not delta, f"与导入基线文件集合不同 {sorted(delta)}")
    if archives:
        for name, checksum in manifest["archives"].items():
            path = REF / "archives" / name
            with path.open("rb") as stream:
                require(digest(stream) == checksum, f"原包摘要不符 {name}")
            with ZipFile(path) as archive:
                for record in expected.values():
                    if record["origin"] == name:
                        with archive.open(record["member"]) as member:
                            require(digest(member) == record["sha256"], record["member"])
            print("Archive OK:", name)
    print(f"Verified {verified} imported files")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", action="store_true", help="包括改造前的全量源码")
    parser.add_argument("--archives", action="store_true", help="比对厂家 ZIP 和导入成员")
    parser.add_argument("--staged-guide", action="store_true", help="仅检查暂存的使用手册")
    parser.add_argument("--staged", action="store_true", help="提交前检查手册和 Orin 暂存区、工作区")
    args = parser.parse_args()
    if args.staged or args.staged_guide:
        check_staged_guide()
        if args.staged:
            check_orin(staged=True)
            check_orin()
        return
    check_orin()
    check_execution_hooks()
    check_docs()
    check_packages()
    manifest = json.loads((REF / "manifest.json").read_text(encoding="utf-8"))
    check_files(manifest, args.baseline, args.archives)
    print("PASS: offline checks only")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, ET.ParseError, KeyError) as error:
        sys.exit(f"FAIL: {error}")
