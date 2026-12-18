// The characters' voices. tools/voices.py finds out which of the game's recordings are Mario's voice. When somebody else makes the
// sound, it plays one of the sounds in his folder instead (voice_files.h), or nothing.
#include "wardrobe.h"
#include "game.h"
#include "nn_fs.h"
#include "voice_files.h"

#include "hk/hook/Trampoline.h"

#include <cstring>

namespace {
    constexpr const char* cFile = "SoundData/Voices.bin";
    constexpr int cMaxKeepers = 96;

    struct Recording {
        u16 index;
        u8 pad, action;                     // voice_files::Action
        u32 hash;                           // of Mario's
    };
    struct File {
        char magic[4];
        u32 archiveNum;                     // how many recordings the game's archive has: tells it from the others
        u32 recordingNum;
        u32 silence, size;                  // where a recording of nothing is, and how long this file is
        Recording recordings[];
    };
    constexpr size cPage = 0x1000;
    alignas(cPage) u8 sData[0x4000];        // the sound processor reads it: it must stay where it is
    alignas(64) u8 sPool[64];               // nn::audio::MemoryPoolType
    const File* sFile;
    bool sTried;
    int sPlayNum;

    void* sKeepers[2][cMaxKeepers];         // al::SeKeeper, of everything that was created with a player
    int sKeeperNum[2];
    int sCreating = -1;
    int sSpeaker = -1;                      // makes the sound that is being started
    const void* sChosen;                    // for that sound: its recording may be looked up more than once

    // what the players' characters have themselves
    struct Own {
        struct Sound {
            u16 index;                      // from a voice mod: the recording it is for
            u8 action;                      // from a .wav: when. cNone: of a voice mod
            u32 at;
        };
        Sound sounds[256];
        int num;
        bool hasMod;                        // a voice mod: what is not changed there is Mario's
        int character = -1;
        u32 turns[voice_files::cActionNum];
    };
    Own sOwn[2];
    constexpr size cOwnSize = 0x180000;
    alignas(cPage) u8 sOwnData[2][cOwnSize];
    alignas(64) u8 sOwnPool[64];

    constexpr size cRequestEmitter = 0x48;  // al::SeRequest: al::SeEmitter*
    struct EmitterHolder {                  // first field of al::SeKeeper
        s32 num, capacity;
        void** emitters;
    };

    int speaker(const void* emitter) {
        for (int player = 0; player < 2; player++)
            for (int i = 0; i < sKeeperNum[player]; i++) {
                const auto* holder = field<const EmitterHolder*>(sKeepers[player][i], 0);
                for (int k = 0; holder && k < holder->num; k++)
                    if (holder->emitters[k] == emitter)
                        return player;
            }
        const float *pos = smoGetEmitterPos(emitter), *trans[2] = { playerTrans(0), playerTrans(1) };  // what he has captured
        if (!pos || !trans[0] || !trans[1])
            return 0;
        float distance[2] = {};
        for (int i = 0; i < 2; i++)
            for (int k = 0; k < 3; k++)
                distance[i] += (trans[i][k] - pos[k]) * (trans[i][k] - pos[k]);
        return distance[1] < distance[0];
    }

    bool isMarios(int player) { return gCharacters[wardrobe::playing[player]].hasMarioVoice; }
    bool isOther(int player) { return !isMarios(player) || sOwn[player].num; }     // he does not sound like Mario
    const Recording* recordingOf(u32 index) {
        for (u32 i = 0; i < sFile->recordingNum; i++)
            if (sFile->recordings[i].index == index)
                return &sFile->recordings[i];
        return nullptr;
    }
    const void* silence() { return sData + sFile->silence; }

    void loadOwn(int player) {
        Own& own = sOwn[player];
        const int character = wardrobe::playing[player];
        if (own.character == character)
            return;
        own = {};
        own.character = character;
        u8* data = sOwnData[player];
        u32 used = 0;
        char path[characters::cMaxSoundPath];
        for (int i = 0; const char* name = characters::sound(character, i, path); i++) {
            const voice_files::Action action = voice_files::actionOf(name);
            const bool isMod = !strcmp(name, "SeResourceStd2nd.aras");
            NnFile file;
            s64 length = 0;
            if ((isMod && own.hasMod) || nnOpen(&file, path, 1))
                continue;
            nnGetSize(&length, file);
            auto read = [&](u32 at, u8* to, u32 num) { return s64(at) + num <= length && !nnRead(file, at, to, num); };
            auto add = [&](u16 index, u32 size) {
                if (own.num == int(sizeof(own.sounds) / sizeof(own.sounds[0])))
                    return;
                own.sounds[own.num++] = { index, u8(isMod ? voice_files::cNone : action), used };
                used = (used + size + 63) & ~63u;
            };
            if (isMod) {
                voice_files::Archive archive;
                own.hasMod = voice_files::open(archive, read) && archive.num == sFile->archiveNum;
                if (!own.hasMod)
                    log("2p: %s is not a voice mod for this version of the game\n", path);
                for (u32 k = 0; k < sFile->recordingNum && own.hasMod; k++) {
                    const Recording& recording = sFile->recordings[k];
                    const u32 size = voice_files::recording(archive, recording.index, read, data + used, u32(cOwnSize) - used);
                    if (size && voice_files::hash(data + used, size) != recording.hash)
                        add(recording.index, size);
                }
            } else if (action == voice_files::cNone) {
                log("2p: %s: the name of a sound begins with what it is for, like jump or hurt\n", path);
            } else if (const u32 size = voice_files::convert(read, length < 0x7fffffff ? u32(length) : 0, data + used, u32(cOwnSize) - used)) {
                add(0, size);
            } else {
                log("2p: %s: not a sound that the mod can read, or too many sounds\n", path);
            }
            nnClose(file);
        }
        if (!own.num)
            return;
        for (ptr at = ptr(data); at < ptr(data) + cOwnSize; at += 64)
            asm volatile("dc civac, %0" ::"r"(at));
        asm volatile("dsb sy");
        log("2p: %s has %d sounds of his own, %d KB\n", gCharacters[character].name, own.num, used >> 10);
    }
    const void* chooseOwn(int player, const Recording& recording) {
        Own& own = sOwn[player];
        for (auto action = voice_files::Action(recording.action); action != voice_files::cNone; action = voice_files::cInstead[action]) {
            u32 num = 0;
            for (int i = 0; i < own.num; i++)
                num += own.sounds[i].action == action;
            if (!num)
                continue;
            u32 skip = own.turns[action]++ % num;
            for (int i = 0; i < own.num; i++)
                if (own.sounds[i].action == action && !skip--)
                    return sOwnData[player] + own.sounds[i].at;
        }
        for (int i = 0; i < own.num && own.hasMod; i++)
            if (own.sounds[i].action == voice_files::cNone && own.sounds[i].index == recording.index)
                return sOwnData[player] + own.sounds[i].at;
        return nullptr;
    }

