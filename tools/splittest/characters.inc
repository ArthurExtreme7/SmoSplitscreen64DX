// Scripted test: every character once, two per stage load, turning around next to each other under the shared camera.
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
static const int cPairs[][2] = { { 1, 2 }, { 3, 4 }, { 5, 6 }, { 7, 8 }, { 9, 1 } };
HkTrampoline tTrigA = [](TrampolineStatic(), int port) -> bool { return (!sP1.actor || (tStageNo == 1 && tStage < 200)) && who(port) == 0 && tFrame % 40 == 0; };
HkTrampoline tStick = [](TrampolineStatic(), int port) -> const float* {
    static float v[2][2];
    int p = who(port);
    v[p][0] = v[p][1] = 0;
    if (tStage > 640) v[p][1] = 0.9f;
    return v[p];
};
HkTrampoline tDraw = [](TrampolineStatic(), void* seq) -> void {
    tFrame++;
    if (sScene != tScene) { tScene = sScene; if (sScene) { tStageNo++; tStage = 0; } }
    if (sP1.actor && sStageFrames <= 2) tStage++;
    int n = tStageNo < 1 ? 0 : tStageNo > 5 ? 4 : tStageNo - 1;
    if (tFrame < 3) { gSettings.camera = cCameraShared; gSettings.character[0] = cPairs[0][0]; gSettings.character[1] = cPairs[0][1]; }
    if (sP2InPlay) {
        static float home[3];
        if (tStage == 300) memcpy(home, smoGetTrans(sP1.actor), 12);
        if (tStage > 300 && tStage < 640)
            for (int p = 0; p < 2; p++) { const float* at = smoGetTrans(playerOf(p)); tPlace(p, home[0] + (p ? 110 : -110), at[1], home[2], tStage * 0.0262f); }
        if (tStage == 301 || tStage == 700) log("2p: TEST stage %d: %s and %s\n", tStageNo, gCharacters[cPairs[n][0]].name, gCharacters[cPairs[n][1]].name);
        if (tStage == 720 && tStageNo < 5) { gSettings.character[0] = cPairs[n + 1][0]; gSettings.character[1] = cPairs[n + 1][1]; tGoTo("start", "CapWorldHomeStage", -1); }
    }
    orig(seq);
};
static void installTest() {
    tTrigA.installAtSym<"_ZN2al13isPadTriggerAEi">();
    tStick.installAtSym<"_ZN2al12getLeftStickEi">();
    tDraw.installAtSym<"_ZN10GameSystem8movementEv">();
}
