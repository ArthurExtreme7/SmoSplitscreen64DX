// Super Mario 64's Mario, for either player or both: see mario64.cpp. main.cpp calls in here from the hooks of its own.
#pragma once

#include <cstddef>
#include <cstdint>

namespace mario64 {
    constexpr int cNoPad = -2;                  // no controller (-1 is the main one, as for al::isPad...)

    void installHooks();
    void forgetStage();                         // the stage and its actors are gone

    // around PlayerActorHakoniwa::initPlayer. suit, hat: what he wears, for his colours
    bool startInit(int player, const char* suit, const char* hat);     // false: he is somebody else (or there is no ROM)
    void endInit(int player, void* actor, const void* initInfo);

    bool isOn(int player);                      // this player is Mario 64 in this stage
    bool isOut(int player);                     // and in the world himself: no capture, no cutscene

    // around his player's movement, as him. hasMenu: the mod's menu has his pad
    void beforeMove(int player, void* actor, int port, bool hasMenu);
    void afterMove(int player);
    void wait(int player);                      // the other player's cutscene: he stays as he is
    void draw();                                // both, once a frame, when nobody moves any more

    void leave(int player);                     // out of the world
    void enter(int player, bool isRevived);     // and back, where his player is
    void floatAt(int player, const float* at);  // after leave(): only drawn, as he was, there
    void die(int player);                       // where his player is; Odyssey's death runs
    void warped(int player);                    // his player was put somewhere else

    bool isMoonJingle();                        // SM64's star jingle plays, or is about to
    void gotMoon(int collector);                // without its cutscene (two players): the star dance
    void heal(int player, uint32_t counter);    // 4 a wedge
    void fill(int player);                      // all 8 wedges at once: he got a Life-Up Heart
    bool isFull(int player);                    // (whoever is not Mario 64 is)
    void updateGauge(void* counterLife, int player, bool isLifeUp);     // isLifeUp: the gauge of the Life-Up Heart

    bool attackSensor(int player, void* my, void* other);   // true: it was his, not Odyssey Mario's
    bool receiveMsg(int player, const void* msg);           // true: he takes it

    // carrying each other
    bool canCarry(int player);
    bool isPunching(int player, const float* at, float radius = 0);     // his fist reaches that place, or something that big there
    bool pickUp(int player);
    int heldStatus(int player);                 // 1: holds the other one, 2: just threw him, 0 or 3: not any more
    void dropHeld(int player);
    void hands(int player, float* at, float* yaw);          // where whom he holds is
    void handsMtx(int player, bool isUp, float* mtx34);     // the same for the game's objects (isUp: those it holds overhead)
    float facing(int player);
    void startHeld(int player);
    void hold(int player, const float* at, float yaw, const float* mtx34 = nullptr);    // every frame he is carried. mtx34: how he is turned, if not just by yaw
    void push(int player, const float* by);                 // the other player is in his way
    void hideHeld(int player, bool isHidden);
    enum class Release { Fall, Jump, Throw };
    void release(int player, Release how, const float* from);   // from: the one who held him (he is not let go behind a wall)
    bool isHeld(int player);

    struct Hud {
        bool show;
        unsigned caps;                          // those he wears: 1 wing, 2 metal, 4 vanish
        unsigned locked;                        // those that wait for the next moon (grey)
        bool vanishSlot;                        // D-pad Down is the vanish cap (not Snapshot Mode)
    };
    Hud hud(int player);
}
