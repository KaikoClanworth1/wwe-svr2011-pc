# Kaiko Recomp Guide

How the WWE SmackDown vs. Raw 2011 PC port was made, and the method we use to recompile Xbox 360 games into native PC (and Android / Switch) games.

This is a working guide, not a full reference. Details for SvR 2011 live in `port/docs/` and in the git history.

---

## 1. What "recomp" means here

An Xbox 360 game is PowerPC machine code (`default.xex`) plus its data files. An emulator interprets or JIT-compiles that code at run time. A **static recompilation** translates every function of the game's code into C++ **once, at build time**. Then it builds that C++ with a normal compiler into a native `.exe`.

What you get:

- The game's own logic, physics and AI run as native code, at full speed.
- Every game function becomes a C++ function we can **hook**: replace it, wrap it, or log it. That is how every fix and feature in the port is made.
- The console's kernel, GPU, audio and input are provided by a runtime library, not emulated hardware.

What it is not:

- Not a source port. We never have the game's source code; we work from the recompiled code and from reverse engineering.
- Not an emulator. Nothing interprets PowerPC at run time.

---

## 2. The toolchain

| Piece | What it does | Where |
|---|---|---|
| **ReXGlue SDK** (v0.10.0, patched) | Recompiler (codegen) **plus** a Xenia-derived runtime: kernel (Xam/Xbox kernel calls), file system, threads, audio, input, Xenos GPU | `recomp/rexglue-sdk` (source), `recomp/sdk/win-amd64` (prebuilt) |
| **XenosRecomp** (patched) | Translates the game's Xenos GPU shaders into HLSL / DXIL / SPIR-V for our native renderer | `recomp/XenosRecomp` |
| **plume** | Thin graphics layer (D3D12 / Vulkan) used by the native renderer | `recomp/plume` |
| **LLVM clang** | C++ compiler for the generated code and our hooks | `C:\Program Files\LLVM\bin` |
| **CMake + ninja** | Build system | `recomp/bin`, `port/CMakeLists.txt` |
| **Android NDK** | arm64 build for phones | `port/android` |
| **Switch toolchain** | NVK + plume, NSP packaging | `port/switch` |

Why ReXGlue and not XenonRecomp: XenonRecomp is codegen only. ReXGlue ships the whole runtime (kernel, GPU, audio, input), so the game can boot on day one, and we replace parts of it as we go.

We keep our SDK changes as a patch (`port/patches`) on top of the upstream version, so the SDK can be rebuilt or updated.

---

## 3. Project layout (SvR 2011)

```
Xbox 360 Iso/          the original disc image (never changed)
Extract GameFiles/     full raw extraction of the disc - read-only source for tools and mods
Game Files/            the runnable install: disc files + our exe/DLLs (the user tests here)
recomp/                SDK, XenosRecomp, plume, build tools
port/
  svr2011_manifest.toml   the recompile manifest (which xex, output, options)
  svr2011_config.toml     codegen overrides (extra functions, setjmp/longjmp, ...)
  generated/              the recompiled C++ (output of the codegen - never hand-edited)
  src/                    OUR code: hooks, features, native renderer, mod system
  launcher/               the PC launcher (Win32, C)
  modmaker/               the Mod Maker app (+ svrfmt, the game's file formats)
  android/  switch/       platform ports
  server/                 online server (GameSpy-style services, Discovery, reports)
  tools/                  Python / PowerShell tools (extract, convert, test runners)
  docs/                   research notes and plans
```

Rule: **never edit `port/generated/`.** Every change is a hook in `port/src/`.

---

## 4. Step by step: getting a 360 game to boot

1. **Extract the disc.** Pull the full file system (`default.xex` + data) into `Extract GameFiles/`. Keep the ISO untouched.
2. **Write the manifest.** Point `*_manifest.toml` at `default.xex`. Note the title ID (SvR 2011: `5451085D`).
3. **Run the codegen.** ReXGlue splits the xex into functions and writes C++ into `generated/`. Every guest function becomes `sub_XXXXXXXX(PPCContext& ctx, uint8_t* base)`, named by its guest address.
4. **Fix what the scanner misses.**
   - Functions only reached through pointers (vtables, callbacks, thread entries) are not found by the scanner. Symptom at run time: `Call to invalid or unregistered function`. Fix: dump the loaded image, scan it for code pointers (`tools/find_fptrs.py`), and add the addresses to `[functions]` in `*_config.toml`.
   - CRT tricks such as `setjmp` / `longjmp` must be declared (`setjmp_address`, `longjmp_address`), or code that longjmps will "return" into the wrong frame.
