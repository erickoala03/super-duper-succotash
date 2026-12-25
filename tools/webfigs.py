#!/usr/bin/env python3
"""Fill the page's figures and file sizes from the real build."""
import re, glob, os
W = "build/web/"; p = W + "index.html"; s = open(p).read()
src = [f for d in ("kernel", "user", "include") for f in glob.glob(d + "/*.[chS]") if os.path.basename(f) not in ("font.h", "pieces.h", "net.h")]
loc = sum(1 for f in src for l in open(f) if l.strip() and not l.strip().startswith(("//", "#  ")))
kb = os.path.getsize("build/kernel.bin") // 1024
tests = len(re.findall(r"\bok(?:_mem)?\(", open("user/tests.c").read())) - 3  # minus two definitions and one inner call
s = re.sub(r"/\*FIGS\*/.*?/\*END\*/", repr([[f"{loc:,}", "lines of C and assembly, kernel and programs together"], [f"{kb} KB", "the whole system, programs, fonts and neural network included"], [str(tests), "tests the kernel runs on itself"], ["0", "outside libraries in the kernel or its programs"]]), s, flags=re.S)
for k, f in (("W", "v86.wasm"), ("S", "seabios.bin"), ("V", "vgabios.bin"), ("K", "kernel.bin")): s = s.replace(f"/*{k}*/0", str(os.path.getsize(f"{W}{f}.txt")))
open(p, "w").write(s); print(loc, kb, tests)
