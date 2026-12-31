"""Builds the Mod Maker's own Android app (F:\\SvR2011 Work\\modmaker_android\\out\\apk\\SvR2011-ModMaker.apk) without Gradle.

  python tools/build_modmaker_apk.py --keystore <file outside the repo> [--skip-native] [--jobs N]

Its own app beside the game's (package io.github.kaikoclanworth1.svr2011.modmaker; the user, 29 Dec 2026): nothing
here touches tools/build_apk.py, the game's APK or its key. Native code: port/modmaker/android/CMakeLists.txt with the
NDK (libmodmaker.so with SDL3 static and OpenGL ES). Java: port/modmaker/android/java and SDL's own activity classes
from the SDK's SDL (the version the native SDL expects). Tools as build_apk.py: aapt2, javac, d8, zipalign, apksigner.

The signing key is NEVER in the repo or a package: --keystore names it. A key that does not exist is created there
and its place printed - that is a test key. An app that leaves this PC needs the release key and its second copy
(lost key = no updates for players); see docs / Main.

Build rules of this project: cores 12-15 and few jobs, through the build coordinator; TEMP on F:.
"""

import argparse
import os
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

PORT = Path(__file__).resolve().parent.parent
ROOT = PORT.parent
# recomp/ (the SDK, ninja) is not in git: a worktree has none of its own and uses the main checkout's.
RECOMP = ROOT / "recomp"
if not RECOMP.exists():
    _common = subprocess.run(["git", "-C", str(PORT), "rev-parse", "--git-common-dir"], capture_output=True, text=True).stdout.strip()
    RECOMP = (Path(_common) if Path(_common).is_absolute() else PORT / _common).resolve().parent / "recomp"
SDK_DIR = RECOMP / "rexglue-sdk"
ANDROID = Path(os.environ.get("ANDROID_HOME", r"D:\Android\sdk"))
JAVA = Path(os.environ.get("JAVA_HOME", r"D:\Android\jdk17"))
NDK = ANDROID / "ndk" / "30.0.16248370"
BUILD_TOOLS = ANDROID / "build-tools" / "36.1.0"
PLATFORM_JAR = ANDROID / "platforms" / "android-36" / "android.jar"
LLVM = NDK / "toolchains" / "llvm" / "prebuilt" / "windows-x86_64"
SRC = PORT / "modmaker" / "android"
# Build output: on F: by default, not in the repo on D: (a slow disk the test games read from - build coordinator,
# 29 Dec 2026). --work changes it.
WORK = Path(r"F:\SvR2011 Work\modmaker_android\out")
NATIVE = WORK / "build"
OUT = WORK / "apk"
MIN_FREE_GB = 10  # (the coordinator's line: no start below it)
KEY_PASS = "svr2011modmaker"  # (a test key's; the release key's is given with --key-pass-env)


def run(*args, **kw):
    print(">", " ".join(str(a) for a in args), flush=True)
    subprocess.run([str(a) for a in args], check=True, **kw)


def version():
    v = (PORT / "VERSION.txt").read_text().strip()
    parts = [int(x) for x in v.split(".")] + [0, 0, 0]
    major, minor, patch, fix = parts[:4]
    return v, (major * 10000 + minor * 100 + patch) * 10 + fix  # (the game's scheme since 2.1.4.1)


def commit():
    try:
        return subprocess.run(["git", "-C", str(PORT), "rev-parse", "--short=8", "HEAD"], check=True,
                              capture_output=True, text=True).stdout.strip()
    except Exception:
        return "unknown"


