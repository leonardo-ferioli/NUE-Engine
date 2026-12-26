# Writes names/<table>.inc, one NAME(x) for each different instruction of a table of third_party/dynarmic, in the order of the table: the enumerators of ArmRow,
# ThumbRow, VfpRow and A64Op. Run it again after a change of a table:  python -I src/legacy/arm/decode/make_names.py
import pathlib
import re

here = pathlib.Path(__file__).resolve().parent
for table in ("a32_arm", "a32_thumb", "a32_vfp", "a64"):
    text = (here.parent / "third_party" / "dynarmic" / (table + ".inc")).read_text(encoding="utf-8")
    names = list(dict.fromkeys(re.findall(r"^INST\(\w+,\s*(\w+),", text, re.M)))
    lines = ["// Made by make_names.py from third_party/dynarmic/%s.inc." % table] + ["NAME(%s)" % n for n in names]
    (here / "names" / (table + ".inc")).write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
    print(table, len(names))
