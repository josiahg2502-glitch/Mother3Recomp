"""Refresh the local HD Windows build. No archive, ROM, BIOS or save copies."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build-win"
STAGE = ROOT / "release-stage" / "Mother3Recomp-HD2D"


def runtime_files(mingw, objdump):
    # Same import walk as package_release.py, plus the dynamically loaded bezel.
    pending = [BUILD / "Mother3Recomp.exe", BUILD / "mother3_bezel.dll", mingw / "SDL2.dll"]
    system = Path(os.environ["SystemRoot"]) / "System32"
    files = {}
    while pending:
        binary = pending.pop()
        key = binary.name.lower()
        if key in files:
            continue
        if not binary.is_file():
            raise SystemExit(f"Missing Windows build file: {binary}")
        files[key] = binary
        imports = subprocess.check_output([objdump, "-p", binary], text=True, errors="replace")
        for dll in re.findall(r"DLL Name:\s*(\S+)", imports):
            if dll.lower() in files:
                continue
            if (mingw / dll).is_file():
                pending.append(mingw / dll)
            elif not dll.lower().startswith(("api-ms-", "ext-ms-")) and not (system / dll).is_file():
                raise SystemExit(f"Missing dependency of {binary.name}: {dll}")
    return files.values()


def write_default(name, value):
    target = STAGE / name
    if not target.exists():
        target.write_text(value, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("rom", "bios"):
        parser.add_argument("--" + name, type=Path, help=f"Prefill a missing {name}.cfg with this path")
    args = parser.parse_args()
    paths = {}
    for name, path in vars(args).items():
        if path is not None:
            if not path.is_file():
                parser.error(f"Missing {name} file: {path}")
            paths[name + ".cfg"] = str(path.resolve()) + "\n"

    cache = (BUILD / "CMakeCache.txt").read_text(encoding="utf-8")
    settings = {k: Path(v) for k, v in re.findall(r"^(\w+):(?:PATH|FILEPATH)=(.+)$", cache, re.M)}
    mingw = settings.get("GBARECOMP_MINGW_RUNTIME_BIN", Path("C:/msys64/mingw64/bin"))
    ui = settings.get("RECOMP_UI_ROOT", ROOT / "recomp-ui")
    engine = settings.get("GBARECOMP_ROOT", ROOT / "gbarecomp")
    binaries = runtime_files(mingw, settings.get("CMAKE_OBJDUMP", mingw / "objdump.exe"))

    # Refresh only files owned by the build. Keep local options, mods and saves.
    for folder in ("assets/fonts", "assets/img", "assets/languages", "Licenses", "saves", "mods"):
        (STAGE / folder).mkdir(parents=True, exist_ok=True)
    for source in binaries:
        shutil.copy2(source, STAGE)
    for source in (ui / "assets/common/fonts").iterdir():
        if source.suffix.lower() in (".ttf", ".md"):
            shutil.copy2(source, STAGE / "assets/fonts")
    for source in (ROOT / "assets/languages").iterdir():
        shutil.copy2(source, STAGE / "assets/languages")
    for image in (ROOT / "assets/img").iterdir():
        if image.suffix == ".tga" or image.name in ("flags.png", "icon.png"):
            shutil.copy2(image, STAGE / "assets/img")
    for name in ("CREDITS.md", "LICENSE", "version.txt", "docs/DOORKNOB_AUDIO.txt", "docs/START HERE.txt"):
        shutil.copy2(ROOT / name, STAGE)
    shutil.copy2(ROOT / "docs/PLAYER-README.md", STAGE / "README.md")
    licenses = STAGE / "Licenses"
    shutil.copy2(ROOT / "docs/THIRD-PARTY.md", licenses)
    shutil.copy2(engine / "LICENSE", licenses / "gbarecomp-LICENSE.txt")
    shutil.copy2(ui / "LICENSE", licenses / "recomp-ui-LICENSE.txt")
    shutil.copy2(mingw.parent / "share/licenses/SDL2/LICENSE.txt", licenses / "SDL2-LICENSE.txt")
    shutil.copy2(ROOT / "android/app/src/main/res/raw/pixelify_sans_ofl.txt", licenses / "PixelifySans-OFL.txt")

    game = (ROOT / "game.toml").read_text(encoding="utf-8")
    game = re.sub(r'(\[(?:bios|rom)\]\s*\n)path = "[^"\n]*"\n', r'\1', game)
    write_default("game.toml", game)
    config = (ROOT / "config/config.ini").read_text(encoding="utf-8")
    write_default("config.ini", config.replace("[Launcher]", "[Launcher]\nm3_hd2d = 1\nm3_audio = 0", 1))
    write_default("keybinds.ini", (ROOT / "config/keybinds.ini").read_text(encoding="utf-8"))
    for name, value in paths.items():
        write_default(name, value)
    print(STAGE / "Mother3Recomp.exe")


if __name__ == "__main__":
    main()
