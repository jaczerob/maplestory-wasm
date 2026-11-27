"""Generate the C++ client's wire types from a pinned gameplay release."""
import argparse
import hashlib
import json
from importlib.metadata import version
from pathlib import Path
import subprocess
import sys

from google.protobuf.compiler import plugin_pb2
from google.protobuf.descriptor_pb2 import FileDescriptorSet

ROOT = Path(__file__).resolve().parent
RELEASE = ROOT / "release"
GENERATED = ROOT / "generated"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--import-release", type=Path, metavar="DIR")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    if args.check and args.import_release:
        parser.error("--check reads the committed release")
    for package, required in (("nanopb", "0.4.9.3"), ("protobuf", "7.35.1")):
        if version(package) != required:
            raise SystemExit(f"{package} {required} required")

    source = args.import_release or RELEASE
    manifest_bytes = (source / "manifest.json").read_bytes()
    manifest = json.loads(manifest_bytes)
    if manifest["package"] != "kitty.game.v1":
        raise SystemExit("Unexpected schema package")
    artifacts = {"manifest.json": manifest_bytes}
    for key in ("descriptor", "fixtures"):
        name = manifest[key]
        if Path(name).name != name:
            raise SystemExit("Invalid release filename")
        data = (source / name).read_bytes()
        if hashlib.sha256(data).hexdigest() != manifest[key + "_sha256"]:
            raise SystemExit(f"Release digest mismatch for {name}")
        artifacts[name] = data

    descriptor = FileDescriptorSet.FromString(artifacts[manifest["descriptor"]])
    request = plugin_pb2.CodeGeneratorRequest(
        file_to_generate=[f.name for f in descriptor.file],
        proto_file=descriptor.file,
        parameter="-sfallback_type:FT_POINTER",
    )
    cmd = [sys.executable, "-m", "nanopb.generator.nanopb_generator", "--protoc-plugin"]
    response = plugin_pb2.CodeGeneratorResponse.FromString(
        subprocess.run(cmd, input=request.SerializeToString(), stdout=subprocess.PIPE, check=True).stdout
    )
    if response.error:
        raise SystemExit(response.error)
    if not response.file:
        raise SystemExit("Generator produced no bindings")
    if args.import_release:
        RELEASE.mkdir(exist_ok=True)
        for name, data in artifacts.items():
            (RELEASE / name).write_bytes(data)
    GENERATED.mkdir(exist_ok=True)
    for f in response.file:
        if Path(f.name).name != f.name:
            raise SystemExit("Unexpected generated path")
        path = GENERATED / f.name
        if args.check:
            if not path.exists() or path.read_text(encoding="utf-8") != f.content:
                raise SystemExit(f"Stale generated file: {path.name}")
        else:
            path.write_text(f.content, encoding="utf-8", newline="\n")
    obsolete = {p.name for p in GENERATED.glob("*.pb.*")} - {f.name for f in response.file}
    if obsolete:
        raise SystemExit(f"Remove obsolete generated bindings: {sorted(obsolete)}")


if __name__ == "__main__":
    main()
