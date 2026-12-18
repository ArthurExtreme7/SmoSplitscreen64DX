#include "wardrobe.h"
#include "config.h"
#include "game.h"
#include "mario64_colors.h"
#include "menu.h"

#include "hk/hook/Trampoline.h"

#include <cstdio>
#include <cstring>

int wardrobe::playing[2] = {};
bool wardrobe::isSaveChecked = false;
bool wardrobe::isMario64(int player) { return gCharacters[playing[player]].isMario64; }

namespace {
    constexpr int cMaxItems = 128, cMaxOwnItems = 64;
    constexpr size cPerOutfit = 512 * 1024;             // the parts that he has from the game

    using characters::exists, characters::findOutfit, characters::ownerOf;
    using enum Outfit::Kind;

    char sWears[2][characters::cMaxCharacters][2][wardrobe::cNameSize];     // [player][character][suit, hat]; empty: his first outfit
    bool sIsOpen, sBuilding;
    int sUser;

    // the wardrobe is filled from the shops' lists (sead::PtrArray<ShopItem::ItemInfo>); of an item it only reads the name
    struct Item {
        s32 type;
        char name[0x94];
        u8 rest[0x68];
    };
    struct ItemList {
        s32 num, capacity;
        const Item** items;
    };
    Item sOwnItems[cMaxOwnItems];
    int sOwnItemNum;
    const Item* sItems[2][cMaxItems];
    ItemList sLists[2];

    // al::... StageSceneStateCloset
    namespace closet {
        constexpr size cLists = 0x30;                   // CommonHorizontalList*[2]: suits, hats
        constexpr size cIndices = 0x38;                 // s32*[2], which entries they show, up to -1
        constexpr size cTextures = 0x40;                // nn::ui2d::TextureInfo**[2]
        constexpr size cCounters[2] = { 0x68, 0x60 };
        constexpr size cHat = 0x80, cSuit = 0x84;       // s32, which entries he tries on
        constexpr size cEntries = 0x1a0;                // each begins with its name, a string
        constexpr size cEntryNum = 0x1a8, cEntrySize = 0x4b0;
        constexpr size cStrap = 0xe0;                   // PlayerJointControlFollowMtxPtr*, for the one hat with a chin strap
        constexpr size cPuppet = 0x110;                 // Closet: the player who uses it
    }

    const Character& userCharacter() { return gCharacters[wardrobe::playing[sUser]]; }
    bool isSaved() { return sUser == 0 && userCharacter().isMario; }    // Mario, player 1: the save file has what he wears

    const char* wears(int player, int part) {
        const Character& character = gCharacters[wardrobe::playing[player]];
        const char* name = wardrobe::worn(player, wardrobe::playing[player], part);
        if (character.isMario)
            return name;
        static char sFallback[2][2][wardrobe::cNameSize];
        if (exists(name, part ? "Head" : ""))
            return name;
        log("2p: %s%s is not installed\n", name, part ? "Head" : "");
        return wardrobe::gameName(name, sFallback[player][part]);
    }
    void setWears(int part, const char* name) {
        wardrobe::setWorn(sUser, wardrobe::playing[sUser], part, name);
        log("2p: player %d now wears %s\n", sUser + 1, wardrobe::worn(sUser, wardrobe::playing[sUser], part));
        config::save();
    }
    // Player 1 is somebody else: what the game puts on him outside of the wardrobe (the start of a stage, a shop) is not Mario's,
    // whose clothes are in the save file. The same if Mario has something of ours on.
    bool isKept(int part) { return !gCharacters[wardrobe::playing[0]].isMario || wardrobe::worn(0, wardrobe::playing[0], part); }
    // Mario, player 1, in the wardrobe. True: one of ours, which the game must not know about
    bool takeOurs(int part, const char* name) {
        if (!ownerOf(name)) {
            if (wardrobe::worn(0, wardrobe::playing[0], part)) {
                wardrobe::setWorn(0, wardrobe::playing[0], part, "Mario");
                config::save();
            }
            return false;
        }
        setWears(part, name);
        return true;
    }
    void wearRandom(int part) {
        const Character& character = userCharacter();
        int own[cMaxOwnItems], num = 0;
        for (int i = 0; i < character.outfitNum && num < cMaxOwnItems; i++) {
            if ((character.outfits[i].kind & (part ? cHat : cSuit)) && strcmp(character.outfits[i].name, wardrobe::worn(sUser, wardrobe::playing[sUser], part)))
                own[num++] = i;
        }
        if (num)
            setWears(part, character.outfits[own[smoGetRandom(num)]].name);
    }

