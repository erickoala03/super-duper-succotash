#!/usr/bin/env python3
"""A minimal CHIP-8 assembler, just big enough for assets/catch.asm. usage: chip8asm.py in.asm out.ch8"""
import sys, re
def lines(p):
    for l in open(p):
        l = l.split(";")[0].strip()
        while (m := re.match(r"(\w+):\s*", l)): yield ("label", m[1]); l = l[m.end():]
        if l: op, _, a = l.partition(" "); yield (op.upper(), [x.strip() for x in a.split(",")] if a.strip() else [])
prog = list(lines(sys.argv[1])); labels = {}; pc = 0x200
for k, a in prog:
    if k == "label": labels[a] = pc
    else: pc += len(a) if k == "DB" else 2
def num(x): return labels[x] if x in labels else int(x, 0)
def reg(x): m = re.fullmatch(r"[Vv]([0-9A-Fa-f])", x); return int(m[1], 16) if m else None
out = bytearray()
for k, a in prog:
    if k == "label": continue
    if k == "DB": out += bytes(num(x) for x in a); continue
    r = [reg(x) for x in a]; X = (r[0] or 0) << 8 if a else 0
    def rr(n): return 0x8000 | X | r[1] << 4 | n
    if   k == "CLS": w = 0x00E0
    elif k == "RET": w = 0x00EE
    elif k == "JP": w = 0x1000 | num(a[0])
    elif k == "CALL": w = 0x2000 | num(a[0])
    elif k == "SE": w = 0x5000 | X | r[1] << 4 if r[1] is not None else 0x3000 | X | num(a[1])
    elif k == "SNE": w = 0x9000 | X | r[1] << 4 if r[1] is not None else 0x4000 | X | num(a[1])
    elif k == "ADD" and a[0] == "I": w = 0xF01E | r[1] << 8
    elif k == "ADD": w = rr(4) if r[1] is not None else 0x7000 | X | num(a[1]) & 255
    elif k == "SUB": w = rr(5)
    elif k == "RND": w = 0xC000 | X | num(a[1])
    elif k == "DRW": w = 0xD000 | X | r[1] << 4 | num(a[2])
    elif k == "SKP": w = 0xE09E | X
    elif k == "SKNP": w = 0xE0A1 | X
    elif k == "LD":
        d, s = a
        if d == "I": w = 0xA000 | num(s)
        elif d == "DT": w = 0xF015 | r[1] << 8
        elif d == "F": w = 0xF029 | r[1] << 8
        elif d == "B": w = 0xF033 | r[1] << 8
        elif s == "DT": w = 0xF007 | X
        elif s == "K": w = 0xF00A | X
        elif s == "[I]": w = 0xF065 | X
        elif r[1] is not None: w = rr(0)
        else: w = 0x6000 | X | num(s) & 255
    else: sys.exit(f"unknown op {k}")
    out += w.to_bytes(2, "big")
open(sys.argv[2], "wb").write(out)
