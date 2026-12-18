// Where the characters' archives go. The game has a list of which archive belongs in which heap, and puts what is not on it
// in the kingdom's, where it stays until one leaves the kingdom. New Donk City leaves 56 MB of that heap, the costumes in a
// wardrobe need more. So they get a heap of their own, in the scene's, that goes when the scene does.
#include "wardrobe.h"
#include "game.h"
#include "menu.h"

#include "hk/hook/Trampoline.h"

#include <cstring>

namespace {
    constexpr const char* cCategory = "TwoPlayerOutfits";
    constexpr int cMaxArchives = 0x400;
    constexpr size cMB = 1 << 20;
    constexpr size cSizeWardrobe = wardrobe::cRoomForAll + 4 * cMB;    // all that two characters have
    constexpr size cLeave = 48 * cMB;                                   // for the rest of the scene

    void* sHeap;
    bool sFailed;                           // no room: as the game does it
    bool sHasStaleEntries;                  // the file loader remembers archives that are gone

    SmoSafeString string(const char* str) { return { smoSafeStringVtable(), str }; }

    // What two players wear, for the biggest outfits they have (body and hat may be of two), and a third more. No more than that:
    // big stages need all the rest of the scene's heap.
    size sizeWorn(int player, int index) {
        const Character& character = gCharacters[index];
        if (character.isMario && !wardrobe::isOurs(wardrobe::worn(player, index, 0)) && !wardrobe::isOurs(wardrobe::worn(player, index, 1)))
            return 0;                                                   // the game's own costumes go elsewhere
        if (character.isMario64)
            return 8 * cMB;                                             // 5.6
        characters::measure(index);
        size suit = 0, hat = 0;
        for (int i = 0; i < character.outfitNum; i++) {
            suit = character.outfits[i].suitSize > suit ? character.outfits[i].suitSize : suit;
            hat = character.outfits[i].hatSize > hat ? character.outfits[i].hatSize : hat;
        }
        return (suit + hat + character.sharedSize) * 4 / 3 + 2 * cMB;
    }
    size sizeWorn() {
        size sum = 2 * cMB;
        for (int i = 0; i < 2; i++) {                                   // those of this stage, and of the next one if that comes now
            size now = sizeWorn(i, wardrobe::playing[i]), next = sizeWorn(i, gSettings.character[i]);
            sum += now > next ? now : next;
        }
        return sum;
    }
    bool createHeap() {
        if (sHeap || sFailed)
            return sHeap;
        void* scene = smoGetSceneHeap();
        if (!scene)
            return false;
        size free = smoHeapMaxAllocatable(scene), size = wardrobe::isBuilding() ? cSizeWardrobe : sizeWorn();
        sFailed = free < size + cLeave;
        if (!sFailed) {
            SmoSafeString name = string(cCategory);
            sHeap = smoCreateFrameHeap(size, &name, scene, 8, 1, true);
            sFailed = !sHeap;
        }
        log("2p: outfit heap of %d MB, scene had %d MB%s\n", int(size / cMB), int(free / cMB), sFailed ? ": NO ROOM" : "");
        if (sFailed)
            return false;
        SmoSafeString name = string(cCategory);
        smoAddResourceCategory(&name, cMaxArchives, sHeap);
        return true;
    }
}

HkTrampoline categoryHook = [](TrampolineStatic(), const void* system, const SmoSafeString* path) -> const char* {
    return characters::isOurs(path->str) && createHeap() ? cCategory : orig(system, path);
};
HkTrampoline destroyHeapHook = [](TrampolineStatic(), bool withResources) -> void {
    if (sHeap) {
        log("2p: outfit heap had %d MB left\n", int(smoHeapMaxAllocatable(sHeap) / cMB));
        SmoSafeString name = string(cCategory);
        smoRemoveResourceCategory(&name);
        smoHeapDestroy(sHeap);
        sHeap = nullptr;
        sHasStaleEntries = true;
    }
    sFailed = false;
    orig(withResources);
};
HkTrampoline createHeapHook = [](TrampolineStatic(), const char* stage, bool fromBack) -> void {
    orig(stage, fromBack);
    if (sHasStaleEntries)                   // the game only does this when it had to make new heaps for everything
        smoClearFileLoader();
    sHasStaleEntries = false;
};

void wardrobe::installHeapHooks() {
    categoryHook.installAtSym<"_ZNK2al14ResourceSystem25findCategoryNameFromTableERKN4sead14SafeStringBaseIcEE">();
    destroyHeapHook.installAtSym<"_ZN2al16destroySceneHeapEb">();
    createHeapHook.installAtSym<"_ZN2al15createSceneHeapEPKcb">();
}