5. **Build** (`port/build.ps1`), copy the exe and DLLs into `Game Files/` (`port/deploy.ps1`), and run.
6. **First milestone: the title screen ("Press Start").** SvR 2011 reached it on day one, on the runtime's emulated GPU path.
7. **Then go native** (section 6).

---

## 5. How we change the game: hooks

Every fix and feature is a hook on a recompiled function:

```cpp
REX_EXTERN(__imp__sub_8269A8D8);          // the original, recompiled function
REX_HOOK_RAW(sub_8269A8D8) {              // our replacement - the game now calls this
  // read / change registers (ctx.r3, ctx.r4 ...) and guest memory (base + address)
  __imp__sub_8269A8D8(ctx, base);         // call the original (or don't)
  // look at the result in ctx.r3 ...
}
```

Things to know:

- **Guest memory is big-endian.** Read and write it with helpers (`Rd32`, `Wr32`, ...); never cast pointers directly.
- **Registers follow the PowerPC ABI.** Arguments are in `r3`-`r10`, the return value in `r3`, the link register (`lr`) is the caller. We often filter a hook by the caller's `lr`, so we only touch one call site.
- **Settings** are CVars (flat `key = value` in `svr2011.toml` beside the exe), read with `rex::cvar`. The launcher, the game's OPTIONS pages and the Android app all write the same keys.
- **Test aids** are environment variables (`SVR2011_TEST_*`). They are always off by default, and they let a scripted test force a state such as a match type, an attire or a full memory heap.
- **Guards, not crashes.** When a player's game hits a bad state (a damaged block, an empty slot), we check for it in the hook, log a clear line, and take the game's own safe path instead of crashing.

### Reverse engineering workflow

1. Find the function: from the crash `lr`, a string reference, a log line, or a known file format.
2. Read the generated C++ (or disassembly) for that address; work out its arguments and the structures it touches.
3. Add an env-gated **log-only** hook first, and run the game to confirm the guess.
4. Then write the real hook, with a test aid to reproduce the case on demand.
5. Write down what you learned (`port/docs/`, the commit message) - addresses are expensive to find twice.

---

## 6. The native renderer

The SDK's default path emulates the Xenos GPU. That works, but it is slow and inexact. SvR 2011 now draws **natively**: there is no emulated fallback.

How it was done:

1. **Map the game's D3D library.** The 360 XDK's Direct3D is linked into the game. We found its functions (Present, CreateVertexShader / PixelShader, Draw*, SetTexture, SetRenderTarget, Resolve, Clear, ...) and their object layouts.
2. **Capture the shaders** at the Create* calls, not from the data files: they are compressed inside the game's archives. Translate them with XenosRecomp to DXIL (D3D12) and SPIR-V (Vulkan). Several XenosRecomp fixes were needed: conditional execution, packed normals, predicate chains.
3. **Hook the draw calls** and replay them on D3D12 / Vulkan with our own pipelines, textures (a hash cache with re-checks) and render targets (resolve copies).
4. **Present** our frame through the SDK's swap path, so windowing and input stay the runtime's.
5. **Pipelines built ahead**: a shipped pipeline list plus a cache in `UserData\cache`, built in the menus so matches don't stutter.
6. Extras that the native path made possible: render scale, FSR / DLSS upscaling, MSAA, widescreen, texture packs, shadow and crowd quality, and per-platform presets.

Lessons:

- Texture fetch constants can hold virtual **or** physical addresses. Convert carefully.
- Never call expensive OS functions (such as `VirtualQuery`) per draw or per command - the game drops to 1 fps.
- Things the game reads back on the CPU (portraits, the Threads bake) must still go through a resolve the CPU can see.

---

## 7. Timing, threads and frame rate

