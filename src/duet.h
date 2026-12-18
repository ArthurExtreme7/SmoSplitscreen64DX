// Cutscenes for two: the one who is in it steps to the side, and the other one stands next to him as his mirror image. See duet.cpp.
#pragma once

namespace duet {
    enum Pair { Players, StandIns, cPairNum };      // the players themselves, or the actor who plays player 1 in some cutscenes and his double
    // both are the actors with the body's model. Until stop() the follower's pose is the leader's, mirrored
    void start(Pair pair, void* leader, void* follower);
    void stop(Pair pair);
    void forget();                                  // the stage goes
    bool isOn(Pair pair);
    void spot(Pair pair, const float* at, float* trans);    // where the follower is when the leader is at that place

    void installHooks();
    // main.cpp has these
    bool wantsDouble();                             // there are two players
    void dressAs(int player);                       // whose clothes the next stand-in wears
}
