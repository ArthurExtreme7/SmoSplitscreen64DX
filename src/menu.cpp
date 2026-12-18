#include "menu.h"
#include "config.h"
#include "game.h"
#include "ui.h"
#include "wardrobe.h"
#include "sm64/mario64.h"

#include "hk/gfx/DebugRenderer.h"
#include "hk/hook/Trampoline.h"

#include <cstdio>

Settings gSettings;
const char* const cCameraNames[3] = { "Vertical", "Horizontal", "Shared" };
const char* const cOnOffNames[2] = { "Off", "On" };
const char* const cLightingNames[3] = { "Odyssey", "No sun", "SM64" };

namespace {
    struct Option {
        const char* name;
        const char* help;
        const char* const* values;          // nullptr: the character select
        int count;
        int* value;
        enum { Two, Anyone, Mario64 } whose = Two;      // shown with two players, always, or when somebody is Mario 64
    };
    const char* const cCameraHelp[] = { "Splitscreen, side by side", "Splitscreen, one above the other", "One camera that follows both players" };
    const Option cOptions[] = {
        { "Camera", nullptr, cCameraNames, 3, &gSettings.camera },
        { "Carrying", "X or Y next to the other player picks them up", cOnOffNames, 2, &gSettings.carry },
        { "Bubble", "After dying. Off: A takes you to the other one", cOnOffNames, 2, &gSettings.bubble },
        { "Fast mode", "Splitscreen: halves take turns, no rays", cOnOffNames, 2, &gSettings.fast },
        { "Characters", "Choose who you are", nullptr, 0, nullptr, Option::Anyone },
        { "Cappy", "Mario 64 throws Cappy with X", cOnOffNames, 2, &gSettings.cappy, Option::Mario64 },
        { "Limited caps", "On: timed, one cap per moon. Off: D-pad toggles", cOnOffNames, 2, &gSettings.limitCaps, Option::Mario64 },
        { "Lighting", "How Mario 64 is lit", cLightingNames, 3, &gSettings.lighting, Option::Mario64 },
        { "No cap music", "Caps keep the level music (no SM64 cap music)", cOnOffNames, 2, &gSettings.noCapMusic, Option::Mario64 },
        { "No sand stuck", "Big falls into sand/snow: fall damage, not stuck", cOnOffNames, 2, &gSettings.noSandStuck, Option::Mario64 },
        { "Snapshot Mode", "D-pad Down: Snapshot Mode, not the vanish cap", cOnOffNames, 2, &gSettings.snapshot, Option::Mario64 },
    };
    constexpr int cOptionNum = sizeof(cOptions) / sizeof(cOptions[0]);

    int sPlayer = -1;                       // who has the menu open
    int sPadOwner = -1;                     // his pad is the menu's, for one frame longer than that
    int sSelected;
    int sOpenFrames;                        // it slides in
    bool sReading;
    bool sHadSelect;                        // the select has both pads, for one frame longer too

    bool sIsSingle = true;                  // single player: only the character select, and only for him
    bool isShown(int option) {
        switch (cOptions[option].whose) {
        case Option::Two: return !sIsSingle;
        case Option::Mario64: return mario64::isOn(0) || (!sIsSingle && mario64::isOn(1));
        default: return true;
        }
    }
    void select(int by) {                   // 0: stay, if that one is shown
        do
            sSelected = (sSelected + by + cOptionNum) % cOptionNum;
        while (!isShown(sSelected) && (by = by ? by : 1));
    }

    // The character select: each player has a list. If player 2 is away, player 1 fills in both.
    bool sIsSelect, sReload;
    int sChoice[2];
    bool sIsReady[2];
    int sOpenPorts[2];
    int sTop[2];                            // the first row that is shown