def free_commit_gb():
    """Free virtual memory as Win32_OperatingSystem.FreeVirtualMemory counts it (GB); 0 = unknown."""
    try:
        import ctypes

        class MemoryStatus(ctypes.Structure):
            _fields_ = [("dwLength", ctypes.c_ulong), ("dwMemoryLoad", ctypes.c_ulong),
                        ("ullTotalPhys", ctypes.c_ulonglong), ("ullAvailPhys", ctypes.c_ulonglong),
                        ("ullTotalPageFile", ctypes.c_ulonglong), ("ullAvailPageFile", ctypes.c_ulonglong),
                        ("ullTotalVirtual", ctypes.c_ulonglong), ("ullAvailVirtual", ctypes.c_ulonglong),
                        ("ullAvailExtendedVirtual", ctypes.c_ulonglong)]
        m = MemoryStatus()
        m.dwLength = ctypes.sizeof(m)
        ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m))
        return m.ullAvailPageFile / 2**30
    except Exception:
        return 0


# ---- the converters' Python: python.org's own Android build and numpy's own Android wheel, as downloaded (the
# user's yes, 30 Dec 2026, in Main's chat). Nothing is fetched here: without the two files the app is built without
# converters and says so.
PY_TAR = "python-3.14.8-aarch64-linux-android.tar.gz"
NUMPY_WHL = "numpy-2.6.0-cp314-cp314-android_24_arm64_v8a.whl"
PY_LEFT_OUT = ("test", "idlelib", "tkinter", "turtledemo", "ensurepip", "__pycache__", "site-packages")
PY_LIBS = ("libpython3.14.so", "libcrypto_python.so", "libssl_python.so", "libsqlite3_python.so")


def python_prefix(downloads):
    """The package's prefix folder, unpacked once beside the downloads; None when the package is not there."""
    tar = downloads / PY_TAR
    if not tar.exists() or not (downloads / NUMPY_WHL).exists():
        return None
    prefix = downloads.parent / "py314" / "prefix"
    if not (prefix / "lib" / "libpython3.14.so").exists():
        import tarfile
        print(f"unpacking {tar.name} ...")
        with tarfile.open(tar) as t:
            members = [m for m in t.getmembers() if m.name.lstrip("./").startswith("prefix/") and (m.isfile() or m.isdir())]
            t.extractall(downloads.parent / "py314", members=members, filter="data")
    return prefix


PILLOW_MODULES = ("_imaging", "_imagingmath", "_imagingmorph")


def pillow_source(downloads):
    """Pillow's unpacked source (src/pillow/pillow-12.3.0 beside the downloads), or None."""
    src = downloads.parent / "src" / "pillow" / "pillow-12.3.0"
    return src if (src / "setup.py").exists() else None


def vgmstream_sources(downloads):
    """vgmstream, libvorbis and libogg, unpacked beside the downloads (src/...), or None when one is missing."""
    src = downloads.parent / "src"
    got = {"vgmstream": src / "vgmstream" / "vgmstream-r2117", "vorbis": src / "libvorbis" / "libvorbis-1.3.7",
           "ogg": src / "libogg" / "libogg-1.3.6"}
    return got if all((p / "COPYING").exists() for p in got.values()) else None


