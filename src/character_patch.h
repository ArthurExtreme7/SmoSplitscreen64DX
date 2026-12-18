// Gives a costume's archive another name, where it lies in memory: "MarioCook" becomes "MarilCook", so that the game's costumes stay
// as they are. Names keep their length, so nothing moves. Also built for the PC, by tools/test_character_patch.py.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <utility>

namespace character_patch {
    // the letter of the set that has "MarioCook..." (the fifth letter of its new name), 0: it stays the game's
    using FindLetter = char (*)(void* user, const char* name);

    template <typename T>
    T read(const uint8_t* at) {
        T value;
        memcpy(&value, at, sizeof(value));
        return value;
    }
    template <typename T>
    void write(uint8_t* at, T value) { memcpy(at, &value, sizeof(value)); }

    constexpr int cMaxStrings = 256, cMaxNodes = 512;

    // Yaz0, after its header. Downloads can be cut off: false, where the game's own would go on with what is in memory there.
    // refill(to, room): reads on, says how much (0: that was all)
    template <typename Refill>
    bool unpack(uint8_t* chunk, uint32_t chunkSize, Refill&& refill, uint8_t* out, uint32_t size) {
        const uint8_t *in = chunk, *end = chunk;
        bool isAll = false;
        for (uint32_t at = 0; at < size;) {
            if (end - in < 25 && !isAll) {                  // the longest group
                uint32_t left = uint32_t(end - in);
                memmove(chunk, in, left);
                while (left < chunkSize && !isAll) {
                    const uint32_t num = refill(chunk + left, chunkSize - left);
                    left += num;
                    isAll = !num;
                }
                in = chunk;
                end = chunk + left;
            }
            if (in == end)
                return false;
            uint32_t code = *in++;
            for (int i = 0; i < 8 && at < size; i++, code <<= 1) {
                if (code & 0x80) {
                    if (in == end)
                        return false;
                    out[at++] = *in++;
                    continue;
                }
                if (end - in < 3 && (end - in < 2 || !(in[0] >> 4)))
                    return false;
                const uint32_t back = (uint32_t(in[0] & 15) << 8 | in[1]) + 1;
                uint32_t num = in[0] >> 4;
                num = num ? num + 2 : uint32_t(in[2]) + 18;
                in += num > 17 ? 3 : 2;
                if (back > at)
                    return false;
                for (num = num < size - at ? num : size - at; num; num--, at++)
                    out[at] = out[at - back];
            }
        }
        return true;
    }

    // What a character may have of his own: costumes, and animations ("PlayerAnimationFace": the expressions, made for a certain face).
    // The fifth letter is the one that changes
    inline bool isCostume(const char* name) { return !strncmp(name, "Mario", 5); }
    inline bool isAnimation(const char* name) { return !strncmp(name, "PlayerAnimation", 15); }

