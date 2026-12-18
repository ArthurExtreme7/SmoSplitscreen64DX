// The mod's own save file on the SD card: the settings, who each player is, and what each player wore last as each
// character. Text, so that it can be read and changed by hand; what makes no sense in it is ignored.
#pragma once

namespace config {
    void load();                            // once; later calls do nothing
    void save();
}
