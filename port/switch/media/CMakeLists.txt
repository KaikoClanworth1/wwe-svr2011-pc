# The player's own music and movies on Switch: more of the SDK's FFmpeg 4.4 (LGPL 2.1 or later; its GPL and nonfree
# parts stay off). The SDK builds libavcodec with the Xbox sound formats only; here the same library gets MP3's
# neighbours and H.264, and libavformat reads the files. Nothing is downloaded: the sources are in the SDK's tree.
# See port/docs/SWITCH_FFMPEG.md for how to change FFmpeg and link the program again.
set(FF "${REXSDK_DIR}/thirdparty/FFmpeg")
set(FFC "${FF}/libavcodec")
set(FFF "${FF}/libavformat")

set(SVR_NX_AVCODEC_SOURCES
  # aac
  ${FFC}/aacdec.c ${FFC}/aacsbr.c ${FFC}/aacps_common.c ${FFC}/aacps_float.c ${FFC}/aacpsdsp_float.c
  ${FFC}/mpeg4audio.c ${FFC}/kbdwin.c ${FFC}/sbrdsp.c ${FFC}/cbrt_data.c ${FFC}/mdct15.c
  ${FFC}/aac_parser.c ${FFC}/aac_ac3_parser.c ${FFC}/adts_header.c
  # flac, vorbis, pcm
  ${FFC}/flacdec.c ${FFC}/flacdata.c ${FFC}/flac.c ${FFC}/flacdsp.c ${FFC}/flac_parser.c
  ${FFC}/vorbisdec.c ${FFC}/vorbisdsp.c ${FFC}/vorbis.c ${FFC}/vorbis_data.c
  ${FFC}/pcm.c
  ${FFC}/ac3tab.c  # (mov.c names its table)
  # h264
  ${FFC}/h264dec.c ${FFC}/h264_cabac.c ${FFC}/h264_cavlc.c ${FFC}/h264_direct.c ${FFC}/h264_loopfilter.c
  ${FFC}/h264_mb.c ${FFC}/h264_picture.c ${FFC}/h264_refs.c ${FFC}/h264_sei.c ${FFC}/h264_slice.c ${FFC}/h264data.c
  ${FFC}/h264_parser.c ${FFC}/h264_parse.c ${FFC}/h2645_parse.c ${FFC}/h264_ps.c ${FFC}/h264chroma.c
  ${FFC}/h264dsp.c ${FFC}/h264idct.c ${FFC}/h264pred.c ${FFC}/h264qpel.c ${FFC}/videodsp.c ${FFC}/startcode.c
  ${FFC}/cabac.c ${FFC}/golomb.c ${FFC}/atsc_a53.c)
if(SVR_NX_MEDIA_NEON)
  list(APPEND SVR_NX_AVCODEC_SOURCES
    ${FFC}/aarch64/aacpsdsp_init_aarch64.c ${FFC}/aarch64/aacpsdsp_neon.S
    ${FFC}/aarch64/sbrdsp_init_aarch64.c ${FFC}/aarch64/sbrdsp_neon.S
    ${FFC}/aarch64/vorbisdsp_init.c ${FFC}/aarch64/vorbisdsp_neon.S
    ${FFC}/aarch64/h264chroma_init_aarch64.c ${FFC}/aarch64/h264cmc_neon.S
    ${FFC}/aarch64/h264dsp_init_aarch64.c ${FFC}/aarch64/h264dsp_neon.S ${FFC}/aarch64/h264idct_neon.S
    ${FFC}/aarch64/h264pred_init.c ${FFC}/aarch64/h264pred_neon.S
    ${FFC}/aarch64/h264qpel_init_aarch64.c ${FFC}/aarch64/h264qpel_neon.S ${FFC}/aarch64/hpeldsp_neon.S
    ${FFC}/aarch64/videodsp_init.c)
endif()
target_sources(libavcodec PRIVATE ${SVR_NX_AVCODEC_SOURCES})
target_include_directories(libavcodec BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/ffmpeg)

add_library(svr_nx_avformat STATIC
  ${FFF}/allformats.c ${FFF}/avio.c ${FFF}/aviobuf.c ${FFF}/dump.c ${FFF}/format.c ${FFF}/id3v1.c ${FFF}/id3v2.c
  ${FFF}/metadata.c ${FFF}/mux.c ${FFF}/options.c ${FFF}/os_support.c ${FFF}/protocols.c ${FFF}/riff.c ${FFF}/sdp.c
  ${FFF}/url.c ${FFF}/utils.c ${FFF}/isom.c ${FFF}/isom_tags.c ${FFF}/riffdec.c
  ${FFF}/aacdec.c ${FFF}/apetag.c ${FFF}/img2.c ${FFF}/rawdec.c
  ${FFF}/flacdec.c ${FFF}/flac_picture.c ${FFF}/oggparsevorbis.c ${FFF}/replaygain.c ${FFF}/vorbiscomment.c
  ${FFF}/mov.c ${FFF}/mov_chan.c ${FFF}/mov_esds.c ${FFF}/qtpalette.c
  ${FFF}/mp3dec.c
  ${FFF}/oggdec.c ${FFF}/oggparsecelt.c ${FFF}/oggparsedirac.c ${FFF}/oggparseflac.c ${FFF}/oggparseogm.c
  ${FFF}/oggparseopus.c ${FFF}/oggparseskeleton.c ${FFF}/oggparsespeex.c ${FFF}/oggparsetheora.c ${FFF}/oggparsevp8.c
  ${FFF}/wavdec.c ${FFF}/pcm.c)
target_include_directories(svr_nx_avformat BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/ffmpeg)
target_include_directories(svr_nx_avformat PRIVATE ${FF} ${FF}/compat/atomics/gcc)
target_compile_definitions(svr_nx_avformat PRIVATE HAVE_AV_CONFIG_H _USE_MATH_DEFINES)
target_compile_options(svr_nx_avformat PRIVATE -w)
target_link_libraries(svr_nx_avformat PUBLIC libavcodec libavutil)

# The readers the game's code calls (nx_media.h).
add_library(svr_nx_media STATIC ${CMAKE_CURRENT_SOURCE_DIR}/nx_media.cpp)
target_include_directories(svr_nx_media PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} PRIVATE ${FF})
target_link_libraries(svr_nx_media PUBLIC svr_nx_avformat)
