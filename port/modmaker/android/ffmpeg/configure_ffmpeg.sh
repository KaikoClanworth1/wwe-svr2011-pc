#!/bin/sh
# The Mod Maker on Android: FFmpeg's own configure, run ONCE (Git Bash on the PC) on our copy of the SDK's FFmpeg 4.4
# for Android arm64, with exactly the parts the converters call (the list: what tool_run.cpp and the scripts in
# port/tools start ffmpeg with, 30 Dec 2026). It writes config.h and the component lists into the copy; nothing is
# compiled into the program here - the build itself is CMake's (android/CMakeLists.txt), from the file list that
# list_sources.py reads out of FFmpeg's own Makefiles.
#
# usage: configure_ffmpeg.sh <ffmpeg copy, a path WITHOUT spaces> <dir with include/lame/lame.h and lib/libmp3lame.a>
# LGPL build: no --enable-gpl, no --enable-nonfree. H.264 is encoded by Android's own encoder (libavcodec/
# androidavcenc.c, our file; it carries the name libx264 for the scripts and is not x264); MP3 by LAME (LGPL).
set -e
SRC="$1"; LAME="$2"
NDK="${ANDROID_NDK:-D:/Android/sdk/ndk/30.0.16248370}"
BIN="$NDK/toolchains/llvm/prebuilt/windows-x86_64/bin"
case "$SRC$LAME" in *" "*) echo "paths must have no spaces (FFmpeg's configure refuses them)"; exit 2;; esac
cd "$SRC"
./configure \
  --target-os=android --arch=aarch64 --enable-cross-compile \
  --cc="$BIN/clang.exe --target=aarch64-linux-android29" --host-cc="$BIN/clang.exe" \
  --ar="$BIN/llvm-ar.exe" --nm="$BIN/llvm-nm.exe" --ranlib="$BIN/llvm-ranlib.exe" --strip="$BIN/llvm-strip.exe" \
  --pkg-config=false \
  --disable-asm --disable-doc --disable-debug --disable-autodetect --disable-network \
  --disable-programs --enable-ffmpeg --enable-static --disable-shared --enable-pic \
  --disable-everything \
  --enable-libmp3lame \
  --enable-decoder=xma1,xma2,pcm_s16le,pcm_s24le,pcm_f32le,mp3,mp3float,bink,binkaudio_dct,binkaudio_rdft,ipu,mpeg1video,mpeg2video,rawvideo,h264,aac,adpcm_adx \
  --enable-encoder=libmp3lame,pcm_s16le,aac,wrapped_avframe,h264_android \
  --enable-demuxer=wav,mp3,pcm_f32le,pcm_s16le,bink,mov,ipu,mpegps,mpegvideo,concat,avi \
  --enable-muxer=mp3,wav,mp4,null \
  --enable-parser=mpegaudio,mpegvideo,ipu,h264,aac \
  --enable-bsf=h264_mp4toannexb,aac_adtstoasc \
  --enable-filter=volume,ebur128,volumedetect,atrim,asetpts,scale,aresample,aformat,format,anull,null,trim,setpts \
  --enable-protocol=file,pipe \
  --extra-cflags="-I$LAME/include" --extra-ldflags="-L$LAME/lib" --extra-libs="-lmediandk -ldl -lm"
echo "configure done: $SRC/config.h"
