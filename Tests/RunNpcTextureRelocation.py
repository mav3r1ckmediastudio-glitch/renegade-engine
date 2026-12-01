"""Windows desktop acceptance using private art supplied by the tester."""
import argparse
import configparser
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import time
import urllib.request
import uuid


def inside(root, relative):
    path = (root / relative).resolve()
    if not path.is_relative_to(root.resolve()):
        raise ValueError(f"Expected a project-relative path: {relative}")
    return path


def stage(args):
    root = args.work / "author"
    root.mkdir(parents=True)
    for folder in ("Content", "SourceAssets"):
        shutil.copytree(args.project.parent / folder, root / folder)
    for pattern in ("*.renegade-assets", "*.renegade-assetmeta"):
        for src in args.project.parent.glob(pattern):
            shutil.copy2(src, root)
    descriptor = root / "TextureReview.renegade"
    settings = args.project.read_text(encoding="utf-8-sig").split("[dependencies]")[0]
    settings = re.sub(r"(?m)^(startup_flow(?:_id)?|startup_screen(?:_id)?|default_hud(?:_id)?|attribute_document(?:_id)?)\s*=.*", r"\1 = ", settings)
    settings = re.sub(r"(?m)^name\s*=.*", "name = TextureReview", settings)
    # This fixture is one playable level. Remove the copied hub flow so Studio
    # cannot automatically rediscover its unrelated screens and test levels.
    shutil.rmtree(root / "Content/StoryFlow", ignore_errors=True)
    startup = re.search(r"(?m)^startup_scene\s*=\s*(.+)$", settings).group(1).strip()
    scene = inside(root, startup)
    for suffix in (".rscripts", ".rmeta"):
        scene.with_name(scene.name + suffix).unlink(missing_ok=True)
    descriptor.write_text(settings, encoding="utf-8")
    return descriptor


def original_character_inputs(args):
    # Validate the creator's original relinks independently of the editor's
    # material preview, so a map lost before fitting cannot disappear unnoticed.
    root = args.project.parent
    with inside(root, args.character).open("rb") as source:
        magic, size, _ = struct.unpack("<8sIQ", source.read(20))
        if magic != b"RASSET01" or size > 16 * 1024 * 1024:
            raise ValueError("Invalid reusable model header")
        model = json.loads(source.read(size))
    expected = (args.work / "expected.tsv").read_text().splitlines()
    bindings = {tuple(row.split("\t")[1:]) for row in expected}
    relinks = []
    for relink in model["settings"]["options"].get("texture_relinks", []):
        src = inside(root, relink["source_project_relative_path"])
        relinks.append(dict(file=str(src), material_index=relink["material_index"], texture_slot=relink["texture_slot"]))
        with src.open("rb") as image:
            digest = hashlib.file_digest(image, "sha256").hexdigest()
        if (str(relink["texture_slot"]), digest) not in bindings:
            raise RuntimeError(f"Source image missing before publication: {src.name}")
    options = model["settings"]["options"]
    clip = next((entry["source_project_relative_path"] for entry in options.get("external_animations", [])
                 if entry.get("enabled") and entry.get("matching_rig")), None)
    (args.work / "source-relinks.json").write_text(json.dumps({
        "textures": relinks, "clip": str(inside(root, clip)) if clip else ""}))
    registry = json.loads((root / "AssetRegistry.renegade-assets").read_text())
    source_record = next(asset for asset in registry["assets"] if asset["asset_id"] == model["source_asset_id"])
    return inside(root, source_record["path"]).relative_to(root)


def driver(args, phase, descriptor, *extra):
    binary = args.studio / "RenegadeCharacterTextureRelocationProof.exe"
    profile = args.work / "author-profile"
    profile.mkdir(exist_ok=True)
    env = dict(os.environ, LOCALAPPDATA=str(profile), APPDATA=str(profile))
    with (args.work / (phase + ".log")).open("wb") as log:
        subprocess.run([binary, phase, descriptor, args.work, *extra], cwd=args.studio,
                       env=env, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=600)


