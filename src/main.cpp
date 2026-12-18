// Local multiplayer for Super Mario Odyssey 1.0.0: a second, complete Odyssey Mario on the second controller.
//
// Player 2 is another PlayerActorHakoniwa, created with the stage next to player 1 and registered in al::PlayerHolder.
// The engine can hold several players (enemies already look for the nearest one), but most of the game's player helpers
// (rs::..., PlayerFunction::...) ask for "player 0". So while player 2's own code runs, PlayerContext puts player 2 in
// slot 0 and swaps in his hit points.
//
// The camera is a setting (menu.h): splitscreen, or one camera for both.
//
// Splitscreen: the engine has a second camera view (index 1), unused by the retail game. It becomes player 2's, with its
// own camera, camera areas, target and controller, and each view is drawn at half the width (or height) next to the
// other. Player 1's cutscenes fill the screen.
//
// He plays while Odyssey's 2-player mode (pause menu) is on. Otherwise he waits hidden, without moving or sensors.
#include "game.h"
#include "menu.h"
#include "duet.h"
#include "spawn.h"
#include "ui.h"
#include "wardrobe.h"
#include "icons.h"
#include "sm64/mario64.h"

#include "hk/gfx/DebugRenderer.h"
#include "hk/hook/Trampoline.h"
#include "hk/ro/RoUtil.h"
#include "hk/svc/api.h"
#include "hk/svc/cpu.h"

#include "agl/common/aglDrawContext.h"
#include "game/System/Application.h"
#include "game/System/GameSystem.h"
#include "al/Library/System/GameSystemInfo.h"

#include <heap/seadHeap.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

void log(const char* fmt, ...) {
    char text[256];
    va_list args;
    va_start(args, fmt);
    int length = vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    if (length > 0)
        hk::svc::OutputDebugString(text, length < int(sizeof(text)) ? length : int(sizeof(text)) - 1);
}

namespace {
    // ---- settings ----
    constexpr int cDividerHalf = 2;                         // pixels on each side of the black line
    constexpr float cVerticalFovScale = 1.25f;              // half a screen is narrow: look a little wider
    constexpr float cHorizontalFovScale = 0.75f;            // or low and very wide: look closer
    constexpr float cSharedNear = 300.0f;                   // the shared camera backs off when the players are further apart,
    constexpr float cSharedPull = 1.1f, cSharedMaxPull = 3500.0f;
    constexpr float cSharedLeash = 4500.0f;                 // and this far apart player 2 comes back to player 1
    constexpr int cRespawnFrames = 60;
    constexpr int cMaxRespawnFrames = 480;                  // the wait grows while he keeps dying right after he appears
    constexpr int cQuickDeathFrames = 300;
    constexpr int cInvincibleFrames = 120;
    constexpr size cMinFreeHeap = 24 * 1024 * 1024;         // less than this left in the stage's heap: no player 2
    constexpr int cLeaveKillFrames = 30;                    // a capture that has not let go by then is killed,
    constexpr int cLeaveClearFrames = 90;                   // and by then forgotten
    constexpr int cMaxHackDemoFrames = 600;
    constexpr int cMaxDeadCaptureFrames = 60;
    // captures the story or a minigame only follows in player 1
    constexpr const char* cP1OnlyCaptures[] = { "Koopa", "BazookaElectric", "Yukimaru", "Radicon", "CarryMeat" };
    constexpr int cMoonTextFrames = 150;
    constexpr int cHackTextureSceneObj = 0x2b;              // made by each player's PlayerHackKeeper


    const void* nerve(ptr offset) { return reinterpret_cast<const void*>(hk::ro::getMainModule()->range().start() + offset); }

    // ---- state ----
    bool sStageInit;                        // StageScene::init runs: the scene whose player gets a partner
    bool sCreatingP2;
    bool sCreatingDemo;                     // player 1's stand-in in a cutscene is being created
    const void* sActorInitInfo;             // what player 1 was created with
    // a capture the stage starts in (see requestStartHackHook): player 1's, player 2's copy
    struct StartHack { void* actor; void* sensor; const void* info; bool isBubble; } sStartHacks[2];
    bool sIsP1Bowser;
    bool sJoined[2];                        // came to the other player (joined, out of a bubble, teleported): he gets a Bowser if that one has one
    int sCopyWait;
    void startSharedHack(int player);
    void startSameCapture(int player);
    extern const void* sCookatiel;
    extern void* sCeremony;
    void updateDuet();
    bool sIsHolding[2];                     // waits for the capture he gets too, see spawn.h
    const void* sPlayerInitInfo;
    PlayerHolder* sHolder;
    PlayerHolder::Entry sP1, sP2;           // actor == nullptr: not in this stage
    bool sP2InPlay;                         // out in the world (not hidden)
    int sRespawnWait;
    int sRespawnDelay = cRespawnFrames;
    int sLifeFrames;                        // since he appeared
    int sLeave[2];                          // > 0: he is being freed of what holds him: player 2 on his way out, or either into a bubble
    int sHackDemoFrames, sDeadCaptureFrames;// watchdogs
    u32 sP2TalkFrame;                       // player 2 spoke to somebody: the cutscene that comes of it is still player 1's,
    bool sIsP2Talk;                         // but the screen stays split, and player 2's A button turns the pages too
    bool sIsDuetDemo;                       // the cutscene has player 1 in it, and is not somebody talking: player 2 joins him
    bool sHadP2;                            // player 2 was in the stage (scenes without players want to know)
    int sDressed;                           // whose clothes the stand-in that is being made wears
    int sDemoPlayer;                        // whose cutscene runs (0: player 1's)
    bool sKillP1;                           // player 1 died or fell, and gets a bubble
    bool sKillRequest;                      // player 2 died or fell: take him out at his next movement
    bool sSeparate;                         // Odyssey's 2-player mode is on
    int sPauseMenuDepth;                    // the pause menu runs: it must see the real mode, to end it
    int sP2Port = -1;
    int sContext;                           // 0: player 1 is in slot 0, 1: player 2 is
    int sStageFrames;                       // frames since player 1 last moved, for the HUD
    struct Life {
        s32 hitPoint;
        bool hasMaxUp;
    } sOtherLife = { 3, false };            // the hit points of the player who is not in slot 0; kept from stage to stage
    const void* sLifeOwner;                 // the save file (PlayerHitPointData) they belong to
    bool sIsLost;                           // he left by dying: back with full hit points

    // the life gauges (CounterLifeCtrl)
    void* sGauges[2];
    float sGaugeTrans[2][6];                // where the game puts them: normal, assist mode
    bool sMakingGauge, sGaugeWanted, sP2GaugeShown;

    // splitscreen
    void* sScene;
    void* sCameras;                         // al::CameraDirector, once view 1 is player 2's
    void* sRealViews[2];
    float sSharedOffset[3], sSharedPull;    // the shared camera: from player 1 to its target, and further away
    void* sP2Ticket;                        // player 2's own default camera
    void* sP2Target;
    void* sP2StopJudge;
    void* sP2CollideInfo;
    // Rocket flowers: the game has one object for "who wears them". The second one is player 2's.
    constexpr int cMaxFlowers = 32;
    void* sFlowerWatcher;                   // RocketFlowerEquipWatcher
    const void* sP2Flowers[cMaxFlowers];    // those that he, or his cap, picked up last
    const void* sP2FlowerCurve;             // al::CameraDistanceCurve: how far his camera backs off while he dashes
    bool isP2Flower(const void* flower) {
        for (const void* one : sP2Flowers)
            if (flower && one == flower)
                return true;
        return false;
    }
    void setP2Flower(const void* flower, bool isHis) {
        if (isP2Flower(flower) == isHis)
            return;
        for (const void*& one : sP2Flowers)
            if (one == (isHis ? nullptr : flower)) {
                one = isHis ? flower : nullptr;
                return;
            }
    }
    void* sP2CameraRequests;                // what his capture asks of the camera
    bool sCameraEndInit;
    bool sFullScreenDemo;                   // a cutscene has the screen for itself
    void* sLayout;                          // StageSceneLayout: the HUD
    bool sSplit;                            // both views are on screen
    bool sHorizontal;                       // one above the other
    bool sStageDraw;
    void* sDrawContext;
    const void* sViewDepth;                 // the depth buffer of the view being drawn
    int sDrawnView = -1;
    u32 sFrame;                             // frames drawn so far
    bool sFastFrame;                        // fast mode, for all of this frame's drawing
    bool sHackDemoOn;                       // the short cutscene of a capture: the screen stays split

    // ---- captures and talks that stop nobody else ----
    // A cutscene is two things: the director's note that one runs, and the scene, which then moves only who is in it. With two
    // players the start of a capture does without both (each player has his own), and for somebody talking the scene goes on.
    void* sLiveHacks[2];                    // what each player is slipping into
    bool sIsFirstHack;                      // one with the story's long cutscene
    bool sIsLiveTalk;
    int sTalker, sTalkRequest = -1;         // who talks; while a talk asks for its cutscene: who it is for
    const void* sTalkActor;                 // to whom
    const void* sFlowActor;                 // whose conversation is being stepped
    void* sNpcDirector;
    int sTalkPort = -1;                     // while the talk's window looks at the buttons: the only controller there is
    u32 sPlayFrame;                         // the last frame in which the scene was simply being played

    void* cap(void* player) { return field<void*>(player, off::cHackCap); }
    // a cutscene that stops everybody
    bool isDemo() { return !sIsLiveTalk && smoIsActiveDemo(cap(sP1.actor)); }
    bool isTalking(int player) { return sIsLiveTalk && sTalker == player; }
    bool isPlaying() { return sFrame - sPlayFrame <= 2; }
    bool isP2(const void* actor) { return actor && actor == sP2.actor; }
    bool isP2Cap(const void* hackCap) { return sP2.actor && hackCap == cap(sP2.actor); }

    // ---- cameras that objects start, by view ----
    // A capture often ends its camera when it is nobody's capture any more, or while the other player's code runs. It must
    // end in the view it was started in.
    struct StartedCamera {
        void* ticket;
        const void* user;
        u32 views;                          // a bit for each
    } sStartedCameras[64];
    struct LastCapture {
        const void* user;                   // its IUseCamera
        int frames;                         // since it was let go
    } sLastCaptures[2];
    const void* sP2Ride;                    // what told the camera that player 2 rides it
    constexpr int cCaptureCameraFrames = 240;               // a capture's camera that is still on this long after is ended

    StartedCamera* startedCamera(const void* ticket) {
        for (auto& camera : sStartedCameras)
            if (camera.ticket == ticket)
                return &camera;
        return nullptr;
    }
    // Bosses have a camera that stays behind the player and faces them. It keeps its own angles, so player 2 has one more of it.
    struct BossCamera {
        void *ticket, *twin;
        const void* user;                   // the boss's IUseCamera
        const float* axis;                  // where the boss is
        bool isTower;                       // or a CameraPoserBossBattle
        bool isCurrent;                     // the one the boss started last
        bool isOn;                          // the twin, in view 1
        int idleFrames;                     // since the boss had any camera on
    } sBossCameras[16];
    constexpr int cBossCameraIdle = 30;                     // bosses change from one camera to another
    constexpr float cBossNear = 6000, cBossFar = 7500;      // player 2 may be elsewhere
    BossCamera* bossCamera(const void* ticket) {
        for (auto& boss : sBossCameras)
            if (ticket && boss.ticket == ticket)
                return &boss;
        return nullptr;
    }
    void forgetSubTargets();
    void forgetWorldIcons();
    void forgetNpcBalloons();
    void bindNpcBalloons(int player);
    void forgetCameras() {
        forgetSubTargets();
        memset(sBossCameras, 0, sizeof(sBossCameras));
        memset(sStartedCameras, 0, sizeof(sStartedCameras));
        memset(sLastCaptures, 0, sizeof(sLastCaptures));
        sP2Ride = nullptr;
    }

    // ---- objects Mario 64 carries: see updateObject ----
    bool sHasObject[2];
    // ---- players in bubbles: see updateBubble ----
    struct Bubble {
        bool on;
        bool isSuspended;                   // a cutscene needs him himself
        bool isAway;                        // no bubble (the setting): nowhere to be seen until he presses A
        int frames;
        float trans[3], velocity[3];
        float yaw;
    } sBubbles[2];
    bool sIsArrowOn[2];
    void* sArrows[2];                       // over each player's bubble, to the other one: Assist Mode's arrow
    bool sIsGameOver;                       // both are lost: Odyssey's own death, and the stage starts again
    bool canFloat(int player);
    void startBubble(int player);

    bool sIsDropping;                       // the hidden Odyssey Mario's hands may open now

    // ---- moons on their way to whoever touched them ----
    struct Moon {
        const void* shine;
        int collector;
    } sMoons[8];
    int sNextMoon;
    int sMoonTextFrames[2];
    bool sMoonJingle;                       // the jingle being started is for a player who is not Mario 64
    // the pose with it, as in the retail cutscene, in the running game: see updateMoonPose
    struct MoonPose {
        int wait;                           // frames he has left to stop running first
        int frames;                         // since it began, 0: not yet
        const char* anim;
        const void* nerve;                  // the state he is in meanwhile
        const void* shine;
        bool hasShine;                      // it is in his hand
        bool isAir;                         // it began in the air: he hangs there
        char wanted[64];                    // the animation to go back to
    } sMoonPoses[2];
    void forgetMoons() {
        memset(sMoons, 0, sizeof(sMoons));
        memset(sMoonPoses, 0, sizeof(sMoonPoses));
        memset(sMoonTextFrames, 0, sizeof(sMoonTextFrames));
    }

    // ---- whose coins and hearts: Mario 64 heals with them ----
    // An item counts some time after somebody touched it, in its own movement.
    struct Touched {
        const void* item;
        int player;
    } sTouched[64];
    int sNextTouched;
    const void* sMoving;                    // the actor whose movement runs
    void noteTouch(const void* item, int player) {
        for (Touched& touched : sTouched)
            if (touched.item == item) {
                touched.player = player;
                return;
            }
        sTouched[sNextTouched] = { item, player };
        sNextTouched = (sNextTouched + 1) % 64;
    }
    int whoTouched(const void* item) {
        for (const Touched& touched : sTouched)
            if (touched.item == item && item)
                return touched.player;
        return sContext;
    }

    // ---- player 2's ears: see the sound hooks ----
    namespace ears {
        void* sKeeper;                      // his al::SeListenerKeeper
        const void* sGame;                  // the game's listener: player 1's
        const void* sOther;                 // his, or nullptr while only player 1 hears
        PlayerHolder::Entry sEntry;
        PlayerHolder sEarHolder;            // "player 0" for his listener
        void forget() { sKeeper = nullptr, sGame = sOther = nullptr; }
        void create(const void* cameraUser);
    }

    // the stage they were in is gone
    void forgetPlayers() {
        voice::forgetPlayers();
        mario64::forgetStage();
        sFlowerWatcher = nullptr;
        memset(sP2Flowers, 0, sizeof(sP2Flowers));
        sP2FlowerCurve = nullptr;
        memset(sTouched, 0, sizeof(sTouched));
        sP1 = sP2 = {};
        forgetCameras();
        forgetMoons();
        sHasObject[0] = sHasObject[1] = false;
        duet::forget();
        sIsDuetDemo = false;
        sBubbles[0] = sBubbles[1] = {};
        sArrows[0] = sArrows[1] = nullptr;
        sIsArrowOn[0] = sIsArrowOn[1] = false;
        forgetWorldIcons();
        forgetNpcBalloons();
        sIsGameOver = sKillP1 = false;
        ears::forget();
        sLayout = nullptr;
        sScene = sCameras = sP2Ticket = sP2Target = sP2StopJudge = sP2CollideInfo = sP2CameraRequests = nullptr;
        sSplit = sHackDemoOn = false;
        sHolder = nullptr;
        sGauges[0] = sGauges[1] = nullptr;
        sGaugeWanted = sP2GaugeShown = false;
        sP2InPlay = sKillRequest = false;
        sIsP2Talk = sIsLiveTalk = sIsFirstHack = false;
        sLiveHacks[0] = sLiveHacks[1] = nullptr;
        sTalkActor = sFlowActor = nullptr;
        sTalkRequest = sTalkPort = -1;
        sTalker = 0;
        sP2TalkFrame = 0;
        sContext = sDemoPlayer = sLeave[0] = sLeave[1] = sHackDemoFrames = sDeadCaptureFrames = 0;
        sRespawnDelay = cRespawnFrames;
        sActorInitInfo = sPlayerInitInfo = nullptr;
        sStartHacks[0] = sStartHacks[1] = {};
        sCopyWait = 0;
        sJoined[0] = sJoined[1] = sIsP1Bowser = false;
    }

    void* hitPointData() {
        void* accessor = nullptr;
        smoMakeGameDataAccessor(&accessor, static_cast<u8*>(sP1.actor) + off::cSceneObjHolder);
        return smoGetHitPointData(field<void*>(accessor, 0x20));
    }

    // ---- whose code runs ----

    // "view 0" is the view of whoever's code runs: his stick and his captures follow his camera
    void bindViews(int player) {
        if (!sCameras)
            return;
        bool isP2First = player && gSettings.camera != cCameraShared;
        void** views = field<void**>(field<void*>(sCameras, off::cCameraInfo), 0x08);
        views[0] = sRealViews[isP2First];
        views[1] = sRealViews[!isP2First];
    }

    void setContext(int player) {
        if (player == sContext)
            return;
        sContext = player;
        sHolder->entries[0] = player ? sP2 : sP1;
        sHolder->entries[1] = player ? sP1 : sP2;
        void* data = hitPointData();
        Life current = { field<s32>(data, off::cHitPoint), field<bool>(data, off::cHasMaxUp) };
        field<s32>(data, off::cHitPoint) = sOtherLife.hitPoint;
        field<bool>(data, off::cHasMaxUp) = sOtherLife.hasMaxUp;
        sOtherLife = current;
        bindViews(player);
        bindNpcBalloons(player);
    }

    // Contexts nest: player 2 can hit player 1, whose receiveMsg must run as player 1.
    class PlayerContext {
        int mPrev = sContext;

    public:
        explicit PlayerContext(int player) {
            if (sP2.actor)
                setContext(player);
        }
        ~PlayerContext() {
            if (sP2.actor)
                setContext(mPrev);
        }
    };

    bool isCapturing(void* player) { return field<void*>(field<void*>(player, off::cHackKeeper), off::cHackSensor); }

    // what player 2 has captured, or nullptr
    const void* p2Capture() {
        return sP2InPlay && isCapturing(sP2.actor) ? field<void*>(field<void*>(sP2.actor, off::cHackKeeper), off::cHackActor)
                                                   : nullptr;
    }

    void*& p2ViewTarget() { return field<void**>(field<void*>(sCameras, off::cCameraTargets), 0x08)[1]; }

    // ---- player 2 in and out of the world ----
    void* bodyOf(void* player) { return field<void*>(field<void*>(field<void*>(player, off::cModelHolder), 0x10), 0x98); }

    void showP2(bool show) {
        void* hackCap = cap(sP2.actor);
        for (void* actor : { bodyOf(sP2.actor), hackCap })  // (the cap on his head is part of the body)
            show && (actor != hackCap || !smoIsCapHide(hackCap)) ? smoShowModel(actor) : smoHideModel(actor);
        for (void* actor : { sP2.actor, hackCap })
            if (void* keeper = field<void*>(actor, off::cSensorKeeper))
                show ? smoSensorsOn(keeper) : smoSensorsOff(keeper);
        sP2InPlay = show;
        sHolder->num = show ? 2 : 1;
    }

    bool isHackDemo(void* player) { return field<bool>(field<void*>(player, off::cHackKeeper), off::cHackDemoActive); }

    // the player's cap sits on this actor and is about to capture it
    bool isLockedOn(int player, const void* actor) {
        void* hackCap = cap(player ? sP2.actor : sP1.actor);
        void* sensor = field<void*>(hackCap, off::cCapTarget);
        return sensor && field<void*>(sensor, off::cSensorHost) == actor && smoIsNerve(hackCap, nerve(off::cNrvCapLockOn));
    }

    // 1 or 2: the player himself, his cap or what he has captured; 0: anything else
    int ownerOf(const void* actor, bool* isCaptured) {
        *isCaptured = false;
        for (int i = 0; i < (sP2InPlay ? 2 : 1); i++) {
            void* player = i ? sP2.actor : sP1.actor;
            if (actor == player || actor == cap(player))
                return i + 1;
            void* keeper = field<void*>(player, off::cHackKeeper);
            void* sensor = field<void*>(keeper, off::cHackSensor);
            if (sensor && (actor == field<void*>(keeper, off::cHackActor) || actor == field<void*>(sensor, off::cSensorHost))) {
                *isCaptured = true;
                return i + 1;
            }
        }
        return 0;
    }

    // 1 or 2: the player who rides it (scooter, Jaxi) or whom it holds otherwise; 0: nobody
    int riderOf(const void* actor) {
        for (int i = 0; i < (sP2InPlay ? 2 : 1) && actor; i++) {
            void* sensor = field<void*>(field<void*>(i ? sP2.actor : sP1.actor, off::cBindKeeper), off::cBindSensor);
            if (sensor && field<void*>(sensor, off::cSensorHost) == actor)
                return i + 1;
        }
        return 0;
    }

    // ---- carrying each other ----
    // With X or Y, as Mario carries a rock: the game's own PlayerCarryKeeper holds the other player's body sensor. The one carried
    // sits in his butt slide pose, and breaks free with A.
    constexpr float cPickUpReach = 140.0f, cPickUpHeight = 100.0f;
    constexpr float cHandsForward = 40.0f, cHandsUp = 10.0f;
    constexpr float cThrowSpeed = 45.0f, cThrowUp = 22.0f, cThrowGravity = 1.6f;
    constexpr int cThrowFrames = 30, cCarryCooldown = 45, cBreakFreeFrames = 20;

    int sCarrier = -1;                      // who carries the other one, or -1
    int sCarryFrames, sCarryCooldown;
    bool sPickingUp;                        // the question to the other player's body is ours
    struct Throw {
        int frames;
        float velocity[3];
        float yaw;
    } sThrows[2];
    struct Slide {
        bool on;
        char wanted[64];                    // the animation to go back to
    } sSlides[2];

    void* playerOf(int player) { return player ? sP2.actor : sP1.actor; }
    int portOf(int player) { return player ? sP2Port : smoGetPlayerPort(0); }
    bool isHeld(int player) { return sCarrier == 1 - player; }
    float yawOf(const float* dir) { return atan2f(dir[0], dir[2]); }

    void disableInput(void* player) {
        void* input = field<void*>(player, off::cInput);
        field<s32>(input, off::cInputDisableCount) = 2;
        field<bool>(input, off::cInputDisabled) = true;
    }

    void frontOf(const void* player, float* front) {
        smoCalcFrontDir(front, player);
        front[1] = 0;
        float length = sqrtf(front[0] * front[0] + front[2] * front[2]);
        if (length < 1e-3f) {
            front[0] = 0;
            front[2] = length = 1;
        }
        front[0] /= length;
        front[2] /= length;
    }

    // the model got its pose during his movement: it needs the new one too
    void setPose(void* player, float yaw) {
        float quat[4] = { 0, sinf(yaw * 0.5f), 0, cosf(yaw * 0.5f) };
        smoUpdatePoseQuat(player, quat);
        if (void* model = field<void*>(field<void*>(player, off::cModelChanger), off::cModelChangerModel))
            smoCopyPose(model, player);
    }

    bool isHolding(int player) {
        if (mario64::isOn(player))
            return mario64::heldStatus(player) == 1;
        void* keeper = field<void*>(playerOf(player), off::cCarryKeeper);
        void* sensor = field<void*>(keeper, off::cCarrySensor);
        return sensor && field<void*>(sensor, off::cSensorHost) == playerOf(1 - player) && smoIsCarry(keeper);
    }

    // ---- objects ----
    // Mario 64 carries rocks and nuts as he carries players: a punch picks them up, B throws. For the game it is the hidden
    // Odyssey Mario who holds them, with his PlayerCarryKeeper; he must not drop them for reasons of his own.
    void dropObject(int player) {
        sIsDropping = true;
        smoReleaseCarry(field<void*>(playerOf(player), off::cCarryKeeper));
        sIsDropping = false;
    }
    // 1 or 2: whose hands it is in, 0: nobody's
    int holderOf(const void* actor) {
        for (int i = 0; i < (sP2InPlay ? 2 : 1) && sP1.actor && actor; i++) {
            void* keeper = field<void*>(playerOf(i), off::cCarryKeeper);
            void* sensor = field<void*>(keeper, off::cCarrySensor);
            if (sensor && field<void*>(sensor, off::cSensorHost) == actor && smoIsCarry(keeper))
                return i + 1;
        }
        return 0;
    }
    // he touches something, as him. True: it is in his hands now
    bool tryPunchUpObject(int player, void* sensor) {
        void *actor = playerOf(player), *host = field<void*>(sensor, off::cSensorHost);
        if (!mario64::isOut(player) || sHasObject[player] || sCarrier >= 0 || !host || host == sP1.actor || host == sP2.actor
            || !mario64::isPunching(player, smoGetSensorPos(sensor), fminf(smoGetSensorRadius(sensor), 100.0f))
            || isDemo() || smoIsPlayerDead(actor) || smoIsInCarryBan(field<void*>(actor, off::cAreaChecker), smoGetTrans(actor)))
            return false;
        void* keeper = field<void*>(actor, off::cCarryKeeper);
        if (smoIsCarry(keeper) || !smoStartCarry(keeper, sensor))
            return false;
        if (!mario64::pickUp(player)) {
            dropObject(player);
            return false;
        }
        sHasObject[player] = true;
        log("2p: Mario 64 (player %d) picks something up%s\n", player + 1, field<bool>(keeper, off::cCarryIsUp) ? ", a big one" : "");
        return true;
    }
    // after his movement, as him
    void updateObject(int player) {
        if (!sHasObject[player])
            return;
        void* keeper = field<void*>(playerOf(player), off::cCarryKeeper);
        if (!smoIsCarry(keeper)) {                          // it is gone
            sHasObject[player] = false;
            mario64::dropHeld(player);
            return;
        }
        int status = mario64::heldStatus(player);
        if (status == 1)
            return;
        sHasObject[player] = false;
        if (status == 2) {                                  // it flies the way the hidden Mario faces: his
            smoSendRelease(field<void*>(keeper, off::cCarrySensor), field<void*>(keeper, off::cCarryBodySensor));
            smoEndCarry(keeper);
        } else {                                            // hurt, in the water, a capture, a cutscene...
            dropObject(player);
        }
        log("2p: Mario 64 (player %d) %s it\n", player + 1, status == 2 ? "throws" : "drops");
    }

    // Whoever is held or thrown does not grab ledges, poles and the like on the way.
    bool isHandless(int player) { return isHeld(player) || sThrows[player].frames > 0; }
    void letGo(int player) {
        if (mario64::isOut(player))
            return;
        void* actor = playerOf(player);
        for (ptr hang : off::cNrvHangs)
            if (smoIsNerve(actor, nerve(hang))) {
                PlayerContext context(player);
                smoSetNerve(actor, nerve(off::cNrvFall));
                return;
            }
    }

    // isOpenHands: his hands do not know yet
    void endCarry(const char* why, bool isOpenHands) {
        if (sCarrier < 0)
            return;
        log("2p: carry ends (%s)\n", why);
        int holder = sCarrier;
        sCarrier = -1;
        sCarryCooldown = cCarryCooldown;
        mario64::release(1 - holder, mario64::Release::Fall, smoGetTrans(playerOf(holder)));
        if (!mario64::isOut(1 - holder))
            smoShowModel(bodyOf(playerOf(1 - holder)));
        if (mario64::isOn(holder)) {
            mario64::dropHeld(holder);
        } else if (isOpenHands && isHolding(holder)) {
            PlayerContext context(holder);
            smoReleaseCarry(field<void*>(playerOf(holder), off::cCarryKeeper));
        }
    }

    bool canCarry(int player) {
        void* actor = playerOf(player);
        return !sBubbles[player].on && !isTalking(player) && mario64::canCarry(player) && !isCapturing(actor) && !smoIsPlayerDead(actor) && !smoIs2D(static_cast<u8*>(actor) + off::cDimension)
            && !field<void*>(field<void*>(actor, off::cBindKeeper), off::cBindSensor);
    }

    void throwHeld(int player, const float* front) {
        if (mario64::isHeld(player))
            mario64::release(player, mario64::Release::Throw, smoGetTrans(playerOf(1 - player)));
        else
            sThrows[player] = { cThrowFrames, { front[0] * cThrowSpeed, cThrowUp, front[2] * cThrowSpeed }, yawOf(front) };
    }

    void startCarry(int player) {
        sCarrier = player;
        sCarryFrames = 0;
        sThrows[0].frames = sThrows[1].frames = 0;
        letGo(1 - player);
        mario64::startHeld(1 - player);
        log("2p: player %d carries player %d\n", player + 1, 2 - player);
    }

    // Mario 64 picks the other player up as he does in his own game: with a punch. He can walk and jump meanwhile, B throws.
    void tryPunchUp(int player) {
        if (!gSettings.carry || !sP2InPlay || sLeave[1] > 0 || sCarrier >= 0 || sCarryCooldown > 0
            || !mario64::isPunching(player, smoGetTrans(playerOf(1 - player))) || isDemo() || !canCarry(0) || !canCarry(1))
            return;
        if (!mario64::pickUp(player))
            return;
        void* otherKeeper = field<void*>(playerOf(1 - player), off::cCarryKeeper);
        if (smoIsCarry(otherKeeper)) {                      // he drops his rock
            PlayerContext context(1 - player);
            dropObject(1 - player);
        }
        startCarry(player);
    }

    // the game's own button for it: X or Y, only Y on a sideways Joy-Con
    bool isTriggerCarry(int port) { return smoIsPadTriggerY(port) || (!smoIsPadTypeJoySingle(port) && smoIsPadTriggerX(port)); }

    // player's X or Y, before he sees it himself. Runs as him.
    void tryPickUp(int player) {
        if (!gSettings.carry || !sP2InPlay || sLeave[1] > 0 || sCarrier >= 0 || sCarryCooldown > 0 || menu::isOpen() || mario64::isOn(player))
            return;
        if (portOf(player) < 0 || !isTriggerCarry(portOf(player)) || isDemo() || !canCarry(0) || !canCarry(1))
            return;
        void *actor = playerOf(player), *other = playerOf(1 - player);
        void* keeper = field<void*>(actor, off::cCarryKeeper);
        float front[3];
        frontOf(actor, front);
        const float *from = smoGetTrans(actor), *to = smoGetTrans(other);
        float x = to[0] - from[0], y = to[1] - from[1], z = to[2] - from[2];
        if (x * front[0] + z * front[2] < 0 || x * x + z * z > cPickUpReach * cPickUpReach || fabsf(y) > cPickUpHeight)
            return;
        auto* isBanned = reinterpret_cast<bool (*)(void*, void*, void*, void*, void*)>(const_cast<void*>(nerve(off::cIsCarryBanned)));
        if (smoIsCarry(keeper) || smoIsNerve(actor, nerve(off::cNrvSpinCap))
            || isBanned(actor, field<void*>(actor, off::cBindKeeper), field<void*>(actor, off::cStateWallAir),
                field<void*>(actor, off::cStateSwim), field<void*>(actor, off::cStatePoleClimb))) {
            log("2p: player %d cannot carry now\n", player + 1);
            return;
        }
        void* otherKeeper = field<void*>(other, off::cCarryKeeper);
        if (smoIsCarry(otherKeeper)) {                      // he drops his rock
            PlayerContext context(1 - player);
            dropObject(1 - player);
        }
        sPickingUp = true;
        bool isStarted = smoStartCarry(keeper, smoGetHitSensor(other, "Body"));
        sPickingUp = false;
        if (!isStarted) {
            log("2p: player %d could not pick up player %d\n", player + 1, 2 - player);
            return;
        }
        smoNoticeCarryStart(field<void*>(actor, off::cStateWait));
        disableInput(actor);                                // this press is used up: it would throw
        startCarry(player);
    }

    // A message to a player's body. True: it was about carrying, and *answer is the answer.
    bool receiveCarryMsg(int player, const void* msg, const void* from, bool* answer) {
        *answer = false;
        if (smoIsMsgCarryFront(msg)) {
            *answer = sPickingUp;
            return true;
        }
        if (!isHeld(player) || !from || field<void*>(const_cast<void*>(from), off::cSensorHost) != playerOf(1 - player))
            return false;
        *answer = true;
        if (smoIsMsgHoldReleaseAll(msg)) {                  // thrown with Y, or dropped: hurt, no carrying here...
            bool isThrown = smoIsMsgRelease(msg) || smoIsMsgReleaseBySwing(msg);
            if (isThrown) {
                float front[3];
                frontOf(playerOf(1 - player), front);
                throwHeld(player, front);
            }
            endCarry(isThrown ? "thrown" : "dropped", false);
        } else if (smoIsMsgCarryShineGetStart(msg) || smoIsMsgCarryCameraStart(msg)) {
            smoHideModel(bodyOf(playerOf(player)));
            mario64::hideHeld(player, true);
        } else if (smoIsMsgCarryShineGetEnd(msg) || smoIsMsgCarryCameraEnd(msg)) {
            if (!mario64::isOut(player))
                smoShowModel(bodyOf(playerOf(player)));
            mario64::hideHeld(player, false);
        } else {
            *answer = smoIsMsgCarryKeepDemo(msg) || smoIsMsgCarryWarp(msg);
        }
        return true;                                        // nothing else from who carries him: no pushing, no hits
    }

    SmoSafeString safeString(const char* text) { return { nerve(off::cSafeStringVtable), text }; }

    // His own states go on underneath (he falls): the animations they ask for wait until it is over.
    constexpr const char* cHeldAnim = "SlopeSlide";         // sits still, facing ahead ("Slide" sways and turns)
    void updateSlide(int player) {
        void* actor = playerOf(player);
        void* animator = field<void*>(actor, off::cAnimator);
        Slide& slide = sSlides[player];
        bool isWanted = (isHeld(player) || sThrows[player].frames > 0) && !mario64::isOn(player) && canCarry(player) && !isDemo();
        if (isWanted == slide.on)
            return;
        SmoSafeString name = safeString(cHeldAnim);
        if (isWanted) {
            const char* now = field<const char*>(animator, off::cAnimatorName);
            char before[sizeof(slide.wanted)];
            snprintf(before, sizeof(before), "%s", now ? now : "");
            slide.on = true;
            smoStartAnim(animator, &name);
            memcpy(slide.wanted, before, sizeof(before));
        } else {
            slide.on = false;
            SmoSafeString wanted = safeString(slide.wanted);
            if (slide.wanted[0] && !isCapturing(actor) && smoIsAnim(animator, &name))
                smoStartAnim(animator, &wanted);
        }
    }

    // ---- the pose with a moon ----
    // He stands still for it, in the air too (as in the retail game; only Mario 64 lands first: his dance is in mario64.cpp);
    // the other player and the world go on. Whatever gets in between (a hit, a capture, a cutscene) ends it.
    constexpr int cMoonPoseWait = 150, cMoonPoseFrames = 180;
    constexpr const char* cMoonPoses[] = { "DemoGetShineRock", "DemoGetShinePaper", "DemoGetShineScissors" };

    bool isMoonPose(int player) { return sMoonPoses[player].wait > 0 || sMoonPoses[player].frames > 0; }
    bool isMoonPoseBanned(int player) {
        void* actor = playerOf(player);
        return sBubbles[player].on || mario64::isOut(player) || isCapturing(actor) || isHandless(player) || smoIsPlayerDead(actor) || isDemo()
            || (player && (!sP2InPlay || sLeave[1] > 0)) || smoIsCarry(field<void*>(actor, off::cCarryKeeper))
            || field<void*>(field<void*>(actor, off::cBindKeeper), off::cBindSensor);
    }
    void startMoonPose(int player, const void* shine) {
        if (isMoonPose(player) || isMoonPoseBanned(player))
            return;
        sMoonPoses[player] = {};
        sMoonPoses[player].wait = cMoonPoseWait;
        sMoonPoses[player].shine = shine;
    }

    // he hangs in the air with it: he neither falls nor grabs anything
    bool isMoonPoseAir(int player) {
        const MoonPose& pose = sMoonPoses[player];
        return pose.frames > 0 && pose.isAir && !smoIsPlayerOnGround(playerOf(player));
    }
    // still in the state the pose began in. Ground may reach who hangs in the air: he goes on with it there
    bool isMoonPoseState(int player) {
        const MoonPose& pose = sMoonPoses[player];
        void* actor = playerOf(player);
        return smoIsNerve(actor, pose.nerve) || (pose.isAir && smoIsPlayerOnGround(actor)
            && !smoIsNerve(actor, nerve(off::cNrvDamage)) && !smoIsNerve(actor, nerve(off::cNrvDamageFire)));
    }

    // before his movement, as him: true if he has to stand still
    bool isMoonPoseStill(int player) {
        const MoonPose& pose = sMoonPoses[player];
        return pose.frames > 0 || (pose.wait > 0 && (smoIsPlayerOnGround(playerOf(player)) || smoIsPlayerInWater(playerOf(player))));
    }

    // after his movement, as him
    void updateMoonPose(int player) {
        MoonPose& pose = sMoonPoses[player];
        if (!isMoonPose(player))
            return;
        void* actor = playerOf(player);
        void* animator = field<void*>(actor, off::cAnimator);
        bool isBanned = isMoonPoseBanned(player);
        if (pose.frames > 0) {
            if (!isBanned && isMoonPoseState(player) && !smoIsAnimEnd(animator) && ++pose.frames <= cMoonPoseFrames)
                return;
            pose.frames = 0;                                // startAnimHook lets animations through again
            if (pose.wanted[0] && !isCapturing(actor) && !sSlides[player].on && !isDemo()) {
                SmoSafeString wanted = safeString(pose.wanted);
                smoStartAnim(animator, &wanted);
            }
            return;
        }
        if (isBanned || --pose.wait <= 0) {
            pose.wait = 0;
            return;
        }
        bool isAir = !smoIsPlayerOnGround(actor) && !smoIsPlayerInWater(actor);
        for (ptr state : off::cNrvNoMoonPose)               // these come to their end first
            isAir &= !smoIsNerve(actor, nerve(state));
        if (isAir) {                                        // out of his jump, ground pound, ledge...
            for (size at : off::cJudgeCapThrows)            // a throw pressed just before would still come, and end the pose
                smoResetJudge(field<void*>(actor, at));
            smoSetVelocityZero(actor);
            smoSetNerve(actor, nerve(off::cNrvFall));
        }
        for (const void* state : { nerve(off::cNrvWait), nerve(off::cNrvSwim), nerve(off::cNrvFall) }) {
            if (!smoIsNerve(actor, state) || (state == nerve(off::cNrvFall) && !isAir))
                continue;
            static int sNext;
            bool is2D = smoIs2D(static_cast<u8*>(actor) + off::cDimension);
            const char* now = field<const char*>(animator, off::cAnimatorName);
            snprintf(pose.wanted, sizeof(pose.wanted), "%s", now ? now : "");
            pose.anim = is2D ? "DemoGetShine" : cMoonPoses[sNext++ % 3];
            pose.nerve = state;
            pose.isAir = isAir;
            pose.wait = 0;
            pose.frames = 1;
            if (!is2D && sCameras) {                        // towards his own camera
                const float *camera = smoGetViewCameraPos(field<void*>(sCameras, off::cCameraInfo), 0), *trans = smoGetTrans(actor);
                setPose(actor, atan2f(camera[0] - trans[0], camera[2] - trans[2]));
            }
            SmoSafeString name = safeString(pose.anim);
            smoStartAnim(animator, &name);
            log("2p: player %d poses with the moon (%s%s)\n", player + 1, pose.anim, isAir ? ", in the air" : "");
            return;
        }
    }

