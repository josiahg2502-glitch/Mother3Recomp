"""Exercise the map autosave through an isolated Windows player and the real input pump.

Run from the port with python tests/hd2d/autosave_check.py <staged-player>.
Requires the private prologue replay, English ROM and BIOS pointers used by sweep.ps1.
"""

import argparse
import csv
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("player", type=Path)
    player = parser.parse_args().player.resolve()
    fixtures = Path(__file__).resolve().parents[2] / "build-win/probes"
    away = fixtures / "away.state"
    replay = fixtures / "field.input"
    media = []
    for name in ("rom", "bios"):
        source = (player / (name + ".cfg")).read_text(encoding="utf-8-sig").strip().strip('"')
        media.extend(["--" + name, str((player / source).resolve(strict=True))])
    if not away.is_file() or not replay.is_file():
        parser.error("Missing private prologue fixtures")
    with tempfile.TemporaryDirectory(prefix="m3-autosave-") as tmp:
        work = Path(tmp)
        slots = work / "saves"
        slots.mkdir()
        for source in (player / "Mother3Recomp.exe", player / "game.toml", *player.glob("*.dll")):
            shutil.copy2(source, work)
        (work / "config.ini").write_text("[Launcher]\nm3_autosave = 1\nm3_hd_detail = 1\n")
        env = {k: v for k, v in os.environ.items() if not k.upper().startswith(("M3_", "GBARECOMP_"))}
        env.update(SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software", SDL_AUDIODRIVER="dummy",
                   GBARECOMP_DIAGNOSTICS="0", GBARECOMP_SESSION_DIAGNOSTICS="0", M3_HD2D_TRACE="1")

        def run(frames, *args, script="", inputs=False, window=True):
            command = [str(work / "Mother3Recomp.exe"), "--no-launcher", *media,
                       "--config", str(work / "game.toml"), "--save-path", str(work / "battery.sav"),
                       "--state-dir", str(slots), "--frames", str(frames),
                       "--window" if window else "--no-window", *map(str, args)]
            child = env.copy()
            if inputs:
                child["GBARECOMP_INPUT_REPLAY"] = str(replay)
            if script:
                child["GBARECOMP_ASSIST_SCRIPT"] = script
            result = subprocess.run(command, cwd=work, env=child, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=90,
                                    creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            log = result.stdout.decode(errors="replace")
            if result.returncode:
                raise RuntimeError(log[-2000:])
            return log

        def require(condition, why):
            if not condition:
                raise RuntimeError(why)
            print("OK", why, flush=True)

        slot = slots / "state1"
        auto = slots / "autosave"
        # A title recap borrows the furthest party, without loading the file.
        # Swap two framed sections to put BUS0 at a different legal offset.
        sample = bytearray(away.read_bytes())
        cpu = 52
        bus = cpu + 8 + struct.unpack_from("<I", sample, cpu + 4)[0]
        end = bus + 8 + struct.unpack_from("<I", sample, bus + 4)[0]
        assert sample[bus:bus + 4] == b"BUS0"
        ram = bus + 8
        sample[ram + 0x4BE1] = 2
        who = sample[ram + 0x4860]
        struct.pack_into("<I", sample, ram + 0x4110 + 0x6C * who + 0x20, 256)
        party = sample[:cpu] + sample[bus:end] + sample[cpu:bus] + sample[end:]
        slot.write_bytes(party)
        sample[ram + 0x4BE2] = 1
        auto.write_bytes(sample[:-1])  # Later chapter, incomplete last section.
        env["M3_PAGES"] = str(work)
        (work / "do").write_text("m3.recap")
        run(170)
        del env["M3_PAGES"]
        require("Chapter 1" in (work / "page.txt").read_text(encoding="utf-8") and slot.read_bytes() == party,
                "title recap reads a 256 HP party at a variable offset and skips a truncated save")

        marker = b"existing autosave"
        auto.write_bytes(marker)
        # Capture the exit fade. It completes even without further input.
        run(323, "--load-state", away, "--dump-state", slot, inputs=True, window=False)
        original = slot.read_bytes()
        log = run(140, "--load-state", slot)
        require("map=14 " in log and auto.read_bytes() == marker, "command-line restore preserves autosave")
        log = run(140, script="1:load1", inputs=True)
        require("map=14 " in log and auto.read_bytes() == marker, "input replay preserves autosave")
        log = run(140, script="1:load1")
        saved = auto.read_bytes()
        require("map=14 " in log and len(saved) > 1000 and saved != original, "normal entry writes autosave")
        log = run(12, script="1:load99")
        require("savestate_loaded slot=99 " in log and "map=14 " in log, "load autosave returns to map 14")
        (slots / "autosave.tmp").mkdir()  # fail a write without changing filesystem permissions
        log = run(140, script="1:load1")
        require("autosave failed" in log and auto.read_bytes() == saved, "failed write keeps the previous state")
        require(slot.read_bytes() == original, "manual slot stays untouched")

        # Load the autosave while the theater is running an older machine.
        # Put a distinct marker in unused flash in a private copy of the live state.
        live = bytearray(away.read_bytes())
        stamp = b"current frog save"
        offset = live.index(b"SAV0") + 16384
        assert live[offset:offset + len(stamp)] == b"\xff" * len(stamp)
        live[offset:offset + len(stamp)] = stamp
        (work / "live.state").write_bytes(live)
        # A single literal run in m3pack format, from the real map 14 autosave.
        size = bytearray()
        n = len(saved)
        while n >= 128:
            size.append(128 | (n & 127))
            n >>= 7
        size.append(n)
        checksum = 2166136261
        for byte in saved:
            checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
        header = struct.pack("<4sI4HIIq", b"M3SC", 1, 14, 1, 14, 0, 0, 540, 1)
        (work / "scenes").mkdir(exist_ok=True)
        (work / "scenes" / "old.scene").write_bytes(
            header + size * 2 + saved + b"\0" + struct.pack("<I", checksum))
        env["M3_PAGES"] = str(work)
        (work / "do").write_text("m3.theater")
        after = work / "after.state"
        log = run(84, "--load-state", work / "live.state", "--dump-state", after, script="60:load99")
        del env["M3_PAGES"]
        preview, loaded, _ = log.partition("savestate_loaded slot=99 ")
        require(loaded and "map=14 " in preview, "theater played the old scene before loading the autosave")
        require(stamp in after.read_bytes(), "loading from the theater keeps the current frog save")

        # A slot taken during the battery settle period still has the old
        # cartridge's dirty flag. Loading it must not write it back on exit.
        dirty = live.index(b"SAV0") + 9  # section header, then EEPROM flag
        old = bytearray(away.read_bytes())
        old[dirty] = 1
        (slots / "state3").write_bytes(old)
        battery = work / "battery.sav"
        current = stamp.ljust(65536, b"\xff")
        battery.write_bytes(current)
        log = run(12, "--dump-state", after, script="1:load3")
        require("savestate_loaded slot=3 " in log and battery.read_bytes() == current and stamp in after.read_bytes(),
                "loading a manual slot cannot roll back a newer frog save")
        # Conversely the live machine can have a new save still waiting to flush.
        live[dirty] = 1
        (work / "pending.state").write_bytes(live)
        battery.write_bytes(b"\xff" * 65536)
        log = run(12, "--load-state", work / "pending.state", script="1:load1")
        require("savestate_loaded slot=1 " in log and stamp in battery.read_bytes(),
                "a pending frog save survives a manual restore")
        battery.write_bytes(b"\xff" * 65536)
        log = run(102, "--load-state", work / "pending.state", script="80:rewind;88:save4")
        rewound = (slots / "state4").read_bytes()
        require("rewind_loaded frame=" in log and not rewound[dirty] and
                stamp in rewound and stamp in battery.read_bytes(),
                "rewind does not replay a completed battery write")

        # Emulate the OS terminating the process during an earlier scene.
        env["M3_PAGES"] = str(work)
        (work / "do").write_text("m3.theater")
        log = run(84, "--load-state", work / "live.state", script="60:terminate")
        del env["M3_PAGES"]
        suspended = slots / "suspend.state"
        require("map=14 " in log and suspended.is_file() and stamp in suspended.read_bytes(),
                "suspending in the theater keeps the parked game")
        pending = slots / "suspend.pending"
        state = suspended.read_bytes()
        frame, = struct.unpack_from("<Q", state, state.index(b"PPU0") + 8 + 14)
        require(pending.is_file() and int(pending.read_text().splitlines()[0]) == frame,
                "the resume marker belongs to the parked frame")
        log = run(12, "--load-state", suspended)
        require("map=14 " not in log and "savestate_loaded path=" in log,
                "resuming returns to the field before the preview")
        pending.mkdir()
        log = run(35, "--load-state", away, script="20:terminate")
        require("suspend_state=FAILED" in log, "a missing resume marker reports a failed suspension")

        # Loading from inside the input pump used to charge two 16-frame
        # waits for the guest time jump. Use a wide margin for busy hosts.
        shutil.copy2(away, slots / "state2")
        for mode in ("1", "0"):
            phases = work / f"phase-{mode}.csv"
            env.update(GBARECOMP_FRAME_PHASE=str(phases), GBARECOMP_PRESENT_IN_PLACE=mode)
            log = run(75, script="1:load2;45:load2")
            with phases.open(newline="") as stream:
                rows = list(csv.DictReader(stream))
            jumps = [(a, b) for a, b in zip(rows, rows[1:]) if int(b["frame"]) < int(a["frame"])]
            require(log.count("savestate_loaded slot=2 ") == 2 and len(jumps) == 1,
                    f"restore moves guest time backwards (present in place={mode})")
            wait = sum(int(row["pacer_us"]) for row in jumps[0])
            require(wait < 200_000, f"no catch-up pause on restore ({wait} us, present in place={mode})")

        # Exercise the smooth battle renderer during a real host pause. The
        # guest stops advancing, but the window still needs a redraw per pump.
        battle = work / "battle.state"
        env["M3_FIGHT"] = "34"
        run(690, "--load-state", away, "--dump-state", battle, inputs=True, window=False)
        del env["M3_FIGHT"]
        cadence = work / "paused.csv"
        env.update(M3_SMOOTH="2", GBARECOMP_PRESENT_IN_PLACE="1",
                   GBARECOMP_PRESENT_CADENCE="1", GBARECOMP_PRESENT_CADENCE_DUMP=str(cadence))
        log = run(55, "--load-state", battle, script="26:toggle_pause;86:toggle_pause")
        with cadence.open(newline="") as stream:
            presents = len(list(csv.DictReader(stream)))
        require("battle view=HD" in log and presents >= 55 + 60,
                f"smooth battle covers guest frames and paused redraws ({presents} presents)")


if __name__ == "__main__":
    main()
