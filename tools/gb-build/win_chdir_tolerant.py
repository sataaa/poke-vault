#!/usr/bin/env python3
"""Post-generation step (local workaround, NOT an upstream patch): the generated
<game>_main.c aborts when gb_chdir_to_exe_dir() fails, and that runtime function
has no Windows branch (gb_asset_loader.c returns false on _WIN32). Make the
generated main continue; the build launches the exe with CWD = exe dir."""
import re, sys
p = sys.argv[1]; s = open(p).read()
s2, n = re.subn(r"if \(!gb_chdir_to_exe_dir\(\)\) \{\n\s*fprintf\(stderr, \"\[\w+\] chdir to exe dir failed\\n\"\);\n\s*return 1;\n\s*\}",
                "if (!gb_chdir_to_exe_dir()) {\n        fprintf(stderr, \"[gb-build] chdir to exe dir unsupported here; using CWD\\\\n\");\n    }", s)
assert n == 1, n
open(p, "w").write(s2); print(p, "patched")
