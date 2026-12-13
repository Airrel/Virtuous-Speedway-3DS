//Leitura do Physics.bin (tools/pack_tables.py): cada entrada é um nome e uma lista de int32 que vai para o campo
//de mesmo nome de PhysicsTables ("cars/N/campo" vai para cars[N]); nomes desconhecidos são ignorados.
#include "TablesFile.h"
#include <cstring>

namespace vrsim
{

namespace
{
    struct Field
    {
        const char* name;
        std::vector<int> PhysicsTables::*member;
    };

    #define VR_FIELD(n) { #n, &PhysicsTables::n }
    const Field Fields[] = {
        VR_FIELD(sine), VR_FIELD(gearRatio), VR_FIELD(upshiftThreshold), VR_FIELD(downshiftThreshold),
        VR_FIELD(dragMT), VR_FIELD(dragAT), VR_FIELD(speed), VR_FIELD(speedLimit), VR_FIELD(atanRange1),
        VR_FIELD(atanRange2), VR_FIELD(crashOffsets), VR_FIELD(spinHeading), VR_FIELD(targetShift),
        VR_FIELD(sideTilt), VR_FIELD(frontTilt), VR_FIELD(opponentRoll), VR_FIELD(opponentPitch),
        VR_FIELD(aiAccel), VR_FIELD(aiBaseSpeed), VR_FIELD(aiProfile), VR_FIELD(aiProfileIndex),
        VR_FIELD(aiLine0), VR_FIELD(grid), VR_FIELD(demoGrid), VR_FIELD(demoScript), VR_FIELD(demoScriptStart),
        VR_FIELD(demoProfile), VR_FIELD(sceneryBigForest), VR_FIELD(sceneryBayBridge), VR_FIELD(sceneryHighland),
        VR_FIELD(bannerTable), VR_FIELD(rankingDefaults), VR_FIELD(bestLapDefaults), VR_FIELD(rankLabels),
        VR_FIELD(viewIconChars), VR_FIELD(hudRecords), VR_FIELD(hudSuffixes), VR_FIELD(hudTrackNames),
        VR_FIELD(hudTachSprites), VR_FIELD(hudBoardRecords), VR_FIELD(hudReplayRecords),
        VR_FIELD(hudTimeAttackRecords), VR_FIELD(hudLapsSprites), VR_FIELD(timeAttackDefaults),
        VR_FIELD(replayCameras), VR_FIELD(replayCameraSets), VR_FIELD(hudBoardDigits), VR_FIELD(hudBoardSuffixes),
        VR_FIELD(frameMilliseconds), VR_FIELD(lapAdjust), VR_FIELD(groundPoints),
    };
    #undef VR_FIELD

    uint32_t U32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
}

bool LoadTables(const std::vector<uint8_t>& bin, PhysicsTables& t)
{
    if (bin.size() < 12 || std::memcmp(bin.data(), "VRPT", 4) != 0 || U32(&bin[4]) != 1)
        return false;
    uint32_t count = U32(&bin[8]);
    size_t p = 12;
    for (uint32_t e = 0; e < count; e++)
    {
        if (p + 2 > bin.size())
            return false;
        int nameLength = bin[p] | bin[p + 1] << 8;
        std::string name((const char*)&bin[p + 2], nameLength);
        p += 2 + nameLength;
        if (p + 4 > bin.size())
            return false;
        uint32_t n = U32(&bin[p]);
        p += 4;
        if (p + n * 4 > bin.size())
            return false;
        std::vector<int> values(n);
        for (uint32_t i = 0; i < n; i++)
            values[i] = (int)U32(&bin[p + i * 4]);
        p += n * 4;

        if (name.compare(0, 5, "cars/") == 0)
        {
            size_t slash = name.find('/', 5);
            int car = std::stoi(name.substr(5, slash - 5));
            std::string field = name.substr(slash + 1);
            if ((int)t.cars.size() <= car)
                t.cars.resize(car + 1);
            CarTable& c = t.cars[car];
            if (field == "name")
                c.name.assign(values.begin(), values.end());
            else if (field == "gears") c.gears = values;
            else if (field == "parameters") c.parameters = values;
            else if (field == "cameraViews") c.cameraViews = values;
            else if (field == "hitBox") c.hitBox = values;
            continue;
        }
        for (const Field& f : Fields)
            if (name == f.name)
            {
                t.*(f.member) = values;
                break;
            }
    }
    return true;
}

} //namespace vrsim
