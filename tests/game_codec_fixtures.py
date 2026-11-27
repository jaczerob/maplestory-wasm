"""Check the native C++ reader/writer against the released descriptor and examples."""
import json
from pathlib import Path
import subprocess
import sys

from google.protobuf import descriptor_pb2, descriptor_pool, json_format, message_factory


def main():
    executable = Path(sys.argv[1]).resolve()
    release = Path(__file__).resolve().parents[1] / "protocol" / "release"
    manifest = json.loads((release / "manifest.json").read_text())
    descriptors = descriptor_pb2.FileDescriptorSet.FromString((release / manifest["descriptor"]).read_bytes())
    pool = descriptor_pool.DescriptorPool()
    for file in descriptors.file:
        pool.Add(file)
    fixtures = json.loads((release / manifest["fixtures"]).read_text())
    for f in fixtures:
        message = message_factory.GetMessageClass(pool.FindMessageTypeByName("kitty.game.v1." + f["type"]))
        encoded = subprocess.check_output([executable, f["type"], f["wireHex"]], text=True)
        if message.FromString(bytes.fromhex(encoded)) != json_format.ParseDict(f["protoJson"], message()):
            raise SystemExit("Codec mismatch: " + f["name"])
        if f["name"] == "hello_go":
            hello = subprocess.check_output([executable, "hello"], text=True)
            if message.FromString(bytes.fromhex(hello)) != message.FromString(bytes.fromhex(f["wireHex"])):
                raise SystemExit("C++-constructed Hello differs from Go's Hello")
    print(f"{len(fixtures)} interop fixtures and the C++-constructed Hello passed.")


if __name__ == "__main__":
    main()
