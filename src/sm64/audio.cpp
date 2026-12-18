// SM64's sound: libsm64's audio (32 kHz stereo) resampled to the audio out's rate (48 kHz) on a thread of its own,
// through nn::audio's AudioOut next to the game's own renderer.
#include "game.h"

#include <cstdlib>
#include <cstring>

extern "C" {
#include <libsm64.h>
}

namespace {

    constexpr int cBufs = 3;
    constexpr int cInMax = 544 * 2;                          // sm64_audio_tick: up to 2 x 544 stereo frames
    constexpr int cOutMax = cInMax * 3 / 2 + 8;              // 32 kHz -> 48 kHz
    constexpr size_t cBufBytes = (cOutMax * 4 + 0xfff) & ~size_t(0xfff);

    alignas(0x1000) uint8_t sBufMem[cBufs][cBufBytes];
    alignas(0x1000) uint8_t sStack[0x8000];
    alignas(16) uint8_t sThread[0x400];                      // nn::os::ThreadType
    alignas(16) uint8_t sMutex[0x40];                        // nn::os::MutexType
    alignas(16) uint8_t sAudioOut[0x400];                    // nn::audio::AudioOut
    SmoAudioOutBuffer sOut[cBufs];
    int sRate = 48000;
    constexpr float cVolume = 0.8f;
    bool sMutexReady = false;

    void fill(SmoAudioOutBuffer* b) {
        static int16_t in[cInMax * 2];
        sm64_lock();
        uint32_t n = 2 * sm64_audio_tick(0, 1100, in);       // stereo frames produced
        sm64_unlock();
        auto* out = static_cast<int16_t*>(b->buffer);
        uint32_t m = sRate == 32000 ? n : n * 3 / 2;
        for (uint32_t i = 0; i < m; i++) {
            uint32_t pos = sRate == 32000 ? i * 3 : i * 2;   // position in the input, in thirds of a frame
            uint32_t i0 = pos / 3, f = pos % 3;
            uint32_t i1 = i0 + 1 < n ? i0 + 1 : i0;
            for (int ch = 0; ch < 2; ch++) {
                int s = (in[2 * i0 + ch] * (3 - int(f)) + in[2 * i1 + ch] * int(f)) / 3;
                out[2 * i + ch] = int16_t(float(s) * cVolume);
            }
        }
        b->dataSize = m * 4;
    }

    void audioThread(void*) {
        for (auto& b : sOut) {
            fill(&b);
            nn_AppendAudioOutBuffer(sAudioOut, &b);
        }
        while (true) {
            SmoAudioOutBuffer* b = nn_GetReleasedAudioOutBuffer(sAudioOut);
            if (!b) {
                nn_SleepThread(2'000'000);                   // a buffer lasts ~34 ms: 2 ms polling is plenty
                continue;
            }
            fill(b);
            nn_AppendAudioOutBuffer(sAudioOut, b);
        }
    }

    void ensureMutex() {
        if (!sMutexReady) {
            nn_InitializeMutex(sMutex, true, 0);
            sMutexReady = true;
        }
    }

} // namespace

void sm64_lock() {
    ensureMutex();
    nn_LockMutex(sMutex);
}

void sm64_unlock() { nn_UnlockMutex(sMutex); }

bool sm64_audio_start(const uint8_t* rom) {
    ensureMutex();
    sm64_audio_init(rom);
    SmoAudioOutParameter param { 48000, 2, 0xcafe };
    uint32_t rc = nn_OpenDefaultAudioOut(sAudioOut, &param);
    if (rc != 0) {
        sm64_log("sm64: no audio out (%#x): no sound", rc);
        return false;
    }
    sRate = nn_GetAudioOutSampleRate(sAudioOut);
    rc = nn_StartAudioOut(sAudioOut);
    if (rc != 0) {
        sm64_log("sm64: audio out start failed (%#x)", rc);
        return false;
    }
    for (int i = 0; i < cBufs; i++) {
        memset(&sOut[i], 0, sizeof(sOut[i]));
        sOut[i].buffer = sBufMem[i];
        sOut[i].bufferSize = cBufBytes;
    }
    rc = nn_CreateThread(sThread, audioThread, nullptr, sStack, sizeof(sStack), 10);
    if (rc != 0) {
        sm64_log("sm64: sound thread failed (%#x)", rc);
        return false;
    }
    nn_SetThreadName(sThread, "SM64Audio");
    nn_StartThread(sThread);
    sm64_log("sm64: sound on (%d Hz)", sRate);
    return true;
}