def complete_fixture_flow(descriptor):
    # A normal Release build smoke-tests the route through Complete Game.
    # Studio creates this one-level flow when it opens the relocated project.
    path = descriptor.parent / "Content/StoryFlow/Main.renegade-flow"
    header, sections = path.read_text(encoding="utf-8-sig").split("[", 1)
    doc = configparser.ConfigParser(interpolation=None)
    doc.read_string("[" + sections)
    level = next(doc[s]["id"] for s in doc.sections() if doc[s].get("kind") == "level")
    end = str(uuid.uuid4())
    node = "node_" + doc["flow"]["node_count"]
    route = "route_" + doc["flow"]["route_count"]
    doc[node] = dict(id=end, kind="complete_game", name="Complete Game",
                     scene_asset_id="", scene_path_hint="", screen_path_hint="", screen_document_id="")
    doc[route] = dict(id=str(uuid.uuid4()), source=level, destination=end,
                      outcome="level.complete", priority="0", destination_entry="", condition_count="0")
    doc["flow"]["node_count"] = str(int(doc["flow"]["node_count"]) + 1)
    doc["flow"]["route_count"] = str(int(doc["flow"]["route_count"]) + 1)
    with path.open("w", encoding="utf-8") as out:
        out.write(header)
        doc.write(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("project", "weapon", "studio"):
        parser.add_argument("--" + name, type=lambda p: Path(p).resolve(), required=True)
    parser.add_argument("--work", type=lambda p: Path(p).resolve(), default=os.environ.get("RENEGADE_NPC_TEST_ARTIFACTS"),
                        help="New disposable directory for artifacts")
    parser.add_argument("--character", required=True, help="Project-relative character .rasset")
    args = parser.parse_args()
    if args.work is None:
        with tempfile.TemporaryDirectory(prefix="Renegade-npc-textures-") as scratch:
            args.work = Path(scratch)
            run(args)
    else:
        if args.work.exists() or args.work.is_relative_to(args.project.parent):
            parser.error("--work must be a new directory outside the source project")
        run(args)


def run(args):
    descriptor = stage(args)
    driver(args, "author", descriptor, args.character, args.weapon)
    source_model = original_character_inputs(args)
    moved = args.work / "relocated" / "different depth" / "project"
    moved.parent.mkdir(parents=True)
    descriptor.parent.rename(moved)
    # Delete copied artist inputs, including texture relinks and the FBX, but
    # retain new project-owned import receipts produced by publishing the weapon.
    originals = args.project.parent / "SourceAssets"
    for src in originals.rglob("*"):
        if src.is_file():
            (moved / "SourceAssets" / src.relative_to(originals)).unlink(missing_ok=True)
    descriptor = moved / descriptor.name
    check_client(args, args.studio / "RenegadeStudio.exe", descriptor)
    complete_fixture_flow(descriptor)
    # The Release builder checks the original import fingerprint. Give that
    # stage its managed model snapshot only. All loose texture maps stay absent.
    driver(args, "prefab", descriptor)
    snapshot = inside(moved, source_model)
    snapshot.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(args.project.parent / source_model, snapshot)
    try:
        driver(args, "build", descriptor)
    finally:
        snapshot.unlink()
    package = Path((args.work / "package.txt").read_text().strip())
    if package.is_file():
        package = package.parent
    standalone = args.work / "standalone"
    shutil.move(str(package), standalone)
    moved.rename(args.work / "offline-project")
    # Product files may contain the embedded image data. The original loose
    # .fbx, animations and image files must never be shipped alongside them.
    source_names = {p.name.casefold(): p for p in originals.rglob("*") if p.is_file()}
    for output in standalone.rglob("*"):
        artist_file = source_names.get(output.name.casefold())
        if artist_file and output.is_file() and output.stat().st_size == artist_file.stat().st_size:
            with artist_file.open("rb") as left, output.open("rb") as right:
                if hashlib.file_digest(left, "sha256").digest() == hashlib.file_digest(right, "sha256").digest():
                    raise RuntimeError(f"Original artist input in package: {output.name}")
    check_client(args, standalone / "TextureReview.exe", None)
    driver(args, "import", args.work / "offline-project" / descriptor.name, args.project.parent / source_model)
    print("PASS historical prefab, cold Studio, packaged Runtime and fresh character import")


def window_area(user32, hwnd):
    import ctypes
    from ctypes import wintypes
    bounds = wintypes.RECT()
    user32.GetClientRect(hwnd, ctypes.byref(bounds))
    return bounds.right * bounds.bottom


def check_client(args, executable, descriptor):
    import ctypes
    import socket
    from ctypes import wintypes

    studio = descriptor is not None
    name = "studio" if studio else "runtime"
    port = 38741 if studio else 38742
    with socket.socket() as guard:
        guard.settimeout(1)
        if guard.connect_ex(("127.0.0.1", port)) == 0:
            raise RuntimeError(f"Close the existing {name} before running desktop acceptance")

    profile = args.work / ("profile-" + name)
    (profile / "RenegadeStudio").mkdir(parents=True, exist_ok=True)
    (profile / "RenegadeStudio/preferences.cfg").write_text("developer_identity=Texture Review Tester\n")
    env = dict(os.environ, LOCALAPPDATA=str(profile), APPDATA=str(profile), RENEGADE_TRACE_CHARACTER_TEXTURES="1")
    capture = args.work / (name + ".png")
    if os.environ.get("RENEGADE_NPC_TEST_SCREENSHOTS"):
        env["RENEGADE_NPC_TEST_FRAME"] = str(capture)
    if studio:
        env["RENEGADE_G4_STUDIO_TEST_PROJECT"] = str(descriptor)
    expected = (args.work / "expected.tsv").read_text()
    user32 = ctypes.windll.user32
    state = {}
    with (args.work / (name + ".log")).open("wb") as log:
        process = subprocess.Popen([executable, "dx12"], env=env, cwd=profile, stdout=log, stderr=subprocess.STDOUT)
        def own_windows():
            result = []
            @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
            def visit(hwnd, unused):
                pid = wintypes.DWORD()
                user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
                if pid.value == process.pid and user32.IsWindowVisible(hwnd):
                    cls = ctypes.create_unicode_buffer(256)
                    user32.GetClassNameW(hwnd, cls, 256)
                    result.append((hwnd, cls.value))
                return True
            user32.EnumWindows(visit, 0)
            return result
        def post_click(hwnd, x, y):
            rect = wintypes.RECT()
            user32.GetClientRect(hwnd, ctypes.byref(rect))
            point = round(rect.right * x) | (round(rect.bottom * y) << 16)
            user32.PostMessageW(hwnd, 0x0200, 0, point)
            user32.PostMessageW(hwnd, 0x0201, 1, point)
            user32.PostMessageW(hwnd, 0x0202, 0, point)
        def open_story_level():
            windows = own_windows()
            if not windows:
                return
            hwnd = max((h for h, _ in windows), key=lambda h: window_area(user32, h))
            rect = wintypes.RECT()
            user32.GetClientRect(hwnd, ctypes.byref(rect))
            # The single-level journey has one level card, beside Game Start.
            for x, y in ((.49, .59), (.911, .852)):
                point = wintypes.POINT(round(rect.right*x),round(rect.bottom*y))
                user32.ClientToScreen(hwnd, ctypes.byref(point))
                pid = wintypes.DWORD()
                user32.GetWindowThreadProcessId(user32.WindowFromPoint(point),ctypes.byref(pid))
                if pid.value != process.pid:
                    return
                if user32.GetForegroundWindow() != hwnd:
                    user32.SetForegroundWindow(hwnd)
                if user32.GetForegroundWindow() != hwnd:
                    return
                user32.SetCursorPos(point.x,point.y)
                time.sleep(.15)
                user32.mouse_event(2,0,0,0,0)
                time.sleep(.12)
                user32.mouse_event(4,0,0,0,0)
                time.sleep(.4)

        try:
            started = time.monotonic()
            stable = None
            deadline = time.monotonic() + 150
            next_hub = time.monotonic() + 15
            while time.monotonic() < deadline and process.poll() is None:
                try:
                    with urllib.request.urlopen(f"http://127.0.0.1:{port}/snapshot", timeout=1) as response:
                        state = json.load(response)["state"]
                    if int(state["process"]["pid"]) != process.pid:
                        raise RuntimeError(f"Unexpected process on port {port}")
                    current = state.get("character_materials", {}).get("bindings")
                    workspace = state.get("editor", {}).get("workspace")
                    if studio and workspace == "story_flow" and time.monotonic() >= next_hub:
                        open_story_level()
                        next_hub = time.monotonic() + 8
                    ready = (workspace in ("scene", "environment") if studio
                             else state.get("runtime", {}).get("player_spawned"))
                    if not ready:
                        stable = None
                    elif stable is None:
                        stable = time.monotonic()
                    if current is not None and stable is not None and time.monotonic() - stable >= 5 and time.monotonic() - started >= 16:
                        (args.work / (name + ".tsv")).write_text(current)
                        if state["character_materials"].get("sha256") == hashlib.sha256(expected.encode()).hexdigest():
                            if "RENEGADE_NPC_TEST_FRAME" in env:
                                request = Path(str(capture) + ".request")
                                status = Path(str(capture) + ".status")
                                request.touch(exist_ok=True)
                                if not status.exists():
                                    time.sleep(.25)
                                    continue
                                if status.read_text() != "saved" or not capture.is_file():
                                    raise RuntimeError(f"{name} could not capture its 3D render target")
                            return
                        if current:
                            raise RuntimeError(f"{name} texture bindings differ. See {name}.tsv and expected.tsv")
                except (OSError, KeyError):
                    pass
                if studio:
                    for hwnd, cls in own_windows():
                        if cls == "RenegadeStartupIdentityHandshake":
                            post_click(hwnd, .5, .91)
                        elif state.get("editor", {}).get("workspace") == "project_hub" and time.monotonic() >= next_hub:
                            post_click(hwnd, .49, .59)
                            time.sleep(.5)
                            post_click(hwnd, .911, .852)
                            next_hub = time.monotonic() + 10
                time.sleep(.5)
            raise RuntimeError(f"{name} did not expose the fitted NPC. Exit {process.poll()}. See {name}-snapshot.json")
        finally:
            (args.work / (name + "-snapshot.json")).write_text(json.dumps(state, indent=2))
            for hwnd, _ in own_windows():
                user32.PostMessageW(hwnd, 0x0010, 0, 0)
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.terminate()
                process.wait(timeout=10)


if __name__ == "__main__":
    main()
