# Object table

Generates `src/hd2d/props_data.hpp` (outlines and places, no artwork).

1. Build `dump4.cpp` with `-I ../../src/hd2d` and run `dump4 <rom> idx`: palette indices, attributes and tiles of every map.
2. `obj.py` lists connected pieces; `L.pkl` is the sorted list the numbers in `temps.py` refer to.
3. `manual.py` names objects by map and box, with a cutting rule (see `cut()` in `cut.py`). `blds.py` holds the houses.
4. `python run.py` finds every copy on every map; `python export.py` writes the table.
5. `python trim.py` puts right the few outlines that color alone cannot tell apart, in the finished table (reads `idx`).