    // A list of the archives that belong to this one. The game only reads one whose strings are in order
    inline bool renameReferences(uint8_t* d, uint32_t size, FindLetter find, void* user) {
        if (size < 16 || d[0] != 'Y' || d[1] != 'B')
            return false;
        const uint32_t table = read<uint32_t>(d + 8), root = read<uint32_t>(d + 12);
        if (!table)
            return true;
        if (table + 8 > size || root + 4 > size)
            return false;
        const uint32_t num = read<uint32_t>(d + table) >> 8;
        if (num > cMaxStrings || table + 8 + num * 4 > size)
            return false;
        uint32_t at[cMaxStrings];
        uint16_t order[cMaxStrings], place[cMaxStrings];
        bool isChanged = false;
        for (uint32_t i = 0; i < num; i++) {
            at[i] = read<uint32_t>(d + table + 4 + i * 4);
            if (table + at[i] >= size || !memchr(d + table + at[i], 0, size - table - at[i]))
                return false;
            char* name = reinterpret_cast<char*>(d + table + at[i]);
            if (char letter = isCostume(name) || isAnimation(name) ? find(user, name) : 0) {
                name[4] = letter;
                isChanged = true;
            }
        }
        if (!isChanged)
            return true;
        auto string = [&](int i) { return reinterpret_cast<const char*>(d + table + at[i]); };
        // Also the text must be in that order, not only the list of where it is: otherwise the game takes the file for an empty one
        for (uint32_t i = 0; i + 1 < num; i++)
            if (at[i + 1] != at[i] + strlen(string(i)) + 1)
                return false;
        for (uint32_t i = 0; i < num; i++) {
            order[i] = uint16_t(i);
            for (uint32_t k = i; k && strcmp(string(k - 1), string(k)) > 0; k--) {
                uint8_t* first = d + table + at[k - 1];
                uint8_t* second = d + table + at[k];
                const uint32_t length = uint32_t(strlen(string(k))) + 1;
                std::rotate(first, second, second + length);
                at[k] = at[k - 1] + length;
                std::swap(order[k - 1], order[k]);
            }
        }
        for (uint32_t i = 0; i < num; i++) {
            place[order[i]] = uint16_t(i);
            write(d + table + 4 + i * 4, at[i]);
        }
        uint32_t nodes[cMaxNodes];
        uint32_t nodeNum = 1;
        nodes[0] = root;
        for (uint32_t n = 0; n < nodeNum; n++) {
            const uint32_t o = nodes[n];
            if (o + 4 > size)
                return false;
            const bool isHash = d[o] == 0xc1;
            if (!isHash && d[o] != 0xc0)
                continue;
            const uint32_t count = read<uint32_t>(d + o) >> 8, values = o + 4 + (count + 3) / 4 * 4;
            if ((isHash ? o + 4 + count * 8 : values + count * 4) > size)
                return false;
            for (uint32_t i = 0; i < count; i++) {
                const uint8_t type = isHash ? d[o + 7 + i * 8] : d[o + 4 + i];
                uint8_t* value = d + (isHash ? o + 8 + i * 8 : values + i * 4);
                const uint32_t v = read<uint32_t>(value);
                if (type == 0xa0 && v < num) {
                    write(value, uint32_t(place[v]));
                } else if (type == 0xc0 || type == 0xc1) {
                    bool isKnown = false;
                    for (uint32_t k = 0; k < nodeNum && !isKnown; k++)
                        isKnown = nodes[k] == v;
                    if (!isKnown && nodeNum == cMaxNodes)
                        return false;
                    if (!isKnown)
                        nodes[nodeNum++] = v;
                }
            }
        }
        return true;
    }

    // false: this is no archive that it understands
    inline bool rename(uint8_t* d, uint32_t size, const char* from, const char* to, FindLetter find, void* user) {
        constexpr uint32_t cNodes = 0x20, cNodeSize = 16;
        if (size < cNodes || memcmp(d, "SARC", 4) || read<uint16_t>(d + 6) != 0xfeff || memcmp(d + 0x14, "SFAT", 4))
            return false;
        const uint32_t data = read<uint32_t>(d + 12), num = read<uint16_t>(d + 0x1a), mul = read<uint32_t>(d + 0x1c);
        const uint32_t names = cNodes + num * cNodeSize + 8;
        if (names > size || data > size)
            return false;
        for (uint32_t i = 0; i < num; i++) {
            uint8_t* node = d + cNodes + i * cNodeSize;
            const uint32_t nameAt = names + (read<uint32_t>(node + 4) & 0xffffff) * 4, begin = read<uint32_t>(node + 8), end = read<uint32_t>(node + 12);
            if (nameAt >= size || !memchr(d + nameAt, 0, size - nameAt) || begin > end || end > size - data)
                return false;
            char* name = reinterpret_cast<char*>(d + nameAt);
            const size_t length = strlen(name), base = strlen(from), newBase = strlen(to);
            if (length == base + 6 && !memcmp(name, from, base) && !strcmp(name + base, ".bfres") && newBase <= base) {
                memset(name, 0, length);
                memcpy(name, to, newBase);
                memcpy(name + newBase, ".bfres", 6);
                uint32_t hash = 0;
                for (const char* c = name; *c; c++)
                    hash = hash * mul + uint32_t(int(*c));
                write(node, hash);
            } else if ((!strcmp(name, "InitModel.byml") || !strcmp(name, "InitSubActor.byml")) && end - begin > 16) {
                if (!renameReferences(d + data + begin, end - begin, find, user))
                    return false;
            }
        }
        for (uint32_t i = 1; i < num; i++) {                // in the order of their hashes
            uint8_t node[cNodeSize];
            memcpy(node, d + cNodes + i * cNodeSize, cNodeSize);
            uint32_t k = i;
            for (; k && read<uint32_t>(d + cNodes + (k - 1) * cNodeSize) > read<uint32_t>(node); k--)
                memcpy(d + cNodes + k * cNodeSize, d + cNodes + (k - 1) * cNodeSize, cNodeSize);
            memcpy(d + cNodes + k * cNodeSize, node, cNodeSize);
        }
        return true;
    }
}
