"""Install the published Kestrel GLBs as native Studio environment selections."""
import argparse
import hashlib
import json
import struct
from pathlib import Path
import tempfile


def stage(source, package):
    final = package / "Content/EnvironmentPacks/Kestrel Station"
    final.parent.mkdir(parents=True, exist_ok=True)
    wing = source / "Maintenance_Wing"
    modules = sorted((wing / "Modules").glob("*.glb"))
    if len(modules) != 30:
        raise ValueError("Expected the cumulative 30-module Maintenance Wing catalogue")
    with tempfile.TemporaryDirectory(dir=final.parent) as temp:
        candidate = Path(temp) / final.name
        data = candidate / "Data"
        data.mkdir(parents=True)
        for group, items in (("Modules", modules), ("Assemblies", [source / "Assembled_Bay.glb",
                wing / "Engineering_Annex.glb", wing / "Maintenance_Wing.glb"])):
            folder = candidate / group
            folder.mkdir()
            for item in items:
                blob = item.read_bytes()
                magic, version, size, length, kind = struct.unpack_from("<4sIIII", blob)
                if (magic, version, size, kind) != (b"glTF", 2, len(blob), 0x4e4f534a):
                    raise ValueError(f"Invalid GLB: {item.name}")
                doc = json.loads(blob[20:20+length])
                if any("uri" in part for part in doc["buffers"] + doc.get("images", [])):
                    raise ValueError(f"External dependency in {item.name}")
                digest = hashlib.sha256(blob).hexdigest()
                (data / digest).write_bytes(blob)
                (folder / (item.stem + ".rmodel")).write_text(
                    f"Renegade stock GLB 1\n{digest}\n{digest}\n", encoding="ascii")
        previous = Path(temp) / "Previous"
        if final.exists():
            final.rename(previous)
        try:
            candidate.rename(final)
        except OSError:
            if previous.exists():
                previous.rename(final)
            raise


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", required=True, type=Path)
    parser.add_argument("--package", required=True, type=Path)
    args = parser.parse_args()
    stage(args.source, args.package)
