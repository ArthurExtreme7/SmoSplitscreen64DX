// Super Mario 64's Mario (libsm64) as a character: what SM64-Odyssey was, for either player or both.
//
// PlayerActorHakoniwa::movement still runs for his player (sensors, camera, death areas), hidden and with its pad disabled. Then
// SM64 Mario's physics run at 30 Hz against the Odyssey collision around him, and the player is placed where he is. His mesh is
// drawn by an al::DynamicDrawActor with the SM64MarioVertexColor materials (LayeredFS romfs). Captures, cutscenes, pipes and
// 8-bit walls are Odyssey Mario's: SM64 Mario goes away, and comes back where they end.
//
// Everything that is his own is in Mario64, one for each player; `me` is the one whose code runs. main.cpp has the hooks that
// he shares with the rest of the mod, and calls in here. Needs the SM64 US ROM on the SD card: sd:/switch/smo-native/sm64.z64 or
// sd:/sm64.z64. Without it he is plain Odyssey Mario.
#include "mario64.h"
#include "../mario64_colors.h"
#include "../menu.h"
#include "../wardrobe.h"
#include "game.h"

#include "hk/hook/Trampoline.h"
#include "hk/svc/api.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" {
#include <libsm64.h>
void* sm64_malloc(size_t size);
void sm64_free(void* p);
}

void sm64_log(const char* fmt, ...) {
    char line[256];
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    if (n > 0)
        hk::svc::OutputDebugString(line, n < int(sizeof(line)) ? n : sizeof(line) - 1);
}

namespace {

    /* PlayerActorHakoniwa (1.0.0) */
    constexpr size_t cPlayerInput = 312;          // mInput
    constexpr size_t cPlayerHackCap = 328;        // mHackCap (Cappy)
    constexpr size_t cPlayerModelChanger = 352, cModelChangerShown = 0x41;   // PlayerModelChangerHakoniwa: what the game wants of the body
    constexpr size_t cPlayerModelHolder = 344;    // mModelHolder: +16 current entry, whose +152 is the body actor
    constexpr size_t cPlayerWaterFinder = 392;    // al::WaterSurfaceFinder* mWaterSurfaceFinder
    constexpr size_t cFinderFound = 8;            // WaterSurfaceFinder: bool mIsFoundSurface
    constexpr size_t cFinderSurfaceY = 0x14;      //   mSurface.position.y
    constexpr size_t cPlayerEquipment = 512;      // its PlayerEquipmentUser (PlayerInput at +24)
    constexpr size_t cPlayerCombo = 696;          // its ComboCounter
    constexpr size_t cPlayerDamageKeeper = 408;   // PlayerDamageKeeper*
    constexpr size_t cPlayerDimension = 0x120;    // the player's IUseDimension base
    constexpr size_t cKeeperInvalid = 0x10;       // PlayerDamageKeeper: bool mIsDamageInvalid, s32 mDamageInvalidCount
    constexpr size_t cKeeperInvalidCount = 0x14;
    // PlayerActorHakoniwa's nerve for "damaged with no life left" (exeDamage sets it): main + 0x1d78a00, found through
    // rs::isPlayerHack (main + 0x56f8f8)
    constexpr uintptr_t cNerveDeadOffset = 0x1d78a00, cAnchorOffset = 0x56f8f8;
    constexpr size_t cInputDisableCount = 148;    // PlayerInput: pad ignored while > 0 (flag at +152)
    constexpr size_t cInputDisabled = 152;
    constexpr size_t cIUseCollision = 56;         // al::LiveActor's IUseCollision base

    template <typename T>
    T& field(void* base, size_t offset) { return *reinterpret_cast<T*>(static_cast<uint8_t*>(base) + offset); }

    // game data and functions without an exported name, by their place in main
    uintptr_t mainBase() { return reinterpret_cast<uintptr_t>(&smo_isPlayerHack) - cAnchorOffset; }

    const char* const cRomPaths[] = { "sd:/switch/smo-native/sm64.z64", "sd:/sm64.z64" };
    // the same material with three lightings (libsm64/switch/material/mkmat2.py); the menu's Lighting switches
    //   0: the game's lighting   1: no sun   2: SM64's look (emissive, shaded here like the N64 does)
    constexpr int cNumVariants = 3;
    const char* const cArchives[cNumVariants] = { "SM64MarioVertexColor0", "SM64MarioVertexColor1", "SM64MarioVertexColor2" };
    constexpr size_t cIUseCamera = 48;            // al::LiveActor's IUseCamera base

    constexpr uint32_t ACT_FLAG_AIR = 0x00000800;
    constexpr uint32_t ACT_FLAG_ATTACKING = 0x00800000;
    constexpr uint32_t ACT_GROUND_POUND = 0x008008A9;
    constexpr uint32_t ACT_GROUND_POUND_LAND = 0x0080023C;
    constexpr uint32_t ACT_JUMP = 0x03000880;
    constexpr uint32_t ACT_DOUBLE_JUMP = 0x03000881;
    constexpr uint32_t ACT_TRIPLE_JUMP = 0x01000882;
    constexpr uint32_t ACT_LAVA_BOOST = 0x010208B7;
    constexpr uint32_t ACT_FLAG_SWIMMING = 0x00002000;
    constexpr uint32_t ACT_FLAG_HANGING = 0x00200000;
    constexpr uint32_t ACT_FLAG_ON_POLE = 0x00100000;
    constexpr uint32_t cActFlying = 0x10880899;         // ACT_FLYING (the wing cap)
    constexpr uint32_t cActFreefall = 0x0100088C;       // ACT_FREEFALL
    constexpr uint32_t ACT_TWIRLING = 0x108008A4;

    /* SM64 surface types and terrains (surface_terrains.h) */
    constexpr int16_t SURFACE_DEFAULT = 0x00, SURFACE_BURNING = 0x01, SURFACE_HANGABLE = 0x05;
    constexpr int16_t SURFACE_VERY_SLIPPERY = 0x13, SURFACE_SLIPPERY = 0x14, SURFACE_NOT_SLIPPERY = 0x15;
    constexpr int16_t SURFACE_SHALLOW_QUICKSAND = 0x21, SURFACE_ICE = 0x2E;
    constexpr uint16_t TERRAIN_GRASS = 0, TERRAIN_STONE = 1, TERRAIN_SNOW = 2, TERRAIN_SAND = 3, TERRAIN_SPOOKY = 4,
                       TERRAIN_WATER = 5, TERRAIN_SLIDE = 6;
    constexpr size_t cHitInfoPos = 0x74;          // al::HitInfo::collisionHitPos (after the 0x70-byte Triangle)
    constexpr uint32_t MARIO_NORMAL_CAP = 0x00000001;
    constexpr uint32_t MARIO_CAP_ON_HEAD = 0x00000010;
    constexpr uint32_t MARIO_METAL_CAP = 0x00000004;
    constexpr uint32_t MARIO_WING_CAP = 0x00000008;
    constexpr uint32_t MARIO_VANISH_CAP = 0x00000002;
    constexpr uint32_t ACT_PUTTING_ON_CAP = 0x0000133D;
    constexpr uint32_t ACT_PUNCHING = 0x00800380;
    constexpr uint32_t ACT_STAR_DANCE_WATER = 0x00001303, ACT_FALL_AFTER_STAR_GRAB = 0x00001904,
                       ACT_STAR_DANCE_NO_EXIT = 0x00001307;
    constexpr uint32_t ACT_CROUCHING = 0x0C008220, ACT_START_CROUCHING = 0x0C008221, ACT_CROUCH_SLIDE = 0x04808459;
    bool isStarDance(uint32_t a) {
        return a == ACT_STAR_DANCE_WATER || a == ACT_FALL_AFTER_STAR_GRAB || a == ACT_STAR_DANCE_NO_EXIT ||
               a == 0x00001302 /* ACT_STAR_DANCE_EXIT */;
    }
    constexpr uint32_t MARIO_CAP_IN_HAND = 0x00000020;

    /* ---- state */
    bool sReady, sFailed;                               // libsm64 is there; it cannot be (no ROM)
    // SM64 sounds (SOUND_ARG_LOAD in libsm64's audio_defines.h)
    constexpr int32_t soundArg(uint32_t bank, uint32_t play, uint32_t id, uint32_t pri, uint32_t f2) {
        return int32_t(bank << 28 | play << 24 | id << 16 | pri << 8 | f2 << 4 | 1);
    }
    constexpr int32_t cSoundPowerMeter = soundArg(7, 0, 0x0D, 0x00, 8);   // SOUND_MENU_POWER_METER
    constexpr int32_t cSoundHit = soundArg(0, 4, 0x44, 0xC0, 8);          // SOUND_ACTION_HIT
    constexpr size_t cActorAudioKeeper = 176, cAudioSeKeeper = 32;   // LiveActor: al::AudioKeeper*; it: al::SeKeeper*
    constexpr size_t cActorAudioUser = 16;         // LiveActor's al::IUseAudioKeeper
    constexpr size_t cSpinCapThrowType = 0x44, cSpinCapSpinAxis = 0x50;   // PlayerSpinCapAttack (setupAttackInfo)
    // Odyssey's moon gravity (PlayerConstMoon.byml against PlayerConst's defaults): jumps rise under 0.4 of 1.5
    // (JumpGravity), falls under 1.0 of 1.5 (GravityAir); same jump speeds and fall speed limit
    constexpr float cMoonGravityUp = 0.4f / 1.5f, cMoonGravityDown = 1.0f / 1.5f;
    constexpr size_t cPlayerConstHolder = 0x128, cMoonFlag = 0x148;   // PlayerActorHakoniwa: the IsMoon start flag
    constexpr size_t cActorSceneObjHolder = 32;    // LiveActor's al::IUseSceneObjHolder
    constexpr size_t cActorSensorKeeper = 0x98, cSensorType = 8, cSensorParent = 0x40;   // al::LiveActor, al::HitSensor
    // the special caps, by the D-pad (Left wing, Right metal, Down vanish). Limited (the menu's Limited caps): SM64's
    // times, and once one is used none can be until the next moon. Otherwise each direction toggles its cap, for good,
    // and they stack.
    constexpr uint32_t cSpecialCaps = MARIO_WING_CAP | MARIO_METAL_CAP | MARIO_VANISH_CAP;
    constexpr uint16_t cFullHealth = 0x880;             // 8 wedges of 0x100
    constexpr uint32_t ACT_GRABBED = 0x00020370, ACT_THROWN_FORWARD = 0x010208BD, ACT_MOVE_PUNCHING = 0x00800457;
    constexpr int cNoPad = mario64::cNoPad;

    // what the player's movement was this frame, decided before it and needed after it
    enum class Phase { Odyssey, Dying, Frozen, Normal };

    struct Mario64 {
        bool on;                                        // this player is Mario 64 in this stage
        void* actor;                                    // his PlayerActorHakoniwa
        void* input;                                    // its PlayerInput
        int port = -1;                                  // his controller for al::isPad..., or cNoPad
        bool hasMenu;                                   // the mod's menu has his pad
        Phase phase;
        bool throwing;                                  // this frame's X, or a shake, throws Cappy
        uint32_t throwAction;                           // out of this action

        int32_t id = -1;                                // libsm64's, -1: not there
        SM64MarioState state;
        float prevPos[3], curPos[3];                    // of the last two ticks
        float meshPos[3];                               // where he was when his mesh was made
        float heldMtx[12];                              // carried: how who holds him turns him
        bool isTurned;
        uint32_t frame, stompFrame;
        bool resetNeeded;                               // make him anew where Odyssey Mario is
        // SM64's health rules, Odyssey's life stays full. It outlives respawns, and resets with the stage
        uint16_t health = cFullHealth;
        uint32_t heal;                                  // heal counter to give (4 per wedge)
        bool fill;                                      // full health at once
        int prevWedges = -1;                            // health wedges last tick (-1: a new Mario)
        uint32_t deathTicks;                            // ticks in an SM64 death action
        bool dying;                                     // Odyssey's death runs: he stays as he fell
        uint32_t dyingFrames;
            uint32_t stuckTicks;
        float stuckPos[3];

        // for the next tick
        bool bounce, damage;
        int spring;                                     // a bouncy floor launches him: 1 small, 2 big
        float spinJump;                                 // a spin jump was asked for (hat trampolines): his upward speed
        bool starGrab;                                  // he starts SM64's star dance
        bool punch, capJump;
        bool throwPunch;                                // this punch throws Cappy: it picks nobody up

        // Cappy (X): the hidden Odyssey Mario throws him; touching him again gives an SM64 triple jump; a capture hands
        // the controls to Odyssey until it ends
        bool throwNow, capJumped, hacking;
        bool spinThrow;                                 // the next throw is Odyssey's spin throw (from SM64's twirl)
        uint32_t capAwayFrames;                         // frames Cappy has been off Mario's head
        uint32_t capStillFrames;                        // frames in a row Cappy has hardly moved
        bool capHovering;                               // Cappy hovers (not flying out, not coming back)
        float capPos[3];
        bool demoFrozen;                                // a demo without the player (a camera showing something): he waits
        bool demoMoves;                                 // ...that moved Odyssey Mario after all: Odyssey's until it ends
        bool shineGet;                                  // an ordinary moon's demo: he does SM64's star dance
        bool anyMoon;

        bool attackOn;                                  // the SpinAttack sensor is his fist or feet
        void* attackHits[16];                           // what this move hit already (one hit a move)
        uint32_t attackHitCount, attackAction;
        void* bodySensor;                               // the sender of his messages
        void* lastGroundSensor;
        bool groundBurning;
        float lastWaterLevel = -100000.0f;
        float touchVel[3];                              // his velocity for what he touches (60 Hz): on landing, still the fall's
        void* seKeeper;                                 // Odyssey Mario's sounds

        uint32_t capsOn;                                // the caps he should wear (SM64 flags)
        bool capsLocked;                                // limited: used one, waiting for a moon
        bool capChanged;                                // capsOn changed: put them on this tick
        int talkFrames;                                 // > 0: the sign of something to talk to or open is up for him, A is its
        bool ignoreJump;                                // A or B was for Odyssey (a sign, a text): no jump until both are let go
        bool prevA, vanishSpun;                         // the vanish cap's mid-air spin: A's last state, spun this jump
        bool moonKnown, moonWorld;                      // the Moon, the Dark Side or the Darker Side, or a moon-gravity stage

        const void* poleParts;                          // the pole he holds
        float pole[5];                                  // its axis x, base y, axis z, height, radius
        bool poleGrab;                                  // grab it this tick
        uint32_t poleCooldown;                          // ticks before he can grab again (he just jumped off)

        bool isHeld, isHeldHidden;                      // the other player carries him
        float palette[7][3];
        bool paletteOn;                                 // false: SM64's own colours
        int capColor;                                   // of cMario64Colors

        // drawing: one al::DynamicDrawActor for each lighting
        void* draws[cNumVariants];
        int variant, variantWait;                       // the menu's Lighting; frames the new one stays empty after a change
        bool isDrawn;                                   // this frame, at
        float drawPos[3];
        float light[3] = { 0.0f, 0.7071f, 0.7071f };    // towards the light, for variant 2
        float camFwd[3] = { 0, 0, 1 };                  // from his camera towards him (for the star dance's facing)
        float camRight[3] = { 1, 0, 0 }, camUp[3] = { 0, 1, 0 };   // for metal Mario's reflection
        float geoPos[9 * SM64_GEO_MAX_TRIANGLES], geoNormal[9 * SM64_GEO_MAX_TRIANGLES];
        float geoColor[9 * SM64_GEO_MAX_TRIANGLES], geoUv[6 * SM64_GEO_MAX_TRIANGLES];
        SM64MarioGeometryBuffers geo;
    } sMarios[2];
    Mario64* me = &sMarios[0];
    struct As {
        Mario64* before = me;
        explicit As(int player) { me = &sMarios[player]; }
        ~As() { me = before; }
    };

    // he is in the world himself (no capture, no cutscene)
    bool isOut(const Mario64& m) { return m.on && !m.hacking && m.id >= 0; }
    // the vanish cap: SM64 Mario (not a capture) wearing it
    bool vanishOn(const Mario64& m) { return isOut(m) && (m.state.flags & MARIO_VANISH_CAP); }
    Mario64* find(const void* actor) {
        for (Mario64& m : sMarios)
            if (m.on && actor && m.actor == actor)
                return &m;
        return nullptr;
    }
    Mario64* findInput(const void* input) {
        for (Mario64& m : sMarios)
            if (m.on && input && m.input == input)
                return &m;
        return nullptr;
    }
    // the controller was shaken, either half of it (al::JoyPadAccelPoseAnalyzer; PlayerInput has it for both at 0x78)
    bool isShaken(Mario64& m) { return m.input && m.port != cNoPad && smo_isSwingAnyHand(field<void*>(m.input, 0x78)); }
    // the one whose code the game runs now, if he is out
    Mario64* current() {
        Mario64& m = sMarios[runningPlayer()];
        return isOut(m) ? &m : nullptr;
    }
    bool pad(bool (*read)(int)) { return me->port != cNoPad && read(me->port); }
    // Bowser's hat: it punches instead of him, and Cappy stays under it
    bool wearsHat() {
        void* user = field<void*>(me->actor, cPlayerEquipment);
        return user && smo_isEquipmentNoCapThrow(user);
    }
    bool holdsCrouch() {                                // a sideways Joy-Con: SL, SR
        return pad(smo_isPadHoldZL) || pad(smo_isPadHoldZR) ||
               (pad(smo_isPadTypeJoySingle) && (pad(smo_isPadHoldL) || pad(smo_isPadHoldR)));
    }

