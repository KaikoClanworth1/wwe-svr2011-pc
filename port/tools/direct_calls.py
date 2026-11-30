"""Writes the header behind the SVR2011_DIRECT_CALLS build option.

Every recompiled function `name` is a weak, never-inlined alias of its body
`__imp__name`, so that a hook in port/src can take its place. That also means
no call between game functions can be inlined, with or without LTO. This header
turns calls to functions that nobody hooks into calls of the body itself:

    #define sub_826A5ED8 __imp__sub_826A5ED8

A function counts as hooked when its name stands anywhere in the scanned sources
(a hook, a call, a comment - a wide net on purpose); those keep the weak symbol
and every call to them, direct or through the function table, reaches the hook
as before. For the others `name` is still emitted, but as a STRONG symbol of the
body: code that calls one or takes its address links and gets the body - and a
hook on one that this scan missed is a duplicate symbol, so the BUILD fails
instead of the hook being skipped at run time. Mid-function hooks live inside
the bodies and are untouched.

  python tools/direct_calls.py <generated/default> <out header> <source dir>... [--touch <file>...]
The header is rewritten only when its text changes; the --touch files (CMake's
precompiled-header source, whose time CMake does not move) are then touched.
"""
import os
import re
import sys
from pathlib import Path

BS = chr(92)  # (a backslash: the macro's line continuations)
args = sys.argv[1:]
touch = []
if "--touch" in args:
    touch = args[args.index("--touch") + 1:]
    args = args[:args.index("--touch")]
gen, out = Path(args[0]), Path(args[1])
table = re.compile(r"^\s*\{ 0x[0-9A-Fa-f]+, (\w+) \},", re.M)
# (the table also lists the kernel imports, `__imp__Xam...` - the runtime's own, no bodies here - and xstart)
ours = re.compile(r"sub_[0-9A-Fa-f]{8}|__(?:save|rest)(?:gpr|fpr|vmx)\w*")
listed = list(dict.fromkeys(table.findall((gen / "svr2011_init.cpp").read_text())))
names = [n for n in listed if ours.fullmatch(n)]
others = [n for n in listed if not ours.fullmatch(n) and not n.startswith("__imp__")]  # (xstart: stays weak)
named = set()
token = re.compile(r"(?<![A-Za-z0-9_])(?:__imp__)?((?:sub_[0-9A-Fa-f]{8})|(?:__(?:save|rest)\w+))")
for root in args[2:]:
    for f in Path(root).rglob("*"):
        if f.suffix.lower() not in (".cpp", ".h", ".c", ".hpp", ".inc", ".toml", ".mm"):
            continue
        for m in token.finditer(f.read_text(encoding="utf-8", errors="replace")):
            if not m.group(0).startswith("__imp__"):
                named.add(m.group(1).lower())
direct = [n for n in names if n.lower() not in named]
kept = [n for n in names if n.lower() in named]
text = [
    "// Written by tools/direct_calls.py - do not edit. Calls to game functions nobody hooks go to their bodies.",
    f"// {len(names)} functions, {len(kept)} kept on their weak symbols (named in the port's sources).",
    "#pragma once",
    "#undef DEFINE_REX_FUNC",
    "// `name` may be one of the macros below: #name, __imp__##name and SVR_LINK_##name keep the plain name, and the",
    "// symbol `name` gets it through its assembler label. SVR_LINK_<name> is `weak, noinline,` for a function a hook",
    "// may replace and empty for the others: there `name` is a strong symbol, so a hook this list missed cannot link.",
    "#define DEFINE_REX_FUNC(name) " + BS,
    '  extern "C" void REX_JOIN(svr_sym_, name)(PPCContext& __restrict, uint8_t*) __asm__(#name) ' + BS,
    '      __attribute__((SVR_LINK_##name alias("__imp__" #name))); ' + BS,
    '  extern "C" void __imp__##name([[maybe_unused]] PPCContext& __restrict ctx, uint8_t* base)',
    "",
]
text += [f"#define SVR_LINK_{n} weak, noinline," for n in kept + others]
text += [f"#define SVR_LINK_{n}" for n in direct]
text += [f"#define {n} __imp__{n}" for n in direct]
text = "\n".join(text) + "\n"
if not out.exists() or out.read_text() != text:
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(text)
    for t in touch:
        if os.path.exists(t):
            os.utime(t)
    print(f"direct calls: {len(direct)} of {len(names)} functions called directly -> {out}")
else:
    print(f"direct calls: unchanged ({len(direct)} of {len(names)})")
