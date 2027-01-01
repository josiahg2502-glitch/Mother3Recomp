"""src/m3_ui_words.inc from tools/ui_text.json: what this port says itself, in every language."""
import json, re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LANGUAGES = ("ja", "es", "pt_BR", "de", "it", "ru", "fr")
FORMS = ("one", "few", "many", "other")
HOLE = re.compile(r"%(?:\.\d+)?[dsf]|\{\w+\}")


def quoted(text):
    out = ""
    for c in text:
        out += {"\n": "\\n", '"': '\\"', "\\": "\\\\"}.get(c) or (c if 32 <= ord(c) < 127 else "".join(f"\\{b:03o}" for b in c.encode()))
    return f'"{out}"'


def holes(text, names):
    """The places to fill as \\1, \\2, ...; numbers can only be matched by digits and are upper, \\21, \\22, ..."""
    count = 0
    def one(m):
        nonlocal count
        word = m[0]
        if word[0] == "%":
            name, number = f"%{count}", word[-1] != "s"
            count += 1
        else:
            name, number = word, word in ("{days}", "{idx}", "{total}")
        at = names.setdefault(name, len(names))
        return chr((0x11 if number else 1) + at)
    return HOLE.sub(one, text).replace("%%", "%")


def main():
    data = json.loads((ROOT / "tools/ui_text.json").read_text(encoding="utf-8"))
    words, patterns, clashes = {}, [], 0
    for e in data["entries"]:
        row = [e[l] for l in LANGUAGES]
        # Gaps around a fragment belong to where it stands.
        key = e["en"].strip()
        if not key:
            continue
        row = [w.strip() for w in row]
        if key in words and words[key] != row:
            clashes += 1
        words.setdefault(key, row)
    for e in data["composed_patterns"]:
        forms = e["en"] if isinstance(e["en"], dict) else {"other": e["en"]}
        if e["id"].startswith("recap.told."):
            words[e["en"]] = [e[l] for l in LANGUAGES]
            continue
        for english in forms.values():
            literal = HOLE.sub(" ", english)
            if not HOLE.search(english):
                one = next(k for k, v in forms.items() if v == english)
                words.setdefault(english, [e[l].get(one, e[l]["other"]) if isinstance(e[l], dict) else e[l] for l in LANGUAGES])
                continue
            if not re.search(r"[A-Za-z]{2}", literal) or literal.strip() == "and":
                continue  # nothing of its own to tell it by
            names = {}
            pattern = holes(english, names)
            row = []
            for l in LANGUAGES:
                to = e[l] if isinstance(e[l], dict) else {"other": e[l]}
                row.append([holes(to.get(f, to["other"]), names) for f in FORMS])
            patterns.append((pattern, row))
    out = ["// By tools/make_ui_words.py from tools/ui_text.json.\n", "constexpr Words kWords[] = {\n"]
    for key in sorted(words, key=lambda w: w.encode()):
        out.append(f"    {{{quoted(key)}, {{{', '.join(map(quoted, words[key]))}}}}},\n")
    out.append("};\nconstexpr Pattern kPatterns[] = {\n")
    # The longest first: what fits it says more.
    for pattern, row in sorted(patterns, key=lambda p: -len(re.sub(r"[\x01-\x1f]", "", p[0]))):
        out.append(f"    {{{quoted(pattern)}, {{{', '.join('{' + ', '.join(map(quoted, r)) + '}' for r in row)}}}}},\n")
    out.append("};\n")
    (ROOT / "src/m3_ui_words.inc").write_text("".join(out), encoding="ascii", newline="")
    print(len(words), "texts,", len(patterns), "patterns,", clashes, "with a second meaning")


if __name__ == "__main__":
    sys.exit(main())
