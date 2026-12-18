#include "config.h"
#include "menu.h"
#include "nn_fs.h"
#include "wardrobe.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

struct NnWriteOption { int flags; };
extern "C" {
u32 nnMountSd(const char* name) NN(_ZN2nn2fs19MountSdCardForDebugEPKc);
u32 nnWrite(NnFile file, s64 at, const void* from, size length, const NnWriteOption& option) NN(_ZN2nn2fs9WriteFileENS0_10FileHandleElPKvmRKNS0_11WriteOptionE);
u32 nnCreate(const char* path, s64 length) NN(_ZN2nn2fs10CreateFileEPKcl);
u32 nnDelete(const char* path) NN(_ZN2nn2fs10DeleteFileEPKc);
}

namespace {
    constexpr const char* cMount = "sd2p";
    constexpr const char* cPath = "sd2p:/TwoPlayerOdyssey.ini";
    constexpr int cRead = 1, cWrite = 2, cFlush = 1;
    constexpr const char* cPlayers[2] = { "Player 1", "Player 2" };
    constexpr const char* cParts[2] = { "suit", "hat" };
    char sText[32 * 1024];
    bool sIsLoaded, sIsMounted;

    char* trim(char* text) {
        while (*text == ' ' || *text == '\t')
            text++;
        for (size i = strlen(text); i && strchr(" \t\r", text[i - 1]); i--)
            text[i - 1] = 0;
        return text;
    }
    const struct { const char* name; const char* const* values; int count; int* value; } cListedSettings[] = {
        { "Bubble", cOnOffNames, 2, &gSettings.bubble },
        { "Fast mode", cOnOffNames, 2, &gSettings.fast },
        { "Mario 64 throws Cappy", cOnOffNames, 2, &gSettings.cappy },
        { "Mario 64 limited caps", cOnOffNames, 2, &gSettings.limitCaps },
        { "Mario 64 lighting", cLightingNames, 3, &gSettings.lighting },
        { "Mario 64 no cap music", cOnOffNames, 2, &gSettings.noCapMusic },
        { "Mario 64 no sand stuck", cOnOffNames, 2, &gSettings.noSandStuck },
        { "Mario 64 snapshot mode", cOnOffNames, 2, &gSettings.snapshot },
    };
    int find(const char* name, const char* const* names, int num) {
        for (int i = 0; i < num; i++)
            if (!strcmp(name, names[i]))
                return i;
        return -1;
    }
    void readPlayer(int player, const char* key, const char* value) {
        if (!strcmp(key, "Character")) {
            int character = characters::find(value);
            if (character >= 0)
                gSettings.character[player] = character;
            return;
        }
        if (!player && !strcmp(key, "Save checked")) {
            wardrobe::isSaveChecked = !strcmp(value, "Yes");
            return;
        }
        for (int i = 0; i < gCharacterNum; i++) {           // "Toad suit"
            size length = strlen(gCharacters[i].name);
            if (strncmp(key, gCharacters[i].name, length) || key[length] != ' ')
                continue;
            int part = find(key + length + 1, cParts, 2);
            if (part >= 0)
                wardrobe::setWorn(player, i, part, gCharacters[i].isMario && !strchr(value, '/') ? value : characters::fromText(i, value));
        }
    }
    void parse() {
        int player = -1;
        for (char *line = sText, *next; line; line = next) {
            next = strchr(line, '\n');
            if (next)
                *next++ = 0;
            line = trim(line);
            if (*line == '[') {
                player = !strcmp(line, "[Player 1]") ? 0 : !strcmp(line, "[Player 2]") ? 1 : -1;
                continue;
            }
            char* value = strchr(line, '=');
            if (*line == '#' || !value)
                continue;
            *value++ = 0;
            line = trim(line);
            value = trim(value);
            if (player >= 0) {
                readPlayer(player, line, value);
            } else if (!strcmp(line, "Camera")) {
                int camera = find(value, cCameraNames, 3);
                if (camera >= 0)
                    gSettings.camera = camera;
            } else if (!strcmp(line, "Carrying")) {
                int carry = find(value, cOnOffNames, 2);
                if (carry >= 0)
                    gSettings.carry = carry;
            } else {
                for (const auto& setting : cListedSettings) {
                    int at = strcmp(line, setting.name) ? -1 : find(value, setting.values, setting.count);
                    if (at >= 0)
                        *setting.value = at;
                }
            }
        }
    }

    __attribute__((format(printf, 2, 3))) void add(int& length, const char* format, ...) {
        int room = int(sizeof(sText)) - length;
        va_list args;
        va_start(args, format);
        int added = vsnprintf(sText + length, room, format, args);
        va_end(args);
        length += added < room ? added : room - 1;
    }
}

void config::load() {
    if (sIsLoaded)
        return;
    sIsLoaded = true;
    characters::scan();
    if (!gSettings.character[1])
        gSettings.character[1] = gCharacterNum > 2 ? 2 : 0;         // the first one of the folders
    u32 result = nnMountSd(cMount);
    sIsMounted = !result;
    if (!sIsMounted) {
        log("2p: no SD card (%x): settings are not kept\n", result);
        return;
    }
    NnFile file;
    if (nnOpen(&file, cPath, cRead)) {
        log("2p: no settings yet\n");
        save();
        return;
    }
    s64 length = 0;
    bool isRead = !nnGetSize(&length, file);
    if (length > s64(sizeof(sText)) - 1)
        length = sizeof(sText) - 1;
    isRead = isRead && length > 0 && !nnRead(file, 0, sText, length);
    nnClose(file);
    if (!isRead)
        return;
    sText[length] = 0;
    parse();
    log("2p: settings loaded: %s and %s\n", gCharacters[gSettings.character[0]].name, gCharacters[gSettings.character[1]].name);
}

void config::save() {
    if (!sIsMounted)
        return;
    int length = 0;
    add(length, "# Two-Player Odyssey. Written by the mod whenever something changes; delete this file to start over.\n");
    add(length, "# Camera: Vertical, Horizontal or Shared. Carrying: On or Off.\n");
    add(length, "Camera = %s\nCarrying = %s\n", cCameraNames[gSettings.camera], cOnOffNames[gSettings.carry]);
    add(length, "# Mario 64 lighting: Odyssey, No sun or SM64. The others: On or Off.\n");
    for (const auto& setting : cListedSettings)
        add(length, "%s = %s\n", setting.name, setting.values[*setting.value]);
    for (int player = 0; player < 2; player++) {
        add(length, "\n[%s]\nCharacter = %s\n", cPlayers[player], gCharacters[gSettings.character[player]].name);
        if (!player)
            add(length, "# Player 1's Mario wears what the game's own save file says.\nSave checked = %s\n", wardrobe::isSaveChecked ? "Yes" : "No");
        for (int i = 0; i < gCharacterNum; i++)
            for (int part = 0; part < 2; part++)
                if (const char* name = wardrobe::worn(player, i, part)) {
                    char text[256];
                    characters::toText(text, sizeof(text), name);
                    add(length, "%s %s = %s\n", gCharacters[i].name, cParts[part], text);
                }
    }
    nnDelete(cPath);
    NnFile file;
    u32 result = nnCreate(cPath, length);
    if (!result)
        result = nnOpen(&file, cPath, cWrite);
    if (!result) {
        result = nnWrite(file, 0, sText, length, { cFlush });
        nnClose(file);
    }
    if (result)
        log("2p: settings not saved (%x)\n", result);
    else
        log("2p: settings saved\n");
}