    // Their models are all loaded at once. Whoever has more outfits than there is room for sees the first ones, and what he wears
    void addOwnItems(int player, size& room) {
        const int characterIndex = wardrobe::playing[player];
        characters::measure(characterIndex);
        const Character& character = gCharacters[characterIndex];
        auto sizeOf = [](const Outfit& outfit) { return size(outfit.suitSize) + outfit.hatSize + cPerOutfit; };
        auto isWorn = [&](const Outfit& outfit) {
            for (int i = 0; i < 2; i++)
                for (int part = 0; part < 2; part++)
                    if (wardrobe::playing[i] == characterIndex)
                        if (const char* name = wardrobe::worn(i, characterIndex, part); name && !strcmp(name, outfit.name))
                            return true;
            return false;
        };
        room -= room < character.sharedSize ? room : character.sharedSize;
        for (int i = 0; i < character.outfitNum; i++)
            if (isWorn(character.outfits[i]))
                room -= room < sizeOf(character.outfits[i]) ? room : sizeOf(character.outfits[i]);
        int left = 0;
        for (int i = 0; i < character.outfitNum; i++) {
            const Outfit& outfit = character.outfits[i];
            const char* name = outfit.name;
            if (!exists(name, outfit.kind == cHat ? "Head" : ""))
                continue;
            if (sOwnItemNum == cMaxOwnItems || (!isWorn(outfit) && room < sizeOf(outfit))) {
                left++;
                continue;
            }
            if (!isWorn(outfit))
                room -= sizeOf(outfit);
            Item& item = sOwnItems[sOwnItemNum++] = {};
            snprintf(item.name, sizeof(item.name), "%s", name);
            for (int part = 0; part < 2; part++)
                if ((outfit.kind & (part ? cHat : cSuit)) && sLists[part].num < cMaxItems)
                    sItems[part][sLists[part].num++] = &item;
        }
        if (left)
            log("2p: no room for %d outfits of %s in the wardrobe\n", left, character.name);
    }
    // Every entry's model is loaded, so there are only those of the characters that are here. The first entry must be
    // Mario's own, and there must be the one hat without a suit that the game counts on.
    void fillLists(const ItemList* const (&game)[2]) {
        bool isMarioHere = gCharacters[wardrobe::playing[0]].isMario || gCharacters[wardrobe::playing[1]].isMario;
        sOwnItemNum = 0;
        for (int part = 0; part < 2; part++) {
            sLists[part] = { 0, cMaxItems, sItems[part] };
            for (int i = 0; i < game[part]->num && i < cMaxItems; i++)
                if (isMarioHere || i == 0 || (part && !strcmp(game[part]->items[i]->name, "MarioCaptain")))
                    sItems[part][sLists[part].num++] = game[part]->items[i];
        }
        size room = wardrobe::cRoomForAll;
        for (int i = 0; i < 2; i++)
            if (!i || wardrobe::playing[1] != wardrobe::playing[0])
                addOwnItems(i, room);
        log("2p: wardrobe with %d suits and %d hats\n", sLists[0].num, sLists[1].num);
    }
}

