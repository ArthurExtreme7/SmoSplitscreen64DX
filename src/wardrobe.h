// What each player wears, and the wardrobe that shows only what his character (characters.h) can wear.
#pragma once

#include "characters.h"

#include <hk/types.h>

namespace wardrobe {
    constexpr size cNameSize = 64;
    constexpr size cRoomForAll = 92 << 20;  // in the wardrobe: the outfits of two characters

    extern int playing[2];                  // the characters in this stage; gSettings has those of the next one
    void startStage();
    bool isMario64(int player);
    // what a player wears, or wore last, as a character (part: suit, hat). nullptr: the game's save file has that
    const char* worn(int player, int character, int part);
    void setWorn(int player, int character, int part, const char* name);    // only if that character can wear it
    bool isOurs(const char* name);          // an outfit of a character other than Mario

    // what a player wears; nullptr: what the save file says
    const char* costume(int player);
    const char* cap(int player);
    // the game's costume that an outfit was made from ("MarilCook" -> "MarioCook"), for those who ask about clothes
    const char* gameName(const char* outfit, char (&buffer)[cNameSize]);
    void tintSleeves(const char* suit, const char* hat);    // Mario 64's, on a body that is loaded: they have the hat's colour
    // Mario's, as the save file says. Earlier versions wrote other characters' costumes there: one that he never bought is undone
    const char* saved(void* gameData, const char* name, int part);
    extern bool isSaveChecked;              // that was done (kept in the settings)
    bool isOpen();                          // the wardrobe's screen is up
    int user();                             // the player it is for
    bool isBuilding();                      // its costumes are being loaded
    void installHooks();
    void installHeapHooks();                // outfit_heap.cpp
}

namespace voice {
    void startStage();                      // loads them, the first time
    void forgetPlayers();
    void startPlayer(int player);           // the sounds of what is created until endPlayer are his
    void endPlayer();
    void installHooks();
}

// main.cpp
void log(const char* fmt, ...);
int playerIndex(const void* actor);         // 0 or 1
int playerPort(int player);                 // below 0: no controller
bool isP2Playing();
bool hasLifeUp(int player);                 // he has the extra life of a Life-Up Heart
bool spendLifeUp(int player);               // it is used up now. False: he has none
int runningPlayer();                       // whose code runs now
void* playerActor(int player);
const float* playerTrans(int player);       // nullptr: not out in the world
const void* smoSafeStringVtable();
