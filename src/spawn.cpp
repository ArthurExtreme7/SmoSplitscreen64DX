// How the game makes enemies: the stage's file (StageData/...Map.szs) lists what stands where, with a "class" for each. When the stage
// is set up, ProjectActorFactory finds the class's function in its table, which makes the actor, and init() sets it up from its entry in
// the file (a "placement"). The table has every class in every stage, and an actor loads its own model: a T-Rex is only
// in the Cascade Kingdom because only that stage lists one.
// So that is what happens here, later: a placement of our own (spawn_data.inc) goes to the same function. The stage does some
// things once at the end of its setup, with all actors that it has then; make() does them for the new ones.
// Then Cappy is sent the way he goes when he has hit something that can be captured (HackCap::prepareLockOn), and the game
// does the rest.
#include "spawn.h"
#include "wardrobe.h"
#include "game.h"

#include "hk/hook/Trampoline.h"

#include <heap/seadHeap.h>

#include <cmath>
#include <cstring>

namespace {
    struct Kind {
        const char* capture;
        int placement, rotation;            // where they are in the data
        int firstPosition, positionNum;
        int mb;                             // its files and itself, at most
        int away;
        bool isReused;
        enum How { Cappy, Launcher, Forced } how;
    };
    struct Camera { int kind; const char* name; int at; };
    struct Position {
        int at;
        float offset[3];
    };
}
#include "spawn_data.inc"
static_assert(sizeof(cKinds) / sizeof(cKinds[0]) == spawn::cNum);

namespace {
    void virtualCall(void* object, size offset) { (*reinterpret_cast<void (***)(void*)>(object))[offset / 8](object); }

    constexpr size cActorInfoSize = 0x108, cLayoutInfoSize = 0x68;
    constexpr size cMB = 1 << 20;
    constexpr size cLeaveScene = 20 * cMB;                  // for the stage itself
    constexpr int cMaxEntries = 1024;
    constexpr int cMaxSpawns = 48, cMaxAlive = 5;           // in one stage, and at the same time
    constexpr int cMaxParts = 128, cVanishFrames = 8;
    constexpr int cReserveShadows = 32, cReserveMasks = 8;
    constexpr int cSettleFrames = 6, cTryFrames = 240, cLaunchFrames = 420, cLockFrames = 120, cTextFrames = 150;
    constexpr int cLoadFrames = 600;                        // at most, for the kingdom's files

    // what the stage's actors were created with; it is on the stack there
    alignas(16) u8 sInfo[cActorInfoSize];
    alignas(16) u8 sLayoutInfo[cLayoutInfoSize];
    alignas(16) u8 sFactory[0x40];
    void* sScene;
    void* sHeap;
    const void* sLoader;                                    // WorldResourceLoader

    struct PlacementInfo { const void *data, *node, *zoneData, *zoneNode; };
    PlacementInfo sInfos[sizeof(cKinds) / sizeof(cKinds[0])];

    struct Spawn {
        int kind;
        int first, last;                    // it and all its parts, in the scene's list of actors
        void* actor;                        // itself
        const void* nerve;                  // what it did at first
        u64 alive[cMaxParts / 64];          // which parts were there at first
        bool isCaptured, isBroken;
        int freeFrames;                     // since he left it
    } sSpawns[cMaxSpawns];
    int sSpawnNum;

    bool sIsMaking;
    int sMakingKind;
    struct { void* entry; bool isModel; } sEntries[cMaxEntries];
    int sEntryNum;

    struct Request {
        enum Step { None, Make, Capture, Wait } step;
        int kind, frames;
        Spawn* spawn;
        const char* text;
        int textFrames;
        bool isOld;                         // made earlier
        float trans[3];                     // where it is put
    } sRequests[2];

