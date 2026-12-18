// Scripted test of Mario 64. DEFS: P1=, P2= characters (0 Mario, 1 Mario 64, 2 Luigi...), TWO=0/1 two players, SCRIPT=n the timeline
#ifndef P1
#define P1 1
#endif
#ifndef P2
#define P2 2
#endif
#ifndef TWO
#define TWO 0
#endif
#ifndef SCRIPT
#define SCRIPT 1
#endif
static int tFrame, tStage, tStageNo;
static void *tScene, *tShines[64], *tCoins[256], *tEnemies[64];
static int tShineNum, tCoinNum, tEnemyNum;
static bool testSeparate() { return TWO; }
static int who(int port) { return TWO && port >= 0 && port == sP2Port ? 1 : 0; }
static void tPlace(int player, const float* at, float dx, float dy, float dz) {
    const float t[3] = { at[0] + dx, at[1] + dy, at[2] + dz };
    const float q[4] = { 0, 0, 0, 1 };
    mario64::warped(player);
    smoWarpPlayer(playerOf(player), t, q);
    log("2p: TEST f%d: player %d to %.0f %.0f %.0f\n", tStage, player + 1, t[0], t[1], t[2]);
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
enum { A, B, X, Y, Z, Left, Right, Down, Up, R, StickX, StickY };
struct Press { int stage, from, to, player, what; float value; };
static const Press cPresses[] = {
#include "timeline.inc"
};
static bool tHeld(int port, int what) {
    if (!sP1.actor || (tStageNo == 1 && tStage < 100)) return false;
    for (const Press& p : cPresses)
        if (p.stage == tStageNo && p.what == what && p.player == who(port) && tStage >= p.from && tStage < p.to) return true;
    return false;
}
static bool tPressed(int port, int what) {
    static int tInCloset;                                  // the stage's frames stop there: confirm after a while
    if (what == A && wardrobe::isOpen() && who(port) == 0) return ++tInCloset == 400;
    for (const Press& p : cPresses)
        if (sP1.actor && p.stage == tStageNo && p.what == what && p.player == who(port) && tStage == p.from) return true;
    return false;
}
bool tMenuUp(int player) { for (const Press& p : cPresses) if (p.what == Up && p.stage == tStageNo && p.player == player && p.from == tStage) return true; return false; }
HkTrampoline tRepeatDown = [](TrampolineStatic(), int port) -> bool { return tPressed(port, Down); };
#define BUTTON(name, what) \
    HkTrampoline tTrig##name = [](TrampolineStatic(), int port) -> bool { return tPressed(port, what) || (what == A && !sP1.actor && who(port) == 0 && tFrame % 40 == 0); }; \
    HkTrampoline tHold##name = [](TrampolineStatic(), int port) -> bool { return tHeld(port, what); };
BUTTON(A, A) BUTTON(B, B) BUTTON(X, X) BUTTON(Y, Y) BUTTON(ZL, Z) BUTTON(Left, Left) BUTTON(Right, Right) BUTTON(Down, Down) BUTTON(R, R)
static float tSteer[2][3];                                  // { on, x, z }: the stick points there, as his camera sees it
HkTrampoline tStick = [](TrampolineStatic(), int port) -> const float* {
    static float v[2][2];
    int p = who(port);
    v[p][0] = v[p][1] = 0;
    for (const Press& q : cPresses)
        if (sP1.actor && q.stage == tStageNo && q.player == p && tStage >= q.from && tStage < q.to && q.what >= StickX) v[p][q.what - StickX] = q.value;
    if (tSteer[p][0] && sCameras && sP1.actor) {
        const float *c = smoGetViewCameraPos(&sInfos[0], p), *t = smoGetTrans(playerOf(p));
        float x = t[0] - c[0], z = t[2] - c[2], l = sqrtf(x * x + z * z) + .01f, a = tSteer[p][1] - t[0], b = tSteer[p][2] - t[2], m = sqrtf(a * a + b * b) + .01f;
        x /= l; z /= l; a /= m; b /= m;
        v[p][1] = a * x + b * z; v[p][0] = x * b - z * a;
    }
    return v[p];
};
HkTrampoline tShineInit = [](TrampolineStatic(), void* actor, const void* info) -> void { orig(actor, info); if (tShineNum < 64) tShines[tShineNum++] = actor; };
HkTrampoline tCoinInit = [](TrampolineStatic(), void* actor, const void* info) -> void { orig(actor, info); if (tCoinNum < 256) tCoins[tCoinNum++] = actor; };
HkTrampoline tFrogInit = [](TrampolineStatic(), void* actor, const void* info) -> void { orig(actor, info); if (tEnemyNum < 64) tEnemies[tEnemyNum++] = actor; };
static void *tCloset, *tTalkers[32];
static int tTalkerNum;
HkTrampoline tClosetInit = [](TrampolineStatic(), void* actor, const void* info) -> void { orig(actor, info); tCloset = actor; };
HkTrampoline tTalkerInit = [](TrampolineStatic(), void* actor, const void* info) -> void { orig(actor, info); if (tTalkerNum < 32) tTalkers[tTalkerNum++] = actor; };
extern "C" bool tIsDead(const void* actor) SMO(_ZN2al6isDeadEPKNS_9LiveActorE);
static const float* tFind(void* const* list, int count, int skip) {
    for (int i = 0; i < count; i++)
        if (!tIsDead(list[i]) && skip-- == 0) return smoGetTrans(list[i]);
    log("2p: TEST none of %d is alive\n", count);
    return nullptr;
}
static void tAt();
static bool tMoon;                                          // the stage jumped to is the Moon's (for its cutscenes)
// messages to Bowser: the message's vtable (look it up in the dump), and what he answers
extern "C" void* tBodySensor(void* actor, const char* name) SMO(_ZN2al12getHitSensorEPKNS_9LiveActorEPKc);
static void* tKoopas[4];
static int tKoopaNum;
static int tNerveOf(void* actor) { for (ptr n = 0x1c6b430; n <= 0x1c6b4b8; n += 8) if (smoIsNerve(actor, nerve(n))) return n & 0xfff; return 0; }
// a kingdom jumped to, not flown to, has the last one's archives still in its heap: no room to load all of its own
HkTrampoline tLoadWorld = [](TrampolineStatic(), void* loader, int world) -> bool { return tStageNo >= 2 || orig(loader, world); };
extern "C" int tMoonIndex() SMO(_ZN16GameDataFunction17getWorldIndexMoonEv);
HkTrampoline tWorldId = [](TrampolineStatic(), void* accessor) -> int { return tStageNo == 2 && tMoon ? tMoonIndex() : orig(accessor); };
static void tCapLog(void* c, const char* what, void* from) {
    if (isP2Cap(c) && isCapturing(sP2.actor)) log("2p: TEST f%d P2 cap %s from %lx, info %p lock-on %d\n", tStage, what, (unsigned long)(reinterpret_cast<ptr>(from) - hk::ro::getMainModule()->range().start()), field<void*>(c, off::cCapTargetInfo), smoIsNerve(c, nerve(off::cNrvCapLockOn))); }
HkTrampoline tCapHide = [](TrampolineStatic(), void* c, bool f) -> void { tCapLog(c, "hide", __builtin_return_address(0)); orig(c, f); };
HkTrampoline tCapReturn = [](TrampolineStatic(), void* c, bool f, bool* r) -> bool { tCapLog(c, "tryReturn", __builtin_return_address(0)); return orig(c, f, r); };
HkTrampoline tCapReset = [](TrampolineStatic(), void* c) -> void { tCapLog(c, "reset", __builtin_return_address(0)); orig(c); };
static void* tForest;
HkTrampoline tForestInit = [](TrampolineStatic(), void* actor, const void* info) -> void { orig(actor, info); tForest = actor; };
// cutscenes
extern "C" bool tStartDemo(void* actor, bool withSubActors) SMO(_ZN2rs26requestStartDemoWithPlayerEPN2al9LiveActorEb);
extern "C" void tEndDemo(const void* actor) SMO(_ZN2rs24requestEndDemoWithPlayerEPKN2al9LiveActorE);
extern "C" void tPlayerAction(const void* actor, const char* name) SMO(_ZN2rs21startActionDemoPlayerEPKN2al9LiveActorEPKc);
extern "C" bool tFly(void* writer, const char* stage) SMO(_ZN16GameDataFunction35tryChangeNextStageWithDemoWorldWarpE20GameDataHolderWriterPKc);
// the Cookatiel: itself, whether its fight was started
extern "C" void tBossStart(void* boss) SMO(_ZN9BossMagma5startEv);
static void* tBoss; static bool tStarted;
HkTrampoline tBossInit = [](TrampolineStatic(), void* boss, const void* info) -> void { orig(boss, info); tBoss = boss; tStarted = false; };
HkTrampoline tBossStarted = [](TrampolineStatic(), void* boss) -> void { orig(boss); tStarted = true; log("2p: TEST the Cookatiel starts\n"); };
HkTrampoline tKoopaInit = [](TrampolineStatic(), void* koopa, const void* info) -> void { orig(koopa, info); if (tKoopaNum < 4) tKoopas[tKoopaNum++] = koopa; log("2p: TEST Bowser %p dead %d\n", koopa, tIsDead(koopa)); };
HkTrampoline tKoopaMsg = [](TrampolineStatic(), void* koopa, const void* msg, void* from, void* to) -> bool {
    int before = tNerveOf(koopa);
    bool result = orig(koopa, msg, from, to);
    static ptr seen[64]; static int num;
    ptr key = *static_cast<const ptr*>(msg) - hk::ro::getMainModule()->range().start();
    ptr id = key ^ (reinterpret_cast<ptr>(koopa) << 20) ^ (ptr(result) << 60) ^ (ptr(before) << 48);
    bool isNew = true;
    for (int i = 0; i < num; i++) isNew &= seen[i] != id;
    if (isNew) { seen[num++ % 64] = id; if (num > 64) num = 64;
        log("2p: TEST f%d Bowser %p (nerve %x -> %x) message %lx from %p: %d, context %d\n", tStage, koopa, before, tNerveOf(koopa), (unsigned long)key, field<void*>(from, off::cSensorHost), result, sContext); }
    return result;
};
// Bowser's fights: him, and his hat
static void *tHat, *tBowser;
HkTrampoline tHatInit = [](TrampolineStatic(), void* hat, const void* info) -> void { orig(hat, info); tHat = hat; };
HkTrampoline tBowserInit = [](TrampolineStatic(), void* koopa, const void* info) -> void { orig(koopa, info); tBowser = koopa; };
HkTrampoline tDraw = [](TrampolineStatic(), void* seq) -> void {
    tFrame++;
    if (tFrame < 3) { gSettings.character[0] = P1; gSettings.character[1] = P2; }
    if (sScene != tScene) { tScene = sScene; tKoopaNum = tShineNum = tCoinNum = tEnemyNum = tTalkerNum = 0; tCloset = nullptr; if (sScene) { tStageNo++; tStage = 0; log("2p: TEST stage %d\n", tStageNo); } }
    if (sP1.actor && sStageFrames <= 2) tStage++;
    if (sP1.actor && sStageFrames <= 2) {
        tAt();
        if (tStage % 60 == 0) { const float* a = smoGetTrans(sP1.actor); const float* b = sP2InPlay ? smoGetTrans(sP2.actor) : a;
            log("2p: TEST f%d: 1 at %.0f %.0f %.0f, 2 at %.0f %.0f %.0f, shines %d coins %d\n", tStage, a[0], a[1], a[2], b[0], b[1], b[2], tShineNum, tCoinNum); }
    }
    orig(seq);
};
static void tAt() {
#include "events.inc"
}
static void installTest() {
    tTrigA.installAtSym<"_ZN2al13isPadTriggerAEi">(); tHoldA.installAtSym<"_ZN2al10isPadHoldAEi">();
    tTrigB.installAtSym<"_ZN2al13isPadTriggerBEi">(); tHoldB.installAtSym<"_ZN2al10isPadHoldBEi">();
    tTrigX.installAtSym<"_ZN2al13isPadTriggerXEi">(); tHoldX.installAtSym<"_ZN2al10isPadHoldXEi">();
    tTrigY.installAtSym<"_ZN2al13isPadTriggerYEi">(); tHoldY.installAtSym<"_ZN2al10isPadHoldYEi">();
    tTrigZL.installAtSym<"_ZN2al14isPadTriggerZLEi">(); tHoldZL.installAtSym<"_ZN2al11isPadHoldZLEi">();
    tTrigLeft.installAtSym<"_ZN2al16isPadTriggerLeftEi">(); tTrigRight.installAtSym<"_ZN2al17isPadTriggerRightEi">(); tTrigDown.installAtSym<"_ZN2al16isPadTriggerDownEi">();
    tRepeatDown.installAtSym<"_ZN2al15isPadRepeatDownEi">();
    tTrigR.installAtSym<"_ZN2al13isPadTriggerREi">(); tHoldR.installAtSym<"_ZN2al10isPadHoldREi">();
    tStick.installAtSym<"_ZN2al12getLeftStickEi">();
    tShineInit.installAtSym<"_ZN5Shine4initERKN2al13ActorInitInfoE">();
    tCoinInit.installAtSym<"_ZN4Coin4initERKN2al13ActorInitInfoE">();
    tForestInit.installAtSym<"_ZN10BossForest4initERKN2al13ActorInitInfoE">();
    tHatInit.installAtSym<"_ZN8KoopaCap4initERKN2al13ActorInitInfoE">(); tBowserInit.installAtSym<"_ZN8KoopaLv14initERKN2al13ActorInitInfoE">();
    tFrogInit.installAtSym<"_ZN4Frog4initERKN2al13ActorInitInfoE">();
    tClosetInit.installAtSym<"_ZN6Closet4initERKN2al13ActorInitInfoE">();
    tTalkerInit.installAtSym<"_ZN7TalkNpc4initERKN2al13ActorInitInfoE">();
    tWorldId.installAtSym<"_ZN16GameDataFunction17getCurrentWorldIdE22GameDataHolderAccessor">();
    tLoadWorld.installAtSym<"_ZN19WorldResourceLoader24requestLoadWorldResourceEi">();
    tCapHide.installAtSym<"_ZN7HackCap4hideEb">(); tCapReturn.installAtSym<"_ZN7HackCap9tryReturnEbPb">(); tCapReset.installAtSym<"_ZN7HackCap16resetLockOnParamEv">();
    tBossInit.installAtSym<"_ZN9BossMagma4initERKN2al13ActorInitInfoE">(); tBossStarted.installAtSym<"_ZN9BossMagma5startEv">();
    tKoopaInit.installAtSym<"_ZN5Koopa4initERKN2al13ActorInitInfoE">();
    tKoopaMsg.installAtSym<"_ZN5Koopa10receiveMsgEPKN2al9SensorMsgEPNS0_9HitSensorES5_">();
    tDraw.installAtSym<"_ZN10GameSystem8movementEv">();
}
