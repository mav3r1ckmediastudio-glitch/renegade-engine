"""Write portable stock model recipes with shared, content-addressed GLB chunks."""
import hashlib
import json
import re
import struct


def install(root, dest, previous):
    if dest.exists():
        dest.rename(previous)
    try:
        root.rename(dest)
    except OSError:
        if previous.exists():
            previous.rename(dest)
        raise


def read_glb(path):
    raw = path.read_bytes()
    magic, version, size, length, kind = struct.unpack_from("<4sIIII", raw)
    if (magic, version, size, kind) != (b"glTF", 2, len(raw), 0x4E4F534A):
        raise ValueError(f"Invalid GLB: {path}")
    doc = json.loads(raw[20:20 + length])
    size, kind = struct.unpack_from("<II", raw, 20 + length)
    binary = memoryview(raw)[28 + length:]
    if kind != 0x004E4942 or len(binary) != size or len(doc["buffers"]) != 1:
        raise ValueError(f"Invalid binary buffer: {path}")
    if any("uri" in obj for obj in doc["buffers"] + doc.get("images", [])):
        raise ValueError(f"External dependency: {path}")
    return doc, binary


def write_model(root, rec, doc, binary, solid_names):
    scene, = doc["scenes"]
    for node in doc["nodes"]:
        name = re.sub(r"\.\d{3,}$", "", node.get("name", ""))
        if "mesh" in node and (node.get("name") in solid_names or name in solid_names):
            node["name"] = "Renegade_StaticCollision_" + node["name"]
    doc["nodes"].append({"name": rec["name"], "children": scene["nodes"],
                         "translation": [-v for v in rec["pivot"]]})
    scene["nodes"] = [len(doc["nodes"]) - 1]
    header = json.dumps(doc, separators=(",", ":")).encode()
    header += b" " * (-len(header) % 4)
    prefix = struct.pack("<4sIIII", b"glTF", 2, 28 + len(header) + len(binary), len(header), 0x4E4F534A)
    prefix += header + struct.pack("<II", len(binary), 0x004E4942)
    # Keep identical embedded textures once, while retaining exact GLB byte order.
    cuts = {0, len(binary)}
    for image in doc.get("images", []):
        view = doc["bufferViews"][image["bufferView"]]
        offset = view.get("byteOffset", 0)
        cuts.update((offset, offset + view["byteLength"]))
    offsets = sorted(cuts)
    digest = hashlib.sha256()
    keys = []
    for piece in [prefix, *(binary[a:b] for a, b in zip(offsets, offsets[1:]))]:
        digest.update(piece)
        key = hashlib.sha256(piece).hexdigest()
        blob = root / "Data" / key
        if not blob.exists():
            blob.write_bytes(piece)
        keys.append(key)
    folder = {"Module": "Modules", "Assembly": "Assemblies"}[rec["group"]]
    dest = root / folder / (rec["name"] + ".rmodel")
    if dest.parent != root / folder or dest.exists():
        raise ValueError("Invalid or duplicate model name: " + rec["name"])
    dest.write_text("\n".join(["Renegade stock GLB 1", digest.hexdigest(), *keys, ""]), encoding="ascii")