    void* kit() { return field<void*>(sScene, off::cSceneKit); }
    void* actors() { return field<void*>(kit(), off::cKitActors); }
    int& actorNum() { return field<s32>(actors(), off::cGroupNum); }
    void* actorAt(int i) { return field<void**>(actors(), off::cGroupArray)[i]; }

    void say(int player, const char* text) {
        sRequests[player].text = text;
        sRequests[player].textFrames = cTextFrames;
        log("2p: player %d, %s: %s\n", player + 1, spawn::cNames[sRequests[player].kind], text);
    }
    Spawn* spawnOf(const void* actor) {
        for (int i = 0; i < sSpawnNum && actor; i++)
            for (int k = sSpawns[i].first; k < sSpawns[i].last; k++)
                if (actorAt(k) == actor)
                    return &sSpawns[i];
        return nullptr;
    }
    // somebody is in it, or about to be
    bool isInUse(const Spawn& one, const spawn::Player& player) {
        if (sRequests[1 - player.index].spawn == &one)
            return true;
        for (int i = 0; i < 2; i++)
            if (void* hacked = spawn::hackedActor(i))
                if (spawnOf(hacked) == &one)
                    return true;
        return false;
    }

    spawn::Player sPlayers[2];                              // as of their last movement
    float sLava[2][3];                                      // where each one's Lava Bubble last was on lava
    bool sHasLava[2];

    const void* otherOne(int player) {
        const void* hacked = spawn::hackedActor(1 - player);
        return hacked ? hacked : sPlayers[1 - player].actor;
    }
    // beside the other one, at his height: he may be flying. If he has floor below him, there has to be some here too
    void findPlace(int player, const Kind& kind, float* trans, float* quat) {
        const void* other = otherOne(player);
        memcpy(trans, smoGetTrans(other), sizeof(float) * 3);
        memcpy(quat, smoGetQuat(other), sizeof(float) * 4);
        if (kind.how == Kind::Forced) {                     // Lava Bubbles go through each other, and anywhere else might not be lava
            if (sHasLava[1 - player])
                memcpy(trans, sLava[1 - player], sizeof(float) * 3);
            return;
        }
        const float x = 2 * (quat[0] * quat[2] + quat[3] * quat[1]), z = 1 - 2 * (quat[0] * quat[0] + quat[1] * quat[1]);
        const float length = sqrtf(x * x + z * z);
        const float front[2] = { length > 0.01f ? x / length : 0, length > 0.01f ? z / length : 1 };
        const void* collision = static_cast<const u8*>(sPlayers[player].actor) + off::cCollisionUser;
        const bool isSwimmer = !strncmp(kind.capture, "Pukupuku", 8) || !strcmp(kind.capture, "Hosui");
        const float up = isSwimmer ? 150 : 20;              // (those are where their middle is)
        constexpr float cRoom = 150, cUp = 120, cDown = 420;
        const float chest[3] = { trans[0], trans[1] + cUp, trans[2] }, down[3] = { 0, -cDown - cUp, 0 };
        const bool hasFloor = smoCheckStrikeArrow(collision, chest, down, nullptr, nullptr);
        const float ways[4][2] = { { front[1], -front[0] }, { -front[1], front[0] }, { -front[0], -front[1] }, { front[0], front[1] } };
        for (float away = kind.away; away >= 150; away *= 0.6f)
            for (const float* way : ways) {
                const float out[3] = { way[0] * (away + cRoom), 0, way[1] * (away + cRoom) };
                const float above[3] = { chest[0] + way[0] * away, chest[1], chest[2] + way[1] * away };
                float floor[3];
                if (smoCheckStrikeArrow(collision, chest, out, nullptr, nullptr))
                    continue;
                const bool isFloor = smoGetHitPosOnArrow(collision, floor, above, down, nullptr, nullptr);
                if (hasFloor && !isFloor)
                    continue;
                trans[0] = above[0];
                trans[1] = isFloor ? fmaxf(trans[1], floor[1] + up) : trans[1];
                trans[2] = above[2];
                return;
            }
        trans[1] += up;
    }