    void openSelect() {
        sIsSelect = true;
        sOpenFrames = 0;
        for (int i = 0; i < 2; i++) {
            sChoice[i] = gSettings.character[i];
            sIsReady[i] = false;
        }
    }
    void closeSelect(bool isChosen) {
        sIsSelect = false;
        for (int i = 0; i < 2 && isChosen; i++)
            if (sChoice[i] != gSettings.character[i]) {
                gSettings.character[i] = sChoice[i];
                sReload = true;
            }
        if (isChosen)
            config::save();
        sPlayer = -1;
    }
    void updateSelect(const int (&ports)[2]) {
        bool isAlone = ports[1] <= -2;
        if (sIsSingle)
            sChoice[1] = gSettings.character[1];
        for (int i = 0; i < 2 && sIsSelect; i++) {
            int port = ports[i];
            if (port <= -2)
                continue;
            int who = isAlone && !sIsSingle && sIsReady[0] ? 1 : i;       // player 1 goes on with player 2's list
            if (smoIsPadTriggerB(port)) {
                if (isAlone && sIsReady[0])
                    sIsReady[0] = false;
                else if (sIsReady[i])
                    sIsReady[i] = false;
                else
                    closeSelect(false);
                continue;
            }
            if (sIsReady[who])
                continue;
            if (smoIsPadRepeatUp(port))
                sChoice[who] = (sChoice[who] + gCharacterNum - 1) % gCharacterNum;
            if (smoIsPadRepeatDown(port))
                sChoice[who] = (sChoice[who] + 1) % gCharacterNum;
            if (smoIsPadTriggerA(port))
                sIsReady[who] = true;
        }
        if (sIsSelect && sIsReady[0] && (sIsReady[1] || sIsSingle))
            closeSelect(true);
    }

    void change(int by) {
        const Option& option = cOptions[sSelected];
        if (!option.value) {
            openSelect();
            return;
        }
        *option.value = (*option.value + by + option.count) % option.count;
        config::save();
    }

    float sMarks[2];                        // where the marks of the selected rows are: they glide
    float glide(int which, float to) {
        sMarks[which] = sOpenFrames <= 1 ? to : sMarks[which] + (to - sMarks[which]) * 0.35f;
        return sMarks[which];
    }
    // 0 to 1, over the first frames
    float slideIn() {
        constexpr float cFrames = 10;
        float left = 1 - (sOpenFrames < cFrames ? float(sOpenFrames) / cFrames : 1);
        return 1 - left * left;
    }
}

namespace menu {
    bool isOpen() { return sPlayer >= 0; }
    bool hasPad(int player) { return sPadOwner == player || (sPadOwner >= 0 && sHadSelect); }
    void close() {
        sPlayer = sPadOwner = -1;
        sIsSelect = false;
    }
    bool takeReload() {
        bool reload = sReload;
        sReload = false;
        return reload;
    }

    void update(const int (&ports)[2], bool canOpen) {
        sPadOwner = sPlayer;
        sHadSelect = sIsSelect;
        sReading = true;
        sIsSingle = ports[1] == cNoPlayer;
        sOpenPorts[1] = ports[1];
        select(0);
        if (sIsSelect) {
            canOpen ? updateSelect(ports) : close();
        } else if (sPlayer < 0) {
            for (int i = 0; i < 2 && canOpen && sPlayer < 0; i++)
                if (ports[i] > -2 && smoIsPadTriggerUp(ports[i]))
                    sPlayer = sPadOwner = i, sOpenFrames = 0;
        } else {
            int port = ports[sPlayer];
            if (!canOpen || port <= -2 || smoIsPadTriggerB(port)) {
                sPlayer = -1;
            } else {
                if (smoIsPadRepeatUp(port))
                    select(-1);
                if (smoIsPadRepeatDown(port))
                    select(1);
                if (smoIsPadRepeatLeft(port))
                    change(-1);
                if (smoIsPadRepeatRight(port) || smoIsPadTriggerA(port))
                    change(1);
            }
        }
        sReading = false;
    }