    // an enemy: an actor with an enemy sensor (HitSensorType Enemy, EnemyBody, EnemyAttack or EnemySimple)
    bool isEnemyActor(const void* cactor) {
        void* actor = const_cast<void*>(cactor);
        if (!actor)
            return false;
        void* keeper = field<void*>(actor, cActorSensorKeeper);
        if (!keeper)
            return false;
        int32_t n = field<int32_t>(keeper, 4);
        void** sensors = field<void**>(keeper, 8);
        for (int32_t i = 0; i < n && sensors; i++) {
            uint32_t type = sensors[i] ? field<uint32_t>(sensors[i], cSensorType) : 0;
            if (type >= 8 && type <= 11)
                return true;
        }
        return false;
    }

    bool isMoonWorld(void* player) {
        void* consts = field<void*>(player, cPlayerConstHolder);
        if (consts && field<uint8_t>(consts, cMoonFlag))
            return true;                                // Odyssey Mario has moon gravity here too
        void* acc = nullptr;
        smo_makeGameDataAccessor(&acc, static_cast<uint8_t*>(player) + cActorSceneObjHolder);
        if (!acc)
            return false;
        const char* name = smo_getWorldDevelopName(acc, smo_getCurrentWorldId(acc));
        return name && (!strcmp(name, "Moon") || !strcmp(name, "Special1") || !strcmp(name, "Special2"));
    }

    void libsm64Log(const char* msg) { sm64_log("sm64: %s", msg); }

    uint8_t* readRom(int64_t* size) {
        static bool mounted = false;
        if (!mounted) {
            uint32_t rc = nn_MountSdCardForDebug("sd");
            if (rc != 0)
                sm64_log("sm64: could not mount the SD card (%#x)", rc);
            mounted = true;
        }
        for (const char* path : cRomPaths) {
            SmoFileHandle f;
            if (nn_OpenFile(&f, path, 1) != 0)
                continue;
            uint8_t* rom = nullptr;
            if (nn_GetFileSize(size, f) == 0 && *size > 0 && (rom = static_cast<uint8_t*>(sm64_malloc(*size)))) {
                if (nn_ReadFile(f, 0, rom, *size) != 0) {
                    sm64_free(rom);
                    rom = nullptr;
                }
            }
            nn_CloseFile(f);
            if (rom) {
                sm64_log("sm64: ROM %s (%lld bytes)", path, (long long)*size);
                return rom;
            }
        }
        sm64_log("sm64: no SM64 ROM at %s or %s", cRomPaths[0], cRomPaths[1]);
        return nullptr;
    }

    bool setup() {
        if (sReady || sFailed)
            return sReady;
        int64_t size = 0;
        uint8_t* rom = readRom(&size);
        static uint8_t* texture = static_cast<uint8_t*>(sm64_malloc(4 * SM64_TEXTURE_WIDTH * SM64_TEXTURE_HEIGHT));
        if (!rom || !texture) {
            sm64_free(rom);
            sFailed = true;
            return false;
        }
        sm64_register_debug_print_function(libsm64Log);
        sm64_global_init(rom, texture);
        sm64_register_debug_print_function(nullptr);    // libsm64 logs every sound request
        sm64_audio_start(rom);
        sm64_free(rom);                                      // both inits copy what they keep
        sm64_log("sm64: libsm64 ready");
        sReady = true;
        return true;
    }

    bool onGround(uint32_t a) { return !(a & (ACT_FLAG_AIR | ACT_FLAG_SWIMMING | ACT_FLAG_HANGING)); }

    /* ---- Odyssey collision around a point -> libsm64 surfaces */
    constexpr uint32_t cMaxSurf = 2048, cArrowSurf = 128;   // the last ones are for the arrows (floors)
    SM64Surface sSurf[cMaxSurf];
    const void* sSurfPrism[cMaxSurf];
    const void* sSurfParts[cMaxSurf];
    uint32_t sNumSurf;
    float sGatherPos[3];                            // Mario's position for this gather
    bool sGatherGround;                             // and whether he stands

    bool startsWith(const char* s, const char* prefix) { return s && strncmp(s, prefix, strlen(prefix)) == 0; }
    bool equals(const char* s, const char* name) { return s && strcmp(s, name) == 0; }

    // sm64_set_mario_palette: overalls, shirt, gloves, shoes, skin, hair, cap
    constexpr int cSm64Colors[7] = { 0x0000ff, 0xff0000, 0xffffff, 0x721c0e, 0xfec179, 0x730600, 0xff0000 };

    // suit and hat are colours of his wardrobe: the first for the overalls, the second for the cap and the sleeves
    void setOutfit(const char* suit, const char* hat) {
        int overalls = mario64Color(suit), cap = mario64Color(hat);
        overalls = overalls < 0 ? cMario64Overalls : overalls;
        me->capColor = cap = cap < 0 ? cMario64Cap : cap;
        me->paletteOn = overalls != cMario64Overalls || cap != cMario64Cap;
        for (int k = 0; k < 7; k++) {
            int c = k == 0 ? cMario64Colors[overalls].rgb : k == 1 || k == 6 ? cMario64Colors[cap].rgb : cSm64Colors[k];
            for (int j = 0; j < 3; j++)
                me->palette[k][j] = float((c >> (16 - 8 * j)) & 0xff) / 255.0f;
        }
    }

    // Odyssey's collision codes (SystemData/CollisionAttributeList) as SM64 surface types and terrains: the terrain
    // picks his footstep sounds (and SM64's sand and snow landings), the type ice, slides, lava, quicksand and the
    // ceilings he can hang from
    void classify(const void* tri, SM64Surface& s) {
        const char* mat = smo_getMaterialCodeName(tri);
        const char* floor = smo_getFloorCodeName(tri);
        const char* wall = smo_getWallCodeName(tri);
        s.type = SURFACE_DEFAULT;
        s.terrain = TERRAIN_STONE;
        if (startsWith(mat, "Sand") || equals(mat, "Salt"))
            s.terrain = TERRAIN_SAND;
        else if (startsWith(mat, "Snow"))
            s.terrain = TERRAIN_SNOW;
        else if (startsWith(mat, "Lawn") || startsWith(mat, "Soil") || startsWith(mat, "Flower") || equals(mat, "Ground"))
            s.terrain = TERRAIN_GRASS;
        else if (startsWith(mat, "Wood") || equals(mat, "SqueakWood") || equals(mat, "Tatami") || equals(mat, "Bed") ||
                 equals(mat, "Carpet") || equals(mat, "Chair"))
            s.terrain = TERRAIN_SPOOKY;                 // SM64's wooden floors
        else if (equals(mat, "Puddle") || equals(mat, "Shallow") || equals(floor, "Shallow"))
            s.terrain = TERRAIN_WATER;

        if (equals(floor, "Ice") || equals(floor, "Skate")) {
            s.type = SURFACE_ICE;
            if (s.terrain == TERRAIN_STONE)
                s.terrain = TERRAIN_SNOW;
        } else if (equals(floor, "Slide")) {
            s.type = SURFACE_VERY_SLIPPERY;
            s.terrain = TERRAIN_SLIDE;
        } else if (equals(floor, "Slip")) {
            s.type = SURFACE_SLIPPERY;
        } else if (equals(floor, "ClimbSlope")) {
            s.type = SURFACE_NOT_SLIPPERY;
        } else if (equals(floor, "DamageFire") || equals(floor, "Poison") || equals(floor, "PoisonWater") ||
                   startsWith(mat, "Lava")) {
            s.type = SURFACE_BURNING;                   // SM64's lava boost
        } else if (equals(floor, "SandSink")) {
            s.type = SURFACE_SHALLOW_QUICKSAND;
        }
        if (equals(floor, "GrabCeil") || equals(wall, "GrabCeil"))
            s.type = SURFACE_HANGABLE;                  // hold A under it
    }

    /* ---- the ground under SM64 Mario, by Odyssey's collision */
    struct Ground {
        void* sensor;                               // the floor's actor, for messages
        int spring;                                 // a "Jump" floor: 1 small, 2 big
        bool burning;
    };

    // the highest floor between 60 units above and 100 below pos; moves pos with it if the floor is moving
    Ground findGround(const void* coll, float* carryPos, float* carryYaw) {
        Ground g = {};
        float start[3] = { carryPos[0], carryPos[1] + 60.0f, carryPos[2] }, dir[3] = { 0, -160.0f, 0 };
        smo_checkStrikeArrow(coll, start, dir, nullptr, nullptr);
        uint32_t n = smo_getStrikeArrowInfoNum(coll);
        void* best = nullptr;
        float bestY = -1e30f;
        for (uint32_t i = 0; i < n; i++) {
            void* hit = smo_getStrikeArrowInfo(coll, i);
            float y = field<float>(hit, cHitInfoPos + 4);
            if (y > bestY) {
                bestY = y;
                best = hit;
            }
        }
        if (!best)
            return g;
        g.sensor = smo_triGetSensor(best);
        const char* floor = smo_getFloorCodeName(best);
        g.spring = equals(floor, "Jump") ? 2 : equals(floor, "JumpSmall") ? 1 : 0;
        g.burning = equals(floor, "DamageFire") || equals(floor, "Poison") || equals(floor, "PoisonWater") ||
                    startsWith(smo_getMaterialCodeName(best), "Lava");
        if (carryYaw) {                             // a moving floor (lifts, turning platforms) carries him
            float d[3] = {}, q[4] = { 0, 0, 0, 1 };
            smo_triCalcForceMovePower(best, d, carryPos);
            smo_triCalcForceRotatePower(best, q);
            for (int j = 0; j < 3; j++)
                carryPos[j] += d[j];
            *carryYaw = 2.0f * atan2f(q[1], q[3]);  // the turn about the vertical (sead::Quat is x, y, z, w)
        }
        return g;
    }

    /* ---- poles and trees: Odyssey's climbable collision ("Pole" floor codes), as SM64's pole object */
    struct PoleTri {
        const void* parts;
        const void* prism;
        float p[9], n[3];
    };
    constexpr uint32_t cMaxPoleTris = 128;
    PoleTri sPoleTris[cMaxPoleTris];
    uint32_t sNumPoleTris;
    bool isPoleTriangle(const void* tri) {              // rs::isCollisionCodePoleClimb
        const char* floor = smo_getFloorCodeName(tri);
        if (equals(smo_getWallCodeName(tri), "NoClimbPole"))
            return false;
        return equals(floor, "Pole") || equals(floor, "Pole10") || equals(floor, "Pole20") || equals(floor, "Pole30Plus");
    }

    constexpr float cStepHeight = 35.0f;
    void addSurface(const void* tri, const void* parts, const void* prism, const float* p, const float* n);

    void addTriangle(void* tri) {
        // the HitInfo's Triangle only holds its parts and prism: positions and normals are filled in on request
        const void* parts = field<void*>(tri, 0);
        const void* prism = field<void*>(tri, 8);
        if (!parts || !prism)
            return;
        if (vanishOn(*me) && isEnemyActor(smo_triHostActor(tri)))
            return;                                     // the vanish cap goes through enemies
        for (uint32_t i = 0; i < sNumSurf; i++)
            if (sSurfPrism[i] == prism && sSurfParts[i] == parts)
                return;                                 // the same KCL can be used by many parts
        if (sNumSurf >= cMaxSurf)
            return;
        float p[9], n[3];
        for (int k = 0; k < 3; k++)
            memcpy(&p[3 * k], smo_triCalcPos(tri, k), 12);
        memcpy(n, smo_triCalcNormal(tri), 12);
        if (isPoleTriangle(tri)) {                      // kept aside: a wall, unless he holds the pole (loadCollision)
            for (uint32_t i = 0; i < sNumPoleTris; i++)
                if (sPoleTris[i].prism == prism && sPoleTris[i].parts == parts)
                    return;
            if (sNumPoleTris < cMaxPoleTris) {
                PoleTri& t = sPoleTris[sNumPoleTris++];
                t.parts = parts;
                t.prism = prism;
                memcpy(t.p, p, sizeof(t.p));
                memcpy(t.n, n, sizeof(t.n));
            }
            return;
        }
        addSurface(tri, parts, prism, p, n);
    }

    // a triangle as an SM64 surface; tri: Odyssey's, for its codes (null: a plain wall)
    void addSurface(const void* tri, const void* parts, const void* prism, const float* p, const float* n) {
        if (sNumSurf >= cMaxSurf)
            return;
        // a wall Mario is already behind is left out: Odyssey's walls are often thin, a front and a back face a few
        // units apart, and SM64 pushes Mario out to the front of every wall within 50 units, so the back face pushed
        // him into the wall and through it whenever both were loaded
        if (fabsf(n[1]) < 0.3f) {
            float off = n[0] * (sGatherPos[0] - p[0]) + n[1] * (sGatherPos[1] + 45.0f - p[1]) + n[2] * (sGatherPos[2] - p[2]);
            if (off < -2.0f)
                return;
            // a low step is not a wall for someone who walks (Odyssey Mario goes up 35 units too): its floor lifts him
            if (sGatherGround && fmaxf(p[1], fmaxf(p[4], p[7])) <= sGatherPos[1] + cStepHeight)
                return;
        }
        float a[3] = { p[3] - p[0], p[4] - p[1], p[5] - p[2] }, b[3] = { p[6] - p[0], p[7] - p[1], p[8] - p[2] };
        float cx = a[1] * b[2] - a[2] * b[1], cy = a[2] * b[0] - a[0] * b[2], cz = a[0] * b[1] - a[1] * b[0];
        if (cx * cx + cy * cy + cz * cz < 1.0f)
            return;                                     // degenerate
        bool flip = cx * n[0] + cy * n[1] + cz * n[2] < 0;   // SM64 takes the normal from the winding
        SM64Surface& s = sSurf[sNumSurf];
        s.force = 0;
        s.type = SURFACE_DEFAULT;
        s.terrain = TERRAIN_STONE;
        if (tri)
            classify(tri, s);
        for (int k = 0; k < 3; k++) {
            int src = flip && k ? 3 - k : k;
            for (int j = 0; j < 3; j++)
                s.vertices[k][j] = int32_t(lroundf(p[src * 3 + j]));
        }
        sSurfPrism[sNumSurf] = prism;
        sSurfParts[sNumSurf++] = parts;
    }

    // Every triangle that touches a box. Not the game's sphere query: that one leaves out a face more than the KCL's
    // thickness (40 units in all of the game's files) inside the sphere, so with a sphere that reaches further than
    // SM64's walls (50 units) a big wall was gone as soon as Mario came near it. This goes the way Odyssey's
    // PlayerCollider does: the parts around him, then the triangles of each.
    constexpr size_t cPartsBaseInvMtx = 0x88, cPartsKclServer = 0x130;   // al::CollisionParts
    constexpr size_t cTriNormal = 0x18, cTriPos = 0x48;                  // al::Triangle
    constexpr uint32_t cSeenSize = 8192;                // the octree gives a triangle once per cell: a hash set of them
    struct Seen {
        const void *parts, *prism;
        uint32_t gather;
    };
    Seen sSeen[cSeenSize];
    uint32_t sGatherNo, sNumSeen, sSkipped;

    bool isNew(const void* parts, const void* prism) {
        uint64_t h = (reinterpret_cast<uintptr_t>(prism) >> 2) * 0x9E3779B97F4A7C15ull ^ (reinterpret_cast<uintptr_t>(parts) >> 4) * 0xC2B2AE3D27D4EB4Full;
        if (sNumSeen >= cSeenSize / 2)
            return true;                                // addTriangle looks itself
        for (uint32_t i = uint32_t(h >> 40);; i++) {
            Seen& s = sSeen[i % cSeenSize];
            if (s.gather != sGatherNo) {
                s = { parts, prism, sGatherNo };
                sNumSeen++;
                return true;
            }
            if (s.prism == prism && s.parts == parts)
                return false;
        }
    }

    struct BoxGather {
        float min[3], max[3];
        const void* parts;

        void triangle(const void* prism, const void* header) {
            if (!isNew(parts, prism))
                return;
            alignas(8) uint8_t tri[0x70] = {};
            smo_triFillData(tri, parts, prism, header);
            const float* p = &field<float>(tri, cTriPos);
            for (int j = 0; j < 3; j++)
                if (fminf(p[j], fminf(p[3 + j], p[6 + j])) > max[j] || fmaxf(p[j], fmaxf(p[3 + j], p[6 + j])) < min[j])
                    return;                             // in a cell of the octree that the box touches, but not near
            if (sNumSurf >= cMaxSurf - cArrowSurf) {
                sSkipped++;
                return;
            }
            addTriangle(tri);
        }
        void part(void* found);
    };
    struct PrismDelegate {                              // sead::IDelegate2<const KCPrismData*, const KCPrismHeader*>
        BoxGather* box;
        virtual void invoke(const void* prism, const void* header) { box->triangle(prism, header); }
        virtual void* clone(void*) const { return nullptr; }
    };
    struct PartsDelegate {                              // sead::IDelegate1<CollisionParts*>
        BoxGather* box;
        virtual void invoke(void* parts) { box->part(parts); }
        virtual void* clone(void*) const { return nullptr; }
    };
    void BoxGather::part(void* found) {
        void* server = field<void*>(found, cPartsKclServer);
        if (!server)
            return;
        parts = found;
        const float* m = &field<float>(found, cPartsBaseInvMtx);   // the box around our box in the parts' own space
        float lo[3], hi[3];
        for (int r = 0; r < 3; r++) {
            float c = m[4 * r + 3], e = 0.0f;
            for (int j = 0; j < 3; j++) {
                c += m[4 * r + j] * (min[j] + max[j]) * 0.5f;
                e += fabsf(m[4 * r + j]) * (max[j] - min[j]) * 0.5f;
            }
            lo[r] = c - e;
            hi[r] = c + e;
        }
        PrismDelegate d;
        d.box = this;
        smo_searchPrismMinMax(server, lo, hi, &d);
    }