    size freeOf(void* heap) { return heap ? smoHeapMaxAllocatable(heap) : ~size(0); }
    // each kind of hit sensor has a list, and nothing checks whether it is full
    bool hasSensorRoom() {
        void* director = field<void*>(kit(), off::cKitSensors);
        for (int i = 0; i < off::cSensorGroups; i++) {
            void* group = field<void*>(director, 8 + i * 8);
            if (field<s32>(group, 4) + 48 > field<s32>(group, 0)) {
                log("2p: hit sensors %d: %d of %d\n", i, field<s32>(group, 4), field<s32>(group, 0));
                return false;
            }
        }
        return true;
    }
    // nullptr: there is room for it
    const char* whyNot(const Kind& kind) {
        const size need = kind.mb * cMB;
        // new files go into the kingdom's heap. The stage's own one is for them only where there is no kingdom: otherwise it has 512 KB
        void* worldHeap = smoGetWorldResourceHeap();
        const size scene = freeOf(sHeap), files = freeOf(worldHeap ? worldHeap : smoGetSceneResourceHeap());
        void* tickets = field<void*>(field<void*>(kit(), off::cKitCameraDirector), off::cCameraTickets);
        log("2p: room for an enemy: scene %d MB, %s files %d MB, %d of %d actors, %d of %d cameras, made %d\n", int(scene / cMB),
            worldHeap ? "kingdom" : "stage", int(files / cMB), actorNum(), field<s32>(actors(), off::cGroupMax), field<s32>(tickets, off::cTicketNum),
            field<s32>(tickets, off::cTicketMax), sSpawnNum);
        if (scene < need + cLeaveScene)
            return "Not enough memory left in this stage";
        if (files < need)
            return "Not enough memory left for its files";
        if (sSpawnNum >= cMaxSpawns)
            return "That was the last one in this stage";
        if (field<s32>(tickets, off::cTicketNum) + 24 >= field<s32>(tickets, off::cTicketMax))
            return "This stage has too many cameras";
        if (actorNum() + 96 >= field<s32>(actors(), off::cGroupMax))            // (clipping and models: as many as actors)
            return "This stage has too many objects";
        if (!hasSensorRoom())
            return "This stage has too many hit areas";
        return nullptr;
    }

    // At the end of the stage's setup the game notes which of its update and draw lists have something in them, and goes through those
    // only. In a stage without Chain Chomps nobody draws the list they are in: their shadow is there, and they are not
    void* sTables[32];
    int sTableNum;
    void refreshTables() {
        for (int i = 0; i < sTableNum; i++) {
            void** lists = field<void**>(sTables[i], off::cTableLists);
            void** active = field<void**>(sTables[i], off::cTableActive);
            int num = 0;
            for (int k = 0; k < field<s32>(sTables[i], off::cTableNum); k++)
                if (reinterpret_cast<bool (***)(void*)>(lists[k])[0][0x18 / 8](lists[k]))
                    active[num++] = lists[k];
            if (num != field<s32>(sTables[i], off::cTableActiveNum))
                log("2p: %s: %d lists instead of %d\n", field<const char*>(sTables[i], 8), num, field<s32>(sTables[i], off::cTableActiveNum));
            field<s32>(sTables[i], off::cTableActiveNum) = num;
        }
    }
    void noteTable(void* table) {
        for (int i = 0; i < sTableNum; i++)
            if (sTables[i] == table)
                return;
        if (sTableNum == sizeof(sTables) / sizeof(sTables[0]))
            return;
        // room for all of them
        void** active = new void*[field<s32>(table, off::cTableNum) + 1];
        memcpy(active, field<void**>(table, off::cTableActive), sizeof(void*) * field<s32>(table, off::cTableActiveNum));
        field<void**>(table, off::cTableActive) = active;
        sTables[sTableNum++] = table;
    }

