"""Stage the approved playable environment projects in an internal Studio package."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tempfile


def publish(prepared, destination, previous):
    if destination.exists():
        destination.rename(previous)
    try:
        prepared.rename(destination)
    except OSError:
        if previous.exists():
            previous.rename(destination)
        raise


def copy_moonlit(source, destination):
    # The source project was also used for equipment tests. Only the accepted
    # level, original fire effects, project input and their sources belong here.
    patterns = (
        "Ashenward_Moonlit_Ruins.renegade", "Content/Scenes/Main.wiscene",
        "Content/Scenes/Main.wiscene.rmeta", "Content/Scenes/Main.wiscene.rscripts",
        "Content/StoryFlow/Main.renegade-flow", "Content/Scripts/Renegade/LightBehaviour_v1.lua",
        "Content/Data/GameplayInput.renegade-input", "Content/Textures/Scene/*",
        "Content/Textures/FireProps/*", "Content/Textures/supplied-*.rasset",
        "Content/Prefabs/Moonlit*.rasset*", "Content/Particles/*.rparticle",
        "Content/Player/*.rplayerprefab", "SourceAssets/Prefabs/Moonlit*.json",
        "SourceAssets/Textures/supplied-*")
    for pattern in patterns:
        matches = [p for p in source.glob(pattern) if p.is_file()]
        if not matches:
            raise FileNotFoundError(source / pattern)
        for p in matches:
            dest = destination / p.relative_to(source)
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(p, dest)
    registry_name = "AssetRegistry.renegade-assets"
    registry = json.loads((source / registry_name).read_text(encoding="utf-8-sig"))
    registry["assets"] = [a for a in registry["assets"] if (destination / a["path"]).is_file()]
    ids = {a["asset_id"] for a in registry["assets"]}
    if any(set(a["dependencies"]) - ids for a in registry["assets"]):
        raise ValueError("A Moonlit Ruins dependency was omitted")
    registry["imported_products"] = [a for a in registry["imported_products"]
                                     if a["product_asset_id"] in ids and a["source_asset_id"] in ids]
    registry["missing_assets"] = []
    (destination / registry_name).write_bytes((json.dumps(registry, indent=2, sort_keys=True, ensure_ascii=False) + "\n").encode("utf-8"))
    for name in ("AssetMetadata.renegade-assetmeta", "ResourceAssetMetadata.renegade-resourcemeta"):
        meta = json.loads((source / name).read_text(encoding="utf-8-sig"))
        meta["assets"] = [a for a in meta["assets"] if a["asset_id"] in ids]
        (destination / name).write_bytes((json.dumps(meta, indent=2, sort_keys=True, ensure_ascii=False) + "\n").encode("utf-8"))


def stage(package, author, canopy, kestrel, moonlit):
    package, author = package.resolve(), author.resolve(strict=True)
    group = package / "Examples/Environments"
    group.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=group.parent) as tmp:
        scratch = Path(tmp)
        names = []
        for enabled, mode, name in ((canopy,"canopy","Canopy Village"),(kestrel,"kestrel","Kestrel Station")):
            if enabled:
                subprocess.run([author, mode, scratch, package / "Content/EnvironmentPacks"], cwd=package, check=True)
                names.append(name)
        if moonlit:
            castle = scratch / "Moonlit Ruins"
            copy_moonlit(moonlit, castle)
            shutil.copyfile(package / "Content/terrain/grassparticle.png", castle / "Content/Textures/Scene/grassparticle.png")
            subprocess.run([author, "castle", castle / "Content/Scenes/Main.wiscene"], cwd=package, check=True)
            names.append(castle.name)
        for name in names:
            publish(scratch / name, group / name, scratch / ("Previous " + name))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--package", required=True, type=Path)
    parser.add_argument("--author", required=True, type=Path)
    parser.add_argument("--canopy", action="store_true")
    parser.add_argument("--kestrel", action="store_true")
    parser.add_argument("--moonlit", type=Path, help="Original Moonlit Ruins project directory")
    args = parser.parse_args()
    stage(args.package, args.author, args.canopy, args.kestrel, args.moonlit)
