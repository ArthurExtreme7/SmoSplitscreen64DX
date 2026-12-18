// Scripted test: two characters (DEFS: W1="\"Luigi\"" W2="\"Wario\""), and the wardrobe, first for player 2 and then for player 1.
static int tFrame, tStage, tStageNo, tOpen, tCloset;
static void *tScene, *tClosetActor;
static bool testSeparate() { return true; }
static int who(int port) { return port >= 0 && port == smoGetPlayerPort(1) ? 1 : 0; }
bool tMenuUp(int) { return false; }
static void tPlace(int player, float x, float y, float z, float yaw) {
    const float t[3] = { x, y, z };
    smoSetTrans(playerOf(player), t);
    smoSetVelocityZero(playerOf(player));
    setPose(playerOf(player), yaw);
}
static void tGoTo(const char* id, const char* stage) {
    alignas(16) static u8 info[0x800];
    memset(info, 0, sizeof(info));
    void* accessor = nullptr;
    smoMakeGameDataAccessor(&accessor, static_cast<u8*>(sP1.actor) + off::cSceneObjHolder);
    smoChangeStageInfoCtor(info, accessor, id, stage, false, -1, 0);
    smoTryChangeStage(accessor, info);
    log("2p: TEST to %s\n", stage);
}
extern "C" void* tWorldHeap() SMO(_ZN2al20getWorldResourceHeapEv);
static bool tSelecting;
static u64 tNow() { u64 t; asm volatile("mrs %0, cntpct_el0" : "=r"(t)); return t; }
static float tMs(u64 t) { return t / 19200.0f; }
static float tGuest, tWorst, tWorstGuest, tSum[4], tMax[4];
static int tSlow[4], tNum[4];
constexpr int cGap = 25, cPress = 23;      // presses in a row of hats or suits; twice each
static int tPress() { return tStageNo == 3 && tCloset >= 120 && (tCloset - 120) % cGap == 0 ? (tCloset - 120) / cGap : -1; }
HkTrampoline tSelect = [](TrampolineStatic(), void* state) -> void { tSelecting = true; u64 t = tNow(); orig(state); tGuest = tMs(tNow() - t); };
HkTrampoline tClosetInit = [](TrampolineStatic(), void* closet, const void* info) -> void { orig(closet, info); tClosetActor = closet; };
HkTrampoline tTrigA = [](TrampolineStatic(), int port) -> bool {
    int p = who(port);
    if (menu::isOpen()) return tOpen == (p ? 150 : 120);
    if (!sP1.actor) return p == 0 && tFrame % 40 == 0;
    if (tCloset > 0) return p == 0 && tCloset == (tStageNo == 3 ? 120 + cGap * (cPress * 4 + 1) : 200);
    if (tStageNo == 1) return p == 0 && tFrame % 40 == 0 && tStage < 60;
    if (tStageNo == 2) return tStage > 120 && tStage < 400 && tStage % 60 == (p ? 30 : 0);
    if (tStageNo == 3) return p == 0 && tStage > 260 && tStage % 30 == 0;
    if (tStageNo == 4) return p == 1 && tStage > 360 && tStage % 30 == 0;
    return false;
};
HkTrampoline tDown = [](TrampolineStatic(), int port) -> bool { return menu::isOpen() && tOpen == (who(port) ? 70 : 50); };
HkTrampoline tRight = [](TrampolineStatic(), int port) -> bool { return who(port) == 0 && ((tPress() >= 0 && tPress() < cPress * 4) || (tStageNo == 4 && tCloset == 100)); };
HkTrampoline tUiDown = [](TrampolineStatic(), int port) -> bool { return who(port) == 0 && tStageNo == 3 && tCloset == 120 + cGap * cPress * 2 - 10; };
HkTrampoline tStick = [](TrampolineStatic(), int) -> const float* { static float v[2]; v[0] = v[1] = 0; return v; };
HkTrampoline tDraw = [](TrampolineStatic(), void* seq) -> void {
    tFrame++;
    if (sScene != tScene) { tScene = sScene; if (sScene) { tStageNo++; tStage = 0; } }
    if (sP1.actor && sStageFrames <= 2) tStage++;
    tOpen = menu::isOpen() ? tOpen + 1 : 0;
    static u64 last; u64 now = tNow(); float frame = tMs(now - last); last = now;
    if (tCloset > 121 && tStageNo == 3) {
        int pass = (tCloset - 121) / cGap / cPress;
        if (pass < 4) {
            if (frame > tWorst) tWorst = frame;
            if (tGuest > tWorstGuest) tWorstGuest = tGuest;
            if (tPress() >= 0 || pass != (tCloset - 120) / cGap / cPress) {
                tNum[pass]++; tSum[pass] += tWorst; if (tWorst > tMax[pass]) tMax[pass] = tWorst; if (tWorst > 40) tSlow[pass]++;
                log("2p: TEST pass %d switch %d: worst frame %.0f ms, of which select %.1f ms\n", pass, tNum[pass], tWorst, tWorstGuest);
                tWorst = tWorstGuest = 0;
                if (tNum[pass] == cPress - 1) log("2p: TEST PASS %d: mean %.0f ms, max %.0f ms, over 40 ms: %d\n", pass, tSum[pass] / tNum[pass], tMax[pass], tSlow[pass]);
            }
        }
    }
    if (tSelecting) { tCloset++; tSelecting = false; } else tCloset = 0;
    if (sP1.actor && (tStage == 100 || tStage == 5)) {
        const float* at = smoGetTrans(sP1.actor);
        log("2p: TEST stage %d frame %d: player 1 at %.0f %.0f %.0f, %s + %s; %s + %s\n", tStageNo, tStage, at[0], at[1], at[2], wardrobe::costume(0), wardrobe::cap(0),
            wardrobe::costume(1), wardrobe::cap(1));
    }
    if (sP1.actor && tFrame % 300 == 0 && tWorldHeap()) log("2p: TEST world heap has %d MB, outfit heap made %d\n", int(smoHeapMaxAllocatable(tWorldHeap()) >> 20), tStageNo);
    if (tCloset == 1 || tCloset == 170 || tCloset == 290) log("2p: TEST wardrobe frame %d, player %d\n", tCloset, wardrobe::user() + 1);
    if (tStageNo == 1 && tStage == 150) {
        for (int i = 0; i < gCharacterNum; i++) { if (!strcmp(gCharacters[i].name, W1)) gSettings.character[0] = i; if (!strcmp(gCharacters[i].name, W2)) gSettings.character[1] = i; }
        tGoTo("start", "CapWorldHomeStage");
    }
    if (tStageNo == 2 && tStage == 420) { tClosetActor = nullptr; tGoTo("", "PeachWorldShopStage"); }
    if ((tStageNo == 3 && tStage == 250) || (tStageNo == 4 && tStage == 350)) {
        if (tClosetActor && sP2InPlay) {
            const float* at = smoGetTrans(tClosetActor); float f[3]; frontOf(tClosetActor, f);
            log("2p: TEST closet at %.0f %.0f %.0f front %.2f %.2f\n", at[0], at[1], at[2], f[0], f[2]);
            tPlace(tStageNo == 4, at[0] + f[0] * 100, at[1] + 5, at[2] + f[2] * 100, yawOf(f));
        } else log("2p: TEST no closet (%p) or player 2 (%d)\n", tClosetActor, sP2InPlay);
    }
    orig(seq);
};
HkTrampoline tRes = [](TrampolineStatic(), void* h, const char* n, const char* s) -> void* { if (strstr(n, "/Mari") || strstr(n, "/Play")) log("2p: TEST res %s\n", n); return orig(h, n, s); };
static void installTest() {
    tRes.installAtSym<"_ZN2al25findOrCreateActorResourceEPNS_19ActorResourceHolderEPKcS3_">();
    tSelect.installAtSym<"_ZN21StageSceneStateCloset9exeSelectEv">();
    tClosetInit.installAtSym<"_ZN6Closet4initERKN2al13ActorInitInfoE">();
    tTrigA.installAtSym<"_ZN2al13isPadTriggerAEi">();
    tDown.installAtSym<"_ZN2al15isPadRepeatDownEi">();
    tUiDown.installAtSym<"_ZN2al23isPadRepeatUiCursorDownEi">();
    tRight.installAtSym<"_ZN2al25isPadTriggerUiCursorRightEi">();
    tStick.installAtSym<"_ZN2al12getLeftStickEi">();
    tDraw.installAtSym<"_ZN10GameSystem8movementEv">();
}