    void* nerveKeeperOf(void* actor) { return (*reinterpret_cast<void* (***)(void*)>(actor))[0](actor); }

    Spawn* make(int kindIndex, const float* trans, const float* quat) {
        const Kind& kind = cKinds[kindIndex];
        for (int i = 0; i < kind.positionNum; i++) {
            const Position& position = cPositions[kind.firstPosition + i];
            for (int axis = 0; axis < 3; axis++)
                field<float>(sPlacements, position.at + axis * 8) = trans[axis] + position.offset[axis];
        }
        field<float>(sPlacements, kind.rotation + 8) = atan2f(2 * (quat[0] * quat[2] + quat[3] * quat[1]), 1 - 2 * (quat[0] * quat[0] + quat[1] * quat[1])) * 57.29578f;
        sInfos[kindIndex] = { sPlacements, sPlacements + kind.placement, nullptr, nullptr };

        smoWaitUpdateCalcView(kit());                       // two threads look through the actors until then
        void* cameras = field<void*>(kit(), off::cKitCameraDirector);
        void* tickets = field<void*>(cameras, off::cCameraTickets);
        const int first = actorNum(), firstTicket = field<s32>(tickets, off::cTicketNum);
        const size freeBefore = static_cast<sead::Heap*>(sHeap)->getFreeSize();

        void* heapBefore = smoSetCurrentHeap(sHeap);
        sIsMaking = true;
        sMakingKind = kindIndex;
        sEntryNum = 0;
        void* actor = smoCreatePlacementActor(sInfo, &sInfos[kindIndex]);
        const int last = actorNum();
        // what the end of the stage's setup does (LiveActorKit::endInit)
        void* graphics = field<void*>(kit(), off::cKitGraphics);
        for (int i = firstTicket; i < field<s32>(tickets, off::cTicketNum); i++)
            virtualCall(*field<void***>(tickets, 0)[i], 0x18);
        for (int i = first; i < last; i++) {
            virtualCall(actorAt(i), 0x10);                  // initAfterPlacement
            if (void* shadow = field<void*>(actorAt(i), off::cShadowKeeper))
                smoShadowAfterPlacement(shadow, graphics);
        }
        for (int i = 0; i < sEntryNum; i++)
            sEntries[i].isModel ? virtualCall(sEntries[i].entry, 0x10) : smoCreateExecutorTable(sEntries[i].entry);
        refreshTables();
        sIsMaking = false;
        smoSetCurrentHeap(heapBefore);
        if (void* materials = field<void*>(graphics, off::cGraphicsMaterials))
            field<bool>(materials, off::cMaterialsChanged) = true;
        if (void* lods = field<void*>(graphics, off::cGraphicsLods))
            field<bool>(lods, off::cLodsChanged) = true;

        log("2p: made %s (%p): actors %d to %d, %d entries, %d cameras, %d KB\n", spawn::cNames[kindIndex], actor, first, last, sEntryNum,
            field<s32>(tickets, off::cTicketNum) - firstTicket, int((freeBefore - static_cast<sead::Heap*>(sHeap)->getFreeSize()) / 1024));
        if (!actor)
            return nullptr;
        // solid parts that were there from the start wait for the end of the setup: once off and on again puts them into the stage
        for (int i = first; i < last; i++) {
            void* parts = field<void*>(actorAt(i), off::cCollisionParts);
            if (parts && !smoIsActorDead(actorAt(i)) && kind.how != Kind::Launcher) {
                smoCollisionPartsOff(parts);
                smoCollisionPartsOn(parts);
            }
        }
        if (kind.how == Kind::Launcher)                     // only for what comes out of it
            smoHideModel(actor);
        Spawn& one = sSpawns[sSpawnNum++];
        one = { kindIndex, first, last, actor };
        if (void* keeper = nerveKeeperOf(actor))
            one.nerve = smoGetCurrentNerve(keeper);
        for (int i = first; i < last && i - first < cMaxParts; i++)
            if (!smoIsActorDead(actorAt(i)))
                one.alive[(i - first) / 64] |= u64(1) << (i - first) % 64;
        return &one;
    }