    // in the hands of who carries him, facing the same way
    void placeHeld() {
        int holder = sCarrier;
        void *actor = playerOf(1 - holder), *holderActor = playerOf(holder);
        if (mario64::isOn(holder)) {
            float at[3], yaw;
            mario64::hands(holder, at, &yaw);
            smoSetTrans(actor, at);
            smoSetVelocityZero(actor);
            setPose(actor, yaw);
            mario64::hold(1 - holder, at, yaw);
            return;
        }
        float mtx[12] = {}, front[3];
        {
            PlayerContext context(holder);
            smoCalcPlayerHoldMtx(mtx, smoGetHitSensor(holderActor, "Body"));
        }
        frontOf(holderActor, front);
        // As a rock: turned with the body of who carries him, through every somersault and twirl. He himself stays upright, only
        // what is seen of him turns: whatever lets go of him needs not put him on his feet.
        float trans[3];
        for (int i = 0; i < 3; i++)
            mtx[4 * i + 3] = trans[i] = mtx[4 * i + 3] + mtx[4 * i + 2] * cHandsForward + mtx[4 * i + 1] * cHandsUp;
        smoSetTrans(actor, trans);
        smoSetVelocityZero(actor);
        setPose(actor, yawOf(front));
        if (void* model = field<void*>(field<void*>(actor, off::cModelChanger), off::cModelChangerModel))
            smoUpdatePoseMtx(model, mtx);
        mario64::hold(1 - holder, trans, yawOf(front), mtx);
    }

    // ---- the players are solid to each other ----
    constexpr float cPlayerWidth = 76.0f, cPlayerHeight = 130.0f, cMaxPush = 20.0f;

    bool isSolid(int player) {
        void* actor = playerOf(player);
        if (sBubbles[player].on || sLeave[player] > 0 || isHandless(player) || isCapturing(actor) || smoIsPlayerDead(actor)
            || smoIs2D(static_cast<u8*>(actor) + off::cDimension) || field<void*>(field<void*>(actor, off::cBindKeeper), off::cBindSensor))
            return false;
        for (ptr hang : off::cNrvHangs)
            if (!mario64::isOut(player) && smoIsNerve(actor, nerve(hang)))
                return false;
        return true;
    }
    // how far he has to give way to the other one, sideways: half of it, the other one does the rest
    bool calcPush(int player, float* push) {
        if (!sP2InPlay || sCarrier >= 0 || isDemo() || !isSolid(0) || !isSolid(1))
            return false;
        const float *at = smoGetTrans(playerOf(player)), *other = smoGetTrans(playerOf(1 - player));
        float dx = at[0] - other[0], dz = at[2] - other[2], distance = sqrtf(dx * dx + dz * dz);
        if (fabsf(at[1] - other[1]) >= cPlayerHeight || distance >= cPlayerWidth)
            return false;
        if (distance < 1.0f) {                              // in the same place: each to his side
            dx = player ? 1 : -1;
            dz = 0;
            distance = 1;
        }
        float amount = fminf((cPlayerWidth - distance) * 0.5f + 1, cMaxPush);
        push[0] = dx / distance * amount;
        push[1] = 0;
        push[2] = dz / distance * amount;
        return true;
    }
    // before his movement, as him: Mario 64 has no push receiver
    void pushMario64(int player) {
        float push[3];
        if (mario64::isOut(player) && calcPush(player, push))
            mario64::push(player, push);
    }

    // after a player's movement, as him
    void updateCarry(int player) {
        void* actor = playerOf(player);
        updateObject(player);
        if (player == 0 && sCarryCooldown > 0)
            sCarryCooldown--;
        if (sCarrier < 0)
            tryPunchUp(player);
        if (sCarrier == player && mario64::isOn(player)) {
            int status = mario64::heldStatus(player);
            if (status == 2) {                              // he flies the way Mario 64 faces
                float yaw = mario64::facing(player);
                const float front[3] = { sinf(yaw), 0, cosf(yaw) };
                throwHeld(1 - player, front);
                endCarry("thrown", false);
            } else if (status != 1) {
                endCarry("let go", false);
            }
        } else if (sCarrier == player && !isHolding(player)) {
            endCarry("let go", false);
        }
        if (isHandless(player))
            letGo(player);
        if (player == 1 && sCarrier == 1)                   // he moved after player 1, who is in his hands
            placeHeld();
        if (isHeld(player)) {
            if (++sCarryFrames > cBreakFreeFrames && portOf(player) >= 0 && smoIsPadTriggerA(portOf(player))) {
                mario64::release(player, mario64::Release::Jump, smoGetTrans(playerOf(1 - player)));
                endCarry("broke free", true);
                const float hop[3] = { 0, 18, 0 };
                if (!mario64::isOn(player))
                    smoSetVelocity(actor, hop);
            } else {
                placeHeld();
            }
        }
        Throw& thrown = sThrows[player];
        if (thrown.frames > 0) {
            thrown.frames--;
            thrown.velocity[0] *= 0.98f;
            thrown.velocity[1] -= cThrowGravity;
            thrown.velocity[2] *= 0.98f;
            if ((thrown.velocity[1] < 0 && smoIsCollidedGround(field<void*>(actor, off::cCollider))) || !canCarry(player))
                thrown.frames = 0;
            else
                setPose(actor, thrown.yaw);
        }
        updateSlide(player);
        updateMoonPose(player);
    }

    // every frame of the stage, cutscenes too
    void watchCarry() {
        if (isDemo())
            sThrows[0].frames = sThrows[1].frames = 0;
        if (sCarrier >= 0 && (isDemo() || !canCarry(0) || !canCarry(1) || !gSettings.carry))
            endCarry("something else", true);
    }

    // The last resort, once what he had captured is dead: forget it. His next movement ends the capture by itself.
    void clearHack(void* actor) {
        void* keeper = field<void*>(actor, off::cHackKeeper);
        log("2p: capture cleared\n");
        field<void*>(keeper, off::cHackPlayerSensor) = nullptr;
        memset(&field<u8>(keeper, off::cHackFlags), 0, 7);
        field<void*>(keeper, off::cHackActor) = nullptr;
        field<void*>(keeper, off::cHackSensor) = nullptr;
        field<void*>(keeper, off::cHackInfo) = nullptr;
    }

    // These run as the player. He is freed of whatever holds him. A capture takes a few frames to let go, and he must be
    // there to hear it: otherwise he would come back still tied to it.
    void startLeaving(int player, const char* why) {
        void* actor = playerOf(player);
        log("2p: player %d leaves (%s)%s\n", player + 1, why, isCapturing(actor) ? ", capturing" : "");
        endCarry("a player leaves", true);
        sThrows[player].frames = 0;
        if (player && sFlowerWatcher && smoFlowerIsEquip(sFlowerWatcher))
            smoFlowerEndEquip(sFlowerWatcher, false);
        void* bindKeeper = field<void*>(actor, off::cBindKeeper);
        if (field<void*>(bindKeeper, off::cBindSensor))
            smoCancelBind(bindKeeper);
        void* carryKeeper = field<void*>(actor, off::cCarryKeeper);
        if (smoIsCarry(carryKeeper))
            dropObject(player);
        sHasObject[player] = false;
        if (isCapturing(actor))
            smoCancelHack(field<void*>(actor, off::cHackKeeper));
        sLeave[player] = 1;
    }

    void putCapOn(void* actor) {
        void* hackCap = cap(actor);
        void* target = field<void*>(hackCap, off::cCapTarget);
        if (target && smoIsNerve(hackCap, nerve(off::cNrvCapLockOn)))
            smoSendCapCancelLockOn(target, field<void*>(hackCap, off::cCapLockOnSensor));
        smoForcePutOn(hackCap);
    }
    void putCapOn(int player) { putCapOn(playerOf(player)); }

    // true: nothing holds him any more
    bool updateFreeing(int player) {
        int frames = ++sLeave[player];
        void *actor = playerOf(player), *hackKeeper = field<void*>(actor, off::cHackKeeper);
        if (isCapturing(actor)) {
            if (frames == cLeaveKillFrames) {
                log("2p: capture did not let go, killed\n");
                smoKillHack(hackKeeper);
            }
            if (isCapturing(actor) && frames >= cLeaveClearFrames)
                clearHack(actor);
            return false;
        }
        if (smoIsNerve(actor, nerve(off::cNrvHack)) && frames < cLeaveClearFrames * 2)
            return false;

        putCapOn(player);
        sLeave[player] = 0;
        (player ? sKillRequest : sKillP1) = false;
        return true;
    }

    void updateLeaving() {
        if (!updateFreeing(1))
            return;
        if (sCameras)
            p2ViewTarget() = sP2Target;
        if (sIsLost && canFloat(1)) {
            startBubble(1);
            return;
        }
        sRespawnDelay = sLifeFrames < cQuickDeathFrames && sSeparate ? sRespawnDelay * 2 : cRespawnFrames;
        if (sRespawnDelay > cMaxRespawnFrames)
            sRespawnDelay = cMaxRespawnFrames;
        sRespawnWait = sRespawnDelay;
        mario64::leave(1);
        showP2(false);
        log("2p: player 2 out\n");
    }

    constexpr float cAboveRider = 200;
    // to the other player. Runs as him
    void moveToOther(int player) {
        void *actor = playerOf(player), *other = playerOf(1 - player);
        float trans[3], quat[4];
        memcpy(trans, smoGetTrans(other), sizeof(trans));
        memcpy(quat, smoGetQuat(other), sizeof(quat));
        bool isBound = field<void*>(field<void*>(other, off::cBindKeeper), off::cBindSensor);
        if (isCapturing(other) || isBound)
            trans[1] += cAboveRider;                        // not inside what he rides or is
        sMoonPoses[player] = {};                            // or he would hang in the air over there
        smoSetVelocityZero(actor);
        mario64::warped(player);
        smoWarpPlayer(actor, trans, quat);
        smoSetNerve(actor, nerve(off::cNrvFall));
        if (!isBound && smoIs2D(static_cast<u8*>(other) + off::cDimension)) {
            // into an 8-bit wall: only a pipe lets a player become 2D. His next movement sees where he is and does the rest
            float gravity[3];
            memcpy(gravity, smoGetGravity(other), sizeof(gravity));
            smoSetGravity(actor, gravity);                  // walls without their own keep the one he comes with
            smoAllow2D(field<void*>(actor, off::cDimensionKeeper));
            log("2p: player %d goes 2D\n", player + 1);
        }
        void* damage = field<void*>(actor, off::cDamageKeeper);
        field<bool>(damage, off::cDamageInvalid) = true;
        field<s32>(damage, off::cDamageInvalidCount) = cInvincibleFrames;
        if (player)
            sKillRequest = false;
        sJoined[player] = true;
        startSameCapture(player);
        log("2p: player %d to %.0f %.0f %.0f\n", player + 1, trans[0], trans[1], trans[2]);
    }
    void moveP2ToP1() { moveToOther(1); }

    // ---- R: to the other player ----
    // Not from or to where one cannot just appear: captures and 8-bit walls (from), pipes and whatever else holds a player. If the
    // other one is in the air, it waits a moment for him to land.
    constexpr int cTeleportWait = 120;
    int sTeleportWait[2];

    bool isTeleportPressed(int port) {
        if (port < 0)
            return false;
        if (smoIsPadTypeJoySingle(port))                    // sideways, R is SR, for crouching: both together
            return (smoIsPadTriggerR(port) && smoIsPadHoldL(port)) || (smoIsPadTriggerL(port) && smoIsPadHoldR(port));
        return smoIsPadTriggerR(port);
    }
    bool isFree(int player, bool isIn2DFine = false) {
        void* actor = playerOf(player);
        return !sBubbles[player].on && !sLeave[player] && !isTalking(player) && !smoIsPlayerDead(actor) && (isIn2DFine || !smoIs2D(static_cast<u8*>(actor) + off::cDimension))
            && !field<void*>(field<void*>(actor, off::cBindKeeper), off::cBindSensor);
    }
    // after a player's movement, as him
    void updateTeleport(int player) {
        int& wait = sTeleportWait[player];
        if (!sP2InPlay || sLeave[1] > 0 || menu::hasPad(player) || wardrobe::isOpen() || isDemo()) {
            wait = 0;
            return;
        }
        void *actor = playerOf(player), *other = playerOf(1 - player);
        if (isTeleportPressed(portOf(player)) && !isCapturing(actor))
            wait = cTeleportWait;
        if (wait <= 0)
            return;
        wait--;
        if (sCarrier >= 0 || isCapturing(actor) || !isFree(player)) {
            wait = 0;
            return;
        }
        if (!isFree(1 - player, true) || !(isCapturing(other) || smoIsPlayerOnGround(other) || smoIsPlayerInWater(other)))
            return;
        wait = 0;
        sThrows[player].frames = 0;
        void* carryKeeper = field<void*>(actor, off::cCarryKeeper);
        if (smoIsCarry(carryKeeper))
            dropObject(player);
        putCapOn(player);
        moveToOther(player);
    }
    // then R does not also turn the camera: L does
    bool isTeleportPad(int port) {
        if (!sP2InPlay || smoIsPadTypeJoySingle(port))
            return false;
        int player = port == sP2Port;
        return (player || port == portOf(0) || port < 0) && !isCapturing(playerOf(player));
    }

    // of the player whose code runs
    void refillLife() {
        void* data = hitPointData();
        field<s32>(data, off::cHitPoint) = field<bool>(data, off::cIsKidsMode) && !field<bool>(data, off::cIsNormalForced) ? 6 : 3;
        field<bool>(data, off::cHasMaxUp) = false;
    }

    // ---- bubbles ----
    // Whoever dies while the other one lives gets into a bubble: the one Assist Mode has, every player has his own. His own
    // movement does not run in there, so nothing stops, hurts or holds him; the mod flies him. When he touches the other player
    // the bubble pops and he lives again. If the other one is lost too before that, it is Odyssey's own death.
    constexpr float cArrowUp = 250;                         // the arrow, above his feet
    constexpr float cBubbleUp = 80;                         // its middle, above his feet
    constexpr float cBubbleSpeed = 24, cBubbleFast = 44;
    constexpr float cBubbleReach = 190;
    constexpr int cBubbleMinFrames = 60;                    // who dies next to the other one still sees it
    constexpr int cAwayFrames = 30;                         // without a bubble: before A brings him back
    constexpr int cBubbleAppearFrames = 45;                 // as in PlayerStateRecoveryDead

    void* recoveryOf(int player) { return field<void*>(playerOf(player), off::cRecovery); }
    void bubbleAnim(int player, const char* name) {
        SmoSafeString anim = safeString(name);
        if (!mario64::isOn(player))
            smoStartAnim(field<void*>(playerOf(player), off::cAnimator), &anim);
    }
    // a bubble not in 8-bit walls, and only while there is somebody to fly to
    bool canFloat(int player) {
        int other = 1 - player;
        return sP1.actor && sP2InPlay && sSeparate && !sIsGameOver && !sBubbles[player].on && !sBubbles[other].on && !sLeave[other]
            && !(gSettings.bubble && smoIs2D(static_cast<u8*>(playerOf(player)) + off::cDimension));
    }
    void hideAway(int player) {
        void* actor = playerOf(player);
        for (void* model : { bodyOf(actor), cap(actor) })
            smoHideModel(model);
    }
    void showInBubble(int player, bool isOut) {
        void *actor = playerOf(player), *hackCap = cap(actor);
        for (void* model : { bodyOf(actor), hackCap })
            mario64::isOn(player) || (model == hackCap && smoIsCapHide(hackCap)) ? smoHideModel(model) : smoShowModel(model);
        for (void* owner : { actor, hackCap })
            if (void* keeper = field<void*>(owner, off::cSensorKeeper))
                isOut ? smoSensorsOn(keeper) : smoSensorsOff(keeper);
    }
    // These run as the player
    void startBubble(int player) {
        void* actor = playerOf(player);
        refillLife();
        sMoonPoses[player] = {};
        sThrows[player].frames = 0;
        smoSetNerve(actor, nerve(off::cNrvFall));
        smoSetVelocityZero(actor);
        mario64::leave(player);
        showInBubble(player, false);                        // (nothing touches him: without a bubble too)
        float front[3];
        frontOf(actor, front);
        Bubble& bubble = sBubbles[player];
        bubble = {};
        bubble.on = true;
        bubble.isAway = !gSettings.bubble;
        bubble.velocity[1] = 14;
        bubble.yaw = yawOf(front);
        memcpy(bubble.trans, smoGetTrans(actor), sizeof(bubble.trans));
        if (bubble.isAway) {
            hideAway(player);
            log("2p: player %d is lost, until he presses A\n", player + 1);
            return;
        }
        bubbleAnim(player, "TractorBubbleStart");
        smoStartRecovery(recoveryOf(player), cBubbleUp);
        log("2p: player %d is in a bubble at %.0f %.0f %.0f\n", player + 1, bubble.trans[0], bubble.trans[1], bubble.trans[2]);
    }
    void hideArrow(int player) {
        if (sIsArrowOn[player])
            smoHeadArrowForceEnd(sArrows[player]);
        sIsArrowOn[player] = false;
    }
    void leaveBubble(int player) {
        hideArrow(player);
        if (!sBubbles[player].isAway)
            smoEndRecovery(recoveryOf(player));             // it pops; his movement does the rest
        showInBubble(player, true);
    }
    void popBubble(int player) {
        if (!sBubbles[player].isSuspended) {
            leaveBubble(player);
            mario64::enter(player, true);
        }
        sBubbles[player] = {};
        moveToOther(player);
        if (player)
            sLifeFrames = sHackDemoFrames = sDeadCaptureFrames = 0;
        log("2p: player %d lives again\n", player + 1);
    }

    // the stick as his camera sees it, in x and z
    void stickDirection(int port, const float* from, float* direction) {
        direction[0] = direction[1] = 0;
        const float* stick = port >= 0 ? smoGetLeftStick(port) : nullptr;
        if (!stick || !sCameras)
            return;
        const float* camera = smoGetViewCameraPos(field<void*>(sCameras, off::cCameraInfo), 0);
        float x = from[0] - camera[0], z = from[2] - camera[2], length = sqrtf(x * x + z * z);
        if (length < 1)
            return;
        x /= length;
        z /= length;
        direction[0] = x * stick[1] - z * stick[0];
        direction[1] = z * stick[1] + x * stick[0];
    }

    // as isFree, but riding (a scooter) or in a capture he still can: the one in the bubble pops above him. And in an 8-bit wall,
    // where both are 2D then, but not while a pipe has him
    bool canRescue(int player) {
        void* actor = playerOf(player);
        return !sBubbles[player].on && !sLeave[player] && !smoIsPlayerDead(actor)
            && !(smoIs2D(static_cast<u8*>(actor) + off::cDimension) && field<void*>(field<void*>(actor, off::cBindKeeper), off::cBindSensor));
    }
    // instead of his movement. False: his movement has to run
    bool updateBubble(int player) {
        Bubble& bubble = sBubbles[player];
        void *actor = playerOf(player), *other = playerOf(1 - player);
        if (isDemo()) {
            if (bubble.isSuspended)
                return false;
            hideArrow(player);
            if (!smoIsNerve(actor, nerve(off::cNrvDemo))) {     // it is not about him
                bubble.isAway ? hideAway(player) : mario64::floatAt(player, bubble.trans);
                return true;
            }
            bubble.isSuspended = true;
            leaveBubble(player);
            mario64::enter(player, true);
            log("2p: player %d leaves his bubble for a cutscene\n", player + 1);
            return false;
        }
        if (bubble.isSuspended) {
            popBubble(player);
            return true;
        }

        bubble.frames++;
        int port = portOf(player);
        bool hasPad = port >= 0 && !menu::hasPad(player);
        const float* goal = smoGetTrans(other);
        if (bubble.isAway) {                                // he watches the other one, and is with him when he presses A
            hideAway(player);
            memcpy(bubble.trans, goal, sizeof(bubble.trans));
            smoSetTrans(actor, bubble.trans);
            smoSetVelocityZero(actor);
            bool isBack = hasPad && smoIsPadTriggerA(port);
            if (player && port < 0)                         // no controller: by himself, once it is safe there
                isBack = isCapturing(other) || smoIsPlayerOnGround(other) || smoIsPlayerInWater(other);
            if (bubble.frames >= cAwayFrames && isBack && canRescue(1 - player))
                popBubble(player);
            return true;
        }
        const float toOther[3] = { goal[0] - bubble.trans[0], goal[1] - bubble.trans[1], goal[2] - bubble.trans[2] };
        float distance = sqrtf(toOther[0] * toOther[0] + toOther[1] * toOther[1] + toOther[2] * toOther[2]);
        float wanted[3] = {};
        if (bubble.frames > cBubbleAppearFrames / 2) {
            if (player && port < 0) {                       // no controller: it finds its way by itself
                for (int i = 0; i < 3 && distance > 1; i++)
                    wanted[i] = toOther[i] / distance * cBubbleSpeed;
            } else if (hasPad) {
                if (smoIsPadHoldY(port) || smoIsPadHoldX(port)) {   // fast, but only straight to the other one
                    for (int i = 0; i < 3 && distance > 1; i++)
                        wanted[i] = toOther[i] / distance * fminf(cBubbleFast, distance);
                } else {
                    float direction[2];
                    stickDirection(port, bubble.trans, direction);
                    wanted[0] = direction[0] * cBubbleSpeed;
                    wanted[2] = direction[1] * cBubbleSpeed;
                    wanted[1] = (float(smoIsPadHoldA(port)) - float(smoIsPadHoldB(port))) * cBubbleSpeed * 0.8f;
                }
            }
        }
        for (int i = 0; i < 3; i++) {
            bubble.velocity[i] += (wanted[i] - bubble.velocity[i]) * 0.1f;
            bubble.trans[i] += bubble.velocity[i];
        }
        if (gSettings.camera == cCameraShared && distance > cSharedLeash)      // one camera: not out of its sight
            for (int i = 0; i < 3; i++)
                bubble.trans[i] = goal[i] - toOther[i] / distance * cSharedLeash;
        if (wanted[0] * wanted[0] + wanted[2] * wanted[2] > 9)
            bubble.yaw = yawOf(wanted);

        smoSetTrans(actor, bubble.trans);
        smoSetVelocityZero(actor);
        setPose(actor, bubble.yaw);
        mario64::floatAt(player, bubble.trans);
        void* recovery = recoveryOf(player);
        if (bubble.frames == cBubbleAppearFrames) {
            smoStartBubbleWait(recovery);
            bubbleAnim(player, "TractorBubbleWait");
        }
        smoUpdateRecoveryBubble(recovery);
        if (sArrows[player] && bubble.frames >= cBubbleAppearFrames) {
            const float from[3] = { bubble.trans[0], bubble.trans[1] + cArrowUp, bubble.trans[2] }, to[3] = { goal[0], goal[1] + cBubbleUp, goal[2] };
            smoHeadArrowUpdate(sArrows[player], from, to, false, true);
            sIsArrowOn[player] = true;
        }

        void* captured = field<void*>(field<void*>(other, off::cHackKeeper), off::cHackSensor);
        float reach = cBubbleReach + (captured ? fminf(smoGetSensorRadius(captured), 500) : 0);
        if (bubble.frames >= cBubbleMinFrames && distance < reach && canRescue(1 - player))
            popBubble(player);
        return true;
    }

    // player 1 is in a bubble, or about to be, and player 2 is lost as well
    void loseBoth() {
        log("2p: both are lost\n");
        PlayerContext context(0);
        sIsGameOver = true;
        sLeave[0] = 0;
        sKillP1 = false;
        if (sBubbles[0].on && !sBubbles[0].isSuspended)
            leaveBubble(0);
        sBubbles[0] = {};
        field<s32>(hitPointData(), off::cHitPoint) = 0;
        mario64::die(0);
        smoSetNerve(sP1.actor, nerve(off::cNrvDead));
    }

    // Player 1's Odyssey death, in an 8-bit wall, is final, also if he falls out of the wall with it: the stage already starts again.
    // Called wherever it can begin, as him
    void noteDeath() {
        if (!sP2InPlay || sIsGameOver || sBubbles[0].on || sLeave[0] || canFloat(0)
            || (field<s32>(hitPointData(), off::cHitPoint) > 0 && !smoIsNerve(sP1.actor, nerve(off::cNrvDead))))
            return;
        sIsGameOver = true;
        log("2p: player 1 is dead, the stage starts again\n");
    }

    // after his movement, as him
    void updateP1() {
        noteDeath();
        if (!sP2.actor || sBubbles[0].on || isDemo())
            return;
        startSharedHack(0);
        if (sLeave[0] > 0) {
            if (!updateFreeing(0))
                return;
            if (canFloat(0))
                startBubble(0);
            return;                                         // else: no life left, Odyssey's death
        }
        bool isLost = sKillP1 || field<s32>(hitPointData(), off::cHitPoint) <= 0 || smoIsNerve(sP1.actor, nerve(off::cNrvDead));
        if (isLost && canFloat(0))
            startLeaving(0, "lost");
        else if (sKillP1) {                                 // meanwhile player 2 was lost: no bubble
            sKillP1 = false;
            field<s32>(hitPointData(), off::cHitPoint) = 0;
        }
    }

    void spawnP2() {
        showP2(true);
        void* data = hitPointData();
        if (sIsLost || field<s32>(data, off::cHitPoint) <= 0) {
            refillLife();
            sIsLost = true;
        }
        mario64::enter(1, sIsLost);
        sIsLost = false;
        moveP2ToP1();
        sLifeFrames = sLeave[1] = sHackDemoFrames = sDeadCaptureFrames = 0;
        log("2p: player 2 in, port %d, life %d\n", sP2Port, field<s32>(data, off::cHitPoint));
    }

    // he falls into the stage, or a part of it, and has no controls until he lands
    bool isArriving(void* actor) {
        void* fall = field<void*>(actor, off::cFallState);
        return smoIsNerve(actor, nerve(off::cNrvFall)) && (field<bool>(fall, off::cFallFromStart) || field<void*>(fall, off::cFallArea));
    }

    // once per frame, after player 1 moved
    void updateP2() {
        int port = smoGetPlayerPort(1);
        sP2Port = port >= 0 && port != smoGetPlayerPort(0) ? port : -1;
        smoIsSeparatePlay(static_cast<u8*>(sP1.actor) + off::cSceneObjHolder);  // its hook sets sSeparate

        if (sBubbles[0].on && !sBubbles[0].isSuspended && (!sP2InPlay || !sSeparate)) {     // nobody left to fly to
            PlayerContext context(0);
            popBubble(0);
        }
        if (!sP2InPlay) {
            if (!sSeparate || isDemo() || smoIsPlayerDead(sP1.actor))
                return;
            if (sRespawnWait > 0 && --sRespawnWait > 0)
                return;
            // not over a pit or in mid-flight, unless player 2 insists with A. But they arrive together, falling
            bool isFalling = isArriving(sP1.actor);
            if (isFalling || isCapturing(sP1.actor) || smoIsPlayerOnGround(sP1.actor) || smoIsPlayerInWater(sP1.actor) || (sP2Port >= 0 && smoIsPadTriggerA(sP2Port))) {
                PlayerContext context(1);
                spawnP2();
                if (isFalling)                              // neither can he steer until he lands
                    smoSetCollisionTrigger(field<void*>(sP2.actor, off::cTrigger), cTriggerFallFromStart);
            }
            return;
        }

        sLifeFrames++;
        if (isDemo())
            return;
        const char* why = nullptr;
        PlayerContext context(1);
        startSharedHack(1);
        if (sBubbles[1].on) {
            if (!sSeparate) {
                if (!sBubbles[1].isAway)
                    smoEndRecovery(recoveryOf(1));
                hideArrow(1);
                sBubbles[1] = {};
                sRespawnWait = cRespawnFrames;
                showP2(false);
            }
            return;
        }
        if (sLeave[1] > 0) {
            updateLeaving();
            return;
        }
        if (!sSeparate)
            why = "2-player mode off";
        else if (sKillRequest || field<s32>(hitPointData(), off::cHitPoint) <= 0)
            why = "lost";
        else if (smoIsNerve(sP2.actor, nerve(off::cNrvDead)) || smoIsNerve(sP2.actor, nerve(off::cNrvAbyss)))
            why = "dead";
        sIsLost = why && sSeparate;
        if (sIsLost && (sBubbles[0].on || sLeave[0] > 0))
            loseBoth();
        if (!why && !sBubbles[0].on && gSettings.camera == cCameraShared && !field<void*>(field<void*>(sP2.actor, off::cBindKeeper), off::cBindSensor)) {
            const float *p1 = smoGetTrans(sP1.actor), *p2 = smoGetTrans(sP2.actor);
            float x = p1[0] - p2[0], y = p1[1] - p2[1], z = p1[2] - p2[2];
            bool isP1Safe = isCapturing(sP1.actor) || smoIsPlayerOnGround(sP1.actor) || smoIsPlayerInWater(sP1.actor);
            if (isP1Safe && x * x + y * y + z * z > cSharedLeash * cSharedLeash) {
                if (isCapturing(sP2.actor))
                    why = "too far away";
                else
                    moveP2ToP1();
            }
        }
        if (why)
            startLeaving(1, why);
    }

    // every frame of the stage, cutscenes too: nothing may hold player 2, or the game with him, forever
    void watchP2() {
        if (!sP2InPlay) {
            showP2(false);                                  // the game shows every player once the stage starts
            return;
        }
        watchCarry();
        void* keeper = field<void*>(sP2.actor, off::cHackKeeper);
        sHackDemoFrames = isCapturing(sP2.actor) && isHackDemo(sP2.actor) ? sHackDemoFrames + 1 : 0;
        if (sHackDemoFrames > cMaxHackDemoFrames) {
            log("2p: capture cutscene stuck, ended\n");
            PlayerContext context(1);
            smoEndHackStartDemo(keeper, field<void*>(keeper, off::cHackActor));
            sHackDemoFrames = 0;
            sKillRequest = true;
        }
        bool deadCapture = isCapturing(sP2.actor) && !isDemo() && smoIsActorDead(field<void*>(keeper, off::cHackActor));
        sDeadCaptureFrames = deadCapture ? sDeadCaptureFrames + 1 : 0;
        if (sDeadCaptureFrames > cMaxDeadCaptureFrames) {
            clearHack(sP2.actor);
            sDeadCaptureFrames = 0;
        }
    }

    // A cutscene stops the enemies but not the players, who each get told to stand still. Only the one it is for is told
    // here, so the other one is stopped. Unless something holds him: it may be what the cutscene waits for.
    bool isStoppedByDemo(int player) {
        if (!sP2InPlay || player == sDemoPlayer || !isDemo())
            return false;
        void* actor = player ? sP2.actor : sP1.actor;
        return !field<void*>(field<void*>(actor, off::cBindKeeper), off::cBindSensor);
    }

    bool isSpecialCostume(const char* costume) { return costume && !strcmp(costume, "MarioInvisible"); }
    void setCostume(void* info, int player) {
        if (const char* costume = wardrobe::costume(player))
            field<const char*>(info, off::cInitCostume) = costume;
        if (const char* cap = wardrobe::cap(player))
            field<const char*>(info, off::cInitCap) = cap;
    }

    void loadP2Life();

    // Executor lists are fixed once the stage is set up, so player 2 is always created, right after player 1.
    void createP2(void* player1) {
        auto* heap = static_cast<sead::Heap*>(smoGetCurrentHeap());
        size freeBefore = heap ? heap->getFreeSize() : 0;
        if (heap && freeBefore < cMinFreeHeap) {            // then Odyssey's own 2-player mode works as usual
            log("2p: only %zu KB free, no player 2 here\n", freeBefore / 1024);
            return;
        }
        if (sHolder->capacity < 2) {
            auto* entries = new PlayerHolder::Entry[2] {};
            entries[0] = sHolder->entries[0];
            sHolder->entries = entries;
            sHolder->capacity = 2;
        }
        const void* sceneObjHolder = static_cast<u8*>(player1) + off::cSceneObjHolder;
        void* hackTextures = smoGetSceneObj(sceneObjHolder, cHackTextureSceneObj);

        alignas(16) u8 info[off::cInitSize];
        memcpy(info, sPlayerInitInfo, sizeof(info));
        setCostume(info, 1);
        void* cameras = field<void*>(field<void*>(sScene, off::cSceneKit), off::cKitCameraDirector);
        void* cameraInfo = field<void*>(cameras, off::cCameraInfo);
        if (field<s32>(cameras, off::cCameraNum) >= 2)      // his stick is relative to his own camera
            for (size at = 0; at + 8 <= sizeof(info); at += 8)
                if (field<const void*>(info, at) == smoGetViewMtxPtr(cameraInfo, 0))
                    field<const void*>(info, at) = smoGetViewMtxPtr(cameraInfo, 1);

        sHolder->num = 0;                                   // as it was when player 1 was set up
        sCreatingP2 = true;
        void* player2 = smoCreatePlayer("PlayerActorHakoniwa");
        void** vtable = *static_cast<void***>(player2);
        reinterpret_cast<void (*)(void*, const void*, const void*)>(vtable[0xe0 / 8])(player2, sActorInitInfo, info);
        sCreatingP2 = false;
        sHolder->num = 1;
        if (hackTextures)
            smoSetSceneObj(sceneObjHolder, hackTextures, cHackTextureSceneObj);

        *field<s32*>(field<void*>(player2, off::cInput), off::cPoseAnalyzer) = 1;
        sP1 = sHolder->entries[0];
        sP2 = { player2, smoCreatePadRumbleKeeper(player2, 1) };
        sHolder->entries[1] = sP2;
        sContext = 0;
        loadP2Life();
        sRespawnWait = 30;
        showP2(false);
        log("2p: player 2 created (%p, player 1 %p, %d slots, %zu of %zu KB)\n", player2, player1, sHolder->capacity,
            heap ? (freeBefore - heap->getFreeSize()) / 1024 : 0, freeBefore / 1024);
    }
}

// other characters were chosen: the same stage again, and back to where player 1 was
namespace {
    struct Return {
        int wait;                           // frames of movement in the new stage until then, 0: no
        bool isArrived;                     // in the new stage
        float trans[3], quat[4];
    } sReturn;
    constexpr int cReturnWait = 10;
    void updateReturn(void* player1) {
        if (!sReturn.isArrived || !sReturn.wait || --sReturn.wait)
            return;
        mario64::warped(0);
        smoWarpPlayer(player1, sReturn.trans, sReturn.quat);
        smoSetVelocityZero(player1);
    }

    void reload(void* gameData) {
        const char* stage = smoGetStageName(gameData);
        sReturn = {};
        if (smoIsPlayerOnGround(sP1.actor) && !isCapturing(sP1.actor) && !smoIs2D(static_cast<u8*>(sP1.actor) + off::cDimension)) {
            memcpy(sReturn.trans, smoGetTrans(sP1.actor), sizeof(sReturn.trans));
            memcpy(sReturn.quat, smoGetQuat(sP1.actor), sizeof(sReturn.quat));
            sReturn.wait = cReturnWait;
        }
        alignas(16) u8 info[0x280];
        smoChangeStageInfoCtor(info, gameData, "", stage, false, -1, 0);
        smoChangeNextStage(gameData, info, 0);
        log("2p: %s again, with %s and %s\n", stage, gCharacters[gSettings.character[0]].name, gCharacters[gSettings.character[1]].name);
    }
}

// ---- creation ----
HkTrampoline stageInitHook = [](TrampolineStatic(), void* scene, const void* info) -> void {
    forgetPlayers();
    spawn::forget();
    sIsHolding[0] = sIsHolding[1] = false;
    sCookatiel = nullptr;
    sCeremony = nullptr;
    sCarrier = -1;
    sThrows[0] = sThrows[1] = {};
    sSlides[0].on = sSlides[1].on = false;
    sStageInit = true;
    sScene = scene;
    wardrobe::startStage();
    sReturn.isArrived = true;
    voice::startStage();
    orig(scene, info);
    sStageInit = false;
};
// how near to full the biggest stages are
HkTrampoline sceneEndInitHook = [](TrampolineStatic(), void* scene, const void* info) -> void {
    if (sStageInit && scene == sScene && sP2.actor)         // actors can only be made until here
        for (void*& arrow : sArrows) {
            void* made = operator new(0x120);
            smoHeadArrowCtor(made, "BubbleArrow");
            smoInitActorNoPlacement(made, info);
            arrow = made;
        }
    if (sStageInit && scene == sScene)
        spawn::beforeEndInit(scene, info);
    orig(scene, info);
    auto* heap = static_cast<sead::Heap*>(smoGetSceneHeap());
    if (sStageInit && scene == sScene && heap)
        log("2p: the stage is there, %zu MB left\n", heap->getFreeSize() >> 20);
};
// the arrow is as clear as the first player is near the camera, who may be the one in the bubble: ours always shows
HkTrampoline arrowAlphaHook = [](TrampolineStatic(), void* actor) -> void {
    if (!actor || (actor != sArrows[0] && actor != sArrows[1]))
        orig(actor);
};
// Assist Mode's own arrow is not over player 1's bubble as well
HkTrampoline arrowUpdateHook = [](TrampolineStatic(), void* arrow, const float* from, const float* goal, bool isHorizontal, bool isOn) -> void {
    bool isOurs = arrow == sArrows[0] || arrow == sArrows[1];
    orig(arrow, from, goal, isHorizontal, isOn && (isOurs || !sBubbles[0].on));
};
// nothing may follow the pointers into a stage that is gone, e.g. while travelling to another kingdom
HkTrampoline stageDeleteHook = [](TrampolineStatic(), void* scene) -> void {
    forgetPlayers();
    spawn::forget();
    orig(scene);
};
HkTrampoline stageControlHook = [](TrampolineStatic(), void* scene) -> void {
    orig(scene);
    spawn::control(scene);
    if (sP2.actor)
        watchP2();
};
static const char* smoInitCostume(const void* playerInfo) {
    return *reinterpret_cast<const char* const*>(static_cast<const u8*>(playerInfo) + off::cInitCostume);
}
HkTrampoline initPlayerHook = [](TrampolineStatic(), void* player, const void* info, const void* playerInfo) -> void {
    if (!sStageInit)                                        // the title screen or the world-travel cutscene: no partner
        forgetPlayers();
    sActorInitInfo = info;
    sPlayerInitInfo = playerInfo;
    voice::startPlayer(sCreatingP2);
    alignas(16) u8 changed[off::cInitSize];
    memcpy(changed, playerInfo, sizeof(changed));
    if (!sCreatingP2 && !isSpecialCostume(smoInitCostume(playerInfo)))
        setCostume(changed, 0);
    mario64::startInit(sCreatingP2, smoInitCostume(changed), field<const char*>(changed, off::cInitCap));
    orig(player, info, changed);
    mario64::endInit(sCreatingP2, player, info);
    wardrobe::tintSleeves(smoInitCostume(changed), field<const char*>(changed, off::cInitCap));
    voice::endPlayer();
};
// In cutscenes another actor plays player 1, dressed as the save file says. Some cutscenes have clothes of their own (he lands
// in the Cascade Kingdom with a captain's hat): those are Mario's, the others keep what they wear.
static void dress(void* actor, size string, const char* name) {
    char* text = field<char*>(actor, string + 0x8);
    if (wardrobe::isOurs(name) && !text[0])
        snprintf(text, field<s32>(actor, string + 0x10), "%s", name);
}
HkTrampoline demoPlayerInitHook = [](TrampolineStatic(), void* actor, const void* info) -> void {
    dress(actor, off::cDemoSuit, wardrobe::costume(sDressed));
    dress(actor, off::cDemoHat, wardrobe::cap(sDressed));
    sCreatingDemo = true;
    orig(actor, info);
    wardrobe::tintSleeves(wardrobe::costume(sDressed), wardrobe::cap(sDressed));
    sCreatingDemo = false;
};
HkTrampoline demoCapInitHook = [](TrampolineStatic(), void* actor, const void* info) -> void {
    dress(actor, off::cDemoCapHat, wardrobe::cap(0));
    sCreatingDemo = true;
    orig(actor, info);
    sCreatingDemo = false;
};
// The stand-in wears what player 1 wears, the wardrobe starts with what its user wears, and everyone else who looks at
// clothes (the doors that only let a chef in) sees the game's own costume.
static const char* worn(void* gameData, const char* saved, int part) {
    if (isSpecialCostume(saved))
        return saved;
    int player = wardrobe::isOpen() ? wardrobe::user() : sCreatingDemo ? sDressed : 0;
    const char* name = part ? wardrobe::cap(player) : wardrobe::costume(player);
    if (!name)
        return player ? saved : wardrobe::saved(gameData, saved, part);
    static char sGameName[2][wardrobe::cNameSize];
    return sCreatingDemo || wardrobe::isOpen() ? name : wardrobe::gameName(name, sGameName[part]);
}
HkTrampoline costumeNameHook = [](TrampolineStatic(), void* gameData) -> const char* { return worn(gameData, orig(gameData), 0); };
HkTrampoline capNameHook = [](TrampolineStatic(), void* gameData) -> const char* { return worn(gameData, orig(gameData), 1); };
HkTrampoline registerPlayerHook = [](TrampolineStatic(), PlayerHolder* holder, void* player, void* rumble) -> void {
    orig(holder, player, rumble);
    if (sStageInit && !sP2.actor && holder->num == 1 && sActorInitInfo) {
        sHolder = holder;
        createP2(player);
    }
};
// ---- a capture of player 1's that player 2 gets one of too: Cookatiel's Lava Bubble, Bowser on the moon ----
// A second one is set up from the same placement while the stage is (the Lava Bubble's only where the stage starts in it).
// Bowser's waits out of sight. Only player 1 captures Bowser. Once he is in him (and its cutscene is over), with 2 players, player 2
// is put in his own as the game does it at a stage's start (PlayerActorHakoniwa::initAfterPlacement). So is whoever comes back to
// the other one who is in his, and player 2 in his Lava Bubble.
namespace {
    bool sCopyingHack;                      // the copy is being set up
    bool sIsForcingHack;                    // forceHack
    bool sShowingCopy;                      // the copy may appear (Bowser's)

