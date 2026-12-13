#include "SoundCapture.h"
#include <3ds.h>
#include <cstdio>
#include <cstring>

namespace vrdebug
{
    namespace
    {
        ndspWaveBuf capture;
        s16* data = nullptr;
        u32 total = 0, lastOffset = 0;
        bool active = false;

        void Put32(FILE* f, u32 v) { std::fwrite(&v, 4, 1, f); }
        void Put16(FILE* f, u16 v) { std::fwrite(&v, 2, 1, f); }
    }

    void SoundCaptureStart(float seconds)
    {
        total = (u32)(seconds * NDSP_SAMPLE_RATE);
        data = (s16*)linearAlloc(total * 4);
        if (!data)
            return;
        std::memset(data, 0, total * 4);
        std::memset(&capture, 0, sizeof capture);
        capture.data_pcm16 = data;
        capture.nsamples = total;
        ndspSetCapture(&capture);
        active = true;
    }

    void SoundCapturePoll()
    {
        if (!active)
            return;
        u32 offset = capture.offset;
        bool full = offset < lastOffset || offset >= total;
        lastOffset = offset;
        if (!full)
            return;
        ndspSetCapture(nullptr);
        active = false;
        DSP_InvalidateDataCache(data, total * 4);
        FILE* f = std::fopen("sdmc:/vrport/capture.wav", "wb");
        if (!f)
            return;
        u32 rate = (u32)(NDSP_SAMPLE_RATE + 0.5);
        std::fwrite("RIFF", 1, 4, f);
        Put32(f, 36 + total * 4);
        std::fwrite("WAVEfmt ", 1, 8, f);
        Put32(f, 16);
        Put16(f, 1);
        Put16(f, 2);
        Put32(f, rate);
        Put32(f, rate * 4);
        Put16(f, 4);
        Put16(f, 16);
        std::fwrite("data", 1, 4, f);
        Put32(f, total * 4);
        std::fwrite(data, 4, total, f);
        std::fclose(f);
    }
}