    void gatherBox(const void* coll, const float* min, const float* max) {
        BoxGather box = {};
        float center[3], rr = 0.0f;
        for (int j = 0; j < 3; j++) {
            box.min[j] = min[j];
            box.max[j] = max[j];
            center[j] = (min[j] + max[j]) * 0.5f;
            rr += (max[j] - min[j]) * (max[j] - min[j]) * 0.25f;
        }
        PartsDelegate d;
        d.box = &box;
        smo_searchCollisionParts(coll, center, sqrtf(rr), &d, nullptr);
    }

    void gatherArrow(const void* coll, float x, float y, float z, float dx, float dy, float dz) {
        float start[3] = { x, y, z }, dir[3] = { dx, dy, dz };
        smo_checkStrikeArrow(coll, start, dir, nullptr, nullptr);
        uint32_t n = smo_getStrikeArrowInfoNum(coll);
        for (uint32_t i = 0; i < n; i++)
            addTriangle(smo_getStrikeArrowInfo(coll, i));
    }

    // the pole nearest to pos among the pole triangles: its axis (a circle fit of its faces), radius and height
    bool findPole(const float* pos, const void* parts, float* out) {
        if (!parts) {                                   // the nearest pole
            float best = 1e30f;
            for (uint32_t i = 0; i < sNumPoleTris; i++) {
                const PoleTri& t = sPoleTris[i];
                float cx = (t.p[0] + t.p[3] + t.p[6]) / 3 - pos[0], cz = (t.p[2] + t.p[5] + t.p[8]) / 3 - pos[2];
                if (cx * cx + cz * cz < best) {
                    best = cx * cx + cz * cz;
                    parts = t.parts;
                }
            }
            if (!parts)
                return false;
        }
        // the centres of its side faces lie on a circle round the axis: x^2 + z^2 + D x + E z + F = 0, least squares
        double mx = 0, mz = 0, ymin = 1e30, ymax = -1e30;
        uint32_t count = 0;
        float lone[3] = {}, loneN[3] = {};
        for (uint32_t i = 0; i < sNumPoleTris; i++) {
            const PoleTri& t = sPoleTris[i];
            if (t.parts != parts)
                continue;
            for (int k = 0; k < 3; k++) {
                ymin = fmin(ymin, t.p[3 * k + 1]);
                ymax = fmax(ymax, t.p[3 * k + 1]);
            }
            if (fabsf(t.n[1]) >= 0.5f)
                continue;
            mx += (t.p[0] + t.p[3] + t.p[6]) / 3;
            mz += (t.p[2] + t.p[5] + t.p[8]) / 3;
            lone[0] = (t.p[0] + t.p[3] + t.p[6]) / 3;
            lone[2] = (t.p[2] + t.p[5] + t.p[8]) / 3;
            memcpy(loneN, t.n, sizeof(loneN));
            count++;
        }
        if (!count)
            return false;
        mx /= count;
        mz /= count;
        double sxx = 0, sxz = 0, szz = 0, sx = 0, sz = 0, b0 = 0, b1 = 0, b2 = 0;
        for (uint32_t i = 0; i < sNumPoleTris; i++) {
            const PoleTri& t = sPoleTris[i];
            if (t.parts != parts || fabsf(t.n[1]) >= 0.5f)
                continue;
            double x = (t.p[0] + t.p[3] + t.p[6]) / 3 - mx, z = (t.p[2] + t.p[5] + t.p[8]) / 3 - mz, w = x * x + z * z;
            sxx += x * x, sxz += x * z, szz += z * z, sx += x, sz += z;
            b0 -= x * w, b1 -= z * w, b2 -= w;
        }
        double a[3][3] = { { sxx, sxz, sx }, { sxz, szz, sz }, { sx, sz, double(count) } };
        double det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) +
                     a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
        double cx, cz, r;
        bool fit = count >= 3 && fabs(det) > 1e-6;
        if (fit) {                                      // Cramer's rule
            auto solve = [&](int col) {
                double m[3][3];
                double bb[3] = { b0, b1, b2 };
                for (int i = 0; i < 3; i++)
                    for (int j = 0; j < 3; j++)
                        m[i][j] = j == col ? bb[i] : a[i][j];
                return (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                        m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0])) / det;
            };
            double d = solve(0), e = solve(1), f = solve(2);
            cx = -d / 2, cz = -e / 2;
            double rr = cx * cx + cz * cz - f;
            r = rr > 0 ? sqrt(rr) : 0;
            cx += mx, cz += mz;
            fit = r >= 5 && r <= 400;
        }
        if (!fit) {                                     // a face or two: the axis a little behind it
            float nl = sqrtf(loneN[0] * loneN[0] + loneN[2] * loneN[2]);
            if (nl < 1e-3f)
                return false;
            r = 30;
            cx = lone[0] - loneN[0] / nl * r;
            cz = lone[2] - loneN[2] / nl * r;
        }
        out[0] = float(cx);
        out[1] = float(ymin);
        out[2] = float(cz);
        out[3] = float(ymax - ymin);
        out[4] = float(r);
        if (!parts || parts != me->poleParts)
            me->poleParts = parts;
        return true;
    }

    // after the gather: hold or grab a pole (SM64's interact_pole: from a jump or a fall, near enough); the pole's
    // faces are SM64 walls unless he holds it
    // the pole's real top: arrows at its side, a step higher each time, until one no longer meets it (the gather only
    // sees the part of it around him)
    float probePoleTop(const void* coll, const float* pos, const float* pole) {
        float dx = pos[0] - pole[0], dz = pos[2] - pole[2], dl = sqrtf(dx * dx + dz * dz);
        if (dl < 1e-3f)
            dx = 1, dz = 0, dl = 1;
        dx /= dl, dz /= dl;
        float reach = pole[4] + 80.0f, top = pole[1] + pole[3];
        for (int step = 1; step <= 60; step++) {
            float y = pos[1] + 100.0f * step;
            float start[3] = { pole[0] + dx * reach, y, pole[2] + dz * reach }, dir[3] = { -dx * reach, 0, -dz * reach };
            smo_checkStrikeArrow(coll, start, dir, nullptr, nullptr);
            uint32_t n = smo_getStrikeArrowInfoNum(coll);
            bool hit = false;
            for (uint32_t i = 0; i < n && i < 8 && !hit; i++) {
                void* info = smo_getStrikeArrowInfo(coll, i);
                hit = field<void*>(info, 0) == me->poleParts && isPoleTriangle(info);
            }
            if (!hit)
                break;
            top = fmaxf(top, y);
        }
        return top;
    }

    void decidePole(const void* coll, const float* pos) {
        uint32_t a = me->state.action, id = a & 0x1FF;
        me->poleGrab = false;
        bool hold = (a & ACT_FLAG_ON_POLE) && me->poleParts;
        if (hold) {
            float p[5];
            const void* held = me->poleParts;
            if (findPole(pos, held, p)) {               // more of it is in view as he climbs
                float top = fmaxf(me->pole[1] + me->pole[3], p[1] + p[3]);
                me->pole[1] = fminf(me->pole[1], p[1]);
                me->pole[3] = top - me->pole[1];
            }
        } else if ((a & ACT_FLAG_AIR) && id >= 0x080 && id < 0x0A0 && !me->poleCooldown && sNumPoleTris) {
            float p[5];
            me->poleParts = nullptr;
            if (findPole(pos, nullptr, p)) {
                float dx = pos[0] - p[0], dz = pos[2] - p[2];
                if (dx * dx + dz * dz <= (p[4] + 70.0f) * (p[4] + 70.0f) && pos[1] >= p[1] - 20.0f && pos[1] <= p[1] + p[3] - 40.0f &&
                    p[3] >= 150.0f) {
                    memcpy(me->pole, p, sizeof(me->pole));
                    float top = probePoleTop(coll, pos, me->pole);
                    me->pole[3] = fmaxf(me->pole[3], top + 30.0f - me->pole[1]);
                    me->poleGrab = hold = true;
                }
            }
        }
        if (!hold)
            for (uint32_t i = 0; i < sNumPoleTris; i++)
                addSurface(nullptr, sPoleTris[i].parts, sPoleTris[i].prism, sPoleTris[i].p, sPoleTris[i].n);
    }

    void loadCollision(void* actor, const float* pos, const float* vel) {
        const void* coll = static_cast<uint8_t*>(actor) + cIUseCollision;
        sNumSurf = 0;
        sNumPoleTris = 0;
        memcpy(sGatherPos, pos, sizeof(sGatherPos));
        sGatherGround = onGround(me->state.action);
        sGatherNo++;
        sNumSeen = sSkipped = 0;
        // everything around his body, from here to where he can be at the end of this tick (SM64 checks walls up to 50
        // units around him and ceilings 160 above his feet; his speed can grow by a jump's on the way)
        float lo[3], hi[3];
        for (int j = 0; j < 3; j++) {
            lo[j] = pos[j] + fminf(vel[j], 0.0f) - 150.0f;
            hi[j] = pos[j] + fmaxf(vel[j], 0.0f) + (j == 1 ? 350.0f : 150.0f);
        }
        gatherBox(coll, lo, hi);
        if (sSkipped) {
            static uint32_t sLogged;
            if (sLogged++ < 20)
                sm64_log("sm64: %u triangles too many around (%.0f, %.0f, %.0f)", sSkipped, pos[0], pos[1], pos[2]);
        }
        // SM64 treats a step with no floor below it as a wall: load the floor wherever Mario can be by the next tick
        static const float ring[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { .7f, .7f }, { -.7f, .7f }, { .7f, -.7f }, { -.7f, -.7f } };
        float top = pos[1] + 300.0f;
        gatherArrow(coll, pos[0], top, pos[2], 0, -20000.0f, 0);
        for (int k = 1; k <= 2; k++)
            gatherArrow(coll, pos[0] + vel[0] * k, top, pos[2] + vel[2] * k, 0, -20000.0f, 0);
        for (auto& r : ring)
            gatherArrow(coll, pos[0] + r[0] * 200.0f, top, pos[2] + r[1] * 200.0f, 0, -20000.0f, 0);
        gatherArrow(coll, pos[0], pos[1] + 100.0f, pos[2], 0, 3000.0f, 0);   // a ceiling above
        decidePole(coll, pos);

        // SM64 counts "no floor" as a wall: a huge plane far below means there is always one, and real floors win
        if (sNumSurf + 2 <= cMaxSurf) {
            int32_t x = int32_t(pos[0]), y = int32_t(pos[1]) - 10000, z = int32_t(pos[2]), r = 16000;   // small enough for SM64's integer triangle tests
            int32_t q[4][3] = { { x - r, y, z - r }, { x - r, y, z + r }, { x + r, y, z + r }, { x + r, y, z - r } };
            static const int idx[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };   // counter-clockwise from above: normal up
            for (auto& t : idx) {
                SM64Surface& sf = sSurf[sNumSurf];
                sf.type = 0;
                sf.force = 0;
                sf.terrain = 1;
                for (int k = 0; k < 3; k++)
                    memcpy(sf.vertices[k], q[t[k]], sizeof(sf.vertices[k]));
                sSurfPrism[sNumSurf] = nullptr;
                sSurfParts[sNumSurf++] = nullptr;
            }
        }
        sm64_static_surfaces_load(sSurf, sNumSurf);
    }

    /* ---- the mesh. libsm64's atlas is 11 textures of 64x64 side by side; the material's albedo has them in an 8x8
     * grid of 64x64 cells, pre-blended over the colour SM64 draws them on; the last cell is white. The emblem of the
     * cap (texture 2) is there once more for each colour of cap, four to a cell from cell 11 on */
    void atlasUv(const float* uv, float* out) {
        float cu = (uv[0] + uv[2] + uv[4]) / 3.0f;
        int idx = int(cu * 11.0f);
        idx = idx < 0 ? 0 : idx > 10 ? 10 : idx;
        bool isEmblem = idx == 2 && me->capColor != cMario64Cap;
        int cell = isEmblem ? 11 + me->capColor / 4 : idx;
        float cx = float(cell % 8) * 64.0f, cy = float(cell / 8) * 64.0f, last = isEmblem ? 31.5f : 63.5f;
        if (isEmblem) {
            cx += float(me->capColor % 2) * 32.0f;
            cy += float(me->capColor % 4 / 2) * 32.0f;
        }
        for (int k = 0; k < 3; k++) {
            float x = (uv[2 * k] * 11.0f - float(idx)) * 64.0f, y = uv[2 * k + 1] * 64.0f;
            x = x < 0.5f ? 0.5f : x > last ? last : x;
            y = y < 0.5f ? 0.5f : y > last ? last : y;
            out[2 * k] = (cx + x) / 512.0f;
            out[2 * k + 1] = (cy + y) / 512.0f;
        }
    }

    // The vanish cap: SM64 draws him see-through; the atlas has checkered cutouts for it (mkmat2.py): textured
    // triangles use their texture's checkered copy (two rows of cells down), the others a white checkered block
    // (cVanishBlock), mapped by their position seen from the camera (256 units across, centred on his body)
    constexpr float cVanishBlock[3] = { 384.0f, 256.0f, 128.0f };   // x, y, size in texels
    constexpr float cVanishSpan = 256.0f;
    void vanishUv(const float* p, float* out) {
        for (int k = 0; k < 3; k++) {
            const float* pk = &p[3 * k];
            float d[3] = { pk[0] - me->curPos[0], pk[1] - me->curPos[1] - 80.0f, pk[2] - me->curPos[2] };
            float s = 0.5f + (d[0] * me->camRight[0] + d[1] * me->camRight[1] + d[2] * me->camRight[2]) / cVanishSpan;
            float t = 0.5f - (d[0] * me->camUp[0] + d[1] * me->camUp[1] + d[2] * me->camUp[2]) / cVanishSpan;
            s = s < 0.0f ? 0.0f : s > 1.0f ? 1.0f : s;
            t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
            out[2 * k] = (cVanishBlock[0] + 0.5f + s * (cVanishBlock[2] - 1.0f)) / 512.0f;
            out[2 * k + 1] = (cVanishBlock[1] + 0.5f + t * (cVanishBlock[2] - 1.0f)) / 512.0f;
        }
    }

    // G_TEXTURE_GEN: the metal texture (64 x 32, cell 0 of the atlas) by the normal seen from the camera
    void metalUv(const float* n, float* out) {
        for (int k = 0; k < 3; k++) {
            const float* nk = &n[3 * k];
            float s = 0.5f + 0.5f * (nk[0] * me->camRight[0] + nk[1] * me->camRight[1] + nk[2] * me->camRight[2]);
            float t = 0.5f - 0.5f * (nk[0] * me->camUp[0] + nk[1] * me->camUp[1] + nk[2] * me->camUp[2]);
            s = s >= 0.0f ? (s <= 1.0f ? s : 1.0f) : 0.0f;   // in the cell, whatever the normal (NaN too)
            t = t >= 0.0f ? (t <= 1.0f ? t : 1.0f) : 0.0f;
            out[2 * k] = (0.5f + s * 63.0f) / 512.0f;
            out[2 * k + 1] = (0.5f + t * 31.0f) / 512.0f;
        }
    }

    // SM64's vertex lighting: half the colour as ambient, plus the colour times N.L (F3D's Lights1)
    void shade(const float* c, const float* n, float scale, float* out) {
        float d = n[0] * me->light[0] + n[1] * me->light[1] + n[2] * me->light[2];
        float k = (0.5f + 0.5f * (d > 0 ? d : 0)) * scale;
        for (int j = 0; j < 3; j++)
            out[j] = c[j] * k;
    }

    void clearMesh(void* dd) {
        if (dd) {
            smo_ddBegin(dd);
            smo_ddEnd(dd);
        }
    }

    void submitMesh() {
        const float offset[3] = { me->drawPos[0] - me->meshPos[0], me->drawPos[1] - me->meshPos[1], me->drawPos[2] - me->meshPos[2] };
        // carried: the mesh faces faceAngle, upright; that is taken back, then he is turned as whom he is in the hands of
        const bool isTurned = me->isHeld && me->isTurned;
        const float yawSin = sinf(me->state.faceAngle), yawCos = cosf(me->state.faceAngle);
        auto turn = [&](const float* v, float* out) {
            const float x = v[0] * yawCos - v[2] * yawSin, z = v[0] * yawSin + v[2] * yawCos, *m = me->heldMtx;
            for (int j = 0; j < 3; j++)
                out[j] = m[4 * j] * x + m[4 * j + 1] * v[1] + m[4 * j + 2] * z;
        };
        void* sDraw = me->draws[me->variant];
        if (!sDraw)
            return;
        if (me->variantWait > 0) {                       // a lighting change: the new material waits (empty) a few frames
            me->variantWait--;
            clearMesh(sDraw);
            return;
        }
        const bool sm64Look = me->variant == 2;
        const bool metal = me->state.flags & MARIO_METAL_CAP;   // all of him is metal: N64 texgen, a reflection of the view
        const bool vanish = vanishOn(*me);                 // metal too: the checkered copies hold the metal texture as well
        constexpr float cEmissive = 0.85f;            // the scene's ambient light still adds a little on top
        static const float whiteUv[2] = { (7 * 64 + 32) / 512.0f, (7 * 64 + 32) / 512.0f };
        static const float white[3] = { 1, 1, 1 };
        smo_ddBegin(sDraw);
        uint32_t nt = me->geo.numTrianglesUsed;
        float lastCol[3] = { -1, -1, -1 }, lastUv[2] = { -1, -1 }, uvs[6];
        for (uint32_t t = 0; t < nt; t++) {
            const float* tuv = &me->geoUv[6 * t];
            bool ownTexture = !(tuv[0] >= 1.0f && tuv[1] >= 1.0f && tuv[2] >= 1.0f && tuv[3] >= 1.0f);
            int texIdx = int((tuv[0] + tuv[2] + tuv[4]) / 3.0f * 11.0f);
            // the wing cap's wings stay feathers when metal (libsm64 keeps each texture's coordinates in its own cell)
            bool wing = (me->state.flags & MARIO_WING_CAP) && ownTexture && (texIdx == 9 || texIdx == 10);
            bool textured = metal || ownTexture;
            if (textured) {
                if (metal && !wing)
                    metalUv(&me->geoNormal[9 * t], uvs);
                else
                    atlasUv(tuv, uvs);
                if (vanish)
                    for (int k = 0; k < 3; k++)
                        uvs[2 * k + 1] += 128.0f / 512.0f;   // the checkered copy
            } else if (vanish)
                vanishUv(&me->geoPos[9 * t], uvs);
            for (int k = 0; k < 3; k++) {
                uint32_t i = 3 * t + k;
                const float* p = &me->geoPos[3 * i];
                const float* cw = textured ? white : &me->geoColor[3 * i];    // the texture holds the colour
                float lit[3];
                if (sm64Look) {                       // SM64 shades untextured parts; opaque texels are drawn as they are
                    if (textured)
                        lit[0] = lit[1] = lit[2] = cEmissive;
                    else
                        shade(cw, &me->geoNormal[3 * i], cEmissive, lit);
                    cw = lit;
                }
                const float* u = textured || vanish ? &uvs[2 * k] : whiteUv;
                if (cw[0] != lastCol[0] || cw[1] != lastCol[1] || cw[2] != lastCol[2]) {
                    float col[4] = { cw[0], cw[1], cw[2], 1.0f };
                    memcpy(lastCol, cw, sizeof(lastCol));
                    smo_ddColor(sDraw, col);
                }
                if (u[0] != lastUv[0] || u[1] != lastUv[1]) {
                    memcpy(lastUv, u, sizeof(lastUv));
                    smo_ddTexCoord(sDraw, lastUv, 0);
                }
                float v[3] = { p[0] + offset[0], p[1] + offset[1], p[2] + offset[2] }, n[3];
                memcpy(n, &me->geoNormal[3 * i], sizeof(n));
                if (isTurned) {
                    const float from[3] = { p[0] - me->meshPos[0], p[1] - me->meshPos[1], p[2] - me->meshPos[2] };
                    turn(from, v);
                    for (int j = 0; j < 3; j++)
                        v[j] += me->drawPos[j];
                    turn(&me->geoNormal[3 * i], n);
                }
                smo_ddNormal(sDraw, n);
                smo_ddVertex(sDraw, v);
            }
        }
        smo_ddEnd(sDraw);
    }

    void* playerBody(void* player) {
        void* holder = field<void*>(player, cPlayerModelHolder);
        void* entry = holder ? field<void*>(holder, 16) : nullptr;
        return entry ? field<void*>(entry, 152) : nullptr;
    }

    // before Cappy joins him, or while a bird has the cap: none on his head
    bool hasCap(void* player) {
        void* acc = nullptr;
        smo_makeGameDataAccessor(&acc, static_cast<uint8_t*>(player) + cActorSceneObjHolder);
        return !acc || smo_isEnableCap(acc);
    }

    void setOdysseyVisible(void* player, bool visible) {
        void* body = playerBody(player);
        void* cap = field<void*>(player, cPlayerHackCap);
        // what begins now may have hidden him already: the cutscene of the first capture does at once
        void* changer = field<void*>(player, cPlayerModelChanger);
        if (visible && changer && !field<uint8_t>(changer, cModelChangerShown))
            visible = false;
        if (body)
            visible ? smo_showModelIfHide(body) : smo_hideModelIfShow(body);
        if (cap && smo_hackCapIsHide(cap))              // the cap on the head is part of the body (or he has none)
            smo_hideModelIfShow(cap);
        else if (cap && !smo_isPlayerHack(player))      // Cappy shows while he is away from the (hidden) head
            smo_showModelIfHide(cap);
    }

    void deleteMario() {
        if (me->id >= 0) {
            sm64_lock();
            sm64_mario_end_special_cap(me->id);         // stops the cap music; a new Mario gets the cap again
            sm64_mario_delete(me->id);
            sm64_unlock();
            me->id = -1;
        }
    }


    // what Odyssey Mario tells the things he touches (PlayerActorHakoniwa::sendCollisionMsg), for SM64 Mario's moves
    void touchWorld(void* player, uint32_t prevAction, float prevVy) {
        if (!me->bodySensor)
            return;
        const void* coll = static_cast<uint8_t*>(player) + cIUseCollision;
        uint32_t a = me->state.action;
        float pos[3] = { me->state.position[0], me->state.position[1], me->state.position[2] };
        Ground g = onGround(a) || a == ACT_GROUND_POUND ? findGround(coll, pos, nullptr) : Ground{};
        me->groundBurning = g.burning;

        if (onGround(a) && g.sensor)
            smo_sendMsgPlayerFloorTouch(g.sensor, me->bodySensor);     // scales, collapsing floors, buttons
        if (a == ACT_GROUND_POUND_LAND && prevAction != ACT_GROUND_POUND_LAND && g.sensor) {
            smo_sendMsgPlayerHipDrop(g.sensor, me->bodySensor, field<void*>(player, cPlayerCombo));   // crates, blocks
            smo_sendMsgPlayerHipDropHipDropSwitch(g.sensor, me->bodySensor);                          // ground-pound switches
        }
        if (onGround(prevAction) && (a & ACT_FLAG_AIR) && me->state.velocity[1] > 0 && me->lastGroundSensor)
            smo_sendMsgPlayerJumpTakeOffFloor(me->lastGroundSensor, me->bodySensor);
        if (!onGround(prevAction) && onGround(a) && g.spring)
            me->spring = g.spring;                         // bouncy floors throw him up next tick

        // a ceiling stopped his jump: punch what is above his head (? blocks, bricks), as Odyssey Mario's head does
        if ((a & ACT_FLAG_AIR) && prevVy > 6.0f && me->state.velocity[1] <= 0.0f) {
            float start[3] = { pos[0], pos[1] + 80.0f, pos[2] }, dir[3] = { 0, 140.0f, 0 };
            if (void* ceil = smo_tryGetStrikeArrowCollisionSensor(coll, start, dir, nullptr, nullptr)) {
                smo_sendMsgPlayerUpperPunch(ceil, me->bodySensor);
                sm64_log("sm64: head bump on a ceiling with a sensor");
            }
        }
        me->lastGroundSensor = onGround(a) ? g.sensor : nullptr;
    }

    // a moving floor under him moves him (and turns him) every 60 Hz frame
    void carryOnPlatform(void* player) {
        if (!onGround(me->state.action))
            return;
        const void* coll = static_cast<uint8_t*>(player) + cIUseCollision;
        float p[3] = { me->curPos[0], me->curPos[1], me->curPos[2] }, yaw = 0;
        findGround(coll, p, &yaw);
        float d[3] = { p[0] - me->curPos[0], p[1] - me->curPos[1], p[2] - me->curPos[2] };
        if (fabsf(d[0]) + fabsf(d[1]) + fabsf(d[2]) < 0.001f && fabsf(yaw) < 1e-5f)
            return;
        for (int j = 0; j < 3; j++) {
            me->curPos[j] += d[j];
            me->prevPos[j] += d[j];
            me->state.position[j] += d[j];
        }
        me->state.faceAngle += yaw;
        sm64_lock();
        sm64_set_mario_position(me->id, me->curPos[0], me->curPos[1], me->curPos[2]);
        if (yaw != 0)
            sm64_set_mario_faceangle(me->id, me->state.faceAngle);
        sm64_unlock();
    }

    // the hard guarantee against walls: SM64's move this tick, traced through Odyssey's own collision at his feet, waist
    // and head; crossing the front of a wall puts him back in front of it (SM64 may lack a wall's triangles, or be
    // pushed through a thin one). Returns true when it moved him.
    bool keepOutOfWalls(void* player, const float* from, float* to) {
        const void* coll = static_cast<uint8_t*>(player) + cIUseCollision;
        bool moved = false;
        for (int pass = 0; pass < 2; pass++) {          // a corner: two walls
            float dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2], len = sqrtf(dx * dx + dz * dz);
            if (len < 0.1f)
                return moved;
            // from a little behind where he started: standing exactly on a wall counts as in front of it
            constexpr float cBack = 10.0f;
            float bx = dx / len * cBack, bz = dz / len * cBack;
            float best = 2.0f, hitPos[3] = {}, hitN[3] = {};
            for (float h : { cStepHeight + 1.0f, 80.0f, 140.0f }) {
                float start[3] = { from[0] - bx, from[1] + h, from[2] - bz }, dir[3] = { dx + bx, dy, dz + bz };
                smo_checkStrikeArrow(coll, start, dir, nullptr, nullptr);
                uint32_t n = smo_getStrikeArrowInfoNum(coll);
                for (uint32_t i = 0; i < n; i++) {
                    void* hit = smo_getStrikeArrowInfo(coll, i);
                    const float* nn = smo_triCalcNormal(hit);
                    // not floors and flat ceilings, nor walls he walks away from; overhanging rock counts
                    if (nn[1] >= 0.3f || nn[1] <= -0.7f || nn[0] * dx + nn[2] * dz >= 0.0f)
                        continue;
                    const float* hp = &field<float>(hit, cHitInfoPos);
                    float t = ((hp[0] - from[0]) * dx + (hp[2] - from[2]) * dz) / (len * len);
                    if (t < best) {
                        best = t;
                        memcpy(hitPos, hp, sizeof(hitPos));
                        memcpy(hitN, nn, sizeof(hitN));
                    }
                }
            }
            if (best > 1.0f)
                return moved;
            float nl = sqrtf(hitN[0] * hitN[0] + hitN[2] * hitN[2]);
            // in front of the wall by SM64's wall radius, where the trace met it; his height stays SM64's
            float px = hitPos[0] + hitN[0] / nl * 50.0f, pz = hitPos[2] + hitN[2] / nl * 50.0f;
            if (best < 0.0f) {                          // he started a little inside: just out, SM64 does the rest
                px = hitPos[0] + hitN[0] / nl * 5.0f;
                pz = hitPos[2] + hitN[2] / nl * 5.0f;
            } else if ((px - from[0]) * dx + (pz - from[2]) * dz < 0) {
                px = from[0];                           // no further back than where he started
                pz = from[2];
            }
            to[0] = px;
            to[2] = pz;
            if (hitN[1] < -0.3f)                        // not up into the overhang either
                to[1] = fminf(to[1], from[1]);
            moved = true;
            if (best < 0.0f)
                return true;
        }
        return moved;
    }

    void killOdysseyMario(void* player) {
        if (void* keeper = field<void*>(player, cPlayerDamageKeeper))
            smo_damageKeeperDead(keeper);               // Odyssey's life to 0
        smo_setNerve(player, reinterpret_cast<const void*>(mainBase() + cNerveDeadOffset));
        me->dying = true;
        me->dyingFrames = 0;
    }

    /* ---- one 30 Hz SM64 tick */
    void tick(void* player, void* input) {
        loadCollision(player, me->curPos, me->state.velocity);
        if (me->isHeld) {                                  // carried: nothing around him moves him
            me->poleGrab = me->bounce = me->damage = false;
            me->spring = 0;
            me->spinJump = 0.0f;
        }
        float move[3] = {}, up[3] = { 0, 1, 0 };
        if (me->port != cNoPad) {
            uint8_t disabled = field<uint8_t>(input, cInputDisabled);     // the camera-relative stick, past the disable flag
            field<uint8_t>(input, cInputDisabled) = 0;
            smo_calcMoveInput(input, move, up);
            field<uint8_t>(input, cInputDisabled) = disabled;
        }
        // Odyssey's water surface: SM64 swims below it
        void* finder = field<void*>(player, cPlayerWaterFinder);
        int waterLevel = finder && field<bool>(finder, cFinderFound) ? int(field<float>(finder, cFinderSurfaceY)) : -100000;
        if (waterLevel == -100000 && ((me->state.action & ACT_FLAG_SWIMMING) || me->curPos[1] < me->lastWaterLevel)) {
            // Odyssey's finder looks a few hundred units around him: deep down, the surface is further up
            float at[3] = { me->curPos[0], me->curPos[1] + 4000.0f, me->curPos[2] }, dir[3] = { 0, 1, 0 }, surf[3], n[3];
            if (smo_calcFindWaterSurface(surf, n, player, at, dir, 4000.0f) && surf[1] > me->curPos[1])
                waterLevel = int(surf[1]);
        }
        if (me->isHeld)
            waterLevel = -100000;                       // carried through water: SM64 would make him swim
        me->lastWaterLevel = float(waterLevel);

        SM64MarioInputs in = {};
        in.camLookX = 0.0f;                             // camera yaw 180: the stick is the world direction
        in.camLookZ = -1.0f;
        in.stickX = move[0];
        in.stickY = move[2];
        // SM64 swims and flies by the stick itself (X turns, Y pitches), not by a direction: the world direction turned it with the
        // camera. Poles too: up climbs
        if (me->port != cNoPad && ((me->state.action & (ACT_FLAG_SWIMMING | ACT_FLAG_ON_POLE)) || me->state.action == cActFlying)) {
            const float* stick = smo_getLeftStick(me->port);
            in.stickX = stick[0];
            in.stickY = stick[1];
            if (!(me->state.action & ACT_FLAG_ON_POLE))
                in.stickY = -in.stickY;                 // swimming and flying: up and down inverted
        }
        bool holdsA = pad(smo_isPadHoldA), holdsB = pad(smo_isPadHoldB);
        if (!holdsA && !holdsB)
            me->ignoreJump = false;
        else if (holdsA && me->talkFrames && !me->prevA)
            me->ignoreJump = true;
        in.buttonA = (holdsA || holdsB) && !me->ignoreJump;
        in.buttonB = pad(smo_isPadHoldY) && !wearsHat();                // X throws Cappy
        in.buttonZ = holdsCrouch();
        if (me->shineGet || isStarDance(me->state.action)) {  // the star dance: no input; he turns to the camera
            in.stickX = in.stickY = 0.0f;
            in.buttonA = in.buttonB = in.buttonZ = false;
            in.camLookX = -me->camFwd[0];
            in.camLookZ = -me->camFwd[2];
        }
        if (me->hasMenu) {                              // the menu is open: he stands still
            in.stickX = in.stickY = 0.0f;
            in.buttonA = in.buttonB = in.buttonZ = false;
        }

        memcpy(me->prevPos, me->curPos, sizeof(me->prevPos));
        uint32_t prevAction = me->state.action;
        float prevVy = me->state.velocity[1];
        sm64_lock();
        sm64_set_mario_water_level(me->id, waterLevel);
        if (me->fill)
            sm64_set_mario_health(me->id, cFullHealth);
        me->fill = false;
        if (me->heal) {
            sm64_mario_heal(me->id, uint8_t(me->heal > 255 ? 255 : me->heal));   // coins and hearts
            me->heal = 0;
        }
        uint16_t capTime = gSettings.limitCaps ? 0 : 0xFFFF;   // 0: SM64's own (wing 60 s, metal and vanish 20 s)
        if (me->capChanged) {
            sm64_mario_end_special_cap(me->id);
            for (uint32_t f : { MARIO_WING_CAP, MARIO_METAL_CAP, MARIO_VANISH_CAP })
                if (me->capsOn & f)
                    sm64_mario_interact_cap(me->id, f, capTime, !gSettings.noCapMusic);
            me->capChanged = false;
        } else if (me->state.flags && me->capsOn && (me->state.flags & me->capsOn) != me->capsOn) {
            if (gSettings.limitCaps)
                me->capsOn = 0;                            // ran out (or a new Mario): gone until a moon frees them
            else
                for (uint32_t f : { MARIO_WING_CAP, MARIO_METAL_CAP, MARIO_VANISH_CAP })
                    if (me->capsOn & f)                    // a new Mario (respawn), or the long timer ran out
                        sm64_mario_interact_cap(me->id, f, capTime, !gSettings.noCapMusic);
        }
        // his cap is Cappy: bare-headed while Cappy is away, the cap back on his head when Cappy is (SM64 never loses it)
        void* cappy = field<void*>(player, cPlayerHackCap);
        bool capAway = (cappy && !smo_hackCapIsPutOn(cappy)) || !hasCap(player);
        if (me->state.flags) {
            if (capAway && (me->state.flags & (MARIO_CAP_ON_HEAD | MARIO_CAP_IN_HAND)))
                sm64_set_mario_state(me->id, me->state.flags & ~(MARIO_CAP_ON_HEAD | MARIO_CAP_IN_HAND));
            else if (!capAway && !(me->state.flags & MARIO_CAP_ON_HEAD) && me->state.action != ACT_PUTTING_ON_CAP)
                sm64_set_mario_state(me->id, (me->state.flags & ~MARIO_CAP_IN_HAND) | MARIO_NORMAL_CAP | MARIO_CAP_ON_HEAD);
        }
        if (me->bounce)
            sm64_set_mario_action(me->id, ACT_JUMP);
        if (me->punch)
            me->throwPunch = true;
        if (me->punch && onGround(me->state.action) && !(me->state.action & ACT_FLAG_SWIMMING))
            sm64_set_mario_action(me->id, ACT_PUNCHING);  // the throw, as SM64's punch
        else if (me->punch && (me->state.action & ACT_FLAG_SWIMMING))
            sm64_set_mario_action(me->id, 0x300024E1);    // underwater: SM64's water punch (ACT_WATER_PUNCH)
        me->punch = false;
        if (me->capJump)
            sm64_set_mario_action(me->id, ACT_TRIPLE_JUMP);
        me->capJump = false;
        if (me->spring)
            sm64_set_mario_action(me->id, me->spring == 2 ? ACT_TRIPLE_JUMP : ACT_DOUBLE_JUMP);
        me->spring = 0;
        if (me->damage && (me->state.action == ACT_LAVA_BOOST || me->groundBurning))
            me->damage = false;                            // lava and poison: SM64's lava boost is the reaction
        if (me->damage) {                                  // knocked back, away from where he faces
            float f = me->state.faceAngle;
            sm64_mario_take_damage(me->id, 2, 0, me->state.position[0] + sinf(f) * 100.0f, me->state.position[1] + 50.0f,
                                   me->state.position[2] + cosf(f) * 100.0f);
            if (!(me->state.flags & MARIO_METAL_CAP))
                sm64_play_sound_global(cSoundHit);       // the hit (his voice comes with the knockback)
        }
        me->bounce = me->damage = false;
        if (me->starGrab) {                                // SM64's star grab: he stops and dances (in the air: falls first)
            me->starGrab = false;
            uint32_t a = me->state.action;
            uint32_t grab = (a & ACT_FLAG_SWIMMING) ? ACT_STAR_DANCE_WATER
                            : (a & ACT_FLAG_AIR)    ? ACT_FALL_AFTER_STAR_GRAB
                                                    : ACT_STAR_DANCE_NO_EXIT;
            sm64_set_mario_action_arg(me->id, grab, 1);
        }
        if (me->poleGrab) {
            if (sm64_mario_grab_pole(me->id, me->pole[0], me->pole[1], me->pole[2], me->pole[3], fmaxf(me->pole[4] - 15.0f, 0.0f)))
                sm64_log("sm64: grabbed a pole (radius %.0f, height %.0f)", me->pole[4], me->pole[3]);
        } else if (me->state.action & ACT_FLAG_ON_POLE) {
            sm64_mario_set_pole(me->id, me->pole[0], me->pole[1], me->pole[2], me->pole[3], fmaxf(me->pole[4] - 15.0f, 0.0f));
        }
        // the vanish cap: A in the air spins him (once until he lands); hat trampolines and spin requests: always
        bool aPressed = in.buttonA && !me->prevA;
        me->prevA = in.buttonA;
        uint32_t pa = me->state.action;
        if (onGround(pa) || (pa & (ACT_FLAG_SWIMMING | ACT_FLAG_ON_POLE)))
            me->vanishSpun = false;
        if ((me->state.flags & MARIO_VANISH_CAP) && aPressed && pa == ACT_TWIRLING && me->vanishSpun) {
            sm64_set_mario_action(me->id, cActFreefall);   // A again: the spin stops, he falls
        } else if ((me->state.flags & MARIO_VANISH_CAP) && aPressed && (pa & ACT_FLAG_AIR) && !me->vanishSpun && pa != ACT_TWIRLING &&
            pa != ACT_GROUND_POUND && !(pa & ACT_FLAG_ON_POLE) && !isStarDance(pa)) {
            sm64_mario_twirl(me->id, 20.0f);
            me->vanishSpun = true;
        }
        if (me->spinJump) {
            sm64_mario_twirl(me->id, me->spinJump);
            me->spinJump = 0.0f;
        }
        sm64_set_no_ground_stuck(gSettings.noSandStuck);
        sm64_set_gravity_scale(me->moonWorld ? cMoonGravityUp : 1.0f, me->moonWorld ? cMoonGravityDown : 1.0f);   // the Moon kingdoms
        sm64_set_mario_palette(me->paletteOn ? me->palette : nullptr);
        me->geo = { me->geoPos, me->geoNormal, me->geoColor, me->geoUv, me->geo.numTrianglesUsed };
        sm64_mario_tick(me->id, &in, &me->state, &me->geo);
        memcpy(me->meshPos, me->state.position, sizeof(me->meshPos));
        me->throwPunch &= me->state.action == ACT_PUNCHING || me->state.action == ACT_MOVE_PUNCHING;
        // the meter is empty (he only dies of it in the next tick): with a Life-Up Heart he has a second one
        uint32_t ending = me->state.action & 0x1ff;
        if (me->state.health < 0x100 && !(ending >= 0x111 && ending <= 0x116) && spendLifeUp(int(me - sMarios))) {
            sm64_set_mario_health(me->id, cFullHealth);
            me->state.health = cFullHealth;
            sm64_log("sm64: player %d's Life-Up Heart is used up: the second meter", int(me - sMarios) + 1);
        }
        int wedges = me->state.health > 0 ? me->state.health >> 8 : 0;
        if (me->prevWedges >= 0 && wedges > me->prevWedges)
            sm64_play_sound_global(cSoundPowerMeter);   // SM64's tick for every wedge he gets back
        me->prevWedges = wedges;
        sm64_unlock();
        if (me->poleCooldown)
            me->poleCooldown--;
        if ((prevAction & ACT_FLAG_ON_POLE) && !(me->state.action & ACT_FLAG_ON_POLE))
            me->poleCooldown = 10;                         // off the pole: not straight back onto it

        if (!(me->state.action & ACT_FLAG_ON_POLE) && keepOutOfWalls(player, me->curPos, me->state.position)) {
            sm64_lock();
            sm64_set_mario_position(me->id, me->state.position[0], me->state.position[1], me->state.position[2]);
            sm64_unlock();
            static uint32_t logged;
            if (logged++ < 30)
                sm64_log("sm64: kept out of a wall at (%.0f, %.0f, %.0f), action %#x", me->state.position[0],
                         me->state.position[1], me->state.position[2], me->state.action);
        }
        uint32_t a = me->state.action;
        me->touchVel[0] = me->state.velocity[0] * 0.5f;
        me->touchVel[1] = (onGround(me->state.action) && !onGround(prevAction) && prevVy < 0.0f ? prevVy : me->state.velocity[1]) * 0.5f;
        me->touchVel[2] = me->state.velocity[2] * 0.5f;
        if (!me->isHeld)
            touchWorld(player, prevAction, prevVy);
        if (a != prevAction)
            sm64_log("sm64: action %#x -> %#x at (%.0f, %.0f, %.0f)", prevAction, a, me->state.position[0],
                     me->state.position[1], me->state.position[2]);

        // SM64 deaths and stuck states: respawn him where he is
        float moved = fabsf(me->state.position[0] - me->stuckPos[0]) + fabsf(me->state.position[1] - me->stuckPos[1]) +
                      fabsf(me->state.position[2] - me->stuckPos[2]);
        bool trying = in.stickX * in.stickX + in.stickY * in.stickY > 0.25f || in.buttonA || in.buttonB;
        me->stuckTicks = (moved < 1.0f && trying) ? me->stuckTicks + 1 : 0;
        memcpy(me->stuckPos, me->state.position, sizeof(me->stuckPos));
        bool stuckInGround = a == 0x0002033A || a == 0x0002033B || a == 0x0002033C;   // SM64's deep snow and sand landings
        if (stuckInGround || me->isHeld || (a & (ACT_FLAG_HANGING | ACT_FLAG_ON_POLE)))
            me->stuckTicks = 0;
        bool dead = (a & 0x1ff) >= 0x111 && (a & 0x1ff) <= 0x116;     // ACT_STANDING_DEATH .. ACT_DEATH_ON_BACK
        dead |= a == 0x300032C4 || a == 0x300032C7 || a == 0x00001928;  // drowning, water death, death exit
        me->health = uint16_t(me->state.health);
        me->deathTicks = dead || me->state.health < 0x100 ? me->deathTicks + 1 : 0;   // no health but no death action either: dies too
        dead |= me->state.health < 0x100 && me->deathTicks >= 45;
        if (dead) {                                     // SM64's death animation, then Odyssey's death and respawn
            if (me->deathTicks == 45) {
                sm64_log("sm64: Mario died (action %#x): Odyssey's death", a);
                killOdysseyMario(player);
            }
            memcpy(me->curPos, me->state.position, sizeof(me->curPos));
            return;
        }
        if (me->stuckTicks > 45) {
            sm64_log("sm64: respawning Mario (%s, action %#x, flags %#x, water %d, floor %.0f)", dead ? "dead" : "stuck for 1.5 s",
                     a, me->state.flags, waterLevel, sm64_surface_find_floor_height(me->state.position[0], me->state.position[1] + 100.0f, me->state.position[2]));
            float p[3] = { me->state.position[0], me->state.position[1], me->state.position[2] };
            deleteMario();
            sm64_lock();
            me->id = sm64_mario_create(p[0], p[1], p[2]);
            if (me->id >= 0) {
                sm64_set_mario_health(me->id, me->health);
                sm64_set_mario_faceangle(me->id, me->state.faceAngle);
            }
            sm64_unlock();
            me->stuckTicks = 0;
            if (me->id < 0)
                return;
        }
        memcpy(me->curPos, me->state.position, sizeof(me->curPos));
    }

    // a capture, a demo with the player (but an ordinary moon's: SM64 Mario dances through it), or something holding the
    // player (a pipe takes him in)
    bool odysseyTakesOver(const void* player) {
        if (smo_isPlayerHack(player))
            return true;
        if (smo_is2D(static_cast<const uint8_t*>(player) + cPlayerDimension))
            return true;                                // an 8-bit wall (from a pipe in to a pipe out): SM64 has no 2D
        if (me->shineGet)
            return false;
        void* puppet = smo_getPlayerPuppet(const_cast<void*>(player));
        return smo_isActiveDemoWithPlayer(player) || (puppet && smo_puppetIsBinding(puppet));
    }

    // the SpinAttack sensor (PlayerAttack, off but for Odyssey's spin) as SM64 Mario's punches, kicks and dives
    constexpr float cSpinAttackRadius = 130.0f, cSpinAttackOffset[3] = { 0.0f, 100.0f, 0.0f };   // InitSensor.byml
    void updateAttackSensor(void* player) {
        uint32_t a = me->state.action;
        const char* name = "SpinAttack";
        bool attacking = isOut(*me) && (a & ACT_FLAG_ATTACKING) && a != ACT_GROUND_POUND && a != ACT_GROUND_POUND_LAND;
        if (a != me->attackAction)
            me->attackHitCount = 0;                        // a new move (punch, kick, ground pound...) hits everything again
        me->attackAction = a;
        if (attacking) {
            bool low = a == 0x0188088A /* dive */ || a == 0x018008AA /* slide kick */ || a == 0x00880456 /* dive slide */ ||
                       a == 0x0080045A /* slide kick slide */ || a == 0x008C0453 /* stomach slide */;   // near the floor
            float offset[3] = { 0.0f, low ? 40.0f : 70.0f, low ? 80.0f : 70.0f };     // in front of him (+Z: his facing)
            smo_setSensorFollowPosOffset(player, name, offset);
            smo_setSensorRadius(player, name, 60.0f);
            smo_validateHitSensor(player, name);
            me->attackOn = true;
        } else if (me->attackOn) {
            smo_invalidateHitSensor(player, name);
            smo_setSensorRadius(player, name, cSpinAttackRadius);
            smo_setSensorFollowPosOffset(player, name, cSpinAttackOffset);
            me->attackOn = false;
        }
    }

    bool hitOnce(void* sensor) {                        // true the first time this move touches the sensor
        for (uint32_t i = 0; i < me->attackHitCount; i++)
            if (me->attackHits[i] == sensor)
                return false;
        if (me->attackHitCount < 16)
            me->attackHits[me->attackHitCount++] = sensor;
        return true;
    }

    void enterCapture(void* player, void* input) {
        me->hacking = true;
        updateAttackSensor(player);                     // back to Odyssey's
        deleteMario();
        for (void* dd : me->draws)
            clearMesh(dd);
        setOdysseyVisible(player, true);                // the capture shows and hides him itself from here
        if (input) {
            field<int32_t>(input, cInputDisableCount) = 0;
            field<uint8_t>(input, cInputDisabled) = 0;
        }
        sm64_log("sm64: %s: Odyssey has the controls", smo_isPlayerHack(player) ? "capture" :
                 smo_is2D(static_cast<uint8_t*>(player) + cPlayerDimension) ? "2D" : "cutscene");
    }

