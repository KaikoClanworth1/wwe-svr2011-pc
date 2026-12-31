# Building from source

The recompiled game code is **generated on your machine from your own disc**. It isn't stored here.

**You need:**

- **Windows 10 or 11**, 64-bit.
- **LLVM** (`clang`, `clang++` and `llvm-rc`) in `C:\Program Files\LLVM\bin`.
- **CMake 3.25** or newer, and **Ninja**.
- **Git** and **Python 3** with Pillow: run `pip install pillow`.
- **PowerShell**.

**Steps** (run them from the repository root):

1. Get the **ReXGlue SDK** source into `recomp\rexglue-sdk`, at the commit this port was built against (its v0.10.0 release commit):
   ```bash
   git clone https://github.com/rexglue/rexglue-sdk recomp/rexglue-sdk
   ```
   ```bash
   git -C recomp/rexglue-sdk checkout c94f5ebdcb3c9d1a460ca48e04f9758448f8d518
   ```
   ```bash
   git -C recomp/rexglue-sdk submodule update --init --recursive
   ```
2. Apply this port's runtime fixes to the SDK:
   ```bash
   git -C recomp/rexglue-sdk apply ../../port/patches/rexglue-sdk-svr2011.patch
   git -C recomp/rexglue-sdk apply ../../port/patches/rexglue-sdk-alertable-wait.patch
   ```
   And get **plume** (the graphics layer the native renderer draws through) into `recomp\plume`, with this port's additions:
   ```bash
   git clone --recursive https://github.com/renderbag/plume.git recomp/plume
   ```
   ```bash
   git -C recomp/plume checkout d72379344dacd3dbf9f810f92ddc87e6de1845b1
   ```
   ```bash
   git -C recomp/plume submodule update --init --recursive
   ```
   ```bash
   git -C recomp/plume apply ../../port/patches/plume-svr2011.patch
   ```
3. Get the **ReXGlue codegen tool**: download `rexglue-sdk-0.10.0-win-amd64.zip` from the [ReXGlue releases](https://github.com/rexglue/rexglue-sdk/releases/tag/v0.10.0) and unzip it into `recomp\sdk\win-amd64`.
4. Put **`ninja.exe`** in `recomp\bin`, or anywhere on your `PATH`.
5. Copy **`default.xex`** from your disc (or from an install made by the launcher) into `port\assets\`.
6. Optionally, make the **program icon** from your game files:
   ```bash
   python port/tools/make_icon.py "path/to/your/game folder"
   ```
7. **Generate** the C++ code from your `default.xex` (about a minute):
   ```bash
   cd port && ../recomp/sdk/win-amd64/bin/rexglue.exe codegen svr2011_manifest.toml
   ```
8. **Build** (the first build takes a while):
   ```bash
   powershell -ExecutionPolicy Bypass -File port/build.ps1
   ```
9. Optionally, the **native renderer's shaders**: they're converted from the game's own shaders as it creates them (a capture build, then `port/tools/convert_shaders.py`, which makes DXIL for Direct3D 12 and SPIR-V for Vulkan; see `port/docs/native_renderer_phase2.md`). The game needs them to draw.
10. **Make a release zip**, with no game data in it, then install it with its launcher as in [the README](../README.md#install-in-3-steps):
   ```bash
   powershell -ExecutionPolicy Bypass -File port/tools/package.ps1
   ```

**Android:** the same code cross-compiled for arm64 with the Android NDK, drawn with the Vulkan renderer. You need JDK 17 and the Android SDK command-line tools with `ndk;30.0.16248370`, `build-tools;36.1.0` and `platforms;android-36`. Set `JAVA_HOME` and `ANDROID_HOME` if they're not in `D:\Android`. Gradle isn't needed. Build the SDK for Windows first (step 8, which makes the `rexglue.exe` code generator), then run:
```bash
python port/tools/build_apk.py
```
This makes `port/out/android/SvR2011.apk`, which holds no game data. The package script ships it beside the launcher as `Android\SvR2011.apk`, and on its own as `SvR2011-Android-v<version>.apk` for the release. The launcher's **Setup → Android** puts it next to a zip of the installed game. On first start, the app installs that zip into the phone's `games` folder.

**Repository layout:**

| Path | What's there |
|---|---|
| `port/src/` | The PC side: the app, audio, input, saves, DLC, menus, the graphics page, entrance music and movies, the extra logos, crash reports and the native renderer. |
| `port/launcher/` | The Win32 launcher (Play, Settings, Saves, Roster, Mods, Setup and more), including the Bink movie encoder and the Android packager. |
| `port/android/` | The Android app's manifest, icons and Java activities (the game runs in SDL's activity). |
| `port/patches/` | Fixes to the ReXGlue SDK's runtime that this game needs. |
| `port/tools/` | Build, packaging and analysis scripts, and the background test harness. |
| `port/svr2011_manifest.toml`, `port/svr2011_config.toml` | The codegen project and its per-game settings. |