namespace wardrobe {
    void startStage() {
        config::load();
        for (int i = 0; i < 2; i++)
            playing[i] = gSettings.character[i];
        sIsOpen = sBuilding = false;
        sUser = 0;
    }
    const char* worn(int player, int character, int part) {
        char (&name)[cNameSize] = sWears[player][character][part];
        if (gCharacters[character].isMario)
            return name[0] ? name : !player ? nullptr : "Mario";    // player 1: only what the game does not know
        if (name[0])
            return name;
        const Outfit* first = characters::firstOutfit(gCharacters[character], part);
        return first ? first->name : "Mario";
    }
    void setWorn(int player, int character, int part, const char* name) {
        if (!name || !name[0] || strlen(name) >= cNameSize)
            return;
        const Character* owner = ownerOf(name);
        if (owner || !gCharacters[character].isMario) {
            const Outfit* outfit = owner == &gCharacters[character] ? findOutfit(name, strlen(name)) : nullptr;
            if (!outfit || !(outfit->kind & (part ? cHat : cSuit)))
                return;
        } else if (!player) {                               // that is in the save file
            sWears[player][character][part][0] = 0;
            return;
        } else if (strncmp(name, "Mario", 5) || !(exists(name, "") || exists(name, "Cap") || !strcmp(name, "MarioInvisible"))) {
            return;
        }
        snprintf(sWears[player][character][part], cNameSize, "%s", name);
    }
    bool isOurs(const char* name) { return ownerOf(name); }
    const char* costume(int player) { return wears(player, 0); }
    const char* cap(int player) { return wears(player, 1); }
    const char* gameName(const char* outfit, char (&buffer)[cNameSize]) {
        const Character* owner = ownerOf(outfit);
        if (!owner)
            return outfit;
        if (owner->isMario64)
            return "Mario64";
        snprintf(buffer, sizeof(buffer), "%s", outfit);
        buffer[4] = 'o';
        return buffer;
    }
    const char* saved(void* gameData, const char* name, int part) {
        for (int i = 1; i < gCharacterNum && name && !sIsOpen && !sBuilding; i++) {
            char buffer[cNameSize];
            // once: whatever another character wears last was probably left there by those versions, bought or not
            if (const char* last = sWears[0][i][part]; !isSaveChecked && last[0] && !strcmp(name, gameName(last, buffer)))
                return "Mario";
            if (const Outfit* first = characters::firstOutfit(gCharacters[i], part); !isSaveChecked && first && !strcmp(name, gameName(first->name, buffer)))
                return (part ? smoIsHaveCap(gameData, name) : smoIsHaveCloth(gameData, name)) ? name : "Mario";
        }
        return name;
    }
    void tintSleeves(const char* suit, const char* hat) {
        int color = mario64Color(hat);
        if (color < 0 || mario64Color(suit) < 0)
            return;
        // the blocks of the texture that are sleeve: tools/mario64_colors.py
        constexpr struct { const char* suffix; u32 mark; } cBodies[] = { { "", 0x12121212 }, { "2D", 0x21212121 } };
        for (const auto& body : cBodies) {
            char path[cNameSize], file[cNameSize];
            snprintf(path, sizeof(path), "ObjectData/%.7s%s", suit, body.suffix);
            snprintf(file, sizeof(file), "%.7s%s.bfres", suit, body.suffix);
            SmoSafeString pathString = { smoSafeStringVtable(), path }, fileString = { smoSafeStringVtable(), file };
            void* resource = smoFindResource(&pathString);
            u8* model = resource ? static_cast<u8*>(smoGetOtherFile(resource, &fileString)) : nullptr;
            if (!model || memcmp(model, "FRES", 4))
                continue;
            int rgb = cMario64Colors[color].rgb, c[3] = { rgb >> 16, rgb >> 8 & 0xff, rgb & 0xff };
            if (!body.suffix[0]) {                      // as dark as the rest of him
                int white = c[0] < c[1] ? c[0] : c[1];
                white = white < c[2] ? white : c[2];
                for (int& v : c)
                    v = int(float(v) * (0.6f + 0.2f * float(white) / 255.0f));
            }
            u16 packed = u16((c[0] * 31 + 127) / 255 << 11 | (c[1] * 63 + 127) / 255 << 5 | (c[2] * 31 + 127) / 255);
            bool isChanged = false;
            for (size at = 0, end = field<u32>(model, 0x1c); at + 8 <= end; at += 8) {
                u16* ends = &field<u16>(model, at);
                if (field<u32>(model, at + 4) != body.mark || ends[0] != ends[1] || ends[0] == packed)
                    continue;
                ends[0] = ends[1] = packed;
                asm volatile("dc civac, %0" ::"r"(ends));
                isChanged = true;
            }
            if (isChanged)
                asm volatile("dsb sy");
        }
    }
    bool isOpen() { return sIsOpen; }
    int user() { return sUser; }
    bool isBuilding() { return sBuilding; }
}

