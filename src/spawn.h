// Whoever comes to the other player (teleports, pops out of a bubble, joins) while that one is in a capture gets one of his own: to fly along with
// him, or to not burn in his lava. The enemy is made on the spot, and vanishes when he leaves it. Which ones: tools/spawn_data.py. See spawn.cpp.
#pragma once

namespace spawn {
    extern const char* const cNames[];
    constexpr int cNum = 26;                // (checked in spawn.cpp)

    // what a player does about it, for main.cpp to say how. All of these run as the player
    struct Player {
        int index;
        void* actor;
        void* hackCap;
        bool isFree, isCapturing;
    };
    int kindOf(const char* capture);        // as the game calls it; -1: nobody gets one of those
    void start(int player, int kind);       // he gets one, next to the other player
    bool isHolding(int player);             // it is not there yet: he waits above the other one, without moving
    void update(const Player& player);      // each frame, after his movement or instead of it
    // main.cpp has these
    void captureBubble(const Player& player, void* bubble);     // without Cappy
    void putCapOn(const Player& player);
    void* hackedActor(int player);          // what he has captured, or nullptr
    const char* captureOf(int player);      // and its name

    void beforeEndInit(void* scene, const void* info);  // the stage is nearly set up: room for what comes later
    void control(void* scene);              // when a frame's movement is over: enemies are made here
    void forget();                          // the stage goes
    bool isMaking();
    bool isOurs(const void* actor);
    bool isHarmless(int player, const void* sensor);    // of what he is about to capture: it does not hit him
    const char* text(int player);           // what he should know, or nullptr

    // lists of what moves and is drawn: each actor made here gets an entry of its own, those of the stage are full
    struct OwnEntry {
        OwnEntry(void* list, bool isModel);
        ~OwnEntry();
        void* list;
        bool isModel;
        int num;
    };
    void installHooks();
}
