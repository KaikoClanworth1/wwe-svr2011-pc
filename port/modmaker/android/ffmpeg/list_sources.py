#!/usr/bin/env python3
"""The Mod Maker on Android: which FFmpeg files to compile, read from FFmpeg's own Makefiles.

There is no make on the build PC, and CMake builds the ffmpeg program (android/CMakeLists.txt). After
configure_ffmpeg.sh has written config.h into the FFmpeg copy, this reads each library's Makefile (and its aarch64
one) the way make would - OBJS, OBJS-$(CONFIG_X) / OBJS-$(HAVE_X) with X looked up in config.h - and writes
mm_sources.cmake beside config.h: the list of .c files, the preprocessor flags configure chose, and ffversion.h.

usage: list_sources.py <ffmpeg copy>
"""
import os
import re
import sys

LIBS = ["libavutil", "libavcodec", "libavformat", "libavfilter", "libavdevice", "libswresample", "libswscale"]
PROGRAM = ["fftools/cmdutils.c", "fftools/ffmpeg.c", "fftools/ffmpeg_opt.c", "fftools/ffmpeg_filter.c", "fftools/ffmpeg_hw.c"]
# (arch.mak: these groups join OBJS when the CPU feature is on; with --disable-asm all are off)
FEATURE_GROUPS = {"ARMV5TE": "HAVE_ARMV5TE", "ARMV6": "HAVE_ARMV6", "ARMV8": "HAVE_ARMV8", "VFP": "HAVE_VFP", "NEON": "HAVE_NEON"}


def config(src):
    on = {}
    for line in open(os.path.join(src, "config.h"), encoding="utf-8", errors="replace"):
        m = re.match(r"#define\s+((?:CONFIG|HAVE|ARCH)_\w+)\s+(\d+)", line)
        if m:
            on[m.group(1)] = m.group(2) != "0"
    return on


def makefile_vars(path, on, out):
    """NAME += items / NAME-$(COND) += items / NAME = items, continuation lines joined; conditions resolved."""
    if not os.path.exists(path):
        return
    text = open(path, encoding="utf-8", errors="replace").read().replace("\\\n", " ")
    for line in text.split("\n"):
        line = line.split("#", 1)[0].strip()
        m = re.match(r"^([A-Za-z0-9_]+(?:-[A-Za-z0-9_]+)*)((?:-\$\([A-Za-z0-9_]+\))*)\s*(\+?=|:=)\s*(.*)$", line)
        if not m:
            continue
        name, conds, _, items = m.groups()
        ok = all(on.get(c, False) for c in re.findall(r"\$\((\w+)\)", conds))
        if conds and not ok:
            continue
        key = name + ("-yes" if conds else "")
        out.setdefault(key, []).extend(items.split())


def sources(src, lib, on):
    v = {}
    makefile_vars(os.path.join(src, lib, "Makefile"), on, v)
    makefile_vars(os.path.join(src, lib, "aarch64", "Makefile"), on, v)
    objs = v.get("OBJS", []) + v.get("OBJS-yes", [])
    for group, feature in FEATURE_GROUPS.items():
        if on.get(feature, False):
            objs += v.get(group + "-OBJS", []) + v.get(group + "-OBJS-yes", [])
    files, missing = [], []
    for o in dict.fromkeys(objs):
        if not o.endswith(".o") or "$" in o:
            continue
        stem = os.path.join(lib, o[:-2])
        for ext in (".c", ".S"):
            if os.path.exists(os.path.join(src, stem + ext)):
                files.append((stem + ext).replace("\\", "/"))
                break
        else:
            missing.append(o)
    return files, missing


def main():
    src = os.path.abspath(sys.argv[1])
    on = config(src)
    files = []
    for lib in LIBS:
        if not on.get("CONFIG_" + lib[3:].upper(), False):
            continue
        got, missing = sources(src, lib, on)
        print(f"{lib}: {len(got)} files" + (f"; no source found for {missing}" if missing else ""))
        files += got
    files += PROGRAM
    # (the flags configure put into the Makefiles' CPPFLAGS: -D... only)
    defs = []
    mak = os.path.join(src, "ffbuild", "config.mak")
    for line in open(mak, encoding="utf-8", errors="replace"):
        if line.startswith("CPPFLAGS="):
            defs = [d[2:] for d in line.split("=", 1)[1].split() if d.startswith("-D")]
        elif line.startswith("COMPAT_OBJS="):  # (what the C library lacks or gets wrong: compat/strtod.c ...)
            for o in line.split("=", 1)[1].split():
                if o.endswith(".o") and os.path.exists(os.path.join(src, "compat", o[:-2] + ".c")):
                    files.append("compat/" + o[:-2] + ".c")
    with open(os.path.join(src, "libavutil", "ffversion.h"), "w", newline="\n") as f:
        f.write('/* (written by list_sources.py: make would write it from git) */\n#ifndef AVUTIL_FFVERSION_H\n#define AVUTIL_FFVERSION_H\n'
                '#define FFMPEG_VERSION "4.4-svr2011-modmaker"\n#endif\n')
    with open(os.path.join(src, "mm_sources.cmake"), "w", newline="\n") as f:
        f.write("# written by port/modmaker/android/ffmpeg/list_sources.py from FFmpeg's Makefiles and config.h\n")
        f.write("set(MM_FFMPEG_DEFS " + " ".join(defs) + ")\n")
        f.write("set(MM_FFMPEG_FILES\n" + "".join(f"    {x}\n" for x in files) + ")\n")
    print(f"{len(files)} files in all -> mm_sources.cmake; flags: {' '.join(defs)}")


if __name__ == "__main__":
    main()