    // beside another actor, if there is floor and no wall: two Bowsers in one place look like one
    void besideOf(const void* actor, float* trans) {
        const float* at = smoGetTrans(actor);
        memcpy(trans, at, sizeof(float) * 3);
        float front[3];
        frontOf(actor, front);
        const void* collision = static_cast<const u8*>(actor) + off::cCollisionUser;
        constexpr float cAway = 450, cRoom = 250;
        for (float side : { 1.0f, -1.0f }) {
            const float x = -front[2] * side, z = front[0] * side;
            const float chest[3] = { at[0], at[1] + 200, at[2] }, out[3] = { x * (cAway + cRoom), 0, z * (cAway + cRoom) };
            const float above[3] = { at[0] + out[0], at[1] + 200, at[2] + out[2] }, down[3] = { 0, -300, 0 };
            if (smoCheckStrikeArrow(collision, chest, out, nullptr, nullptr) || !smoCheckStrikeArrow(collision, above, down, nullptr, nullptr))
                continue;
            trans[0] += x * cAway;
            trans[2] += z * cAway;
            return;
        }
    }
    // where a captured Bowser starts from
    void setStartPose(void* koopa, const void* from) {
        memcpy(&field<float>(koopa, off::cKoopaStartQuat), smoGetQuat(from), sizeof(float) * 4);
        besideOf(from, &field<float>(koopa, off::cKoopaStartTrans));
    }

    void copyCapture(void* actor, const void* info, void* (*create)(const char*), void (*init)(void*, const void*), bool isBubble) {
        if (sCopyingHack || spawn::isMaking() || !sP2.actor || !sP1.actor || sStartHacks[1].actor || (isBubble && sStartHacks[0].actor != actor))
            return;
        void* copy = create(isBubble ? "Bubble2P" : "Koopa2P");
        if (!copy)
            return;
        sCopyingHack = true;
        init(copy, info);                                   // (through its hook, which leaves it at that)
        sCopyingHack = false;
        sStartHacks[0].actor = actor;
        sStartHacks[1] = { copy, smoGetHitSensor(copy, isBubble ? "Cap" : "Body"), isBubble ? field<void*>(copy, off::cBubbleCapTarget)
            : field<void*>(copy, off::cKoopaCapTarget), isBubble };
        if (!isBubble) {
            smoKoopaMakeDead(copy);                         // (kill would tell the stage that Bowser is gone)
            field<void*>(copy, off::cKoopaPeach) = field<void*>(copy, off::cKoopaPeachAnim) = nullptr;     // there is one Peach
        }
        log("2p: a second %s (%p) for player 2\n", isBubble ? "Lava Bubble" : "Bowser", copy);
    }
    const char* capturedName(int player) {
        void* info = isCapturing(playerOf(player)) ? field<void*>(cap(playerOf(player)), off::cCapTargetInfo) : nullptr;
        return info ? field<const char*>(info, off::cTargetHackName) : nullptr;
    }
    bool isIn(int player, const char* name) {
        const char* captured = capturedName(player);
        return captured && !strcmp(captured, name);
    }
    // as PlayerActorHakoniwa::initAfterPlacement
    void forceHack(int player, void* actor, const StartHack& hack) {
        void* keeper = field<void*>(actor, off::cHackKeeper);
        putCapOn(actor);                                    // as at a stage's start: not on its way somewhere
        if (hack.isBubble)                                  // once left it sinks: it may still be up to 150 below the lava
            smoSetColliderOffsetY(hack.actor, 0);
        smoRequestForceHack(keeper, hack.sensor, hack.info, hack.actor);
        sIsForcingHack = true;
        bool isStarted = smoExecuteForceHack(keeper, field<void*>(actor, off::cPlayerBodySensor), static_cast<u8*>(actor) + off::cPlayerHack);
        sIsForcingHack = false;
        if (!isStarted)
            return;
        smoPrepareStageStartHack(field<void*>(actor, off::cStateHack));
        smoSyncHost(field<void*>(actor, off::cModelChanger), true);
        smoSetNerve(actor, nerve(off::cNrvHack));
        log("2p: player %d in his own %s\n", player + 1, hack.isBubble ? "Lava Bubble" : "Bowser");
    }
    // Runs as the player, once per frame. Bowser lets nobody out: who has none lost him with a life, or was not here yet. So
    // whoever comes to the other one, who is in his, gets his own back.
    void startSharedHack(int player) {
        StartHack& hack = sStartHacks[player];
        void* actor = playerOf(player);
        if (!player && isIn(0, "Koopa") && !spawn::isOurs(spawn::hackedActor(0))) {  // a stage may have more than one: the last he was in
            void* koopa = field<void*>(field<void*>(actor, off::cHackKeeper), off::cHackActor);
            hack = { koopa, smoGetHitSensor(koopa, "Body"), field<void*>(koopa, off::cKoopaCapTarget), false };
            if (!sIsP1Bowser)                               // he has just captured him: player 2 gets his own after the cutscene
                sJoined[1] = true;
            sIsP1Bowser = true;
        } else if (!player) {
            sIsP1Bowser = false;
        }
        if (!hack.actor)
            return;
        if (!sP2InPlay || !sSeparate || sBubbles[player].on || sLeave[player] || isCapturing(actor) || smoIsPlayerDead(actor)
            || isDemo())
            return;
        if (hack.isBubble && !player)
            return;
        if (!isIn(1 - player, hack.isBubble ? "Bubble" : "Koopa") || spawn::isOurs(spawn::hackedActor(1 - player))) {
            sJoined[player] = false;
            return;
        }
        if (hack.isBubble) {
            if ((sCopyWait > 0 && --sCopyWait > 0) || smoIsActorDead(hack.actor))
                return;                                     // gone with him
            sCopyWait = 60;
            smoSetTrans(hack.actor, smoGetTrans(actor));
            forceHack(player, actor, hack);
            return;
        }
        if (!sJoined[player])
            return;
        if (!smoIsActorDead(hack.actor))
            smoKoopaMakeDead(hack.actor);                   // he may be falling into the abyss, deaf to everything
        sShowingCopy = true;
        smoKoopaAppear(hack.actor);
        sShowingCopy = false;
        sJoined[player] = false;
        setStartPose(hack.actor, field<void*>(field<void*>(playerOf(1 - player), off::cHackKeeper), off::cHackActor));
        forceHack(player, actor, hack);
    }
}
// ---- the Cookatiel ----
// Its fight is inside a barrier, for Lava Bubbles. When it starts with only one player in there, the other one comes to him, which
// makes him a Lava Bubble as well (startSameCapture).
namespace {
    const void* sCookatiel;                 // its fight has started, and the other player is not there yet
    float sCookatielCenter[3];
    int sFetchFrames;                       // frames since the other player was told to leave what he has captured

    bool isInPot(int player) {
        constexpr float cReach = 4500, cBelow = 1000, cAbove = 2500;
        const float* at = smoGetTrans(playerOf(player));
        const float x = at[0] - sCookatielCenter[0], y = at[1] - sCookatielCenter[1], z = at[2] - sCookatielCenter[2];
        return isIn(player, "Bubble") && x * x + z * z < cReach * cReach && y > -cBelow && y < cAbove;
    }
    // Brings a player to the other one, out of whatever he is in: called every frame until it says that he is there
    bool fetch(int player, const char* why) {
        void *actor = playerOf(player), *bindKeeper = field<void*>(actor, off::cBindKeeper);
        if (spawn::isHolding(player))
            return false;
        PlayerContext context(player);
        if (sBubbles[player].on) {
            popBubble(player);
            return true;
        }
        if (smoIsPlayerDead(actor))
            return false;
        if (isCapturing(actor)) {
            void* hackKeeper = field<void*>(actor, off::cHackKeeper);
            const int frames = ++sFetchFrames;
            if (frames == 1)
                smoCancelHack(hackKeeper);
            else if (frames == cLeaveKillFrames)
                smoKillHack(hackKeeper);
            else if (frames >= cLeaveClearFrames)
                clearHack(actor);
            return false;
        }
        endCarry(why, true);
        if (field<void*>(bindKeeper, off::cBindSensor)) {
            smoCancelBind(bindKeeper);
            return false;
        }
        if (smoIsCarry(field<void*>(actor, off::cCarryKeeper)))
            dropObject(player);
        sThrows[player].frames = 0;
        putCapOn(player);
        log("2p: %s: player %d comes too\n", why, player + 1);
        moveToOther(player);
        return true;
    }
    // once per frame, after both players' movement
    void updateCookatiel() {
        if (!sCookatiel || !sP2InPlay || !sSeparate || sLeave[0] > 0 || sLeave[1] > 0 || isDemo())
            return;
        const bool isThere[2] = { isInPot(0), isInPot(1) };
        if (isThere[0] && isThere[1]) {
            sCookatiel = nullptr;
            return;
        }
        if (!isThere[0] && !isThere[1])                     // (he has just lost his: when he has one again)
            return;
        if (fetch(isThere[0], "the Cookatiel"))
            sCookatiel = nullptr;
    }

    // ---- Metro Kingdom's festival ----
    // Whoever gets onto the roof with the stage takes most of the city away, the 8-bit wall to it as well: nobody can stay below. Once:
    // who leaves the roof later does so by himself.
    void* sCeremony;                        // the singer, while not both were up there
    bool isOnRoof(int player) {             // the area that does it
        const float* at = smoGetTrans(playerOf(player));
        return fabsf(at[0] - 40) < 3835 && fabsf(at[2] + 10272) < 4800 && at[1] > 14367 && at[1] < 22647;
    }
    void updateFestival() {
        if (!sCeremony || !sP2InPlay || !sSeparate || sLeave[0] > 0 || sLeave[1] > 0 || isDemo())
            return;
        const bool isThere[2] = { !sBubbles[0].on && isOnRoof(0), !sBubbles[1].on && isOnRoof(1) };
        if (!isThere[0] && !isThere[1])
            return;
        if ((isThere[0] && isThere[1]) || fetch(isThere[0], "the festival"))
            sCeremony = nullptr;
    }

    // the other player's Lava Bubble, if both have one
    void* otherBubble(const void* bubble) {
        void *one = spawn::hackedActor(0), *two = spawn::hackedActor(1);
        if (!one || !two || !isIn(0, "Bubble") || !isIn(1, "Bubble"))
            return nullptr;
        return one == bubble ? two : two == bubble ? one : nullptr;
    }
}
HkTrampoline cookatielStartHook = [](TrampolineStatic(), void* boss) -> void {
    orig(boss);
    if (!smoIsNerve(boss, nerve(off::cNrvCookatielMoveTurn)))
        return;
    sCookatiel = boss;
    sFetchFrames = 0;
    memcpy(sCookatielCenter, &field<float>(boss, off::cCookatielCenter), sizeof(sCookatielCenter));
    log("2p: the Cookatiel's fight starts\n");
};
HkTrampoline ceremonyInitHook = [](TrampolineStatic(), void* singer, const void* info) -> void {
    orig(singer, info);
    const float* at = smoGetTrans(singer);
    if (fabsf(at[0]) < 100 && fabsf(at[1] - 15033) < 100 && fabsf(at[2] + 9782) < 100) {    // not on other stages
        sCeremony = singer;
        sFetchFrames = 0;
    }
};
// Its last cutscene takes the bubble that hit it out of the way, and puts it back next to the moon. The other one too: the fight is over
// where it is.
HkTrampoline cookatielDeadStartHook = [](TrampolineStatic(), void* to, void* from) -> bool {
    sCookatiel = nullptr;
    void* bubble = field<void*>(to, off::cSensorHost);
    if (void* other = otherBubble(bubble)) {
        memcpy(&field<float>(other, off::cBubbleResetPos), &field<float>(bubble, off::cBubbleResetPos), sizeof(float) * 3);
        orig(smoGetHitSensor(other, "Body"), from);
    }
    return orig(to, from);
};
HkTrampoline cookatielDeadEndHook = [](TrampolineStatic(), void* to, void* from, const float* target) -> bool {
    if (void* other = otherBubble(field<void*>(to, off::cSensorHost)))
        orig(smoGetHitSensor(other, "Body"), from, target);
    return orig(to, from, target);
};

// ---- cutscenes for two, see duet.h ----
namespace {
    // after player 1's movement, also when a cutscene has stopped it
    void updateDuet() {
        sHadP2 = sP2InPlay && sSeparate;
        void *one = bodyOf(sP1.actor), *two = bodyOf(sP2.actor);
        const bool isFor = sIsDuetDemo && sSeparate && isDemo() && !sHackDemoOn && !isCapturing(sP1.actor)
            && !sBubbles[0].on && !smoIs2D(static_cast<u8*>(sP1.actor) + off::cDimension);
        if (!duet::isOn(duet::Players)) {
            if (!isFor || smoIsHideModel(one))
                return;
            PlayerContext context(1);
            if (!sP2InPlay) {                               // the stage begins with it: they arrive together
                spawnP2();
            } else if (sBubbles[1].on) {
                popBubble(1);
            } else if (isCapturing(sP2.actor) || sLeave[1] > 0 || smoIsPlayerDead(sP2.actor) || spawn::isHolding(1)
                || smoIs2D(static_cast<u8*>(sP2.actor) + off::cDimension) || field<void*>(field<void*>(sP2.actor, off::cBindKeeper), off::cBindSensor)) {
                return;                                     // he has something else to do
            }
            endCarry("a cutscene", true);
            if (smoIsCarry(field<void*>(sP2.actor, off::cCarryKeeper)))
                dropObject(1);
            sThrows[1].frames = 0;
            sMoonPoses[1] = {};
            putCapOn(sP2.actor);
            mario64::leave(1);                              // the cutscene shows Odyssey's models
            duet::start(duet::Players, one, two);
            if (!duet::isOn(duet::Players)) {
                mario64::enter(1, false);
                return;
            }
        }
        PlayerContext context(1);
        float at[3], trans[3], quat[4];
        memcpy(at, smoGetTrans(sP1.actor), sizeof(at));
        memcpy(quat, smoGetQuat(sP1.actor), sizeof(quat));
        duet::spot(duet::Players, at, trans);
        smoSetVelocityZero(sP2.actor);
        void* damage = field<void*>(sP2.actor, off::cDamageKeeper);
        field<bool>(damage, off::cDamageInvalid) = true;
        field<s32>(damage, off::cDamageInvalidCount) = cInvincibleFrames;
        if (isFor && sP2InPlay) {
            smoSetTrans(sP2.actor, trans);                  // (shadows and the like follow the actors)
            smoSetTrans(two, trans);
            smoIsHideModel(one) ? smoHideModel(two) : smoShowModel(two);
            return;
        }
        duet::stop(duet::Players);
        if (!sP2InPlay)
            return;
        smoShowModel(two);
        // he stays there if he could have walked there
        const void* collision = static_cast<const u8*>(sP1.actor) + off::cCollisionUser;
        const float chest[3] = { at[0], at[1] + 80, at[2] }, out[3] = { (trans[0] - at[0]) * 1.5f, 0, (trans[2] - at[2]) * 1.5f };
        const float above[3] = { trans[0], at[1] + 80, trans[2] }, down[3] = { 0, -130, 0 };
        mario64::enter(1, false);
        if (smoCheckStrikeArrow(collision, chest, out, nullptr, nullptr) || !smoCheckStrikeArrow(collision, above, down, nullptr, nullptr)) {
            moveToOther(1);
            return;
        }
        mario64::warped(1);
        smoWarpPlayer(sP2.actor, trans, quat);
        smoSetNerve(sP2.actor, nerve(off::cNrvFall));
    }
}
bool duet::wantsDouble() { return sHadP2; }
void duet::dressAs(int player) { sDressed = player; }

// ---- the same capture as the other one has, see spawn.h ----
namespace {
    // he has just come to the other one
    void startSameCapture(int player) {
        const char* name = capturedName(1 - player);
        const StartHack& copy = sStartHacks[1];
        if (!name || (player && copy.actor && copy.isBubble && !smoIsActorDead(copy.actor) && !strcmp(name, "Bubble")))
            return;                                         // (that one is for him already: startSharedHack)
        spawn::start(player, spawn::kindOf(name));
    }
    // after a player's movement, as him
    void updateSpawn(int player) {
        void* actor = playerOf(player);
        const bool isFree = !sBubbles[player].on && !sLeave[player] && !isHeld(player) && sCarrier != player && !smoIsPlayerDead(actor)
            && !smoIs2D(static_cast<u8*>(actor) + off::cDimension) && !field<void*>(field<void*>(actor, off::cBindKeeper), off::cBindSensor)
            && !smoIsCarry(field<void*>(actor, off::cCarryKeeper)) && !isDemo();
        spawn::update({ player, actor, cap(actor), isFree, isCapturing(actor) });
    }
    // instead of his movement, until there is something to capture: the other one may be in the air or on lava
    bool updateHolding(int player) {
        if (!spawn::isHolding(player) || sLeave[player] > 0) {
            if (sIsHolding[player])
                mario64::enter(player, false);
            sIsHolding[player] = false;
            return false;
        }
        if (!sIsHolding[player])
            mario64::leave(player);
        sIsHolding[player] = true;
        void *actor = playerOf(player), *damage = field<void*>(actor, off::cDamageKeeper);
        float trans[3];
        memcpy(trans, smoGetTrans(playerOf(1 - player)), sizeof(trans));
        trans[1] += cAboveRider;
        smoSetTrans(actor, trans);
        smoSetVelocityZero(actor);
        field<bool>(damage, off::cDamageInvalid) = true;
        field<s32>(damage, off::cDamageInvalidCount) = cInvincibleFrames;
        mario64::floatAt(player, trans);
        updateSpawn(player);
        return true;
    }
}
namespace spawn {
    void* hackedActor(int player) {
        void* actor = player && !sP2InPlay ? nullptr : playerOf(player);
        return actor && isCapturing(actor) ? field<void*>(field<void*>(actor, off::cHackKeeper), off::cHackActor) : nullptr;
    }
    const char* captureOf(int player) { return capturedName(player); }
    void putCapOn(const Player& player) { ::putCapOn(player.actor); }
    void captureBubble(const Player& player, void* bubble) {
        forceHack(player.index, player.actor, { bubble, smoGetHitSensor(bubble, "Cap"), field<void*>(bubble, off::cBubbleCapTarget), true });
    }
}
// the copy's request is not passed on: player 2 gets it later (startSharedHack)
HkTrampoline requestStartHackHook = [](TrampolineStatic(), const void* actor, void* sensor, const void* info, void* hackActor) -> void {
    if (sCopyingHack || spawn::isMaking())
        return;
    sStartHacks[0] = { hackActor ? hackActor : const_cast<void*>(actor), sensor, info, false };
    orig(actor, sensor, info, hackActor);
};
HkTrampoline bubbleInitHook = [](TrampolineStatic(), void* bubble, const void* info) -> void {
    orig(bubble, info);
    copyCapture(bubble, info, smoCreateBubble, smoBubbleInit, true);
};
HkTrampoline koopaInitHook = [](TrampolineStatic(), void* koopa, const void* info) -> void {
    orig(koopa, info);
    copyCapture(koopa, info, smoCreateKoopa, smoKoopaInit, false);
};
// the copy of Bowser stays away until player 2 gets it (a stage switch shows the real one)
HkTrampoline koopaAppearHook = [](TrampolineStatic(), void* koopa) -> void {
    if (koopa == sStartHacks[1].actor && !sShowingCopy)
        return;
    orig(koopa);
};
// ---- warp areas: a fade to elsewhere in the same stage ----
// The game looks for one only where player 1 is. Player 2 can take one too, and either takes both: when the screen opens again,
// player 2 is with player 1.
HkTrampoline warpStartHook = [](TrampolineStatic(), void* state) -> bool {
    if (orig(state))
        return true;
    if (!sP2InPlay || !sSeparate || !isFree(1) || isCapturing(sP2.actor) || isDemo())
        return false;
    PlayerContext context(1);
    bool isStarted = orig(state);
    if (isStarted)
        log("2p: player 2 takes a warp area\n");
    return isStarted;
};
HkTrampoline warpEndHook = [](TrampolineStatic(), void* state) -> void {
    bool isFirst = smoIsFirstStep(state);
    orig(state);
    if (!isFirst || !sP2InPlay || sBubbles[1].on || sLeave[1] || smoIsPlayerDead(sP2.actor))
        return;
    PlayerContext context(1);
    if (isCapturing(sP2.actor))
        smoCancelHack(field<void*>(sP2.actor, off::cHackKeeper));
    moveP2ToP1();
};
// (a cap that has just lost what it captured)
HkTrampoline invalidLifeRecoveryHook = [](TrampolineStatic(), const void* keeper) -> bool {
    void* hackCap = field<void*>(const_cast<void*>(keeper), off::cKeeperCap);
    return hackCap && field<void*>(hackCap, off::cCapTargetInfo) && orig(keeper);
};
// initAfterPlacement can start the stage already capturing something (kept through a door): player 1's alone
HkTrampoline forceHackHook = [](TrampolineStatic(), void* keeper, void* sensor, void* hack) -> bool {
    if (sP2.actor && keeper == field<void*>(sP2.actor, off::cHackKeeper) && !sIsForcingHack)
        return false;
    return orig(keeper, sensor, hack);
};
HkTrampoline initAfterPlacementHook = [](TrampolineStatic(), void* player) -> void {
    {
        PlayerContext context(isP2(player));
        orig(player);
    }
    if (isP2(player))
        showP2(false);
};

// ---- each player's code ----
namespace {
    // player 1's movement comes first each frame
    void updateMenu(void* player1) {
        if (!sScene)
            return;
        const int ports[2] = { isTalking(0) ? menu::cAway : sSeparate ? smoGetPlayerPort(0) : -1,
            !sSeparate ? menu::cNoPlayer : sP2InPlay && sP2Port >= 0 && !isTalking(1) ? sP2Port : menu::cAway };
        menu::update(ports, !isDemo() && !smoIsPlayerDead(player1));
        if (menu::hasPad(0))
            disableInput(player1);
    }

    // for al::isPad...: alone, player 1 has the main controller, whichever that is
    int mario64Port(int player) {
        if (player == 0)
            return sLeave[0] > 0 ? mario64::cNoPad : sSeparate ? smoGetPlayerPort(0) : -1;
        return sP2Port < 0 || sLeave[1] > 0 ? mario64::cNoPad : sP2Port;
    }

    void endLiveHack(int player) {
        sLiveHacks[player] = nullptr;
        PlayerContext context(player);
        void* actor = playerOf(player);
        (*reinterpret_cast<void (***)(void*)>(actor))[off::cVtEndDemoPuppetable / 8](actor);
    }
}
HkTrampoline movementHook = [](TrampolineStatic(), void* player) -> void {
    for (int i = 0; i < 2; i++)
        if (sLiveHacks[i] && player == playerOf(i) && !isCapturing(player))    // it got lost meanwhile
            endLiveHack(i);
    if (!isP2(player)) {
        PlayerContext context(0);
        updateMenu(player);
        if (player != sP1.actor) {                          // a scene without a player 2
            mario64::beforeMove(0, player, -1, menu::hasPad(0));
            orig(player);
            mario64::afterMove(0);
            mario64::draw();
        } else if (sBubbles[0].on && updateBubble(0)) {
            disableInput(player);
        } else if (!isStoppedByDemo(0) && updateHolding(0)) {
            disableInput(player);
        } else if (!isStoppedByDemo(0)) {
            isHeld(0) || isMoonPoseStill(0) || sLeave[0] > 0 || isTalking(0) ? disableInput(player) : tryPickUp(0);
            pushMario64(0);
            mario64::beforeMove(0, player, mario64Port(0), menu::hasPad(0) || isTalking(0));
            orig(player);
            mario64::afterMove(0);
            updateCarry(0);
            updateTeleport(0);
            updateSpawn(0);
            updateReturn(player);
        } else {
            mario64::wait(0);
        }
        sStageFrames = 0;
        if (sP2.actor && player == sP1.actor) {
            updateP1();
            updateP2();
            updateCookatiel();
            updateFestival();
            updateDuet();
        }
        return;
    }
    if (sP2InPlay && sBubbles[1].on) {
        PlayerContext context(1);
        if (updateBubble(1)) {
            mario64::draw();
            return;
        }
    }
    if (!sP2InPlay || isStoppedByDemo(1)) {
        if (sP2InPlay && !duet::isOn(duet::Players))
            mario64::wait(1);
        mario64::draw();
        return;
    }
    PlayerContext context(1);
    if (updateHolding(1)) {
        mario64::draw();
        return;
    }
    if (sP2Port < 0 || sLeave[1] > 0 || isHeld(1) || isMoonPoseStill(1) || menu::hasPad(1) || isTalking(1))    // no second controller, or on his way out...
        disableInput(player);
    else
        tryPickUp(1);
    pushMario64(1);
    mario64::beforeMove(1, player, mario64Port(1), menu::hasPad(1) || isTalking(1));
    orig(player);
    mario64::afterMove(1);
    updateCarry(1);
    updateTeleport(1);
    updateSpawn(1);
    mario64::draw();                                        // last: whoever is carried is in his place now
};
HkTrampoline judgeHook = [](TrampolineStatic(), void* judge) -> bool {
    for (int i = 0; i < 2 && sP2InPlay; i++) {
        bool isAir = isMoonPoseAir(i);
        if (!isHandless(i) && !isAir)
            continue;
        for (size at : off::cJudgeHangs)
            if (judge == field<void*>(playerOf(i), at))
                return false;
        for (size at : off::cJudgeLifts)
            if (isAir && judge == field<void*>(playerOf(i), at))
                return false;
    }
    return orig(judge);
};
// a thrown player flies: his own control of himself in the air comes before this
HkTrampoline updateColliderHook = [](TrampolineStatic(), void* player) -> void {
    if (sP2.actor && (player == sP1.actor || isP2(player)) && sThrows[isP2(player)].frames > 0)
        smoSetVelocity(player, sThrows[isP2(player)].velocity);
    else if (sP2.actor && (player == sP1.actor || isP2(player)) && isMoonPoseAir(isP2(player)))
        smoSetVelocityZero(player);                         // he hangs in the air with a moon
    float push[3];
    if (sP2.actor && (player == sP1.actor || isP2(player)) && !mario64::isOut(isP2(player)) && calcPush(isP2(player), push))
        smoReceiveForce(field<void*>(player, off::cPushReceiver), push);
    orig(player);
};
HkTrampoline startAnimHook = [](TrampolineStatic(), void* animator, const SmoSafeString* name) -> void {
    for (int i = 0; i < 2 && sP2.actor; i++) {
        if (!sSlides[i].on || animator != field<void*>(playerOf(i), off::cAnimator))
            continue;
        SmoSafeString slide = safeString(cHeldAnim);
        if (name->str)
            snprintf(sSlides[i].wanted, sizeof(sSlides[i].wanted), "%s", name->str);
        if (!smoIsAnim(animator, &slide))
            orig(animator, &slide);
        return;
    }
    for (int i = 0; i < 2 && sP2.actor && name->str; i++) {
        MoonPose& pose = sMoonPoses[i];
        if (pose.frames > 0 && animator == field<void*>(playerOf(i), off::cAnimator) && strcmp(name->str, pose.anim)
            && !isDemo()) {
            snprintf(pose.wanted, sizeof(pose.wanted), "%s", name->str);
            return;
        }
    }
    orig(animator, name);
};
HkTrampoline attackSensorHook = [](TrampolineStatic(), void* player, void* self, void* other) -> void {
    if (isP2(player) && !sP2InPlay)
        return;
    PlayerContext context(isP2(player));
    if (sP1.actor && (player == sP1.actor || isP2(player)) && tryPunchUpObject(isP2(player), other))
        return;
    if (!mario64::attackSensor(isP2(player), self, other))
        orig(player, self, other);
};
HkTrampoline receiveMsgHook = [](TrampolineStatic(), void* player, const void* msg, void* other, void* self) -> bool {
    if (isP2(player) && !sP2InPlay)
        return false;
    PlayerContext context(isP2(player));
    if (spawn::isHarmless(isP2(player), other) && !smoIsMsgInitHack(msg))      // (that one says: you have captured me)
        return false;
    bool answer;
    if (sP2InPlay && (player == sP1.actor || isP2(player)) && receiveCarryMsg(isP2(player), msg, other, &answer))
        return answer;
    bool result = orig(player, msg, other, self);
    return mario64::receiveMsg(isP2(player), msg) || result;
};
HkTrampoline releaseCarryHook = [](TrampolineStatic(), void* keeper) -> void {
    for (int i = 0; i < 2 && sP1.actor && !sIsDropping; i++) {
        void* player = playerOf(i);
        if (sHasObject[i] && mario64::isOut(i) && keeper == field<void*>(player, off::cCarryKeeper)
            && !smoIsInCarryBan(field<void*>(player, off::cAreaChecker), smoGetTrans(player)))
            return;
    }
    orig(keeper);
};
// The game puts whatever is held into player 1's hands. The sensor is that of who holds it.
HkTrampoline holdMtxHook = [](TrampolineStatic(), float* mtx, const void* sensor) -> void {
    void* host = sP1.actor && sensor ? field<void*>(const_cast<void*>(sensor), off::cSensorHost) : nullptr;
    if (!host || (host != sP1.actor && !isP2(host)))
        return orig(mtx, sensor);
    int player = isP2(host);
    if (sHasObject[player] && mario64::isOut(player))
        return mario64::handsMtx(player, field<bool>(field<void*>(host, off::cCarryKeeper), off::cCarryIsUp), mtx);
    PlayerContext context(player);
    orig(mtx, sensor);
};
// These two run from executor lists with room for one function: player 1's. Player 2's follow them.
HkTrampoline shadowLengthHook = [](TrampolineStatic(), void* player) -> void {
    if (isP2(player))
        return;
    orig(player);
    if (sP2InPlay) {
        PlayerContext context(1);
        orig(sP2.actor);
    }
};
HkTrampoline afterCapTargetHook = [](TrampolineStatic(), void* player) -> void {
    if (isP2(player))
        return;
    orig(player);
    if (sP2InPlay) {
        PlayerContext context(1);
        orig(sP2.actor);
    }
};
HkTrampoline capMovementHook = [](TrampolineStatic(), void* hackCap) -> void {
    if ((isP2Cap(hackCap) && !sP2InPlay) || (sP2InPlay && isStoppedByDemo(isP2Cap(hackCap))))
        return;
    PlayerContext context(isP2Cap(hackCap));
    orig(hackCap);
};
HkTrampoline capAttackSensorHook = [](TrampolineStatic(), void* hackCap, void* self, void* other) -> void {
    if (isP2Cap(hackCap) && !sP2InPlay)
        return;
    PlayerContext context(isP2Cap(hackCap));
    orig(hackCap, self, other);
};
HkTrampoline capReceiveMsgHook = [](TrampolineStatic(), void* hackCap, const void* msg, void* other, void* self) -> bool {
    if (isP2Cap(hackCap) && !sP2InPlay)
        return false;
    PlayerContext context(isP2Cap(hackCap));
    return orig(hackCap, msg, other, self);
};

// what player 2 has captured runs as player 2
// What his cap has locked on to does too: some captures start their camera before the capture itself.
// Bowser's hat follows "the player", and looks at their buttons, floor and life: the one who wears it (-1: nobody does)
static int hatWearer(const void* actor) {
    if (!sP2InPlay || !actor || *static_cast<void* const*>(actor) != nerve(off::cVtKoopaCapPlayer))
        return -1;
    void* user = field<void*>(const_cast<void*>(actor), off::cKoopaCapUser);
    return user ? user == field<void*>(sP2.actor, off::cEquipmentUser) : -1;
}
HkTrampoline actorMovementHook = [](TrampolineStatic(), void* actor) -> void {
    bool isP2s = (sP2InPlay && (actor == p2Capture() || isLockedOn(1, actor) || riderOf(actor) == 2 || holderOf(actor) == 2)) || (sP2.actor && actor && (actor == sFlowerWatcher || isP2Flower(actor)));
    const int wearer = hatWearer(actor);
    PlayerContext context(wearer >= 0 ? wearer : isP2s ? 1 : sContext);
    const void* before = sMoving;
    sMoving = actor;
    orig(actor);
    sMoving = before;
};

// the scooter does more after that, such as turning the camera
HkTrampoline motorcycleMovementHook = [](TrampolineStatic(), void* actor) -> void {
    PlayerContext context(riderOf(actor) == 2 ? 1 : sContext);
    orig(actor);
};

// ---- the tanks that come back ----
// Some places have several tanks, and an object that leaves only the one nearest to the player alive while the player has
// none. It knew about player 1 only, and took player 2's away under them. Now each player without a tank gets the nearest,
// and only tanks that nobody needs go.
namespace {
    constexpr int cMaxTanks = 16;
    struct UnwantedTanks {
        void* tanks[cMaxTanks];
        int num;
        bool has(const void* tank) const {
            for (int i = 0; i < num; i++)
                if (tanks[i] == tank)
                    return true;
            return false;
        }
    };
    UnwantedTanks* sUnwantedTanks;          // while the object decides: what it wants gone
    bool isInUse(const void* actor) {
        bool isCaptured;
        return ownerOf(actor, &isCaptured) || isLockedOn(0, actor) || isLockedOn(1, actor);
    }
}
HkTrampoline tankKillHook = [](TrampolineStatic(), void* tank) -> void {
    if (!sUnwantedTanks)
        return orig(tank);
    if (sUnwantedTanks->num < cMaxTanks)
        sUnwantedTanks->tanks[sUnwantedTanks->num++] = tank;
};
HkTrampoline tankReviveHook = [](TrampolineStatic(), void* ctrl) -> void {
    if (!sP2InPlay)
        return orig(ctrl);
    UnwantedTanks unwanted[2] = {};
    int num = 0;                                            // players without a tank
    for (int i = 0; i < 2; i++) {
        PlayerContext context(i);
        if (smoIsPlayerHackTank(ctrl))
            continue;
        sUnwantedTanks = &unwanted[num++];
        orig(ctrl);
        sUnwantedTanks = nullptr;
    }
    for (int i = 0; i < unwanted[0].num; i++) {
        void* tank = unwanted[0].tanks[i];
        if (!isInUse(tank) && (num < 2 || unwanted[1].has(tank)))
            reinterpret_cast<void (*)(void*)>((*static_cast<void***>(tank))[0x28 / 8])(tank);
    }
};

// ---- Bowser's hat ----
// It belongs to whoever picks it up. The other one can't be pulled into its punches.
HkTrampoline hatMsgHook = [](TrampolineStatic(), void* hat, const void* msg, void* other, void* self) -> bool {
    const int wearer = hatWearer(hat);
    bool isCaptured = false;
    const int owner = sP2InPlay && other ? ownerOf(field<void*>(other, off::cSensorHost), &isCaptured) : 0;
    if (wearer >= 0 && owner && owner - 1 != wearer && (smoIsMsgBindStart(msg) || smoIsMsgBindInit(msg)))
        return false;
    PlayerContext context(wearer >= 0 ? wearer : owner ? owner - 1 : sContext);
    return orig(hat, msg, other, self);
};
HkTrampoline hatAttackHook = [](TrampolineStatic(), void* hat, void* self, void* other) -> void {
    const int wearer = hatWearer(hat);
    PlayerContext context(wearer >= 0 ? wearer : sContext);
    orig(hat, self, other);
};
// the hat's animations (putting it on, the punches) take hold of "the player"; Bowser runs part of them
HkTrampoline requestBindHook = [](TrampolineStatic(), const void* actor, void* sensor) -> void {
    const int wearer = hatWearer(actor);
    PlayerContext context(wearer >= 0 ? wearer : sContext);
    orig(actor, sensor);
};