    // out of the way, without the things that happen when it is defeated
    void remove(const Spawn& one) {
        for (int i = one.first; i < one.last; i++)          // (not the bill somebody is in, when its launcher goes)
            if (!smoIsActorDead(actorAt(i)) && actorAt(i) != spawn::hackedActor(0) && actorAt(i) != spawn::hackedActor(1))
                virtualCall(actorAt(i), 0x30);              // makeActorDead
    }
    // as it was when it was made, at another place. What an actor took from the stage's heap never comes back: so the enemy does
    void bringBack(Spawn& one, const float* trans, const float* quat) {
        remove(one);
        smoSetTrans(one.actor, trans);
        smoSetQuat(one.actor, quat);
        for (int i = one.first; i < one.last && i - one.first < cMaxParts; i++)
            if (one.alive[(i - one.first) / 64] >> (i - one.first) % 64 & 1 && smoIsActorDead(actorAt(i)))
                virtualCall(actorAt(i), 0x20);              // makeActorAlive
        if (one.nerve)
            smoSetNerve(one.actor, one.nerve);
        smoSetVelocityZero(one.actor);
        smoResetPosition(one.actor);
    }
    // once nobody is in it any more, it goes
    void updateVanishing() {
        for (int i = 0; i < sSpawnNum; i++) {
            Spawn& one = sSpawns[i];
            if (spawnOf(spawn::hackedActor(0)) == &one || spawnOf(spawn::hackedActor(1)) == &one) {
                one.isCaptured = true;
                one.freeFrames = 0;
            } else if (one.isCaptured && sRequests[0].spawn != &one && sRequests[1].spawn != &one && ++one.freeFrames >= cVanishFrames) {
                one.isCaptured = false;
                remove(one);
                log("2p: %s vanishes\n", spawn::cNames[one.kind]);
            }
        }
    }

    // one that nobody is in
    Spawn* findOld(int kind, const spawn::Player& player) {
        for (int i = sSpawnNum - 1; i >= 0; i--)
            if (sSpawns[i].kind == kind && cKinds[kind].isReused && !sSpawns[i].isBroken && !isInUse(sSpawns[i], player))
                return &sSpawns[i];
        return nullptr;
    }
    void removeOldest(const spawn::Player& player) {
        int alive = 0;
        for (int i = sSpawnNum - 1; i >= 0; i--)
            if (!smoIsActorDead(sSpawns[i].actor) && !isInUse(sSpawns[i], player) && ++alive >= cMaxAlive)
                remove(sSpawns[i]);
    }

    bool tryLockOn(const spawn::Player& player, const Spawn& one) {
        void* capSensor = field<void*>(player.hackCap, off::cCapLockOnSensor);
        for (int i = one.first; i < one.last; i++) {
            void* actor = actorAt(i);
            void* keeper = field<void*>(actor, off::cSensorKeeper);
            if (!keeper || smoIsActorDead(actor))
                continue;
            for (int k = 0; k < smoGetSensorNum(keeper); k++) {
                void* sensor = smoGetSensor(keeper, k);
                if (!smoSendCapStartLockOn(sensor, capSensor))
                    continue;
                if (cKinds[one.kind].how == Kind::Launcher) {   // it has flown on
                    float at[3], quat[4];
                    findPlace(player.index, cKinds[one.kind], at, quat);
                    smoSetTrans(actor, at);
                    smoSetQuat(actor, quat);
                    smoResetPosition(actor);
                }
                float trans[3];
                memcpy(trans, smoGetTrans(player.actor), sizeof(trans));
                trans[1] += 120;
                smoShowModel(player.hackCap);
                smoSetTrans(player.hackCap, trans);
                smoCapPrepareLockOn(player.hackCap, sensor);
                return true;
            }
        }
        return false;
    }
    // a launcher would go on shooting at him
    void finish(Request& request, bool isCaptured) {
        if (request.spawn && (!isCaptured || cKinds[request.kind].how == Kind::Launcher))
            remove(*request.spawn);
        request.step = Request::None;
        request.spawn = nullptr;
    }
    // one that came back, and cannot be captured: a new one
    bool tryAgain(Request& request) {
        if (!request.isOld)
            return false;
        log("2p: the old %s does not work, another one\n", spawn::cNames[request.kind]);
        request.spawn->isBroken = true;
        remove(*request.spawn);
        request.spawn = nullptr;
        request.isOld = false;
        request.step = Request::Make;
        request.frames = 0;
        return true;
    }
}

