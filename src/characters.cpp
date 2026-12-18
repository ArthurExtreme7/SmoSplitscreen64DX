#include "characters.h"
#include "character_patch.h"
#include "game.h"
#include "mario64_colors.h"
#include "nn_fs.h"
#include "wardrobe.h"

#include "hk/hook/Trampoline.h"

#include "hk/svc/api.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static Character own(const char* name, bool isMario64) {
    Character character = {};
    snprintf(character.name, sizeof(character.name), "%s", name);
    character.isMario64 = isMario64;
    character.isMario = character.hasCapEyes = !isMario64;
    character.hasMarioVoice = true;
    return character;
}
Character gCharacters[characters::cMaxCharacters] = { own("Mario", false) };
int gCharacterNum = 1;

namespace {
    using characters::cMaxCharacters;
    constexpr const char* cMount = "content:/";             // the game's files, with what mods add
    constexpr const char* cRoot = "Characters";
    constexpr const char* cPacks = "Characters/_Packs";     // folders that more than one character takes outfits from
    constexpr const char* cIni = "character.ini";
    constexpr const char* cFolder = "ObjectData/";
    constexpr int cMaxPath = 240, cMaxFiles = 4096, cMaxOutfits = 640, cMaxLists = 128, cMaxSubfolders = 96, cMaxDepth = 8;
    constexpr char cLetters[] = "abcdfghijklmnpqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ012356789";      // not o, e: the game's own, Mario and Player. Not 4: Mario 64's
    constexpr int cMaxSets = sizeof(cLetters) - 1;
    constexpr u32 cMaxArchive = 64 << 20;

    struct File {
        const char *folder, *name;          // name: without ".szs"
        s64 size;
    };
    struct List {                           // the costume archives somewhere in a folder
        const char* folder;
        int first, num;
        int firstSound, soundNum;
    };
    // The archives of one character that belong together, with a letter of their own. Several may replace the same costume
    struct Set {
        int character;
        const char* name;                   // of the folder; empty: directly in the character's
        const List* list;
        const char* filter;                 // "Cook, Pilot": only these costumes. nullptr: all
    };

    struct Sound {                          // a .wav, or a voice mod
        const char *folder, *name;
    };
    struct SoundList {                      // a folder of which he has the sounds
        int character;
        const List* list;
    };
    constexpr const char* cVoiceMod = "SeResourceStd2nd.aras";
    constexpr int cMaxSounds = 1024, cMaxSoundLists = 192;
    Sound sSounds[cMaxSounds];
    SoundList sSoundLists[cMaxSoundLists];
    int sSoundNum, sSoundListNum;

    char sText[192 * 1024];                 // names and paths
    size sTextLength;
    File sFiles[cMaxFiles];
    List sLists[cMaxLists];
    Set sSets[cMaxSets];
    Outfit sOutfits[cMaxOutfits];
    int sFileNum, sListNum, sSetNum, sOutfitNum;
    bool sIsScanned;
    NnEntry sEntries[16];

    const char* keep(const char* text, size length) {
        if (sTextLength + length + 1 > sizeof(sText)) {
            log("2p: characters: too many names\n");
            return nullptr;
        }
        char* to = sText + sTextLength;
        memcpy(to, text, length);
        to[length] = 0;
        sTextLength += length + 1;
        return to;
    }
    const char* keep(const char* text) { return keep(text, strlen(text)); }

