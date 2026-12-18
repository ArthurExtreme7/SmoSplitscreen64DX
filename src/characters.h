// Who the players can be. Mario and Mario 64 are always there; every folder in romfs/Characters is one more. What is in it are costume
// mods as they can be downloaded: archives that replace the game's costumes (MarioCook.szs...). Here they get names of their own while
// they are loaded (character_patch.h), so that the game's costumes stay as they are. How a folder may look is explained in
// "characters/HOW TO ADD A CHARACTER.txt".
#pragma once

#include <hk/types.h>

struct Outfit {
    enum Kind : u8 { cSuit = 1, cHat = 2, cBoth = 3 };
    char name[48];                          // "MarilCook": the game's costume it replaces, with the letter of its folder
    Kind kind;
    char16_t label[40];                     // empty: what the game calls that costume
    u32 suitSize, hatSize;                  // in memory, about. See characters::measure
};
struct Character {
    char name[48];
    const Outfit* outfits;
    int outfitNum;                          // Mario has the game's own costumes too
    int order;
    bool hasMarioVoice;                     // where he has no sounds of his own (voice.cpp)
    bool isMario, isMario64;                // sm64/mario64.h: his outfits are colours, see mario64_colors.h
    bool hasCapEyes;                        // Cappy opens his eyes on his cap
    u32 sharedSize;                         // in memory, whatever he wears
    bool isMeasured;
};
extern Character gCharacters[];
extern int gCharacterNum;

namespace characters {
    constexpr int cMaxCharacters = 40, cMaxSoundPath = 320;

    void scan();                            // once; later calls do nothing. Before it there is only Mario
    int find(const char* name);             // -1: he is not installed
    bool isOurs(const char* path);          // "ObjectData/Maril...": an archive of ours, or one of Mario 64's
    const Character* ownerOf(const char* name);                     // nullptr: one of the game's costumes
    const Outfit* findOutfit(const char* name, size length);
    const Outfit* firstOutfit(const Character& character, int part);    // part: 0 suit, 1 hat. nullptr: he has none
    bool exists(const char* name, const char* suffix);
    // the sound files in his folders, one after the other: the name of the file, and its path. nullptr: there are no more
    const char* sound(int character, int which, char (&path)[cMaxSoundPath]);
    void measure(int character);            // the sizes of his outfits
    // an outfit in the settings file: letters change with what is installed, so there it is "Folder/MarioCook"
    void toText(char* out, size outSize, const char* name);
    const char* fromText(int character, const char* text);          // nullptr: he does not have that one
    void installHooks();
}