// when a stage starts to play
HkTrampoline loadWorldHook = [](TrampolineStatic(), void* loader, int world) -> bool {
    sLoader = loader;
    return orig(loader, world);
};

// An actor's cameras are set up from the stage's CameraParam.byml, which knows those that were placed there. Ours bring their own
HkTrampoline findCameraHook = [](TrampolineStatic(), const void* holder, const void** iter, const void* const* id, int type) -> bool {
    if (!sIsMaking)
        return orig(holder, iter, id, type);
    const char* name = static_cast<const char*>(id[1]);
    for (const Camera& camera : cCameras)
        if (camera.kind == sMakingKind && (name && camera.name ? !strcmp(name, camera.name) : name == camera.name)) {
            iter[0] = sPlacements;
            iter[1] = sPlacements + camera.at;
            return true;
        }
    return false;
};
// (the game cannot do without the settings: they say which kind of camera it is)
HkTrampoline createCameraHook = [](TrampolineStatic(), void* director, const char* kind, const void* id, const char* name, int type, const float* mtx) -> void* {
    return orig(director, !kind && sIsMaking ? cFollowCamera : kind, id, name, type, mtx);
};

HkTrampoline drawTableHook = [](TrampolineStatic(), void* table) -> void {
    orig(table);
    if (sScene)
        noteTable(table);
};
HkTrampoline updateTableHook = [](TrampolineStatic(), void* table) -> void {
    orig(table);
    if (sScene)
        noteTable(table);
};
// Ty-foo always has one, and Cappy has to knock it off first
HkTrampoline enemyCapHook = [](TrampolineStatic(), void* state, const void* info, const char* name) -> void {
    if (!sIsMaking)
        orig(state, info, name);
};

// People's speech bubbles: some of the enemies talk, with texts that only their own kingdom has
HkTrampoline popBalloonHook = [](TrampolineStatic(), void* ctrl, void* info) -> void {
    orig(ctrl, info);
    if (field<s32>(info, 0x10) == 0 && field<void*>(info, 0) && !field<void*>(info, 8))     // a message, whose, the text
        smoResetNpcBalloon(info);
};

namespace spawn {
    void installHooks() {
        drawTableHook.installAtSym<"_ZN2al22ExecuteTableHolderDraw23createExecutorListTableEv">();
        updateTableHook.installAtSym<"_ZN2al24ExecuteTableHolderUpdate23createExecutorListTableEv">();
        enemyCapHook.installAtSym<"_ZN19EnemyStateDamageCap14createEnemyCapERKN2al13ActorInitInfoEPKc">();
        popBalloonHook.installAtSym<"_ZN16NpcEventCtrlInfo14popBalloonInfoEP19NpcEventBalloonInfo">();
        loadWorldHook.installAtSym<"_ZN19WorldResourceLoader24requestLoadWorldResourceEi">();
        findCameraHook.installAtSym<"_ZNK2al20CameraResourceHolder20tryFindParamResourceEPNS_9ByamlIterEPKNS_14CameraTicketIdEi">();
        createCameraHook.installAtSym<"_ZN2al14CameraDirector23createCameraFromFactoryEPKcPKNS_11PlacementIdES2_iRKN4sead8Matrix34IfEE">();
    }
    bool isMaking() { return sIsMaking; }
    bool isOurs(const void* actor) { return sScene && spawnOf(actor); }
    bool isHarmless(int player, const void* sensor) {
        const Request& request = sRequests[player];
        return sScene && request.spawn && sensor && spawnOf(field<void*>(const_cast<void*>(sensor), off::cSensorHost)) == request.spawn;
    }
    const char* text(int player) { return sRequests[player].textFrames > 0 ? sRequests[player].text : nullptr; }
    void forget() {
        sScene = nullptr;
        sSpawnNum = 0;
        sTableNum = 0;
        sIsMaking = false;
        sRequests[0] = sRequests[1] = {};
    }