    static void drawSelect(ui::Renderer* r) {
        constexpr float cCardW = 400, cGap = 36, cTitle = 62, cHead = 54, cRow = 40, cFooter = 56;
        constexpr int cRows = 11;                           // the rest scrolls
        const bool isAlone = sOpenPorts[1] <= -2;
        const int cards = sIsSingle ? 1 : 2;
        const float in = slideIn(), w = cCardW * float(cards) + cGap * (cards - 1), rowNum = float(gCharacterNum < cRows ? gCharacterNum : cRows), height = cHead + 12 + rowNum * cRow + 12;
        const float left = 640 - w / 2, top = 360 - (cTitle + height + cFooter) / 2 + (1 - in) * 30;
        ui::setAlpha(in);
        ui::box(r, 0, 0, 1280, 720, ui::rgb(0, 0.5f));
        ui::text(r, 640, top + cTitle / 2 - 6, 36, sIsSingle ? "Choose your character" : "Choose your characters", ui::cWhite, ui::Center);
        for (int i = 0; i < cards; i++) {
            const float x = left + i * (cCardW + cGap), y = top + cTitle, first = y + cHead + 12;
            const bool isActive = !sIsReady[i] && (!isAlone || i == (sIsReady[0] ? 1 : 0));
            ui::panel(r, x, y, cCardW, height);
            ui::header(r, x, y, cCardW, cHead, ui::cPlayers[i]);
            ui::text(r, x + 24, y + cHead / 2, 26, i ? "Player 2" : "Player 1", ui::cWhite);
            if (sIsReady[i]) {
                ui::box(r, x + cCardW - 112, y + 11, 94, 30, ui::cWhite, 14);
                ui::text(r, x + cCardW - 65, y + 26, 19, "Ready!", ui::cPlayers[i], ui::Center);
            }
            // the choice stays away from the first and last row while there is more behind them
            int& top = sTop[i];
            const int last = gCharacterNum - int(rowNum), margin = last ? 1 : 0;
            if (sOpenFrames <= 1)
                top = sChoice[i] - int(rowNum) / 2;
            if (top > sChoice[i] - margin)
                top = sChoice[i] - margin;
            if (top < sChoice[i] + 1 + margin - int(rowNum))
                top = sChoice[i] + 1 + margin - int(rowNum);
            top = top < 0 ? 0 : top > last ? last : top;
            ui::box(r, x + 12, glide(i, float(sChoice[i] - top)) * cRow + first + 1, cCardW - 24, cRow - 2, isActive ? ui::cAccent : ui::rgb(0x59617c), 12);
            if (last) {
                const float track = rowNum * cRow - 8;
                ui::box(r, x + cCardW - 9, first + 4, 4, track, ui::cInset, 2);
                ui::box(r, x + cCardW - 9, first + 4 + track * float(top) / float(gCharacterNum), 4, track * rowNum / float(gCharacterNum), ui::cSoft, 2);
            }
            for (int k = top; k < top + int(rowNum); k++) {
                const bool isChosen = k == sChoice[i];
                const char* name = gCharacters[k].name;
                const float wide = ui::width(name, 23), fit = cCardW - 64;
                ui::text(r, x + 32, first + (float(k - top) + 0.5f) * cRow, wide > fit ? 23 * fit / wide : 23, name, !isChosen ? ui::cSoft : isActive ? ui::rgb(0x1c2238) : ui::cWhite);
            }
        }
        const float y = top + cTitle + height + cFooter / 2 + 8;
        const char* ok = sIsSingle ? "OK" : "Ready";
        const float hints = ui::width("Up/Down", 16) + 12 + 24 + 24 + 3 * 8 + 2 * 22 + ui::width("Choose", 18) + ui::width(ok, 18) + ui::width("Back", 18);
        float x = 640 - hints / 2;
        ui::box(r, x - 20, y - 20, hints + 40, 40, ui::cPanel, 18);
        x = ui::hint(r, x, y, "Up/Down", "Choose");
        x = ui::hint(r, x, y, "A", ok);
        ui::hint(r, x, y, "B", "Back");
    }
    void draw(ui::Renderer* r) {
        if (sPlayer < 0)
            return;
        sOpenFrames++;
        if (sIsSelect) {
            drawSelect(r);
            ui::setAlpha(1);
            return;
        }
        constexpr float cW = 540, cTitle = 54, cRow = 40, cGroup = 32, cFooter = 92;
        int rows = 0, groups = 0;
        for (int i = 0; i < cOptionNum; i++) {
            rows += isShown(i);
            groups += isShown(i) && cOptions[i].whose == Option::Mario64 && cOptions[i - 1].whose != Option::Mario64;
        }
        const float in = slideIn(), height = cTitle + 10 + rows * cRow + groups * cGroup + cFooter;
        // on the side of who opened it
        const bool isRight = sPlayer == 1 && gSettings.camera == cCameraVertical;
        const float x = isRight ? 1280 - 50 - cW + (1 - in) * 40 : 50 - (1 - in) * 40, top = 360 - height / 2, right = x + cW - 28;
        ui::setAlpha(in);
        ui::panel(r, x, top, cW, height);
        ui::header(r, x, top, cW, cTitle, ui::cPlayers[sPlayer]);
        ui::text(r, x + 24, top + cTitle / 2, 26, "Two-Player Odyssey", ui::cWhite);
        if (!sIsSingle)
            ui::text(r, right, top + cTitle / 2, 20, sPlayer ? "Player 2" : "Player 1", ui::cWhite, ui::Right);

        float at[cOptionNum] = {}, y = top + cTitle + 10;
        for (int i = 0; i < cOptionNum; i++) {
            if (!isShown(i))
                continue;
            if (cOptions[i].whose == Option::Mario64 && cOptions[i - 1].whose != Option::Mario64) {
                ui::text(r, x + 28, y + cGroup / 2 + 2, 16, "MARIO 64", ui::cAccent);
                ui::box(r, x + 122, y + cGroup / 2 + 1, cW - 150, 2, ui::cInset);
                y += cGroup;
            }
            at[i] = y - top;
            y += cRow;
        }
        ui::box(r, x + 12, top + glide(0, at[sSelected]) + 1, cW - 24, cRow - 2, ui::rgb(0x46527f), 12);
        for (int i = 0; i < cOptionNum; i++) {
            if (!isShown(i))
                continue;
            const Option& option = cOptions[i];
            const float middle = top + at[i] + cRow / 2;
            const bool isSelected = i == sSelected;
            ui::text(r, x + 28, middle, 22, option.name, isSelected ? ui::cWhite : ui::cSoft);
            if (!option.value) {                            // who the players are
                float end = right;
                for (int player = sIsSingle ? 0 : 1; player >= 0; player--) {
                    char name[20];                          // two of them, next to each other
                    snprintf(name, sizeof(name), sIsSingle ? "%s" : "%.13s", gCharacters[gSettings.character[player]].name);
                    ui::text(r, end, middle, 20, name, ui::cWhite, ui::Right);
                    end -= ui::width(name, 20) + 14;
                    ui::disk(r, end, middle, 6, ui::cPlayers[player]);
                    end -= 22;
                }
            } else if (option.values == cOnOffNames) {
                ui::toggle(r, right, middle, *option.value);
            } else {
                constexpr float cField = 170;
                ui::text(r, right - cField / 2, middle, 20, option.values[*option.value], ui::cWhite, ui::Center);
                const u32 color = isSelected ? ui::cAccent : ui::rgb(0x59617c);
                ui::arrow(r, right - cField + 10, middle, -9, color);
                ui::arrow(r, right - 10, middle, 9, color);
            }
        }
        const char* help = cOptions[sSelected].help;
        ui::box(r, x + 12, y + 8, cW - 24, 36, ui::cInset, 10);
        ui::text(r, x + 28, y + 26, 18, help ? help : cCameraHelp[gSettings.camera], ui::cWhite);
        float hintX = x + 28;
        if (rows > 1)
            hintX = ui::hint(r, hintX, y + 68, "Up/Down", "Choose");
        hintX = ui::hint(r, hintX, y + 68, "A", "Change");
        ui::hint(r, hintX, y + 68, "B", "Close");
        ui::setAlpha(1);
    }
}

