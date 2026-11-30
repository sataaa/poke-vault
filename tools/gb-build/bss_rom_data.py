#!/usr/bin/env python3
"""Equivalent of the unpublished gb-recompiled tools/bss_rom_data.py used by
GB-Recomp/<game>/tools/regen.sh step 4: turn the embedded const ROM array in
<game>_rom.c into a writable, zero-initialised BSS array (the asset loader
fills it from the user's ROM at boot), and drop the const from the extern in
<game>.c. Afterwards the generated C contains no ROM bytes."""
import re, sys
rom_c, game_c = sys.argv[1], sys.argv[2]
s = open(rom_c).read()
m = re.search(r"const uint8_t (\w+__rom_data)\[(\d+)\] = \{.*?\};\n", s, re.S)
if not m:
    sys.exit("rom_data array not found (already BSS-ified?)")
s = s[:m.start()] + f"uint8_t {m.group(1)}[{m.group(2)}];\n" + s[m.end():]
open(rom_c, "w").write(s)
g = open(game_c).read()
g2 = g.replace(f"extern const uint8_t {m.group(1)}[];", f"extern uint8_t {m.group(1)}[];")
open(game_c, "w").write(g2)
print(f"{rom_c}: {m.group(1)}[{m.group(2)}] -> BSS; extern fixed: {g != g2}")