// The suits made from Mario 64's say they come with hair of their own, for when the hat is another one.
// That is Mario's hair: the packs have none, and the game crashes looking for it.
HkTrampoline bodyInfoHook = [](TrampolineStatic(), void* resource, const char* name) -> void* {
    void* info = orig(resource, name);
    if (ownerOf(name))
        field<u16>(info, 0x10) = 0;                     // IsUseBodyHair, IsExistHairNoCap
    // Mario 64's suits: a hat of another colour is still his own. The game would look for where that hat goes on this suit (there
    // is no such file: the head ended up at his feet), and hide the hair under every hat that is not called Mario64.
    if (mario64Color(name) >= 0) {
        field<bool>(info, 0xd) = false;                 // IsUseHeadSuffix
        field<bool>(info, 0xf) = false;                 // IsHideHeadHair
    }
    return info;
};

// The game asks whether the eyes are being moved, without looking whether this model has such animations.
HkTrampoline eyeAnimHook = [](TrampolineStatic(), void* actor, const char* name) -> bool {
    return field<void*>(field<void*>(actor, 0x88), 0x30) && orig(actor, name);
};

// ---- what is in it ----
HkTrampoline closetCreateHook = [](TrampolineStatic(), void* scene, const void* actorInfo, const void* layoutInfo) -> void* {
    sBuilding = true;
    sLists[0].num = 0;
    void* state = orig(scene, actorInfo, layoutInfo);
    sBuilding = false;
    static u8 sNoStrap[0x80];                           // without that hat there is none, and the game writes to it all the same
    if (state && !field<void*>(state, closet::cStrap))
        field<void*>(state, closet::cStrap) = sNoStrap;
    return state;
};
static const ItemList* ownList(void* gameData, int part, const ItemList* suits, const ItemList* hats) {
    if (sBuilding && !sLists[0].num) {
        const ItemList* const game[2] = { suits, hats };
        fillLists(game);
    }
    return &sLists[part];
}
// GameDataHolder + 0x110: suits, + 0x120: hats
HkTrampoline clothListHook = [](TrampolineStatic(), void* gameData) -> const ItemList* {
    const ItemList* list = orig(gameData);
    return sBuilding || sIsOpen ? ownList(gameData, 0, list, list + 1) : list;
};
HkTrampoline capListHook = [](TrampolineStatic(), void* gameData) -> const ItemList* {
    const ItemList* list = orig(gameData);
    return sBuilding || sIsOpen ? ownList(gameData, 1, list - 1, list) : list;
};
// our outfits have the pictures and the texts of the ones they were made from
HkTrampoline textureHook = [](TrampolineStatic(), const char* archive, const char* file, const char* name) -> void* {
    char buffer[wardrobe::cNameSize];
    if (int color = sBuilding ? mario64Color(name) : -1; color >= 0 && exists("Mari4Pictures", "")) {
        snprintf(buffer, sizeof(buffer), "%s%s", cMario64Colors[color].picture, name + 7);
        return orig("ObjectData/Mari4Pictures", "Mari4Pictures", buffer);
    }
    return orig(archive, file, sBuilding ? wardrobe::gameName(name, buffer) : name);
};
HkTrampoline messageHook = [](TrampolineStatic(), const void* user, const char* file, const char* label) -> const char16_t* {
    if ((!sBuilding && !sIsOpen) || !ownerOf(label))
        return orig(user, file, label);
    const char* end = strstr(label, "_Explain");
    const Outfit* outfit = findOutfit(label, end ? end - label : strlen(label));
    if (outfit && outfit->label[0])
        return !end ? outfit->label : !ownerOf(label)->isMario64 ? u"Nobody else can wear this." : strstr(file, "Cap") ? u"A color for his cap and sleeves." : u"A color for his overalls.";
    char buffer[wardrobe::cNameSize];
    return orig(user, file, wardrobe::gameName(label, buffer));
};