// the game does not see the D-pad while the menu is open (Down would start Snapshot Mode)
HkTrampoline triggerUpHook = [](TrampolineStatic(), int port) -> bool { return (sReading || sPadOwner < 0) && orig(port); };
HkTrampoline triggerDownHook = [](TrampolineStatic(), int port) -> bool { return (sReading || sPadOwner < 0) && orig(port); };
HkTrampoline triggerLeftHook = [](TrampolineStatic(), int port) -> bool { return (sReading || sPadOwner < 0) && orig(port); };
HkTrampoline triggerRightHook = [](TrampolineStatic(), int port) -> bool { return (sReading || sPadOwner < 0) && orig(port); };
HkTrampoline snapShotHook = [](TrampolineStatic(), const void* holder) -> bool { return sPadOwner < 0 && (gSettings.snapshot || !mario64::isOn(0)) && orig(holder); };

void menu::installHooks() {
    triggerUpHook.installAtSym<"_ZN2al14isPadTriggerUpEi">();
    triggerDownHook.installAtSym<"_ZN2al16isPadTriggerDownEi">();
    triggerLeftHook.installAtSym<"_ZN2al16isPadTriggerLeftEi">();
    triggerRightHook.installAtSym<"_ZN2al17isPadTriggerRightEi">();
    snapShotHook.installAtSym<"_ZN2rs21isTriggerSnapShotModeEPKN2al18IUseSceneObjHolderE">();
}
