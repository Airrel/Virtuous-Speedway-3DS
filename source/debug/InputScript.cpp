#include "InputScript.h"
#include <cstdio>
#include <cstring>
#include <vector>

namespace vrdebug
{
    namespace
    {
        struct Press
        {
            int frame, frames;
            u32 key;
        };

        struct KeyName
        {
            const char* name;
            u32 key;
        };

        const KeyName Names[] = {
            { "A", KEY_A }, { "B", KEY_B }, { "X", KEY_X }, { "Y", KEY_Y }, { "L", KEY_L }, { "R", KEY_R },
            { "START", KEY_START }, { "SELECT", KEY_SELECT }, { "UP", KEY_DUP }, { "DOWN", KEY_DDOWN },
            { "LEFT", KEY_DLEFT }, { "RIGHT", KEY_DRIGHT },
        };

        std::vector<Press> presses;
        int frame = -1;
        u32 down = 0, held = 0, scriptHeld = 0;
    }

    void LoadInputScript()
    {
        FILE* f = std::fopen("sdmc:/vrport/keys.txt", "rb");
        if (!f)
            return;
        char line[96];
        while (std::fgets(line, sizeof line, f))
        {
            if (line[0] == '#')
                continue;
            int at = 0, frames = 6;
            char name[16] = {};
            if (std::sscanf(line, "%d %15s %d", &at, name, &frames) < 2)
                continue;
            for (const KeyName& k : Names)
                if (std::strcmp(k.name, name) == 0)
                    presses.push_back({ at, frames, k.key });
        }
        std::fclose(f);
    }

    void ScanInput()
    {
        hidScanInput();
        frame++;
        u32 now = 0;
        for (const Press& p : presses)
            if (frame >= p.frame && frame < p.frame + p.frames)
                now |= p.key;
        u32 scriptDown = now & ~scriptHeld;
        scriptHeld = now;
        down = hidKeysDown() | scriptDown;
        held = hidKeysHeld() | now;
    }

    u32 KeysDown() { return down; }
    u32 KeysHeld() { return held; }
}