    char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }
    bool isSameText(const char* a, const char* b) {
        for (; *a && lower(*a) == lower(*b); a++, b++) { }
        return lower(*a) == lower(*b);
    }
    bool isBefore(const char* a, const char* b) {
        for (; *a && lower(*a) == lower(*b); a++, b++) { }
        return u8(lower(*a)) < u8(lower(*b));
    }
    bool endsWith(const char* text, size length, const char* end) {
        size endLength = strlen(end);
        return length >= endLength && !memcmp(text + length - endLength, end, endLength);
    }
    char* trim(char* text) {
        while (*text == ' ' || *text == '\t')
            text++;
        for (size i = strlen(text); i && strchr(" \t\r", text[i - 1]); i--)
            text[i - 1] = 0;
        return text;
    }

    // ---- folders ----
    template <typename F>
    bool readFolder(const char* folder, F&& each) {         // each(name, isFolder, size), in any order. Not again inside of it
        char path[cMaxPath + 16];
        snprintf(path, sizeof(path), "%s%s", cMount, folder);
        NnDirectory directory;
        if (nnOpenDirectory(&directory, path, 3))
            return false;
        for (s64 num = 0; !nnReadDirectory(&num, sEntries, directory, 16) && num > 0;)
            for (s64 i = 0; i < num; i++)
                each(static_cast<const char*>(sEntries[i].name), sEntries[i].type == 0, sEntries[i].size);
        nnCloseDirectory(directory);
        return true;
    }
    // the folders in a folder, in order
    int subfolders(const char* folder, const char* (&names)[cMaxSubfolders]) {
        int num = 0;
        readFolder(folder, [&](const char* name, bool isFolder, s64) {
            if (!isFolder || name[0] == '.' || strlen(folder) + strlen(name) + 2 > size(cMaxPath) || num == cMaxSubfolders)
                return;
            const char* kept = keep(name);
            if (!kept)
                return;
            int i = num++;
            for (; i && isBefore(kept, names[i - 1]); i--)
                names[i] = names[i - 1];
            names[i] = kept;
        });
        return num;
    }
    const char* join(const char* folder, const char* name) {
        char path[cMaxPath * 2];
        snprintf(path, sizeof(path), "%s/%s", folder, name);
        return keep(path);
    }
    // isDeep: those in its subfolders too, however a download was packed
    void addFiles(List& list, const char* folder, bool isDeep, int depth = 0) {
        readFolder(folder, [&](const char* name, bool isFolder, s64 size) {
            const ::size length = strlen(name);
            if (!isFolder && strlen(folder) + length + 2 <= ::size(cMaxPath) && sSoundNum < cMaxSounds
                && (!strcmp(name, cVoiceMod) || (length > 4 && isSameText(name + length - 4, ".wav"))))
                if (const char* kept = keep(name)) {
                    sSounds[sSoundNum++] = { folder, kept };
                    list.soundNum++;
                }
            if (isFolder || length < 9 || length > 46 || !(character_patch::isCostume(name) || character_patch::isAnimation(name)) || strcmp(name + length - 4, ".szs")
                || strlen(folder) + length + 2 > ::size(cMaxPath) || sFileNum == cMaxFiles)
                return;
            for (int i = 0; i < list.num; i++)              // the first one counts
                if (strlen(sFiles[list.first + i].name) == length - 4 && !memcmp(sFiles[list.first + i].name, name, length - 4))
                    return;
            if (const char* kept = keep(name, length - 4)) {
                sFiles[sFileNum++] = { folder, kept, size };
                list.num++;
            }
        });
        if (!isDeep || depth == cMaxDepth)
            return;
        const char* names[cMaxSubfolders];
        const int num = subfolders(folder, names);
        for (int i = 0; i < num; i++)
            if (const char* path = join(folder, names[i]))
                addFiles(list, path, true, depth + 1);
    }
    const List* listOf(const char* folder, bool isDeep) {
        for (int i = 0; i < sListNum; i++)
            if (!strcmp(sLists[i].folder, folder))
                return &sLists[i];
        if (sListNum == cMaxLists)
            return nullptr;
        List& list = sLists[sListNum++] = { folder, sFileNum, 0, sSoundNum, 0 };
        addFiles(list, folder, isDeep);
        return &list;
    }
    // a pack by its folder's name, at any depth: downloads often have one more folder around it
    const char* findPack(const char* folder, const char* name, int depth = 0) {
        const char* names[cMaxSubfolders];
        const int num = subfolders(folder, names);
        for (int i = 0; i < num; i++)
            if (isSameText(names[i], name))
                return join(folder, names[i]);
        for (int i = 0; i < num && depth < 3; i++)
            if (const char* path = join(folder, names[i]))
                if (const char* found = findPack(path, name, depth + 1))
                    return found;
        return nullptr;
    }

    // ---- sets ----
    const File* findFile(const Set& set, const char* name) {
        for (int i = 0; i < set.list->num; i++)
            if (!strcmp(sFiles[set.list->first + i].name, name))
                return &sFiles[set.list->first + i];
        return nullptr;
    }
    bool isWanted(const Set& set, const char* costume) {
        if (!set.filter)
            return true;
        const size length = strlen(costume);
        for (const char* at = set.filter; *at;) {
            at += strspn(at, " ,");
            const size n = strcspn(at, " ,");
            if (length ? n == length && !memcmp(at, costume, n) : n == 7 && !memcmp(at, "Default", 7))
                return true;
            at += n;
        }
        return false;
    }
    bool isInGame(const char* name, const char* suffix = "") {
        char path[96];
        snprintf(path, sizeof(path), "ObjectData/%s%s", name, suffix);
        SmoSafeString string = { smoSafeStringVtable(), path };
        return smoIsExistArchive(&string);
    }
    // "MarioCookHead", but not "MarioHead"
    bool isOthersPart(const char* name) {
        char body[64];
        for (size n = strlen(name); n > 5; n--) {
            snprintf(body, sizeof(body), "%.*s", int(n), name);
            if (isInGame(body, "2D") || isInGame(body, "Cap"))
                return true;
        }
        return false;
    }
    // "MarioCookCap": whether the set has MarioCook or MarioCookHead
    bool hasCostumeOf(const Set& set, const char* name) {
        char body[64], head[64];
        for (size n = strlen(name); n >= 5; n--) {
            snprintf(body, sizeof(body), "%.*s", int(n), name);
            if (n > 5 && !isInGame(body, "2D") && !isInGame(body, "Cap"))
                continue;
            snprintf(head, sizeof(head), "%sHead", body);
            return findFile(set, body) || findFile(set, head);
        }
        return false;
    }
    // a part of a costume that he does not take from this pack
    bool isOthers(const Set& set, const char* name) {
        if (!set.filter)
            return false;
        char body[64];
        for (size n = strlen(name); n > 5; n--) {
            snprintf(body, sizeof(body), "%.*s", int(n), name);
            if (isInGame(body, "2D") || isInGame(body, "Cap"))
                return !isWanted(set, body + 5);
        }
        return character_patch::isCostume(name) && isInGame(name) && !isWanted(set, "");     // "MarioFace": of the one without a name
    }
    // "MarioCook" in a set, or in another one of the same character: what a pack shares with a second one, it often has only once
    const File* findFile(int set, const char* name, int* where = nullptr) {
        const File* file = findFile(sSets[set], name);
        int at = set;
        // Two folders may have the same costume. What one of them does not bring is the game's then: the other one's cap has other textures
        const bool isShared = !file && character_patch::isCostume(name) && !(isInGame(name) && hasCostumeOf(sSets[set], name));
        for (int i = 0; !file && isShared && i < sSetNum; i++)     // expressions only fit the faces they come with
            if (i != set && sSets[i].character == sSets[set].character)
                if ((file = findFile(sSets[i], name))) {
                    // "MarioFace" belongs to the one without a name: what a second costume does not bring is the game's
                    const bool isOfDefault = !sSets[i].filter && findFile(sSets[i], "Mario") && isInGame(name) && !isOthersPart(name);
                    if (isOfDefault || isOthers(sSets[i], name))
                        file = nullptr;
                    else
                        at = i;
                }
        if (where)
            *where = at;
        return file;
    }
    int setOf(char letter) {
        const char* at = letter ? strchr(cLetters, letter) : nullptr;
        return at && at - cLetters < sSetNum ? int(at - cLetters) : -1;
    }

    // Where "Maril..." is: one of his files, or, for the parts that every costume has, the game's
    struct Source {
        char path[cMaxPath + 8];
        const char* base;                   // in path: "MarioCook", without ".szs"
        size baseLength;
        bool isFile;
    };
    bool setSource(Source& source, const char* folder, const char* name, bool isFile) {
        snprintf(source.path, sizeof(source.path), "%s/%s.szs", folder, name);
        source.base = source.path + strlen(folder) + 1;
        source.baseLength = strlen(name);
        source.isFile = isFile;
        return true;
    }
    bool findSource(Source& source, const char* ours, size length, bool isGameOnly = false) {
        const int set = length >= 5 && length < 64 ? setOf(ours[4]) : -1;
        if (set < 0)
            return false;
        char name[64], other[64] = {};
        memcpy(name, ours, length);
        name[length] = 0;
        name[4] = name[0] == 'P' ? 'e' : 'o';
        if (!strcmp(name, "Mario64MetalHead"))              // the game takes this one for names that begin with Mario64
            strcpy(other, "Mario64MetalHeadMetal");
        for (const char* wanted : { other, name })
            if (const File* file = *wanted && !isGameOnly ? findFile(set, wanted) : nullptr)
                return setSource(source, file->folder, file->name, true);
        bool isPart = character_patch::isAnimation(name);
        for (const char* end : { "2D", "Head", "Cap", "HandL", "HandR" })
            isPart |= endsWith(name, length, end);
        if (!isPart && !isInGame(name, "2D"))               // neither that, nor a costume's body
            return false;
        for (const char* wanted : { other, name })
            if (*wanted && isInGame(wanted))
                return setSource(source, "ObjectData", wanted, false);
        return false;
    }

    // ---- what there is to wear ----
    bool isSameFile(const File* a, const File* b) { return a && b && a->size == b->size; }
    const File* findHead(const Set& set, const char* costume) {
        char name[64];
        snprintf(name, sizeof(name), "Mario%sHead%s", costume, !strcmp(costume, "64Metal") ? "Metal" : "");
        const File* file = findFile(set, name);
        if (!file && !strcmp(costume, "64Metal"))
            file = findFile(set, "Mario64MetalHead");
        return file;
    }
    // Packs of one character often have some of the same outfits
    bool isRepeated(int set, const char* costume, const File* suit, const File* hat) {
        char name[64];
        snprintf(name, sizeof(name), "Mario%s", costume);
        for (int i = 0; i < sSetNum; i++) {
            if (i == set || sSets[i].character != sSets[set].character || !isWanted(sSets[i], costume))
                continue;
            const File *otherSuit = findFile(sSets[i], name), *otherHat = findHead(sSets[i], costume);
            if (suit ? i < set && isSameFile(suit, otherSuit) && (!hat || !otherHat || isSameFile(hat, otherHat))
                     : isSameFile(hat, otherHat) && (otherSuit || i < set))
                return true;
        }
        return false;
    }
    void addOutfit(int set, const char* costume, Outfit::Kind kind) {
        if (sOutfitNum == cMaxOutfits || !isWanted(sSets[set], costume))
            return;
        Outfit& outfit = sOutfits[sOutfitNum++] = {};
        snprintf(outfit.name, sizeof(outfit.name), "Mari%c%s", cLetters[set], costume);
        outfit.kind = kind;
    }
    void addOutfits(int set) {
        const List& list = *sSets[set].list;
        const int first = sOutfitNum;
        for (int i = 0; i < list.num; i++) {
            const File& file = sFiles[list.first + i];
            char costume[48];
            snprintf(costume, sizeof(costume), "%s", file.name + 5);
            const size length = strlen(costume);
            if (isInGame(file.name) && isInGame(file.name, "2D")) {                 // a body
                const File* hat = findHead(sSets[set], costume);
                if (!isRepeated(set, costume, &file, hat))
                    addOutfit(set, costume, hat ? Outfit::cBoth : Outfit::cSuit);
            } else if (endsWith(costume, length, "Head") || !strcmp(costume, "64MetalHeadMetal")) {
                costume[length - (endsWith(costume, length, "Head") ? 4 : 9)] = 0;
                char body[64];
                snprintf(body, sizeof(body), "Mario%s", costume);
                bool isKnown = !strcmp(costume, "High") || findFile(sSets[set], body) || !isInGame(body, "Cap");
                for (int k = first; k < sOutfitNum; k++)
                    isKnown |= !strcmp(sOutfits[k].name + 5, costume);
                if (!isKnown && !isRepeated(set, costume, nullptr, &file))
                    addOutfit(set, costume, Outfit::cHat);
            }
        }
        // in the order of the filter; without one the suits first, then by name
        auto rank = [&](const Outfit& outfit) {
            const char* costume = outfit.name + 5;
            const char* filter = sSets[set].filter;
            if (!filter)
                return (outfit.kind & Outfit::cSuit ? 0 : 1000) + (*costume ? strncmp(costume, "Color", 5) ? 2 : 1 : 0);
            int n = 0;
            for (const char* at = filter; *at; n++) {
                at += strspn(at, " ,");
                const size length = strcspn(at, " ,");
                if (length == strlen(costume) ? !memcmp(at, costume, length) : !*costume && length == 7 && !memcmp(at, "Default", 7))
                    return n;
                at += length;
            }
            return n;
        };
        for (int i = first + 1; i < sOutfitNum; i++) {
            const Outfit outfit = sOutfits[i];
            int k = i;
            for (; k > first && (rank(sOutfits[k - 1]) > rank(outfit) || (rank(sOutfits[k - 1]) == rank(outfit) && isBefore(outfit.name, sOutfits[k - 1].name))); k--)
                sOutfits[k] = sOutfits[k - 1];
            sOutfits[k] = outfit;
        }
    }
    void setLabel(Outfit& outfit, const char* text) {       // UTF-8
        size n = 0;
        for (const u8* c = reinterpret_cast<const u8*>(text); *c && n + 1 < sizeof(outfit.label) / 2;) {
            if (*c < 0x80) {
                outfit.label[n++] = *c++;
            } else if ((*c & 0xe0) == 0xc0 && c[1]) {
                outfit.label[n++] = char16_t((c[0] & 0x1f) << 6 | (c[1] & 0x3f));
                c += 2;
            } else if ((*c & 0xf0) == 0xe0 && c[1] && c[2]) {
                outfit.label[n++] = char16_t((c[0] & 0x0f) << 12 | (c[1] & 0x3f) << 6 | (c[2] & 0x3f));
                c += 3;
            } else {
                c++;
            }
        }
        outfit.label[n] = 0;
    }

    // ---- character.ini ----
    char sIni[8 * 1024];
    bool readIni(const char* folder) {
        char path[cMaxPath + 32];
        snprintf(path, sizeof(path), "%s%s/%s", cMount, folder, cIni);
        sIni[0] = 0;
        NnFile file;
        if (nnOpen(&file, path, 1))
            return false;
        s64 length = 0;
        bool isRead = !nnGetSize(&length, file);
        if (length > s64(sizeof(sIni)) - 1)
            length = sizeof(sIni) - 1;
        isRead = isRead && length > 0 && !nnRead(file, 0, sIni, size(length));
        nnClose(file);
        sIni[isRead ? length : 0] = 0;
        return isRead;
    }
    template <typename F>
    void eachLine(F&& each) {               // each(key, value). sIni stays as it is
        const char* at = sIni;
        if (!strncmp(at, "\xef\xbb\xbf", 3))
            at += 3;
        while (*at) {
            char line[1024];
            const size length = strcspn(at, "\n"), used = length < sizeof(line) ? length : sizeof(line) - 1;
            memcpy(line, at, used);
            line[used] = 0;
            at += length + (at[length] == '\n');
            char* value = strchr(line, '=');
            char* key = trim(line);
            if (*key == '#' || *key == ';' || !value)
                continue;
            *value++ = 0;
            each(trim(key), trim(value));
        }
    }
    bool isOn(const char* value) { return isSameText(value, "On") || isSameText(value, "Yes"); }
    void addSet(int character, const char* name, const List* list, const char* filter) {
        if (list && list->soundNum && sSoundListNum < cMaxSoundLists)
            sSoundLists[sSoundListNum++] = { character, list };
        if (!name || !list || !list->num)
            return;
        if (sSetNum == cMaxSets) {
            log("2p: characters: no room for %s\n", list->folder);
            return;
        }
        sSets[sSetNum++] = { character, name, list, filter };
    }
    void addCharacter(const char* folderName) {
        const char* folder = join(cRoot, folderName);
        const bool isMarios = isSameText(folderName, "Mario");      // more outfits for the one who is always there
        if (!folder || (gCharacterNum == cMaxCharacters && !isMarios) || isSameText(folderName, "Mario 64"))
            return;
        Character character = {};
        snprintf(character.name, sizeof(character.name), "%s", folderName);
        character.order = 1000;
        const bool hasIni = readIni(folder);
        const int index = isMarios ? 0 : gCharacterNum, firstSet = sSetNum, firstSounds = sSoundListNum;
        eachLine([&](const char* key, char* value) {
            if (isSameText(key, "Name") && *value)
                snprintf(character.name, sizeof(character.name), "%s", value);
            else if (isSameText(key, "Order"))
                character.order = atoi(value);
            else if (isSameText(key, "Voice"))
                character.hasMarioVoice = isSameText(value, "Mario");
            else if (isSameText(key, "Cap eyes"))
                character.hasCapEyes = isOn(value);
        });
        for (char* c = character.name; *c; c++)             // a line of the settings file
            if (*c == '=' || *c == '[')
                *c = '-';
        if (!isMarios && characters::find(character.name) >= 0) {
            const size length = strlen(character.name);
            snprintf(character.name + (length < 44 ? length : 44), 4, " 2");
            if (characters::find(character.name) >= 0)
                return;
        }

        // First what lies in the folder itself, also in the two folders that mods come in, then each of the other folders
        addSet(index, "", listOf(folder, false), nullptr);
        const char* names[cMaxSubfolders];
        const int num = subfolders(folder, names);
        for (int i = 0; i < num; i++) {
            const bool isPlain = isSameText(names[i], "romfs") || isSameText(names[i], "ObjectData") || isSameText(names[i], "atmosphere");
            if (const char* path = join(folder, names[i]))
                addSet(index, isPlain ? "" : names[i], listOf(path, true), nullptr);
        }
        eachLine([&](const char* key, char* value) {        // "Pack = SomePack: Cook, Pilot"
            if (!isSameText(key, "Pack"))
                return;
            char* filter = strchr(value, ':');
            if (filter)
                *filter++ = 0;
            value = trim(value);
            if (const char* path = findPack(cPacks, value))
                addSet(index, keep(value), listOf(path, true), filter ? keep(trim(filter)) : nullptr);
            else
                log("2p: %s: the pack %s is not in romfs/%s\n", character.name, value, cPacks);
        });

        const int first = sOutfitNum;
        for (int i = firstSet; i < sSetNum; i++) {
            const int firstOfSet = sOutfitNum;
            addOutfits(i);
            Outfit* only = nullptr;
            int suits = 0;
            for (int k = firstOfSet; k < sOutfitNum; k++)
                if (sOutfits[k].kind & Outfit::cSuit)
                    only = &sOutfits[k], suits++;
            const bool hasMore = sSetNum - firstSet > 1;
            if (!sSets[i].filter && suits == 1 && (*sSets[i].name || !hasMore))     // the one that the folder is for
                setLabel(*only, hasMore ? sSets[i].name : character.name);
        }
        character.outfits = sOutfits + first;
        character.outfitNum = sOutfitNum - first;
        if (!character.outfitNum) {
            log("2p: %s has no outfits here%s\n", character.name, hasIni ? "" : ": no archives like MarioCook.szs");
            sSetNum = firstSet;
            sSoundListNum = firstSounds;
            return;
        }
        // Some mods only change the body. Then he has the hat that the game has for it
        if (!characters::firstOutfit(character, 1))
            for (int i = first; i < sOutfitNum; i++)
                if (char body[64]; snprintf(body, sizeof(body), "Mario%s", sOutfits[i].name + 5), isInGame(body, "Head") && isInGame(body, "Cap"))
                    sOutfits[i].kind = Outfit::cBoth;
        int next = first;                                   // they come in the order of these lines, then the rest
        eachLine([&](const char* key, char* value) {        // "Outfit Pilot = Biker", "Outfit SomePack/Pilot = ..."
            if (strncmp(key, "Outfit ", 7) || !*value)
                return;
            const char* costume = key + 7 + strspn(key + 7, " ");
            const char* slash = strrchr(costume, '/');
            char set[96] = {};
            if (slash) {
                snprintf(set, sizeof(set), "%.*s", int(slash - costume), costume);
                costume = slash + 1;
            }
            costume = isSameText(costume, "Default") ? "" : costume;
            for (int i = first; i < sOutfitNum; i++)
                if (isSameText(sOutfits[i].name + 5, costume) && (!slash || isSameText(sSets[setOf(sOutfits[i].name[4])].name, set))) {
                    setLabel(sOutfits[i], value);
                    if (i < next)
                        continue;
                    const Outfit outfit = sOutfits[i];
                    for (int k = i; k > next; k--)
                        sOutfits[k] = sOutfits[k - 1];
                    sOutfits[next++] = outfit;
                }
        });
        log("2p: %s: %d outfits from %d folders\n", character.name, character.outfitNum, sSetNum - firstSet);
        for (int i = first; i < sOutfitNum;) {              // "Cook, Captain (hat)": so that one can see what was found
            char line[160];
            size length = 0;
            for (line[0] = 0; i < sOutfitNum && length < 90; i++) {
                const Outfit& outfit = sOutfits[i];
                length += size(snprintf(line + length, sizeof(line) - length, "%s%s%s", length ? ", " : "", outfit.name[5] ? outfit.name + 5 : "Default",
                    outfit.kind == Outfit::cHat ? " (hat)" : outfit.kind == Outfit::cSuit ? " (suit)" : ""));
            }
            log("2p:   %s\n", line);
        }
        if (isMarios) {
            gCharacters[0].outfits = character.outfits;
            gCharacters[0].outfitNum = character.outfitNum;
        } else {
            gCharacters[gCharacterNum++] = character;
        }
    }
    void addMario64() {
        Character& character = gCharacters[gCharacterNum++] = own("Mario 64", true);
        character.outfits = sOutfits + sOutfitNum;
        character.outfitNum = cMario64ColorNum;
        for (const auto& color : cMario64Colors) {
            Outfit& outfit = sOutfits[sOutfitNum++] = {};
            snprintf(outfit.name, sizeof(outfit.name), "Mari4%s", color.id);
            outfit.kind = Outfit::cBoth;
            for (int i = 0; color.name[i] && i < 39; i++)
                outfit.label[i] = color.name[i];
        }
    }

    // the size of an archive once it is unpacked
    u32 unpackedSize(const File& file) {
        char path[cMaxPath + 32];
        snprintf(path, sizeof(path), "%s%s/%s.szs", cMount, file.folder, file.name);
        NnFile handle;
        u8 head[16] = {};
        if (nnOpen(&handle, path, 1))
            return u32(file.size);
        const bool isRead = !nnRead(handle, 0, head, sizeof(head));
        nnClose(handle);
        return isRead && !memcmp(head, "Yaz0", 4) ? u32(head[4]) << 24 | u32(head[5]) << 16 | u32(head[6]) << 8 | head[7] : u32(file.size);
    }
}