// SM64's light and the camera's axes (the vanish cap's pattern, the star dance, player 2's stick), at t
static void updateView(void* player, const float* t) {
    {   // SM64's light comes from the camera's side, from above
        const float* cam = smo_getCameraPos(static_cast<uint8_t*>(player) + cIUseCamera, 0);
        float l[3] = { cam[0] - t[0], 0.0f, cam[2] - t[2] };
        float h = sqrtf(l[0] * l[0] + l[2] * l[2]);
        if (h > 1.0f) {
            l[0] /= h;
            l[2] /= h;
        }
        l[1] = 1.0f;
        float n = sqrtf(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
        for (int j = 0; j < 3; j++)
            me->light[j] = l[j] / n;

        float f[3] = { t[0] - cam[0], t[1] + 80.0f - cam[1], t[2] - cam[2] };    // view direction, at his body
        float fl = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        if (fl > 1.0f) {
            for (float& c : f)
                c /= fl;
            memcpy(me->camFwd, f, sizeof(me->camFwd));
            float r[3] = { -f[2], 0.0f, f[0] };                     // f x up
            float rl = sqrtf(r[0] * r[0] + r[2] * r[2]);
            if (rl > 1e-3f) {
                r[0] /= rl;
                r[2] /= rl;
                memcpy(me->camRight, r, sizeof(r));
                me->camUp[0] = r[1] * f[2] - r[2] * f[1];                 // r x f
                me->camUp[1] = r[2] * f[0] - r[0] * f[2];
                me->camUp[2] = r[0] * f[1] - r[1] * f[0];
            }
        }
    }
}

// SM64's stomp: his feet over the top half of the enemy's sensor, not just any overlap of Odyssey Mario's big sensors
static bool fromAbove(const void* other) {
    const float* c = smo_getSensorPos(other);
    float r = smo_getSensorRadius(other);
    float dx = me->curPos[0] - c[0], dz = me->curPos[2] - c[2];
    return me->curPos[1] >= c[1] && me->curPos[1] <= c[1] + r + 60.0f && dx * dx + dz * dz <= (r + 30.0f) * (r + 30.0f);
}

// A ground pound hits what he comes down on, not what stands next to it. Sensors are a good deal wider than what they belong
// to (a goomba's reaches 85 around it), so his middle must be over the inner part of it.
static bool isUnderPound(const void* other, bool hasLanded) {
    const float* c = smo_getSensorPos(other);
    float r = smo_getSensorRadius(other), reach = fmaxf(40.0f, 0.6f * r);
    float dx = me->curPos[0] - c[0], dz = me->curPos[2] - c[2], y = me->curPos[1] - c[1];
    // landed, he is on the floor that it stands on (or that it is in); falling, he hits the top of it
    return dx * dx + dz * dz <= reach * reach && y <= r + 30.0f && y >= (hasLanded ? -r - 30.0f : 0.0f);
}

// SM64 Mario's moves as Odyssey attack messages, from his sensors (body: the actor they belong to; attack: his attack
// sensor). Returns true when it was his attack sensor (not Odyssey's spin)
static bool touch(void* body, void* attack, void* my, void* other) {
    bool enemy = smo_isSensorEnemyBody(other) || smo_isSensorEnemy(other);
    bool obj = smo_isSensorMapObj(other);
    uint32_t a = me->state.action;
    void* combo = field<void*>(me->actor, cPlayerCombo);
    if (me->attackOn && my == attack) {                    // his punch, kick or dive
        if ((enemy || obj) && hitOnce(other)) {
            bool done = smo_sendMsgBlowObjAttack(other, my);                // enemies blown away, blocks
            if (!done && obj)
                done = smo_sendMsgCapAttack(other, my);                     // crates and what Cappy breaks
            if (!done)
                done = smo_sendMsgPlayerSpinAttack(other, my, combo);
            if (!done && enemy)
                done = smo_sendMsgPlayerKick(other, my);
            if (done)
                sm64_log("sm64: hit something (action %#x)", a);
        }
        return true;
    }
    uint32_t type = field<uint32_t>(other, cSensorType);
    bool target = type >= 6 && field<void*>(other, cSensorParent) != body;   // not his own, nor eyes
    if (target) {
        // a ground pound hits what is right under him: landing, or falling onto its top. Odyssey's feet send the
        // object hip drop (glowing ground-pound spots, posts, switches; bouncing back off some) and the plain one
        if (a == ACT_GROUND_POUND_LAND || a == ACT_GROUND_POUND) {
            bool hasLanded = a == ACT_GROUND_POUND_LAND;
            if ((hasLanded || me->state.velocity[1] < 0) && isUnderPound(other, hasLanded) && hitOnce(other)) {
                bool done = smo_sendMsgPlayerObjHipDropReflect(other, my, combo);
                if (!done)
                    done = smo_sendMsgPlayerObjHipDrop(other, my, combo);
                if (!done)
                    smo_sendMsgPlayerHipDrop(other, my, combo);
            }
        } else if ((enemy || type == 10 || type == 11) && (a & ACT_FLAG_AIR) && me->state.velocity[1] < 0 &&
                   me->stompFrame != me->frame && fromAbove(other)) {
            // a stomp: Odyssey's own (rs::trySendMsgPlayerAttackTrample), else its feet's reflect-or-trample,
            // which bosses (Broodals, Topper) take
            if (smo_trySendMsgPlayerAttackTrample(body, my, other) || smo_sendMsgPlayerReflectOrTrample(other, my, combo)) {
                me->bounce = true;                         // SM64's bounce off an enemy
                me->stompFrame = me->frame;
            }
        }
    }
    return false;
}

// a spin jump as high as Odyssey's (60 units a frame from a hat trampoline, 50 on the Moon, more from a ground pound):
// Odyssey Mario rises against 1.5 a frame, SM64 Mario against 4 a tick (both scaled alike on the Moon), then he spins down
static float spinJumpSpeed(const void* msg) {
    float power = 0.0f;
    if (!smo_tryGetRequestPlayerSpinJumpInfo(&power, msg) || power <= 0.0f)
        power = 60.0f;
    return power * sqrtf(4.0f / 1.5f);
}

    // ---- the caps and their music ----
    // the D-pad: Left wing, Right metal, Down vanish
    void updateCaps() {
        static int sLimited[2] = { -1, -1 };
        int& limited = sLimited[me - sMarios];
        if (gSettings.limitCaps != limited) {           // the rules changed: start again, no cap
            limited = gSettings.limitCaps;
            me->capsOn = 0;
            me->capsLocked = false;
            me->capChanged = true;
        }
        if (!isOut(*me) || me->hasMenu || me->isHeld)
            return;
        uint32_t pick = pad(smo_isPadTriggerLeft)                             ? MARIO_WING_CAP
                        : pad(smo_isPadTriggerRight)                          ? MARIO_METAL_CAP
                        : !gSettings.snapshot && pad(smo_isPadTriggerDown)    ? MARIO_VANISH_CAP
                                                                              : 0;
        if (pick && !gSettings.limitCaps) {
            me->capsOn ^= pick;                         // a toggle; they stack
            me->capChanged = true;
        } else if (pick && !me->capsLocked && !(me->capsOn & pick)) {
            me->capsOn = pick;                          // SM64's rules: this one, then none until a moon
            me->capsLocked = true;
            me->capChanged = true;
        }
        if (pick)
            sm64_log("sm64: player %d: caps %#x%s", int(me - sMarios) + 1, me->capsOn, me->capsLocked ? " (locked)" : "");
    }

    uint32_t wornCaps(const Mario64& m) { return m.on && m.id >= 0 ? m.state.flags & cSpecialCaps : 0; }
    bool isDancing(const Mario64& m) { return m.on && m.id >= 0 && (m.shineGet || isStarDance(m.state.action)); }

    // libsm64 has one music for all Marios, and it stops when any of them loses his cap; Odyssey's music waits meanwhile
    void updateMusic(void* player) {
        static int sLastSetting = -1;
        static bool sWore[2], sIsPaused;
        uint32_t worn = 0;
        bool isLost = false;
        for (int i = 0; i < 2; i++) {
            uint32_t caps = wornCaps(sMarios[i]);
            isLost |= sWore[i] && !caps;
            sWore[i] = caps;
            worn |= caps;
        }
        bool isChanged = sLastSetting >= 0 && sLastSetting != gSettings.noCapMusic;
        sLastSetting = gSettings.noCapMusic;
        if (worn && sReady && (isChanged || isLost)) {
            sm64_lock();
            if (!gSettings.noCapMusic)
                sm64_play_cap_music(uint16_t((4 << 8) | ((worn & MARIO_METAL_CAP) ? 0x0F : 0x0E)));   // SEQ_EVENT_METAL_CAP / POWERUP
            else if (isChanged)
                sm64_stop_background_music(sm64_get_current_background_music());
            sm64_unlock();
        }
        const void* audioUser = static_cast<uint8_t*>(player) + cActorAudioUser;
        bool isPlaying = (worn && !gSettings.noCapMusic) || isDancing(sMarios[0]) || isDancing(sMarios[1]);   // or SM64's star jingle
        if (isPlaying && !smo_isPauseActiveBgm(audioUser)) {
            smo_pauseActiveBgm(audioUser, 30);
            sIsPaused = true;
        } else if (!isPlaying && sIsPaused) {
            smo_resumeActiveBgm(audioUser, 30);
            sIsPaused = false;
        }
    }

    void freeCaps() {
        for (Mario64& m : sMarios) {
            if (m.capsLocked)
                sm64_log("sm64: a moon: the caps are free again");
            m.capsLocked = false;
        }
    }

    // ---- his player's frame ----
    void watchMoons(void* player) {
        bool isOrdinary = smo_isActiveDemoShineGet(player) && !smo_isActiveDemoShineMainGet(player) && !smo_isActiveDemoShineGrandGet(player);
        bool shine = isOut(*me) && isOrdinary;
        if (shine && !me->shineGet) {
            me->starGrab = true;
            sm64_log("sm64: moon: SM64's star dance");
        }
        me->shineGet = shine;
        bool anyMoon = smo_isActiveDemoShineGet(player) || smo_isActiveDemoShineMainGet(player) || smo_isActiveDemoShineGrandGet(player);
        if (anyMoon && !me->anyMoon)                    // the story's and multi moons too
            freeCaps();
        me->anyMoon = anyMoon;
    }

    void drawAt(const float* at) {
        memcpy(me->drawPos, at, sizeof(me->drawPos));
        me->isDrawn = true;
    }

    // Cappy, before the hidden Odyssey Mario moves
    void watchCappy(void* cap) {
        if (me->id >= 0 && cap && !smo_hackCapIsHide(cap)) {   // jumping into Cappy: a triple jump
            const float* c = smo_getTrans(cap);
            float* prev = me->capPos;
            float speed = fabsf(c[0] - prev[0]) + fabsf(c[1] - prev[1]) + fabsf(c[2] - prev[2]);
            memcpy(prev, c, sizeof(me->capPos));
            me->capAwayFrames++;
            me->capStillFrames = speed < 12.0f ? me->capStillFrames + 1 : 0;
            // hovering: still for a while, well after the throw (flying out and coming back he is fast; the first frames
            // after the throw and the last before the catch don't count)
            bool hovering = me->capAwayFrames > 15 && me->capStillFrames >= 5;
            me->capHovering = hovering;
            // his body (feet to head) against Cappy: further than Odyssey Mario's own catch reaches, so this comes first
            float dx = c[0] - me->curPos[0], dz = c[2] - me->curPos[2];
            float dy = c[1] - fminf(fmaxf(c[1], me->curPos[1] + 20.0f), me->curPos[1] + 140.0f);
            float d = sqrtf(dx * dx + dy * dy + dz * dz);
            if (!me->capJumped && hovering && d < 150.0f && (me->state.action & ACT_FLAG_AIR)) {
                me->capJump = me->capJumped = true;
                // (HackCap::requestReturn crashes when called from here; Odyssey Mario, at the same spot, catches him)
                sm64_log("sm64: Cappy jump");
            }
        } else {
            me->capJumped = false;
            me->capAwayFrames = me->capStillFrames = 0;
            me->capHovering = false;
        }
    }

    bool canThrow(uint32_t act) {                       // SM64 actions Cappy can be thrown from
        return act == 0x0C400201 /* idle */ || act == 0x04000440 /* walking, running */ ||
               act == 0x00000443 /* turning around */ || act == 0x00000444 /* finish turning around */ ||
               act == 0x0400044A /* decelerating */ || act == 0x04000445 /* braking */ ||
               act == 0x0C00023D /* braking stop */ || (act >= 0x0C000230 && act <= 0x0C000233) /* landing stops */ ||
               act == 0x0800022F || act == 0x0800023A || act == 0x0800023B /* backflip, triple, long jump stops */ ||
               act == ACT_JUMP || act == ACT_DOUBLE_JUMP || act == ACT_TRIPLE_JUMP ||
               act == 0x03000886 /* wall kick, jumping off a pole or tree */ || act == 0x0300088D /* top of a pole */ ||
               act == 0x108008A4 /* twirling: a spin throw */ ||
               act == 0x010008A6 || act == 0x010008AD /* forward, backward rollout (falling forward, backward) */ ||
               act == 0x0100088C /* freefall */ || act == 0x01000889 /* jumping out of water */ ||
               act == 0x380022C0 /* water idle */ || act == 0x300024D0 /* swimming */ ||
               act == 0x300024D2 /* swimming faster (flutter kick) */ || act == 0x300024D1 /* slowing down */ ||
               act == 0x300022C2 /* stopping swimming */;
    }

    void updateVariant() {                              // the menu's Lighting
        int v = gSettings.lighting;
        if (v == me->variant)
            return;
        if (v >= 0 && v < cNumVariants && me->draws[v]) {
            clearMesh(me->draws[me->variant]);
            me->variant = v;
            me->variantWait = 3;                        // never both draw actors in flight in the same frames
            sm64_log("sm64: lighting variant %d", v);
        } else {
            gSettings.lighting = me->variant;           // that material is missing
        }
    }

    // false: not this frame
    bool create(void* player) {
        // With two of them, one moves on the even frames and the other one on the odd ones
        const Mario64& other = sMarios[&sMarios[0] == me];
        if (me == &sMarios[1] && isOut(other) && (other.frame & 1)) {
            setOdysseyVisible(player, false);
            return false;
        }
        const float* trans = smo_getTrans(player);
        static const float zero[3] = {};
        loadCollision(player, trans, zero);
        sm64_lock();
        me->id = sm64_mario_create(trans[0], trans[1], trans[2]);
        sm64_unlock();
        if (me->id < 0) {                               // no floor here: try again next frame
            sm64_log("sm64: no floor under (%.0f, %.0f, %.0f)", trans[0], trans[1], trans[2]);
            return false;
        }
        const float* q = smo_getQuat(player);           // he faces where Odyssey Mario does (doors, captures)
        float yaw = atan2f(2.0f * (q[0] * q[2] + q[3] * q[1]), 1.0f - 2.0f * (q[0] * q[0] + q[1] * q[1]));
        sm64_lock();
        sm64_set_mario_health(me->id, me->health);
        sm64_set_mario_faceangle(me->id, yaw);
        sm64_unlock();
        memcpy(me->prevPos, trans, sizeof(me->prevPos));
        memcpy(me->curPos, trans, sizeof(me->curPos));
        memset(&me->state, 0, sizeof(me->state));
        me->state.faceAngle = yaw;
        me->prevWedges = -1;
        me->frame = 0;
        sm64_log("sm64: player %d's Mario %d created at (%.0f, %.0f, %.0f)", int(me - sMarios) + 1, me->id, trans[0], trans[1], trans[2]);
        return true;
    }

    // out of the world: nothing of him is left to see or to touch
    void remove() {
        deleteMario();
        if (me->actor)
            updateAttackSensor(me->actor);              // back to Odyssey's spin
        for (void* dd : me->draws)
            clearMesh(dd);
        me->isDrawn = false;
    }
}

