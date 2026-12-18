// A character's own sounds: wave files as any program saves them, and voice mods of the game (a whole SeResourceStd2nd.aras).
// Also built for the PC, by tools/test_voice_files.py.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>

namespace voice_files {
    // When a sound is played. The same order as in tools/voices.py
    enum Action : uint8_t { cNone, cHappy, cJump, cThrow, cGrab, cKick, cMoon, cHurt, cDie, cTired, cSleep, cCold, cActionNum };
    constexpr const char* cWords[cActionNum] = { "", "happy", "jump", "throw", "grab", "kick", "moon", "hurt", "die", "tired", "sleep", "cold" };
    constexpr Action cInstead[cActionNum] = { cNone, cNone, cHappy, cHappy, cHappy, cHappy, cHappy, cNone, cHurt, cNone, cNone, cNone };

    // "Jump 2.wav": cJump
    inline Action actionOf(const char* name) {
        auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; };
        for (int i = 1; i < cActionNum; i++) {
            const size_t length = strlen(cWords[i]);
            size_t k = 0;
            while (k < length && lower(name[k]) == cWords[i][k])
                k++;
            if (k == length && (lower(name[k]) < 'a' || lower(name[k]) > 'z'))
                return Action(i);
        }
        return cNone;
    }
    inline uint32_t hash(const uint8_t* data, uint32_t size) {
        uint32_t h = 0x811c9dc5;
        for (uint32_t i = 0; i < size; i++)
            h = (h ^ data[i]) * 0x01000193;
        return h;
    }
    template <typename T>
    T get(const uint8_t* at) {
        T value;
        memcpy(&value, at, sizeof(value));
        return value;
    }
    template <typename T>
    void put(uint8_t* at, T value) { memcpy(at, &value, sizeof(value)); }

    constexpr uint32_t cHeader = 0xc0, cMaxRate = 32000, cMaxSeconds = 10;

    // Makes the game's own kind of file (FWAV, 16 bit, one channel) from a .wav, as loud as Mario. How long it is; 0: not possible.
    // read(at, to, size): false if the file ends before
    template <typename Read>
    uint32_t convert(Read&& read, uint32_t fileSize, uint8_t* out, uint32_t room) {
        uint8_t head[40];
        if (fileSize < 44 || room < cHeader + 0x1000 || !read(0, head, 12) || memcmp(head, "RIFF", 4) || memcmp(head + 8, "WAVE", 4))
            return 0;
        uint32_t format = 0, channels = 0, rate = 0, bits = 0, data = 0, length = 0;
        for (uint32_t at = 12; at + 8 <= fileSize;) {
            if (!read(at, head, 8))
                return 0;
            const uint32_t size = get<uint32_t>(head + 4), rest = fileSize - at - 8, here = size < rest ? size : rest;
            if (!memcmp(head, "fmt ", 4) && here >= 16) {
                const uint32_t num = here < 40 ? here : 40;
                if (!read(at + 8, head, num))
                    return 0;
                format = get<uint16_t>(head), channels = get<uint16_t>(head + 2), rate = get<uint32_t>(head + 4), bits = get<uint16_t>(head + 14);
                if (format == 0xfffe && num >= 26)
                    format = get<uint16_t>(head + 24);
            } else if (!memcmp(head, "data", 4)) {
                data = at + 8, length = here;
                break;
            }
            if (size >= rest)
                break;
            at += 8 + size + (size & 1);
        }
        const bool isFloat = format == 3 && bits == 32, isWhole = format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
        if (!data || (!isFloat && !isWhole) || !channels || channels > 8 || rate < 4000 || rate > 400000)
            return 0;
        const uint32_t step = (rate + cMaxRate - 1) / cMaxRate, frame = channels * bits / 8;     // so many samples become one
        rate /= step;
        auto* samples = reinterpret_cast<int16_t*>(out + cHeader);
        uint32_t num = 0, most = (room - cHeader) / 2 - 32;
        most = most < rate * cMaxSeconds ? most : rate * cMaxSeconds;
        uint8_t chunk[1536];
        const uint32_t perChunk = sizeof(chunk) / frame;
        float sum = 0;
        uint32_t summed = 0;
        for (uint32_t done = 0, frames = length / frame; done < frames && num < most;) {
            const uint32_t now = frames - done < perChunk ? frames - done : perChunk;
            if (!read(data + done * frame, chunk, now * frame))
                return 0;
            done += now;
            for (uint32_t i = 0; i < now && num < most; i++) {
                for (uint32_t c = 0; c < channels; c++) {
                    const uint8_t* at = chunk + i * frame + c * bits / 8;
                    float value = isFloat ? get<float>(at) * 32768
                        : bits == 8 ? (float(*at) - 128) * 256
                        : bits == 16 ? float(get<int16_t>(at))
                        : bits == 24 ? float(int32_t(uint32_t(at[0]) << 8 | uint32_t(at[1]) << 16 | uint32_t(at[2]) << 24)) / 65536
                                     : float(get<int32_t>(at)) / 65536;
                    sum += value > -65536 && value < 65536 ? value : 0;
                }
                if (++summed == step) {
                    const float value = sum / float(step * channels);
                    samples[num++] = int16_t(value > 32767 ? 32767 : value < -32768 ? -32768 : value);
                    sum = 0;
                    summed = 0;
                }
            }
        }
        // without the silence around it
        uint32_t first = 0, last = num;
        while (first < last && samples[first] < 400 && samples[first] > -400)
            first++;
        while (last > first && samples[last - 1] < 400 && samples[last - 1] > -400)
            last--;
        if (first == last)
            return 0;
        first = first > 80 ? first - 80 : 0;
        last = last + 800 < num ? last + 800 : num;
        num = last - first;
        memmove(samples, samples + first, num * 2);
        // as loud as the game's (tools/voices.py): what counts is the loud half, pauses do not
        constexpr uint32_t cPart = 480, cParts = cMaxRate * cMaxSeconds / cPart + 1;
        static float sParts[cParts];
        uint32_t parts = 0;
        for (uint32_t i = 0; i < num && parts < cParts; i += cPart) {
            float power = 0;
            const uint32_t end = i + cPart < num ? i + cPart : num;
            for (uint32_t k = i; k < end; k++)
                power += float(samples[k]) * float(samples[k]);
            power /= float(end - i);
            uint32_t k = parts++;
            for (; k && sParts[k - 1] < power; k--)
                sParts[k] = sParts[k - 1];
            sParts[k] = power;
        }
        const uint32_t loud = parts > 1 ? parts / 2 : 1;
        float power = 0;
        for (uint32_t i = 0; i < loud; i++)
            power += sParts[i];
        float gain = 0.75f * 8058 / std::sqrt(power / float(loud) + 1);
        gain = gain < 8 ? gain : 8;
        const uint32_t fade = num < 400 ? num : 400;
        for (uint32_t i = 0; i < num; i++) {
            float value = float(samples[i]) * gain;
            value = value > 32767 ? 32767 : value < -32768 ? -32768 : value;
            samples[i] = int16_t(num - 1 - i < fade ? value * float(num - 1 - i) / float(fade) : value);
        }
        const uint32_t bytes = (num * 2 + 31) & ~31u, total = cHeader + bytes;
        memset(samples + num, 0, bytes - num * 2);
        memset(out, 0, cHeader);
        memcpy(out, "FWAV", 4);
        put<uint16_t>(out + 4, 0xfeff), put<uint16_t>(out + 6, 0x40), put<uint32_t>(out + 8, 0x10200), put(out + 12, total), put<uint16_t>(out + 16, 2);
        put<uint32_t>(out + 0x14, 0x7000), put<uint32_t>(out + 0x18, 0x40), put<uint32_t>(out + 0x1c, 0x60);
        put<uint32_t>(out + 0x20, 0x7001), put<uint32_t>(out + 0x24, 0xa0), put(out + 0x28, 0x20 + bytes);
        uint8_t* info = out + 0x40;
        memcpy(info, "INFO", 4);
        put<uint32_t>(info + 4, 0x60), put<uint8_t>(info + 8, 1), put(info + 12, rate), put(info + 20, num), put<uint32_t>(info + 28, 1);
        put<uint32_t>(info + 0x20, 0x7100), put<uint32_t>(info + 0x24, 12), put<uint32_t>(info + 0x28, 0x1f00), put<uint32_t>(info + 0x2c, 0x18);
        memcpy(out + 0xa0, "DATA", 4);
        put(out + 0xa4, 0x20 + bytes);
        return total;
    }

    // Finds the archive of recordings in a SeResourceStd2nd.aras: where it is, and its list
    struct Archive {
        uint32_t at = 0, list = 0, data = 0, num = 0;
    };
    template <typename Read>
    bool open(Archive& archive, Read&& read) {
        uint8_t b[16];
        if (!read(0, b, 16) || memcmp(b, "SARC", 4))
            return false;
        const uint32_t group = get<uint32_t>(b + 12);
        uint32_t info, files;
        if (!read(group + 0x18, b, 4))
            return false;
        info = group + get<uint32_t>(b) + 8;
        if (!read(group + 0x24, b, 4) || !read(info, b + 4, 4))
            return false;
        files = group + get<uint32_t>(b) + 8;
        const uint32_t num = get<uint32_t>(b + 4);
        uint32_t biggest = 0;
        for (uint32_t i = 0; i < num && num < 20000; i++) {
            if (!read(info + 8 + 8 * i, b, 4) || !read(info + get<uint32_t>(b), b, 16))
                return false;
            const uint32_t at = files + get<uint32_t>(b + 8), size = get<uint32_t>(b + 12);
            if (size <= biggest || size == 0xffffffff || !read(at, b, 4) || memcmp(b, "FWAR", 4))
                continue;
            biggest = size;
            archive.at = at;
        }
        if (!biggest || !read(archive.at + 0x18, b, 4) || !read(archive.at + 0x24, b + 4, 4))
            return false;
        archive.list = archive.at + get<uint32_t>(b) + 8;
        archive.data = archive.at + get<uint32_t>(b + 4) + 8;
        if (!read(archive.list, b, 4))
            return false;
        archive.num = get<uint32_t>(b);
        return true;
    }
    template <typename Read>
    uint32_t recording(const Archive& archive, uint32_t index, Read&& read, uint8_t* out, uint32_t room) {     // how long it is
        uint8_t b[8];
        if (index >= archive.num || !read(archive.list + 8 + 12 * index, b, 8))
            return 0;
        const uint32_t size = get<uint32_t>(b + 4);
        return size >= 0x40 && size <= room && read(archive.data + get<uint32_t>(b), out, size) && !memcmp(out, "FWAV", 4) ? size : 0;
    }
}