    const void* choose(int player, u32 index) {     // nullptr: the game's own
        const Recording* recording = recordingOf(index);
        if (!recording)
            return nullptr;
        if (const void* own = chooseOwn(player, *recording))
            return own;
        return isMarios(player) || sOwn[player].hasMod ? nullptr : silence();
    }
}

static void loadFile() {
    sTried = true;
    SmoSafeString path = { smoSafeStringVtable(), cFile };
    if (!smoIsExistFile(&path)) {
        log("2p: no %s\n", cFile);
        return;
    }
    const auto* file = static_cast<const File*>(smoLoadFile(&path, 0x40));
    if (!file || memcmp(file->magic, "VOI4", 4) || file->size > sizeof(sData)) {
        log("2p: %s is of another version\n", cFile);
        return;
    }
    memcpy(sData, file, file->size);
    for (ptr at = ptr(sData); at < ptr(sData) + sizeof(sData); at += 64)
        asm volatile("dc civac, %0" ::"r"(at));
    asm volatile("dsb sy");
    smoAttachSoundMemory(sPool, sData, sizeof(sData));
    smoAttachSoundMemory(sOwnPool, sOwnData, sizeof(sOwnData));
    sFile = reinterpret_cast<const File*>(sData);
}
void voice::startStage() {
    if (!sTried)
        loadFile();
    for (int i = 0; i < 2 && sFile; i++)
        loadOwn(i);
}
void voice::forgetPlayers() {
    sKeeperNum[0] = sKeeperNum[1] = 0;
    sCreating = -1;
}
void voice::startPlayer(int player) { sCreating = player; }
void voice::endPlayer() { sCreating = -1; }

HkTrampoline seKeeperHook = [](TrampolineStatic(), void* keeper, const void* info, void* director, const char* name, const float* trans,
                                const float* mtx, const void* modelKeeper, void* cameraDirector) -> void {
    orig(keeper, info, director, name, trans, mtx, modelKeeper, cameraDirector);
    if (sCreating >= 0 && sKeeperNum[sCreating] < cMaxKeepers)
        sKeepers[sCreating][sKeeperNum[sCreating]++] = keeper;
};
HkTrampoline playStartHook = [](TrampolineStatic(), void* request, void* player) -> bool {
    void* emitter = field<void*>(request, cRequestEmitter);
    sChosen = nullptr;
    sSpeaker = !sFile || (!isOther(0) && !isOther(1)) ? -1 : emitter ? speaker(emitter) : 0;
    bool result = orig(request, player);
    sSpeaker = -1;
    return result;
};
HkTrampoline waveFileHook = [](TrampolineStatic(), const void* archive, u32 index) -> const void* {
    const void* wave = orig(archive, index);
    if (!sFile || !wave || smoGetWaveFileCount(archive) != sFile->archiveNum)
        return wave;
    if (sSpeaker < 0) {                     // the notes of a sequence come later: of the voice, only his talking in his sleep is one
        auto isQuiet = [](int player) { return !isMarios(player) && !sOwn[player].hasMod; };
        const Recording* recording = isQuiet(0) || (isP2Playing() && isQuiet(1)) ? recordingOf(index) : nullptr;
        return recording && recording->action >= voice_files::cTired ? silence() : wave;
    }
    if (!sChosen) {
        sChosen = choose(sSpeaker, index);
        if (sChosen && sPlayNum++ < 40)
            log("2p: player %d, recording %d: %s\n", sSpeaker + 1, index, sChosen == silence() ? "silence" : "his own");
    }
    return sChosen ? sChosen : wave;
};

void voice::installHooks() {
    seKeeperHook.installAtSym<"_ZN2al8SeKeeperC1EPKNS_15AudioSystemInfoEPNS_10SeDirectorEPKcPKN4sead7Vector3IfEEPKNS8_8Matrix34IfEEPKNS_11ModelKeeperEPNS_14CameraDirectorE">();
    playStartHook.installAtSym<"_ZN2al9SeRequest9playStartEPNS_15SeadAudioPlayerE">();
    waveFileHook.installAtSym<"_ZNK2nn3atk6detail21WaveArchiveFileReader11GetWaveFileEj">();
}