namespace mario64 {
    bool isOn(int player) { return sMarios[player].on; }
    bool isOut(int player) { return ::isOut(sMarios[player]); }

    // ---- coming and going ----
    static int sIniting = -1;

    void forgetStage() {
        for (int i = 0; i < 2; i++) {
            As as(i);
            deleteMario();
            me->on = false;
            me->actor = me->input = me->seKeeper = me->bodySensor = me->lastGroundSensor = nullptr;
            me->poleParts = nullptr;
            memset(me->draws, 0, sizeof(me->draws));
            me->isDrawn = me->attackOn = me->hacking = me->dying = me->isHeld = me->isHeldHidden = me->shineGet = false;
        }
        sIniting = -1;
    }

    bool startInit(int player, const char* suit, const char* hat) {
        As as(player);
        deleteMario();
        me->on = wardrobe::isMario64(player) && setup();
        sIniting = player;
        if (me->on)
            setOutfit(suit, hat);
        return me->on;
    }

    void endInit(int player, void* actor, const void* initInfo) {
        As as(player);
        sIniting = -1;
        me->actor = actor;
        me->input = field<void*>(actor, cPlayerInput);
        me->seKeeper = nullptr;
        if (void* audio = field<void*>(actor, cActorAudioKeeper))
            me->seKeeper = field<void*>(audio, cAudioSeKeeper);
        memset(me->draws, 0, sizeof(me->draws));
        me->resetNeeded = true;
        me->health = cFullHealth;
        me->heal = me->deathTicks = 0;
        me->fill = false;
        me->dying = me->hacking = me->demoFrozen = me->demoMoves = me->shineGet = me->anyMoon = false;
        me->attackOn = me->moonKnown = me->isHeld = me->isHeldHidden = me->isDrawn = me->starGrab = false;
        me->poleParts = nullptr;
        if (!me->on)
            return;
        static const float zero[3] = {}, ident[4] = { 0, 0, 0, 1 };
        for (int v = 0; v < cNumVariants; v++) {
            void* dd = smo_createDynamicDrawActor(initInfo, 3 * SM64_GEO_MAX_TRIANGLES, cArchives[v], true);
            if (!dd) {
                sm64_log("sm64: could not create the draw actor %s", cArchives[v]);
                continue;
            }
            smo_setTrans(dd, zero);
            smo_setQuat(dd, ident);
            smo_makeActorAlive(dd);
            me->draws[v] = dd;
        }
        me->variant = gSettings.lighting;
        for (int v = 0; v < cNumVariants && !me->draws[me->variant]; v++)   // one that is missing: the first that is there
            if (me->draws[v])
                me->variant = v;
        sm64_log("sm64: player %d is Mario 64, lighting variant %d", player + 1, me->variant);
    }