namespace characters {
    void scan() {
        if (sIsScanned)
            return;
        sIsScanned = true;
        addMario64();
        const char* names[cMaxSubfolders];
        const int num = subfolders(cRoot, names);
        for (int i = 0; i < num; i++)
            if (names[i][0] != '_')
                addCharacter(names[i]);
        // Sets keep the place of their character, so only the list is put in order, and they are told
        int place[cMaxCharacters];
        for (int i = 0; i < gCharacterNum; i++)
            place[i] = i;
        for (int i = 3; i < gCharacterNum; i++) {
            const Character character = gCharacters[i];
            const int from = place[i];
            int k = i;
            for (; k > 2 && gCharacters[k - 1].order > character.order; k--) {
                gCharacters[k] = gCharacters[k - 1];
                place[k] = place[k - 1];
            }
            gCharacters[k] = character;
            place[k] = from;
        }
        for (int i = 0; i < sSetNum; i++)
            for (int k = 0; k < gCharacterNum; k++)
                if (place[k] == sSets[i].character) {
                    sSets[i].character = k;
                    break;
                }
        for (int i = 0; i < sSoundListNum; i++)
            for (int k = 0; k < gCharacterNum; k++)
                if (place[k] == sSoundLists[i].character) {
                    sSoundLists[i].character = k;
                    break;
                }
        log("2p: %d characters, %d files in %d folders\n", gCharacterNum, sFileNum, sSetNum);
    }
    int find(const char* name) {
        for (int i = 0; i < gCharacterNum; i++)
            if (!strcmp(gCharacters[i].name, name))
                return i;
        return -1;
    }
    bool isOurs(const char* path) {
        const size folder = strlen(cFolder);
        if (!path || strncmp(path, cFolder, folder))
            return false;
        const char* name = path + folder;
        return strncmp(name, "Mari", 4) ? !strncmp(name, "Play", 4) && setOf(name[4]) >= 0 && !strncmp(name + 5, "rAnimation", 10) : name[4] == '4' || setOf(name[4]) >= 0;
    }
    const char* sound(int character, int which, char (&path)[cMaxSoundPath]) {
        for (int i = 0; i < sSoundListNum; i++) {
            const List& list = *sSoundLists[i].list;
            if (sSoundLists[i].character != character)
                continue;
            if (which < list.soundNum) {
                const Sound& sound = sSounds[list.firstSound + which];
                snprintf(path, sizeof(path), "%s%s/%s", cMount, sound.folder, sound.name);
                return sound.name;
            }
            which -= list.soundNum;
        }
        return nullptr;
    }
    const Character* ownerOf(const char* name) {
        if (!name || strncmp(name, "Mari", 4) || !name[4] || name[4] == 'o')
            return nullptr;
        if (name[4] == '4')
            return &gCharacters[1];
        const int set = setOf(name[4]);
        return set < 0 ? nullptr : &gCharacters[sSets[set].character];
    }
    const Outfit* findOutfit(const char* name, size length) {
        const Character* owner = ownerOf(name);
        for (int i = 0; owner && i < owner->outfitNum; i++)
            if (strlen(owner->outfits[i].name) == length && !strncmp(owner->outfits[i].name, name, length))
                return &owner->outfits[i];
        return nullptr;
    }
    const Outfit* firstOutfit(const Character& character, int part) {
        if (character.isMario64)
            return &character.outfits[part ? cMario64Cap : cMario64Overalls];
        for (int i = 0; i < character.outfitNum; i++)
            if (character.outfits[i].kind & (part ? Outfit::cHat : Outfit::cSuit))
                return &character.outfits[i];
        return nullptr;
    }
    bool exists(const char* name, const char* suffix) {
        if (name && strlen(name) > 4 && name[4] != 'o' && setOf(name[4]) >= 0 && !strncmp(name, "Mari", 4)) {
            char full[96];
            const int length = snprintf(full, sizeof(full), "%s%s", name, suffix);
            Source source;
            return findSource(source, full, size(length));
        }
        return isInGame(name, suffix);
    }
    void measure(int index) {
        Character& character = gCharacters[index];
        if (character.isMeasured || !character.outfitNum || character.isMario64)
            return;
        character.isMeasured = true;
        auto* outfits = const_cast<Outfit*>(character.outfits);
        for (int s = 0; s < sSetNum; s++) {
            if (sSets[s].character != index)
                continue;
            const List& list = *sSets[s].list;
            for (int i = 0; i < list.num; i++) {
                const File& file = sFiles[list.first + i];
                const char* name = file.name + 5;
                Outfit* of = nullptr;                       // the one with the longest name that this begins with
                for (int k = 0; k < character.outfitNum; k++) {
                    const char* costume = outfits[k].name + 5;
                    const size length = strlen(costume);
                    if (outfits[k].name[4] == cLetters[s] && !strncmp(name, costume, length) && (!of || length > strlen(of->name + 5)))
                        of = &outfits[k];
                }
                if ((!of || !of->name[5]) && isOthers(sSets[s], file.name))
                    continue;
                const u32 size = unpackedSize(file);
                const char* part = of ? name + strlen(of->name + 5) : name;
                if (of && (!strncmp(part, "Head", 4) || !strcmp(part, "Cap")))
                    of->hatSize += size;
                else if (of && (of->name[5] || !*part || !strcmp(part, "2D")))
                    of->suitSize += size;
                else
                    character.sharedSize += size;
            }
        }
    }
    void toText(char* out, size outSize, const char* name) {
        const int set = strlen(name) > 4 && name[4] != 'o' ? setOf(name[4]) : -1;
        if (set < 0)
            snprintf(out, outSize, "%s", name);
        else
            snprintf(out, outSize, "%s%sMario%s", sSets[set].name, *sSets[set].name || !sSets[set].character ? "/" : "", name + 5);     // Mario's always with a "/": the others are the game's
    }
    const char* fromText(int index, const char* text) {
        const Character& character = gCharacters[index];
        const char* slash = strrchr(text, '/');
        const char* costume = slash ? slash + 1 : text;
        const Outfit* found = nullptr;
        if (strncmp(costume, "Mari", 4) || !costume[4])
            return nullptr;
        for (int i = 0; i < character.outfitNum; i++) {
            const Outfit& outfit = character.outfits[i];
            if (strcmp(outfit.name + 5, costume + 5))
                continue;
            const int set = setOf(outfit.name[4]);
            const size length = slash ? size(slash - text) : 0;
            if (set < 0 || (strlen(sSets[set].name) == length && !memcmp(sSets[set].name, text, length)))
                return outfit.name;
            if (!found)                                     // the folder has another name now
                found = &outfit;
        }
        return found ? found->name : nullptr;
    }
}

