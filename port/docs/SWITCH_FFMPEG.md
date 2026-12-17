# FFmpeg in the Switch program: what is used, and how to change it

The Switch program contains FFmpeg 4.4 and libmspack, both under the LGPL (FFmpeg: 2.1 or later, libmspack: 2.1), linked statically: the program is one file, with no shared libraries. This page is the LGPL material for a release: the source, the build steps and the notice.

## Source

| Part | Where | Commit | Our changes |
|---|---|---|---|
| FFmpeg 4.4 | github.com/wmarti/FFmpeg (a submodule of the rexglue SDK) | `0604b46` | `port/patches/ffmpeg-switch.patch` |
| libmspack | submodule of the rexglue SDK `c94f5eb` | the SDK's | see `port/patches/rexglue-sdk-switch.patch` |

What is switched on:

- By the SDK, for the game's own sound: the decoders mp3, mp3float, wmav2, wmapro and xmaframes.
- By `port/switch/media`, for the player's music and movies:
  - decoders: aac, flac, h264, vorbis and plain PCM (u8, s16le, s24le, s32le, f32le)
  - file formats: aac, flac, mov / mp4 / m4a, mp3, ogg and wav

FFmpeg's GPL, version 3 and nonfree parts are off (`CONFIG_GPL`, `CONFIG_VERSION3` and `CONFIG_NONFREE` are 0). Nothing is encoded, and there is no network code.

`port/switch/media/ffmpeg` holds the settings and lists. FFmpeg's own files are not changed by it.

## Changing FFmpeg and linking again

Follow [SWITCH_BUILD.md](SWITCH_BUILD.md). After its `sources` and `codegen` steps:

1. Change the files in `<work>/rex/thirdparty/FFmpeg` (or put another compatible FFmpeg 4.4 there), or the lists in `port/switch/media`.
2. Run `build_switch.sh build`, which compiles what changed and links the program again.
3. Run `build_switch.sh nsp` for the installable file.

The game's own code can't be handed out as object files, because it is made from the game. So relinking needs your own copy of the game (`default.xex`) for the `codegen` step, as any build of this port does.

## For a release

- The release's page links to this repository at the release's tag: it has the patches, the lists and the build steps above.
- `docs/SWITCH_THIRD_PARTY_NOTICES.txt` goes with the NSP. It names the parts, says they were changed and holds the licence text.
- If `port/switch/media` gains a decoder or a file format, both lists change: here and in the notices.

Whether this meets the LGPL is the publisher's judgement; nobody with legal training has checked it.
