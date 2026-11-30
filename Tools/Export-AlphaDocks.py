"""Run inside Blender to export the catalogue collections at their authored pivots."""
import csv
import json
from pathlib import Path
import sys

import bpy

destination = Path(sys.argv[sys.argv.index("--") + 1])
catalogue = Path(bpy.data.filepath).with_name("Asset_Index.csv")
with catalogue.open(encoding="utf-8-sig", newline="") as source:
    rows = list(csv.DictReader(source))
expected = {f"M{i:03}" for i in range(1, 106)} | {f"A{i:03}" for i in range(1, 36)}
if len(rows) != len(expected) or {row["id"] for row in rows} != expected:
    raise ValueError("The full 140-entry Docks catalogue is required")

scene = bpy.data.scenes.new("Renegade individual export")
bpy.context.window.scene = scene
records = []
for row in rows:
    coll = bpy.data.collections[row["collection"]]
    objects = list(coll.all_objects)
    if not coll.asset_data or len(objects) != int(row["objects"]):
        raise ValueError("Unexpected source collection: " + row["name"])
    scene.collection.children.link(coll)
    bpy.context.view_layer.update()
    # Individual module origins, including the deck's top corner, define
    # the kit grid. Multi-part assets use Blender's collection instance pivot.
    pivot = objects[0].matrix_world.translation if len(objects) == 1 else coll.instance_offset
    x, y, z = pivot
    target = destination / (row["id"] + ".glb")
    result = bpy.ops.export_scene.gltf(filepath=str(target), export_format="GLB",
        use_active_scene=True, export_apply=True, export_cameras=False, export_lights=True,
        export_animations=any(o.animation_data for o in objects), export_yup=True)
    if "FINISHED" not in result:
        raise RuntimeError("Could not export " + row["name"])
    records.append(dict(id=row["id"], name=row["name"], group=row["type"],
                        pivot=[x, z, -y], dimensions=json.loads(row["dimensions_m"])))
    scene.collection.children.unlink(coll)
    print("EXPORTED", row["id"], row["name"], flush=True)
(destination / "catalogue.json").write_text(json.dumps(records), encoding="utf-8")
