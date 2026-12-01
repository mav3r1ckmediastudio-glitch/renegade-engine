"""Build the private Medieval Docks stock library from its approved Blender asset zoo."""
import argparse
import csv
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import zipfile


from stock_environment_glb import install, read_glb, write_model


def stage_exports(exports, index, package):
    records = json.loads((exports / "catalogue.json").read_text(encoding="utf-8"))
    if len(index) != 140 or [r["id"] for r in records] != [r["id"] for r in index]:
        raise ValueError("Incomplete Medieval Docks export")
    solids = set()
    for row in index:
        if row["type"] == "Module" and row["collision"] and row["objects"] == "1":
            doc, _ = read_glb(exports / (row["id"] + ".glb"))
            solids.update(n["name"] for n in doc["nodes"] if "mesh" in n)
    parent = package / "Content/EnvironmentPacks"
    parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=parent) as temp:
        root = Path(temp) / "Medieval Docks"
        for name in ("Data", "Modules", "Assemblies"):
            (root / name).mkdir(parents=True)
        for rec, row in zip(records, index):
            if (rec["name"], rec["group"]) != (row["name"], row["type"]):
                raise ValueError("Catalogue mismatch: " + row["id"])
            doc, binary = read_glb(exports / (rec["id"] + ".glb"))
            write_model(root, rec, doc, binary, solids)
        dest, previous = parent / root.name, Path(temp) / "Previous"
        install(root, dest, previous)
    print("Installed 105 Medieval Docks modules and 35 assemblies", flush=True)


def stage_harbour(source, package):
    # Keep the actual harbour, ocean, authored collision and player prefab.
    # Older project backups and capture logs must stay in the source project.
    parent = package / "Examples/Environments"
    parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=parent) as temp:
        work = Path(temp) / "Medieval Docks"
        files = ["Medieval_Docks_Village.renegade", "AssetRegistry.renegade-assets",
                 "Content/Scenes/Main.wiscene", "Content/Scenes/Main.wiscene.rmeta",
                 "Content/StoryFlow/Main.renegade-flow", "Content/Data/GameplayInput.renegade-input",
                 "SourceAssets/Harbour_Village.glb"]
        registry = json.loads((source / files[1]).read_text(encoding="utf-8-sig"))
        for record in registry["assets"]:
            path = Path(record["path"])
            if path.parent.as_posix() != "Content/Player" or path.suffix != ".rplayerprefab":
                raise ValueError("Unexpected asset in the original harbour project: " + str(path))
            files.append(path)
        for name in files:
            target = work / name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source / name, target)
        install(work, parent / work.name, Path(temp) / "Previous")


def stage(archive, package, blender):
    with tempfile.TemporaryDirectory() as temp, zipfile.ZipFile(archive) as source:
        work = Path(temp)
        for name in ("Medieval_Docks_Asset_Zoo.blend", "Asset_Index.csv"):
            with source.open(name) as src, (work / name).open("wb") as out:
                shutil.copyfileobj(src, out)
        script = Path(__file__).with_name("Export-AlphaDocks.py").resolve()
        subprocess.run([blender, "-b", "--factory-startup", "--disable-autoexec", "-t", "2",
                        work / "Medieval_Docks_Asset_Zoo.blend", "--python-exit-code", "9",
                        "--python", script, "--", work], check=True)
        with (work / "Asset_Index.csv").open(encoding="utf-8-sig", newline="") as infile:
            stage_exports(work, list(csv.DictReader(infile)), package)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, required=True)
    parser.add_argument("--package", type=Path, required=True)
    parser.add_argument("--blender", default="blender")
    parser.add_argument("--harbour-project", type=Path)
    args = parser.parse_args()
    stage(args.archive, args.package, args.blender)
    if args.harbour_project:
        stage_harbour(args.harbour_project, args.package)