    void beforeEndInit(void* scene, const void* info) {
        forget();
        memcpy(sInfo, info, sizeof(sInfo));
        void*& layoutInfo = field<void*>(sInfo, off::cInfoLayout);
        if (layoutInfo) {
            memcpy(sLayoutInfo, layoutInfo, sizeof(sLayoutInfo));
            layoutInfo = sLayoutInfo;
        }
        smoProjectActorFactoryCtor(sFactory);
        field<void*>(sInfo, off::cInfoFactory) = sFactory;
        field<void*>(sInfo, off::cInfoViewIds) = nullptr;
        sHeap = smoGetCurrentHeap();
        sScene = scene;
        void* graphics = field<void*>(kit(), off::cKitGraphics);
        void* shadows = graphics ? field<void*>(graphics, off::cGraphicsShadows) : nullptr;
        if (!sHeap || !graphics) {
            sScene = nullptr;
            return;
        }
        if (void* maps = shadows ? field<void*>(shadows, off::cShadowMaps) : nullptr)
            field<s32>(maps, off::cShadowMapNum) += cReserveShadows;
        if (void* masks = shadows ? field<void*>(shadows, off::cShadowMasks) : nullptr)
            for (int i = 0; i < off::cShadowMaskNums; i++)
                field<s32>(masks, off::cShadowMaskNum + i * 4) += cReserveMasks;
    }

    int kindOf(const char* capture) {
        for (int i = 0; capture && i < cNum; i++)
            if (!strcmp(cKinds[i].capture, capture))
                return i;
        return -1;
    }
    void start(int player, int kind) {
        Request& request = sRequests[player];
        finish(request, false);                             // (he died on his way into the last one)
        if (!sScene || kind < 0)
            return;
        request.kind = kind;
        request.step = Request::Make;
        request.frames = 0;
        log("2p: player %d gets a %s too\n", player + 1, cNames[kind]);
    }
    bool isHolding(int player) { return sRequests[player].step == Request::Make || sRequests[player].step == Request::Capture; }

    void update(const Player& player) {
        Request& request = sRequests[player.index];
        sPlayers[player.index] = player;
        if (request.textFrames > 0)
            request.textFrames--;
        if (!sScene)
            return;
        if (request.step == Request::Wait && player.isCapturing) {
            log("2p: player %d is in %s\n", player.index + 1, cNames[request.kind]);
            finish(request, true);
            return;
        }
        if (request.step != Request::None && !player.isFree) {      // hurt, a cutscene...
            if (request.step == Request::Wait)
                putCapOn(player);
            finish(request, false);
            return;
        }
        switch (request.step) {
        case Request::None:
        case Request::Make:                                 // control() does that
            return;
        case Request::Capture: {
            const Kind& kind = cKinds[request.kind];
            if (kind.how == Kind::Cappy) {                  // there may be nothing below it
                smoSetTrans(request.spawn->actor, request.trans);
                smoSetVelocityZero(request.spawn->actor);
            }
            if (++request.frames < cSettleFrames)
                return;
            if (kind.how == Kind::Forced) {
                request.step = Request::Wait;
                request.frames = 0;
                smoSetTrans(request.spawn->actor, request.trans);
                smoSetVelocityZero(request.spawn->actor);
                captureBubble(player, request.spawn->actor);
                return;
            }
            if (tryLockOn(player, *request.spawn)) {
                request.step = Request::Wait;
                request.frames = 0;
            } else if (request.frames > (kind.how == Kind::Launcher ? cLaunchFrames : request.isOld ? cTryFrames / 2 : cTryFrames)) {
                if (tryAgain(request))
                    return;
                say(player.index, "The capture did not work");
                finish(request, false);
            }
            return;
        }
        case Request::Wait:
            if (++request.frames <= cLockFrames) {
                smoSetVelocityZero(player.actor);           // he is still above lava, or nothing
                return;
            }
            putCapOn(player);
            if (tryAgain(request))
                return;
            say(player.index, "The capture did not start");
            finish(request, false);
        }
    }

