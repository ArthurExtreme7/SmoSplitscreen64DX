// Odyssey cannot play an animation mirrored. But in its player models each bone on the left has one on the right with the same name
// (ArmL1, ArmR1), at the mirrored place. So the follower's bones are put where the leader's are, just before they are drawn:
//   what moved the leader's right arm from its rest pose, mirrored, moves the follower's left arm from its own.
// In matrices: follower(L) = M * leader(R) * rest(R)^-1 * S * restOf(L), with M the mirror in the world between the two, and S the one through
// the middle of the model. Two mirrors make no mirror image: hats keep their letters the right way round, and the model is not inside out.
// Hands, faces and hats are models of their own, with the same rule.
#include "duet.h"
#include "game.h"
#include "wardrobe.h"

#include "hk/hook/Trampoline.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
    constexpr int cMaxBones = 96, cMaxParts = 14;
    constexpr float cSide = 60;                             // how far each one is from the middle
    constexpr int cEaseFrames = 12;
    constexpr float cCutDistance = 150, cCutTurn = 0.77f;   // in one frame (the cosine of 40 degrees): the cutscene put him elsewhere
    constexpr float cWalkSpeed = 2, cSpeedFilter = 0.08f, cTurnSpeed = 0.07f, cStillTurn = 0.9994f;  // (2 degrees)
    constexpr int cStillFrames = 15;

    struct Mtx {
        float m[3][4];
    };
    Mtx operator*(const Mtx& a, const Mtx& b) {
        Mtx r;
        for (int i = 0; i < 3; i++)
            for (int k = 0; k < 4; k++)
                r.m[i][k] = a.m[i][0] * b.m[0][k] + a.m[i][1] * b.m[1][k] + a.m[i][2] * b.m[2][k] + (k == 3 ? a.m[i][3] : 0);
        return r;
    }
    bool invert(const Mtx& a, Mtx& r) {
        const auto& m = a.m;
        const float c0 = m[1][1] * m[2][2] - m[1][2] * m[2][1], c1 = m[1][2] * m[2][0] - m[1][0] * m[2][2], c2 = m[1][0] * m[2][1] - m[1][1] * m[2][0];
        const float det = m[0][0] * c0 + m[0][1] * c1 + m[0][2] * c2;
        if (fabsf(det) < 1e-9f)
            return false;
        const float d = 1 / det;
        r = { { { c0 * d, (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * d, (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * d, 0 },
            { c1 * d, (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * d, (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * d, 0 },
            { c2 * d, (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * d, (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * d, 0 } } };
        for (int i = 0; i < 3; i++)
            r.m[i][3] = -(r.m[i][0] * m[0][3] + r.m[i][1] * m[1][3] + r.m[i][2] * m[2][3]);
        return true;
    }

    // ---- models ----
    struct Bone {                                           // nn::g3d::ResBone
        const char* name;                                   // (its length in 2 bytes first)
        u8 _8[0x20];
        s16 index, parent;
        u8 _2c[8];
        u32 flags;
        float scale[3], rotate[4], trans[3];
    };
    static_assert(sizeof(Bone) == 0x60);
    struct Model {
        const void* ctrl = nullptr;
        const Bone* bones;
        float (*world)[4][4];                               // what is drawn: a column after the other
        Mtx* copy;                                          // what the game asks when something hangs on a bone
        int num;

        Mtx get(int i) const {
            Mtx m;
            for (int r = 0; r < 3; r++)
                for (int k = 0; k < 4; k++)
                    m.m[r][k] = world[i][k][r];
            return m;
        }
        void set(int i, const Mtx& m) const {
            for (int r = 0; r < 3; r++)
                for (int k = 0; k < 4; k++)
                    world[i][k][r] = m.m[r][k];
            copy[i] = m;
        }
    };
    Model modelOf(const void* actor) {
        Model model;
        void* keeper = actor ? field<void*>(const_cast<void*>(actor), off::cModelKeeper) : nullptr;
        void* ctrl = keeper ? field<void*>(keeper, off::cKeeperModelCtrl) : nullptr;
        void* object = ctrl ? field<void*>(ctrl, 0) : nullptr;
        void* skeleton = object ? field<void*>(object, off::cModelSkeleton) : nullptr;
        if (!skeleton)
            return model;
        model.bones = field<const Bone*>(skeleton, off::cSkeletonBones);
        model.num = field<u16>(skeleton, off::cSkeletonNum);
        model.world = field<float (*)[4][4]>(skeleton, off::cSkeletonWorld);
        model.copy = field<Mtx*>(keeper, off::cKeeperWorldMtx);
        if (model.bones && model.world && model.copy && model.num > 0 && model.num <= cMaxBones)
            model.ctrl = ctrl;
        return model;
    }
    const char* nameOf(const Bone& bone) { return bone.name + 2; }
    Mtx restOf(const Bone& bone) {
        const float *r = bone.rotate, *t = bone.trans, *s = bone.scale;
        Mtx m;
        if (bone.flags & 0x1000) {                          // angles; otherwise a quaternion
            const float sx = sinf(r[0]), cx = cosf(r[0]), sy = sinf(r[1]), cy = cosf(r[1]), sz = sinf(r[2]), cz = cosf(r[2]);
            m = { { { cy * cz, sx * sy * cz - cx * sz, cx * sy * cz + sx * sz, t[0] }, { cy * sz, sx * sy * sz + cx * cz, cx * sy * sz - sx * cz, t[1] },
                { -sy, sx * cy, cx * cy, t[2] } } };
        } else {
            const float x = r[0], y = r[1], z = r[2], w = r[3];
            m = { { { 1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y), t[0] }, { 2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x), t[1] },
                { 2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y), t[2] } } };
        }
        for (auto& row : m.m)
            for (int k = 0; k < 3; k++)
                row[k] *= s[k];
        return m;
    }
    void restPose(const Model& model, Mtx* out) {
        for (int i = 0; i < model.num; i++) {
            out[i] = restOf(model.bones[i]);
            if (model.bones[i].parent >= 0)
                out[i] = out[model.bones[i].parent] * out[i];
        }
    }
    int findBone(const Model& model, const char* name) {
        for (int i = 0; i < model.num; i++)
            if (!strcmp(nameOf(model.bones[i]), name))
                return i;
        return -1;
    }
    // the name of the one on the other side: the last L or R that ends a word
    void otherSide(const char* name, char* out, size size) {
        snprintf(out, size, "%s", name);
        if (char* left = strstr(out, "Left")) {
            char rest[64];
            snprintf(rest, sizeof(rest), "%s", left + 4);
            snprintf(left, size - (left - out), "Right%s", rest);
            return;
        }
        if (char* right = strstr(out, "Right")) {
            memcpy(right, "Left", 4);
            memmove(right + 4, right + 5, strlen(right + 5) + 1);
            return;
        }
        for (int i = int(strlen(out)) - 1; i >= 0; i--)
            if ((out[i] == 'L' || out[i] == 'R') && !(out[i + 1] >= 'a' && out[i + 1] <= 'z')) {
                out[i] ^= 'L' ^ 'R';
                return;
            }
    }

    // ---- one model that follows another ----
    struct Part {
        const void *actor, *from;                           // the follower's, the leader's
        Model mine, his;
        int joint;                                          // of the leader's body, where his part is
        Mtx place;                                          // and where that was when his part was last placed: that may be after mine
        bool isPlaced;
        s16 bone[cMaxBones];                                // of his, for each of mine; -1: he has none like it
        Mtx change[cMaxBones];                              // rest(his)^-1 * S * rest(mine)
        bool isJoined[cMaxBones];                           // arms of another length: only turned, and kept at the end of its parent
    };
    struct Session {
        bool isOn;
        void *leader, *follower;
        Model body;
        int root;                                           // the bone that moves all of him
        Mtx rootRest;                                       // inverse
        int frames;                                         // since it began; negative: until he is back in his place
        float axis[3], at[3], face[3];                      // from the follower to the leader; where the leader would be; what is left of him
        Mtx mirror;
        float shift[3], speed[3];
        int still;                                          // frames since he last turned
        bool hasJumped;
        Part parts[cMaxParts];
        int partNum;
    };
    Session sSessions[duet::cPairNum];

    void connect(Part& part) {
        static Mtx sMine[cMaxBones], sHis[cMaxBones];
        restPose(part.mine, sMine);
        restPose(part.his, sHis);
        for (int i = 0; i < part.mine.num; i++) {
            const Bone& bone = part.mine.bones[i];
            char name[64];
            otherSide(nameOf(bone), name, sizeof(name));
            int from = findBone(part.his, name);
            if (from < 0)
                from = findBone(part.his, nameOf(bone));
            if (from < 0 && bone.parent < 0)
                from = 0;
            part.bone[i] = from;
            part.isJoined[i] = false;
            if (from < 0)
                continue;
            Mtx back;
            if (!invert(sHis[from], back)) {
                part.bone[i] = -1;
                continue;
            }
            Mtx mirrored = sMine[i];
            for (float& x : mirrored.m[0])
                x = -x;
            part.change[i] = back * mirrored;
            const bool isRoot = strstr(nameOf(bone), "Root") || bone.parent < 0;
            float off = 0;
            for (int k = 0; k < 3; k++)
                off = fmaxf(off, fabsf(sHis[from].m[k][3] * (k ? 1 : -1) - sMine[i].m[k][3]));
            part.isJoined[i] = !isRoot && (part.isJoined[bone.parent] || off > 0.3f);
        }
    }
    bool isPaired(const Session& session, const void* ctrl) {
        for (int i = 0; i < session.partNum; i++)
            if (session.parts[i].mine.ctrl == ctrl)
                return true;
        return false;
    }
    void addPart(Session& session, const void* follower, const void* leader) {
        if (session.partNum == cMaxParts)
            return;
        if (isPaired(session, modelOf(follower).ctrl))
            return;
        Part& part = session.parts[session.partNum];
        part.actor = follower;
        part.from = leader;
        part.mine = modelOf(follower);
        part.his = modelOf(leader);
        if (part.mine.ctrl && part.his.ctrl) {
            connect(part);
            const char* name = field<const char*>(const_cast<void*>(leader), off::cActorName);
            part.joint = leader == session.leader || !name ? -1 : findBone(session.body, !strcmp(name, "左手") ? "HandL" : !strcmp(name, "右手") ? "HandR" : "Head");
            part.isPlaced = false;
            session.partNum++;
        }
        if (!field<void*>(const_cast<void*>(follower), off::cSubActorKeeper) || !field<void*>(const_cast<void*>(leader), off::cSubActorKeeper))
            return;
        // (a silhouette is an actor with the same model: nothing to do)
        const int num = smoGetSubActorNum(follower), hisNum = smoGetSubActorNum(leader);
        for (int i = 0; i < num; i++) {
            const void* sub = smoGetSubActor(follower, i);
            const char* name = field<const char*>(const_cast<void*>(sub), off::cActorName);
            const char* other = !name ? nullptr : !strcmp(name, "左手") ? "右手" : !strcmp(name, "右手") ? "左手" : name;
            for (int k = 0; other && k < hisNum; k++) {
                const void* his = smoGetSubActor(leader, k);
                const char* hisName = field<const char*>(const_cast<void*>(his), off::cActorName);
                if (hisName && !strcmp(hisName, other)) {
                    addPart(session, sub, his);
                    break;
                }
            }
        }
    }

    void shiftModel(const Model& model, const float* by) {
        for (int i = 0; i < model.num; i++) {
            Mtx bone = model.get(i);
            for (int k = 0; k < 3; k++)
                bone.m[k][3] += by[k];
            model.set(i, bone);
        }
    }
    // the leader's body has its pose for this frame: where is the mirror, and how far does he step aside?
    void moveLeader(Session& session, const float* base) {
        const Mtx middle = session.body.get(session.root), root = middle * session.rootRest;
        const float at[3] = { middle.m[0][3], middle.m[1][3], middle.m[2][3] };
        // a player's animations turn him about, but he stands the way the cutscene wants him. A stand-in's do everything
        const bool isPlayer = &session == &sSessions[duet::Players];
        float left[3] = { isPlayer ? base[0] : root.m[0][0], 0, isPlayer ? base[8] : root.m[2][0] };
        const float tilt = isPlayer ? base[4] : root.m[1][0];
        const float length = sqrtf(left[0] * left[0] + left[2] * left[2]);
        const bool isUpright = length > 0.3f * sqrtf(left[0] * left[0] + tilt * tilt + left[2] * left[2]);
        for (float& x : left)
            x = isUpright ? x / length : 0;
        const bool isFirst = !session.frames;
        if (isFirst && !isUpright)
            left[0] = 1;
        float move[3], distance = 0;
        for (int k = 0; k < 3; k++) {
            move[k] = at[k] - session.at[k];
            distance += move[k] * move[k];
        }
        const bool isCut = isFirst || distance > cCutDistance * cCutDistance;
        // how fast he turned, and whether he really goes somewhere: a spin swings his middle about too
        const float turn = isFirst || !isUpright ? 1 : left[0] * session.face[0] + left[2] * session.face[2];
        session.still = turn > cStillTurn ? session.still + 1 : 0;
        for (int k = 0; k < 3; k++)
            session.speed[k] = isCut ? 0 : session.speed[k] + (move[k] - session.speed[k]) * cSpeedFilter;
        const bool isPlaced = isUpright && session.hasJumped && session.still;      // turned at once, and stays so
        session.hasJumped = isUpright && turn < cCutTurn;
        if (isFirst || (isUpright && (isCut || isPlaced || (session.frames > 0 && session.frames < cEaseFrames)))) {
            for (int k = 0; k < 3; k++)
                session.axis[k] = -left[k];                 // he is on his own right: on the left for a camera in front of them
            if (isCut && session.frames > 0)
                session.frames = cEaseFrames;
        } else if (isUpright && (session.still > cStillFrames || session.speed[0] * session.speed[0] + session.speed[2] * session.speed[2] > cWalkSpeed * cWalkSpeed)) {
            // they walk, or he has turned: side by side again. While he turns, the other one turns the other way
            float& x = session.axis[0], &z = session.axis[2];
            const float cross = x * -left[2] - z * -left[0], dot = x * -left[0] + z * -left[2];
            const float angle = fmaxf(-cTurnSpeed, fminf(cTurnSpeed, atan2f(cross, dot))), c = cosf(angle), s = sinf(angle);
            const float nx = x * c - z * s, nz = x * s + z * c;
            x = nx, z = nz;
        }
        memcpy(session.at, at, sizeof(session.at));
        if (isUpright)
            memcpy(session.face, left, sizeof(session.face));
        if (session.frames < cEaseFrames || session.frames < 0)
            session.frames++;

        const float ease = fminf(1, fabsf(float(session.frames)) / cEaseFrames), side = cSide * ease * ease * (3 - 2 * ease);
        const float* a = session.axis;
        const float d = at[0] * a[0] + at[2] * a[2];
        for (int i = 0; i < 3; i++) {
            session.shift[i] = a[i] * side;
            for (int k = 0; k < 3; k++)
                session.mirror.m[i][k] = (i == k) - 2 * a[i] * a[k];
            session.mirror.m[i][3] = 2 * d * a[i];
        }
        shiftModel(session.body, session.shift);
    }
    void follow(const Session& session, const Part& part) {
        Mtx move = session.mirror, back;
        if (part.isPlaced && invert(part.place, back))
            move = move * (session.body.get(part.joint) * back);
        if (smoIsActorDead(part.from) || (part.actor != session.follower && smoIsHideModel(part.from)))
            return;                                         // its bones are old ones. Mine is where its parent is, as ever
        const Model &mine = part.mine, &his = part.his;
        static Mtx sOwn[cMaxBones], sNew[cMaxBones];
        for (int i = 0; i < mine.num; i++)
            sNew[i] = sOwn[i] = mine.get(i);
        for (int i = 0; i < mine.num; i++) {
            const int from = part.bone[i], parent = mine.bones[i].parent;
            Mtx& out = sNew[i];
            if (from < 0) {
                if (parent >= 0 && invert(sOwn[parent], back))
                    out = sNew[parent] * (back * sOwn[i]);
                continue;
            }
            out = move * (his.get(from) * part.change[i]);
            if (part.isJoined[i]) {
                const Mtx& base = sNew[parent];
                const float* t = mine.bones[i].trans;
                for (auto k = 0; k < 3; k++)
                    out.m[k][3] = base.m[k][0] * t[0] + base.m[k][1] * t[1] + base.m[k][2] * t[2] + base.m[k][3];
            }
        }
        for (int i = 0; i < mine.num; i++)
            mine.set(i, sNew[i]);
    }

    // ---- cutscenes with an actor instead of the player ----
    bool sMakingDouble;
    void *sStandIn, *sDouble;

    bool isPosed(const void* ctrl) {
        for (const Session& session : sSessions) {
            if (session.isOn && ctrl == session.body.ctrl)
                return true;
            for (int i = 0; session.isOn && session.follower && i < session.partNum; i++)
                if (session.parts[i].mine.ctrl == ctrl)
                    return true;
        }
        return false;
    }
    void onPose(const void* ctrl, const float* base) {
        for (Session& session : sSessions) {
            if (!session.isOn)
                continue;
            if (ctrl == session.body.ctrl) {
                if (session.frames == -1)                   // back in his place
                    session.isOn = false;
                else
                    moveLeader(session, base);
                return;
            }
            if (!session.follower || !session.frames)
                continue;
            for (int i = 0; i < session.partNum; i++)
                if (Part& part = session.parts[i]; part.his.ctrl == ctrl && part.joint >= 0) {
                    part.place = session.body.get(part.joint);
                    part.isPlaced = true;
                    return;
                }
            for (int i = 0; i < session.partNum; i++)
                if (session.parts[i].mine.ctrl == ctrl) {
                    follow(session, session.parts[i]);
                    return;
                }
        }
    }
}

void duet::start(Pair pair, void* leader, void* follower) {
    Session& session = sSessions[pair];
    session.isOn = false;
    session.body = modelOf(leader);
    session.root = session.body.ctrl ? findBone(session.body, "JointRoot") : -1;
    if (session.root < 0)
        return;
    static Mtx sRest[cMaxBones];
    restPose(session.body, sRest);
    if (!invert(sRest[session.root], session.rootRest))
        return;
    session.leader = leader;
    session.follower = follower;
    session.partNum = session.frames = session.still = 0;
    session.hasJumped = false;
    addPart(session, follower, leader);
    session.isOn = session.partNum > 0;
    log("2p: cutscene for two: %d models\n", session.partNum);
}
void duet::stop(Pair pair) {
    Session& session = sSessions[pair];
    if (!session.isOn || !session.follower)
        return;
    session.follower = nullptr;
    session.partNum = 0;
    if (session.frames)
        session.frames = -session.frames;
    else
        session.isOn = false;
}
void duet::forget() {
    for (Session& session : sSessions)
        session.isOn = false;
    sStandIn = sDouble = nullptr;
}
bool duet::isOn(Pair pair) { return sSessions[pair].isOn && sSessions[pair].follower; }
void duet::spot(Pair pair, const float* at, float* trans) {
    for (int k = 0; k < 3; k++)
        trans[k] = at[k] - sSessions[pair].shift[k];
}

HkTrampoline modelCalcHook = [](TrampolineStatic(), void* ctrl, const float* base, const float* scale) -> void {
    const bool isOurs = isPosed(ctrl);
    if (isOurs)
        field<bool>(ctrl, off::cModelIsPoseNew) = true;     // a model that stands still keeps its bones: they would still be where we put them
    orig(ctrl, base, scale);
    onPose(ctrl, base);
};
// Each of these stages has one stand-in. The double is made from the same entry of the stage's file, so that he does the same.
HkTrampoline standInHook = [](TrampolineStatic(), void* actor, const void* info, const void* info2, const void* mtx, bool isSerial) -> void {
    orig(actor, info, info2, mtx, isSerial);
    if (sMakingDouble)
        return;
    duet::forget();
    const char* stage = nullptr;
    smoTryGetStringArg(&stage, info, "PlacementFileName");
    // where his hat is an actor of its own (it captures a frog, Bowser throws it away), there is one of him
    for (const char* alone : { "DemoHackFirst", "DemoHackKoopa", "DemoOpening", "DemoEnding", "DemoStartWorldWaterfall" })
        if (stage && !strncmp(stage, alone, strlen(alone)))
            return;
    if (!duet::wantsDouble())
        return;
    sMakingDouble = true;                                   // with the same name: the game moves all of one name together
    duet::dressAs(1);
    void* copy = smoCreateDemoPlayer(field<const char*>(actor, off::cActorName));
    if (copy) {
        field<u8>(copy, off::cDemoKeepStain) = field<u8>(actor, off::cDemoKeepStain);
        smoInitCreateActor(copy, info);
        orig(copy, info, info2, mtx, isSerial);
    }
    duet::dressAs(0);
    sMakingDouble = false;
    if (!copy)
        return;
    sStandIn = actor;
    sDouble = copy;
    log("2p: a double for player 2 in %s\n", stage ? stage : "a cutscene");
};
HkTrampoline standInStartHook = [](TrampolineStatic(), void* actor, const void* mtx) -> void {
    orig(actor, mtx);
    if (!sDouble || actor != sStandIn)
        return;
    orig(sDouble, mtx);
    duet::start(duet::StandIns, sStandIn, sDouble);
};
// only the actors of the cutscene move
HkTrampoline addDemoActorHook = [](TrampolineStatic(), void* director, void* actor) -> void {
    orig(director, actor);
    if (sDouble && actor == sStandIn)
        orig(director, sDouble);
};
HkTrampoline standInActionHook = [](TrampolineStatic(), void* actor, int index) -> void {
    orig(actor, index);
    if (sDouble && actor == sStandIn)
        orig(sDouble, index);
};
HkTrampoline standInEndHook = [](TrampolineStatic(), void* actor) -> void {
    orig(actor);
    if (!sDouble || actor != sStandIn)
        return;
    sSessions[duet::StandIns].isOn = false;
    orig(sDouble);
};

void duet::installHooks() {
    modelCalcHook.installAtSym<"_ZN2al9ModelCtrl4calcERKN4sead8Matrix34IfEERKNS1_7Vector3IfEE">();
    standInHook.installAtSym<"_ZN10DemoPlayer26initAfterCreateFromFactoryERKN2al13ActorInitInfoES3_PKN4sead8Matrix34IfEEb">();
    standInStartHook.installAtSym<"_ZN2al9DemoActor9startDemoERKN4sead8Matrix34IfEE">();
    addDemoActorHook.installAtSym<"_ZN2al12DemoDirector24addDemoActorWithSubActorEPNS_9LiveActorE">();
    standInActionHook.installAtSym<"_ZN10DemoPlayer11startActionEi">();
    standInEndHook.installAtSym<"_ZN2al9DemoActor7endDemoEv">();
}