    void leave(int player) {
        As as(player);
        if (!me->on)
            return;
        remove();
        me->hacking = me->dying = me->demoMoves = me->isHeld = me->isHeldHidden = false;
        me->resetNeeded = true;
    }

    void enter(int player, bool isRevived) {
        As as(player);
        if (isRevived || me->health < 0x100)
            me->health = cFullHealth;
        me->deathTicks = 0;
        me->dying = me->hacking = false;
        me->resetNeeded = true;
    }

    void floatAt(int player, const float* at) {
        As as(player);
        if (!me->on || !me->geo.numTrianglesUsed)
            return;
        drawAt(at);
    }
    void die(int player) {
        As as(player);
        if (!me->on || !me->actor)
            return;
        me->dying = true;
        me->dyingFrames = 0;
        memcpy(me->curPos, smo_getTrans(me->actor), sizeof(me->curPos));
    }
    void warped(int player) { sMarios[player].resetNeeded = true; }

    // ---- his player's movement ----
    void beforeMove(int player, void* actor, int port, bool hasMenu) {
        As as(player);
        me->actor = actor;
        me->port = port;
        me->hasMenu = hasMenu;
        me->phase = Phase::Odyssey;
        if (me->talkFrames)
            me->talkFrames--;
        me->throwing = false;
        if (player == 0 && sReady)
            updateMusic(actor);
        if (!me->on)
            return;
        void* input = me->input = field<void*>(actor, cPlayerInput);
        watchMoons(actor);
        if (!me->moonKnown) {
            me->moonKnown = true;
            me->moonWorld = isMoonWorld(actor);
            sm64_log("sm64: %s gravity", me->moonWorld ? "moon" : "normal");
        }
        if (me->dying) {                                // Odyssey's death: SM64 Mario stays where he fell, as he fell
            me->phase = Phase::Dying;
            return;
        }
        if (::isOut(*me) && !me->shineGet && smo_isActiveDemo(actor) && !odysseyTakesOver(actor)) {
            // a demo without the player (the camera showing something): SM64 Mario waits where he is, as he is,
            // unless the demo moves Odyssey Mario after all
            if (!me->demoFrozen)
                sm64_log("sm64: demo without the player: SM64 Mario waits");
            me->demoFrozen = true;
            me->phase = Phase::Frozen;
            return;
        }
        me->demoFrozen = false;
        if (!me->hacking && odysseyTakesOver(actor))
            enterCapture(actor, input);
        if (me->hacking) {                              // a capture or a cutscene: Odyssey has the controls until it ends
            if (odysseyTakesOver(actor) || (me->demoMoves && smo_isActiveDemo(actor)))
                return;
            me->hacking = false;
            me->demoMoves = false;
            me->resetNeeded = true;                     // SM64 Mario comes back where Odyssey Mario is
            me->ignoreJump = true;                      // the A that ended a conversation
            sm64_log("sm64: capture, cutscene or 2D over");
        }
        me->phase = Phase::Normal;
        if (input)                                      // Odyssey Mario ignores the pad: no Odyssey moves
            field<int32_t>(input, cInputDisableCount) = 2;
        void* cap = field<void*>(actor, cPlayerHackCap);
        watchCappy(cap);
        me->throwAction = me->state.action;
        me->throwing = me->id >= 0 && cap && canThrow(me->throwAction) && gSettings.cappy && !hasMenu && !me->isHeld && !wearsHat() &&
                       (pad(smo_isPadTriggerX) || isShaken(*me)) && smo_hackCapIsPutOn(cap);
        me->throwNow = me->throwing;                    // PlayerInput::isTriggerSpinCap says yes during this movement
    }

