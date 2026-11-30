"""Stage the four internal alpha UI art sets and their cue registries."""
import argparse
import json
import shutil
import tempfile
from pathlib import Path, PurePosixPath
from zipfile import ZipFile


PACKS = {
    "Cyberpunk": ("Cyberpunk_GUI_Runtime_Button_States_v2.zip", "Cyberpunk_UI_SFX_v1.zip"),
    "Fantasy": ("Fantasy_GUI_Runtime_Button_States_v2.zip", "Heathen_Fantasy_UI_SFX_v1.zip"),
    "Military": ("Military_GUI_Runtime_Button_States_v2.zip", "Modern_Warfare_UI_SFX_v1.zip"),
    "Unknown Signal Horror": ("Unknown_Signal_Horror_GUI_Button_States_v2.zip", "Unknown_Signal_UI_SFX_v1.zip"),
}


def asset_path(name):
    rel = PurePosixPath(name)
    if rel.is_absolute() or ".." in rel.parts or ":" in name or "\\" in name:
        raise ValueError(f"Unexpected asset path: {name}")
    return rel


def copy_member(archive, name, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    with archive.open(name) as src, destination.open("wb") as dst:
        shutil.copyfileobj(src, dst)


def stage_art(archive_path, output):
    sizes = set()
    with ZipFile(archive_path) as archive:
        for info in archive.infolist():
            parts = asset_path(info.filename).parts
            if info.is_dir() or len(parts) < 3 or parts[1] not in ("1x", "2x", "Optional_Cuts"):
                continue
            if PurePosixPath(info.filename).suffix.lower() not in (".png", ".json", ".csv", ".svg"):
                continue
            copy_member(archive, info.filename, output.joinpath(*parts[1:]))
            sizes.add(parts[1])
    if not {"1x", "2x"}.issubset(sizes):
        raise ValueError(f"Missing resolution in {archive_path.name}")


def stage_sounds(archive_path, output):
    with ZipFile(archive_path) as archive:
        registry, = (name for name in archive.namelist() if name.endswith("/cue_registry.json"))
        prefix = asset_path(registry).parent
        cues = json.loads(archive.read(registry))["cues"]
        index = {}
        for cue in cues:
            path = asset_path(cue["path"])
            if path.suffix.lower() != ".wav" or cue["id"] in index or path.name in index.values():
                raise ValueError(f"Invalid or duplicate stock cue {path}")
            copy_member(archive, (prefix / path).as_posix(), output / path.name)
            index[cue["id"]] = path.name
        if len(index) != 16:
            raise ValueError(f"Expected 16 stock cues in {archive_path.name}")
        (output / "cues.json").write_text(json.dumps(index, indent=2) + "\n", encoding="utf8")


def stage(sources, package):
    names = {name for pair in PACKS.values() for name in pair}
    core = "Fantasy_Original_Core_Runtime_1x_2x.zip"
    names.add(core)
    files = {}
    for root in sources:
        for path in root.rglob("*.zip"):
            if path.name in names:
                files.setdefault(path.name, path)
    missing = names - files.keys()
    if missing:
        raise ValueError("Missing UI archives: " + ", ".join(sorted(missing)))
    parent = package / "Content" / "UI"
    parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=parent) as tmp:
        candidate = Path(tmp) / "GenrePacks"
        for genre, (art, sounds) in PACKS.items():
            stage_art(files[art], candidate / genre)
            stage_sounds(files[sounds], candidate / genre / "SFX")
        stage_art(files[core], candidate / "Fantasy" / "Original Core")
        destination = parent / "GenrePacks"
        backup = Path(tmp) / "Previous"
        if destination.exists():
            destination.rename(backup)
        try:
            candidate.rename(destination)
        except OSError:
            if backup.exists():
                backup.rename(destination)
            raise
    print(f"Staged four UI packs and 64 registered sounds in {destination}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sources", type=Path, nargs="+", required=True)
    parser.add_argument("--package", type=Path, required=True)
    args = parser.parse_args()
    stage(args.sources, args.package)