// ---- rocket flowers ----
// A flower follows the cap that touched it, until its owner catches it and wears it. Whose it is is up to the first of these.
HkTrampoline createFlowerWatcherHook = [](TrampolineStatic(), const void* flower, const void* info) -> void {
    orig(flower, info);
    if (sFlowerWatcher)
        return;
    sFlowerWatcher = operator new(off::cFlowerWatcherSize);
    memset(sFlowerWatcher, 0, off::cFlowerWatcherSize);
    smoFlowerWatcherCtor(sFlowerWatcher, info);
};
HkTrampoline flowerMsgHook = [](TrampolineStatic(), void* flower, const void* msg, void* other, void* self) -> bool {
    bool isCaptured, wasP2s = isP2Flower(flower);
    int owner = sP2.actor && other ? ownerOf(field<void*>(other, off::cSensorHost), &isCaptured) : 0;
    bool isTouched = owner && smoIsMsgCapItemGet(msg);
    if (!isTouched && owner && smoIsMsgPutOnEquipment(msg) && (owner == 2) != wasP2s)
        return false;                                       // it follows the other one's cap
    if (isTouched)
        setP2Flower(flower, owner == 2);
    PlayerContext context(sP2.actor ? isP2Flower(flower) : sContext);
    bool result = orig(flower, msg, other, self);
    if (isTouched && !result)
        setP2Flower(flower, wasP2s);
    return result;
};
HkTrampoline flowerEquipHook = [](TrampolineStatic(), void* flower, void* sensor) -> bool {
    if (!sFlowerWatcher || !isP2Flower(flower))
        return orig(flower, sensor);
    log("2p: player 2 puts on a rocket flower\n");
    return smoFlowerEquip(sFlowerWatcher, flower, sensor);
};
HkTrampoline flowerWatcherMsgHook = [](TrampolineStatic(), void* watcher, const void* msg, void* other, void* self) -> bool {
    bool isP2s = sP2.actor && watcher == sFlowerWatcher;
    if (smoIsMsgFlowerExtension(msg) && other && isP2Flower(field<void*>(other, off::cSensorHost)) != isP2s)
        return false;
    PlayerContext context(isP2s ? 1 : sContext);
    return orig(watcher, msg, other, self);
};
HkTrampoline setEquipCurveHook = [](TrampolineStatic(), void* actor, const void* curve) -> void {
    if (sContext == 1)
        sP2FlowerCurve = curve;
    else
        orig(actor, curve);
};
HkTrampoline resetEquipCurveHook = [](TrampolineStatic(), void* actor) -> void {
    if (sContext == 1)
        sP2FlowerCurve = nullptr;
    else
        orig(actor);
};

// Cappy's eyes open on the cap when its owner stands still for long: only on the caps that have them
static bool hasCapEyes() {
    return gCharacters[wardrobe::playing[sContext]].hasCapEyes;
}
HkTrampoline capEyesHook = [](TrampolineStatic(), void* eyes) -> void {
    if (hasCapEyes())
        orig(eyes);
};
HkTrampoline capEyesFastHook = [](TrampolineStatic(), void* eyes) -> void {
    if (hasCapEyes())
        orig(eyes);
};

// The cap on what is captured is an actor of its own, for which the game always takes Mario's red one. It gets the model of the
// cap that its player throws, which is loaded already. Everything else it is made of (how it is drawn, its shadow, the eyes)
// is described only in the red cap's archive: the actor keeps that one.
static void* sCreatingHackCap;                              // the thrown one, while it and its parts are made
static void* thrownCapResource() {
    void* keeper = sCreatingHackCap ? field<void*>(sCreatingHackCap, off::cModelKeeper) : nullptr;
    return keeper ? field<void*>(keeper, off::cKeeperResource) : nullptr;
}
HkTrampoline hackCapInitHook = [](TrampolineStatic(), void* hackCap, const void* info) -> void {
    sCreatingHackCap = hackCap;
    orig(hackCap, info);
    sCreatingHackCap = nullptr;
};
HkTrampoline modelKeeperHook = [](TrampolineStatic(), void* actor, const void* info, void* resource, int blendMax) -> void {
    void* thrown = actor == sCreatingHackCap ? nullptr : thrownCapResource();
    SmoSafeString path = { smoSafeStringVtable(), "ObjectData/MarioCap" };
    bool isRedCap = thrown && field<void*>(resource, off::cActorResourceModel) == smoFindResource(&path);
    orig(actor, info, isRedCap ? thrown : resource, blendMax);
    if (isRedCap)
        field<void*>(field<void*>(actor, off::cModelKeeper), off::cKeeperResource) = resource;
};
// its eyes sit where they do on the thrown cap
HkTrampoline partsFixHook = [](TrampolineStatic(), void* parts, void* host, const void* info, const char* model, const char* suffix, const char* fixSuffix) -> void {
    void* thrown = thrownCapResource();
    if (!thrown || !fixSuffix || strcmp(fixSuffix, "Eye"))
        return orig(parts, host, info, model, suffix, fixSuffix);
    void*& resource = field<void*>(field<void*>(host, off::cModelKeeper), off::cKeeperResource);
    void* own = resource;
    resource = thrown;
    orig(parts, host, info, model, suffix, "HackCap");
    resource = own;
};

// ---- captures ----
// Every sensor message goes through here. What a player has captured hears it as that player. The two leave each other's
// captures alone: no stealing, and no damage between a captured enemy and the other Mario, who is still its enemy.
HkTrampoline sendMsgHook = [](TrampolineStatic(), const void* msg, void* from, void* to) -> bool {
    if (!to)
        return false;                                       // (a cap that lost what it locked on to)
    if (!sP2InPlay)
        return orig(msg, from, to);
    bool fromCaptured = false, toCaptured = false;
    int fromOwner = from ? ownerOf(field<void*>(from, off::cSensorHost), &fromCaptured) : 0;
    int toOwner = ownerOf(field<void*>(to, off::cSensorHost), &toCaptured);
    if (fromOwner && toOwner && fromOwner != toOwner && (fromCaptured || toCaptured))
        return false;
    PlayerContext context(toOwner ? toOwner - 1 : sContext);
    bool result = orig(msg, from, to);
    if (result && fromOwner && !toOwner)
        noteTouch(field<void*>(to, off::cSensorHost), fromOwner - 1);
    return result;
};
// coins and hearts heal Mario 64, as in his own game: a wedge for a coin, four for a heart
HkTrampoline addCoinHook = [](TrampolineStatic(), void* writer, int count) -> void {
    if (count > 0)
        mario64::heal(sP2InPlay ? whoTouched(sMoving) : 0, 4 * count);
    orig(writer, count);
};
HkTrampoline recoveryHook = [](TrampolineStatic(), const void* actor) -> void {
    int player = sP2InPlay ? (isP2(actor) ? 1 : whoTouched(actor)) : 0;
    PlayerContext context(player);
    mario64::heal(player, 16);
    orig(actor);
};
// an upper pipe asks whether "the player" crouches, to end his capture: the one who stands on it
HkTrampoline pipeHook = [](TrampolineStatic(), void* pipe, void* self, void* other) -> void {
    bool isCaptured = false;
    int owner = sP2InPlay && other ? ownerOf(field<void*>(other, off::cSensorHost), &isCaptured) : 0;
    PlayerContext context(owner ? owner - 1 : sContext);
    orig(pipe, self, other);
};
HkTrampoline keeperAttackHook = [](TrampolineStatic(), void* keeper) -> void {
    bool captured = false;
    int owner = sP2InPlay && field<s32>(keeper, off::cSensorNum) > 0
        ? ownerOf(field<void*>(field<void**>(keeper, off::cSensorArray)[0], off::cSensorHost), &captured)
        : 0;
    PlayerContext context(captured ? owner - 1 : sContext);
    orig(keeper);
};
HkTrampoline startHackHook = [](TrampolineStatic(), void* hackCap, void* sensor) -> bool {
    if (!sP2InPlay)
        return orig(hackCap, sensor);
    if (sBubbles[isP2Cap(hackCap)].on || sLeave[isP2Cap(hackCap)] > 0)
        return false;
    if (isDemo())
        return false;
    // (sensor is the player's; the cap knows its target)
    void* target = field<void*>(hackCap, off::cCapTarget);
    bool isCopy = target && sStartHacks[1].actor && field<void*>(target, off::cSensorHost) == sStartHacks[1].actor;
    if (isCopy && !isP2Cap(hackCap)) {
        smoCapRequestReturn(hackCap, nullptr);              // player 2's
        return false;
    }
    if (isP2Cap(hackCap)) {
        void* info = field<void*>(hackCap, off::cCapTargetInfo);
        const char* name = info ? field<const char*>(info, off::cTargetHackName) : nullptr;
        const bool isSpawned = target && spawn::isOurs(field<void*>(target, off::cSensorHost));
        for (const char* p1Only : cP1OnlyCaptures)
            if (name && !isCopy && !isSpawned && strcmp(name, p1Only) == 0) {
                smoCapRequestReturn(hackCap, nullptr);
                return false;
            }
        bool started = orig(hackCap, sensor);
        if (started)
            log("2p: player 2 captures %s\n", name ? name : "?");
        return started;
    }
    return orig(hackCap, sensor);
};
// a capture already cleared: there is nobody left to tell
HkTrampoline endHackHook = [](TrampolineStatic(), void* keeper, const void* param) -> bool {
    if (!field<void*>(keeper, off::cHackPlayerSensor))
        return true;
    return orig(keeper, param);
};
// nor is there when he lost it during its cutscene; that still has to end
HkTrampoline endHackStartDemoHook = [](TrampolineStatic(), void* keeper, void* actor) -> void {
    void*& hacked = field<void*>(keeper, off::cHackActor);
    const bool isLost = !hacked;
    if (isLost)
        hacked = actor;
    orig(keeper, actor);
    if (isLost)
        hacked = nullptr;
};
// the story's first captures (the frog, Bowser) play a long cutscene around player 1
HkTrampoline firstHackDemoHook = [](TrampolineStatic(), const void* state) -> bool {
    return sContext == 0 && !sIsLiveTalk && orig(state);
};

// ---- controllers ----
HkTrampoline portHook = [](TrampolineStatic(), const void* player) -> int {
    if (isP2(player))
        return sP2Port;
    if (sP2InPlay)
        return smoGetPlayerPort(0);
    return orig(player);
};
// a sideways Joy-Con has no ZL/ZR: crouch with SL/SR as in Odyssey's own 2-player mode
HkTrampoline singleJoyHook = [](TrampolineStatic(), const void* actor, int port) -> bool {
    return sP2InPlay ? smoIsPadTypeJoySingle(port) : orig(actor, port);
};
// Crouching and the like ask for themselves, and only in Odyssey's 2-player mode: on a sideways Joy-Con SR does it, and SL held
// makes the stick turn the camera, as the game has it for one player.
HkTrampoline triggerSubActionHook = [](TrampolineStatic(), const void* actor, int port) -> bool {
    if (sP2InPlay && smoIsPadTypeJoySingle(port))
        return smoIsPadTriggerR(port);
    return orig(actor, port);
};
HkTrampoline holdSubActionHook = [](TrampolineStatic(), const void* actor, int port) -> bool {
    if (sP2InPlay && smoIsPadTypeJoySingle(port))
        return smoIsPadHoldR(port);
    return orig(actor, port);
};
HkTrampoline releaseSubActionHook = [](TrampolineStatic(), const void* actor, int port) -> bool {
    if (sP2InPlay && smoIsPadTypeJoySingle(port))
        return smoIsPadReleaseR(port);
    return orig(actor, port);
};
HkTrampoline moveStickHook = [](TrampolineStatic(), const void* actor, int port, int option) -> StickValue {
    if (sP2InPlay && smoIsPadTypeJoySingle(port) && smoIsPadHoldL(port))
        return {};
    return orig(actor, port, option);
};
HkTrampoline cameraMoveHook = [](TrampolineStatic(), const void* actor, int port, int option, bool isStickPress) -> StickValue {
    if (sP2InPlay && smoIsPadTypeJoySingle(port)) {
        if (!smoIsPadHoldL(port))
            return {};
        const float* stick = smoGetLeftStick(port);
        return { stick[0], stick[1] };
    }
    return orig(actor, port, option, isStickPress);
};
// In a bubble his input is off, the camera's stick with it: that one still turns his camera.
HkTrampoline cameraStickHook = [](TrampolineStatic(), const void* input) -> StickValue {
    const void* actor = field<void*>(const_cast<void*>(input), 0);
    int player = !actor ? -1 : actor == sP1.actor ? 0 : isP2(actor) ? 1 : -1;
    StickValue stick;
    if (player < 0 || !sBubbles[player].on || sBubbles[player].isSuspended) {
        stick = orig(input);
    } else {
        bool& isDisabled = field<bool>(const_cast<void*>(input), off::cInputDisabled);
        bool was = isDisabled;
        isDisabled = false;
        stick = orig(input);
        isDisabled = was;
    }
    // one camera for both: player 2's stick turns it too
    if (player == 0 && gSettings.camera == cCameraShared && sP2InPlay && sP2Port >= 0 && !menu::hasPad(1)
        && stick.x * stick.x + stick.y * stick.y < 0.03f * 0.03f) {
        StickValue other = smoGetCameraMoveInput(sP2.actor, sP2Port, 0, false);
        if (other.x * other.x + other.y * other.y >= 0.03f * 0.03f)
            stick = other;
    }
    return stick;
};
// a camera that follows a rail, started without one (it crashed the game)
namespace {
    bool hasRail(const void* poser) {
        void* keeper = field<void*>(const_cast<void*>(poser), off::cPoserRailKeeper);
        return keeper && reinterpret_cast<void* (*)(void*)>((*static_cast<void***>(keeper))[0])(keeper);
    }
}
HkTrampoline railCameraStartHook = [](TrampolineStatic(), void* poser, const void* info) -> void {
    if (hasRail(poser))
        return orig(poser, info);
    log("2p: rail camera %p has no rail, left as it is\n", poser);
};
HkTrampoline railCameraUpdateHook = [](TrampolineStatic(), void* poser) -> void {
    if (hasRail(poser))
        orig(poser);
};
// a heart heals whoever touched it
HkTrampoline heartMsgHook = [](TrampolineStatic(), void* heart, const void* msg, void* other, void* self) -> bool {
    bool isCaptured;
    int owner = sP2.actor && other ? ownerOf(field<void*>(other, off::cSensorHost), &isCaptured) : 0;
    PlayerContext context(owner ? owner - 1 : sContext);
    return orig(heart, msg, other, self);
};

HkTrampoline cameraResetHook = [](TrampolineStatic(), const void* actor, int port) -> bool {
    return isTeleportPad(port) ? smoIsPadTriggerL(port) : orig(actor, port);
};
HkTrampoline cameraResetHoldHook = [](TrampolineStatic(), const void* actor, int port, int option) -> bool {
    return isTeleportPad(port) ? smoIsPadHoldL(port) : orig(actor, port, option);
};
HkTrampoline simpleCameraResetHook = [](TrampolineStatic(), const void* input) -> bool {
    int port = field<const s32>(const_cast<void*>(input), 0x08);
    return isTeleportPad(port) ? smoIsPadTriggerL(port) : orig(input);
};

// ---- deaths: a bubble (see updateBubble), not an Odyssey death, as long as the other player lives ----
HkTrampoline judgeDeadHook = [](TrampolineStatic(), const void* judge) -> bool {
    bool dead = orig(judge);
    if (sContext == 0) {
        if (dead && sP2.actor && !sIsGameOver && (sBubbles[0].on || sLeave[0] > 0 || canFloat(0)))
            return false;                                   // updateP1 sees it
        if (dead && sP1.actor)
            noteDeath();
        return dead;
    }
    sKillRequest |= dead;
    return false;
};
HkTrampoline deathAreaHook = [](TrampolineStatic(), void* player) -> bool {
    if (!isP2(player)) {
        if (player != sP1.actor || !sP2.actor)
            return orig(player);
        if (sLeave[0] > 0)
            return false;
        if (!canFloat(0) || smoIsRecoveryValid(recoveryOf(0))) {    // Assist Mode brings him back by itself
            bool result = orig(player);
            noteDeath();
            return result;
        }
        if (!sKillP1 && smoIsInDeathArea(player) && (!isCapturing(player) || smoSendMarioDeathArea(field<void*>(player, off::cHackKeeper))))
            sKillP1 = true;
        return false;
    }
    float trans[3] = {}, normal[3] = {};
    const void* area = nullptr;
    if (smoIsInDeathArea(player)
        || smoIsInForceRecovery(field<void*>(player, off::cAreaChecker), trans, normal, &area, smoGetTrans(player)))
        sKillRequest = true;
    return false;
};

// ---- cutscenes: player 1's, except the short one when player 2 captures something ----
namespace {
    bool sP2HackDemo;                       // player 2's capture asks for a demo

    // The director tells every registered player about the demo, so only the one it is for is registered meanwhile.
    class DemoPlayer {
        PlayerContext mContext;

    public:
        explicit DemoPlayer(int player) : mContext(player) {
            if (sP2.actor)
                sHolder->num = 1;
        }
        ~DemoPlayer() {
            if (sP2.actor)
                sHolder->num = sP2InPlay ? 2 : 1;
        }
    };
}
HkTrampoline startDemoHook = [](TrampolineStatic(), void* director, const char* name, int type) -> bool {
    int player = sP2InPlay && (sP2HackDemo || sTalkRequest == 1) ? 1 : 0;
    DemoPlayer demoPlayer(player);
    bool started = orig(director, name, type);
    if (started) {
        sDemoPlayer = player;
        sIsP2Talk = sTalkRequest == 1 || (!player && sP2InPlay && sP2TalkFrame && sFrame - sP2TalkFrame < 120);
        sP2TalkFrame = 0;
        sIsDuetDemo = !player && !sIsP2Talk && ((type >= 3 && type <= 6) || type == 9) && !strstr(name, "会話");
        log("2p: demo %s (type %d) for player %d\n", name, type, player + 1);
    }
    return started;
};
HkTrampoline hackDemoHook = [](TrampolineStatic(), void* hackActor) -> bool {
    bool p2 = hackActor == p2Capture();
    PlayerContext context(p2);
    // (in some rooms a radio-controlled car is player 1's, and the scene has a mode for it)
    if (sP2InPlay && sSeparate && !sIsFirstHack && !isDemo() && isPlaying() && (p2 || !smoIsHackRadicon(sP1.actor))) {
        log("2p: player %d slips into %p, the others go on\n", p2 + 1, hackActor);
        sLiveHacks[p2] = hackActor;
        void* actor = playerOf(p2);
        (*reinterpret_cast<void (***)(void*)>(actor))[off::cVtStartDemoPuppetable / 8](actor);
        return true;
    }
    sP2HackDemo = p2;
    bool started = orig(hackActor);
    sP2HackDemo = false;
    sHackDemoOn |= started;
    return started;
};
HkTrampoline firstHackHook = [](TrampolineStatic(), void* keeper, void* actor) -> int {
    sIsFirstHack = true;
    int result = orig(keeper, actor);
    sIsFirstHack = false;
    return result;
};
HkTrampoline isHackStartingHook = [](TrampolineStatic(), const void* keeper) -> bool {
    for (int i = 0; i < 2; i++)
        if (sLiveHacks[i] && keeper == field<void*>(playerOf(i), off::cHackKeeper))
            return field<bool>(const_cast<void*>(keeper), off::cHackDemoActive);
    return orig(keeper);
};
// who is in a cutscene, if there is one; without one they would stay on the list for the next
HkTrampoline addDemoActorHook = [](TrampolineStatic(), void* director, void* actor) -> void {
    if (!sP2InPlay || field<void*>(director, off::cDemoName))
        orig(director, actor);
};
HkTrampoline addDemoActorsHook = [](TrampolineStatic(), void* director, void* actor) -> void {
    if (!sP2InPlay || field<void*>(director, off::cDemoName))
        orig(director, actor);
};
// Whoever asks is told about the cutscenes he is in. For a player it also means that nothing hurts him.
HkTrampoline isDemoHook = [](TrampolineStatic(), const void* actor) -> bool {
    for (int i = 0; i < 2; i++)
        if (sLiveHacks[i] && actor == playerOf(i))
            return true;
    return sIsLiveTalk ? actor == sTalkActor || actor == playerOf(sTalker) : orig(actor);
};
HkTrampoline isSceneDemoHook = [](TrampolineStatic(), const void* scene) -> bool { return !sIsLiveTalk && orig(scene); };

// ---- talks ----
namespace {
    template <typename F> bool startTalk(const void* actor, F run) {
        if (!sP2InPlay)
            return run();
        const int talker = sP2TalkFrame && sFrame - sP2TalkFrame < 120;
        const bool canBeLive = sSeparate && isPlaying();
        sTalkRequest = talker;
        bool started;
        {
            PlayerContext context(talker);
            started = run();
        }
        sTalkRequest = -1;
        if (started) {
            sTalker = talker;
            sTalkActor = actor;
            sIsLiveTalk = canBeLive;
            if (sFlowActor == actor)
                setContext(talker);                         // for the rest of this step: it may start a camera
            log("2p: player %d talks to %p%s\n", talker + 1, actor, canBeLive ? ", the others go on" : "");
        }
        return started;
    }
    // what only the scene's own talk mode can show: moons, lists, the world map
    bool needsTalkMode(void* scene) {
        void* state = field<void*>(scene, off::cSceneTalkState);
        const void* requests = field<void*>(state, off::cTalkRequests);
        if (smoIsTalkShine(requests) || smoIsTalkAchievement(requests) || smoIsTalkBgmList(requests) || smoIsTalkShineList(requests))
            return true;
        if (void* ranking = field<void*>(state, off::cTalkRanking))
            for (int i = 0; i < field<s32>(ranking, off::cRankingNum); i++)
                if (smoIsRankingWanted(field<void**>(ranking, off::cRankingNpcs)[i]))
                    return true;
        void* map = field<void*>(state, off::cTalkWorldMap);
        void* rocket = map ? field<void*>(map, off::cWorldMapRocket) : nullptr;
        return (rocket && smoIsRocketWorldMap(rocket)) || smoIsHtmlWanted(static_cast<u8*>(scene) + 0x20);
    }
    bool isTalkWindow(const void* layout) {
        void* windows = sNpcDirector ? field<void*>(sNpcDirector, off::cNpcTalkWindows) : nullptr;
        return windows && (layout == field<void*>(windows, 0x08) || layout == field<void*>(windows, 0x10));
    }
    class TalkPort {
    public:
        TalkPort() {
            if (sIsLiveTalk && sStageFrames <= 5) {     // (else the game is paused: that is another window)
                int port = portOf(sTalker);
                sTalkPort = port >= 0 ? port : smoGetPlayerPort(0);
            }
        }
        ~TalkPort() { sTalkPort = -1; }
    };
}
HkTrampoline talkHook = [](TrampolineStatic(), void* ctrl, void* actor) -> bool { return startTalk(actor, [&] { return orig(ctrl, actor); }); };
HkTrampoline talkNpcOnlyHook = [](TrampolineStatic(), void* ctrl, void* actor) -> bool { return startTalk(actor, [&] { return orig(ctrl, actor); }); };
HkTrampoline talkHackHook = [](TrampolineStatic(), void* ctrl, void* actor) -> bool { return startTalk(actor, [&] { return orig(ctrl, actor); }); };
HkTrampoline talkCoinHook = [](TrampolineStatic(), void* ctrl, void* actor) -> bool { return startTalk(actor, [&] { return orig(ctrl, actor); }); };
HkTrampoline changeDemoHook = [](TrampolineStatic(), void* scene) -> bool {
    sPlayFrame = sFrame;
    if (sIsLiveTalk) {
        if (!needsTalkMode(scene))
            return false;
        log("2p: the talk needs the whole game\n");
        sIsLiveTalk = false;
    }
    return orig(scene);
};
// the character moves, looks at and films the one who talks to it
HkTrampoline eventFlowHook = [](TrampolineStatic(), void* executor) -> bool {
    if (!sP2InPlay)
        return orig(executor);
    const void* actor = field<const void*>(executor, off::cEventActor);
    PlayerContext context(sTalkActor && actor == sTalkActor ? sTalker : sContext);
    const void* outer = sFlowActor;
    sFlowActor = actor;
    bool result = orig(executor);
    sFlowActor = outer;
    return result;
};
HkTrampoline demoPlayerActionHook = [](TrampolineStatic(), const void* actor, const char* name) -> void {
    if (!sTalkActor || !sP2InPlay || actor != sTalkActor)
        return orig(actor, name);
    PlayerContext context(sTalker);
    orig(actor, name);
};
HkTrampoline playerPortHook = [](TrampolineStatic(), int player) -> int { return sTalkPort >= 0 ? sTalkPort : orig(player); };
HkTrampoline mainPortHook = [](TrampolineStatic()) -> int { return sTalkPort >= 0 ? sTalkPort : orig(); };
// the window: in his half
HkTrampoline talkWindowHook = [](TrampolineStatic(), void* layout) -> void {
    if (!isTalkWindow(layout))
        return orig(layout);
    constexpr float cHalfHeight = 360, cQuarterWidth = 320;
    float scale = 1, pos[2] = {};
    if (sIsLiveTalk && sSplit) {
        scale = sHorizontal ? 0.75f : 0.6f;
        pos[0] = sHorizontal ? 0 : sTalker ? cQuarterWidth : -cQuarterWidth;
        pos[1] = sHorizontal && !sTalker ? cHalfHeight * scale : -cHalfHeight * (1 - scale);    // its lower edge
    }
    void* use = static_cast<u8*>(layout) + off::cLayoutUse;
    smoSetLayoutTrans(use, pos);
    smoSetLayoutScale(use, scale);
    orig(layout);
};
// with his buttons
HkTrampoline talkTextHook = [](TrampolineStatic(), void* window) -> void {
    if (!isTalkWindow(window))
        return orig(window);
    TalkPort port;
    orig(window);
};
HkTrampoline talkPageHook = [](TrampolineStatic(), void* window) -> void {
    if (!isTalkWindow(window))
        return orig(window);
    TalkPort port;
    orig(window);
};
HkTrampoline talkChoiceHook = [](TrampolineStatic(), void* parts) -> void {
    TalkPort port;
    orig(parts);
};
HkTrampoline talkIconHook = [](TrampolineStatic(), void* parts) -> void {
    TalkPort port;
    orig(parts);
};
// The wires that end a kingdom's story (the first one leads out of the Cap Kingdom) are ridden through a cutscene, which
// lasts until the rider is in the next loading zone. It is for whoever rides.
HkTrampoline titleLogoDemoHook = [](TrampolineStatic(), const void* wire) -> void {
    sP2HackDemo = wire == p2Capture();
    orig(wire);
    sP2HackDemo = false;
};
HkTrampoline endingDemoHook = [](TrampolineStatic(), void* wire) -> bool {
    sP2HackDemo = wire == p2Capture();
    bool started = orig(wire);
    sP2HackDemo = false;
    return started;
};
// ---- 8-bit walls ----
// What hides an 8-bit wall goes while the player is 2D in there: areas that switch it, and know player 1 only. Now it is
// whoever is 2D in there.
namespace {
    int s2DAreaPlayer = -1;                                 // whom an area is asked about; -1: anybody
    template <typename Orig>
    bool isAnybody2D(const void* group, Orig orig) {
        if (!sP2InPlay)
            return orig(group);
        for (int i = 0; i < 2; i++) {
            if (s2DAreaPlayer == 1 - i)
                continue;
            PlayerContext context(i);
            if (orig(group))
                return true;
        }
        return false;
    }
    struct AreaTargets {                                    // al::SwitchAreaTargetInfo: positions and their numbers
        const float* players; s32 playerNum;                // those alive and not somewhere else
        const float* allPlayers; s32 allPlayerNum;
        const float* camera; s32 cameraNum;
    };
}
HkTrampoline area2DHook = [](TrampolineStatic(), const void* group) -> bool { return isAnybody2D(group, [&](const void* g) { return orig(g); }); };
HkTrampoline areaNoPipe2DHook = [](TrampolineStatic(), const void* group) -> bool { return isAnybody2D(group, [&](const void* g) { return orig(g); }); };
HkTrampoline keepOnAreaHook = [](TrampolineStatic(), void* group, const AreaTargets* targets) -> void {
    const void* vtable = field<const void*>(group, 0);
    if (!sP2InPlay || (vtable != nerve(off::cVtKeepOn2DArea) && vtable != nerve(off::cVtKeepOn2DNoPipeArea)))
        return orig(group, targets);
    // where those are who are 2D: one may be 2D somewhere else while the other one walks past the wall
    float at[2][3];
    int num = 0;
    for (int i = 0; i < 2; i++) {
        s2DAreaPlayer = i;
        if (!sBubbles[i].on && (i || targets->playerNum > 0) && field<bool (**)(const void*)>(group, 0)[1](group))
            memcpy(at[num++], smoGetTrans(playerOf(i)), sizeof(at[0]));
    }
    s2DAreaPlayer = -1;
    AreaTargets both = *targets;
    both.players = both.allPlayers = at[0];
    both.playerNum = both.allPlayerNum = num;
    orig(group, &both);
};
// those that stay on
HkTrampoline onAreaHook = [](TrampolineStatic(), void* group, const float* at, int num) -> void {
    orig(group, at, num);
    if (!sP2InPlay || sBubbles[1].on || field<const void*>(group, 0) != nerve(off::cVtOn2DArea))
        return;
    PlayerContext context(1);
    orig(group, smoGetTrans(sP2.actor), 1);
};

// ---- the Lava Bubbles' cannons ----
// They move by themselves, as player 1's: their camera and what they ask about it are those of whoever is in there
namespace {
    int launchedBy(const void* launcher) {
        const void* bubble = *reinterpret_cast<const void* const*>(static_cast<const u8*>(launcher) + off::cLauncherBubble);
        return bubble && bubble == p2Capture() ? 1 : sContext;
    }
}
HkTrampoline launcherCatchHook = [](TrampolineStatic(), void* launcher) -> void { PlayerContext context(launchedBy(launcher)); orig(launcher); };
HkTrampoline launcherReadyHook = [](TrampolineStatic(), void* launcher) -> void { PlayerContext context(launchedBy(launcher)); orig(launcher); };
HkTrampoline launcherShootHook = [](TrampolineStatic(), void* launcher) -> void { PlayerContext context(launchedBy(launcher)); orig(launcher); };

// only that cutscene asks this, for its title: are all players there? The rider is enough.
HkTrampoline allInAreaHook = [](TrampolineStatic(), const void* holder, const char* name) -> bool {
    if (!sP2InPlay)
        return orig(holder, name);
    DemoPlayer demoPlayer(sDemoPlayer);
    return orig(holder, name);
};

// ---- moons ----
// The retail game stops for its "You got a Moon!" cutscene with player 1. With two players the moon is collected where it is,
// by whoever touched it, and the game goes on. The story's moons and multi moons keep their cutscene: it moves the story on.
HkTrampoline shineMsgHook = [](TrampolineStatic(), void* shine, const void* msg, void* from, void* to) -> bool {
    if (sP2.actor && sIsGameOver)                           // its cutscene would begin while the stage starts again
        return false;
    bool isWaiting = smoIsNerve(shine, nerve(off::cNrvShineRequestDemo));
    bool result = orig(shine, msg, from, to);
    if (sP2.actor && !isWaiting && smoIsNerve(shine, nerve(off::cNrvShineRequestDemo))) {
        sMoons[sNextMoon] = { shine, sContext };
        sNextMoon = (sNextMoon + 1) % 8;
        log("2p: player %d touched a moon\n", sContext + 1);
    }
    return result;
};
HkTrampoline shineGetHook = [](TrampolineStatic(), void* shine) -> void {
    constexpr int cMaxFrames = 150;
    int type = field<s32>(shine, off::cShineType);
    if (!sP2.actor || !sSeparate || type == 2 || field<bool>(shine, off::cShineIsMain))
        return orig(shine);
    bool is2D = type == 1;
    void* model = field<void*>(shine, off::cShineEmptyModel) ? field<void*>(shine, off::cShineModel) : shine;
    if (smoIsFirstStep(shine)) {
        int collector = 0;
        for (const Moon& moon : sMoons)
            if (moon.shine == shine)
                collector = moon.collector;
        void* gameData = nullptr;
        smoMakeGameDataAccessor(&gameData, static_cast<u8*>(shine) + off::cSceneObjHolder);
        {
            PlayerContext context(collector);
            smoRecoverOxygen(shine);
            smoRecoverPlayerMax(shine);                     // both, as in the retail game: see recoverMaxHook
        }
        smoSetGotShine(gameData, field<void*>(shine, off::cShineInfo));
        smoInvalidateQuest(field<void*>(shine, off::cShineQuest));
        smoSetRequireSave(gameData);
        smoStartAction(model, is2D ? "Got" : "GetShine");
        if (is2D)
            smoStartHitReaction(model, "取得");
        if (!mario64::isOut(collector)) {                   // Mario 64's dance has a jingle of its own
            sMoonJingle = true;
            smoStartBgm(static_cast<u8*>(sScene) + off::cSceneAudioUser, is2D ? "GetShine2D" : "GetShine", -1, 0);
            sMoonJingle = false;
        }
        {
            PlayerContext context(collector);
            startMoonPose(collector, shine);
        }
        if (sLayout && smoIsLayoutWait(sLayout))
            smoStartShineCount(field<void*>(sLayout, off::cLayoutShine), false);
        sMoonTextFrames[collector] = cMoonTextFrames;
        mario64::gotMoon(collector);
        log("2p: player %d got a moon\n", collector + 1);
        return;
    }
    for (int i = 0; i < 2; i++) {                           // in the hand of who poses with it
        MoonPose& pose = sMoonPoses[i];
        if (pose.shine != shine || !isMoonPose(i))
            continue;
        if (pose.frames > 0 && !is2D) {
            const float *quat = smoGetQuat(playerOf(i)), *trans = smoGetTrans(playerOf(i));
            if (!pose.hasShine && smoIsExistAction(model, "DemoGetShine")) {
                smoResetQuatPosition(shine, quat, trans);
                smoStartAction(model, "DemoGetShine");      // as long as his
            } else {
                smoSetTrans(shine, trans);
                smoUpdatePoseQuat(shine, quat);
            }
            pose.hasShine = true;
        }
        return;
    }
    if (!smoIsActionEnd(model) && !smoIsGreaterEqualStep(shine, cMaxFrames))
        return;
    for (Moon& moon : sMoons)
        if (moon.shine == shine)
            moon = {};
    for (MoonPose& pose : sMoonPoses)
        if (pose.shine == shine)
            pose.shine = nullptr;
    smoStartHitReaction(model, "消滅");
    if (field<void*>(shine, off::cShineEmptyModel))
        field<bool>(shine, off::cShineIsEmpty) = true;
    smoSetNerve(shine, nerve(off::cNrvShineEnd));
    smoShineSwitchGet(shine);                               // what it opens, and it is gone
};

// The retail cutscene starts the jingle by itself. While Mario 64 dances, SM64's plays.
HkTrampoline directorStartBgmHook = [](TrampolineStatic(), void* director, const char* const* request, bool flag) -> void {
    if (!sMoonJingle && *request && mario64::isMoonJingle())
        for (const char* jingle : { "GetShine", "GetShine2D", "GetPowerStar" })
            if (!strcmp(*request, jingle))
                return;
    orig(director, request, flag);
};

// ---- loading zones: the game looks at player 1 only ----
HkTrampoline changeStageHook = [](TrampolineStatic(), void* gameData, void* scene) -> bool {
    if (scene == sScene && sP1.actor && menu::takeReload()) {
        reload(gameData);
        return orig(gameData, scene);
    }
    if (sP2InPlay && scene == sScene && sBubbles[0].on && !sBubbles[0].isSuspended) {
        PlayerContext context(1);                           // it flies through walls: only where player 2 is counts
        return orig(gameData, scene);
    }
    if (sP2InPlay && scene == sScene && sLeave[1] == 0 && !sBubbles[1].on && !smoIsInChangeStageArea(sP1.actor, nullptr)) {
        PlayerContext context(1);
        if (smoIsInChangeStageArea(sP2.actor, nullptr)) {
            log("2p: player 2 is in a loading zone\n");
            return orig(gameData, scene);
        }
    }
    bool isLeaving = orig(gameData, scene);
    if (isLeaving)
        sReturn.wait = 0;
    return isLeaving;
};

// ---- what heals player 1 for good, or both ----
namespace {
    int maxLife(void* data, bool hasMaxUp) {
        if (field<bool>(data, off::cIsNormalForced))
            return 3;
        return (field<bool>(data, off::cIsKidsMode) ? 6 : 3) + (hasMaxUp ? 3 : 0);
    }
}
// Mario 64's Life-Up Heart is a second power meter: Odyssey's life, which he otherwise leaves full, says whether he has it
bool hasLifeUp(int player) {
    if (!sP1.actor)
        return false;
    void* data = hitPointData();
    return (player == sContext ? field<s32>(data, off::cHitPoint) : sOtherLife.hitPoint) > maxLife(data, false);
}
bool spendLifeUp(int player) {
    if (!hasLifeUp(player))
        return false;
    PlayerContext context(player);
    void* data = hitPointData();
    field<s32>(data, off::cHitPoint) = maxLife(data, false);
    field<bool>(data, off::cHasMaxUp) = false;
    log("2p: player %d goes on without his Life-Up Heart\n", player + 1);
    return true;
}
// Player 2's Life-Up Heart is saved next to player 1's. Every save file has a PlayerHitPointData.
namespace {
    constexpr const char *cLifeKey = "PlayerHitPointData", *cMaxUpKey = "IsHaveMaxUpItem", *cP2MaxUpKey = "IsHaveMaxUpItemP2";
    struct SavedLife {
        const void* data;
        bool hasMaxUp;                      // player 2's
    } sSavedLives[16];
    bool& savedMaxUp(const void* data) {
        for (auto& life : sSavedLives)
            if (life.data == data || !life.data) {
                life.data = data;
                return life.hasMaxUp;
            }
        return sSavedLives[0].hasMaxUp;
    }
    // player 2 is in this file's world now
    void loadP2Life() {
        void* data = hitPointData();
        if (sLifeOwner == data)
            return;
        bool hasMaxUp = savedMaxUp(data);
        sOtherLife = { maxLife(data, hasMaxUp), hasMaxUp };
        sLifeOwner = data;
        log("2p: player 2's life from the save: %d\n", sOtherLife.hitPoint);
    }
}
HkTrampoline lifeReadHook = [](TrampolineStatic(), void* data, const void* save) -> void {
    orig(data, save);
    bool hasMaxUp = field<bool>(data, off::cHasMaxUp);      // from before this was saved: the same as player 1
    alignas(8) u8 iter[0x10];
    smoByamlIterCtor(iter);
    if (smoByamlGetIter(save, iter, cLifeKey))
        smoByamlGetBool(iter, &hasMaxUp, cP2MaxUpKey);
    savedMaxUp(data) = hasMaxUp;
    if (sLifeOwner == data)
        sLifeOwner = nullptr;
};
HkTrampoline lifeWriteHook = [](TrampolineStatic(), void* data, void* writer) -> void {
    bool current = field<bool>(data, off::cHasMaxUp);
    bool isOwner = sLifeOwner == data;
    if (isOwner)
        savedMaxUp(data) = sContext ? current : sOtherLife.hasMaxUp;
    smoByamlPushHash(writer, cLifeKey);
    smoByamlAddBool(writer, cMaxUpKey, isOwner && sContext ? sOtherLife.hasMaxUp : current);
    smoByamlAddBool(writer, cP2MaxUpKey, savedMaxUp(data));
    smoByamlPop(writer);
};
HkTrampoline lifeInitHook = [](TrampolineStatic(), void* data) -> void {
    orig(data);
    savedMaxUp(data) = false;
    if (!sLifeOwner || sLifeOwner == data)
        sOtherLife = { field<s32>(data, off::cHitPoint), false };
};
HkTrampoline recoverMaxHook = [](TrampolineStatic(), void* data) -> void {
    orig(data);
    if (!sLifeOwner || sLifeOwner == data)
        sOtherLife.hitPoint = maxLife(data, sOtherLife.hasMaxUp);
};
// a Life-Up Heart is for both
HkTrampoline maxUpHook = [](TrampolineStatic(), void* data) -> void {
    orig(data);
    sOtherLife = { field<s32>(data, off::cHitPoint), true };
    mario64::fill(0);
    mario64::fill(1);
};
HkTrampoline isMaxUpHook = [](TrampolineStatic(), void* accessor) -> bool {
    return orig(accessor) && mario64::isFull(0)
        && (!sP2InPlay || (sOtherLife.hitPoint >= maxLife(hitPointData(), true) && mario64::isFull(1)));
};