def python_assets(prefix, downloads, out, pillow=None):
    """python.zip (standard library, lib-dynload, numpy), tools.zip (the converters) and their stamp, in `out`."""
    import hashlib
    out.mkdir(parents=True, exist_ok=True)
    std = prefix / "lib" / "python3.14"
    with zipfile.ZipFile(out / "python.zip", "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        for f in sorted(std.rglob("*")):
            rel = f.relative_to(std)
            if not f.is_file() or any(p in PY_LEFT_OUT for p in rel.parts) or rel.parts[0].startswith("config-"):
                continue
            z.write(f, "lib/python3.14/" + rel.as_posix())
        with zipfile.ZipFile(downloads / NUMPY_WHL) as whl:
            for info in whl.infolist():
                parts = info.filename.split("/")
                if info.is_dir() or "tests" in parts[:-1]:
                    continue
                z.writestr("lib/python3.14/site-packages/" + info.filename, whl.read(info))
        if pillow:  # (PIL: its Python files from the source, its three modules from this build)
            for f in sorted((pillow / "src" / "PIL").glob("*.py")):
                z.write(f, "lib/python3.14/site-packages/PIL/" + f.name)
            # (its name and version for importlib.metadata: the Mod Maker's tools line reads them)
            z.writestr("lib/python3.14/site-packages/pillow-12.3.0.dist-info/METADATA",
                       "Metadata-Version: 2.1\nName: pillow\nVersion: 12.3.0\n")
            for m in PILLOW_MODULES:
                name = m + ".cpython-314-aarch64-linux-android.so"
                stripped = out / name
                run(LLVM / "bin" / "llvm-strip.exe", "--strip-unneeded", "-o", stripped, NATIVE / "pillow" / name)
                z.write(stripped, "lib/python3.14/site-packages/PIL/" + name)
                stripped.unlink()
    tools = PORT / "tools"
    with zipfile.ZipFile(out / "tools.zip", "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
        for pattern in ("*.py", "*.json", "hctp/*.py", "hctp/mot/*.py", "sym/*.py", "data/**/*"):
            for f in sorted(tools.glob(pattern)):
                if f.is_file() and "__pycache__" not in f.parts:
                    z.write(f, f.relative_to(tools).as_posix())
    h = hashlib.sha256()
    for name in ("python.zip", "tools.zip"):
        h.update((out / name).read_bytes())
    (out / "tools_stamp.txt").write_text(h.hexdigest())
    # (the licence texts, for the app's notices)
    lic = {"Python (PSF licence)": std / "LICENSE.txt"}
    text = "".join(f"\n\n==== {k} ====\n\n" + v.read_text(encoding="utf-8", errors="replace") for k, v in lic.items() if v.exists())
    with zipfile.ZipFile(downloads / NUMPY_WHL) as whl:
        for info in whl.infolist():
            if "dist-info/" in info.filename and "LICENSE" in info.filename.upper():
                text += f"\n\n==== numpy: {info.filename} ====\n\n" + whl.read(info).decode("utf-8", errors="replace")
    if pillow and (pillow / "LICENSE").exists():
        text += "\n\n==== Pillow (MIT-CMU) ====\n\n" + (pillow / "LICENSE").read_text(encoding="utf-8", errors="replace")
    (out / "python_licences.txt").write_text(text, encoding="utf-8")


# ---- the converters' ffmpeg program: our copy of the SDK's FFmpeg 4.4 with LAME (both LGPL). FFmpeg's configure
# refuses a source path with spaces, and the work folder has one ("SvR2011 Work"): the sources are reached through
# FFMPEG_LINK, a folder link without spaces to <work folder>\src.
FFMPEG_LINK = Path(r"F:\mmsrc")
FF = {"lame": None, "ffmpeg": None}  # (set in main: LAME's source; the configured FFmpeg copy)
SH = Path(r"C:\Program Files\Git\usr\bin\sh.exe")


def ffmpeg_inputs(downloads):
    src = downloads.parent / "src"
    lame = src / "lame" / "lame-3.100"
    FF["lame"] = lame if (lame / "libmp3lame" / "lame.c").exists() else None
    copy = FFMPEG_LINK / "ffmpeg" / "FFmpeg-4.4"
    FF["ffmpeg"] = copy if FF["lame"] and (copy / "mm_sources.cmake").exists() else None


def configure_ffmpeg(jobs, low, affinity, env):
    """Once: LAME's library, then FFmpeg's own configure on the copy, then the file list for CMake."""
    copy = FFMPEG_LINK / "ffmpeg" / "FFmpeg-4.4"
    if not FF["lame"] or not (copy / "configure").exists():
        sys.exit(f"no LAME source, or no FFmpeg copy at {copy} (is the link {FFMPEG_LINK} there?)")
    start = ["cmd", "/c", "start", "", "/affinity", affinity, *(["/low"] if low else []), "/b", "/wait"]
    run(*start, "cmake", "--build", NATIVE, "--target", "mm_mp3lame", "-j", str(jobs), env=env)
    stage = FFMPEG_LINK / "lame_cfg"
    (stage / "include" / "lame").mkdir(parents=True, exist_ok=True)
    (stage / "lib").mkdir(parents=True, exist_ok=True)
    shutil.copy2(FF["lame"] / "include" / "lame.h", stage / "include" / "lame" / "lame.h")
    shutil.copy2(NATIVE / "libmm_mp3lame.a", stage / "lib" / "libmp3lame.a")
    # (configure's own temp files: a folder without spaces too - it writes "$TMPDIR/..." unquoted)
    cfg_tmp = FFMPEG_LINK / "cfg_tmp"
    cfg_tmp.mkdir(exist_ok=True)
    cfg_env = dict(env, TMPDIR=cfg_tmp.as_posix(), TEMP=cfg_tmp.as_posix(), TMP=cfg_tmp.as_posix())
    run(*start, SH, (SRC / "ffmpeg" / "configure_ffmpeg.sh").as_posix(), copy.as_posix(), stage.as_posix(), env=cfg_env)
    if not (copy / "ffbuild" / "config.mak").exists():
        sys.exit("FFmpeg's configure did not finish (ffbuild/config.log in the copy says why): nothing more is done")
    run(sys.executable, SRC / "ffmpeg" / "list_sources.py", copy)


def build_native(jobs, version_name, low, prefix=None, pillow=None, vgm=None, affinity="F000", configure_ff=False):
    env = dict(os.environ)
    env["PATH"] = str(RECOMP / "bin") + os.pathsep + env["PATH"]  # ninja
    run("cmake", "-S", SRC, "-B", NATIVE, "-G", "Ninja",
        f"-DCMAKE_TOOLCHAIN_FILE={(NDK / 'build/cmake/android.toolchain.cmake').as_posix()}",
        "-DANDROID_ABI=arm64-v8a", "-DANDROID_PLATFORM=android-29", "-DANDROID_STL=c++_shared",
        "-DCMAKE_BUILD_TYPE=Release", f"-DREXSDK_DIR={SDK_DIR.as_posix()}",
        f"-DMM_VERSION={version_name}", f"-DMM_COMMIT={commit()}",
        f"-DMM_PYTHON_PREFIX={prefix.as_posix() if prefix else ''}",
        f"-DMM_PILLOW_SRC={pillow.as_posix() if pillow else ''}",
        f"-DMM_VGMSTREAM_SRC={vgm['vgmstream'].as_posix() if vgm else ''}", f"-DMM_VORBIS_SRC={vgm['vorbis'].as_posix() if vgm else ''}",
        f"-DMM_OGG_SRC={vgm['ogg'].as_posix() if vgm else ''}",
        f"-DMM_LAME_SRC={FF['lame'].as_posix() if FF['lame'] else ''}",
        f"-DMM_FFMPEG_SRC={FF['ffmpeg'].as_posix() if FF['ffmpeg'] else ''}", env=env)
    if configure_ff:
        configure_ffmpeg(jobs, low, affinity, env)
        print("FFmpeg is configured. Run the script again without --configure-ffmpeg to build it into the app.")
        sys.exit(0)
    # Cores 12-15 only (affinity F000); --low: below the games' priority. Started by this script itself, held back
    # until its cores are set (the compilers inherit both): its exit code is the build's. ("cmd /c start /wait"
    # handed back no failure, and asking ninja -n afterwards showed only "Re-running CMake" - a failed link was
    # packed over, 30 Dec 2026.)
    targets = ["modmaker", "svrmod", "mmcodecprobe"] + (["mmpython"] if prefix else []) + (list(PILLOW_MODULES) if pillow else []) + \
        (["vgmstream"] if vgm else []) + (["ffmpeg"] if FF["ffmpeg"] else [])
    # (never beside another chat's compiler: the rule of the shared PC; 30 Dec 2026 I read the count and went on)
    others = subprocess.run(["tasklist", "/fo", "csv", "/nh"], capture_output=True, text=True).stdout.lower()
    busy = sorted({n for n in ("ninja.exe", "clang.exe", "clang++.exe", "clang-cl.exe", "cl.exe", "link.exe", "lld-link.exe") if '"%s"' % n in others})
    if busy and not os.environ.get("MM_BUILD_BESIDE"):
        sys.exit("another build is running (%s): nothing started. Wait for it, or ask for a slot." % ", ".join(busy))
    cmd = ["cmake", "--build", str(NATIVE), "--target", *targets, "-j", str(jobs)]
    print(">", " ".join(cmd), "(affinity %s%s)" % (affinity, ", low" if low else ""), flush=True)
    import ctypes
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    k32.SetProcessAffinityMask.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
    p = subprocess.Popen(cmd, env=env, creationflags=0x00000004 | (0x00000040 if low else 0))  # CREATE_SUSPENDED | IDLE_PRIORITY_CLASS
    if not k32.SetProcessAffinityMask(int(p._handle), int(affinity, 16)):
        p.kill()
        sys.exit("could not set the build's cores (%s)" % affinity)
    ntdll = ctypes.WinDLL("ntdll")
    ntdll.NtResumeProcess.argtypes = [ctypes.c_void_p]
    ntdll.NtResumeProcess(int(p._handle))
    if p.wait() != 0:
        sys.exit("the build FAILED (see the lines above): nothing is packed")


def main():
    global WORK, NATIVE, OUT
    ap = argparse.ArgumentParser()
    ap.add_argument("--python-dir", default="", help="where python.org's Android package and numpy's Android wheel lie (default: beside the output, py314_dl)")
    ap.add_argument("--keystore", required=True, help="the signing key, outside the repo (made there if missing: a test key)")
    ap.add_argument("--key-pass-env", default="", help="environment variable with the key's password (release key)")
    ap.add_argument("--skip-native", action="store_true", help="package the last native build")
    ap.add_argument("--debuggable", action="store_true", help="test builds: adb run-as reaches the app's storage")
    ap.add_argument("--jobs", type=int, default=2)
    ap.add_argument("--low", action="store_true", help="compile at low priority")
    ap.add_argument("--configure-ffmpeg", action="store_true",
                    help="once: build LAME, run FFmpeg's configure on the copy and write its file list; packs nothing")
    ap.add_argument("--affinity", default="F000", help="the cores to compile on, as a hex mask (F000 = 12-15, C000 = 14-15)")
    ap.add_argument("--work", default="", help=f"build and package folder (default {WORK})")
    args = ap.parse_args()

    if args.work:
        WORK = Path(args.work).resolve()
        NATIVE, OUT = WORK / "build", WORK / "apk"
    for name in ("TEMP", "TMP", "TMPDIR"):
        if not os.environ.get(name, "").upper().startswith("F:"):
            sys.exit(f"{name} must be on F: (F:\\SvR2011 Work\\tmp\\modmaker_android)")
    if Path(r"E:\SvR2011 Work\hctp\QUIET.flag").exists():
        sys.exit("QUIET.flag is up: nothing starts")
    frozen = Path(r"G:\My Programs\Port Control\frozen.txt")
    if frozen.exists() and frozen.read_text(errors="replace").strip():
        sys.exit("Port Control has builds frozen (frozen.txt): nothing starts")
    free = free_commit_gb()
    if not args.skip_native and free and free < MIN_FREE_GB:
        sys.exit(f"only {free:.1f} GB of memory free, the line is {MIN_FREE_GB}: not started")

    keystore = Path(args.keystore).resolve()
    if PORT.parent in keystore.parents:
        sys.exit(f"the key must not lie inside the repo: {keystore}")
    key_pass = os.environ.get(args.key_pass_env, "") if args.key_pass_env else KEY_PASS
    if not key_pass:
        sys.exit(f"{args.key_pass_env} is not set")

    version_name, version_code = version()
    downloads = Path(args.python_dir) if args.python_dir else WORK.parent / "py314_dl"
    prefix = python_prefix(downloads)
    pillow = pillow_source(downloads) if prefix else None
    if prefix and not pillow:
        print("NO PILLOW in this build: its source is not unpacked beside the downloads (src/pillow/pillow-12.3.0)")
    vgm = vgmstream_sources(downloads)
    ffmpeg_inputs(downloads)
    if not FF["ffmpeg"]:
        print("NO FFMPEG in this build: LAME's source or the configured FFmpeg copy is missing (see --configure-ffmpeg)")
    if not vgm:
        print("NO VGMSTREAM in this build: vgmstream, libvorbis and libogg are not all unpacked beside the downloads (src/...)")
    if not prefix:
        print(f"NO CONVERTERS in this build: {PY_TAR} and {NUMPY_WHL} are not in {downloads}")
    if not args.skip_native:
        build_native(args.jobs, version_name, args.low, prefix, pillow, vgm, args.affinity, args.configure_ffmpeg)
    lib = NATIVE / "libmodmaker.so"
    if not lib.exists():
        sys.exit(f"no {lib}")

    if OUT.exists():
        shutil.rmtree(OUT)
    (OUT / "classes").mkdir(parents=True)

    # Resources (the game's icon for now) and the Mod Maker's own manifest.
    run(BUILD_TOOLS / "aapt2.exe", "compile", "--dir", PORT / "android" / "res", "-o", OUT / "res.zip")
    run(BUILD_TOOLS / "aapt2.exe", "link", "-o", OUT / "base.apk", "-I", PLATFORM_JAR,
        "--manifest", SRC / "AndroidManifest.xml",
        "--version-name", version_name, "--version-code", str(version_code),
        "--min-sdk-version", "29", "--target-sdk-version", "36",
        *(["--debug-mode"] if args.debuggable else []), OUT / "res.zip")

    # Java: the Mod Maker's activity and SDL's (from the same SDL source the native library was built from).
    sources = list((SRC / "java").rglob("*.java"))
    sources += list((SDK_DIR / "thirdparty" / "sdl3" / "android-project" / "app" / "src" / "main" / "java").rglob("*.java"))
    (OUT / "sources.txt").write_text("\n".join(f'"{s.as_posix()}"' for s in sources))
    run(JAVA / "bin" / "javac.exe", "-nowarn", "-Xlint:-options", "-source", "8", "-target", "8",
        "-encoding", "UTF-8", "-bootclasspath", PLATFORM_JAR,
        "-classpath", BUILD_TOOLS / "core-lambda-stubs.jar", "-d", OUT / "classes", f"@{OUT / 'sources.txt'}")
    env = dict(os.environ, JAVA_HOME=str(JAVA))
    with zipfile.ZipFile(OUT / "classes.jar", "w") as jar:
        for c in (OUT / "classes").rglob("*.class"):
            jar.write(c, c.relative_to(OUT / "classes").as_posix())
    run(BUILD_TOOLS / "d8.bat", "--release", "--min-api", "29", "--lib", PLATFORM_JAR,
        "--output", OUT, OUT / "classes.jar", env=env)

    # Native libraries without their debug info (the unstripped one stays in the build folder for crash symbols).
    (OUT / "lib").mkdir()
    libs = {"libmodmaker.so": lib, "libmspack.so": NATIVE / "libmspack.so", "libsvrmod.so": NATIVE / "libsvrmod.so",
            "libc++_shared.so": LLVM / "sysroot" / "usr" / "lib" / "aarch64-linux-android" / "libc++_shared.so"}
    if args.debuggable:  # (a test program: codec_probe.c)
        libs["libmmcodecprobe.so"] = NATIVE / "libmmcodecprobe.so"
    if vgm:
        libs["libvgmstream.so"] = NATIVE / "libvgmstream.so"
    if FF["ffmpeg"]:
        libs["libffmpeg.so"] = NATIVE / "libffmpeg.so"
    if prefix:  # (the python program - a program named like a library - and Python itself)
        libs["libmmpython.so"] = NATIVE / "libmmpython.so"
        for name in PY_LIBS:
            libs[name] = prefix / "lib" / name
        python_assets(prefix, downloads, OUT / "assets", pillow)
    for name, src in libs.items():
        run(LLVM / "bin" / "llvm-strip.exe", "--strip-unneeded", "-o", OUT / "lib" / name, src)

    with zipfile.ZipFile(OUT / "base.apk", "a", zipfile.ZIP_DEFLATED) as apk:
        apk.write(OUT / "classes.dex", "classes.dex")
        for name in libs:
            apk.write(OUT / "lib" / name, f"lib/arm64-v8a/{name}")
        notices = PORT / "dist" / "Third-party notices.txt"
        if notices.exists():
            apk.write(notices, "assets/Third-party notices.txt")
        if FF["ffmpeg"]:
            text = ("FFmpeg 4.4 (LGPL 2.1 or later), built from the copy in the SvR 2011 port's SDK with one file of ours added,\n"
                    "libavcodec/androidavcenc.c: H.264 encoding by Android's own encoder. That encoder carries the name\n"
                    "\"libx264\" for the Mod Maker's converters; it is NOT x264 and no x264 code is in this app. The changed\n"
                    "files are in the port's source, port/modmaker/android/ffmpeg/ffmpeg-4.4-modmaker.patch.\n"
                    "MP3 encoding: LAME 3.100 (LGPL).\n\n==== FFmpeg: COPYING.LGPLv2.1 ====\n\n"
                    + (FF["ffmpeg"] / "COPYING.LGPLv2.1").read_text(encoding="utf-8", errors="replace")
                    + "\n\n==== LAME: COPYING ====\n\n" + (FF["lame"] / "COPYING").read_text(encoding="utf-8", errors="replace"))
            apk.writestr("assets/FFmpeg and LAME licences.txt", text)
        if vgm:
            text = "".join(f"\n\n==== {k} ====\n\n" + (p / "COPYING").read_text(encoding="utf-8", errors="replace") for k, p in vgm.items())
            apk.writestr("assets/vgmstream, libvorbis and libogg licences.txt", text)
        if prefix:
            apk.write(OUT / "assets" / "python_licences.txt", "assets/Python, numpy and Pillow licences.txt")
            apk.write(OUT / "assets" / "tools_stamp.txt", "assets/tools_stamp.txt")
            for name in ("python.zip", "tools.zip"):  # (zips already: stored as they are)
                apk.write(OUT / "assets" / name, f"assets/{name}", compress_type=zipfile.ZIP_STORED)

    run(BUILD_TOOLS / "zipalign.exe", "-f", "-P", "16", "4", OUT / "base.apk", OUT / "aligned.apk")

    if not keystore.exists():
        keystore.parent.mkdir(parents=True, exist_ok=True)
        run(JAVA / "bin" / "keytool.exe", "-genkeypair", "-keystore", keystore, "-alias", "svr2011modmaker",
            "-keyalg", "RSA", "-keysize", "2048", "-validity", "36500",
            "-storepass", key_pass, "-keypass", key_pass, "-dname", "CN=SvR2011 Mod Maker")
        print(f"NEW SIGNING KEY made at {keystore} - a test key. Tell the user and Main where it lies.")
    apk = OUT / "SvR2011-ModMaker.apk"
    run(BUILD_TOOLS / "apksigner.bat", "sign", "--ks", keystore, "--ks-pass", f"pass:{key_pass}",
        "--out", apk, OUT / "aligned.apk", env=env)
    for tmp in ("base.apk", "aligned.apk", "res.zip", "sources.txt", "classes.jar", "classes.dex"):
        (OUT / tmp).unlink()
    print(f"{apk} ({apk.stat().st_size / 1e6:.1f} MB, version {version_name} / {version_code}, commit {commit()})")


if __name__ == "__main__":
    sys.exit(main())
