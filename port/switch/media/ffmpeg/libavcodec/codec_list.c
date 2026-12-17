static const AVCodec* const codec_list[] = {
    /* the SDK's own (ffmpeg-overlay/codec_list.c) */
    &ff_mp3float_decoder,
    &ff_mp3_decoder,
    &ff_wmapro_decoder,
    &ff_wmav2_decoder,
    &ff_xmaframes_decoder,
    /* the player's music and movies */
    &ff_aac_decoder,
    &ff_flac_decoder,
    &ff_h264_decoder,
    &ff_vorbis_decoder,
    &ff_pcm_u8_decoder,
    &ff_pcm_s16le_decoder,
    &ff_pcm_s24le_decoder,
    &ff_pcm_s32le_decoder,
    &ff_pcm_f32le_decoder,
    NULL};