    void control(void* scene) {
        if (!sScene || scene != sScene)
            return;
        updateVanishing();
        for (int i = 0; i < 2; i++) {
            void* hacked = hackedActor(i);
            const int kind = hacked ? kindOf(captureOf(i)) : -1;
            if (kind < 0 || cKinds[kind].how != Kind::Forced) {
                sHasLava[i] = false;
            } else if (field<bool>(hacked, off::cBubbleOnWave) || smoIsOnFloorCode(hacked, "DamageFire")) {
                memcpy(sLava[i], smoGetTrans(hacked), sizeof(sLava[i]));
                sHasLava[i] = true;
            }
        }
        for (Request& request : sRequests) {
            if (request.step != Request::Make)
                continue;
            const int index = &request - sRequests;
            const Player& player = sPlayers[index];
            const Kind& kind = cKinds[request.kind];
            // The rest of the kingdom's files come in during play, from another thread. Nothing keeps two from loading at once.
            if (sLoader && !smoIsEndLoadWorldResource(sLoader)) {
                if (request.frames++ > cLoadFrames) {
                    request.step = Request::None;
                    continue;
                }
                if (request.frames == 1)
                    log("2p: player %d, %s: waits for the kingdom's files\n", index + 1, cNames[request.kind]);
                request.text = "The kingdom is still loading...";
                request.textFrames = 2;
                continue;
            }
            request.step = Request::None;
            float quat[4];
            float* trans = request.trans;
            findPlace(index, kind, trans, quat);
            bool isOld = false;
            Spawn* one = findOld(request.kind, player);
            if (one) {
                bringBack(*one, trans, quat);
                isOld = true;
                log("2p: the %s comes back\n", cNames[request.kind]);
            } else {
                removeOldest(player);
                if (const char* why = whyNot(kind)) {
                    say(index, why);
                    continue;
                }
                one = make(request.kind, trans, quat);
                if (!one) {
                    say(index, "The game does not make this one");
                    continue;
                }
            }
            putCapOn(player);
            request.spawn = one;
            request.step = Request::Capture;
            request.frames = 0;
            request.isOld = isOld;
        }
    }

    // The list looks empty while the actor is registered, so that the game makes a new entry for it.
    OwnEntry::OwnEntry(void* list, bool isModel)
        : list(list)
        , isModel(isModel)
        , num(field<s32>(list, off::cExecutorNum)) {
        field<void**>(list, off::cExecutorArray) += num;
        field<s32>(list, off::cExecutorNum) = 0;
    }
    OwnEntry::~OwnEntry() {
        void** entries = field<void**>(list, off::cExecutorArray);
        const int added = field<s32>(list, off::cExecutorNum);
        if (added && sEntryNum < cMaxEntries)               // (none needs nearly that many)
            sEntries[sEntryNum++] = { entries[0], isModel };
        field<void**>(list, off::cExecutorArray) = entries - num;
        field<s32>(list, off::cExecutorNum) = num + added;
    }
}
