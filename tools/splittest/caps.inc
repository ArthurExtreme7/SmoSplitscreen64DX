// Scripted test: thrown caps. Mario with his first extra outfit and the first character of the folders, then the next two
static int tFrame, tStage, tStageNo;
static void* tScene;
static bool testSeparate() { return true; }
static int who(int port) { return port >= 0 && port == smoGetPlayerPort(1) ? 1 : 0; }
bool tMenuUp(int) { return false; }
static void tPlace(int player, float x, float y, float z, float yaw) {
    const float t[3] = { x, y, z };
    smoSetTrans(playerOf(player), t);
    smoSetVelocityZero(playerOf(player));
    setPose(playerOf(player), yaw);
}
static void tGoTo(const char* id, const char* stage, int scenario) {
    alignas(16) static u8 info[0x800];
    memset(info, 0, sizeof(info));
    void* accessor = nullptr;
    smoMakeGameDataAccessor(&accessor, static_cast<u8*>(sP1.actor) + off::cSceneObjHolder);
    smoChangeStageInfoCtor(info, accessor, id, stage, false, scenario, 0);
    smoTryChangeStage(accessor, info);
    log("2p: TEST to %s\n", stage);
}
static bool tThrow(int port, bool isHeld) { int f = tStage - 250; (void)port; return tStageNo >= 2 && sP2InPlay && f > 0 && (isHeld ? f % 160 < 70 : f % 160 == 0); }
HkTrampoline tTrigA = [](TrampolineStatic(), int port) -> bool { return !sP1.actor && who(port) == 0 && tFrame % 40 == 0; };
HkTrampoline tTrigY = [](TrampolineStatic(), int port) -> bool { return tThrow(port, false); };
HkTrampoline tHoldY = [](TrampolineStatic(), int port) -> bool { return tThrow(port, true); };
static void tBe(int p, int c) { gSettings.character[p] = c; for (int part = 0; part < 2; part++) if (gCharacters[c].outfitNum) wardrobe::setWorn(p, c, part, gCharacters[c].outfits[0].name); }
HkTrampoline tStick = [](TrampolineStatic(), int port) -> const float* {
    static float v[2][2];
    int p = who(port);
    v[p][0] = v[p][1] = 0;
    if (false) v[p][1] = 0.9f;
    return v[p];
};
HkTrampoline tDraw = [](TrampolineStatic(), void* seq) -> void {
    tFrame++;
    if (sScene != tScene) { tScene = sScene; if (sScene) { tStageNo++; tStage = 0; } }
    if (sP1.actor && sStageFrames <= 2) tStage++;

    if (sP2InPlay && tStageNo >= 2 && tStage > 200 && tStage < 250) {           // apart, and to the camera's left and right
        static float home[3];
        if (tStage == 201) memcpy(home, smoGetTrans(sP1.actor), 12);
        for (int p = 0; p < 2; p++) { const float* at = smoGetTrans(playerOf(p)); tPlace(p, home[0] + (p ? 150 : -150), at[1], home[2], p ? 1.2f : -1.2f); }
    }
    if (tStageNo == 1 && tStage == 150) { tBe(0, 0); tBe(1, 2); tGoTo("start", "CapWorldHomeStage", -1); }
    if (tStageNo == 2 && tStage == 800) { tBe(0, 3); tBe(1, 4); tGoTo("start", "CapWorldHomeStage", -1); }
    orig(seq);
};
static void installTest() {
    tTrigY.installAtSym<"_ZN2al13isPadTriggerYEi">(); tHoldY.installAtSym<"_ZN2al10isPadHoldYEi">();
    tTrigA.installAtSym<"_ZN2al13isPadTriggerAEi">();
    tStick.installAtSym<"_ZN2al12getLeftStickEi">();
    tDraw.installAtSym<"_ZN10GameSystem8movementEv">();
}
