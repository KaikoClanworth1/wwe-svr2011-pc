# SvR2011 Mod Maker for Android: libmodmaker.so of its own app (package io.github.kaikoclanworth1.svr2011.modmaker;
# the user, 29 Dec 2026: "a standalone app is best"). A CMake project of its own - port/CMakeLists.txt, the game's
# target and tools/build_apk.py know nothing of it. Configured and built by tools/build_modmaker_apk.py into
# port/out/build/AndroidModMaker with the NDK toolchain.
#
# All of the Mod Maker's own source builds here unchanged (port/modmaker/*.cpp, svrfmt/): what is Windows-only in it
# is replaced by this folder - compat/ (the Windows headers' names), app_android.inc (app.cpp's other side),
# d3d11_gles.cpp (Direct3D 11 over OpenGL ES), not_yet.cpp (the parts with no Android side yet, named there).
cmake_minimum_required(VERSION 3.22)
project(svr2011_modmaker_android C CXX)

if(NOT ANDROID)
    message(FATAL_ERROR "This project is the Android Mod Maker only (the Windows one is svr2011_modmaker in port/CMakeLists.txt)")
endif()
set(REXSDK_DIR "" CACHE PATH "the rexglue SDK (its thirdparty folder: SDL3, Dear ImGui, stb)")
if(NOT EXISTS "${REXSDK_DIR}/thirdparty/sdl3/CMakeLists.txt")
    message(FATAL_ERROR "REXSDK_DIR has no thirdparty/sdl3: ${REXSDK_DIR}")
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# SDL3, static, inside libmodmaker.so - from the SDK's SDL source, so it is the same version as the Java glue
# (org.libsdl.app) the packaging script compiles from the same folder; Java and native SDL must match.
# With OpenGL ES: the game's SDL (in librexruntime.so) is built without it and is never loaded by this app.
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
set(SDL_OPENGLES ON CACHE BOOL "" FORCE)
set(SDL_VULKAN OFF CACHE BOOL "" FORCE)
set(SDL_RENDER OFF CACHE BOOL "" FORCE)
set(SDL_GPU OFF CACHE BOOL "" FORCE)
set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
set(SDL_SENSOR OFF CACHE BOOL "" FORCE)
add_subdirectory(${REXSDK_DIR}/thirdparty/sdl3 sdl3 EXCLUDE_FROM_ALL)

set(MM ${CMAKE_CURRENT_SOURCE_DIR}/..)        # port/modmaker
set(MM_IMGUI ${REXSDK_DIR}/thirdparty/imgui)
set(MM_VERSION "0" CACHE STRING "the game's version (port/VERSION.txt)")
set(MM_COMMIT "unknown" CACHE STRING "the commit this was built from (the first log line names it)")