// ---- who uses it, and what he sees ----
static int sAsking = -1;                            // the player who stands before it, while the game looks whether he opens it
// The game has one sign for all that can be talked to, the nearest, and listens to both controllers.
HkTrampoline decideHook = [](TrampolineStatic(), void* actor, const float* offset, float pad) -> bool {
    bool isDecided = orig(actor, offset, pad);
    if (sAsking < 0 || !isP2Playing())
        return isDecided;
    int port = playerPort(sAsking);
    return port >= 0 && smoIsPadTriggerA(port) && smoIsPlayerEnableTalkGround(actor);
};
HkTrampoline closetMsgHook = [](TrampolineStatic(), void* closet, const void* msg, void* other, void* self) -> bool {
    void* before = field<void*>(closet, closet::cPuppet);
    void* host = smoGetSensorHost(other);
    sAsking = smoIsSensorPlayer(other) ? playerIndex(host) : -1;
    if (before && sAsking >= 0 && sAsking != sUser) {   // one at a time: the game would forget the one who is in it
        sAsking = -1;
        return false;
    }
    bool result = orig(closet, msg, other, self);
    sAsking = -1;
    void* puppet = field<void*>(closet, closet::cPuppet);
    if (puppet && puppet != before) {
        sUser = playerIndex(host);
        log("2p: player %d at the wardrobe\n", sUser + 1);
    }
    return result;
};
HkTrampoline exeClosetHook = [](TrampolineStatic(), void* scene) -> void {
    sIsOpen = true;
    orig(scene);
    sIsOpen = false;
};
static bool isShown(const char* name, bool isBought) {
    const Character* owner = ownerOf(name);
    return owner ? owner == &userCharacter() : isBought && userCharacter().isMario;
}
// all of Mario's own clothes are his from the start; the other characters' follow their owner
HkTrampoline haveClothHook = [](TrampolineStatic(), void* gameData, const char* name) -> bool {
    bool isMarios = !ownerOf(name);
    return sIsOpen ? isShown(name, isMarios) : isMarios || orig(gameData, name);
};
HkTrampoline haveCapHook = [](TrampolineStatic(), void* gameData, const char* name) -> bool {
    bool isMarios = !ownerOf(name);
    return sIsOpen ? isShown(name, isMarios) : isMarios || orig(gameData, name);
};
HkTrampoline updateItemsHook = [](TrampolineStatic(), void* state) -> void {
    for (int part = 0; part < 2; part++)                // the end of each list, if the game does not set it
        for (int i = 1; i < sLists[part].num; i++)
            field<s32**>(state, closet::cIndices)[part][i] = -1;
    orig(state);
    if (userCharacter().isMario)
        return;
    for (int part = 0; part < 2; part++) {              // the game always starts with Mario's own
        s32* indices = field<s32**>(state, closet::cIndices)[part];
        void** textures = field<void***>(state, closet::cTextures)[part];
        int num = 1;
        while (num < sLists[part].num && indices[num] >= 0)
            num++;
        if (num < 2)
            continue;
        for (int i = 1; i < num; i++) {
            indices[i - 1] = indices[i];
            textures[i - 1] = textures[i];
        }
        indices[--num] = -1;
        void* list = field<void**>(state, closet::cLists)[part];
        smoListInit(list, num);
        smoListSetImages(list, textures, "PicDummy");
        smoSetCounter(field<void*>(state, closet::cCounters[part]), num);
    }
};

// Mario 64's sleeves: part of the body, in the colour of the hat
HkTrampoline closetModelHook = [](TrampolineStatic(), void* state) -> void {
    int suit = field<s32>(state, closet::cSuit), hat = field<s32>(state, closet::cHat), num = field<s32>(state, closet::cEntryNum);
    if (const u8* entries = field<const u8*>(state, closet::cEntries); entries && suit >= 0 && hat >= 0 && suit < num && hat < num)
        wardrobe::tintSleeves(*reinterpret_cast<const char* const*>(entries + suit * closet::cEntrySize + 8),
            *reinterpret_cast<const char* const*>(entries + hat * closet::cEntrySize + 8));
    orig(state);
};

