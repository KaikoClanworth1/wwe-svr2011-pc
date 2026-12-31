/* The Mod Maker on Android: a question asked of the phone before FFmpeg is configured - does Android's own H.264
 * encoder (AMediaCodec, NDK) work from a plain program, started by the app with fork / exec and with no Java VM in
 * it? Packed as lib/arm64-v8a/libmmcodecprobe.so and run by hand (adb run-as). It encodes 100 frames of a moving
 * pattern and says what came back. Arguments: [width height]  (default 320 240; odd sizes are part of the question).
 * Exit 0: the encoder gave back frames. Not part of the Mod Maker's own work. */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

int main(int argc, char **argv)
{
    const int w = argc > 2 ? atoi(argv[1]) : 320, h = argc > 2 ? atoi(argv[2]) : 240;
    /* (codec callbacks arrive over binder: a process that was not started by Android's zygote has no binder
     *  threads until it asks for them - the call is in libbinder_ndk, not in the NDK's headers) */
    void *binder = dlopen("libbinder_ndk.so", RTLD_NOW);
    void (*start_pool)(void) = binder ? (void (*)(void))dlsym(binder, "ABinderProcess_startThreadPool") : NULL;
    printf("binder thread pool: %s\n", start_pool ? "started" : "no such call");
    if (start_pool) start_pool();

    AMediaCodec *codec = AMediaCodec_createEncoderByType("video/avc");
    if (!codec) { printf("FAIL: no video/avc encoder could be made\n"); return 2; }
    char *name = NULL;
    AMediaCodec_getName(codec, &name);
    printf("encoder: %s\n", name ? name : "?");
    if (name) AMediaCodec_releaseName(codec, name);

    AMediaFormat *fmt = AMediaFormat_new();
    AMediaFormat_setString(fmt, AMEDIAFORMAT_KEY_MIME, "video/avc");
    AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_WIDTH, w);
    AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_HEIGHT, h);
    AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_BIT_RATE, 2000000);
    AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_FRAME_RATE, 30);
    AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_I_FRAME_INTERVAL, 1);
    AMediaFormat_setInt32(fmt, AMEDIAFORMAT_KEY_COLOR_FORMAT, 0x7F420888); /* COLOR_FormatYUV420Flexible */
    media_status_t st = AMediaCodec_configure(codec, fmt, NULL, NULL, AMEDIACODEC_CONFIGURE_FLAG_ENCODE);
    printf("configure %dx%d: %d\n", w, h, (int)st);
    if (st != AMEDIA_OK) return 3;
    st = AMediaCodec_start(codec);
    printf("start: %d\n", (int)st);
    if (st != AMEDIA_OK) return 4;
    {   /* what the codec itself says about its input picture (stride, slice height, colour layout) */
        AMediaFormat *in = AMediaCodec_getInputFormat(codec);
        printf("input format: %s\n", in ? AMediaFormat_toString(in) : "?");
        if (in) AMediaFormat_delete(in);
    }

    int fed = 0, got = 0, config = 0, eos = 0, idle = 0;
    long bytes = 0;
    while (!eos && idle < 400) {
        if (fed <= 100) {
            ssize_t i = AMediaCodec_dequeueInputBuffer(codec, 5000);
            if (i >= 0) {
                size_t cap = 0;
                uint8_t *p = AMediaCodec_getInputBuffer(codec, (size_t)i, &cap);
                size_t need = (size_t)w * h * 3 / 2;
                if (fed == 100) {
                    AMediaCodec_queueInputBuffer(codec, (size_t)i, 0, 0, (uint64_t)fed * 33333, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM);
                } else {
                    if (need > cap) need = cap;
                    for (size_t k = 0; k < need; ++k) p[k] = (uint8_t)(k * 7 + (size_t)fed * 13);
                    AMediaCodec_queueInputBuffer(codec, (size_t)i, 0, need, (uint64_t)fed * 33333, 0);
                }
                ++fed;
            }
        }
        AMediaCodecBufferInfo info;
        ssize_t o = AMediaCodec_dequeueOutputBuffer(codec, &info, 5000);
        if (o >= 0) {
            idle = 0;
            if (info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG) ++config;
            else if (info.size > 0) ++got;
            bytes += info.size;
            if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) eos = 1;
            AMediaCodec_releaseOutputBuffer(codec, (size_t)o, 0);
        } else if (o == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
            AMediaFormat *out = AMediaCodec_getOutputFormat(codec);
            printf("output format: %s\n", out ? AMediaFormat_toString(out) : "?");
            if (out) AMediaFormat_delete(out);
        } else {
            ++idle;
        }
    }
    AMediaCodec_stop(codec);
    AMediaCodec_delete(codec);
    AMediaFormat_delete(fmt);
    printf("frames in %d, frames out %d, config buffers %d, bytes %ld, end of stream %s\n", fed > 100 ? 100 : fed, got, config, bytes,
           eos ? "seen" : "NOT seen");
    printf(got >= 90 && eos ? "PASS\n" : "FAIL\n");
    return got >= 90 && eos ? 0 : 1;
}
