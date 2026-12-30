"""Install only the files shipped by controller-gateway. No package manager needed."""
import fcntl
import hashlib
import os
from pathlib import Path
import re
import sys
import tempfile

NODE = "lib/controller_gateway/controller_gateway_node"
MARKER = "share/ament_index/resource_index/packages/controller_gateway"
PAYLOAD = (NODE, MARKER, "share/controller_gateway/package.xml")
SCRIPTS = ("install.sh", "uninstall.sh", "setup.sh")
SUPPORT = SCRIPTS + ("manage.py", "README.md", "VERSION", "ARCH")
FILES = SUPPORT + tuple("payload/" + name for name in PAYLOAD)
HERE = Path(__file__).resolve().parent
ROOT = Path(os.environ.get("CONTROLLER_ROOT", "/opt/controller"))
CURRENT = ROOT / "current"
SETUP = ROOT / "setup.sh"


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def contents(base, installed=False):
    """Only fixed relative paths are read. Never take paths from a checksum file."""
    data = {}
    for name in FILES + ("SHA256SUMS",):
        rel = name.removeprefix("payload/") if installed else name
        path = base / rel
        require(path.is_file() and path.resolve() == path, f"Missing or linked file: {path}")
        data[name] = path.read_bytes()
    require(checksums(data) == data["SHA256SUMS"], f"Checksum mismatch: {base}")
    version = data["VERSION"].decode("ascii").strip()
    require(re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version), "Invalid VERSION")
    arch = data["ARCH"].decode("ascii").strip()
    require(arch == os.uname().machine, f"Package is for {arch}, host is {os.uname().machine}")
    return version + "-" + hashlib.sha256(data["SHA256SUMS"]).hexdigest()[:12], data


def checksums(data):
    return "".join(f"{hashlib.sha256(data[f]).hexdigest()}  {f}\n" for f in FILES).encode()


def validate(release):
    require(re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+-[0-9a-f]{12}", release), "Invalid release ID")
    dest = ROOT / release
    require(dest.is_dir() and not dest.is_symlink(), f"Not an installed release: {dest}")
    expected, _ = contents(dest, installed=True)
    require(release == expected and os.access(dest / NODE, os.X_OK), f"Invalid release: {dest}")
    return dest


def check_links():
    if SETUP.is_symlink():
        require(os.readlink(SETUP) == "current/setup.sh", f"Foreign link: {SETUP}")
    else:
        require(not SETUP.exists(), f"Refusing to replace {SETUP}")
    if CURRENT.is_symlink():
        return validate(os.readlink(CURRENT)).name
    require(not CURRENT.exists(), f"Refusing to replace {CURRENT}")
    return None


def install(release, data):
    dest = ROOT / release
    if not dest.exists() and not dest.is_symlink():
        with tempfile.TemporaryDirectory(prefix=".stage-", dir=ROOT) as tmp:
            stage = Path(tmp)
            for name, raw in data.items():
                rel = name.removeprefix("payload/")
                path = stage / rel
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(raw)
                path.chmod(0o755 if rel in SCRIPTS or rel == NODE else 0o644)
            require(contents(stage, installed=True)[0] == release, "Staged copy changed")
            stage.chmod(0o755)
            stage.rename(dest)
    activate(release)


def activate(release):
    validate(release)
    with tempfile.TemporaryDirectory(prefix=".switch-", dir=ROOT) as tmp:
        link = Path(tmp) / "current"
        link.symlink_to(release)
        if not SETUP.is_symlink():
            SETUP.symlink_to("current/setup.sh")
        os.replace(link, CURRENT)
    print(f"Active: {ROOT / release}")


def uninstall(release, active):
    dest = validate(release)
    # Refuse foreign files, extra directories and links, even inside an owned release.
    owned = {dest / f for f in SUPPORT + PAYLOAD + ("SHA256SUMS",)}
    allowed = set(owned)
    for path in owned:
        while path.parent != dest:
            path = path.parent
            allowed.add(path)
    require(set(dest.rglob("*")) == allowed, f"Unexpected files in {dest}, keeping release")
    if release == active:
        CURRENT.unlink()
        if SETUP.is_symlink():
            SETUP.unlink()
    for path in owned:
        path.unlink()
    for path in sorted(allowed - owned, key=lambda p: len(p.parts), reverse=True):
        path.rmdir()
    dest.rmdir()
    print(f"Removed: {dest}")


def main(action, args):
    require(ROOT.is_absolute() and ROOT != Path("/") and ROOT.resolve() == ROOT,
            "Use a real absolute CONTROLLER_ROOT directory other than /")
    require(action in ("install", "uninstall"), "Unknown action")
    switching = action == "install" and len(args) == 2 and args[0] == "--activate"
    require(switching or not args or (action == "uninstall" and len(args) == 1),
            "Usage: install.sh [--activate ID] or uninstall.sh [ID]")
    if not switching and not args:
        release, data = contents(HERE, installed=not (HERE / "payload").is_dir())
    else:
        release = args[-1]
    os.umask(0o022)
    if action == "install" and not switching:
        ROOT.mkdir(parents=True, exist_ok=True)
    fd = os.open(ROOT, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        active = check_links()
        if switching:
            activate(release)
        elif action == "install":
            install(release, data)
        else:
            uninstall(release, active)
    finally:
        os.close(fd)


if __name__ == "__main__":
    try:
        main(sys.argv[1], sys.argv[2:])
    except (OSError, ValueError, IndexError) as error:
        sys.exit(f"controller-gateway: {error}")
