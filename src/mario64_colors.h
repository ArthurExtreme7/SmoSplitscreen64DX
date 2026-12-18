// The colours in Mario 64's wardrobe: a suit is the colour of his overalls, a hat that of his cap and sleeves.
// tools/mario64_colors.py and libsm64/switch/material/mkmat2.py read this table too: run both after a change.
#pragma once

struct Mario64Color {
    const char* id;                         // Mari4<id>, Mari4<id>Head...: the archives, two digits
    const char16_t* name;
    int rgb;                                // as SM64 colours him
    const char* picture;                    // the texture in Mari4Pictures (and <picture>Cap) that has this colour's picture
};
constexpr Mario64Color cMario64Colors[] = {     // at most 20: the emblems' place in the atlas
    { "01", u"Red", 0xff0000, "MarioAloha" },
    { "02", u"Blue", 0x0000ff, "MarioArmor" },
    { "03", u"White", 0xffffff, "MarioClown" },
    { "04", u"Black", 0x202020, "MarioColorClassic" },
    { "05", u"Green", 0x00a000, "MarioColorGold" },
    { "06", u"Yellow", 0xffe000, "MarioColorLuigi" },
    { "07", u"Orange", 0xff8000, "MarioColorWaluigi" },
    { "08", u"Purple", 0x8000c0, "MarioColorWario" },
    { "09", u"Pink", 0xff70b0, "MarioCook" },
    { "10", u"Light Blue", 0x40b0ff, "MarioDiddyKong" },
    { "11", u"Brown", 0x804010, "MarioDoctor" },
    { "12", u"Gray", 0x808080, "MarioExplorer" },
    { "13", u"Gold", 0xd8a820, "MarioFootball" },
    { "14", u"Teal", 0x00a0a0, "MarioGolf" },
    { "15", u"Navy", 0x101060, "MarioGunman" },
    { "16", u"Lime", 0x80f020, "MarioHappi" },
    { "17", u"Maroon", 0x700010, "MarioKing" },
    { "18", u"Magenta", 0xe000a0, "MarioKoopa" },
};
constexpr int cMario64ColorNum = sizeof(cMario64Colors) / sizeof(cMario64Colors[0]);
constexpr int cMario64Cap = 0, cMario64Overalls = 1;    // what he starts with
static_assert(cMario64ColorNum <= 20);

// "Mari407", "Mari407Cap" -> 6; -1: not his
constexpr int mario64Color(const char* name) {
    for (int i = 0; name && i < cMario64ColorNum; i++) {
        const char want[] = { 'M', 'a', 'r', 'i', '4', cMario64Colors[i].id[0], cMario64Colors[i].id[1] };
        int k = 0;
        while (k < 7 && name[k] == want[k])
            k++;
        if (k == 7)
            return i;
    }
    return -1;
}
