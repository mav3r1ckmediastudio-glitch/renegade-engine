"""Stage the Canopy Village exports for project-local adoption by Studio."""
import argparse
import collections
import hashlib
import json
import posixpath
import struct
import tempfile
from pathlib import Path, PurePosixPath
from urllib.parse import unquote
from zipfile import ZipFile

GROUPS = {"modules": ("Modules", 178), "prefabs": ("Buildings", 11),
          "trees": ("Trees", 5), "installed": ("Treehouses", 3)}


def padded(data, fill=b"\0"):
    return data + fill * (-len(data) % 4)


def stage(archive, package):
    parent = package / "Content" / "EnvironmentPacks"
    parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=parent) as temp, ZipFile(archive) as source:
        candidate = Path(temp) / "Canopy Village"
        chunks = candidate / "Data"
        chunks.mkdir(parents=True)
        known = {}
        def chunk(data):
            key = hashlib.sha256(data).hexdigest()
            target = chunks / key
            if not target.exists():
                target.write_bytes(data)
            return key, len(data)

        exports = [n for n in source.namelist() if n.endswith("/export_manifest.json")]
        if len(exports) != 1:
            raise ValueError("Expected one Canopy Village export manifest")
        base = posixpath.dirname(exports[0]) + "/exports/"
        def part(path, uri):
            target = posixpath.normpath(posixpath.join(posixpath.dirname(path), unquote(uri)))
            if not target.startswith(base) or "\\" in target:
                raise ValueError(f"Dependency outside the pack: {uri}")
            if target not in known:
                data = source.read(target)
                known[target] = (*chunk(padded(data)), len(data))
            return known[target]

        counts = collections.Counter()
        for entry in sorted(source.namelist()):
            model = PurePosixPath(entry)
            folder = model.parent.name
            if not entry.startswith(base) or folder not in GROUPS or model.suffix != ".gltf":
                continue
            if model.stem == "CV_AssetZoo_Assembly":
                continue
            doc = json.loads(source.read(entry))
            buffer, = doc["buffers"]
            geometry, size, actual = part(entry, buffer.pop("uri"))
            if buffer["byteLength"] != actual:
                raise ValueError(f"Geometry size mismatch: {entry}")
            pieces = [geometry]
            for image in doc.get("images", []):
                key, length, actual = part(entry, image.pop("uri"))
                image["bufferView"] = len(doc["bufferViews"])
                doc["bufferViews"].append({"buffer": 0, "byteOffset": size, "byteLength": actual})
                pieces.append(key)
                size += length
            buffer["byteLength"] = size
            header = padded(json.dumps(doc, separators=(",", ":")).encode(), b" ")
            length = 28 + len(header) + size
            prefix = struct.pack("<4sIIII", b"glTF", 2, length, len(header), 0x4e4f534a)
            prefix += header + struct.pack("<II", size, 0x004e4942)
            first, _ = chunk(prefix)
            dest = candidate / GROUPS[folder][0] / (model.stem + ".rmodel")
            dest.parent.mkdir(exist_ok=True)
            digest = hashlib.sha256(prefix)
            for key in pieces:
                with (chunks / key).open("rb") as data:
                    while block := data.read(1024 * 1024):
                        digest.update(block)
            dest.write_text("Renegade stock GLB 1\n" + digest.hexdigest() + "\n" +
                            "\n".join([first, *pieces]) + "\n",
                            encoding="ascii")
            counts[folder] += 1
        if counts != {k: v[1] for k, v in GROUPS.items()}:
            raise ValueError(f"Unexpected Canopy Village inventory: {counts}")
        target = parent / candidate.name
        backup = Path(temp) / "Previous"
        if target.exists():
            target.rename(backup)
        try:
            candidate.rename(target)
        except OSError:
            if backup.exists():
                backup.rename(target)
            raise
    print(f"Staged {sum(counts.values())} Canopy Village entries in {target}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", required=True, type=Path)
    parser.add_argument("--package", required=True, type=Path)
    args = parser.parse_args()
    stage(args.archive, args.package)
