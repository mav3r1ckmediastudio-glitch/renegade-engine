"""Stage the approved internal-alpha rifle soldier with its firing cue and embedded textures."""
from argparse import ArgumentParser
from compression import zstd
from hashlib import file_digest
from pathlib import Path
import re
import shutil
import struct
import tempfile


def packed(value):
    return struct.pack("<Q", len(value)) + value


def stage(source, output):
    inputs = {
        "Rifle Soldier.glb": "72a1df256d677d91aa9bc69cd3bdbf97bc1e39d5cb805762333b6d59f2ca5339",
        "Original fit.wiscene": "ea47c441d82781def4901215a3066d5828f66fd73cfa6f2c4302269c677e0978",
        "Original prefab.rcharprefab": "eef10527c589eefbb3529967105a3162b3b13d28b31e39fdbcbcb0f7bdce3a4c",
    }
    for name, expected in inputs.items():
        with (source / name).open("rb") as stream:
            if file_digest(stream, "sha256").hexdigest() != expected:
                raise ValueError(f"Unexpected input revision: {name}")
    archive = (source / "Original fit.wiscene").read_bytes()
    data = zstd.decompress(archive[16:])
    old = b'{"Idle":[{"event":"Launch projectile","seconds":0.05000000074505806,"target":""},{"event":"Release hand","seconds":0.10000000149011612,"target":""}]}'
    new = b'{"Fire":[{"event":"Launch projectile","seconds":0.05000000074505806,"target":""}]}'
    if data.count(packed(old)) != 1:
        raise ValueError("Expected one authored cue set")
    data = data.replace(packed(old), packed(new.ljust(len(old))))
    names = set(re.findall(rb'\.\./\.\./\.\./verification/EquipmentProject/(?:SourceAssets/Models|Content/Player/Weapons/SG553)/gltfimport_[0-9]+\.png', data))
    if len(names) != 10:
        raise ValueError("Unexpected texture inventory")
    for name in names:
        if data.count(packed(name)) != 2:
            raise ValueError(f"Unexpected embedded resource bindings: {name}")
        # Wicked stores absolute jump offsets. Preserve the width of each record,
        # including the paired resource name, while removing the private path.
        prefix = b"Textures/SG553 Rifle Soldier/Published/"
        category = b"Fitted SG553 Rifle Materials/" if b"/Weapons/" in name else b"Character Materials/"
        public_name = prefix + category + name.rsplit(b"/", 1)[-1]
        if len(public_name) != len(name):
            raise ValueError("Changing the record width would invalidate archive offsets")
        data = data.replace(packed(name), packed(public_name))
    if b"verification/EquipmentProject" in data or b"Release hand" in data:
        raise ValueError("Unresolved source reference or idle cue")
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as tmp:
        work = Path(tmp)
        (work / "Fit.wiscene").write_bytes(archive[:16] + zstd.compress(data, level=8))
        shutil.copyfile(source / "Rifle Soldier.glb", work / "Soldier.glb")
        shutil.copyfile(source / "Original prefab.rcharprefab", work / "Soldier.rcharprefab")
        for file in work.iterdir():
            file.replace(output / file.name)


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--source", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    stage(args.source, args.output)
