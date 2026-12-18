// Scripted test: A through the menus, then both players stand still. Player 1 is held near / far away in turns of 200
// frames, and player 2's camera turns a little after each pair.
static int tFrame, tStage;
static bool tFar;
static float tHome[3];
static bool testSeparate() { return true; }
static int who(int port) { return port >= 0 && port == smoGetPlayerPort(1) ? 1 : 0; }
HkTrampoline tTrigA = [](TrampolineStatic(), int port) -> bool {
    return (!sP2.actor || tStage < 200) && who(port) == 0 && tFrame % 40 == 0;
};
HkTrampoline tStick = [](TrampolineStatic(), int port) -> const float* {
    static float v[2][2];
    int p = who(port);
    v[p][0] = v[p][1] = 0;
    if (sP2.actor && tStage >= 260 && tStage < 600) {
        float a = p ? 1.2f : tStage * 0.012f;
        if (p || tStage % 400 < 120) { v[p][0] = cosf(a); v[p][1] = sinf(a); }
    }
    return v[p];
};
HkTrampoline tRight = [](TrampolineStatic(), int port) -> const float* {
    static float v[2];
    v[0] = sP2.actor && who(port) && tStage > 700 && (tStage - 700) % 400 < 45 ? 0.6f : 0; v[1] = 0;
    return v;
};
HkTrampoline tDraw = [](TrampolineStatic(), void* seq) -> void {
    tFrame++;
    tStage = sP1.actor && sStageFrames <= 2 ? tStage + 1 : sP1.actor ? tStage : 0;
    if (sP2.actor && tStage == 690) {
        float* t = const_cast<float*>(smoGetTrans(sP2.actor));
        memcpy(tHome, smoGetTrans(sP1.actor), 12);
        t[0] = tHome[0] + 300; t[1] = tHome[1] + 200; t[2] = tHome[2];
    }
    tFar = tStage > 700 && (tStage - 700) % 400 >= 200;
    if (sP2.actor && tStage > 700) {
        float* t = const_cast<float*>(smoGetTrans(sP1.actor));
        smoSetVelocityZero(sP1.actor);
        t[0] = tHome[0] + (tFar ? 2000 : 0); t[1] = tHome[1] + (tFar ? 4000 : 0); t[2] = tHome[2] + (tFar ? 14000 : 0);
        if ((tStage - 700) % 200 == 0) log("2p: FAR %d frame %u\n", tFar, tF);
    }
    orig(seq);
};
static void installTest() {
    tRight.installAtSym<"_ZN2al13getRightStickEi">();
    tTrigA.installAtSym<"_ZN2al13isPadTriggerAEi">();
    tStick.installAtSym<"_ZN2al12getLeftStickEi">();
    tDraw.installAtSym<"_ZN10GameSystem8movementEv">();
}