// ---- what he takes ----
// only player 1's Mario changes clothes in the save file
HkTrampoline wearCostumeHook = [](TrampolineStatic(), void* gameData, const char* name) -> bool {
    if (!sIsOpen && (isKept(0) || ownerOf(name)))
        return false;
    if (sIsOpen && isSaved() && takeOurs(0, name))
        return false;
    if (!sIsOpen || isSaved())
        return orig(gameData, name);
    setWears(0, name);
    return false;
};
HkTrampoline wearCapHook = [](TrampolineStatic(), void* gameData, const char* name) -> bool {
    if (!sIsOpen && (isKept(1) || ownerOf(name)))
        return false;
    if (!sIsOpen && !wardrobe::isSaveChecked) {          // a stage starts, with Mario: saved() went into the save file
        wardrobe::isSaveChecked = true;
        config::save();
    }
    if (sIsOpen && isSaved() && takeOurs(1, name))
        return false;
    if (!sIsOpen || isSaved())
        return orig(gameData, name);
    setWears(1, name);
    return false;
};
HkTrampoline costumeRandomModeHook = [](TrampolineStatic(), void* holder) -> void {
    if (!sIsOpen || isSaved())
        orig(holder);
};
HkTrampoline capRandomModeHook = [](TrampolineStatic(), void* holder) -> void {
    if (!sIsOpen || isSaved())
        orig(holder);
};
HkTrampoline costumeRandomHook = [](TrampolineStatic(), void* holder) -> int {
    if (!sIsOpen && isKept(0))
        return 0;
    if (sIsOpen && isSaved())
        takeOurs(0, "Mario");
    if (!sIsOpen || isSaved())
        return orig(holder);
    wearRandom(0);
    return 0;
};
HkTrampoline capRandomHook = [](TrampolineStatic(), void* holder) -> int {
    if (!sIsOpen && isKept(1))
        return 0;
    if (sIsOpen && isSaved())
        takeOurs(1, "Mario");
    if (!sIsOpen || isSaved())
        return orig(holder);
    wearRandom(1);
    return 0;
};

void wardrobe::installHooks() {
    installHeapHooks();
    eyeAnimHook.installAtSym<"_ZN2al16isMtsAnimPlayingEPKNS_9LiveActorEPKc">();
    bodyInfoHook.installAtSym<"_ZN21PlayerCostumeFunction21createBodyCostumeInfoEPN2al8ResourceEPKc">();
    decideHook.installAtSym<"_ZN2rs33checkTriggerDecideWithRequestIconEPN2al9LiveActorERKN4sead7Vector3IfEEf">();
    closetCreateHook.installAtSym<"_ZN21StageSceneStateCloset9tryCreateEPN2al5SceneERKNS0_13ActorInitInfoERKNS0_14LayoutInitInfoE">();
    clothListHook.installAtSym<"_ZN2rs12getClothListE22GameDataHolderAccessor">();
    capListHook.installAtSym<"_ZN2rs10getCapListE22GameDataHolderAccessor">();
    textureHook.installAtSym<"_ZN2al17createTextureInfoEPKcS1_S1_">();
    messageHook.installAtSym<"_ZN2al22getSystemMessageStringEPKNS_17IUseMessageSystemEPKcS4_">();
    closetMsgHook.installAtSym<"_ZN6Closet10receiveMsgEPKN2al9SensorMsgEPNS0_9HitSensorES5_">();
    exeClosetHook.installAtSym<"_ZN10StageScene9exeClosetEv">();
    haveClothHook.installAtSym<"_ZN2rs11isHaveClothE22GameDataHolderAccessorPKc">();
    haveCapHook.installAtSym<"_ZN2rs9isHaveCapE22GameDataHolderAccessorPKc">();
    updateItemsHook.installAtSym<"_ZN21StageSceneStateCloset15updateExistItemEv">();
    closetModelHook.installAtSym<"_ZN21StageSceneStateCloset16appearMarioModelEv">();
    wearCostumeHook.installAtSym<"_ZN16GameDataFunction11wearCostumeE20GameDataHolderWriterPKc">();
    wearCapHook.installAtSym<"_ZN16GameDataFunction7wearCapE20GameDataHolderWriterPKc">();
    costumeRandomModeHook.installAtSym<"_ZN16GameDataFunction20setCostumeRandomModeEPN2al18IUseSceneObjHolderE">();
    capRandomModeHook.installAtSym<"_ZN16GameDataFunction16setCapRandomModeEPN2al18IUseSceneObjHolderE">();
    costumeRandomHook.installAtSym<"_ZN16GameDataFunction17wearCostumeRandomEPN2al18IUseSceneObjHolderE">();
    capRandomHook.installAtSym<"_ZN16GameDataFunction13wearCapRandomEPN2al18IUseSceneObjHolderE">();
}