// the end of one player's capture cutscene must not end the other one's, or another cutscene
HkTrampoline endHackDemoHook = [](TrampolineStatic(), const void* hackActor) -> void {
    for (int i = 0; i < 2; i++)
        if (sLiveHacks[i] && sLiveHacks[i] == hackActor)
            return endLiveHack(i);
    if (sP2InPlay && (!isDemo() || sDemoPlayer != (hackActor == p2Capture() ? 1 : 0)))
        return;
    orig(hackActor);
};
HkTrampoline endDemoHook = [](TrampolineStatic(), void* director, const char* name, int type) -> void {
    DemoPlayer demoPlayer(sP2InPlay ? sDemoPlayer : 0);
    sDemoPlayer = 0;
    sHackDemoOn = sIsP2Talk = sIsDuetDemo = sIsLiveTalk = false;
    sTalkActor = nullptr;
    orig(director, name, type);
};

// ---- Odyssey's 2-player mode: the switch for this mod; the game itself plays as if it were off (Cappy stays Mario's) ----
HkTrampoline separatePlayHook = [](TrampolineStatic(), const void* sceneObjHolder) -> bool {
    sSeparate = orig(sceneObjHolder);
    return sSeparate && (!sP2.actor || sPauseMenuDepth > 0);
};
HkTrampoline pauseAppearHook = [](TrampolineStatic(), void* state) -> void {
    sPauseMenuDepth++;
    orig(state);
    sPauseMenuDepth--;
};
HkTrampoline pauseSetNormalHook = [](TrampolineStatic(), void* state) -> void {
    sPauseMenuDepth++;
    orig(state);
    sPauseMenuDepth--;
};
HkTrampoline pauseWaitHook = [](TrampolineStatic(), void* state) -> void {
    sPauseMenuDepth++;
    orig(state);
    sPauseMenuDepth--;
};
HkTrampoline separateCameraHook = [](TrampolineStatic(), void* camera) -> void {
    if (!sP2.actor)
        orig(camera);
};

// ProjectCameraInput::calcGyroPose: the game always reads the first controller's motion (first person, Sherm's aiming)
HkTrampoline gyroPoseHook = [](TrampolineStatic(), const void* input, float* side, float* up, float* front) -> bool {
    if (!sP2.actor || field<const void*>(const_cast<void*>(input), 0x08) != sP2.actor)
        return orig(input, side, up, front);
    if (sP2Port >= 0) {
        int devices = smoGetPadPoseDeviceNum(sP2Port);      // (of two Joy-Cons the right one, as the game does)
        return smoGetPadPose(side, up, front, sP2Port, devices > 1 ? devices - 1 : 0);
    }
    float* axes[3] = { side, up, front };                   // no controller: it is held still
    for (int i = 0; i < 3; i++)
        for (int k = 0; axes[i] && k < 3; k++)
            axes[i][k] = i == k;
    return false;
};

// ---- view 1: player 2's camera ----
HkTrampoline cameraEndInitHook = [](TrampolineStatic(), void* director, const void* playerHolder) -> void {
    void* kit = sScene ? field<void*>(sScene, off::cSceneKit) : nullptr;
    bool isStage = sP2.actor && kit && field<void*>(kit, off::cKitCameraDirector) == director
        && field<s32>(director, off::cCameraNum) >= 2;
    if (!isStage) {
        orig(director, playerHolder);
        return;
    }
    void* user = static_cast<u8*>(sScene) + off::cSceneCameraUser;
    sP2Target = operator new(0x30);
    smoPlayerCameraTargetCtor(sP2Target, sP2.actor);
    smoSetViewCameraTarget(user, sP2Target, 1);
    void* input = operator new(0x10);
    smoProjectCameraInputCtor(input, sP2.actor);
    smoSetViewCameraInput(user, input, 1);

    // camera areas switch his view by where he is
    void* sceneInfo = field<void*>(director, off::cCameraSceneInfo);
    void* areas = field<void*>(sceneInfo, off::cSceneInfoAreas);
    void* switchers = field<void*>(director, off::cCameraAreaSwitchers);
    if (switchers && field<s32>(switchers, 0x08) == 1 && field<s32>(switchers, 0x0c) >= 2) {
        void* switcher = operator new(0x40);
        smoAreaCameraSwitcherCtor(switcher, director, areas, 1);
        field<void**>(switchers, 0)[1] = switcher;
        field<s32>(switchers, 0x08) = 2;
    }

    // what the director keeps about the (one) target's surroundings
    sP2StopJudge = operator new(0x18);
    smoCameraStopJudgeCtor(sP2StopJudge);
    field<void*>(sP2StopJudge, 0x10) = areas;
    sP2CollideInfo = operator new(0x58);
    smoCameraCollideInfoCtor(sP2CollideInfo);
    field<void*>(sP2CollideInfo, 0x08) = field<void*>(field<void*>(sceneInfo, off::cSceneInfoCollide), 0x08);

    sP2CameraRequests = operator new(off::cRequestsSize);
    smoCameraRequestsCtor(sP2CameraRequests);

    sCameraEndInit = true;                                  // createCameraHook makes his default camera
    orig(director, playerHolder);
    sCameraEndInit = false;
    if (!sP2Ticket) {
        log("2p: no default camera, no splitscreen here\n");
        return;
    }
    void* poser = field<void*>(sP2Ticket, 0);
    reinterpret_cast<void (*)(void*)>((*static_cast<void***>(poser))[0x18 / 8])(poser); // endInit
    smoStartCameraSub(user, sP2Ticket, -1);
    field<void*>(field<void**>(director, off::cCameraUpdaters)[1], off::cUpdaterStopJudge) = sP2StopJudge;
    void** views = field<void**>(field<void*>(director, off::cCameraInfo), 0x08);
    sRealViews[0] = views[0];
    sRealViews[1] = views[1];
    sCameras = director;
    ears::create(user);
    log("2p: view 1 ready\n");
};
// endInit makes the default camera first: one more of the same kind for player 2, before player 1's takes its slot
HkTrampoline createCameraHook = [](TrampolineStatic(), void* director, const char* className, const void* placementId,
                                    const char* name, int priority, const void* mtx) -> void* {
    if (sCameraEndInit) {
        sCameraEndInit = false;
        sP2Ticket = orig(director, className, placementId, name, priority, mtx);
    }
    return orig(director, className, placementId, name, priority, mtx);
};
// For a view other than the first the game makes a simpler kind of camera for each area (it was meant for a mirror). It never
// learns what the area is linked to: the axis that a camera circles (Torkdrift's arena), the limits of its target, its rail.
// Player 2's are made like player 1's.
HkTrampoline makeAreaCamerasHook = [](TrampolineStatic(), void* switcher) -> void {
    s32& view = field<s32>(switcher, off::cSwitcherView);
    void* tickets = field<void*>(field<void*>(switcher, off::cSwitcherDirector), off::cCameraTickets);
    void* p1Switcher = field<void**>(field<void*>(field<void*>(switcher, off::cSwitcherDirector), off::cCameraAreaSwitchers), 0)[0];
    // the game does not look whether there is room for them
    bool hasRoom = p1Switcher && field<s32>(tickets, 0x08) + field<s32>(p1Switcher, off::cSwitcherAreaNum) + 32 < field<s32>(tickets, 0x0c);
    if (view != 1 || !hasRoom) {
        if (view == 1)
            log("2p: no room for player 2's camera areas\n");
        return orig(switcher);
    }
    view = 0;
    orig(switcher);
    view = 1;
};
// 8-bit walls have camera areas that only count while the player is 2D. Each player's movement switches them, for all views: whoever
// was 3D took them from the other one, whose camera came close again. Now for his own view only.
namespace {
    template <typename Orig>
    void switch2DAreas(void* director, bool isOn, Orig orig) {
        void* switchers = field<void*>(director, off::cCameraAreaSwitchers);
        if (!sP2InPlay || !sCameras || !sP2CollideInfo || switchers != field<void*>(sCameras, off::cCameraAreaSwitchers) || field<s32>(switchers, 0x08) < 2)
            return orig(director);
        field<bool>(field<void**>(switchers, 0)[sContext], off::cSwitcherIs2D) = isOn;
        field<bool>(sContext ? sP2CollideInfo : field<void*>(director, off::cCameraCollideInfo), off::cCollideInfoIs2D) = isOn;
    }
}
HkTrampoline on2DAreasHook = [](TrampolineStatic(), void* director) -> void { switch2DAreas(director, true, [&](void* d) { orig(d); }); };
HkTrampoline off2DAreasHook = [](TrampolineStatic(), void* director) -> void { switch2DAreas(director, false, [&](void* d) { orig(d); }); };
// ---- player 2's camera as "the" camera ----
namespace {
    // The game asks an al::IUseCamera for its camera director, and that for view 0. These two have player 1's and player 2's
    // view as view 0. They are copies, as actors are updated on several threads: only who is asked about gets to see them.
    struct CameraUser { void* const* vtable; };
    struct CameraInfo { s32 num; void** views; };

    alignas(16) u8 sDirectors[2][0xa8];
    void* sViews[2][2];                     // of each: his own view first
    void* sUpdaters[2];                     // al::CameraPoseUpdater: player 2's first
    CameraInfo sInfos[2] = { { 2, sViews[0] }, { 2, sViews[1] } };
    template <int Player>
    void* getDirector() { return sDirectors[Player]; }
    void* const cCameraVtables[2][2] = {
        { reinterpret_cast<void*>(getDirector<0>), reinterpret_cast<void*>(getDirector<0>) },
        { reinterpret_cast<void*>(getDirector<1>), reinterpret_cast<void*>(getDirector<1>) },
    };
    CameraUser sCameraUsers[2] = { { cCameraVtables[0] }, { cCameraVtables[1] } };

    // once per frame
    void updateNearCameras() {
        sViews[0][0] = sViews[1][1] = sRealViews[0];
        sViews[1][0] = sViews[0][1] = sRealViews[1];
        for (int i = 0; i < 2; i++) {
            memcpy(sDirectors[i], sCameras, sizeof(sDirectors[i]));
            field<void*>(sDirectors[i], off::cCameraInfo) = &sInfos[i];
            if (i == 1) {
                sUpdaters[0] = field<void**>(sCameras, off::cCameraUpdaters)[1];
                sUpdaters[1] = field<void**>(sCameras, off::cCameraUpdaters)[0];
                field<void**>(sDirectors[i], off::cCameraUpdaters) = sUpdaters;
            }
        }
    }
    bool isNearCameras() { return sSplit && sCameras && sViews[0][0]; }

    float cameraDistanceSq(int player, const float* pos) {
        float distance = 0;
        for (int i = 0; i < 3; i++) {
            float d = smoGetViewCameraPos(&sInfos[0], player)[i] - pos[i];
            distance += d * d;
        }
        return distance;
    }
    bool isNearerToP2Camera(const float* pos) { return isNearCameras() && cameraDistanceSq(1, pos) < cameraDistanceSq(0, pos); }

    bool isBehindCamera(int player, const float* pos) {
        const float* camera = smoGetViewCameraPos(&sInfos[0], player);
        const float* back = camera - 4;     // the third row of its view matrix
        return (pos[0] - camera[0]) * back[0] + (pos[1] - camera[1]) * back[1] + (pos[2] - camera[2]) * back[2] > 0;
    }
    // Whose camera an actor fades by: the nearer one, but not one it is behind of. The game measures depth, and what is behind
    // a camera has none: it would fade as if it touched that camera, while the other one looks at it.
    int fadeCamera(const float* pos) {
        bool isBehind[2] = { isBehindCamera(0, pos), isBehindCamera(1, pos) };
        return isBehind[0] != isBehind[1] ? isBehind[0] : isNearerToP2Camera(pos);
    }

    // while it lives, the actor's view 0 is the one of the player whose camera it fades by
    class CameraScope {
        CameraUser* mUser = nullptr;
        void* const* mVtable;
        void use(void* actor, int player) {
            mUser = &field<CameraUser>(actor, off::cCameraUser);
            mVtable = mUser->vtable;
            mUser->vtable = cCameraVtables[player];
        }

    public:
        explicit CameraScope(void* actor) {
            if (!actor || !isNearCameras())
                return;
            void* const* vtable = field<CameraUser>(actor, off::cCameraUser).vtable;
            if (vtable != cCameraVtables[0] && vtable != cCameraVtables[1])     // (or somebody chose already)
                use(actor, fadeCamera(smoGetTrans(actor)));
        }
        CameraScope(void* actor, int player) { use(actor, player); }
        ~CameraScope() {
            if (mUser)
                mUser->vtable = mVtable;
        }
    };
}

// ---- the shared camera: player 1's, but it looks between the players and backs off as they part ----
namespace {
    bool isSharedPoser(const void* poser) { return sCameras && sP2.actor && *field<s32*>(const_cast<void*>(poser), off::cPoserView) == 0; }

    void updateSharedCamera(bool isFullScreenDemo) {
        float offset[3] = {}, pull = 0;
        if (gSettings.camera == cCameraShared && sSeparate && sP2InPlay && !isFullScreenDemo) {
            const float* p[2];
            for (int i = 0; i < 2; i++)
                p[i] = smoGetTrans(isCapturing(playerOf(i)) ? field<void*>(field<void*>(playerOf(i), off::cHackKeeper), off::cHackActor) : playerOf(i));
            float distance = 0;
            for (int i = 0; i < 3; i++) {
                offset[i] = (p[1][i] - p[0][i]) * 0.5f;
                distance += offset[i] * offset[i] * 4;
            }
            distance = sqrtf(distance);
            pull = distance > cSharedNear ? fminf((distance - cSharedNear) * cSharedPull, cSharedMaxPull) : 0;
        }
        for (int i = 0; i < 3; i++)
            sSharedOffset[i] += (offset[i] - sSharedOffset[i]) * 0.15f;
        sSharedPull += (pull - sSharedPull) * 0.15f;
    }
}
HkTrampoline targetTransHook = [](TrampolineStatic(), float* out, const void* poser) -> void {
    orig(out, poser);
    for (int i = 0; i < 3 && isSharedPoser(poser); i++)
        out[i] += sSharedOffset[i];
};
HkTrampoline targetTransOffsetHook = [](TrampolineStatic(), float* out, const void* poser) -> void {
    orig(out, poser);
    for (int i = 0; i < 3 && isSharedPoser(poser); i++)
        out[i] += sSharedOffset[i];
};
HkTrampoline cameraDistanceHook = [](TrampolineStatic(), const void* poser) -> float {
    return orig(poser) + (isSharedPoser(poser) ? sSharedPull : 0);
};

namespace {
    void updateCaptureCameras();
    void updateBossCameras();
}
HkTrampoline cameraUpdateHook = [](TrampolineStatic(), void* director) -> void {
    if (director == sCameras && sCameras) {
        bool isFullScreenDemo = sFullScreenDemo = isDemo() && !sIsP2Talk && (!sHackDemoOn || smoIsActiveDemoHackFirst(sScene));
        sSplit = sSeparate && !isFullScreenDemo && gSettings.camera != cCameraShared;
        sHorizontal = gSettings.camera == cCameraHorizontal;
        updateSharedCamera(isFullScreenDemo);
        float aspect = smoGetMainAspect(sScene) * (!sSplit ? 1.0f : sHorizontal ? 2.0f : 0.5f);
        smoSetCameraAspect(sScene, aspect, aspect);
        field<bool>(field<void**>(director, off::cCameraUpdaters)[1], off::cUpdaterIsValid) = sSplit;
        if (!p2ViewTarget())                                // a capture that ended took its target away
            p2ViewTarget() = sP2Target;
        updateNearCameras();
        updateCaptureCameras();
        updateBossCameras();
        orig(director);
        if (gSettings.camera == cCameraShared)              // player 2's stick goes by the matrix of his own view
            memcpy(const_cast<void*>(smoGetViewMtxPtr(&sInfos[0], 1)), smoGetViewMtxPtr(&sInfos[0], 0), sizeof(float) * 12);
        return;
    }
    orig(director);
};
// ---- what else the two views share: a capture changes the camera of its own player only ----
namespace {
    struct SubTarget {
        void* target;
        void* user;                         // al::IUseCamera of the actor that set it
        int talker;                         // 1 or 2: the player who was talking to it then
    };
    SubTarget sSubTargets[32];
    int sNextSubTarget;
    void* sTopSubTargets[2];
    bool sSubTargetChanged[2];

    void forgetSubTargets() {
        memset(sSubTargets, 0, sizeof(sSubTargets));
        sNextSubTarget = 0;
        sTopSubTargets[0] = sTopSubTargets[1] = nullptr;
        sSubTargetChanged[0] = sSubTargetChanged[1] = false;
    }

    // 1 or 2: the player who talks to the actor with this camera user, else 0
    int talkerOf(const void* user) {
        return sP2InPlay && sTalkActor && user == static_cast<const u8*>(sTalkActor) + off::cCameraUser ? sTalker + 1 : 0;
    }

    // 1 or 2: set by what this player captures or talks to; 0: for both (bosses...)
    int subTargetOwner(const void* target) {
        for (const SubTarget& entry : sSubTargets)
            if (entry.target == target) {
                if (!sP2InPlay || !entry.user)
                    return 0;
                if (entry.talker)
                    return entry.talker;
                const void* actor = static_cast<u8*>(entry.user) - off::cCameraUser;
                bool captured = false;
                if (int owner = ownerOf(actor, &captured))
                    return owner;
                if (int rider = riderOf(actor))
                    return rider;
                return isLockedOn(1, actor) ? 2 : isLockedOn(0, actor) ? 1 : 0;
            }
        return 0;
    }

    void* topSubTarget(void* holder, int view) {
        void** targets = field<void**>(holder, off::cSubTargets + 8);
        for (int i = 0; i < field<s32>(holder, off::cSubTargets); i++) {
            int owner = subTargetOwner(targets[i]);
            if (!owner || owner == view + 1)
                return targets[i];
        }
        return field<s32>(holder, off::cPlacementSubTargets) > 0 ? field<void**>(holder, off::cPlacementSubTargets + 8)[0] : nullptr;
    }

    void useSubTarget(void* holder, int view) {
        field<void*>(holder, off::cTopSubTarget) = sTopSubTargets[view];
        field<bool>(holder, off::cSubTargetChanged) = sSubTargetChanged[view];
    }
}
HkTrampoline setSubTargetHook = [](TrampolineStatic(), void* user, void* target) -> void {
    SubTarget* entry = nullptr;
    for (SubTarget& known : sSubTargets)
        if (known.target == target)
            entry = &known;
    if (!entry)
        entry = &sSubTargets[sNextSubTarget++ % 32];
    *entry = { target, user, talkerOf(user) };
    log("2p: camera turns to %p of %p\n", target, user);
    orig(user, target);
};
HkTrampoline targetHolderUpdateHook = [](TrampolineStatic(), void* holder) -> void {
    orig(holder);
    if (!sCameras || holder != field<void*>(sCameras, off::cCameraTargets))
        return;
    void* updated = field<void*>(holder, off::cTopSubTarget);
    for (int view = 0; view < 2; view++) {
        void* top = topSubTarget(holder, view);
        if (top && top != updated && !(view && top == sTopSubTargets[0]))
            reinterpret_cast<void (*)(void*)>((*static_cast<void***>(top))[0x78 / 8])(top);
        sSubTargetChanged[view] = top != sTopSubTargets[view];
        sTopSubTargets[view] = top;
    }
    useSubTarget(holder, 0);
};
// player 2's camera target asks "the player" about walls, ground and water: that is him
HkTrampoline targetUpdateHook = [](TrampolineStatic(), void* target) -> void {
    PlayerContext context(sP2Target && target == sP2Target ? 1 : sContext);
    orig(target);
};
HkTrampoline targetGroundHook = [](TrampolineStatic(), const void* target) -> bool {
    PlayerContext context(sP2Target && target == sP2Target ? 1 : sContext);
    return orig(target);
};
HkTrampoline targetWaterHook = [](TrampolineStatic(), const void* target) -> bool {
    PlayerContext context(sP2Target && target == sP2Target ? 1 : sContext);
    return orig(target);
};
// "turn to the front", "look from above"...: the game always asks view 0
HkTrampoline poseUpdaterHook = [](TrampolineStatic(), const void* director, int view) -> void* {
    return orig(director, view == 0 && sContext && sCameras && director == sCameras && gSettings.camera != cCameraShared ? 1 : view);
};
// the camera follows flying, fast or high-jumping captures differently
HkTrampoline setHackNameHook = [](TrampolineStatic(), void* hackCap, const void* info) -> void {
    if (!sCameras || !sP2CameraRequests || !isP2Cap(hackCap))
        return orig(hackCap, info);
    void*& requests = field<void*>(field<void*>(sCameras, off::cCameraCtrl), off::cCtrlRequests);
    void* p1Requests = requests;
    requests = sP2CameraRequests;
    orig(hackCap, info);
    requests = p1Requests;
};
HkTrampoline resetHackNameHook = [](TrampolineStatic(), void* hackCap) -> void {
    if (!sCameras || !sP2CameraRequests || !isP2Cap(hackCap))
        return orig(hackCap);
    void*& requests = field<void*>(field<void*>(sCameras, off::cCameraCtrl), off::cCtrlRequests);
    void* p1Requests = requests;
    requests = sP2CameraRequests;
    orig(hackCap);
    requests = p1Requests;
};

// and a scooter, too
HkTrampoline onRideObjHook = [](TrampolineStatic(), const void* actor) -> void {
    if (!sCameras || !sP2CameraRequests || !sContext)
        return orig(actor);
    sP2Ride = actor;
    void*& requests = field<void*>(field<void*>(sCameras, off::cCameraCtrl), off::cCtrlRequests);
    void* p1Requests = requests;
    requests = sP2CameraRequests;
    orig(actor);
    requests = p1Requests;
};
HkTrampoline offRideObjHook = [](TrampolineStatic(), const void* actor) -> void {
    if (!sCameras || !sP2CameraRequests || actor != sP2Ride)
        return orig(actor);
    sP2Ride = nullptr;
    void*& requests = field<void*>(field<void*>(sCameras, off::cCameraCtrl), off::cCtrlRequests);
    void* p1Requests = requests;
    requests = sP2CameraRequests;
    orig(actor);
    requests = p1Requests;
};

HkTrampoline poseUpdateHook = [](TrampolineStatic(), void* updater) -> void {
    if (!sCameras || updater != field<void**>(sCameras, off::cCameraUpdaters)[1]) {
        orig(updater);
        return;
    }
    PlayerContext context(1);
    void* target = p2ViewTarget();
    void** vtable = *static_cast<void***>(target);
    float pos[3] = {}, velocity[4] = {}, gravity[4] = {};
    reinterpret_cast<void (*)(void*, float*)>(vtable[0x08 / 8])(target, pos);
    reinterpret_cast<void (*)(void*, float*)>(vtable[0x30 / 8])(target, velocity);
    reinterpret_cast<void (*)(void*, float*)>(vtable[0x28 / 8])(target, gravity);
    bool isOnGround = reinterpret_cast<bool (*)(void*)>(vtable[0x38 / 8])(target);
    smoCameraStopJudgeUpdate(sP2StopJudge, pos);
    smoCameraCollideInfoUpdate(sP2CollideInfo, isOnGround, pos, velocity, gravity);

    void*& collideInfo = field<void*>(field<void*>(sCameras, off::cCameraSceneInfo), off::cSceneInfoCollide);
    void* p1CollideInfo = collideInfo;
    void*& requests = field<void*>(field<void*>(sCameras, off::cCameraSceneInfo), off::cSceneInfoRequests);
    void* p1Requests = requests;
    memcpy(&field<u8>(sP2CameraRequests, off::cRequestCurves), &field<u8>(p1Requests, off::cRequestCurves), 0x10);
    field<const void*>(sP2CameraRequests, off::cRequestCurves) = sP2FlowerCurve;   // the first one is for what he wears
    void* holder = field<void*>(sCameras, off::cCameraTargets);
    collideInfo = sP2CollideInfo;
    requests = sP2CameraRequests;
    useSubTarget(holder, 1);
    orig(updater);
    useSubTarget(holder, 0);
    requests = p1Requests;
    collideInfo = p1CollideInfo;
};
// while player 2 is away his camera stays with player 1, where he will appear
HkTrampoline cameraTargetHook = [](TrampolineStatic(), const void* target, float* out) -> void {
    if (target == sP2Target && sP2Target && !sP2InPlay)
        memcpy(out, smoGetTrans(sP1.actor), sizeof(float) * 3);
    else
        orig(target, out);
};
HkTrampoline fovyHook = [](TrampolineStatic(), const void* poser) -> float { return orig(poser) * (!sSplit ? 1.0f : sHorizontal ? cHorizontalFovScale : cVerticalFovScale); };

// ---- bosses' cameras, for player 2 too ----
namespace {
    bool hasTicketRoom(const void* user) {                  // the game does not look
        void* director = reinterpret_cast<void* (*)(const void*)>((*static_cast<void** const*>(user))[0])(user);
        void* tickets = director ? field<void*>(director, off::cCameraTickets) : nullptr;
        return tickets && field<s32>(tickets, 0x08) + 32 < field<s32>(tickets, 0x0c);
    }
    BossCamera* newBossCamera(const void* user) {
        for (auto& boss : sBossCameras)
            if (!boss.ticket)
                return hasTicketRoom(user) ? &boss : nullptr;
        return nullptr;
    }
    // a player's capture, cap or ride
    bool isPlayersCamera(const void* user) {
        const void* actor = static_cast<const u8*>(user) - off::cCameraUser;
        bool isCaptured;
        return ownerOf(actor, &isCaptured) || riderOf(actor) || isLockedOn(0, actor) || (sP2.actor && isLockedOn(1, actor));
    }

    void updateBossCameras() {                              // once per frame
        for (auto& boss : sBossCameras) {
            if (!boss.ticket || (!boss.isCurrent && !boss.isOn))
                continue;
            bool isActive = false;                          // any camera of this boss: player 1's may show an attack meanwhile
            for (const auto& camera : sStartedCameras)
                isActive |= camera.ticket && camera.user == boss.user && (camera.views & 1);
            boss.idleFrames = isActive ? 0 : boss.idleFrames + 1;

            const float* at = smoGetTrans(sP2InPlay ? sP2.actor : sP1.actor);
            float x = at[0] - boss.axis[0], z = at[2] - boss.axis[2], reach = boss.isOn ? cBossFar : cBossNear;
            bool isWanted = boss.isCurrent && sSplit && boss.idleFrames <= cBossCameraIdle && x * x + z * z < reach * reach;
            if (isWanted) {                                 // what the boss set on his own one
                void *from = field<void*>(boss.ticket, 0), *to = field<void*>(boss.twin, 0);
                if (boss.isTower) {
                    field<float>(to, off::cTowerDistance) = field<float>(from, off::cTowerDistance);
                    field<float>(to, off::cTowerMargin) = field<float>(from, off::cTowerMargin);
                } else {
                    field<bool>(to, off::cBossBattleNear) = field<bool>(from, off::cBossBattleNear);
                }
            }
            if (isWanted == boss.isOn)
                continue;
            boss.isOn = isWanted;
            isWanted ? smoStartCameraSub(boss.user, boss.twin, -1) : smoEndCameraSub(boss.user, boss.twin, -1);
            log("2p: player 2's camera %s the boss %p\n", isWanted ? "faces" : "leaves", boss.user);
        }
    }
}
HkTrampoline initTowerCameraHook = [](TrampolineStatic(), const void* user, const float* axis, const void* info, const char* name) -> void* {
    void* ticket = orig(user, axis, info, name);
    BossCamera* boss = name && axis && ticket ? newBossCamera(user) : nullptr;      // (electric wires' ones have no name)
    if (boss)
        *boss = { ticket, orig(user, axis, info, name), user, axis, true };
    return ticket;
};
HkTrampoline initBossCameraHook = [](TrampolineStatic(), const void* user, const float* axis, const void* info, const char* name) -> void* {
    void* ticket = orig(user, axis, info, name);
    BossCamera* boss = axis && ticket ? newBossCamera(user) : nullptr;
    if (boss)
        *boss = { ticket, orig(user, axis, info, name), user, axis, false };
    return ticket;
};
// back behind the player, when the boss can be hurt for example
HkTrampoline resetTowerRotateHook = [](TrampolineStatic(), void* ticket, float speed, int step) -> void {
    orig(ticket, speed, step);
    BossCamera* boss = bossCamera(ticket);
    if (boss && boss->isOn)
        orig(boss->twin, speed, step);
};

// cameras and targets that player 2's code or his captures ask for are his view's
HkTrampoline startCameraHook = [](TrampolineStatic(), const void* user, void* ticket, int step) -> void {
    if (!sCameras)
        return orig(user, ticket, step);
    int talker = talkerOf(user), view = talker ? talker - 1 : sContext;
    if (BossCamera* started = bossCamera(ticket); started && !isPlayersCamera(user)) {
        view = 0;                                           // player 2 hit the boss, maybe; he has his own
        for (auto& boss : sBossCameras)
            if (boss.ticket && boss.user == user)
                boss.isCurrent = &boss == started;
    }
    StartedCamera* camera = startedCamera(ticket);
    if (!camera && (camera = startedCamera(nullptr)))
        *camera = { ticket, user, 0 };
    if (camera) {
        camera->user = user;
        camera->views |= 1 << view;
    }
    log("2p: camera %p of %p starts in view %d\n", ticket, user, view);
    view ? smoStartCameraSub(user, ticket, step) : orig(user, ticket, step);
};
namespace {
    // the views to end a camera in, as bits
    u32 endedViews(const void* ticket) {
        u32 views = 1 << sContext;
        if (StartedCamera* camera = startedCamera(ticket)) {
            views = camera->views;
            *camera = {};
        }
        log("2p: camera %p ends in view%s\n", ticket, views == 3 ? "s 0 and 1" : views == 2 ? " 1" : " 0");
        return views;
    }
}
HkTrampoline endCameraHook = [](TrampolineStatic(), const void* user, void* ticket, int step, bool flag) -> void {
    u32 views = sCameras && ticket ? endedViews(ticket) : 1;
    if (views & 1)
        orig(user, ticket, step, flag);
    if (views & 2)
        smoEndCameraSub(user, ticket, step);
};
HkTrampoline endCameraPoseHook = [](TrampolineStatic(), const void* user, void* ticket, const void* pose, int step) -> void {
    u32 views = sCameras && ticket ? endedViews(ticket) : 1;
    if (views & 1)
        orig(user, ticket, pose, step);
    if (views & 2)
        smoEndCameraSub(user, ticket, step);
};
namespace {
    // what view 1 follows; a capture (a fork) may set its own and never give it back
    // back to player 2 (when the target given, if any, is the one view 1 follows)
    void restoreP2Target(const void* target) {
        if (!sCameras || !sP2Target)
            return;
        void*& slot = p2ViewTarget();
        if (slot != sP2Target && (!target || slot == target)) {
            log("2p: player 2's camera follows him again\n");
            slot = sP2Target;
        }
    }
    // once per frame: what a player let go of some time ago has no say in the cameras any more
    void updateCaptureCameras() {
        for (int i = 0; i < 2; i++) {
            LastCapture& last = sLastCaptures[i];
            if (isCapturing(playerOf(i))) {
                last = { static_cast<u8*>(field<void*>(field<void*>(playerOf(i), off::cHackKeeper), off::cHackActor)) + off::cCameraUser, 0 };
                continue;
            }
            if (i == 1)
                restoreP2Target(nullptr);
            if (!last.user || ++last.frames < cCaptureCameraFrames)
                continue;
            bool isOthers = isCapturing(playerOf(1 - i)) && sLastCaptures[1 - i].user == last.user;
            for (auto& camera : sStartedCameras)
                if (camera.ticket && camera.user == last.user && !isOthers) {
                    log("2p: player %d's capture left its camera on\n", i + 1);
                    smoEndCamera(last.user, camera.ticket, 60, false);
                }
            last = {};
        }
    }
}
HkTrampoline setTargetHook = [](TrampolineStatic(), void* user, void* target) -> void {
    sContext && sCameras ? smoSetViewCameraTarget(user, target, 1) : orig(user, target);
};
HkTrampoline resetTargetHook = [](TrampolineStatic(), void* user, void* target) -> void {
    restoreP2Target(target);
    orig(user, target);
};
HkTrampoline setViewTargetHook = [](TrampolineStatic(), void* user, void* target, int view) -> void {
    orig(user, target, sContext && sCameras ? 1 : view);
};
// the retail game's only use of view 1, a picture-in-picture camera
HkTrampoline cameraSubHook = [](TrampolineStatic(), void* actor) -> void {
    if (!sCameras)
        orig(actor);
};

// ---- how long splitscreen frames take: a line in the log every 2 seconds ----
namespace {
    struct Speed {
        u64 frame, game, draw, views[2];    // ticks
        int frames;
        u32 tested, hidden;                 // models that only the GPU's tests can hide, and those hidden (see zPassHook)
    } sSpeed;
    u64 sFrameStart;
    u32 tenths(u64 ticks, int frames) { return u32(ticks * 10000 / hk::svc::getSystemTickFrequency() / frames); }    // of a ms

    void updateSpeed() {
        u64 now = hk::svc::getSystemTick(), frame = now - sFrameStart;
        sFrameStart = now;
        if (!sSplit || frame > hk::svc::getSystemTickFrequency()) {      // not split, or the game was stopped (loading)
            sSpeed = {};
            return;
        }
        sSpeed.frame += frame;
        if (++sSpeed.frames < 120)
            return;
        const Speed& t = sSpeed;
        u32 all = tenths(t.frame, t.frames), game = tenths(t.game, t.frames), draw = tenths(t.draw, t.frames);
        u32 left = tenths(t.views[0], t.frames), right = tenths(t.views[1], t.frames), rest = all > game + draw ? all - game - draw : 0;
        log("2p speed: %u.%u ms a frame (%u fps): game %u.%u, drawing %u.%u (view 1 %u.%u, view 2 %u.%u), waiting %u.%u%s\n",
            all / 10, all % 10, all ? 10000 / all : 0, game / 10, game % 10, draw / 10, draw % 10, left / 10, left % 10, right / 10,
            right % 10, rest / 10, rest % 10, gSettings.fast ? ", fast mode" : "");
        sSpeed = {};
    }
}
HkTrampoline sceneMovementHook = [](TrampolineStatic(), void* scene) -> void {
    u64 start = hk::svc::getSystemTick();
    orig(scene);
    if (scene == sScene)
        sSpeed.game += hk::svc::getSystemTick() - start;
};

// ---- splitscreen drawing ----
HkTrampoline stageDrawHook = [](TrampolineStatic(), const void* scene) -> void {
    sStageDraw = scene == sScene;
    u64 start = hk::svc::getSystemTick();
    orig(scene);
    if (sStageDraw)
        sSpeed.draw += hk::svc::getSystemTick() - start;
    sStageDraw = false;
};
namespace {
    constexpr int cResultNum = 3;           // of a test the GPU makes of what is hidden: one result per frame, see zPassHook
    void prepareQueries(const void* renderer, int view);
    void restoreQueries(const void* renderer, int view);

    // Fast mode draws one view per frame, in turns: each view keeps its picture, and both are copied to the screen.
    struct Kept { void* texture; int width, height, format; void* scene; bool isDrawn; } sKept[2];
    int sTurn;
    int sScreenWidth, sScreenHeight;        // of the picture both views are copied to
    int sOnlyView = -1;                     // the one view drawn this frame, or -1: both
    void freeKept(void* allocator) {
        for (Kept& kept : sKept) {
            if (kept.texture)
                smoFreeTexture(allocator, kept.texture);
            kept = {};
        }
    }
    // false if there is no room for it
    bool keep(Kept& kept, void* allocator, void* drawContext, const void* name, int format, int width, int height) {
        if (kept.texture && kept.width == width && kept.height == height && kept.format == format && kept.scene == sScene)
            return true;
        if (kept.texture)
            smoFreeTexture(allocator, kept.texture);
        kept = {};
        void* texture = smoAllocTexture(allocator, drawContext, name, format, width, height, 1, nullptr, 0, true, false);
        if (!texture)
            return false;
        if (!field<void*>(texture, off::cTextureMemory)) {
            smoFreeTexture(allocator, texture);
            return false;
        }
        kept = { texture, width, height, format, sScene, false };
        return true;
    }
}
// Each view is drawn to a texture of its own size, as if it were the whole screen, and copied to its side.
HkTrampoline drawViewHook = [](TrampolineStatic(), const void* renderer, int view, void* drawInfo, const void* projection,
                                const void* camera, const void* buffer, const void* viewport, bool a, bool b, bool c) -> void {
    ptr main = hk::ro::getMainModule()->range().start();
    void* allocator = *reinterpret_cast<void**>(main + off::cTextureAllocator);
    if (!sStageDraw || !sSplit || !sCameras || view != 0) {
        if ((!sSplit || !sCameras) && (sKept[0].texture || sKept[1].texture))
            freeKept(allocator);
        orig(renderer, view, drawInfo, projection, camera, buffer, viewport, a, b, c);
        return;
    }
    void* drawContext = field<void*>(drawInfo, 0x18);
    void* screen = field<void*>(const_cast<void*>(buffer), off::cBufferColor);
    int width = field<u16>(screen, off::cTextureWidth), height = field<u16>(screen, off::cTextureHeight);
    sScreenWidth = width;
    sScreenHeight = height;
    int viewWidth = sHorizontal ? width : width / 2 - cDividerHalf;
    int viewHeight = sHorizontal ? height / 2 - cDividerHalf : height;
    int format = field<u16>(screen, off::cTextureFormat);
    struct { ptr vtable; const char* text; } name = { main + off::cSafeStringVtable, "SplitView" };
    struct Region { s32 x, y, z, width, height, depth; };
    auto* copyTexture = *reinterpret_cast<void (**)(void*, const void*, const void*, const Region*, const void*, const void*, const Region*, int)>(
        main + off::cNvnCopyTexture);

    bool isTurns = sFastFrame;
    for (Kept& kept : sKept)
        isTurns = isTurns && keep(kept, allocator, drawContext, &name, format, viewWidth, viewHeight);
    if (!isTurns && (sKept[0].texture || sKept[1].texture))
        freeKept(allocator);
    sOnlyView = -1;
    if (isTurns && sKept[0].isDrawn && sKept[1].isDrawn) {
        sOnlyView = sTurn;
        sTurn ^= 1;
    }

    // half of the columns come from the frame before, which the views would have to share
    void* interlace = field<void*>(field<void*>(const_cast<void*>(renderer), 0), off::cGraphicsInterlace);
    u8 wasInterlaced = interlace ? field<u8>(interlace, 0) : 0;
    if (interlace)
        field<u8>(interlace, 0) = 0;
    const u8* user = static_cast<u8*>(sScene) + off::cSceneCameraUser;
    for (int i = 0; i < 2; i++) {
        void* texture = isTurns ? sKept[i].texture : nullptr;
        if (sOnlyView < 0 || sOnlyView == i) {
            sDrawnView = i;
            sDrawContext = drawContext;
            if (!texture)
                texture = smoAllocTexture(allocator, drawContext, &name, format, viewWidth, viewHeight, 1, nullptr, 0, true, false);
            alignas(16) u8 viewBuffer[0x80];
            alignas(16) u8 attacher[0x620];
            smoRenderBufferCtor(viewBuffer);
            smoAttacherCtor(attacher, drawContext, viewBuffer, texture, nullptr, nullptr, nullptr, nullptr);
            struct { ptr vtable; float area[4]; u32 device; } viewArea = { main + off::cViewportVtable,
                { 0, 0, float(viewWidth), float(viewHeight) }, field<u32>(const_cast<void*>(viewport), 0x18) };
            prepareQueries(renderer, i);
            u64 start = hk::svc::getSystemTick();
            orig(renderer, i, drawInfo, i ? smoGetProjection(user, 1) : projection, i ? smoGetLookAtCamera(user, 1) : camera, viewBuffer,
                &viewArea, a, b, c);
            sSpeed.views[i] += hk::svc::getSystemTick() - start;
            restoreQueries(renderer, i);
            smoInvalidateTarget(field<void*>(viewBuffer, off::cBufferColor), drawContext);
            smoAttacherDtor(attacher);
            smoRenderBufferDtor(viewBuffer);
            if (isTurns)
                sKept[i].isDrawn = true;
        }
        Region from = { 0, 0, 0, viewWidth, viewHeight, 1 };
        Region to = { i ? width - viewWidth : 0, i ? height - viewHeight : 0, 0, viewWidth, viewHeight, 1 };
        copyTexture(field<void*>(drawContext, 0xc0), static_cast<u8*>(texture) + off::cTextureNvn, nullptr, &from,
            static_cast<u8*>(screen) + off::cTextureNvn, nullptr, &to, 0);
        smoInvalidateTarget(screen, drawContext);
        if (!isTurns)
            smoFreeTexture(allocator, texture);
    }
    sDrawnView = -1;
    sOnlyView = -1;
    auto* clearTexture = *reinterpret_cast<void (**)(void*, const void*, const void*, const Region*, const float*, int)>(main + off::cNvnClearTexture);
    Region divider = { viewWidth, 0, 0, width - viewWidth * 2, height, 1 };
    if (sHorizontal)
        divider = { 0, viewHeight, 0, width, height - viewHeight * 2, 1 };
    const float black[4] = { 0, 0, 0, 1 };
    clearTexture(field<void*>(drawContext, 0xc0), static_cast<u8*>(screen) + off::cTextureNvn, nullptr, &divider, black, 0xf);
    smoInvalidateTarget(screen, drawContext);
    if (interlace)
        field<u8>(interlace, 0) = wasInterlaced;
};
// When view 1 is drawn alone, it does first what the game does once per frame, while view 0 is drawn (al::ViewRenderer::drawView):
// the GPU's work on effects, the sun's and the actors' shadow maps, the light, the reflections. This is where it would.
HkTrampoline drawMirrorHook = [](TrampolineStatic(), const void* renderer, void* drawContext, int view, void* variables) -> void {
    if (sOnlyView == 1 && sDrawnView == 1 && view == 1) {
        void* graphics = field<void*>(const_cast<void*>(renderer), 0);
        smoUpdateComputeParams(field<void*>(field<void*>(const_cast<void*>(renderer), 0x10), off::cEffectComputeHolder));
        struct { void* drawContext; void* graphics; } compute = { drawContext, graphics };
        smoDoPartsCompute(graphics, &compute);
        smoDrawSystem(renderer, field<void*>(variables, 0));
    }
    orig(renderer, drawContext, view, variables);
};
// view 0 draws the shadow maps and throws them away: view 1 needs them too
HkTrampoline freeShadowsHook = [](TrampolineStatic(), const void* director) -> void {
    sDrawnView == 0 && sOnlyView < 0 ? smoFreeShadowMask(director) : orig(director);
};

