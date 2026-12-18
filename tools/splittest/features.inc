// Scripted test of the mod's features. Player 1 stands still most of the time.
static int tFrame, tStage, tStageNo;
static void* tScene;
static bool testSeparate() { return tStageNo > 1 || tStage > 420; }
static int who(int port) { return port >= 0 && port == smoGetPlayerPort(1) ? 1 : 0; }
bool tMenuUp(int player) { return tStageNo == 1 && player == 0 && tStage == 560; }
static void tPlace(int player, float x, float y, float z, float yaw) {
    const float t[3] = { x, y, z };
    smoSetTrans(playerOf(player), t);
    smoSetVelocityZero(playerOf(player));
    setPose(playerOf(player), yaw);
}
extern "C" bool tIsInvalid(const void*) SMO(_ZN2rs20isInvalidChangeStageEPKN2al9LiveActorE);
extern "C" bool tIsTarget(const void*) SMO(_ZN2al12isAreaTargetEPKNS_9LiveActorE);
extern "C" void* tFindArea(const void*, const char*, const float*) SMO(_ZN2al14tryFindAreaObjEPKNS_11IUseAreaObjEPKcRKN4sead7Vector3IfEE);
static void tGoTo(const char* id, const char* stage, int scenario) {
    alignas(16) static u8 info[0x800];
    memset(info, 0, sizeof(info));
    void* accessor = nullptr;
    smoMakeGameDataAccessor(&accessor, static_cast<u8*>(sP1.actor) + off::cSceneObjHolder);
    smoChangeStageInfoCtor(info, accessor, id, stage, false, scenario, 0);
    smoTryChangeStage(accessor, info);
    log("2p: TEST to %s\n", stage);
}
HkTrampoline tTrigA = [](TrampolineStatic(), int port) -> bool {
    if (!sP1.actor || (tStageNo == 1 && tStage < 200)) return who(port) == 0 && tFrame % 40 == 0;
    return tStageNo == 1 && tStage == 1830 && who(port) == 0;                    // player 1 breaks free
};
HkTrampoline tTrigB = [](TrampolineStatic(), int port) -> bool { return tStageNo == 1 && tStage == 900 && who(port) == 0; };
HkTrampoline tTrigY = [](TrampolineStatic(), int port) -> bool {
    if (tStageNo == 4) return who(port) && tStage > 340 && tStage % 90 == 0;
    if (tStageNo != 1) return false;
    if (who(port) == 0) return tStage == 1420 || tStage == 1560;                 // picks up, throws
    return tStage == 1720;
};
HkTrampoline tRepRight = [](TrampolineStatic(), int port) -> bool { return tStageNo == 1 && who(port) == 0 && (tStage == 660 || tStage == 780); };
HkTrampoline tStick = [](TrampolineStatic(), int port) -> const float* {
    static float v[2][2];
    int p = who(port);
    v[p][0] = v[p][1] = 0;
    if (tStageNo == 1 && p == 1 && tStage > 920 && tStage < 1180) { v[p][0] = 0.7f; v[p][1] = 0.7f; }   // away from player 1, shared camera
    if (tStageNo == 1 && p == 0 && tStage > 1460 && tStage < 1540) v[p][0] = 0.9f;                      // carries him
    if (tStageNo == 1 && p == 1 && tStage > 1750 && tStage < 1810) v[p][0] = -0.9f;
    if (tStageNo > 1 && tStage > 200 && tStage < 260) v[p][p] = p ? 0.8f : -0.8f;
    return v[p];
};
HkTrampoline tDraw = [](TrampolineStatic(), void* seq) -> void {
    tFrame++;
    if (sScene != tScene) { tScene = sScene; if (sScene) { tStageNo++; tStage = 0; log("2p: TEST stage %d\n", tStageNo); } }
    if (sP1.actor && sStageFrames <= 2) tStage++;
    if (sP2.actor && tStageNo == 1 && sStageFrames <= 2) {
        static float home[3];
        if (tStage == 400) memcpy(home, smoGetTrans(sP1.actor), 12);
        if (tStage == 1200) gSettings.camera = cCameraVertical;
        if (tStage == 1395 || tStage == 1690) {     // the one who picks up stays, the other one stands before him
            int by = tStage == 1690;
            float f[3]; frontOf(playerOf(by), f);
            const float* at = smoGetTrans(playerOf(by));
            tPlace(1 - by, at[0] + f[0] * 90, at[1] + 5, at[2] + f[2] * 90, 0);
        }
        if (tStage == 1960) smoGetLifeMaxUp(sP1.actor);
        if (tStage == 2100) sOtherLife.hitPoint = 2, sOtherLife.hasMaxUp = false;
        if (tStage % 100 == 0) log("2p: TEST %d: camera %d split %d p2 %d carrier %d life %d/%d p1 %.0f %.0f %.0f p2 %.0f %.0f %.0f\n", tStage, gSettings.camera,
            sSplit, sP2InPlay, sCarrier, field<s32>(hitPointData(), off::cHitPoint), sOtherLife.hitPoint, smoGetTrans(sP1.actor)[0], smoGetTrans(sP1.actor)[1],
            smoGetTrans(sP1.actor)[2], smoGetTrans(sP2.actor)[0], smoGetTrans(sP2.actor)[1], smoGetTrans(sP2.actor)[2]);
        if (tStage == 2200) tGoTo("start", "CapWorldHomeStage", -1);
    }
    // stage 2, the Cap Kingdom: player 2 through a door. Stage 3: on to its first scenario. Stage 4: he rides the wire out.
    if (tStageNo == 2 && sP2InPlay && tStage > 300) tStage % 200 < 100 ? tPlace(1, 4631, -850 + tStage % 100, -3641, 0) : tPlace(1, 5457, 5130 + tStage % 100, -3934, 0);
    if (tStageNo == 2 && sP2InPlay && tStage % 200 == 0) {
        PlayerContext context(1);
        log("2p: TEST area: invalid %d target %d found %p in %d\n", tIsInvalid(sP2.actor), tIsTarget(sP2.actor),
            tFindArea(static_cast<u8*>(sP2.actor) + 0x28, "ChangeStageArea", smoGetTrans(sP2.actor)), smoIsInChangeStageArea(sP2.actor, nullptr));
    }
    if (tStageNo == 3 && sP2.actor && tStage == 300) tGoTo("start", "CapWorldHomeStage", 1);
    if (tStageNo == 4 && sP2InPlay && tStage > 300 && tStage < 1200 && !isCapturing(sP2.actor)) tPlace(1, 6364 - 350, 8120, -6010, 1.5708f);
    if (tStageNo > 1 && tStage % 100 == 1) log("2p: TEST stage %d frame %d: p2 %p in play %d life %d demo %d capturing %d at %.0f %.0f %.0f\n", tStageNo, tStage, sP2.actor, sP2InPlay, sOtherLife.hitPoint,
        sP2.actor ? smoIsActiveDemo(sP1.actor) : -1, sP2.actor ? isCapturing(sP2.actor) : 0, sP2.actor ? smoGetTrans(sP2.actor)[0] : 0, sP2.actor ? smoGetTrans(sP2.actor)[1] : 0, sP2.actor ? smoGetTrans(sP2.actor)[2] : 0);
    orig(seq);
};
static void installTest() {
    tTrigA.installAtSym<"_ZN2al13isPadTriggerAEi">();
    tTrigB.installAtSym<"_ZN2al13isPadTriggerBEi">();
    tTrigY.installAtSym<"_ZN2al13isPadTriggerYEi">();
    tRepRight.installAtSym<"_ZN2al16isPadRepeatRightEi">();
    tStick.installAtSym<"_ZN2al12getLeftStickEi">();
    tDraw.installAtSym<"_ZN10GameSystem8movementEv">();
}
