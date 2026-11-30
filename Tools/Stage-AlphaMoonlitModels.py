"""Stage the eleven v24 modular masters and castle assemblies from the original blend."""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from stock_environment_glb import install, read_glb, write_model


def apply_stone(doc, binary, image):
    materials = [m for m in doc.get("materials", []) if m["name"].startswith("Aged coursed stone - flat wall faces")]
    if not materials:
        return binary
    view = len(doc["bufferViews"])
    doc["bufferViews"].append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(image)})
    image_id = len(doc["images"])
    doc["images"].append({"name": "Stone_Height", "bufferView": view, "mimeType": "image/png"})
    doc.setdefault("extensionsUsed", []).append("RENEGADE_materials_parallax")
    for mat in materials:
        pbr = mat["pbrMetallicRoughness"]
        pbr.update(metallicFactor=0, roughnessFactor=1)
        mat["normalTexture"]["scale"] = .65
        mat.setdefault("extensions", {})["RENEGADE_materials_parallax"] = {
            "image": image_id, "scale": .025, "reflectance": .035}
    data = bytes(binary) + image
    doc["buffers"][0]["byteLength"] = len(data)
    return data + bytes(-len(data) % 4)


def export(package):
    import bpy
    from mathutils import Vector

    height = bytes(bpy.data.images["Stone_Height.png"].packed_file.data)
    masters = bpy.data.collections["Game modular masters v07"]
    master_names = [o.name for o in masters.objects if o.type == "MESH"]
    if len(master_names) != 11:
        raise ValueError("Expected the eleven game-ready castle masters")
    eligible = {o.name: o for o in bpy.data.objects if o.type == "MESH" and (
        any(c.name.startswith("Castle -") for c in o.users_collection) or o.get("collision_only"))}
    # The castle GLB also carries four Gothic frames for loose masters at the origin.
    loose_frames = {n for n in eligible if n.startswith("GAME_") and n.endswith(" - complete worn Gothic frame")}
    if len(loose_frames) != 4:
        raise ValueError("The repaired master Gothic frames are missing")
    castle = set(eligible) - loose_frames
    scene = bpy.data.scenes.new("Stock model export")
    bpy.context.window.scene = scene
    for mat in bpy.data.materials:
        if not mat.use_nodes or not mat.name.startswith(("Aged coursed stone", "Individual worn edge blocks", "Recessed wall core")):
            continue
        shader = next((n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
        albedo = next((n for n in mat.node_tree.nodes if n.type == "TEX_IMAGE" and n.image and n.image.colorspace_settings.name != "Non-Color"), None)
        if shader and albedo:
            mat.node_tree.links.new(albedo.outputs["Color"], shader.inputs["Base Color"])

    parent = package / "Content/EnvironmentPacks"
    parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=parent) as tmp:
        root = Path(tmp) / "Moonlit Ruins"
        for folder in ("Modules", "Assemblies", "Data"):
            (root / folder).mkdir(parents=True)
        transport = Path(tmp) / "selection.glb"

        def emit(label, group, names, anchor=None):
            objects = [bpy.data.objects[n] for n in sorted(names)]
            if not objects:
                raise ValueError("Empty selection: " + label)
            for o in objects:
                scene.collection.objects.link(o)
                o.hide_viewport = False
                o.hide_render = False
                o.hide_set(False)
                colors = o.data.color_attributes
                tint = colors.get("WeatherTint")
                if tint:
                    colors.active_color_index = colors.render_color_index = list(colors).index(tint)
            bpy.context.view_layer.update()
            anchor = Vector(anchor) if anchor is not None else Vector((0, 0, 0))
            result = bpy.ops.export_scene.gltf(filepath=str(transport), use_active_scene=True,
                export_format="GLB", export_animations=False, export_extras=True, export_vertex_color="ACTIVE")
            if "FINISHED" not in result:
                raise RuntimeError("Could not export " + label)
            doc, binary = read_glb(transport)
            binary = apply_stone(doc, binary, height)
            solids = set()
            for n in doc["nodes"]:
                if "mesh" not in n:
                    continue
                extras, name = n.get("extras", {}), n["name"]
                if extras.get("collision_only"):
                    n["name"] = "Renegade_CollisionOnly_" + name
                elif not (extras.get("visual_treads_only") or extras.get("visual_stairs_only") or
                          extras.get("decoration_no_collision") or "ivy" in name.lower()):
                    solids.add(name)
            if len([n for n in doc["nodes"] if "mesh" in n]) != len(objects):
                raise ValueError("Geometry count changed during export: " + label)
            write_model(root, {"name": label, "group": group, "pivot": [anchor.x, anchor.z, -anchor.y]},
                        doc, binary, solids)
            for o in objects:
                scene.collection.objects.unlink(o)
            print("STOCK", group, label, len(objects), flush=True)

        for name in master_names:
            label = name.removeprefix("GAME_")
            if label[:2].isdigit():
                label = label[3:]
            names = {name} | {n for n in loose_frames if n.startswith(name + " -")}
            emit(label.replace("_", " "), "Module", names, bpy.data.objects[name].matrix_world.translation)

        def prefixed(*starts):
            return {n for n in castle if n.startswith(starts)}

        def pivot(n):
            return bpy.data.objects[n].matrix_world.translation.copy()

        towers = sorted(n for n in castle if "tower_radius" in eligible[n])
        for tower in towers:
            names = prefixed(tower, "COLLISION_ONLY " + tower)
            emit(tower, "Assembly", names, pivot(tower))
        walls = sorted(n for n in castle if n.endswith(" - connected inner timber wallwalk"))
        for walk in walls:
            wall = walk.removesuffix(" - connected inner timber wallwalk")
            emit(wall, "Assembly", prefixed(wall), pivot(wall))
        hall = {o.name for o in bpy.data.collections["Castle - approved hall and residential wing"].objects}
        hall |= prefixed("SECTION_") | {"Ivy - approved hall return"}
        emit("Residential Hall", "Assembly", hall, pivot("Entrance_approach_steps"))
        emit("Ruined Chapel", "Assembly", prefixed("Chapel ", "Ivy - roofless chapel"), pivot("Chapel entrance gable"))
        emit("Ruined Kitchen", "Assembly", prefixed("Service ruin wall", "Kitchen chimney", "Ivy - ruined kitchen"), pivot("Service ruin wall 00"))
        emit("Main Gatehouse", "Assembly", prefixed("Gatehouse ", "Main gatehouse", "Raised portcullis", "Fallen splintered",
             "COLLISION_ONLY Gatehouse", "Ivy - west gate turret", "Ivy - east gate turret", "Ivy - main gate"), pivot("Gatehouse vault, floor and upper chamber landing"))
        emit("Inner Gatehouse", "Assembly", prefixed("Inner gate ", "Inner guard tower", "West inner guard ceiling",
             "East inner guard ceiling", "Central inner gate ceiling", "Ivy - inner guard tower"), pivot("Inner gate front"))
        emit("Keep and Galleries", "Assembly", prefixed("Keep ", "COLLISION_ONLY Keep", "COLLISION_ONLY keep",
             "COLLISION_ONLY upper timber", "COLLISION_ONLY command", "Ivy - keep"), pivot("Keep southern entrance"))
        emit("Bailey Ascent", "Assembly", prefixed("Broad inner bailey ascent", "Inner gate stair cheek",
             "COLLISION_ONLY bailey ascent"), pivot("Broad inner bailey ascent"))
        emit("Ashenward Castle", "Assembly", castle, (0, 0, .35))
        install(root, parent / root.name, Path(tmp) / "Previous")


if __name__ == "__main__":
    if "--" in sys.argv:
        import bpy
        export(Path(sys.argv[sys.argv.index("--") + 1]))
    else:
        parser = argparse.ArgumentParser(description=__doc__)
        parser.add_argument("--source", type=Path, required=True)
        parser.add_argument("--package", type=Path, required=True)
        parser.add_argument("--blender", default="blender")
        args = parser.parse_args()
        subprocess.run([args.blender, "-b", "--factory-startup", "--disable-autoexec", "-t", "2",
                        args.source.resolve(strict=True), "--python-exit-code", "9", "--python",
                        Path(__file__).resolve(), "--", args.package.resolve()], check=True)