// ---- what the game keeps once, for its one view: each view needs its own ----
// Blocks that are filled while a view is drawn have two buffers, one per frame, and turn to the other one each time they
// are filled. Filled twice per frame they would always be the same two, with the GPU still reading them. So: four.
namespace {
    constexpr u32 cFourBuffers = 0x32503402;
    constexpr int cViewBufferNum = 4;
}
HkTrampoline createBlockHook = [](TrampolineStatic(), const void* layout, int num, void* heap, int bufferNum) -> void* {
    void* block = orig(layout, num, heap, bufferNum == 2 ? cViewBufferNum : bufferNum);
    field<u32>(block, off::cBlockTag) = bufferNum == 2 ? cFourBuffers : 0;
    return block;
};
HkTrampoline fillBlockHook = [](TrampolineStatic(), void* setter, void* block, int instance) -> void {
    bool isFour = sDrawnView >= 0 && field<u32>(block, off::cBlockTag) == cFourBuffers && field<u8>(block, off::cBlockNum) == cViewBufferNum;
    if (!isFour) {
        orig(setter, block, instance);
        return;
    }
    int next = (field<u8>(block, off::cBlockIndex) + 1) % cViewBufferNum;
    field<s32>(block, off::cBlockNext) = 1 - next;          // it takes 1 - this
    orig(setter, block, instance);
    field<s32>(block, off::cBlockNext) = next & 1;
};

// the shadow maps of single actors: made once per frame, but looked up with the matrices of the view
HkTrampoline updateActorShadowsHook = [](TrampolineStatic(), void* director, int view, const void* camera, const void* projection) -> void {
    orig(director, view, camera, projection);
    if (sDrawnView != 1 || view != 1 || field<s32>(director, off::cActorShadowNum) <= 0)
        return;
    void** statics = field<void**>(director, off::cActorShadowStatics + 8);
    for (int i = 0; i < field<s32>(director, off::cActorShadowStatics); i++)
        smoUpdateActorShadow(director, statics[i], camera, projection);
    void** infos = field<void**>(director, off::cActorShadowInfos + 8);
    for (int i = 0; i < field<s32>(director, off::cActorShadowInfos); i++)
        smoUpdateActorShadow(director, field<void*>(infos[i], off::cActorShadowOfInfo), camera, projection);
};
HkTrampoline shadowPrePassHook = [](TrampolineStatic(), void* director, void* drawContext, int view, const void* depth, const void* depth2,
                                    const void* sunShadow) -> void {
    sViewDepth = depth;
    orig(director, drawContext, view, depth, depth2, sunShadow);
};
HkTrampoline actorShadowsHook = [](TrampolineStatic(), void* director, void* drawContext, int view, void* graphics, void* prePass,
                                   const void* depth, const void* linearDepth, bool a, bool b, bool c) -> void {
    bool isOwnMask = sDrawnView == 1 && view == 1;          // the game makes this mask for view 0 only
    if (isOwnMask)
        smoDrawShadowMask(director, drawContext, sViewDepth);
    orig(director, drawContext, view, graphics, prePass, depth, linearDepth, a, b, c);
    if (isOwnMask)
        smoFreeShadowMask(director);
};

// the sun's shadow maps cover what view 0 sees: once it is drawn, they are made again for view 1
HkTrampoline updateSunShadowHook = [](TrampolineStatic(), void* drawer, int view, const void* viewMtx, const void* projMtx,
                                      const void* shadowViewMtx, const void* shadowProjMtx) -> void {
    orig(drawer, view, viewMtx, projMtx, shadowViewMtx, shadowProjMtx);
    if (sDrawnView == 1 && view == 1)
        orig(drawer, 0, viewMtx, projMtx, shadowViewMtx, shadowProjMtx);
};
HkTrampoline setupSunShadowHook = [](TrampolineStatic(), const void* drawer, int view) -> void {
    // (drawn alone, view 1 has made its own already: drawMirrorHook)
    if (sDrawnView == 1 && view == 1 && sOnlyView != 1 && field<bool>(const_cast<void*>(drawer), off::cSunShadowEnabled)) {
        smoFreeSunShadow(drawer);
        smoDrawSunShadow(drawer, sDrawContext);
        smoTryChangeShaderMode(sDrawContext, 1);
    }
    orig(drawer, view);
};
// Past this distance from view 0's camera models do without shadows. In fast mode the nearer camera counts: each model gets a
// stand-in director for the time it is updated, with its own distance (modelViewHook).
namespace {
    constexpr u64 cOwnFar = 0x5241465f4e574f32;     // a stand-in al::ShadowDirector
    struct OwnFar { u64 tag; float far; };
    float depthOf(const float* viewMtx, const float* pos) {
        float depth = viewMtx[8] * pos[0] + viewMtx[9] * pos[1] + viewMtx[10] * pos[2] + viewMtx[11];
        return depth < 0 ? -depth : depth;
    }
}
HkTrampoline shadowFarHook = [](TrampolineStatic(), const void* director) -> float {
    if (field<u64>(const_cast<void*>(director), 0) == cOwnFar)
        return field<float>(const_cast<void*>(director), 8);
    return sSplit ? 1.0e9f : orig(director);
};
HkTrampoline modelViewHook = [](TrampolineStatic(), void* model) -> bool {
    void*& shadows = field<void*>(model, off::cModelShadows);
    const float* world = field<const float*>(model, off::cModelWorldMtx);
    const float* view0 = field<const float*>(model, off::cModelViewMtx);
    const float* view1 = field<const float*>(model, off::cModelViewMtx + 8);
    if (!sSplit || !gSettings.fast || !shadows || !world || !view0 || !view1)
        return orig(model);
    const float pos[3] = { world[3], world[7], world[11] };
    float depth0 = depthOf(view0, pos), depth1 = depthOf(view1, pos);
    OwnFar own = { cOwnFar, shadowFarHook.orig(shadows) + depth0 - (depth1 < depth0 ? depth1 : depth0) };
    void* real = shadows;
    shadows = &own;
    bool isChanged = orig(model);
    shadows = real;
    return isChanged;
};

// The shading the world's shape gives is drawn into view 0's shadows, whichever view is drawn. View 1 would not get it, and
// view 0's texture is free by then: it can be the very memory of view 1's shadows, which made view 1 flash black.
HkTrampoline worldAoHook = [](TrampolineStatic(), void* director, void* drawContext, const void* graphics, void* prePass, void* gbuffer) -> void {
    if (sDrawnView != 1 || !prePass) {
        orig(director, drawContext, graphics, prePass, gbuffer);
        return;
    }
    ptr& contexts = field<ptr>(prePass, off::cPrePassContexts);
    contexts += off::cPrePassContextSize;
    orig(director, drawContext, graphics, prePass, gbuffer);
    contexts -= off::cPrePassContextSize;
};

// ---- what is hidden (behind buildings) in both views: not drawn ----
// A model the game can hide has a box that the GPU draws once the depth of the scene is there, before the models: it counts
// the pixels of the box in front of it (agl::cull::OcclusionQuery). The count goes to one of 3 results, one per frame. The GPU
// draws the model only if this frame's count is not 0, and the CPU hides the models whose count of 2 frames ago was 0. Shared,
// these would make what one view hides vanish from the other. So each query has 3 more results, for view 1: while view 1 is
// drawn the queries point at those (prepareQueries), and the CPU hides a model only if neither view counted anything.
// The GPU's own test is not used in splitscreen (isOcclusionHook). The CPU trusts a count only if it knows the query was drawn
// for that view in the last few frames (Tested); fast mode draws each view every other frame.
namespace {
    constexpr u64 cResultSize = 0x20;       // the count, the time, and 16 bytes of 0 that the GPU compares it to
    void* sGrowingQuery;                    // the results of the query being set up: twice as many
    bool sMeshDrawing;                      // in al::MeshDrawer::draw
    bool sListUpdating;                     // in al::ModelDisplayListController::update

    // when each of a query's results was last drawn, by view
    struct Tested { const void* query; u32 frames[2][cResultNum]; };
    constexpr int cTestedNum = 2048;
    Tested sTested[cTestedNum];
    bool isRecent(u32 frame) { return frame && sFrame - frame <= 4; }
    bool isUnused(const Tested& tested) {
        for (const auto& frames : tested.frames)
            for (u32 frame : frames)
                if (isRecent(frame))
                    return false;
        return true;
    }
    Tested* findTested(const void* query, bool isAdding) {
        u32 at = u32((ptr(query) >> 4) * 2654435761u) % cTestedNum;
        for (int n = 0; n < 32; n++)
            if (sTested[(at + n) % cTestedNum].query == query)
                return &sTested[(at + n) % cTestedNum];
        if (!isAdding)
            return nullptr;
        for (int n = 0; n < 32; n++) {
            Tested& tested = sTested[(at + n) % cTestedNum];
            if (!tested.query || isUnused(tested)) {
                tested = { query, {} };
                return &tested;
            }
        }
        return nullptr;
    }

    // off: the models of view 0 are recorded once and replayed by view 1 in ways this does not follow yet, and view 1 showed
    // pieces of view 0 (see isOcclusionHook)
    bool isCulling() { return false; }
    bool hasOwnResults(const void* query) {
        return field<u64>(const_cast<void*>(query), off::cQueryBlockSize) >= cResultNum * 2 * cResultSize;
    }
    template <typename F> void forQueries(const void* renderer, F f) {
        void* graphics = field<void*>(const_cast<void*>(renderer), 0);
        void* director = graphics ? field<void*>(graphics, off::cGraphicsOcclusion) : nullptr;
        void* drawer = director ? field<void*>(director, off::cOcclusionDrawer) : nullptr;
        if (!drawer)
            return;
        void** queries = field<void**>(drawer, off::cDrawerQueries);
        for (int i = 0; i < field<s32>(drawer, off::cDrawerQueryNum); i++)
            if (hasOwnResults(queries[i]))
                f(queries[i]);
    }
    void prepareQueries(const void* renderer, int view) {
        if (!isCulling())
            return;
        forQueries(renderer, [view](void* query) {
            u8& slot = field<u8>(query, off::cQuerySlot);
            if (slot >= cResultNum)
                return;
            if (Tested* tested = findTested(query, true))
                tested->frames[view][slot] = sFrame;
            if (view == 1)
                slot += cResultNum;
        });
    }
    void restoreQueries(const void* renderer, int view) {
        if (!isCulling() || view != 1)
            return;
        forQueries(renderer, [](void* query) {
            u8& slot = field<u8>(query, off::cQuerySlot);
            if (slot >= cResultNum)
                slot -= cResultNum;
        });
    }
    // a view's count from a frame that is over (as the game reads), the newest it drew: false if it drew none lately
    bool getCount(const void* query, const Tested& tested, int view, u64* count) {
        int now = field<u8>(const_cast<void*>(query), off::cQuerySlot) % cResultNum;
        for (int back = 1; back < cResultNum; back++) {
            int slot = (now + cResultNum - back) % cResultNum;
            if (isRecent(tested.frames[view][slot])) {
                *count = 0;
                smoGetZPassCountAt(query, count, slot + view * cResultNum);
                return true;
            }
        }
        return false;
    }
}
HkTrampoline queryInitHook = [](TrampolineStatic(), void* query, void* heap) -> void {
    sGrowingQuery = static_cast<u8*>(query) + off::cQueryBlock;
    orig(query, heap);
    sGrowingQuery = nullptr;
};
HkTrampoline gpuAllocHook = [](TrampolineStatic(), void* block, u64 size, void* heap, int alignment, int attribute) -> void {
    if (block && block == sGrowingQuery && size == cResultNum * cResultSize)
        size *= 2;                          // 0x60 bytes more of GPU memory per query
    orig(block, size, heap, alignment, attribute);
};
// The models' draws are recorded once and replayed by both views (al::ModelDrawDisplayList), the GPU's test with them: it
// would be view 0's in view 1 too, and what view 0 hides would show view 0's picture in view 1. So in splitscreen the draws go
// without it, and the lists are recorded again when that changes (al::ModelDisplayListController::update).
HkTrampoline isOcclusionHook = [](TrampolineStatic(), const void* director) -> bool {
    if (sSplit && (!isCulling() || sMeshDrawing || sListUpdating))
        return false;
    return orig(director);
};
HkTrampoline listUpdateHook = [](TrampolineStatic(), void* controller) -> void {
    sListUpdating = true;
    orig(controller);
    sListUpdating = false;
};
// a model's count, read by the CPU (al::ModelCtrl::calcView): 0 hides it
HkTrampoline zPassHook = [](TrampolineStatic(), const void* modelQuery) -> s64 {
    s64 count = orig(modelQuery);
    if (!sSplit)
        return count;
    __atomic_fetch_add(&sSpeed.tested, 1, __ATOMIC_RELAXED);
    if (count)
        return count;
    const void* query = field<void*>(const_cast<void*>(modelQuery), off::cQueryOfModel);
    const Tested* tested = sCameras && hasOwnResults(query) ? findTested(query, false) : nullptr;
    if (!tested)
        return 1;
    for (int view = 0; view < 2; view++) {
        u64 own = 0;
        if (!getCount(query, *tested, view, &own))
            return 1;
        if (own)
            return s64(own);
    }
    if (smoIsInsideOcclusion(modelQuery, smoGetViewCameraPos(field<void*>(sCameras, off::cCameraInfo), 1)))
        return 1;                           // view 1's camera is in its box, as the game asks of view 0's
    __atomic_fetch_add(&sSpeed.hidden, 1, __ATOMIC_RELAXED);
    return 0;
};

// The parts of a big model (its ground, mostly) that are outside of view 0 are left out: those outside of both views are.
namespace {
    struct SubMeshRange { u16 index, count, lod; };     // nn::g3d::SubMeshRange; all 0: the end of a list
    struct RangeList { s32 capacity; SubMeshRange* ranges; };
    constexpr int cMaxRanges = 256;
    bool isEnd(const SubMeshRange& range) { return !range.index && !range.count && !range.lod; }

    // both views' lists as one, in the place of view 0's; false if it does not fit
    bool mergeRanges(SubMeshRange* out, int capacity, const SubMeshRange* view0, const SubMeshRange* view1, int lod) {
        int a = 0, b = 0, n = 0;
        while (!isEnd(view0[a]) || !isEnd(view1[b])) {
            bool isA = isEnd(view1[b]) || (!isEnd(view0[a]) && view0[a].index <= view1[b].index);
            const SubMeshRange& range = isA ? view0[a++] : view1[b++];
            int end = range.index + range.count;
            if (n && range.index <= out[n - 1].index + out[n - 1].count) {
                if (end > out[n - 1].index + out[n - 1].count)
                    out[n - 1].count = u16(end - out[n - 1].index);
                continue;
            }
            if (n + 1 >= capacity)
                return false;
            out[n++] = { range.index, range.count, u16(lod) };
        }
        out[n] = {};
        return true;
    }
}
HkTrampoline subMeshHook = [](TrampolineStatic(), void* array, const void* viewVolume, const void* shape, int lod) -> bool {
    alignas(16) static const u8 cNoPlanes[0xf0] = {};       // nn::g3d::ViewVolume: nothing is outside of it
    if (!sSplit)
        return orig(array, viewVolume, shape, lod);
    RangeList** lists = field<RangeList**>(array, off::cRangeLists);
    if (!sCameras || !isCulling() || field<s32>(array, 0) < 2 || lists[0]->capacity > cMaxRanges || lists[1]->capacity != lists[0]->capacity)
        return orig(array, cNoPlanes, shape, lod);
    orig(array, viewVolume, shape, lod);                    // view 0's list, now the first; the frame before's is the second
    SubMeshRange* now = lists[0]->ranges;
    const SubMeshRange* before = lists[1]->ranges;
    int capacity = lists[0]->capacity;

    alignas(16) u8 volume[0xf0];
    const void* cameraInfo = field<void*>(sCameras, off::cCameraInfo);
    smoCalcViewVolume(volume, smoGetViewMtxPtr(cameraInfo, 1), smoGetProjectionMtxPtr(cameraInfo, 1));
    SubMeshRange view0[cMaxRanges], view1[cMaxRanges];
    memcpy(view0, now, capacity * sizeof(SubMeshRange));
    smoMakeSubMeshRange(shape, view1, volume, lod);
    if (!mergeRanges(now, capacity, view0, view1, lod)) {   // cannot happen: the lists have room for every other part
        int num = smoMakeSubMeshRange(shape, now, cNoPlanes, lod);
        for (int i = 0; i < num; i++)
            now[i].lod = u16(lod);
    }
    // changed: the draw lists of the shape are made again
    for (int i = 0; i < capacity; i++) {
        if (now[i].index != before[i].index || now[i].count != before[i].count || now[i].lod != before[i].lod)
            return true;
        if (isEnd(now[i]))
            return false;
    }
    return false;
};

// ---- what fades, hides or loses detail by its distance to "the" camera (view 0): the nearer camera counts ----
HkTrampoline lodHook = [](TrampolineStatic(), void* lod) -> void {
    int mode = field<s32>(lod, off::cLodMode);
    void* position = field<void*>(lod, mode == 0 ? off::cLodTrans : off::cLodMtx);
    if (!sSplit || mode > 1 || !position) {
        orig(lod);
        return;
    }
    float center[3];
    if (mode == 0) {
        memcpy(center, position, sizeof(center));
    } else {
        const float* box = &field<float>(lod, off::cLodBox);
        const float* mtx = static_cast<float*>(position);
        for (int i = 0; i < 3; i++)
            center[i] = mtx[i * 4 + 3] + (mtx[i * 4] * (box[0] + box[3]) + mtx[i * 4 + 1] * (box[1] + box[4]) + mtx[i * 4 + 2] * (box[2] + box[5])) * 0.5f;
    }
    void* realUser = field<void*>(lod, off::cLodCamera);
    if (isNearerToP2Camera(center))
        field<void*>(lod, off::cLodCamera) = &sCameraUsers[1];
    orig(lod);
    field<void*>(lod, off::cLodCamera) = realUser;
};
// the distance that things fade by
HkTrampoline judgeSphereHook = [](TrampolineStatic(), const void* judge, void* actor) -> float {
    CameraScope scope(actor);
    return orig(judge, actor);
};
HkTrampoline judgeBoxHook = [](TrampolineStatic(), const void* judge, void* actor) -> float {
    CameraScope scope(actor);
    return orig(judge, actor);
};
// Actors fade out when they are near the camera or far from it, which cannot be right for two cameras: not on a split screen.
// But some have to get out of the way, or a camera sees nothing else: the walls of an arena that is looked into from outside
// (Torkdrift's), big trees and pillars. These are left out of the view of the camera they are near to, see MeshListScope.
namespace {
    struct SplitModel { const void* ctrl; bool isHidden[2]; u32 frame; };
    constexpr int cSplitModelNum = 128;
    SplitModel sSplitModels[cSplitModelNum];
    constexpr float cBigDither = 600;       // fades from this far: most do from 175 or less

    bool isFresh(const SplitModel& model) { return model.ctrl && sFrame - model.frame <= 2; }
    const void* modelCtrlOf(const void* actor) {
        void* keeper = field<void*>(const_cast<void*>(actor), off::cModelKeeper);
        return keeper ? field<void*>(keeper, off::cKeeperModelCtrl) : nullptr;
    }
    void setHidden(const void* actor, const bool* isHidden) {      // on any thread
        const void* ctrl = modelCtrlOf(actor);
        if (!ctrl)
            return;
        for (auto& model : sSplitModels) {
            if (model.ctrl != ctrl)
                continue;
            model.isHidden[0] = isHidden[0];
            model.isHidden[1] = isHidden[1];
            model.frame = sFrame;
            return;
        }
        if (!isHidden[0] && !isHidden[1])
            return;
        static bool sIsTaking;
        while (__atomic_test_and_set(&sIsTaking, __ATOMIC_ACQUIRE))
            ;
        for (auto& model : sSplitModels) {
            if (isFresh(model))
                continue;
            model = { ctrl, { isHidden[0], isHidden[1] }, sFrame };
            break;
        }
        __atomic_clear(&sIsTaking, __ATOMIC_RELEASE);
    }
    bool isHiddenIn(const void* ctrl, int view) {
        for (const auto& model : sSplitModels)
            if (model.ctrl == ctrl)
                return isFresh(model) && model.isHidden[view];
        return false;
    }

    // while it lives, an al::MeshDrawer has only what the view being drawn shows
    class MeshListScope {
        void* mDrawer = nullptr;
        void** mMeshes;
        s32 mNum;
        void* mShown[256];

    public:
        explicit MeshListScope(const void* drawer) {
            if (!sSplit || sDrawnView < 0)
                return;
            bool isAny = false;
            for (const auto& model : sSplitModels)
                isAny |= isFresh(model) && model.isHidden[sDrawnView];
            void* meshDrawer = const_cast<void*>(drawer);
            mNum = field<s32>(meshDrawer, off::cMeshNum);
            if (!isAny || mNum <= 0 || mNum > 256)
                return;
            mMeshes = field<void**>(meshDrawer, off::cMeshes);
            int num = 0;
            for (int i = 0; i < mNum; i++)
                if (!isHiddenIn(field<void*>(mMeshes[i], off::cMeshModelCtrl), sDrawnView))
                    mShown[num++] = mMeshes[i];
            if (num == mNum)
                return;
            mDrawer = meshDrawer;
            field<void**>(mDrawer, off::cMeshes) = mShown;
            field<s32>(mDrawer, off::cMeshNum) = num;
        }
        ~MeshListScope() {
            if (!mDrawer)
                return;
            field<void**>(mDrawer, off::cMeshes) = mMeshes;
            field<s32>(mDrawer, off::cMeshNum) = mNum;
        }
    };
}
// The draws of a group of models are recorded once, and that is replayed: not for a group with one that a view leaves out.
// (The game has groups without a recording too: these are drawn right away.)
namespace { const void* sDirectList; }
HkTrampoline prepDrawHook = [](TrampolineStatic(), const void* list, void* drawContext, const void* table, const void* const* ctrls, int num, int index) -> void* {
    sDirectList = nullptr;
    if (sSplit && sDrawnView >= 0) {
        for (const auto& model : sSplitModels) {
            if (!isFresh(model) || (!model.isHidden[0] && !model.isHidden[1]))
                continue;
            for (int i = 0; i < num; i++)
                if (ctrls[i] == model.ctrl) {
                    sDirectList = list;
                    return drawContext;
                }
        }
    }
    return orig(list, drawContext, table, ctrls, num, index);
};
HkTrampoline callDrawHook = [](TrampolineStatic(), const void* list, void* drawContext, const void* table, const void* const* ctrls, int num, int index) -> void {
    if (list && list == sDirectList) {
        sDirectList = nullptr;
        return;
    }
    orig(list, drawContext, table, ctrls, num, index);
};
HkTrampoline meshDrawHook = [](TrampolineStatic(), const void* drawer, void* drawContext, const void* viewVolume, int a, int b, void* info) -> void {
    MeshListScope scope(drawer);
    sMeshDrawing = true;
    orig(drawer, drawContext, viewVolume, a, b, info);
    sMeshDrawing = false;
};
HkTrampoline meshDepthHook = [](TrampolineStatic(), const void* drawer, void* drawContext, const void* viewVolume, int a, int b, bool c) -> void {
    MeshListScope scope(drawer);
    orig(drawer, drawContext, viewVolume, a, b, c);
};
HkTrampoline meshCullingHook = [](TrampolineStatic(), const void* drawer, void* drawContext, const void* viewVolume, int a, int b) -> void {
    MeshListScope scope(drawer);
    orig(drawer, drawContext, viewVolume, a, b);
};
// (the outlines of those behind something)
HkTrampoline meshMaskHook = [](TrampolineStatic(), const void* drawer, void* drawContext, int a, int b, bool c) -> void {
    MeshListScope scope(drawer);
    orig(drawer, drawContext, a, b, c);
};
HkTrampoline ditherHook = [](TrampolineStatic(), void* animator) -> void {
    if (!sSplit)
        return orig(animator);
    float& alpha = field<float>(animator, off::cDitherAlpha);
    const float full = field<float>(animator, off::cDitherAlphaFull);
    void* actor = field<void*>(animator, off::cDitherActor);
    if (actor && isNearCameras() && field<bool>(animator, off::cDitherIsNear) && field<float>(animator, off::cDitherNearStart) >= cBigDither) {
        bool& isFar = field<bool>(animator, off::cDitherIsFar);
        const bool wasFar = isFar;
        isFar = false;                                      // what is near, only
        bool isHidden[2];
        for (int i = 0; i < 2; i++) {
            CameraScope scope(actor, i);
            orig(animator);
            isHidden[i] = alpha < (full + field<float>(animator, off::cDitherAlphaNear)) * 0.5f;
            // far behind a camera it counts as near, too: nobody sees it, and leaving it out costs time (see prepDrawHook)
            const float* at = smoGetTrans(actor);
            const float far = field<float>(animator, off::cDitherNearStart) * 4;
            if (isHidden[i] && isBehindCamera(i, at) && cameraDistanceSq(i, at) > far * far)
                isHidden[i] = false;
        }
        isFar = wasFar;
        setHidden(actor, isHidden);
    }
    alpha = full;
};
// A player (or Yoshi) fades by his own camera only. The other one's view leaves him out while he is in front of that camera.
namespace {
    void setHiddenWithParts(const void* actor, const bool* isHidden) {
        setHidden(actor, isHidden);
        void* parts = field<void*>(const_cast<void*>(actor), off::cSubActorKeeper);
        for (int i = 0; parts && i < field<s32>(parts, 0x0c); i++)
            if (const void* part = *field<void***>(parts, 0x10)[i]; part && part != actor)
                setHiddenWithParts(part, isHidden);
    }
}
HkTrampoline playerDitherHook = [](TrampolineStatic(), void* animator) -> void {
    void* actor = field<void*>(animator, off::cDitherActor);
    bool isCaptured;
    int owner = field<bool>(animator, off::cDitherIsPlayers) && actor && isNearCameras() ? ownerOf(actor, &isCaptured) - 1 : -1;
    if (owner < 0)
        return orig(animator);
    {
        CameraScope scope(actor, owner);
        orig(animator);
    }
    static bool sWasHidden[2][2];                           // (Yoshi and the player in him each have one)
    bool& wasHidden = sWasHidden[owner][isCaptured];
    const int other = 1 - owner;
    CameraScope scope(actor, other);
    const float distance = smoCalcDitherDistance(animator);
    wasHidden = distance < (wasHidden ? smoDitherNearStart(animator) : smoDitherNearEnd(animator));
    bool isHidden[2];
    isHidden[owner] = false;
    isHidden[other] = wasHidden;
    // the only capture with such a fade is Yoshi, who has a model holder as the player does
    setHiddenWithParts(isCaptured ? field<void*>(field<void*>(field<void*>(actor, off::cYoshiModelHolder), 0x10), 0x98) : bodyOf(actor), isHidden);
};
HkTrampoline farDitherHook = [](TrampolineStatic(), void* animator) -> void {
    float& start = field<float>(animator, off::cFarDitherStart);
    float realStart = start;
    if (sSplit && !gSettings.fast)
        start = 1.0e9f;
    orig(animator);
    start = realStart;
};
// walls that are hidden from behind (al::BackHideDitherAnimator::update, for each view)
HkTrampoline backHideHook = [](TrampolineStatic(), void* animator) -> void {
    void* actor = field<void*>(animator, off::cDitherActor);
    if (!actor || !isNearCameras())
        return orig(animator);
    float front[3];
    smoCalcFrontDir(front, actor);
    bool isHidden[2];
    for (int i = 0; i < 2; i++) {
        const float* camera = smoGetViewCameraPos(&sInfos[0], i);
        const float* back = camera - 4;                     // the third row of its view matrix
        float cos = -(back[0] * front[0] + back[1] * front[1] + back[2] * front[2]);
        float angle = acosf(cos < -1 ? -1 : cos > 1 ? 1 : cos) * 57.29578f;
        float alpha = angle < 60 ? 0 : angle > 90 ? 1 : (angle - 60) / 30;
        float distance = sqrtf(cameraDistanceSq(i, smoGetTrans(actor)));
        float far = distance < 10000 ? 0 : distance > 12000 ? 1 : (distance - 10000) / 2000;
        isHidden[i] = alpha + (1 - alpha) * far < 0.5f;
    }
    setHidden(actor, isHidden);
    const void* ctrl = modelCtrlOf(actor);
    if (ctrl && field<float>(const_cast<void*>(ctrl), off::cModelAlpha) != 1)
        smoSetModelAlphaMask(actor, 1);
    smoShowModel(actor);
};
HkTrampoline imomuDitherHook = [](TrampolineStatic(), void* animator) -> void {
    CameraScope scope(field<void*>(animator, off::cDitherActor));
    orig(animator);
};
HkTrampoline nearCameraHideHook = [](TrampolineStatic(), void* actor, float distance) -> void {
    CameraScope scope(actor);
    orig(actor, distance);
};
HkTrampoline cameraAlphaHook = [](TrampolineStatic(), void* actor, float a, float b, float c, float d) -> void {
    CameraScope scope(actor);
    orig(actor, a, b, c, d);
};
HkTrampoline railDrawerHook = [](TrampolineStatic(), void* actor) -> void {
    CameraScope scope(actor);
    orig(actor);
};
HkTrampoline rippleHook = [](TrampolineStatic(), void* actor) -> void {
    CameraScope scope(actor);
    orig(actor);
};
// far things move with fewer frames per second
HkTrampoline animRateHook = [](TrampolineStatic(), void* animator, void* actor) -> void {
    CameraScope scope(actor);
    orig(animator, actor);
};
// effects stop when they are far, and the flat ones turn to the camera
HkTrampoline effectHook = [](TrampolineStatic(), void* effect) -> void {
    void* realHolder = field<void*>(effect, off::cEffectCamera);
    if (sSplit && realHolder && field<void*>(effect, off::cEffectMtx)) {
        float pos[3];
        smoGetJointTrans(&field<u8>(effect, off::cEffectMtx), pos);
        static void* sP2Holder = sDirectors[1];               // al::EffectCameraHolder: a camera director*
        if (isNearerToP2Camera(pos))
            field<void*>(effect, off::cEffectCamera) = &sP2Holder;
    }
    orig(effect);
    field<void*>(effect, off::cEffectCamera) = realHolder;
};
HkTrampoline godRayHook = [](TrampolineStatic(), void* director, void* drawContext, int view, const void* depth, const void* texture,
                             const void* viewMtx, const void* projMtx, const void* env, const void* executor) -> void {
    const void* realInfo = field<const void*>(director, off::cGodRayCamera);
    if (sDrawnView == 1)
        field<const void*>(director, off::cGodRayCamera) = &sInfos[1];
    orig(director, drawContext, view, depth, texture, viewMtx, projMtx, env, executor);
    field<const void*>(director, off::cGodRayCamera) = realInfo;
};

// fast mode: each view would draw the sun's rays, light streaks and lens flares of its own
HkTrampoline godRayOnHook = [](TrampolineStatic(), const void* director) -> bool { return !(sSplit && sFastFrame) && orig(director); };
HkTrampoline lightStreakOnHook = [](TrampolineStatic(), const void* director) -> bool { return !(sSplit && sFastFrame) && orig(director); };
HkTrampoline flareOnHook = [](TrampolineStatic(), const void* director) -> bool { return !(sSplit && sFastFrame) && orig(director); };

// ---- things of the world that the HUD points at (talk balloons, markers): on the side of the player they are nearer to ----
namespace {
    // the layout is 1280 x 720, with 0 in the middle of the screen and y up
    constexpr float cSideCenter = 320.0f, cHalfCenter = 180.0f;

    // from a place on the whole screen to the same place on a player's part of it
    void toSide(float* pos, int player) {
        if (sHorizontal)
            pos[1] = pos[1] * 0.5f + (player ? -cHalfCenter : cHalfCenter);
        else
            pos[0] = pos[0] * 0.5f + (player ? cSideCenter : -cSideCenter);
    }

    float distanceSq(const float* a, const float* b) {
        float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
        return x * x + y * y + z * z;
    }

    // What is drawn over things of the world (shop signs, talk balloons) is drawn for each view, cut off at the edge of its
    // side: a layout is calculated when it is drawn, so it can be drawn twice, in two places.
    struct WorldIcon {
        const void* layout;                 // al::LayoutActor
        const void* keeper;                 // its al::LayoutKeeper
        float pos[2][2];                    // on each side
        bool isShown[2];
        float fades[2], lastFade;           // a BalloonIcon's, by view
        bool isFading;
        u32 frame;
    };
    constexpr int cWorldIconNum = 96;
    WorldIcon sWorldIcons[cWorldIconNum];

    WorldIcon* findWorldIcon(const void* layout) {
        for (WorldIcon& icon : sWorldIcons)
            if (icon.layout == layout)
                return &icon;
        return nullptr;
    }
    // a place for it, if need be that of the one not seen for longest
    WorldIcon& addWorldIcon(const void* layout) {
        if (WorldIcon* icon = findWorldIcon(layout)) {
            icon->frame = sFrame;
            return *icon;
        }
        WorldIcon* oldest = &sWorldIcons[0];
        for (WorldIcon& icon : sWorldIcons) {
            if (!icon.layout) {
                oldest = &icon;
                break;
            }
            if (sFrame - icon.frame > sFrame - oldest->frame)
                oldest = &icon;
        }
        *oldest = { layout, field<void*>(const_cast<void*>(layout), off::cLayoutKeeper) };
        oldest->lastFade = -1;
        oldest->frame = sFrame;
        return *oldest;
    }
    void forgetWorldIcons() {
        for (WorldIcon& icon : sWorldIcons)
            icon = {};
    }
    void removeWorldIcon(const void* layout) {
        if (WorldIcon* icon = findWorldIcon(layout))
            *icon = {};
    }

    // while an icon finds its place: for which view, and what it found
    const void* sIconUser;                  // the al::IUseCamera of a BalloonIcon
    int sIconView = -1;                     // of an al::BalloonMessage
    struct { float pos[2]; bool isBehind; } sIconPlace;
    void toSide(float* pos, int player);
    void findIconPlace(int view, const float* pos, const float* world) {
        sIconPlace.pos[0] = pos[0];
        sIconPlace.pos[1] = pos[1];
        toSide(sIconPlace.pos, view);
        sIconPlace.isBehind = isNearCameras() && isBehindCamera(view, world);
    }

    // out: 3 floats
    void splitLayoutPos(float* out, const void* cameraInfo, const float* world) {
        if (sIconView >= 0) {
            smoLayoutPos(out, cameraInfo, world, sIconView == sContext ? 0 : 1);
            findIconPlace(sIconView, out, world);
            toSide(out, sIconView);
            return;
        }
        int player = sContext;
        if (player == 0 && sP2InPlay && distanceSq(world, smoGetTrans(sP2.actor)) < 0.6f * distanceSq(world, smoGetTrans(sP1.actor)))
            player = 1;
        smoLayoutPos(out, cameraInfo, world, player == sContext ? 0 : 1);   // index 0: the view of whoever's code runs
        toSide(out, player);
    }

    bool sInLayoutPos;                      // the game's own version runs inside

