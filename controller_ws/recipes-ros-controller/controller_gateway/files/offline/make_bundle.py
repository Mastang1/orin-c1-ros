"""Build a deterministic offline archive from do_install, never from a host ROS tree."""
import gzip
import hashlib
import io
from pathlib import Path
import re
import sys
import tarfile
import xml.etree.ElementTree as ET

from manage import NODE, PAYLOAD, SCRIPTS, checksums


def build(prefix, stripped_node, version, arch, output):
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", version):
        raise ValueError("Use a numeric ROS package version")
    pkg = ET.parse(prefix / "share/controller_gateway/package.xml")
    if pkg.findtext("name") != "controller_gateway" or pkg.findtext("version") != version:
        raise ValueError("Recipe version/name and package.xml must match")
    # Check ELF machine numbers before labelling a package for the target.
    machine = {"aarch64": 183, "x86_64": 62}.get(arch)
    executable = stripped_node.read_bytes()
    if (not machine or executable[:6] != b"\x7fELF\x02\x01" or
            int.from_bytes(executable[18:20], "little") != machine):
        raise ValueError(f"Expected a little-endian 64-bit {arch} ELF")
    here = Path(__file__).resolve().parent
    data = {name: (here / name).read_bytes() for name in SCRIPTS + ("manage.py", "README.md")}
    data["VERSION"] = (version + "\n").encode()
    data["ARCH"] = (arch + "\n").encode()
    for name in PAYLOAD:
        data["payload/" + name] = executable if name == NODE else (prefix / name).read_bytes()
    data["SHA256SUMS"] = checksums(data)

    folder = "controller-gateway-" + version
    output.mkdir(parents=True, exist_ok=True)
    archive = output / (folder + ".tar.gz")
    with gzip.GzipFile(str(archive), "wb", mtime=0) as compressed:
        with tarfile.open(mode="w", fileobj=compressed) as tar:
            for name, raw in sorted(data.items()):
                info = tarfile.TarInfo(folder + "/" + name)
                info.mode = 0o755 if name in SCRIPTS or name == "payload/" + NODE else 0o644
                info.size = len(raw)
                tar.addfile(info, io.BytesIO(raw))
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    (output / (archive.name + ".sha256")).write_text(f"{digest}  {archive.name}\n")
    print(f"Offline package: {archive.name} ({arch}, {digest})")


if __name__ == "__main__":
    prefix, node, version, arch, output = sys.argv[1:]
    build(Path(prefix), Path(node), version, arch, Path(output))