The game's logic assumes **60 Hz steps**. Variable time steps broke physics. Our design (`port/src/frame_rate.cpp`):

- The game's world update and task manager were **re-implemented** around a fixed 60 Hz logic tick. One draw pass per frame; extra logic updates when a frame takes longer (a 30 fps setting or a slow PC).
- Input readings are repeated in extra updates, so no press is lost. Per-frame jobs that deadlock when run twice are run exactly once.
- **Online lockstep**: exactly one update per frame at 60, so two players' games stay in step. Anything that changes the simulation, even a camera setting, must be the same on both sides.
- A **watchdog** logs "world update stuck" with all guest threads' stacks, so freezes in player logs can be diagnosed.

---

## 8. Memory

The 360 had 512 MB shared memory and fixed heaps. PC mods (big models, move packs) blow past those limits. What we added:

- **Bigger heaps where safe**, and a **fallback memory** for loader files that don't fit the game's caches (with a cap, and logging of who holds what).
- **Guards at free time**: repair a block whose header was overwritten before freeing it, instead of crashing.
- Memory is the most common cause of player crashes with heavy mods. Always log enough (heap, size, caller) to diagnose a report without the player's files.

---

## 9. Platforms

- **PC (Windows)**: D3D12 (default), Vulkan or D3D11; XInput or SDL input; XAudio2 or SDL audio.
- **Android**: the same game code built for arm64 with the NDK; Vulkan only (including Turnip on Adreno); touch controls; its own launcher app. ARM memory barriers and Mali / Adreno GPU differences need care.
- **Nintendo Switch**: NVK + plume; NSP built from the PC launcher.

The rule: **one code base**. Platform differences live in small `#if` blocks or in the platform folders, never in a fork.

---

## 10. Mods and tools

The port is also a modding platform:

- **Mod formats**: `.svrmod` (a zip with `manifest.txt`) for superstars, arenas, entrances, move sets, titles, shows, backgrounds and more. Mods install into `Mods\<Kind>\<id>` and are served to the game by an archive overlay. The game's files are never changed.
- **Mod Maker**: converts models, arenas and moves from other games (other WWE titles on 360 and PS2) and from FBX, with checks ("doctor") before install.
- **Discovery**: an online catalog to share mods.
- **The golden rule**: no game or DLC content in our repo or releases. Converters work from the player's own discs.

---

## 11. Testing

- Tests run **hidden and muted**, with **scripted input only** - never the user's mouse or keyboard - on their own CPU cores.
- `svrtest` (in `port/tools`) boots straight into a match, menu or page, runs a script, takes screenshots (PNG) and collects the log. Two shared test folders (`game`, `game2`) are handed out one at a time.
- **No live server contact in tests**: a private loopback server is used for online and report tests.
- Phones: tests run on the real device (adb), backing up and restoring the player's install.
- Every fix needs proof: a log line, a screenshot, or a before/after run. "It builds" is not proof.

---

## 12. Releases and player reports

- Players send reports from the launcher, the game or the Mod Maker. Reports carry logs, crash dumps and setup files (never passwords).
- Triage: read the crash `lr` and the log, reproduce with test aids, fix in a hook, and reply. Fixes are called **potential** until the player confirms.
- A release is built from a clean copy of `main`, tested in a fresh folder (PC and phone), then published with release notes. The launcher and the app update themselves.

---

## 13. Doing this for another Xbox 360 game - checklist

1. Extract the disc; keep the ISO read-only.
2. Set up a ReXGlue project (manifest + config), codegen, and build.
3. Chase "unregistered function" errors with a pointer scan until it boots to the title screen.
4. Get input, audio and saves working on the runtime's defaults.
5. Map the game's linked D3D library; capture and translate its shaders; build a native renderer.
6. Find the main loop and timing; decide on fixed-step logic before touching the frame rate.
7. Add logging, a crash reporter and a watchdog early - you will need them for player reports.
8. Build a scripted test runner (boot to a state, take shots, collect logs) before adding features.
9. Then: settings pages, a launcher, mods, online - each as hooks, never by editing generated code.

---

*Kaiko Recomp - written for the SvR 2011 PC port. Keep it short and true; add a line when we learn something worth not learning twice.*
