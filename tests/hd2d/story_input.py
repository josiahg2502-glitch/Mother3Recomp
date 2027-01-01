"""Write an absolute-frame replay through the cabin rescue or into the rainy forest.

Use the resulting file as GBARECOMP_INPUT_REPLAY with a private save directory.
For the rainy return from the inn, use --start 126956 --through homecoming.
For Flint and Boney's search, use --start 137447 --through forest.
To continue through the hollow tree to the footprints, use --start 148716 --through ascent.
The cabin fight uses the boot route. The alternate rendered fight has different timing.
"""

import argparse
from pathlib import Path


# Each row ends at the checkpoint used to start the following section.
SECTIONS = [
    ("prologue", 50103), ("chapter1", 60020), ("sunshine", 72138),
    ("fireflies", 92872), ("rescue", 105475), ("escort", 111098),
    ("hot_spring", 115859), ("isaac", 126956), ("homecoming", 137447),
    ("forest", 148716), ("ascent", 153942),
]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="new replay file in a private test directory")
    checkpoints = [0] + [end for _, end in SECTIONS]
    parser.add_argument("--start", type=int, choices=checkpoints[:-1], default=0)
    parser.add_argument("--through", choices=dict(SECTIONS), default="rescue")
    args = parser.parse_args()
    end = dict(SECTIONS)[args.through]
    if args.start >= end:
        parser.error("the checkpoint must precede the end of the selected section")

    header = "# gbarecomp-keyinput-v1"
    events = {0: "0x03FF"}
    for part, _ in SECTIONS[checkpoints.index(args.start):checkpoints.index(end)]:
        source = Path(__file__).with_name(part + ".input")
        lines = source.read_text(encoding="ascii").splitlines()
        if lines[:2] != [header, "0,0x03FF"]:
            parser.error(f"invalid replay header in {source}")
        for row in lines[2:]:
            frame, keys = row.split(",")
            # A button pressed on a section boundary replaces the preceding release.
            events[int(frame)] = keys

    with args.output.open("x", encoding="ascii", newline="\n") as out:
        print(header, file=out)
        for frame, keys in sorted(events.items()):
            print(f"{frame},{keys}", file=out)
    print(f"{len(events)} events, run {end - args.start} frames")


if __name__ == "__main__":
    main()