    void afterMove(int player) {
        As as(player);
        void *actor = me->actor, *input = me->input;
        me->throwNow = false;
        if (me->phase == Phase::Odyssey)
            return;
        if (me->phase == Phase::Dying && ++me->dyingFrames > 360) {     // Odyssey never took it over (the scene would have reloaded)
            sm64_log("sm64: Odyssey's death did not start: Mario respawns with full health");
            enter(player, true);
            return;
        }
        if (me->phase == Phase::Frozen) {
            const float* t = smo_getTrans(actor);
            if (fabsf(t[0] - me->curPos[0]) + fabsf(t[1] - me->curPos[1]) + fabsf(t[2] - me->curPos[2]) > 5.0f) {
                me->demoFrozen = false;
                me->demoMoves = true;
                enterCapture(actor, input);
                return;
            }
        }
        if (me->phase != Phase::Normal) {
            smo_setTrans(actor, me->curPos);
            setOdysseyVisible(actor, false);
            drawAt(me->curPos);
            return;
        }
        if (me->throwing) {
            me->punch = true;
            me->spinThrow = me->throwAction == 0x108008A4;
            me->capJumped = false;
            me->capAwayFrames = me->capStillFrames = 0;
        }
        if (odysseyTakesOver(actor)) {                  // Cappy captured something, or a cutscene began, just now
            enterCapture(actor, input);
            return;
        }
        if (!input)
            return;
        updateVariant();
        updateView(actor, smo_getTrans(actor));
        updateCaps();

        if (me->resetNeeded)
            deleteMario();
        me->resetNeeded = false;
        if (me->id < 0 && !create(actor))
            return;
        me->bodySensor = smo_getHitSensor(actor, "Body");
        if (!me->isHeld)
            carryOnPlatform(actor);
        if ((me->frame++ & 1) == 0) {                   // SM64 runs at 30 Hz
            tick(actor, input);
            if (me->id < 0)
                return;
        }

        // between ticks: halfway, so the 60 Hz camera moves smoothly
        float pos[3];
        float t = (me->frame & 1) ? 0.5f : 1.0f;
        for (int i = 0; i < 3; i++)
            pos[i] = me->prevPos[i] + (me->curPos[i] - me->prevPos[i]) * t;
        smo_setTrans(actor, pos);
        smo_setVelocityZero(actor);
        {   // Odyssey Mario faces where SM64 Mario does: Cappy flies that way
            float half = me->state.faceAngle * 0.5f, q[4] = { 0.0f, sinf(half), 0.0f, cosf(half) };
            smo_setQuat(actor, q);
        }
        setOdysseyVisible(actor, false);
        updateAttackSensor(actor);
        drawAt(pos);
    }

    void wait(int player) {
        As as(player);
        if (!::isOut(*me))
            return;
        drawAt(me->curPos);
    }

    void draw() {
        for (int i = 0; i < 2; i++) {
            As as(i);
            if (!me->isDrawn)
                continue;
            me->isDrawn = false;
            if (me->isHeld && me->isHeldHidden)
                clearMesh(me->draws[me->variant]);
            else
                submitMesh();
        }
    }

    // ---- what happens to him ----
    bool isMoonJingle() {
        for (const Mario64& m : sMarios)
            if (isDancing(m) || (m.on && m.id >= 0 && m.starGrab))
                return true;
        return false;
    }
    void gotMoon(int collector) {
        freeCaps();
        if (!isOut(collector))
            return;
        sMarios[collector].starGrab = true;
        sm64_log("sm64: moon: SM64's star dance (player %d)", collector + 1);
    }
    void heal(int player, uint32_t counter) {
        if (sMarios[player].on)
            sMarios[player].heal += counter;
    }

    void fill(int player) {
        if (!sMarios[player].on)
            return;
        sMarios[player].health = cFullHealth;
        sMarios[player].heal = 0;
        sMarios[player].fill = true;
    }
    bool isFull(int player) { return !sMarios[player].on || sMarios[player].health >= 0x800; }

    bool attackSensor(int player, void* my, void* other) {
        As as(player);
        return ::isOut(*me) && !me->isHeld && touch(me->actor, smo_getHitSensor(me->actor, "SpinAttack"), my, other);
    }

    // jump requests (hat trampolines, spin requests) launch him: a spin jump as SM64's twirl, a plain or trample jump as a
    // triple jump
    bool receiveMsg(int player, const void* msg) {
        As as(player);
        if (!::isOut(*me) || !msg || !smo_isMsgPlayerJumpRequestAll(msg))
            return false;
        bool isSpin = smo_isMsgRequestPlayerSpinJump(msg);
        if (me->isHeld)
            return true;
        if (isSpin)
            me->spinJump = spinJumpSpeed(msg);
        else
            me->spring = 2;
        sm64_log("sm64: jump request (%s)", isSpin ? "spin" : "jump");
        return true;                                    // he jumps, whatever the hidden Odyssey Mario can do
    }

    // ---- carrying each other ----
    constexpr float cGrabReach = 150.0f;                // a punch reaches the other player this far in front of him
    constexpr float cInArmsForward = 45.0f, cInArmsUp = 60.0f;

    bool isHeld(int player) { return sMarios[player].on && sMarios[player].isHeld; }
    bool canCarry(int player) {
        const Mario64& m = sMarios[player];
        return !m.on || (::isOut(m) && !m.dying && m.health >= 0x100);
    }
    bool isPunching(int player, const float* at, float radius) {
        const Mario64& m = sMarios[player];
        if (!::isOut(m) || m.throwPunch || (m.state.action != ACT_PUNCHING && m.state.action != ACT_MOVE_PUNCHING))
            return false;
        float fx = sinf(m.state.faceAngle), fz = cosf(m.state.faceAngle);
        float dx = at[0] - m.curPos[0], dy = at[1] - m.curPos[1], dz = at[2] - m.curPos[2];
        float ahead = dx * fx + dz * fz, side = fabsf(dx * fz - dz * fx);
        return ahead > -20.0f - radius && ahead < cGrabReach + radius && side < 90.0f + radius && fabsf(dy) < 120.0f + radius;
    }
    bool pickUp(int player) {
        sm64_lock();
        bool ok = sm64_mario_pick_up(sMarios[player].id, 0);   // a light pick-up: he can walk, jump and throw
        sm64_unlock();
        return ok;
    }
    int heldStatus(int player) {
        if (!isOut(player))
            return 0;
        sm64_lock();
        int status = sm64_mario_held_status(sMarios[player].id);
        sm64_unlock();
        return status;
    }
    void dropHeld(int player) {
        if (!isOut(player))
            return;
        sm64_lock();
        sm64_mario_drop_held(sMarios[player].id);
        sm64_unlock();
    }
    float facing(int player) { return sMarios[player].state.faceAngle; }
    void hands(int player, float* at, float* yaw) {
        const Mario64& m = sMarios[player];
        *yaw = m.state.faceAngle;
        at[0] = m.drawPos[0] + sinf(*yaw) * cInArmsForward;
        at[1] = m.drawPos[1] + cInArmsUp;
        at[2] = m.drawPos[2] + cosf(*yaw) * cInArmsForward;
    }
    // Rocks and small nuts are held 40 to 65 in front of this, big nuts 20 above it. Not into a wall: he would throw them behind it.
    void handsMtx(int player, bool isUp, float* mtx) {
        constexpr float cReach = 85.0f;
        const Mario64& m = sMarios[player];
        float fx = sinf(m.state.faceAngle), fz = cosf(m.state.faceAngle), forward = isUp ? 75.0f : 20.0f, up = isUp ? 45.0f : 55.0f;
        float at[3] = { m.drawPos[0] + fx * cReach, m.drawPos[1], m.drawPos[2] + fz * cReach };
        keepOutOfWalls(m.actor, m.drawPos, at);
        const float rows[12] = {
            fz, 0, fx, at[0] - fx * (cReach - forward),
            0, 1, 0, m.drawPos[1] + up,
            -fx, 0, fz, at[2] - fz * (cReach - forward),
        };
        memcpy(mtx, rows, sizeof(rows));
    }
    void startHeld(int player) {
        As as(player);
        if (!::isOut(*me))
            return;
        me->isHeld = true;
        me->isHeldHidden = false;
        sm64_lock();
        sm64_mario_drop_held(me->id);
        sm64_unlock();
        sm64_play_sound_global(cSoundHit);
    }
    void hideHeld(int player, bool isHidden) { sMarios[player].isHeldHidden = isHidden; }
    void push(int player, const float* by) {
        As as(player);
        if (!::isOut(*me) || me->isHeld || me->dying || (me->state.action & (ACT_FLAG_HANGING | ACT_FLAG_ON_POLE)))
            return;
        float to[3] = { me->curPos[0] + by[0], me->curPos[1], me->curPos[2] + by[2] };
        keepOutOfWalls(me->actor, me->curPos, to);
        for (int i = 0; i < 3; i += 2) {
            float moved = to[i] - me->curPos[i];
            me->curPos[i] += moved;
            me->prevPos[i] += moved;
            me->state.position[i] += moved;
        }
        sm64_lock();
        sm64_set_mario_position(me->id, me->curPos[0], me->curPos[1], me->curPos[2]);
        sm64_unlock();
    }
    void hold(int player, const float* at, float yaw, const float* mtx) {
        As as(player);
        if (!me->isHeld || !::isOut(*me))
            return;
        if ((me->isTurned = mtx))
            memcpy(me->heldMtx, mtx, sizeof(me->heldMtx));
        sm64_lock();
        sm64_set_mario_position(me->id, at[0], at[1], at[2]);
        sm64_set_mario_velocity(me->id, 0, 0, 0);
        sm64_set_mario_forward_velocity(me->id, 0);
        sm64_set_mario_faceangle(me->id, yaw);
        if (me->state.action != ACT_GRABBED)
            sm64_set_mario_action(me->id, ACT_GRABBED);
        sm64_unlock();
        memcpy(me->curPos, at, sizeof(me->curPos));
        memcpy(me->prevPos, at, sizeof(me->prevPos));
        memset(me->state.velocity, 0, sizeof(me->state.velocity));
        drawAt(at);
    }
    void release(int player, Release how, const float* from) {
        As as(player);
        if (!me->isHeld)
            return;
        me->isHeld = me->isHeldHidden = false;
        if (!::isOut(*me))
            return;
        float at[3];
        memcpy(at, me->curPos, sizeof(at));
        if (from)
            keepOutOfWalls(me->actor, from, at);
        float yaw = me->state.faceAngle, fx = sinf(yaw), fz = cosf(yaw);
        sm64_lock();
        sm64_set_mario_position(me->id, at[0], at[1], at[2]);
        sm64_set_mario_action(me->id, how == Release::Throw ? ACT_THROWN_FORWARD : how == Release::Jump ? ACT_JUMP : cActFreefall);
        if (how == Release::Throw) {
            sm64_set_mario_forward_velocity(me->id, 48.0f);
            sm64_set_mario_velocity(me->id, fx * 48.0f, 36.0f, fz * 48.0f);
        }
        sm64_unlock();
        memcpy(me->curPos, at, sizeof(me->curPos));
        memcpy(me->prevPos, at, sizeof(me->prevPos));
    }

    // ---- what is shown about him ----
    Hud hud(int player) {
        const Mario64& m = sMarios[player];
        Hud hud = {};
        hud.show = isOut(player) && !smo_isActiveDemo(m.actor);
        if (!hud.show)
            return hud;
        uint32_t caps = m.state.flags;
        hud.caps = ((caps & MARIO_WING_CAP) ? 1u : 0u) | ((caps & MARIO_METAL_CAP) ? 2u : 0u) | ((caps & MARIO_VANISH_CAP) ? 4u : 0u);
        hud.locked = gSettings.limitCaps && m.capsLocked ? 7u & ~hud.caps : 0u;
        hud.vanishSlot = !gSettings.snapshot;
        return hud;
    }

    // The life gauge (CounterLife, the life-up and assist mode ones too): their layouts (libsm64/switch/material/mkhud.py)
    // hold SM64's power meter in a hidden pane "Sm64" next to Odyssey's "Life". Pane visibility stays as set, so the
    // gauge's appearing and waiting states are enough.
    // With a Life-Up Heart its gauge is the meter he is losing, and the normal one waits, full.
    void updateGauge(void* counterLife, int player, bool isLifeUp) {
        static const char* const cWedges[8] = { "Sm64Wedge1", "Sm64Wedge2", "Sm64Wedge3", "Sm64Wedge4",
                                                "Sm64Wedge5", "Sm64Wedge6", "Sm64Wedge7", "Sm64Wedge8" };
        const Mario64& m = sMarios[player];
        if (!m.on)
            return;                                     // (a layout without the meter is never asked for it)
        void* layout = static_cast<char*>(counterLife) + 8;    // its al::IUseLayout
        smo_hidePane(layout, "Life");
        bool hasHeart = hasLifeUp(player);
        isLifeUp && !hasHeart ? smo_hidePane(layout, "Sm64") : smo_showPane(layout, "Sm64");
        int wedges = hasHeart && !isLifeUp ? 8 : m.health >> 8;                     // SM64's HUD: health / 0x100, the remainder hidden
        for (int k = 0; k < 8; k++)
            k + 1 == wedges ? smo_showPane(layout, cWedges[k]) : smo_hidePane(layout, cWedges[k]);
    }
}

// ---- hooks ----

// PlayerStateCapCatchPop::appear: Odyssey's jump off Cappy, which the hidden Odyssey Mario would do: SM64 Mario's triple
// jump instead
HkTrampoline capCatchPopHook = [](TrampolineStatic(), void* state) -> void {
    // not his throw or his catch, and only in the air (on the ground he just catches Cappy, as in Odyssey)
    Mario64* m = current();
    if (m && !m->capJumped && m->capHovering && (m->state.action & ACT_FLAG_AIR)) {
        m->capJump = m->capJumped = true;
        sm64_log("sm64: Cappy jump (Odyssey's touch)");
    }
    orig(state);
};

// PlayerSpinCapAttack::startCapThrow: Cappy flies where SM64 Mario faces (the hidden Odyssey Mario's facing is stale).
// The horizontal unit vector among the arguments is the throw direction; the others (position, up) stay
HkTrampoline capThrowHook = [](TrampolineStatic(), void* attack, const float* a, const float* b, float f, bool flag,
                               const float* c) -> void {
    Mario64& m = sMarios[runningPlayer()];
    if (!m.on || m.hacking)
        return orig(attack, a, b, f, flag, c);
    float dir[3] = { sinf(m.state.faceAngle), 0.0f, cosf(m.state.faceAngle) };
    if (m.spinThrow) {                                  // as the throw out of Odyssey's spin (setupAttackInfo)
        field<uint16_t>(attack, cSpinCapThrowType) = 0x101;
        field<float>(attack, cSpinCapSpinAxis) = 1.0f;
        field<float>(attack, cSpinCapSpinAxis + 4) = 0.0f;
        m.spinThrow = false;
    }
    float va[3], vb[3], vc[3];
    memcpy(va, a, 12);
    memcpy(vb, b, 12);
    memcpy(vc, c, 12);
    for (float* v : { va, vb, vc }) {
        float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (len > 0.9f && len < 1.1f && fabsf(v[1]) < 0.5f)
            memcpy(v, dir, 12);
    }
    orig(attack, va, vb, f, flag, vc);
};

// rs::getInitCapTypeName: his Odyssey Mario always wears the Mario 64 costume's cap, in the colour of his own, so the thrown
// Cappy is SM64's cap
HkTrampoline capTypeHook = [](TrampolineStatic(), const void* initInfo) -> const char* {
    const char* name = orig(initInfo);
    return mario64::sIniting >= 0 && sMarios[mario64::sIniting].on && mario64Color(name) < 0 ? "Mario64" : name;
};

// PlayerInput::isHoldSpinCap: holding X keeps Cappy hovering
HkTrampoline spinCapHoldHook = [](TrampolineStatic(), const void* input) -> bool {
    Mario64* m = findInput(input);
    return m && !m->hacking ? m->port != cNoPad && smo_isPadHoldX(m->port) : orig(input);
};
// PlayerInput::isTriggerSpinCap: X throws Cappy (the pad is disabled for Odyssey Mario otherwise)
HkTrampoline spinCapTriggerHook = [](TrampolineStatic(), const void* input) -> bool {
    Mario64* m = findInput(input);
    return (m && m->throwNow) || orig(input);
};
// PlayerEquipmentFunction::isTriggerCapAction: Bowser's hat punches with X, Y or a shake
HkTrampoline hatPunchHook = [](TrampolineStatic(), const void* user) -> bool {
    Mario64* m = findInput(field<void*>(const_cast<void*>(user), 24));
    if (!m || m->hacking)
        return orig(user);
    return !m->hasMenu && !m->isHeld && ((m->port != cNoPad && (smo_isPadTriggerX(m->port) || smo_isPadTriggerY(m->port))) || isShaken(*m));
};
// PlayerInput::isTriggerAppendCapAttack: shaking the controller while Cappy is out sends him to what is near (a capture, a coin)
HkTrampoline capHomingHook = [](TrampolineStatic(), const void* input, bool isSeparate) -> bool {
    Mario64* m = findInput(input);
    return m && !m->hacking ? !m->hasMenu && !m->isHeld && isShaken(*m) : orig(input, isSeparate);
};
// PlayerInput::getStickCameraRaw: the camera reads its stick through the player's input, which is disabled; it keeps the stick
struct StickValue { float x, y; };
HkTrampoline cameraStickHook = [](TrampolineStatic(), void* input) -> StickValue {
    Mario64* m = findInput(input);
    if (!m)
        return orig(input);
    uint8_t disabled = field<uint8_t>(input, cInputDisabled);
    field<uint8_t>(input, cInputDisabled) = 0;
    StickValue v = orig(input);
    field<uint8_t>(input, cInputDisabled) = disabled;
    return v;
};