# The manual and the format reference, built into the Mod Maker (help_page.cpp) - as port/CMakeLists.txt does it.
foreach(doc MOD_MAKER_MANUAL:manual SVRMOD_FORMAT:format)
    string(REPLACE ":" ";" doc_parts "${doc}")
    list(GET doc_parts 0 doc_md)
    list(GET doc_parts 1 doc_inc)
    set(doc_path "${MM}/../../docs/${doc_md}.md")
    file(READ "${doc_path}" doc_text)
    # (written beside it and copied only when it differs: a new date at every configure rebuilt help_page.cpp)
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/modmaker_inc/${doc_inc}.inc.new" "R\"svrdoc(${doc_text})svrdoc\"")
    configure_file("${CMAKE_CURRENT_BINARY_DIR}/modmaker_inc/${doc_inc}.inc.new" "${CMAKE_CURRENT_BINARY_DIR}/modmaker_inc/${doc_inc}.inc" COPYONLY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${doc_path}")
endforeach()

# libmspack's LZX reader (LGPL; svrfmt/wwe13.cpp): a library of its own beside libmodmaker.so, as rexmspack.dll is
# beside the Windows program - whoever wants to can replace it.
set(MM_MSPACK ${REXSDK_DIR}/thirdparty/libmspack/cabextract/mspack)
add_library(mspack SHARED ${MM_MSPACK}/lzxd.c ${MM_MSPACK}/system.c)
target_include_directories(mspack PUBLIC ${MM_MSPACK})
target_compile_definitions(mspack PRIVATE HAVE_INTTYPES_H=1 HAVE_STRING_H=1)
target_compile_options(mspack PRIVATE -w)

# Every page and format file, except the Windows-only ones this folder replaces and the two command-line tools.
file(GLOB MM_PAGES CONFIGURE_DEPENDS ${MM}/*.cpp ${MM}/svrfmt/*.cpp)
list(FILTER MM_PAGES EXCLUDE REGEX "/(audio_out|video_mf|loudness|session_log|blender_link|svrmod_cli)\\.cpp$")
list(FILTER MM_PAGES EXCLUDE REGEX "/svrfmt/(png|belt_cli)\\.cpp$")
set(MM_LAUNCHER ${MM}/../launcher)

add_library(modmaker SHARED
    shell.cpp touch.cpp file_picker.cpp ask.cpp compat_impl.cpp compat_dialogs.cpp compat_process.cpp d3d11_gles.cpp
    not_yet.cpp tools_setup.cpp media_ndk.cpp video_ndk.cpp movie_android.cpp caw_import_android.cpp stfs_android.cpp
    png_android.cpp unzip_android.cpp report_android.cpp
    ${MM_PAGES}
    ${MM}/third_party/ufbx/ufbx.c ${MM}/../src/weapon_grip_bank.cpp
    ${MM_LAUNCHER}/bink_decode.c ${MM_LAUNCHER}/bink_encode.c
    ${MM_IMGUI}/imgui.cpp ${MM_IMGUI}/imgui_draw.cpp ${MM_IMGUI}/imgui_tables.cpp ${MM_IMGUI}/imgui_widgets.cpp
    ${MM_IMGUI}/backends/imgui_impl_sdl3.cpp ${MM_IMGUI}/backends/imgui_impl_opengl3.cpp)
target_include_directories(modmaker PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/compat ${CMAKE_CURRENT_SOURCE_DIR} ${MM} ${MM}/third_party/ufbx
    ${CMAKE_CURRENT_BINARY_DIR}/modmaker_inc ${MM_MSPACK}
    ${MM_IMGUI} ${MM_IMGUI}/backends ${REXSDK_DIR}/thirdparty/stb)
target_compile_options(modmaker PRIVATE -w)
# (svrfmt/disc.cpp uses _wfopen / _fseeki64 without naming a Windows header: the stand-in is put in front of it)
set_source_files_properties(${MM}/svrfmt/disc.cpp PROPERTIES COMPILE_OPTIONS "-include;windows.h")
# (the launcher's two C files, compiled as C++ over the stand-in headers: C's looser pointer rules)
set_source_files_properties(caw_import_android.cpp stfs_android.cpp PROPERTIES COMPILE_OPTIONS "-fpermissive")
target_compile_definitions(modmaker PRIVATE IMGUI_IMPL_OPENGL_ES3 UNICODE _UNICODE SVRFMT_INFLATE
    "PORT_VERSION=\"${MM_VERSION}\"")
# (the commit only where the first log line is written: as a definition of the whole library, every new commit
#  compiled every file again)
set_property(SOURCE ${MM}/app.cpp APPEND PROPERTY COMPILE_DEFINITIONS "MM_COMMIT=\"${MM_COMMIT}\"")
# (--whole-archive is not needed: SDLActivity finds SDL_main and the JNI entry points by name, and SDL's JNI_OnLoad
#  must be exported from this library - checked at the first build with llvm-nm: JNI_OnLoad, SDL_main)
target_link_libraries(modmaker PRIVATE SDL3::SDL3-static mspack mediandk GLESv3 EGL android log z)
target_link_options(modmaker PRIVATE -Wl,-u,JNI_OnLoad -Wl,-u,Java_org_libsdl_app_SDLActivity_nativeRunMain)

# The python program for the converters (python_launcher.c), when the packaging script hands over python.org's
# Android build (its prefix folder: include/python3.14, lib/libpython3.14.so). A program, named like a library so
# that Android unpacks it into the app's library folder - the only place it starts programs from.
set(MM_PYTHON_PREFIX "" CACHE PATH "python.org's Android package, its prefix folder (empty: no converters in this build)")
if(MM_PYTHON_PREFIX)
    add_executable(mmpython python_launcher.c)
    target_include_directories(mmpython PRIVATE ${MM_PYTHON_PREFIX}/include/python3.14)
    target_link_libraries(mmpython PRIVATE ${MM_PYTHON_PREFIX}/lib/libpython3.14.so)
    # (libpython is found through LD_LIBRARY_PATH, which tools_setup.cpp sets to the app's library folder)
    set_target_properties(mmpython PROPERTIES OUTPUT_NAME "libmmpython" SUFFIX ".so")
endif()

# svrmod, the format library's command-line program (svrmod_cli.cpp): the converters start it. Packed like the
# python program, as lib/arm64-v8a/libsvrmod.so.
set(MM_FORMATS ${MM_PAGES})
list(FILTER MM_FORMATS INCLUDE REGEX "/svrfmt/[a-z0-9_]+\\.cpp$")
add_executable(svrmod ${MM}/svrmod_cli.cpp ${MM}/svrfmt/belt_cli.cpp ${MM_FORMATS} ${MM}/rig_map.cpp ${MM}/third_party/ufbx/ufbx.c
    png_android.cpp unzip_android.cpp compat_impl.cpp)
target_include_directories(svrmod PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/compat ${CMAKE_CURRENT_SOURCE_DIR} ${MM} ${MM}/third_party/ufbx
    ${MM_MSPACK} ${REXSDK_DIR}/thirdparty/stb)
target_compile_definitions(svrmod PRIVATE UNICODE _UNICODE SVRFMT_INFLATE)
target_compile_options(svrmod PRIVATE -w)
target_link_libraries(svrmod PRIVATE mspack z log)
set_target_properties(svrmod PROPERTIES OUTPUT_NAME "libsvrmod" SUFFIX ".so")

# Pillow (the converters' picture library): the real one, built from its own source for Python on Android, with
# zlib only (PNG; no JPEG, no FreeType - Main, 30 Dec 2026). The same C code as on the PC, so the same pixels.
set(MM_PILLOW_SRC "" CACHE PATH "Pillow's unpacked source (the folder with setup.py; empty: no Pillow in this build)")
if(MM_PYTHON_PREFIX AND MM_PILLOW_SRC)
    file(GLOB MM_PILLOW_LIB ${MM_PILLOW_SRC}/src/libImaging/*.c)
    set(MM_PY_EXT ".cpython-314-aarch64-linux-android.so")
    function(mm_python_module name)
        add_library(${name} MODULE ${ARGN})
        target_include_directories(${name} PRIVATE ${MM_PYTHON_PREFIX}/include/python3.14 ${MM_PILLOW_SRC}/src/libImaging)
        target_compile_definitions(${name} PRIVATE HAVE_LIBZ "PILLOW_VERSION=\"12.3.0\"")
        target_compile_options(${name} PRIVATE -w)
        target_link_libraries(${name} PRIVATE ${MM_PYTHON_PREFIX}/lib/libpython3.14.so z m)
        set_target_properties(${name} PROPERTIES PREFIX "" OUTPUT_NAME "${name}" SUFFIX "${MM_PY_EXT}"
            LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/pillow)
    endfunction()
    mm_python_module(_imaging ${MM_PILLOW_SRC}/src/_imaging.c ${MM_PILLOW_SRC}/src/decode.c ${MM_PILLOW_SRC}/src/encode.c
        ${MM_PILLOW_SRC}/src/map.c ${MM_PILLOW_SRC}/src/display.c ${MM_PILLOW_SRC}/src/outline.c ${MM_PILLOW_SRC}/src/path.c
        ${MM_PILLOW_LIB})
    mm_python_module(_imagingmath ${MM_PILLOW_SRC}/src/_imagingmath.c)
    mm_python_module(_imagingmorph ${MM_PILLOW_SRC}/src/_imagingmorph.c)
endif()

# vgmstream-cli (the converters decode Wwise Vorbis songs with it), built from its own source with Vorbis only
# - libvorbis and libogg from Xiph's source, static inside. Packed as a program: lib/arm64-v8a/libvgmstream.so.
set(MM_VGMSTREAM_SRC "" CACHE PATH "vgmstream's unpacked source (empty: no vgmstream in this build)")
set(MM_VORBIS_SRC "" CACHE PATH "libvorbis's unpacked source")
set(MM_OGG_SRC "" CACHE PATH "libogg's unpacked source")
if(MM_VGMSTREAM_SRC AND MM_VORBIS_SRC AND MM_OGG_SRC)
    # (libogg's configure would write this; the sizes are fixed on Android)
    # (file(CONFIGURE) leaves the file alone when it already says this: file(WRITE) gave it a new date at every
    # configure, and libogg, libvorbis and vgmstream were rebuilt with every build - 24 files for nothing)
    file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/ogg_inc/ogg/config_types.h CONTENT
"#ifndef __CONFIG_TYPES_H__\n#define __CONFIG_TYPES_H__\n#include <stdint.h>\ntypedef int16_t ogg_int16_t;\ntypedef uint16_t ogg_uint16_t;\ntypedef int32_t ogg_int32_t;\ntypedef uint32_t ogg_uint32_t;\ntypedef int64_t ogg_int64_t;\ntypedef uint64_t ogg_uint64_t;\n#endif\n" @ONLY)
    add_library(mm_ogg STATIC ${MM_OGG_SRC}/src/bitwise.c ${MM_OGG_SRC}/src/framing.c)
    target_include_directories(mm_ogg PUBLIC ${CMAKE_CURRENT_BINARY_DIR}/ogg_inc ${MM_OGG_SRC}/include)
    target_compile_options(mm_ogg PRIVATE -w)
    file(GLOB MM_VORBIS_C ${MM_VORBIS_SRC}/lib/*.c)
    list(FILTER MM_VORBIS_C EXCLUDE REGEX "/(psytune|tone|barkmel)\\.c$")  # (its own test programs)
    add_library(mm_vorbis STATIC ${MM_VORBIS_C})
    target_include_directories(mm_vorbis PUBLIC ${MM_VORBIS_SRC}/include PRIVATE ${MM_VORBIS_SRC}/lib)
    target_compile_options(mm_vorbis PRIVATE -w)
    target_link_libraries(mm_vorbis PUBLIC mm_ogg m)
    file(GLOB_RECURSE MM_VGM_C ${MM_VGMSTREAM_SRC}/src/*.c)
    add_executable(vgmstream ${MM_VGM_C} ${MM_VGMSTREAM_SRC}/cli/vgmstream_cli.c ${MM_VGMSTREAM_SRC}/cli/vgmstream_cli_utils.c
        ${MM_VGMSTREAM_SRC}/cli/wav_utils.c)
    target_include_directories(vgmstream PRIVATE ${MM_VGMSTREAM_SRC}/src ${MM_VGMSTREAM_SRC}/ext_includes ${MM_VGMSTREAM_SRC}/cli
        ${MM_VGMSTREAM_SRC})
    target_compile_definitions(vgmstream PRIVATE VGM_USE_VORBIS "VGMSTREAM_VERSION=\"r2117\"")
    target_compile_options(vgmstream PRIVATE -w)
    target_link_libraries(vgmstream PRIVATE mm_vorbis mm_ogg m)
    set_target_properties(vgmstream PROPERTIES OUTPUT_NAME "libvgmstream" SUFFIX ".so")
endif()

# A test program, not part of the Mod Maker's work: does Android's own H.264 encoder work from a plain program
# (codec_probe.c)? Packed only into a debuggable APK.
add_executable(mmcodecprobe codec_probe.c)
target_link_libraries(mmcodecprobe PRIVATE mediandk log dl)
set_target_properties(mmcodecprobe PROPERTIES OUTPUT_NAME "libmmcodecprobe" SUFFIX ".so")

# LAME (MP3 encoding for the converters' ffmpeg; LGPL), static: its encoder library only, with the config.h in
# android/lame. Built before FFmpeg's configure runs, which looks for it.
set(MM_LAME_SRC "" CACHE PATH "LAME 3.100's unpacked source (empty: no ffmpeg program in this build)")
if(MM_LAME_SRC)
    file(GLOB MM_LAME_C ${MM_LAME_SRC}/libmp3lame/*.c)
    add_library(mm_mp3lame STATIC ${MM_LAME_C})
    target_include_directories(mm_mp3lame PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/lame ${MM_LAME_SRC}/include ${MM_LAME_SRC}/libmp3lame
        ${MM_LAME_SRC}/mpglib)
    target_compile_definitions(mm_mp3lame PRIVATE HAVE_CONFIG_H)
    target_compile_options(mm_mp3lame PRIVATE -w)
    # (FFmpeg includes <lame/lame.h>)
    file(COPY ${MM_LAME_SRC}/include/lame.h DESTINATION ${CMAKE_CURRENT_BINARY_DIR}/lame_inc/lame)
endif()

# The converters' ffmpeg program: our copy of the SDK's FFmpeg 4.4 (LGPL) with our one added file,
# libavcodec/androidavcenc.c, after android/ffmpeg/configure_ffmpeg.sh and list_sources.py have run on it.
# The changed FFmpeg files are kept as a patch in android/ffmpeg/. Packed as lib/arm64-v8a/libffmpeg.so.
set(MM_FFMPEG_SRC "" CACHE PATH "the configured FFmpeg copy (with mm_sources.cmake in it; empty: no ffmpeg program)")
if(MM_FFMPEG_SRC AND MM_LAME_SRC AND EXISTS "${MM_FFMPEG_SRC}/mm_sources.cmake")
    include(${MM_FFMPEG_SRC}/mm_sources.cmake)
    list(TRANSFORM MM_FFMPEG_FILES PREPEND ${MM_FFMPEG_SRC}/)
    add_executable(ffmpeg ${MM_FFMPEG_FILES})
    target_include_directories(ffmpeg PRIVATE ${MM_FFMPEG_SRC} ${CMAKE_CURRENT_BINARY_DIR}/lame_inc)
    target_compile_definitions(ffmpeg PRIVATE HAVE_AV_CONFIG_H ${MM_FFMPEG_DEFS})
    target_compile_options(ffmpeg PRIVATE -w -std=c11 -fno-math-errno -fno-signed-zeros)
    target_link_libraries(ffmpeg PRIVATE mm_mp3lame mediandk dl m log)
    set_target_properties(ffmpeg PROPERTIES OUTPUT_NAME "libffmpeg" SUFFIX ".so" C_STANDARD 11)
endif()