    bool isSplitLayout() { return sSplit && sCameras && !sInLayoutPos; }
}
HkTrampoline layoutPos3Hook = [](TrampolineStatic(), float* out, const void* user, const float* world) -> void {
    if (!isSplitLayout())
        return orig(out, user, world);
    sInLayoutPos = true;
    splitLayoutPos(out, smoGetSceneCameraInfo(user), world);
    sInLayoutPos = false;
};
HkTrampoline layoutPos2Hook = [](TrampolineStatic(), float* out, const void* user, const float* world) -> void {
    if (!isSplitLayout())
        return orig(out, user, world);
    float pos[3];
    sInLayoutPos = true;
    splitLayoutPos(pos, smoGetSceneCameraInfo(user), world);
    sInLayoutPos = false;
    out[0] = pos[0];
    out[1] = pos[1];
};
// BalloonIcon, BalloonEmote: they hide themselves when they are off screen, or behind something
namespace {
    const void* sBubbleUser;                // the al::IUseCamera of a character's bubble, while it runs
}
HkTrampoline screenPosHook = [](TrampolineStatic(), float* out, const void* user, const float* world) -> void {
    if (!user || (user != sIconUser && user != sBubbleUser))
        return orig(out, user, world);
    bool wasIn = sInLayoutPos;
    sInLayoutPos = true;
    float pos[3];
    smoLayoutPos(pos, smoGetSceneCameraInfo(user), world, 0);
    sInLayoutPos = wasIn;
    if (user == sBubbleUser) {              // it looks whether it covers the player: where he is, as it is told its own place
        toSide(pos, sContext);
        out[0] = pos[0] + 640 + (sHorizontal ? 0 : sContext ? -cSideCenter : cSideCenter);
        out[1] = 360 - pos[1];
        return;
    }
    findIconPlace(sIconView, pos, world);
    out[0] = pos[0] + 640;                  // the whole view as a 1280 x 720 screen (the game's way takes it to be 720 high)
    out[1] = 360 - pos[1];
};
namespace {
    int sJudgeSlots[2] = { -1, -1 };        // the picture of the depth that each view drew last

    template <typename F> bool updateIcon(void* layout, bool isFading, F update) {
        if (!isSplitLayout() || !isNearCameras()) {
            removeWorldIcon(layout);
            return update();
        }
        WorldIcon& icon = addWorldIcon(layout);
        icon.isFading = isFading;
        float& fade = field<float>(layout, off::cIconFade);
        if (isFading && fade != icon.lastFade)          // set by the game: it starts over
            icon.fades[0] = icon.fades[1] = fade;
        void** judge = isFading ? field<void**>(layout, off::cIconJudge) : nullptr;
        CameraUser& user = field<CameraUser>(layout, off::cLayoutCameraUser);
        auto* vtable = user.vtable;
        bool isBehind[2];
        for (int view = 0; view < 2; view++) {
            if (isFading)
                fade = icon.fades[view];
            s32 slot = 0;
            if (judge) {
                slot = field<s32>(*judge, off::cJudgeSlot);
                if (sJudgeSlots[view] >= 0)
                    field<s32>(*judge, off::cJudgeSlot) = 1 - sJudgeSlots[view];    // it reads the other one
            }
            user.vtable = cCameraVtables[view];
            sIconUser = &user;
            sIconView = view;
            icon.isShown[view] = update();
            sIconUser = nullptr;
            sIconView = -1;
            user.vtable = vtable;
            if (judge)
                field<s32>(*judge, off::cJudgeSlot) = slot;
            if (isFading)
                icon.fades[view] = fade;
            memcpy(icon.pos[view], sIconPlace.pos, sizeof(sIconPlace.pos));
            isBehind[view] = sIconPlace.isBehind;
        }
        icon.lastFade = fade;
        bool isShown = icon.isShown[0] || icon.isShown[1];
        if (!isShown)                                   // it goes away, where it was
            for (int view = 0; view < 2; view++)
                icon.isShown[view] = !isBehind[view];
        return isShown;
    }
}
HkTrampoline balloonIconHook = [](TrampolineStatic(), void* layout) -> bool {
    return updateIcon(layout, true, [&] { return orig(layout); });
};
HkTrampoline balloonEmoteHook = [](TrampolineStatic(), void* layout) -> bool {
    return updateIcon(layout, false, [&] { return orig(layout); });
};
// ---- what characters say and show to whom ----
// A character looks whether "the player" is near and asks the director for a bubble or an icon over itself, which shows one
// of those asked for at a time. In splitscreen each character looks for each player, and each player has his own: both the
// request and what is shown. So next to two characters, each player sees his. Half of the director's layouts are player 2's.
namespace {
    struct NpcSceneInfo {
        const void* speaker;                // whose bubble or icon is shown
        void* talk;
        bool isVoice, talkStates[4];        // those are the conversation's: there is one at a time
        s32 wipeState;
        float lookPos[3], front[3];
        bool isInWater;
    };
    static_assert(sizeof(NpcSceneInfo) == 0x38 && __builtin_offsetof(NpcSceneInfo, lookPos) == 0x1c);
    struct LayoutGroup {
        void* vtable;
        const char* name;
        s32 capacity, num;
        const void** layouts;
    };
    struct NpcBalloonCtrl {
        const void* current;
        LayoutGroup* group;
    };
    struct NpcHeard { const void *actor, *text; s32 frames; };          // not said aloud again for a while
    struct NpcBalloons {
        NpcBalloonCtrl *icon, *message;
        s32 wait;
        struct { s32 num, capacity; NpcHeard** entries; }* heard;
    };

    NpcSceneInfo* sP1Npc;
    NpcSceneInfo sP2Npc;
    LayoutGroup sP2Groups[2];
    NpcBalloonCtrl sP2Ctrls[2];
    NpcBalloons sP2Balloons;
    alignas(8) u8 sP2Request[off::cCtrlRequestSize], sNoRequest[off::cCtrlRequestSize];
    int sNodePlayer = -1;                   // for whom a character looks

    void forgetNpcBalloons() {
        sNpcDirector = sP1Npc = nullptr;
        sP2Balloons = {};
        sNodePlayer = -1;
    }
    u8* npcCtrl() { return field<u8*>(sNpcDirector, off::cNpcCtrl); }
    void bindNpcBalloons(int player) {
        if (sNpcDirector)
            field<NpcSceneInfo*>(npcCtrl(), off::cCtrlInfo) = player ? &sP2Npc : sP1Npc;
    }
    bool isNpcPerPlayer() { return sNpcDirector && sP2InPlay && isNearCameras(); }

    void splitNpcBalloons(void* director) {
        sNpcDirector = director;
        sP1Npc = field<NpcSceneInfo*>(director, off::cNpcInfo);
        sP2Npc = {};
        // (nothing is asked for yet, so this is what it looks like)
        memcpy(sNoRequest, npcCtrl() + off::cCtrlRequest, sizeof(sNoRequest));
        field<const void*>(sNoRequest, 0) = nullptr;
        memcpy(sP2Request, sNoRequest, sizeof(sP2Request));
        auto* balloons = field<NpcBalloons*>(director, off::cNpcBalloons);
        NpcBalloonCtrl* ctrls[2] = { balloons->icon, balloons->message };
        for (int i = 0; i < 2; i++) {
            LayoutGroup* group = ctrls[i]->group;
            int half = group->num / 2;
            sP2Groups[i] = *group;
            sP2Groups[i].layouts += half;
            sP2Groups[i].num = sP2Groups[i].capacity = group->num - half;
            group->num = half;
            sP2Ctrls[i] = { nullptr, &sP2Groups[i] };
        }
        sP2Balloons = { &sP2Ctrls[0], &sP2Ctrls[1], balloons->wait, balloons->heard };
    }

    // 0 or 1: the player for whom it is shown; -1: for both (it is not a character's)
    int npcBalloonOwner(const void* layout) {
        if (!sNpcDirector)
            return -1;
        auto* p1 = field<NpcBalloons*>(sNpcDirector, off::cNpcBalloons);
        LayoutGroup* groups[2][2] = { { p1->icon->group, p1->message->group }, { &sP2Groups[0], &sP2Groups[1] } };
        for (int player = 0; player < 2; player++)
            for (const LayoutGroup* group : groups[player])
                for (int i = 0; i < group->num; i++)
                    if (group->layouts[i] == layout)
                        return player;
        return -1;
    }
    void hideFromOther(WorldIcon& icon, const void* layout) {
        int owner = npcBalloonOwner(layout);
        if (owner >= 0)
            icon.isShown[1 - owner] = false;
    }

    template <typename F> void withP2Balloons(F run) {
        NpcBalloons*& balloons = field<NpcBalloons*>(sNpcDirector, off::cNpcBalloons);
        NpcBalloons* own = balloons;
        balloons = &sP2Balloons;
        run();
        balloons = own;
    }
    template <typename F> void withP2Request(F run) {
        u8* request = npcCtrl() + off::cCtrlRequest;
        u8 own[off::cCtrlRequestSize];
        memcpy(own, request, sizeof(own));
        memcpy(request, sP2Request, sizeof(own));
        run();
        memcpy(sP2Request, request, sizeof(own));
        memcpy(request, own, sizeof(own));
    }

    // what the director does for player 1 in each frame
    void updateP2Balloons() {
        PlayerContext context(1);
        const void* player = sP2.actor;
        sP2Npc.talk = sP1Npc->talk;
        memcpy(sP2Npc.talkStates, sP1Npc->talkStates, sizeof(sP2Npc.talkStates));
        sP2Npc.wipeState = sP1Npc->wipeState;
        if (!smoCalcHeadPos(sP2Npc.lookPos, player))
            memcpy(sP2Npc.lookPos, smoGetHeadPos(player), sizeof(sP2Npc.lookPos));
        float front[3] = {}, length = 0;
        smoCalcPlayerFront(front, player);
        for (int i = 0; i < 3; i++) {
            sP2Npc.front[i] = sP2Npc.front[i] * 0.8f + front[i] * 0.2f;
            length += sP2Npc.front[i] * sP2Npc.front[i];
        }
        length = sqrtf(length);
        for (int i = 0; i < 3; i++)
            sP2Npc.front[i] = length > 0.001f ? sP2Npc.front[i] / length : front[i];

        for (int i = 0; i < sP2Balloons.heard->num; i++)                // counted down twice in this frame
            if (sP2Balloons.heard->entries[i]->actor)
                sP2Balloons.heard->entries[i]->frames++;
        withP2Request([] { withP2Balloons([] { smoUpdateNpcBalloon(sNpcDirector); }); });
        const void* shown = sP2Ctrls[0].current ? sP2Ctrls[0].current : sP2Ctrls[1].current;
        sP2Npc.speaker = shown ? field<const void*>(const_cast<void*>(shown), off::cNpcIconActor) : nullptr;
        sP2Npc.isVoice = sP2Ctrls[1].current && smoIsBalloonVoice(sP2Ctrls[1].current);
    }

    void forEachPlayer(void* node) {
        for (int player = 0; player < 2; player++) {
            PlayerContext context(player);
            if (!field<bool>(node, off::cNodeIsActive))                 // the other one talks to it
                return;
            sNodePlayer = player;
            // (a captured enemy scares it: for that the node has another state, which here goes by player)
            if (!smoIsPlayer2D(field<void*>(node, off::cNodeActor)) && smoIsScare(node))
                smoBalloonNodeScare(node);
            else
                smoBalloonNodeWait(node);
            sNodePlayer = -1;
            if (!field<bool>(node, off::cNodeIsActive))
                sP2TalkFrame = player ? sFrame : 0;
        }
    }
}
HkTrampoline npcDirectorHook = [](TrampolineStatic(), void* director) -> void {
    if (sP2.actor && director != sNpcDirector && field<void*>(director, off::cNpcBalloons))
        splitNpcBalloons(director);
    if (director != sNpcDirector || !sNpcDirector)
        return orig(director);
    const s32& wait = field<NpcBalloons*>(director, off::cNpcBalloons)->wait;
    s32 before = wait;
    orig(director);
    if (wait > before)                      // after a conversation nothing shows for some frames, counted down while a player
        sP2Balloons.wait = wait;            // is near a character: for each on his own
    if (isNpcPerPlayer())
        return updateP2Balloons();
    memcpy(sP2Request, sNoRequest, sizeof(sP2Request));
    sP2Npc.speaker = nullptr;
    if (sP2Ctrls[0].current || sP2Ctrls[1].current)
        withP2Balloons([] { smoKillNpcBalloon(sNpcDirector); });
};
HkTrampoline killNpcBalloonHook = [](TrampolineStatic(), void* director) -> void {
    orig(director);
    if (director == sNpcDirector && sNpcDirector && field<NpcBalloons*>(director, off::cNpcBalloons) != &sP2Balloons)
        withP2Balloons([&] { orig(director); });
};
HkTrampoline npcRequestHook = [](TrampolineStatic(), void* ctrl, const void* info) -> void {
    if (!sContext || !isNpcPerPlayer())
        return orig(ctrl, info);
    withP2Request([&] { orig(ctrl, info); });
};
HkTrampoline balloonNodeWaitHook = [](TrampolineStatic(), void* node) -> void {
    sNodePlayer < 0 && isNpcPerPlayer() ? forEachPlayer(node) : orig(node);
};
HkTrampoline balloonNodeScareHook = [](TrampolineStatic(), void* node) -> void {
    sNodePlayer < 0 && isNpcPerPlayer() ? forEachPlayer(node) : orig(node);
};
// does its bubble show? To start a conversation, it has to for that player; its face moves for either
HkTrampoline npcShownHook = [](TrampolineStatic(), const void* actor) -> bool {
    return orig(actor) || (sNodePlayer < 0 && isNpcPerPlayer() && (sP1Npc->speaker == actor || sP2Npc.speaker == actor));
};
HkTrampoline npcVoiceHook = [](TrampolineStatic(), const void* actor) -> bool {
    if (!isNpcPerPlayer())
        return orig(actor);
    return (sP1Npc->speaker == actor && sP1Npc->isVoice) || (sP2Npc.speaker == actor && sP2Npc.isVoice);
};
// characters who take turns, while the player is near one of them: a bit for each player
HkTrampoline balloonOrderHook = [](TrampolineStatic(), void* group, const float* pos) -> void {
    if (!isNpcPerPlayer())
        return orig(group, pos);
    s32 step = field<s32>(group, off::cOrderStep), current = field<s32>(group, off::cOrderCurrent);
    orig(group, smoGetTrans(sP2.actor));
    bool isP2Near = field<bool>(group, off::cOrderIsInside);
    if (isP2Near) {                                                     // else it did not go on
        s32 nextStep = field<s32>(group, off::cOrderStep), next = field<s32>(group, off::cOrderCurrent);
        field<s32>(group, off::cOrderStep) = step;
        field<s32>(group, off::cOrderCurrent) = current;
        orig(group, smoGetTrans(sP1.actor));
        bool isP1Near = field<bool>(group, off::cOrderIsInside);
        field<s32>(group, off::cOrderStep) = nextStep;
        field<s32>(group, off::cOrderCurrent) = next;
        field<u8>(group, off::cOrderIsInside) = 2 | isP1Near;
    } else {
        orig(group, smoGetTrans(sP1.actor));
    }
};
HkTrampoline balloonTurnHook = [](TrampolineStatic(), const void* group, const void* actor) -> bool {
    if (isNpcPerPlayer() && !(field<u8>(const_cast<void*>(group), off::cOrderIsInside) >> sContext & 1))
        return false;
    return orig(group, actor);
};
HkTrampoline uiDecideHook = [](TrampolineStatic(), const void* sceneObjHolder) -> bool {
    return orig(sceneObjHolder) || (sIsP2Talk && !sIsLiveTalk && sP2InPlay && portOf(1) >= 0 && smoIsPadTriggerA(portOf(1)));
};
HkTrampoline npcBubbleHook = [](TrampolineStatic(), void* layout) -> void {
    int owner = isNpcPerPlayer() ? npcBalloonOwner(layout) : -1;
    if (owner < 0)
        return orig(layout);
    PlayerContext context(owner);
    sBubbleUser = static_cast<u8*>(layout) + off::cLayoutCameraUser;
    orig(layout);
    sBubbleUser = nullptr;
};

HkTrampoline balloonMessageHook = [](TrampolineStatic(), void* layout) -> void {
    if (!isSplitLayout() || !isNearCameras() || field<s32>(layout, off::cMessageSub) != 0) {
        removeWorldIcon(layout);
        return orig(layout);
    }
    WorldIcon& icon = addWorldIcon(layout);
    icon.isFading = false;
    for (int view = 0; view < 2; view++) {
        sIconView = view;
        orig(layout);
        sIconView = -1;
        memcpy(icon.pos[view], sIconPlace.pos, sizeof(sIconPlace.pos));
        icon.isShown[view] = !sIconPlace.isBehind;
    }
    hideFromOther(icon, layout);
    // It is kept inside of its side while who says it is on it, and then goes out of it, faster than they do: else bubbles, as
    // wide as half of a side, would stick into the view of who does not see them speak.
    void* useLayout = static_cast<u8*>(layout) + off::cLayoutUse;
    float room = smoGetTextSize(useLayout, field<const char*>(layout, off::cMessagePane)).width * 0.6f;     // the game's margin
    float half = sHorizontal ? 640 : cSideCenter;
    float speakers[2];                      // from the middle of the side
    for (int view = 0; view < 2; view++) {
        float center = sHorizontal ? 0 : view ? cSideCenter : -cSideCenter;
        float x = speakers[view] = icon.pos[view][0] - center;
        float most = room < half ? half - room : 0;
        float out = x > half ? x - half : x < -half ? x + half : 0;
        icon.pos[view][0] = center + (x > most ? most : x < -most ? -most : x) + out * 4;
    }
    // The bubbles of characters then keep inside of the whole screen and turn their tail by how far they had to move: they get
    // a place that makes it as far as on the side (player 1's, if it is seen there).
    auto isOn = [&](int view) { return icon.isShown[view] && speakers[view] > -half && speakers[view] < half; };
    int view = !isOn(0) && isOn(1);
    float x = speakers[view];
    float place[2] = { x + room > half ? x + 640 - half : x - room < -half ? x - 640 + half : x, icon.pos[view][1] };
    smoSetLayoutTrans(useLayout, place);
};
namespace {
    // a layout that just stays over a place: in both views
    void placeIcon(void* layout, const float* world) {
        if (!isSplitLayout() || !isNearCameras())
            return removeWorldIcon(layout);
        WorldIcon& icon = addWorldIcon(layout);
        icon.isFading = false;
        for (int view = 0; view < 2; view++) {
            float pos[3];
            sInLayoutPos = true;
            smoLayoutPos(pos, &sInfos[view], world, 0);
            sInLayoutPos = false;
            findIconPlace(view, pos, world);
            memcpy(icon.pos[view], sIconPlace.pos, sizeof(sIconPlace.pos));
            icon.isShown[view] = !sIconPlace.isBehind;
        }
        hideFromOther(icon, layout);
    }
}
HkTrampoline npcIconHook = [](TrampolineStatic(), void* layout) -> void {
    orig(layout);
    const float* trans = smoGetTrans(field<void*>(layout, off::cNpcIconActor));
    const float* offset = &field<float>(layout, off::cNpcIconOffset);
    const float world[3] = { trans[0] + offset[0], trans[1] + offset[1], trans[2] + offset[2] };
    placeIcon(layout, world);
};
// the count over chests that are to be opened in order
HkTrampoline sequentialHook = [](TrampolineStatic(), void* actor) -> void {
    orig(actor);
    void* layout = field<void*>(actor, off::cSequentialLayout);
    if (!layout || !field<bool>(layout, off::cLayoutAlive))
        return;
    const float* trans = smoGetTrans(actor);
    const float world[3] = { trans[0], trans[1] + 50, trans[2] };
    placeIcon(layout, world);
};
HkTrampoline drawLayoutHook = [](TrampolineStatic(), void* keeper) -> void {
    const WorldIcon* icon = nullptr;
    if (sSplit && sCameras && sScreenWidth)
        for (const WorldIcon& it : sWorldIcons)
            if (it.layout && it.keeper == keeper)
                icon = &it;
    if (!icon)
        return orig(keeper);
    void* useLayout = static_cast<u8*>(const_cast<void*>(icon->layout)) + off::cLayoutUse;
    void* commands = field<void*>(field<void*>(keeper, off::cKeeperDrawContext), 0xc0);
    auto* setScissor = *reinterpret_cast<void (**)(void*, int, int, int, int)>(hk::ro::getMainModule()->range().start() + off::cNvnSetScissor);
    int width = sHorizontal ? sScreenWidth : sScreenWidth / 2 - cDividerHalf;
    int height = sHorizontal ? sScreenHeight / 2 - cDividerHalf : sScreenHeight;
    for (int view = 0; view < 2; view++) {
        if (!icon->isShown[view])
            continue;
        setScissor(commands, view ? sScreenWidth - width : 0, view ? sScreenHeight - height : 0, width, height);
        smoSetLayoutTrans(useLayout, icon->pos[view]);
        if (icon->isFading) {
            float fade = icon->fades[view];
            smoSetPaneAlpha(useLayout, "Alpha", fade < 0 ? 0 : fade > 1 ? 255 : fade * 255);
        }
        orig(keeper);
    }
    setScissor(commands, 0, 0, sScreenWidth, sScreenHeight);
};
// the pictures of the depth, for what is behind something: there are two, as the CPU reads one frame late
HkTrampoline judgeDrawHook = [](TrampolineStatic(), const void* judge, void* drawContext, const void* sampler, float near, float far) -> void {
    orig(judge, drawContext, sampler, near, far);
    if (sDrawnView >= 0)
        sJudgeSlots[sDrawnView] = field<s32>(*static_cast<void* const*>(judge), off::cJudgeSlot) & 1;
    else
        sJudgeSlots[0] = sJudgeSlots[1] = -1;
};
HkTrampoline judgeUpdateHook = [](TrampolineStatic(), void* judge) -> void {
    orig(judge);
    if (!sSplit)
        return;
    s32& slot = field<s32>(*static_cast<void**>(judge), off::cJudgeSlot);
    slot ^= 1;                              // the other view's too
    orig(judge);
    slot ^= 1;
};
// The sea is a mesh that is made each frame of what the camera sees, and the game makes only view 0's, though it draws both.
HkTrampoline seaHook = [](TrampolineStatic(), void* director, const void* cameraInfo) -> void {
    if (field<s32>(director, off::cSeaViewNum) > 1) {
        const void** sea = field<const void***>(director, off::cSeaViews)[1];
        const CameraInfo* info = static_cast<const CameraInfo*>(cameraInfo);
        bool isSplit = sSplit && sCameras && info->num > 1;
        sea[0] = isSplit ? field<void*>(info->views[1], 8) : nullptr;
        sea[1] = isSplit ? field<void*>(info->views[1], 0x10) : nullptr;
    }
    orig(director, cameraInfo);
};
// Sherm's crosshair: the game puts it in the middle of the screen's width
HkTrampoline aimCursorHook = [](TrampolineStatic(), void* cursor, const float* pos) -> void {
    if (!isSplitLayout() || sHorizontal)
        return orig(cursor, pos);
    const float side[2] = { sContext ? cSideCenter : -cSideCenter, pos[1] };
    orig(cursor, side);
};
HkTrampoline layoutPosViewHook = [](TrampolineStatic(), float* out, const void* cameraInfo, const float* world, int view) -> void {
    if (!isSplitLayout() || view != 0)
        return orig(out, cameraInfo, world, view);
    sInLayoutPos = true;
    splitLayoutPos(out, cameraInfo, world);
    sInLayoutPos = false;
};
HkTrampoline layoutPos2ViewHook = [](TrampolineStatic(), float* out, const void* cameraInfo, const float* world, int view) -> void {
    if (!isSplitLayout() || view != 0)
        return orig(out, cameraInfo, world, view);
    float pos[3];
    sInLayoutPos = true;
    splitLayoutPos(pos, cameraInfo, world);
    sInLayoutPos = false;
    out[0] = pos[0];
    out[1] = pos[1];
};
// these keep what is behind the camera or off screen at the edge: the edge of player 1's side
HkTrampoline layoutPosScreenHook = [](TrampolineStatic(), float* out, const void* user, const float* world) -> void {
    orig(out, user, world);
    if (isSplitLayout())
        toSide(out, sContext);
};
HkTrampoline layoutPosRangeHook = [](TrampolineStatic(), float* out, const void* cameraInfo, const float* world, float range, int view) -> void {
    orig(out, cameraInfo, world, range, view);
    if (isSplitLayout() && view == 0)
        toSide(out, sContext);
};
// the way back: from a place on the screen (the coin counter, a cursor) to the world
// (the game takes the view to be 720 high and as wide as that makes it)
namespace {
    void fromSide(float* out, const float* layout) {
        out[0] = layout[0];
        out[1] = layout[1];
        if (!isSplitLayout())
            return;
        if (sHorizontal) {
            out[0] *= 2;
            out[1] = (out[1] + (sContext ? cHalfCenter : -cHalfCenter)) * 2;
        } else {
            out[0] += sContext ? -cSideCenter : cSideCenter;
        }
    }
}
HkTrampoline worldPosDistanceHook = [](TrampolineStatic(), float* out, const void* user, const float* layout, float distance) -> void {
    float pos[2];
    fromSide(pos, layout);
    orig(out, user, pos, distance);
};
HkTrampoline worldPosDepthHook = [](TrampolineStatic(), float* out, const void* user, const float* layout, const float* depthPos) -> void {
    float pos[2];
    fromSide(pos, layout);
    orig(out, user, pos, depthPos);
};

// ---- HUD: a life gauge for each player ----
namespace {
    constexpr float cGaugeStep = 150.0f;

    // where a gauge is, from where the game puts it: at the top right of the player's part of the screen
    void gaugeOffset(int player, float* offset) {
        offset[0] = offset[1] = 0;
        if (!sP2InPlay)
            return;
        if (!sSplit)
            offset[0] = player ? -cGaugeStep : 0;
        else if (sHorizontal)
            offset[1] = player ? -cHalfCenter * 2 : 0;
        else
            offset[0] = player ? 0 : -cSideCenter * 2;
    }
}
HkTrampoline gaugeCtorHook = [](TrampolineStatic(), void* gauge, const void* info, const void* holder, const void* renderer) -> void {
    orig(gauge, info, holder, renderer);
    if (sMakingGauge || !sStageInit || !sP2.actor)
        return;
    sGauges[0] = gauge;
    sGauges[1] = operator new(0x70);
    sMakingGauge = true;
    {
        PlayerContext context(1);
        smoLifeCtrlCtor(sGauges[1], info, holder, renderer);
    }
    sMakingGauge = false;
    for (int i = 0; i < 2; i++)
        memcpy(sGaugeTrans[i], &field<float>(sGauges[i], off::cLifeTrans), sizeof(sGaugeTrans[i]));
};
HkTrampoline gaugeAppearHook = [](TrampolineStatic(), void* gauge) -> void {
    if (gauge == sGauges[0])
        sGaugeWanted = true;
    orig(gauge);
};
HkTrampoline gaugeEndHook = [](TrampolineStatic(), void* gauge) -> void {
    if (gauge == sGauges[0])
        sGaugeWanted = false;
    orig(gauge);
};
HkTrampoline gaugeKillHook = [](TrampolineStatic(), void* gauge) -> void {
    orig(gauge);
    if (!gauge || gauge != sGauges[0])
        return;
    sGaugeWanted = sP2GaugeShown = false;
    orig(sGauges[1]);
};
HkTrampoline gaugeMaxUpHook = [](TrampolineStatic(), void* gauge, bool isFromNormal) -> bool {
    if (gauge && gauge == sGauges[0] && sP2GaugeShown) {
        PlayerContext context(1);
        orig(sGauges[1], isFromNormal);
    }
    return orig(gauge, isFromNormal);
};
// CounterLife: one of the three that a CounterLifeCtrl has (normal, with the Life-Up, assist mode)
namespace {
    void updateGauge64(const void* counterLife) {
        for (int i = 0; i < 2; i++)
            for (size at = off::cLifeCounters; sGauges[i] && at < off::cLifeCounters + 0x18; at += 8)
                if (field<const void*>(sGauges[i], at) == counterLife)
                    return mario64::updateGauge(const_cast<void*>(counterLife), i, at == off::cLifeCounters + 8);
        mario64::updateGauge(const_cast<void*>(counterLife), 0, false);
    }
}
HkTrampoline lifeAppearHook = [](TrampolineStatic(), void* counterLife) -> void {
    orig(counterLife);
    updateGauge64(counterLife);
};
HkTrampoline lifeWaitHook = [](TrampolineStatic(), void* counterLife) -> void {
    orig(counterLife);
    updateGauge64(counterLife);
};
HkTrampoline gaugeUpdateHook = [](TrampolineStatic(), void* layout) -> void {
    sLayout = layout;
    if (!sGauges[0] || field<void*>(layout, off::cLayoutLife) != sGauges[0])
        return orig(layout);
    for (int i = 0; i < 2; i++) {
        float offset[2];
        gaugeOffset(i, offset);
        for (int k = 0; k < 6; k++)
            (&field<float>(sGauges[i], off::cLifeTrans))[k] = sGaugeTrans[i][k] + (k % 3 < 2 ? offset[k % 3] : 0);
    }
    orig(layout);
    // Mario 64's meters, whatever the gauge is doing: it may still show Odyssey's life changing (a hit during a capture)
    for (int i = 0; i < 2; i++)
        for (size at = off::cLifeCounters; at < off::cLifeCounters + 0x18; at += 8)
            if (void* counterLife = field<void*>(sGauges[i], at))
                mario64::updateGauge(counterLife, i, at == off::cLifeCounters + 8);
    PlayerContext context(1);
    bool isWanted = sGaugeWanted && sP2InPlay;
    if (isWanted != sP2GaugeShown) {
        isWanted ? smoLifeCtrlAppear(sGauges[1]) : smoLifeCtrlEnd(sGauges[1]);
        sP2GaugeShown = isWanted;
    }
    smoUpdateNerve(sGauges[1]);
};

// ---- sounds: what is near either player is heard ----
// The engine computes a sound's volume and direction for one listener, at player 1's camera. Player 2 gets a listener of his own,
// and every sound is for the nearer one of the two.
namespace {
namespace ears {
    bool sIsPlain;                          // the distance to just the listener that is asked for

    void create(const void* cameraUser) {
        const void* view = smoGetLookAtCamera(cameraUser, 1);
        auto* at = static_cast<const u8*>(view);
        sEntry = sP2;
        sEarHolder = { &sEntry, 1, 1 };
        sKeeper = operator new(0x20);
        smoListenerKeeperCtor(sKeeper, 1, at + off::cLookAtPos, at + off::cLookAtMtx, smoGetProjection(cameraUser, 1), at + off::cLookAtTarget,
            nullptr, 0);
        smoListenerKeeperSetHolder(sKeeper, &sEarHolder);
    }

    void update(void* director) {
        void* game = field<void*>(director, off::cSeListeners);
        if (!sKeeper || !game || field<s32>(game, off::cListenerNum) < 1)
            return;
        void* param = field<void*>(game, 0);
        const void* user = static_cast<u8*>(sScene) + off::cSceneCameraUser;
        auto* view0 = static_cast<const u8*>(smoGetLookAtCamera(user, 0));
        if (field<const void*>(param, off::cListenerParamHolder) != sHolder
            && field<const void*>(param, off::cListenerParamPos) != view0 + off::cLookAtPos)
            return;                                         // the system's sounds, not the stage's
        void* listener = field<void**>(game, off::cListenerArray)[0];
        void* other = field<void**>(sKeeper, off::cListenerArray)[0];
        if (sGame != listener) {
            sGame = listener;
            smoListenerKeeperStartPoser(sKeeper, field<const char*>(game, off::cListenerPoser), 0);
            log("2p: two listeners, %s\n", field<const char*>(game, off::cListenerPoser));
        }
        field<float>(other, off::cListenerInterior) = field<float>(listener, off::cListenerInterior);
        bool isShared = gSettings.camera == cCameraShared;
        auto* view = isShared ? view0 : static_cast<const u8*>(smoGetLookAtCamera(user, 1));
        smoListenerSetParam(field<void*>(sKeeper, 0), view + off::cLookAtPos, view + off::cLookAtMtx, smoGetProjection(user, isShared ? 0 : 1),
            isShared ? static_cast<const void*>(smoGetTrans(sP2.actor)) : view + off::cLookAtTarget);
        smoListenerKeeperUpdate(sKeeper);
        sOther = sP2InPlay && !sFullScreenDemo && (sSplit || isShared) ? other : nullptr;
    }

    bool isBoth(const void* listener) { return sOther && listener == sGame; }
    const void* nearer(const void* shape, const float* pos, const void* listener) {
        if (!isBoth(listener))
            return listener;
        sIsPlain = true;
        bool isOther = smoDistToListener(shape, pos, sOther) < smoDistToListener(shape, pos, sGame);
        sIsPlain = false;
        return isOther ? sOther : sGame;
    }
}
}
HkTrampoline seDirectorHook = [](TrampolineStatic(), void* director) -> void {
    if (sP2.actor && sScene && sCameras)
        ears::update(director);
    orig(director);
};
HkTrampoline seDistanceHook = [](TrampolineStatic(), const void* shape, const float* pos, const void* listener) -> float {
    float distance = orig(shape, pos, listener);
    return !ears::sIsPlain && ears::isBoth(listener) ? fminf(distance, orig(shape, pos, ears::sOther)) : distance;
};
// also where a sound that is a line or an area is heard from
HkTrampoline seShapeHook = [](TrampolineStatic(), void* shape, const void* listener, bool a, bool isReset) -> void {
    if (!ears::isBoth(listener))
        return orig(shape, listener, a, isReset);
    constexpr size cSize = off::cShapeStateEnd - off::cShapeState;
    u8 before[cSize], game[cSize];
    void* state = static_cast<u8*>(shape) + off::cShapeState;
    memcpy(before, state, cSize);
    orig(shape, listener, a, isReset);
    memcpy(game, state, cSize);
    memcpy(state, before, cSize);
    orig(shape, ears::sOther, a, isReset);
    if (!(field<float>(shape, off::cShapeDistance) < *reinterpret_cast<float*>(game + off::cShapeDistance - off::cShapeState)))
        memcpy(state, game, cSize);
};
HkTrampoline seSpeakerHook = [](TrampolineStatic(), void* shape, void* speaker, float* p0, float* p1, float* p2, float* p3, const void* listener,
                                 bool a, float* out, const void* info, bool b) -> bool {
    return orig(shape, speaker, p0, p1, p2, p3, ears::nearer(shape, &field<float>(shape, off::cShapePos), listener), a, out, info, b);
};
HkTrampoline seSpeakerPosHook = [](TrampolineStatic(), void* shape, void* speaker, float* p0, float* p1, float* p2, float* p3, const void* listener,
                                    bool a, const float* pos, float* out, float distance, const void* info, bool b) -> bool {
    return orig(shape, speaker, p0, p1, p2, p3, ears::nearer(shape, pos, listener), a, pos, out, distance, info, b);
};

// ---- lists the game never checks ----
// One entry for each kind of model (or actor) that a list draws (or moves). The Odyssey with two more characters' wardrobes has more
// than the game made room for, and it wrote past the end.
namespace {
    void makeRoom(void* list, const char* what) {
        s32& capacity = field<s32>(list, off::cExecutorCapacity);
        s32 num = field<s32>(list, off::cExecutorNum);
        if (num < capacity)
            return;
        s32 newCapacity = num * 2 + 16;
        auto** entries = new void*[newCapacity] {};
        memcpy(entries, field<void**>(list, off::cExecutorArray), sizeof(void*) * num);
        field<void**>(list, off::cExecutorArray) = entries;
        log("2p: room for %d %s instead of %d\n", newCapacity, what, capacity);
        capacity = newCapacity;
    }
}
HkTrampoline registerModelHook = [](TrampolineStatic(), void* list, void* actor) -> void {
    makeRoom(list, "models");
    if (spawn::isMaking()) {
        spawn::OwnEntry own(list, true);
        return orig(list, actor);
    }
    orig(list, actor);
};
HkTrampoline registerActorHook = [](TrampolineStatic(), void* list, void* actor) -> void {
    makeRoom(list, "actors");
    if (spawn::isMaking()) {
        spawn::OwnEntry own(list, false);
        return orig(list, actor);
    }
    orig(list, actor);
};
HkTrampoline registerLayoutHook = [](TrampolineStatic(), void* list, void* layout) -> void {
    makeRoom(list, "layouts");
    orig(list, layout);
};
HkTrampoline registerLayoutDrawHook = [](TrampolineStatic(), void* list, void* layout) -> void {
    makeRoom(list, "drawn layouts");
    orig(list, layout);
};
HkTrampoline registerUserHook = [](TrampolineStatic(), void* list, void* user) -> void {
    makeRoom(list, "others");
    orig(list, user);
};

int playerPort(int player) { return portOf(player); }
bool isP2Playing() { return sP2InPlay; }
int playerIndex(const void* actor) { return isP2(actor); }
int runningPlayer() { return sContext; }
void* playerActor(int player) { return playerOf(player); }
const float* playerTrans(int player) { return (player ? sP2InPlay : !!sP1.actor) ? smoGetTrans(playerOf(player)) : nullptr; }
const void* smoSafeStringVtable() { return nerve(off::cSafeStringVtable); }

// ---- Mario 64's D-pad: the menu, and his caps ----
namespace {
    void drawIcon(hk::gfx::DebugRenderer* renderer, const hk::gfx::TextureHandle& texture, int which, bool isGrey, float x, float y, float size, u32 color) {
        float u0, v0, u1, v1, h = size / 2;
        icons::uv(which, isGrey, &u0, &v0, &u1, &v1);
        renderer->bindTexture(texture);
        renderer->drawQuad({ { x - h, y - h }, { u0, v0 }, color }, { { x + h, y - h }, { u1, v0 }, color }, { { x + h, y + h }, { u1, v1 }, color },
            { { x - h, y + h }, { u0, v1 }, color });
        renderer->bindDefaultTexture();
    }
    // at the bottom left of his part of the screen
    void drawCaps(hk::gfx::DebugRenderer* renderer, int player, const mario64::Hud& hud) {
        hk::gfx::TextureHandle texture;
        if (!icons::get(renderer->getDevice(), &texture))
            return;
        constexpr float cStep = 66, cDisk = 30, cIcon = 54;
        // colours are ABGR: the dark disk behind each icon; gold behind a cap that is on, with a bright rim
        constexpr u32 cDiskColor = 0x90000000, cGold = 0xe020b0f0, cOutline = 0xff60f0ff, cLockedTint = 0xffc0c0c0, cWhite = 0xffffffff;
        float x = !player ? 104 : sSplit ? (sHorizontal ? 104 : 744) : 1176;
        float y = sSplit && sHorizontal && !player ? 250 : 590;
        struct {
            int icon;
            float x, y;
            unsigned cap;
        } const slots[] = { { icons::Settings, 0, -1, 0 }, { icons::Wing, -1, 0, 1 }, { icons::Metal, 1, 0, 2 }, { icons::Vanish, 0, 1, 4 } };
        renderer->drawDisk({ { x, y }, { 0, 0 }, cDiskColor }, cDisk + 4, 32);
        drawIcon(renderer, texture, icons::DPad, false, x, y, cIcon + 6, cWhite);
        for (const auto& slot : slots) {
            if (slot.cap == 4 && !hud.vanishSlot)
                continue;
            float atX = x + slot.x * cStep, atY = y + slot.y * cStep;
            bool isOn = slot.cap ? (hud.caps & slot.cap) != 0 : menu::hasPad(player), isLocked = slot.cap && (hud.locked & slot.cap);
            renderer->drawDisk({ { atX, atY }, { 0, 0 }, isOn ? cGold : cDiskColor }, cDisk, 32);
            if (isOn)
                renderer->drawCircle({ { atX, atY }, { 0, 0 }, cOutline }, cDisk + 1, 3.0f, 32);
            drawIcon(renderer, texture, slot.icon, isLocked, atX, atY, slot.icon == icons::Settings ? cIcon - 14 : cIcon, isLocked ? cLockedTint : cWhite);
        }
    }
}