// ---- talking, wardrobes, signs: all that A is for ----
// The hidden Odyssey Mario has no pad and no state of his own to judge by: SM64 Mario's counts.
static bool canTalk(const Mario64& m, bool isSwimming) {
    uint32_t a = m.state.action;
    constexpr uint32_t cStationary = 0x00000200;
    return isOut(m) && !m.isHeld && !m.dying && !m.hasMenu && !m.starGrab && !isStarDance(a) && (a & cStationary) &&
           !(a & ACT_FLAG_ATTACKING) && mario64::heldStatus(int(&m - sMarios)) != 1 &&
           (isSwimming ? (a & ACT_FLAG_SWIMMING) != 0 : onGround(a));
}
// PlayerJudgeTalkGround::judge (al::LiveActor const* at 8)
HkTrampoline talkJudgeHook = [](TrampolineStatic(), const void* judge) -> bool {
    Mario64* m = find(field<void*>(const_cast<void*>(judge), 8));
    return m && isOut(*m) ? canTalk(*m, false) : orig(judge);
};
HkTrampoline talkSwimHook = [](TrampolineStatic(), const void* actor) -> bool {
    Mario64* m = current();
    return m ? canTalk(*m, true) : orig(actor);
};
// PlayerInput::isTriggerStartTalk
HkTrampoline talkInputHook = [](TrampolineStatic(), const void* input) -> bool {
    Mario64* m = findInput(input);
    return m && isOut(*m) ? !m->hasMenu && m->port != cNoPad && smo_isPadTriggerA(m->port) : orig(input);
};
// rs::isPlayerOnGround: the wardrobes that open by walking in ask it
HkTrampoline playerOnGroundHook = [](TrampolineStatic(), const void* actor) -> bool {
    Mario64* m = current();
    return (m && !m->isHeld && onGround(m->state.action)) || orig(actor);
};
// NpcEventCtrlInfo::requestShowBalloonMessage: something has its "A" sign up, every frame. He must not jump then: Odyssey looks
// for A after he has moved
HkTrampoline talkSignHook = [](TrampolineStatic(), void* ctrl, const void* info) -> void {
    orig(ctrl, info);
    constexpr int cTalkIcon = 2;
    const void* actor = field<void*>(const_cast<void*>(info), 0);
    if (!actor || field<int32_t>(const_cast<void*>(info), 0x10) != cTalkIcon || !field<uint8_t>(const_cast<void*>(info), 0x48) ||
        field<void*>(field<void*>(ctrl, 8), 0) != actor)
        return;                                         // another one's is shown
    const float* at = smo_getTrans(actor);
    auto distance = [&](const float* p) {
        float x = p[0] - at[0], y = p[1] - at[1], z = p[2] - at[2];
        return x * x + y * y + z * z;
    };
    for (int i = 0; i < 2; i++) {
        Mario64& m = sMarios[i];
        if (!canTalk(m, false) && !canTalk(m, true))
            continue;
        const float* other = playerTrans(1 - i);
        if (!other || distance(m.curPos) <= distance(other))
            m.talkFrames = 3;
    }
};

// PlayerJudgeWallCatch / PlayerJudgeWallCatchInputDir::update: the hidden Odyssey Mario never grabs a ledge
// (judge() returns the byte at +80 that update() sets)
constexpr size_t cJudgeResult = 80;
// PlayerJudgePoleClimb::judge: nor a pole, when he is moved onto SM64 Mario (who climbs them his own way)
HkTrampoline poleClimbJudgeHook = [](TrampolineStatic(), const void* judge) -> bool {
    return !sMarios[runningPlayer()].on && orig(judge);
};
HkTrampoline wallCatchJudgeHook = [](TrampolineStatic(), void* judge) -> void {
    orig(judge);
    if (sMarios[runningPlayer()].on)
        field<uint8_t>(judge, cJudgeResult) = 0;
};
HkTrampoline wallCatchInputDirJudgeHook = [](TrampolineStatic(), void* judge) -> void {
    orig(judge);
    if (sMarios[runningPlayer()].on)
        field<uint8_t>(judge, cJudgeResult) = 0;
};

/* Hat trampolines launch what moves into them, and sideways pipes take who runs into them: both ask the actor's velocity,
 * which is zero (SM64 moves Mario, not Odyssey). While they ask, the actor has SM64 Mario's */
struct Sm64Velocity {
    void* actor = nullptr;
    float saved[3];
    Sm64Velocity(void* sensor, bool isPushing = false) {
        Mario64* m = sensor ? find(smo_getSensorHost(sensor)) : nullptr;
        if (!m || !isOut(*m) || m->isHeld)
            return;
        actor = m->actor;
        memcpy(saved, smo_getVelocity(actor), sizeof(saved));
        float velocity[3] = { m->touchVel[0], m->touchVel[1], m->touchVel[2] };
        // against a wall SM64 Mario stands still: pushing the stick that way is moving into it (a pipe in the wall)
        const float* stick = isPushing && m->port != cNoPad ? smo_getLeftStick(m->port) : nullptr;
        if (stick && velocity[0] * velocity[0] + velocity[2] * velocity[2] < 1.0f && stick[0] * stick[0] + stick[1] * stick[1] > 0.25f) {
            velocity[0] = sinf(m->state.faceAngle) * 10.0f;
            velocity[2] = cosf(m->state.faceAngle) * 10.0f;
        }
        smo_setVelocity(actor, velocity);
    }
    ~Sm64Velocity() {
        if (actor)
            smo_setVelocity(actor, saved);
    }
};
HkTrampoline capTrampolineAttackHook = [](TrampolineStatic(), void* self, void* my, void* other) -> uint64_t {
    Sm64Velocity v(other);
    return orig(self, my, other);
};
HkTrampoline capTrampolineMsgHook = [](TrampolineStatic(), void* self, const void* msg, void* other, void* my) -> bool {
    Sm64Velocity v(other);                              // (a stomp or a ground pound)
    return orig(self, msg, other, my);
};
HkTrampoline dokanJudgeHook = [](TrampolineStatic(), void* self, void* player, void* pipe, const void* actor,
                                 const void* info) -> bool {
    Sm64Velocity v(player, true);
    return orig(self, player, pipe, actor, info);
};
// rs::calcPlayerFrontDir: sideways pipes ask whether he faces them. The hidden Odyssey Mario's facing is stale
HkTrampoline playerFrontHook = [](TrampolineStatic(), float* front, const void* actor) -> void {
    orig(front, actor);
    if (Mario64* m = current()) {
        front[0] = sinf(m->state.faceAngle);
        front[1] = 0.0f;
        front[2] = cosf(m->state.faceAngle);
    }
};
// rs::isPlayerInputHoldSquat: pipes take the player in while he holds crouch, whatever he does: crawling, swimming and ground
// pounds too
HkTrampoline holdSquatHook = [](TrampolineStatic(), const void* actor) -> bool {
    Mario64* m = current();
    if (!m)
        return orig(actor);
    As as(runningPlayer());
    return holdsCrouch();
};

// The vanish cap: enemies neither see nor touch SM64 Mario, and he can't touch them (Cappy still captures them).
// al::HitSensor::addHitSensor: the hit check pairs no sensor of his with an enemy's (eyes, bodies, attacks: no sight, push,
// damage or attack either way)
HkTrampoline addHitSensorHook = [](TrampolineStatic(), void* sensor, void* other) -> void {
    for (const Mario64& m : sMarios) {
        if (!vanishOn(m) || !sensor || !other)
            continue;
        void* a = field<void*>(sensor, cSensorParent);
        void* b = field<void*>(other, cSensorParent);
        if ((a == m.actor && isEnemyActor(b)) || (b == m.actor && isEnemyActor(a)))
            return;
    }
    orig(sensor, other);
};
// enemies that look for the player by distance find no one, or only the other player
namespace {
    enum { cAsUsual = -1, cNobody = 2 };
    int seenPlayer(const void* actor) {                 // or 0, 1: only that one
        bool isHidden[2] = { vanishOn(sMarios[0]), vanishOn(sMarios[1]) };
        if ((!isHidden[0] && !isHidden[1]) || !isEnemyActor(actor))
            return cAsUsual;
        int other = isHidden[0] ? 1 : 0;
        return !isHidden[other] && playerTrans(other) ? other : cNobody;
    }
    bool isNear(const void* actor, int player, float d, bool isFlat) {
        const float *t = smo_getTrans(actor), *p = playerTrans(player);
        float dx = p[0] - t[0], dy = isFlat ? 0.0f : p[1] - t[1], dz = p[2] - t[2];
        return dx * dx + dy * dy + dz * dz < d * d;
    }
}
HkTrampoline isNearPlayerHook = [](TrampolineStatic(), const void* actor, float d) -> bool {
    int seen = seenPlayer(actor);
    return seen == cAsUsual ? orig(actor, d) : seen != cNobody && isNear(actor, seen, d, false);
};
HkTrampoline isNearPlayerHHook = [](TrampolineStatic(), const void* actor, float d) -> bool {
    int seen = seenPlayer(actor);
    return seen == cAsUsual ? orig(actor, d) : seen != cNobody && isNear(actor, seen, d, true);
};
HkTrampoline rsIsNearPlayerHHook = [](TrampolineStatic(), const void* actor, float d) -> bool {
    int seen = seenPlayer(actor);
    return seen == cAsUsual ? orig(actor, d) : seen != cNobody && isNear(actor, seen, d, true);
};
HkTrampoline findNearestPlayerActorHook = [](TrampolineStatic(), const void* actor) -> void* {
    int seen = seenPlayer(actor);
    return seen == cAsUsual ? orig(actor) : seen == cNobody ? nullptr : playerActor(seen);
};
HkTrampoline alFindNearestPlayerActorHook = [](TrampolineStatic(), const void* actor) -> void* {
    int seen = seenPlayer(actor);
    return seen == cAsUsual || seen == cNobody ? orig(actor) : playerActor(seen);   // (nobody checks for none)
};
HkTrampoline findNearestPlayerPosHook = [](TrampolineStatic(), float* out, const void* actor) -> bool {
    int seen = seenPlayer(actor);
    if (seen == cAsUsual)
        return orig(out, actor);
    if (seen == cNobody)
        return false;
    memcpy(out, playerTrans(seen), sizeof(float) * 3);
    return true;
};
HkTrampoline alFindNearestPlayerPosHook = [](TrampolineStatic(), const void* actor) -> const float* {
    int seen = seenPlayer(actor);
    return seen == cAsUsual || seen == cNobody ? orig(actor) : playerTrans(seen);
};
// rs::isPlayerEnableToSeeOddSpace: with the vanish cap he sees what the Moe-Eye's glasses show (platforms, blocks)
HkTrampoline oddSpaceHook = [](TrampolineStatic(), const void* actor) -> bool {
    return vanishOn(sMarios[0]) || vanishOn(sMarios[1]) || orig(actor);
};

// The hidden Odyssey Mario stands where SM64 Mario is: Odyssey's own deaths must not take him (SM64 Mario takes the
// hit, and a dead Odyssey Mario can't start a demo: moons never finish, Cappy can't be thrown). Pits stay Odyssey's.
// PlayerActorHakoniwa::checkDamageFromCollision: poison, lava and damaging floors (SM64 Mario burns on them himself)
HkTrampoline collisionDamageHook = [](TrampolineStatic(), void* player) -> void {
    Mario64* m = find(player);
    if (!m || !isOut(*m))
        orig(player);
};
// rs::isPressedCollision: crushed
HkTrampoline pressedHook = [](TrampolineStatic(), const void* collision) -> bool { return !current() && orig(collision); };
// PlayerSandSinkAffect::isSinkDeathHeight: sunk in quicksand
HkTrampoline sinkDeathHook = [](TrampolineStatic(), const void* sink) -> bool { return !current() && orig(sink); };

// PlayerDamageKeeper::damage / damageForce (the argument is the invincibility time: Odyssey's hits are one life each): a hit
// costs SM64 health (2 wedges, SM64's rules: none for metal Mario, more without his cap) and knocks him back; Odyssey's life stays
static bool takesHit(void* keeper, int invalidCount) {
    for (Mario64& m : sMarios) {
        if (!isOut(m) || m.dying || field<void*>(m.actor, cPlayerDamageKeeper) != keeper)
            continue;
        field<bool>(keeper, cKeeperInvalid) = true;
        field<int32_t>(keeper, cKeeperInvalidCount) = invalidCount;
        m.damage = !m.isHeld;
        return true;
    }
    return false;
}
HkTrampoline damageHook = [](TrampolineStatic(), void* keeper, int invalidCount) -> void {
    if (!takesHit(keeper, invalidCount))
        orig(keeper, invalidCount);
};
HkTrampoline damageForceHook = [](TrampolineStatic(), void* keeper, int invalidCount) -> void {
    if (!takesHit(keeper, invalidCount))
        orig(keeper, invalidCount);
};
// PlayerOxygen::reduce: he breathes like SM64 (its health drains under water; metal Mario never drowns)
HkTrampoline oxygenReduceHook = [](TrampolineStatic(), void* oxygen) -> void {
    const Mario64& m = sMarios[runningPlayer()];
    m.on && !m.hacking ? smo_oxygenRecovery(oxygen) : orig(oxygen);
};

// al::SeKeeper::tryRequestPlaySe (requestPlaySe runs into it): the hidden Odyssey Mario is silent (his voice on Cappy throws,
// his steps); SM64 Mario has his own sounds
HkTrampoline seRequestHook = [](TrampolineStatic(), void* keeper, const char* name, float volume, const char* a,
                                const void* params, const void* info, bool flag, const char* b, const float* pos) -> bool {
    for (const Mario64& m : sMarios)
        if (m.on && !m.hacking && keeper && keeper == m.seKeeper)
            return false;
    return orig(keeper, name, volume, a, params, info, flag, b, pos);
};

void mario64::installHooks() {
    capCatchPopHook.installAtSym<"_ZN22PlayerStateCapCatchPop6appearEv">();
    capThrowHook.installAtSym<"_ZN19PlayerSpinCapAttack13startCapThrowERKN4sead7Vector3IfEES4_fbS4_">();
    capTypeHook.installAtSym<"_ZN2rs18getInitCapTypeNameERK14PlayerInitInfo">();
    spinCapHoldHook.installAtSym<"_ZNK11PlayerInput13isHoldSpinCapEv">();
    capHomingHook.installAtSym<"_ZNK11PlayerInput24isTriggerAppendCapAttackEb">();
    spinCapTriggerHook.installAtSym<"_ZNK11PlayerInput16isTriggerSpinCapEv">();
    cameraStickHook.installAtSym<"_ZNK11PlayerInput17getStickCameraRawEv">();
    wallCatchJudgeHook.installAtSym<"_ZN20PlayerJudgeWallCatch6updateEv">();
    wallCatchInputDirJudgeHook.installAtSym<"_ZN28PlayerJudgeWallCatchInputDir6updateEv">();
    poleClimbJudgeHook.installAtSym<"_ZNK20PlayerJudgePoleClimb5judgeEv">();
    capTrampolineAttackHook.installAtSym<"_ZN13CapTrampoline12attackSensorEPN2al9HitSensorES2_">();
    capTrampolineMsgHook.installAtSym<"_ZN13CapTrampoline10receiveMsgEPKN2al9SensorMsgEPNS0_9HitSensorES5_">();
    talkJudgeHook.installAtSym<"_ZNK21PlayerJudgeTalkGround5judgeEv">();
    talkSwimHook.installAtSym<"_ZN2rs22isPlayerEnableTalkSwimEPKN2al9LiveActorE">();
    talkInputHook.installAtSym<"_ZNK11PlayerInput18isTriggerStartTalkEv">();
    playerOnGroundHook.installAtSym<"_ZN2rs16isPlayerOnGroundEPKN2al9LiveActorE">();
    talkSignHook.installAtSym<"_ZN16NpcEventCtrlInfo25requestShowBalloonMessageERK19NpcEventBalloonInfo">();
    hatPunchHook.installAtSym<"_ZN23PlayerEquipmentFunction18isTriggerCapActionEPK19PlayerEquipmentUser">();
    playerFrontHook.installAtSym<"_ZN2rs18calcPlayerFrontDirEPN4sead7Vector3IfEEPKN2al9LiveActorE">();
    dokanJudgeHook.installAtSym<"_ZN21DokanPuppetController17judgeMsgBindStartEPN2al9HitSensorES2_PKNS0_9LiveActorEPK9DokanInfo">();
    holdSquatHook.installAtSym<"_ZN2rs22isPlayerInputHoldSquatEPKN2al9LiveActorE">();
    addHitSensorHook.installAtSym<"_ZN2al9HitSensor12addHitSensorEPS0_">();
    isNearPlayerHook.installAtSym<"_ZN2al12isNearPlayerEPKNS_9LiveActorEf">();
    isNearPlayerHHook.installAtSym<"_ZN2al13isNearPlayerHEPKNS_9LiveActorEf">();
    rsIsNearPlayerHHook.installAtSym<"_ZN2rs13isNearPlayerHEPKN2al9LiveActorEf">();
    findNearestPlayerActorHook.installAtSym<"_ZN2al25tryFindNearestPlayerActorEPKNS_9LiveActorE">();
    findNearestPlayerPosHook.installAtSym<"_ZN2al23tryFindNearestPlayerPosEPN4sead7Vector3IfEEPKNS_9LiveActorE">();
    alFindNearestPlayerActorHook.installAtSym<"_ZN2al22findNearestPlayerActorEPKNS_9LiveActorE">();
    alFindNearestPlayerPosHook.installAtSym<"_ZN2al20findNearestPlayerPosEPKNS_9LiveActorE">();
    oddSpaceHook.installAtSym<"_ZN2rs27isPlayerEnableToSeeOddSpaceEPKN2al9LiveActorE">();
    collisionDamageHook.installAtSym<"_ZN19PlayerActorHakoniwa24checkDamageFromCollisionEv">();
    pressedHook.installAtSym<"_ZN2rs18isPressedCollisionEPK19IUsePlayerCollision">();
    sinkDeathHook.installAtSym<"_ZNK20PlayerSandSinkAffect17isSinkDeathHeightEv">();
    damageHook.installAtSym<"_ZN18PlayerDamageKeeper6damageEi">();
    damageForceHook.installAtSym<"_ZN18PlayerDamageKeeper11damageForceEi">();
    oxygenReduceHook.installAtSym<"_ZN12PlayerOxygen6reduceEv">();
    seRequestHook.installAtSym<"_ZN2al8SeKeeper16tryRequestPlaySeEPKcfS2_PKNS_15SePlayParamListEPKNS_6MeInfoEbS2_PKN4sead7Vector3IfEE">();
}