// ---- loading ----
extern "C" {
void* smoNewInHeap(size length, void* heap, int alignment) SMO(_ZnamPN4sead4HeapEi);
void smoDeleteArray(void* data) SMO(_ZdaPv);
}
namespace {
    struct LoadArg {                        // sead::ResourceMgr::LoadArg
        SmoSafeString path;
        void* instanceHeap;
        void* heap;
    };
    // "ObjectData/MarilCook.szs": the name in it
    const char* oursIn(const char* path, size& length) {
        const size folder = strlen(cFolder);
        if (!path || strncmp(path, cFolder, folder))
            return nullptr;
        const char* name = path + folder;
        if ((strncmp(name, "Mari", 4) && strncmp(name, "Play", 4)) || setOf(name[4]) < 0 || (name[0] == 'P' && strncmp(name + 5, "rAnimation", 10)))
            return nullptr;
        length = strlen(name);
        if (!endsWith(name, length, ".szs"))
            return nullptr;
        length -= 4;
        return name;
    }
    char letterFor(void* user, const char* name) {
        int where;
        if (findFile(*static_cast<int*>(user), name, &where))
            return cLetters[where];
        // the game's hands, with his gloves: the textures are an archive of their own
        const size length = strlen(name);
        if (char gloves[64]; length < 48 && (endsWith(name, length, "HandL") || endsWith(name, length, "HandR"))) {
            snprintf(gloves, sizeof(gloves), "%.*sTexture", int(length - 1), name);
            if (findFile(*static_cast<int*>(user), gloves) && isInGame(name))
                return cLetters[*static_cast<int*>(user)];
        }
        if (strcmp(name, "Mario") && character_patch::isCostume(name) && !isInGame(name))       // the game will crash looking for it
            log("2p: %s: %s.szs IS MISSING\n", sSets[*static_cast<int*>(user)].list->folder, name);
        return 0;
    }
    // One of his files, packed or not (some mods come with archives that are not, which the game does not read)
    constexpr u32 cChunk = 256 * 1024;
    u8 sChunks[2][cChunk];                  // the game loads in two threads
    std::atomic<bool> sIsChunkUsed[2];
    u8* loadFile(const LoadArg& arg, const char* path, u32* length) {
        char full[cMaxPath + 32];
        snprintf(full, sizeof(full), "%s%s", cMount, path);
        NnFile file;
        if (nnOpen(&file, full, 1))
            return nullptr;
        u8 head[16] = {};
        s64 fileSize = 0;
        u8* data = nullptr;
        if (!nnGetSize(&fileSize, file) && fileSize > 64 && !nnRead(file, 0, head, sizeof(head))) {
            const bool isPacked = !memcmp(head, "Yaz0", 4);
            const u32 size = isPacked ? u32(head[4]) << 24 | u32(head[5]) << 16 | u32(head[6]) << 8 | head[7] : u32(fileSize);
            if ((isPacked || !memcmp(head, "SARC", 4)) && size < cMaxArchive)
                data = static_cast<u8*>(smoNewInHeap((size + 31) & ~31u, arg.heap ? arg.heap : smoGetCurrentHeap(), 0x2000));
            bool isRead = data && !isPacked && !nnRead(file, 0, data, size);
            if (data && isPacked) {
                int chunk = 0;
                while (sIsChunkUsed[chunk].exchange(true)) {
                    chunk = !chunk;
                    if (!chunk)
                        hk::svc::SleepThread(100'000);
                }
                s64 at = sizeof(head);
                isRead = character_patch::unpack(sChunks[chunk], cChunk, [&](u8* to, u32 room) -> u32 {
                    const u32 num = fileSize - at < room ? u32(fileSize - at) : room;
                    if (!num || nnRead(file, at, to, num))
                        return 0;
                    at += num;
                    return num;
                }, data, size);
                sIsChunkUsed[chunk] = false;
            }
            if (data && !isRead) {
                smoDeleteArray(data);
                data = nullptr;
            }
            *length = size;
        }
        nnClose(file);
        return data;
    }
    template <typename F>
    void* load(const LoadArg* arg, u32* outSize, u32* outBufferSize, bool* outMustDelete, F&& unpack) {
        size length = 0;
        const char* name = oursIn(arg->path.str, length);
        Source source;
        if (!name || !findSource(source, name, length))
            return unpack(arg, outSize, outBufferSize, outMustDelete);
        int set = setOf(name[4]);
        char to[64], from[64];
        snprintf(to, sizeof(to), "%.*s", int(length), name);
        for (int attempt = 0; attempt < 2; attempt++) {
            snprintf(from, sizeof(from), "%.*s", int(source.baseLength), source.base);
            auto* changed = const_cast<LoadArg*>(arg);      // the caller's own, for as long as this takes
            const char* path = arg->path.str;
            u32 dataSize = 0, bufferSize = 0;
            bool mustDelete = false;
            void* data = nullptr;
            if (source.isFile) {
                data = loadFile(*arg, source.path, &dataSize);
                bufferSize = (dataSize + 31) & ~31u;
                mustDelete = true;
            } else {
                changed->path.str = source.path;
                data = unpack(arg, &dataSize, &bufferSize, &mustDelete);
                changed->path.str = path;
            }
            if (data && character_patch::rename(static_cast<u8*>(data), dataSize, from, to, letterFor, &set)) {
                if (outSize)
                    *outSize = dataSize;
                if (outBufferSize)
                    *outBufferSize = bufferSize;
                if (outMustDelete)
                    *outMustDelete = mustDelete;
                return data;
            }
            log("2p: %s is damaged\n", source.path);
            if (data && mustDelete)
                smoDeleteArray(data);
            if (!source.isFile || !findSource(source, name, length, true))      // then the game's
                break;
        }
        return nullptr;
    }
}
HkTrampoline unpackHook = [](TrampolineStatic(), void* self, const LoadArg* arg, void* resource, u32* size, u32* bufferSize, bool* mustDelete) -> void* {
    return load(arg, size, bufferSize, mustDelete, [&](const LoadArg* a, u32* s, u32* b, bool* m) { return orig(self, a, resource, s, b, m); });
};
HkTrampoline unpackParallelHook = [](TrampolineStatic(), void* self, const LoadArg* arg, void* resource, u32* size, u32* bufferSize, bool* mustDelete) -> void* {
    return load(arg, size, bufferSize, mustDelete, [&](const LoadArg* a, u32* s, u32* b, bool* m) { return orig(self, a, resource, s, b, m); });
};
HkTrampoline existArchiveHook = [](TrampolineStatic(), const void* loader, const SmoSafeString* path, void* device) -> bool {
    size length = 0;
    const char* name = oursIn(path->str, length);
    Source source;
    return name ? findSource(source, name, length) : orig(loader, path, device);
};

// Where a hat sits on a body is in the body's archive, in a file for each hat ("InitPartsFixInfoHeadMarioCook"): also for those of ours.
// Without one: where that body's own sits
namespace {
    constexpr const char cFixInfo[] = "InitPartsFixInfoHeadMari";
    template <typename F>
    const char* fixInfo(const char* name, char (&buffer)[128], F&& exists) {
        constexpr size cLength = sizeof(cFixInfo) - 1;
        if (!name || strncmp(name, cFixInfo, cLength) || !(name[cLength] == '4' || setOf(name[cLength]) >= 0))
            return name;
        snprintf(buffer, sizeof(buffer), "%s", name);
        buffer[cLength] = 'o';
        if (!exists(static_cast<const char*>(buffer)))
            buffer[cLength - 4] = 0;
        return buffer;
    }
}
bool smoIsExistModelYaml(const void* actor, const char* name, const char* suffix) SMO(_ZN2al24isExistModelResourceYamlEPKNS_9LiveActorEPKcS4_);
HkTrampoline existFixInfoHook = [](TrampolineStatic(), const void* actor, const char* name, const char* suffix) -> bool {
    char buffer[128];
    return orig(actor, fixInfo(name, buffer, [&](const char* n) { return orig(actor, n, suffix); }), suffix);
};
HkTrampoline getFixInfoHook = [](TrampolineStatic(), const void* actor, const char* name, const char* suffix) -> const void* {
    char buffer[128];
    return orig(actor, fixInfo(name, buffer, [&](const char* n) { return smoIsExistModelYaml(actor, n, suffix); }), suffix);
};

void characters::installHooks() {
    unpackHook.installAtSym<"_ZN4sead15SZSDecompressor19tryDecompFromDeviceERKNS_11ResourceMgr7LoadArgEPNS_8ResourceEPjS7_Pb">();
    unpackParallelHook.installAtSym<"_ZN4sead23ParallelSZSDecompressor19tryDecompFromDeviceERKNS_11ResourceMgr7LoadArgEPNS_8ResourceEPjS7_Pb">();
    existArchiveHook.installAtSym<"_ZNK2al10FileLoader14isExistArchiveERKN4sead14SafeStringBaseIcEEPNS1_10FileDeviceE">();
    existFixInfoHook.installAtSym<"_ZN2al24isExistModelResourceYamlEPKNS_9LiveActorEPKcS4_">();
    getFixInfoHook.installAtSym<"_ZN2al20getModelResourceYamlEPKNS_9LiveActorEPKcS4_">();
}