// ---- the menu, and what player 2 should know ----
HkTrampoline drawMainHook = [](TrampolineStatic(), GameSystem* gameSystem) -> void {
    sFrame++;
    sFastFrame = gSettings.fast;
    updateSpeed();
    orig(gameSystem);
    if (++sStageFrames > 5) {                               // no stage, or it is paused or ending
        menu::close();
        return;
    }
    const char* text = nullptr;
    if (sSeparate && sP2.actor && !sP2InPlay)
        text = sRespawnWait > 0 || sP2Port < 0 ? "P2  ..." : "P2  press A";
    else if (sP2InPlay && (sP2Port < 0 || !smoIsPadConnected(sP2Port)))
        text = "P2  no controller";
    else if (sP2InPlay && sBubbles[1].on)
        text = sBubbles[1].isAway ? "P2  press A" : "P2  A up, B down, hold Y: to player 1";
    const char* textP1 = !sP2InPlay || !sBubbles[0].on ? nullptr : sBubbles[0].isAway ? "P1  press A" : "P1  A up, B down, hold Y: to player 2";
    char spawnTexts[2][80];
    for (int i = 0; i < 2; i++)
        if (const char* spawnText = spawn::text(i); spawnText && !(i ? text : textP1)) {
            snprintf(spawnTexts[i], sizeof(spawnTexts[i]), "P%d  %s", i + 1, spawnText);
            (i ? text : textP1) = spawnTexts[i];
        }
    bool hasMoonText = sMoonTextFrames[0] > 0 || sMoonTextFrames[1] > 0;
    bool hasNames = sP2GaugeShown && !sSplit;               // the gauges are side by side: whose is whose
    mario64::Hud huds[2] = {};
    for (int i = 0; i < 2; i++)
        if (sStageFrames <= 2 && (!i || sP2InPlay))         // (not behind the pause menu)
            huds[i] = mario64::hud(i);
    if (!text && !textP1 && !hasNames && !hasMoonText && !menu::isOpen() && !huds[0].show && !huds[1].show)
        return;
    auto* drawContext = Application::instance()->mDrawSystemInfo->drawContext;
    auto* renderer = hk::gfx::DebugRenderer::instance();
    renderer->clear();
    renderer->begin(drawContext->getCommandBuffer()->ToData()->pNvnCommandBuffer);
    renderer->setResolution({ 1280, 720 });
    for (int i = 0; i < 2; i++)
        if (huds[i].show)
            drawCaps(renderer, i, huds[i]);
    if (text) {
        float x = sSplit && !sHorizontal ? 670 : 30;        // on his side
        if (huds[sSplit].show || (!sSplit && huds[1].show))
            x += 180;
        ui::box(renderer, x, 640, ui::width(text, 22) + 36, 44, ui::cPanel, 16);
        ui::text(renderer, x + 18, 662, 22, text, ui::cWhite);
    }
    if (textP1) {
        float y = sSplit && sHorizontal ? 300 : 640;
        ui::box(renderer, 30, y, ui::width(textP1, 22) + 36, 44, ui::cPanel, 16);
        ui::text(renderer, 48, y + 22, 22, textP1, ui::cWhite);
    }
    for (int i = 0; i < 2; i++) {
        if (sMoonTextFrames[i] <= 0)
            continue;
        sMoonTextFrames[i]--;
        int side = 1 - i;                                   // split: it tells the other player
        float x = sSplit && !sHorizontal ? 30 + 640 * side : 30;
        float y = sSplit && sHorizontal ? 250 + 340 * side : 590 - 60 * (sSplit ? 0 : i);
        if (huds[sSplit ? side : 0].show)
            x += 180;
        const char* moonText = i ? "Player 2 got a Moon!" : "Player 1 got a Moon!";
        ui::box(renderer, x, y, ui::width(moonText, 22) + 58, 44, ui::cPanel, 16);
        ui::disk(renderer, x + 22, y + 22, 7, ui::cPlayers[i]);
        ui::text(renderer, x + 40, y + 22, 22, moonText, ui::cWhite);
    }
    for (int i = 0; i < 2 && hasNames; i++) {
        const float* trans = &field<float>(sGauges[i], off::cLifeTrans);
        ui::text(renderer, 640 + trans[0], 360 - trans[1] + 62, 20, i ? "P2" : "P1", ui::cWhite, ui::Center);
    }
    menu::draw(renderer);
    renderer->end();
};

extern "C" void hkMain() {
    menu::installHooks();
    characters::installHooks();
    wardrobe::installHooks();
    voice::installHooks();
    mario64::installHooks();
    spawn::installHooks();
    duet::installHooks();
    addCoinHook.installAtSym<"_ZN16GameDataFunction7addCoinE20GameDataHolderWriteri">();
    recoveryHook.installAtSym<"_ZN16GameDataFunction14recoveryPlayerEPKN2al9LiveActorE">();
    pipeHook.installAtSym<"_ZN5Dokan12attackSensorEPN2al9HitSensorES2_">();
    lifeAppearHook.installAtSym<"_ZN11CounterLife6appearEv">();
    lifeWaitHook.installAtSym<"_ZN11CounterLife7exeWaitEv">();
    stageInitHook.installAtSym<"_ZN10StageScene4initERKN2al13SceneInitInfoE">();
    stageDeleteHook.installAtSym<"_ZN10StageSceneD1Ev">();
    stageControlHook.installAtSym<"_ZN10StageScene7controlEv">();
    demoPlayerInitHook.installAtSym<"_ZN10DemoPlayer4initERKN2al13ActorInitInfoE">();
    demoCapInitHook.installAtSym<"_ZN13DemoPlayerCap4initERKN2al13ActorInitInfoE">();
    costumeNameHook.installAtSym<"_ZN16GameDataFunction25getCurrentCostumeTypeNameE22GameDataHolderAccessor">();
    capNameHook.installAtSym<"_ZN16GameDataFunction21getCurrentCapTypeNameE22GameDataHolderAccessor">();
    initPlayerHook.installAtSym<"_ZN19PlayerActorHakoniwa10initPlayerERKN2al13ActorInitInfoERK14PlayerInitInfo">();
    registerPlayerHook.installAtSym<"_ZN2al12PlayerHolder14registerPlayerEPNS_9LiveActorEPNS_15PadRumbleKeeperE">();
    requestStartHackHook.installAtSym<"_ZN2rs21requestStageStartHackEPKN2al9LiveActorEPNS0_9HitSensorEPK13CapTargetInfoPS1_">();
    bubbleInitHook.installAtSym<"_ZN6Bubble4initERKN2al13ActorInitInfoE">();
    koopaInitHook.installAtSym<"_ZN5Koopa4initERKN2al13ActorInitInfoE">();
    koopaAppearHook.installAtSym<"_ZN5Koopa6appearEv">();
    warpStartHook.installAtSym<"_ZN19StageSceneStateWarp12tryStartWarpEv">();
    warpEndHook.installAtSym<"_ZN19StageSceneStateWarp10exeEndWarpEv">();
    invalidLifeRecoveryHook.installAtSym<"_ZNK16PlayerHackKeeper25isHackInvalidLifeRecoveryEv">();
    endHackStartDemoHook.installAtSym<"_ZN16PlayerHackKeeper16endHackStartDemoEPN2al9LiveActorE">();
    ceremonyInitHook.installAtSym<"_ZN17PaulineAtCeremony4initERKN2al13ActorInitInfoE">();
    cookatielStartHook.installAtSym<"_ZN9BossMagma12exeStartDemoEv">();
    cookatielDeadStartHook.installAtSym<"_ZN2rs29sendMsgBossMagmaDeadDemoStartEPN2al9HitSensorES2_">();
    cookatielDeadEndHook.installAtSym<"_ZN2rs27sendMsgBossMagmaDeadDemoEndEPN2al9HitSensorES2_RKN4sead7Vector3IfEE">();
    forceHackHook.installAtSym<"_ZN16PlayerHackKeeper26executeForceHackStageStartEPN2al9HitSensorEP14IUsePlayerHack">();
    initAfterPlacementHook.installAtSym<"_ZN19PlayerActorHakoniwa18initAfterPlacementEv">();

    movementHook.installAtSym<"_ZN19PlayerActorHakoniwa8movementEv">();
    attackSensorHook.installAtSym<"_ZN19PlayerActorHakoniwa12attackSensorEPN2al9HitSensorES2_">();
    receiveMsgHook.installAtSym<"_ZN19PlayerActorHakoniwa10receiveMsgEPKN2al9SensorMsgEPNS0_9HitSensorES5_">();
    shadowLengthHook.installAtSym<"_ZN19PlayerActorHakoniwa27updateModelShadowDropLengthEv">();
    afterCapTargetHook.installAtSym<"_ZN19PlayerActorHakoniwa21executeAfterCapTargetEv">();
    capMovementHook.installAtSym<"_ZN7HackCap8movementEv">();
    capAttackSensorHook.installAtSym<"_ZN7HackCap12attackSensorEPN2al9HitSensorES2_">();
    capReceiveMsgHook.installAtSym<"_ZN7HackCap10receiveMsgEPKN2al9SensorMsgEPNS0_9HitSensorES5_">();

    releaseCarryHook.installAtSym<"_ZN17PlayerCarryKeeper21startCancelAndReleaseEv">();
    holdMtxHook.installAtSym<"_ZN2rs17calcPlayerHoldMtxEPN4sead8Matrix34IfEEPKN2al9HitSensorE">();
    sceneEndInitHook.installAtSym<"_ZN2al5Scene7endInitERKNS_13ActorInitInfoE">();

    judgeHook.installAtSym<"_ZN2rs20updateJudgeAndResultEP6IJudge">();
    updateColliderHook.installAtSym<"_ZN19PlayerActorHakoniwa14updateColliderEv">();
    startAnimHook.installAtSym<"_ZN14PlayerAnimator9startAnimERKN4sead14SafeStringBaseIcEE">();

    firstHackHook.installAtSym<"_ZN16PlayerHackKeeper28startHackStartDemoPuppetableEPN2al9LiveActorE">();
    isHackStartingHook.installAtSym<"_ZNK16PlayerHackKeeper21isActiveHackStartDemoEv">();
    addDemoActorHook.installAtSym<"_ZN2al12DemoDirector12addDemoActorEPNS_9LiveActorE">();
    addDemoActorsHook.installAtSym<"_ZN2al12DemoDirector24addDemoActorWithSubActorEPNS_9LiveActorE">();
    isDemoHook.installAtSym<"_ZN2rs12isActiveDemoEPKN2al9LiveActorE">();
    isSceneDemoHook.installAtSym<"_ZN2rs12isActiveDemoEPKN2al5SceneE">();
    talkHook.installAtSym<"_ZN13EventDemoCtrl16tryStartTalkDemoEPN2al9LiveActorE">();
    talkNpcOnlyHook.installAtSym<"_ZN13EventDemoCtrl29tryStartTalkOnlyRequesterDemoEPN2al9LiveActorE">();
    talkHackHook.installAtSym<"_ZN13EventDemoCtrl24tryStartTalkKeepHackDemoEPN2al9LiveActorE">();
    talkCoinHook.installAtSym<"_ZN13EventDemoCtrl23tryStartTalkUseCoinDemoEPN2al9LiveActorE">();
    changeDemoHook.installAtSym<"_ZN10StageScene13tryChangeDemoEv">();
    eventFlowHook.installAtSym<"_ZN2rs15updateEventFlowEPN2al17EventFlowExecutorE">();
    demoPlayerActionHook.installAtSym<"_ZN2rs21startActionDemoPlayerEPKN2al9LiveActorEPKc">();
    playerPortHook.installAtSym<"_ZN2al23getPlayerControllerPortEi">();
    mainPortHook.installAtSym<"_ZN2al21getMainControllerPortEv">();
    talkWindowHook.installAtSym<"_ZN11TalkMessage7controlEv">();
    talkTextHook.installAtSym<"_ZN11TalkMessage11exeTextAnimEv">();
    talkPageHook.installAtSym<"_ZN11TalkMessage11exeIconWaitEv">();
    talkChoiceHook.installAtSym<"_ZN17CommonSelectParts9exeSelectEv">();
    talkIconHook.installAtSym<"_ZN21DecideIconLayoutParts7exeWaitEv">();
    titleLogoDemoHook.installAtSym<"_ZN2rs25requestStartDemoTitleLogoEPKN2al9LiveActorE">();
    endingDemoHook.installAtSym<"_ZN2rs26requestStartDemoGoToEndingEPN2al9LiveActorE">();
    area2DHook.installAtSym<"_ZNK23SwitchKeepOn2DAreaGroup19isExternalConditionEv">();
    areaNoPipe2DHook.installAtSym<"_ZNK36SwitchKeepOn2DExceptDokanInAreaGroup19isExternalConditionEv">();
    keepOnAreaHook.installAtSym<"_ZN2al21SwitchKeepOnAreaGroup6updateEPKNS_20SwitchAreaTargetInfoE">();
    onAreaHook.installAtSym<"_ZN2al17SwitchOnAreaGroup6updateEPKN4sead7Vector3IfEEi">();
    launcherCatchHook.installAtSym<"_ZN14BubbleLauncher8exeCatchEv">();
    launcherReadyHook.installAtSym<"_ZN14BubbleLauncher8exeReadyEv">();
    launcherShootHook.installAtSym<"_ZN14BubbleLauncher8exeShootEv">();
    on2DAreasHook.installAtSym<"_ZN2al14CameraDirector20validateCameraArea2DEv">();
    off2DAreasHook.installAtSym<"_ZN2al14CameraDirector22invalidateCameraArea2DEv">();
    allInAreaHook.installAtSym<"_ZN2al20isInAreaObjPlayerAllEPKNS_12PlayerHolderEPKc">();
    changeStageHook.installAtSym<"_ZN2rs18tryChangeNextStageEP14GameDataHolderPN2al5SceneE">();
    lifeReadHook.installAtSym<"_ZN18PlayerHitPointData4readERKN2al9ByamlIterE">();
    lifeWriteHook.installAtSym<"_ZN18PlayerHitPointData5writeEPN2al11ByamlWriterE">();
    shineMsgHook.installAtSym<"_ZN5Shine10receiveMsgEPKN2al9SensorMsgEPNS0_9HitSensorES5_">();
    shineGetHook.installAtSym<"_ZN5Shine18exeWaitRequestDemoEv">();
    seDirectorHook.installAtSym<"_ZN2al10SeDirector6updateEv">();
    seDistanceHook.installAtSym<"_ZNK2al7SeShape25calcDistToListenerFromPosEPKN4sead7Vector3IfEEPKNS_14IAudioListenerE">();
    seShapeHook.installAtSym<"_ZN2al7SeShape6updateEPKNS_14IAudioListenerEbb">();
    seSpeakerHook.installAtSym<"_ZN2al7SeShape16calcSpeakerParamEPNS_12SpeakerParamEPfS3_S3_S3_PKNS_14IAudioListenerEbPN4sead7Vector3IfEEPKNS_14SeResourceInfoEb">();
    seSpeakerPosHook.installAtSym<"_ZN2al7SeShape29calcSpeakerParamWithDirectPosEPNS_12SpeakerParamEPfS3_S3_S3_PKNS_14IAudioListenerEbPKN4sead7Vector3IfEEPS9_fPKNS_14SeResourceInfoEb">();
    registerModelHook.installAtSym<"_ZN2al30ExecutorListActorModelDrawBase18registerActorModelEPNS_9LiveActorE">();
    registerActorHook.installAtSym<"_ZN2al28ExecutorListActorExecuteBase13registerActorEPNS_9LiveActorE">();
    registerLayoutHook.installAtSym<"_ZN2al24ExecutorListLayoutUpdate14registerLayoutEPNS_11LayoutActorE">();
    registerLayoutDrawHook.installAtSym<"_ZN2al26ExecutorListLayoutDrawBase14registerLayoutEPNS_11LayoutActorE">();
    registerUserHook.installAtSym<"_ZN2al28ExecutorListIUseExecutorBase12registerUserEPNS_12IUseExecutorE">();
    lifeInitHook.installAtSym<"_ZN18PlayerHitPointData4initEv">();
    recoverMaxHook.installAtSym<"_ZN18PlayerHitPointData10recoverMaxEv">();
    gyroPoseHook.installAtSym<"_ZNK18ProjectCameraInput12calcGyroPoseEPN4sead7Vector3IfEES3_S3_">();
    arrowAlphaHook.installAtSym<"_ZN2rs20syncPlayerModelAlphaEPN2al9LiveActorE">();
    arrowUpdateHook.installAtSym<"_ZN19RouteGuideHeadArrow6updateERKN4sead7Vector3IfEES4_bb">();
    maxUpHook.installAtSym<"_ZN18PlayerHitPointData12getMaxUpItemEv">();
    isMaxUpHook.installAtSym<"_ZN16GameDataFunction27isPlayerHitPointMaxWithItemE22GameDataHolderAccessor">();
    gaugeCtorHook.installAtSym<"_ZN15CounterLifeCtrlC1ERKN2al14LayoutInitInfoEPKNS0_12PlayerHolderEPKNS0_17SubCameraRendererE">();
    gaugeAppearHook.installAtSym<"_ZN15CounterLifeCtrl6appearEv">();
    gaugeEndHook.installAtSym<"_ZN15CounterLifeCtrl3endEv">();
    gaugeKillHook.installAtSym<"_ZN15CounterLifeCtrl4killEv">();
    gaugeMaxUpHook.installAtSym<"_ZN15CounterLifeCtrl18tryStartDemoLifeUpEb">();
    gaugeUpdateHook.installAtSym<"_ZN16StageSceneLayout17updateLifeCounterEv">();
    targetTransHook.installAtSym<"_ZN21alCameraPoserFunction15calcTargetTransEPN4sead7Vector3IfEEPKN2al11CameraPoserE">();
    targetTransOffsetHook.installAtSym<"_ZN21alCameraPoserFunction25calcTargetTransWithOffsetEPN4sead7Vector3IfEEPKN2al11CameraPoserE">();
    cameraDistanceHook.installAtSym<"_ZNK22CameraPoserFollowLimit15calcDistanceRawEv">();

    sendMsgHook.installAtSym<"_ZN21alActorSensorFunction21sendMsgSensorToSensorERKN2al9SensorMsgEPNS0_9HitSensorES5_">();
    keeperAttackHook.installAtSym<"_ZN2al15HitSensorKeeper12attackSensorEv">();
    hackCapInitHook.installAtSym<"_ZN7HackCap4initERKN2al13ActorInitInfoE">();
    modelKeeperHook.installAtSym<"_ZN2al20initActorModelKeeperEPNS_9LiveActorERKNS_13ActorInitInfoEPKNS_13ActorResourceEi">();
    partsFixHook.installAtSym<"_ZN2al10PartsModel26initPartsFixFileNoRegisterEPNS_9LiveActorERKNS_13ActorInitInfoEPKcS7_S7_">();
    startHackHook.installAtSym<"_ZN7HackCap16sendMsgStartHackEPN2al9HitSensorE">();
    endHackHook.installAtSym<"_ZN16PlayerHackKeeper7endHackEPK12HackEndParam">();
    firstHackDemoHook.installAtSym<"_ZNK18DemoStateHackFirst20isEnableShowHackDemoEv">();
    endHackDemoHook.installAtSym<"_ZN2rs23requestEndDemoHackStartEPKN2al9LiveActorE">();

    portHook.installAtSym<"_ZNK19PlayerActorHakoniwa9getPortNoEv">();
    cameraResetHook.installAtSym<"_ZN19PlayerInputFunction20isTriggerCameraResetEPKN2al9LiveActorEi">();
    cameraResetHoldHook.installAtSym<"_ZN19PlayerInputFunction17isHoldCameraResetEPKN2al9LiveActorEii">();
    simpleCameraResetHook.installAtSym<"_ZNK2al17SimpleCameraInput14isTriggerResetEv">();
    singleJoyHook.installAtSym<"_ZN19PlayerInputFunction23isSeparatePlaySingleJoyEPKN2al9LiveActorEi">();
    triggerSubActionHook.installAtSym<"_ZN19PlayerInputFunction18isTriggerSubActionEPKN2al9LiveActorEi">();
    holdSubActionHook.installAtSym<"_ZN19PlayerInputFunction15isHoldSubActionEPKN2al9LiveActorEi">();
    releaseSubActionHook.installAtSym<"_ZN19PlayerInputFunction18isReleaseSubActionEPKN2al9LiveActorEi">();
    cameraStickHook.installAtSym<"_ZNK11PlayerInput17getStickCameraRawEv">();
    moveStickHook.installAtSym<"_ZN19PlayerInputFunction17getMoveInputStickEPKN2al9LiveActorEii">();
    cameraMoveHook.installAtSym<"_ZN19PlayerInputFunction18getCameraMoveInputEPKN2al9LiveActorEiib">();
    railCameraStartHook.installAtSym<"_ZN2al25CameraPoserRailMoveLookAt5startERKNS_15CameraStartInfoE">();
    railCameraUpdateHook.installAtSym<"_ZN2al25CameraPoserRailMoveLookAt6updateEv">();
    heartMsgHook.installAtSym<"_ZN10LifeUpItem10receiveMsgEPKN2al9SensorMsgEPNS0_9HitSensorES5_">();
    screenPosHook.installAtSym<"_ZN2al25calcScreenPosFromWorldPosEPN4sead7Vector2IfEEPKNS_10IUseCameraERKNS0_7Vector3IfEE">();
    balloonIconHook.installAtSym<"_ZN11BalloonIcon23updateTransAndCheckShowEv">();
    balloonEmoteHook.installAtSym<"_ZN12BalloonEmote23updateTransAndCheckShowEv">();
    balloonMessageHook.installAtSym<"_ZN2al14BalloonMessage11updateTransEv">();
    npcIconHook.installAtMainOffset(off::cNpcIconControl);
    uiDecideHook.installAtSym<"_ZN2rs17isTriggerUiDecideEPKN2al18IUseSceneObjHolderE">();
    npcBubbleHook.installAtMainOffset(off::cNpcBubbleControl);
    npcDirectorHook.installAtSym<"_ZN16NpcEventDirector7executeEv">();
    killNpcBalloonHook.installAtSym<"_ZN16NpcEventDirector29killAllBalloonForSnapShotModeEv">();
    npcRequestHook.installAtSym<"_ZN16NpcEventCtrlInfo25requestShowBalloonMessageERK19NpcEventBalloonInfo">();
    balloonNodeWaitHook.installAtSym<"_ZN27EventFlowNodeMessageBalloon7exeWaitEv">();
    balloonNodeScareHook.installAtSym<"_ZN27EventFlowNodeMessageBalloon8exeScareEv">();
    npcShownHook.installAtSym<"_ZN2rs31isSuccessNpcEventBalloonMessageEPKN2al9LiveActorE">();
    npcVoiceHook.installAtSym<"_ZN2rs36isPlayingNpcEventBalloonMessageVoiceEPKN2al9LiveActorE">();
    balloonOrderHook.installAtSym<"_ZN2al17BalloonOrderGroup6updateERKN4sead7Vector3IfEE">();
    balloonTurnHook.installAtSym<"_ZNK2al17BalloonOrderGroup21isEnableAppearBalloonEPKNS_9LiveActorE">();
    sequentialHook.installAtSym<"_ZN21TreasureBoxSequential7controlEv">();
    drawLayoutHook.installAtSym<"_ZN2al12LayoutKeeper4drawEv">();
    judgeDrawHook.installAtSym<"_ZNK2al21OcclusionCullingJudge4drawEPN3agl11DrawContextEPKNS1_14TextureSamplerEff">();
    judgeUpdateHook.installAtSym<"_ZN2al21OcclusionCullingJudge6updateEv">();
    seaHook.installAtSym<"_ZN2al20VastGridMeshDirector15preDrawGraphicsEPKNS_15SceneCameraInfoE">();
    aimCursorHook.installAtSym<"_ZN12AimingCursor8setTransERKN4sead7Vector2IfEE">();
    judgeDeadHook.installAtSym<"_ZNK15PlayerJudgeDead5judgeEv">();
    deathAreaHook.installAtSym<"_ZN19PlayerActorHakoniwa14checkDeathAreaEv">();
    startDemoHook.installAtSym<"_ZN19ProjectDemoDirector16requestStartDemoEPKcNS_8DemoTypeE">();
    endDemoHook.installAtSym<"_ZN19ProjectDemoDirector14requestEndDemoEPKcNS_8DemoTypeE">();

    hackDemoHook.installAtSym<"_ZN2rs25requestStartDemoHackStartEPN2al9LiveActorE">();
    hatMsgHook.installAtSym<"_ZN14KoopaCapPlayer10receiveMsgEPKN2al9SensorMsgEPNS0_9HitSensorES5_">();
    hatAttackHook.installAtSym<"_ZN14KoopaCapPlayer12attackSensorEPN2al9HitSensorES2_">();
    requestBindHook.installAtSym<"_ZN2rs17requestBindPlayerEPKN2al9LiveActorEPNS0_9HitSensorE">();
    createFlowerWatcherHook.installAtSym<"_ZN20RocketFlowerFunction40createRocketFlowerEquipWatcherIfNotExistEPKN2al9LiveActorERKNS0_13ActorInitInfoE">();
    flowerMsgHook.installAtSym<"_ZN12RocketFlower10receiveMsgEPKN2al9SensorMsgEPNS0_9HitSensorES5_">();
    flowerEquipHook.installAtSym<"_ZN20RocketFlowerFunction24requestEquipRocketFlowerEP12RocketFlowerPN2al9HitSensorE">();
    flowerWatcherMsgHook.installAtSym<"_ZN24RocketFlowerEquipWatcher10receiveMsgEPKN2al9SensorMsgEPNS0_9HitSensorES5_">();
    setEquipCurveHook.installAtSym<"_ZN2rs31setEquipmentCameraDistanceCurveEPN2al9LiveActorEPKNS0_19CameraDistanceCurveE">();
    resetEquipCurveHook.installAtSym<"_ZN2rs33resetEquipmentCameraDistanceCurveEPN2al9LiveActorE">();
    capEyesHook.installAtSym<"_ZN27PlayerCapManHeroEyesControl5startEv">();
    capEyesFastHook.installAtSym<"_ZN27PlayerCapManHeroEyesControl9fastStartEv">();
    actorMovementHook.installAtSym<"_ZN2al9LiveActor8movementEv">();
    motorcycleMovementHook.installAtSym<"_ZN10Motorcycle8movementEv">();
    tankKillHook.installAtSym<"_ZN4Tank4killEv">();
    tankReviveHook.installAtSym<"_ZN14TankReviveCtrl7controlEv">();
    onRideObjHook.installAtSym<"_ZN2al15onCameraRideObjEPKNS_9LiveActorE">();
    offRideObjHook.installAtSym<"_ZN2al16offCameraRideObjEPKNS_9LiveActorE">();
    directorStartBgmHook.installAtSym<"_ZN2al11BgmDirector8startBgmERKNS_17BgmPlayingRequestEb">();

    separatePlayHook.installAtSym<"_ZN2rs14isSeparatePlayEPKN2al18IUseSceneObjHolderE">();
    pauseAppearHook.installAtSym<"_ZN24StageSceneStatePauseMenu6appearEv">();
    pauseSetNormalHook.installAtSym<"_ZN24StageSceneStatePauseMenu9setNormalEv">();
    pauseWaitHook.installAtSym<"_ZN24StageSceneStatePauseMenu7exeWaitEv">();
    separateCameraHook.installAtSym<"_ZN16alCameraFunction18onSeparatePlayModeEPN2al10IUseCameraE">();
    cameraTargetHook.installAtSym<"_ZNK18PlayerCameraTarget9calcTransEPN4sead7Vector3IfEE">();
    cameraEndInitHook.installAtSym<"_ZN2al14CameraDirector7endInitEPKNS_12PlayerHolderE">();
    makeAreaCamerasHook.installAtSym<"_ZN2al18AreaCameraSwitcher31makeAllAreaCameraAfterPlacementEv">();
    createCameraHook.installAtSym<"_ZN2al14CameraDirector23createCameraFromFactoryEPKcPKNS_11PlacementIdES2_iRKN4sead8Matrix34IfEE">();
    cameraUpdateHook.installAtSym<"_ZN2al14CameraDirector6updateEv">();
    poseUpdateHook.installAtSym<"_ZN2al17CameraPoseUpdater6updateEv">();
    fovyHook.installAtSym<"_ZNK2al11CameraPoser13getFovyDegreeEv">();
    startCameraHook.installAtSym<"_ZN2al11startCameraEPKNS_10IUseCameraEPNS_12CameraTicketEi">();
    endCameraHook.installAtSym<"_ZN2al9endCameraEPKNS_10IUseCameraEPNS_12CameraTicketEib">();
    endCameraPoseHook.installAtSym<"_ZN2al27endCameraWithNextCameraPoseEPKNS_10IUseCameraEPNS_12CameraTicketEPKNS_14CameraPoseInfoEi">();
    setSubTargetHook.installAtSym<"_ZN2al18setCameraSubTargetEPNS_10IUseCameraEPNS_19CameraSubTargetBaseE">();
    targetHolderUpdateHook.installAtSym<"_ZN2al18CameraTargetHolder6updateEv">();
    targetUpdateHook.installAtSym<"_ZN18PlayerCameraTarget6updateEv">();
    targetGroundHook.installAtSym<"_ZNK18PlayerCameraTarget15isCollideGroundEv">();
    targetWaterHook.installAtSym<"_ZNK18PlayerCameraTarget9isInWaterEv">();
    poseUpdaterHook.installAtSym<"_ZNK2al14CameraDirector14getPoseUpdaterEi">();
    setHackNameHook.installAtSym<"_ZN20PlayerCameraFunction17setCameraHackNameEPN2al9LiveActorEPK11HackObjInfo">();
    resetHackNameHook.installAtSym<"_ZN20PlayerCameraFunction19resetCameraHackNameEPN2al9LiveActorE">();
    initTowerCameraHook.installAtSym<"_ZN2al23initTowerCameraWithSaveEPKNS_10IUseCameraEPKN4sead7Vector3IfEERKNS_13ActorInitInfoEPKc">();
    initBossCameraHook.installAtSym<"_ZN2al20initBossBattleCameraEPKNS_10IUseCameraEPKN4sead7Vector3IfEERKNS_13ActorInitInfoEPKc">();
    resetTowerRotateHook.installAtSym<"_ZN2al27resetTowerCameraInputRotateEPNS_12CameraTicketEfi">();
    setTargetHook.installAtSym<"_ZN2al15setCameraTargetEPNS_10IUseCameraEPNS_16CameraTargetBaseE">();
    resetTargetHook.installAtSym<"_ZN2al17resetCameraTargetEPNS_10IUseCameraEPNS_16CameraTargetBaseE">();
    setViewTargetHook.installAtSym<"_ZN2al19setViewCameraTargetEPNS_10IUseCameraEPNS_16CameraTargetBaseEi">();
    cameraSubHook.installAtSym<"_ZN9CameraSub7exeWaitEv">();

    stageDrawHook.installAtSym<"_ZNK10StageScene8drawMainEv">();
    drawMirrorHook.installAtSym<"_ZNK2al12ViewRenderer10drawMirrorEPN3agl11DrawContextEiPNS_15RenderVariablesE">();
    drawViewHook.installAtSym<"_ZNK2al12ViewRenderer8drawViewEiPNS_14DrawSystemInfoERKNS_10ProjectionERKN4sead6CameraEPKN3agl12RenderBufferERKNS6_8ViewportEbbb">();
    createBlockHook.installAtSym<"_ZN2al18createUniformBlockEPKNS_18UniformBlockLayoutEiPN4sead4HeapEi">();
    fillBlockHook.installAtSym<"_ZN2al18UniformBlockSetterC1EPNS_12UniformBlockEi">();
    updateActorShadowsHook.installAtSym<"_ZN2al22DepthShadowMapDirector13updateViewGpuEiPKN4sead6CameraEPKNS_10ProjectionE">();
    shadowPrePassHook.installAtSym<"_ZN2al14ShadowDirector17drawShadowPrePassEPN3agl11DrawContextEiPKNS1_17RenderTargetDepthES6_PKNS1_11TextureDataE">();
    actorShadowsHook.installAtSym<"_ZN2al22DepthShadowMapDirector19drawToShadowPrePassEPN3agl11DrawContextEiPNS_18GraphicsSystemInfoEPNS1_3sdw13ShadowPrePassEPKNS1_17RenderTargetDepthEPKNS1_11TextureDataEbbb">();
    updateSunShadowHook.installAtSym<"_ZN2al17DepthShadowDrawer17updateDepthShadowEiRKN4sead8Matrix34IfEERKNS1_8Matrix44IfEES5_S9_">();
    setupSunShadowHook.installAtSym<"_ZNK2al17DepthShadowDrawer16setupDepthShadowEi">();
    shadowFarHook.installAtSym<"_ZNK2al14ShadowDirector13getCurrentFarEv">();
    isOcclusionHook.installAtSym<"_ZNK2al29ModelOcclusionCullingDirector8isEnableEv">();
    listUpdateHook.installAtSym<"_ZN2al26ModelDisplayListController6updateEv">();
    meshDrawHook.installAtSym<"_ZNK2al10MeshDrawer4drawEPN3agl11DrawContextEPKN2nn3g3d10ViewVolumeEiiPNS_19ModelAdditionalInfoE">();
    zPassHook.installAtSym<"_ZNK2al19ModelOcclusionQuery13getZPassCountEv">();
    queryInitHook.installAtSym<"_ZN3agl4cull14OcclusionQuery10initializeEPN4sead4HeapE">();
    gpuAllocHook.installAtSym<"_ZN3agl15GPUMemBlockBase12allocBuffer_EmPN4sead4HeapEiNS_15MemoryAttributeE">();
    modelViewHook.installAtSym<"_ZN2al9ModelCtrl8calcViewEv">();
    sceneMovementHook.installAtSym<"_ZN2al5Scene8movementEv">();
    godRayOnHook.installAtSym<"_ZNK2al14GodRayDirector8isEnableEv">();
    lightStreakOnHook.installAtSym<"_ZNK2al19LightStreakDirector8isEnableEv">();
    flareOnHook.installAtSym<"_ZNK2al19FlareFilterDirector8isEnableEv">();
    subMeshHook.installAtSym<"_ZN2al17SubMeshRangeArray18updateSubMeshRangeERKN2nn3g3d10ViewVolumeERKNS2_8ShapeObjEi">();
    lodHook.installAtSym<"_ZN2al12ModelLodCtrl6updateEv">();
    worldAoHook.installAtSym<"_ZN2al15WorldAODirector11drawWorldAoEPN3agl11DrawContextEPKNS_18GraphicsSystemInfoEPNS1_3sdw13ShadowPrePassEPNS_12GBufferArrayE">();
    prepDrawHook.installAtSym<"_ZNK2al20ModelDrawDisplayList8prepDrawEPN3agl11DrawContextEPKNS_15MeshDrawerTableEPKPKNS_9ModelCtrlEii">();
    callDrawHook.installAtSym<"_ZNK2al20ModelDrawDisplayList8callDrawEPN3agl11DrawContextEPKNS_15MeshDrawerTableEPKPKNS_9ModelCtrlEii">();
    meshDepthHook.installAtSym<"_ZNK2al10MeshDrawer9drawDepthEPN3agl11DrawContextEPKN2nn3g3d10ViewVolumeEiib">();
    meshCullingHook.installAtSym<"_ZNK2al10MeshDrawer11drawCullingEPN3agl11DrawContextEPKN2nn3g3d10ViewVolumeEii">();
    judgeSphereHook.installAtSym<"_ZNK2al29SphereJudgeDistanceCalculator17calcJudgeDistanceEPKNS_9LiveActorE">();
    judgeBoxHook.installAtSym<"_ZNK2al34BoundingBoxJudgeDistanceCalculator17calcJudgeDistanceEPKNS_9LiveActorE">();
    ditherHook.installAtSym<"_ZN2al19ActorDitherAnimator7exeAutoEv">();
    playerDitherHook.installAtSym<"_ZN2al19ActorDitherAnimator6updateEv">();
    meshMaskHook.installAtSym<"_ZNK2al10MeshDrawer8drawMaskEPN3agl11DrawContextEiib">();
    farDitherHook.installAtSym<"_ZN2al25FarDistanceDitherAnimator6updateEv">();
    backHideHook.installAtSym<"_ZN2al22BackHideDitherAnimator6updateEv">();
    imomuDitherHook.installAtSym<"_ZN19ImomuDitherAnimator6updateEv">();
    nearCameraHideHook.installAtSym<"_ZN2al31switchShowHideModelIfNearCameraEPNS_9LiveActorEf">();
    cameraAlphaHook.installAtSym<"_ZN2al34updateModelAlphaMaskCameraDistanceEPNS_9LiveActorEffff">();
    railDrawerHook.installAtSym<"_ZN14RailDrawerEdge7controlEv">();
    rippleHook.installAtSym<"_ZN2al17RippleFixMapParts7controlEv">();
    animRateHook.installAtSym<"_ZN2al38ActorVariableFrameRateSkeletalAnimator11preMovementEPNS_9LiveActorE">();
    effectHook.installAtSym<"_ZN2al6Effect6updateEv">();
    godRayHook.installAtSym<"_ZNK2al14GodRayDirector4drawEPN3agl11DrawContextEiRKNS1_17RenderTargetDepthERKNS1_11TextureDataERKN4sead8Matrix34IfEERKNSA_8Matrix44IfEEPKNS_14SimpleModelEnvEPNS_15ExecuteDirectorE">();
    freeShadowsHook.installAtSym<"_ZNK2al22DepthShadowMapDirector18freeDepthShadowMapEv">();

    layoutPos3Hook.installAtSym<"_ZN2al25calcLayoutPosFromWorldPosEPN4sead7Vector3IfEEPKNS_10IUseCameraERKS2_">();
    layoutPos2Hook.installAtSym<"_ZN2al25calcLayoutPosFromWorldPosEPN4sead7Vector2IfEEPKNS_10IUseCameraERKNS0_7Vector3IfEE">();
    layoutPosViewHook.installAtSym<"_ZN2al25calcLayoutPosFromWorldPosEPN4sead7Vector3IfEEPKNS_15SceneCameraInfoERKS2_i">();
    layoutPos2ViewHook.installAtSym<"_ZN2al25calcLayoutPosFromWorldPosEPN4sead7Vector2IfEEPKNS_15SceneCameraInfoERKNS0_7Vector3IfEEi">();
    layoutPosScreenHook.installAtSym<"_ZN2al42calcLayoutPosFromWorldPosWithClampByScreenEPN4sead7Vector3IfEEPKNS_10IUseCameraERKS2_">();
    layoutPosRangeHook.installAtSym<"_ZN2al42calcLayoutPosFromWorldPosWithClampOutRangeEPN4sead7Vector3IfEEPKNS_15SceneCameraInfoERKS2_fi">();
    worldPosDistanceHook.installAtSym<"_ZN2al25calcWorldPosFromLayoutPosEPN4sead7Vector3IfEEPKNS_10IUseCameraERKNS0_7Vector2IfEEf">();
    worldPosDepthHook.installAtSym<"_ZN2al25calcWorldPosFromLayoutPosEPN4sead7Vector3IfEEPKNS_10IUseCameraERKNS0_7Vector2IfEERKS2_">();

    drawMainHook.installAtSym<"_ZN10GameSystem8drawMainEv">();
    hk::gfx::DebugRenderer::instance()->installHooks();
    log("2p: installed\n");
}
