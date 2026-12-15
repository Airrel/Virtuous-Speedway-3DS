#include "Game.h"
#include <cstdio>
#include "DspFirmware.h"

extern const char* const VrVersion;   //gerada no link (Makefile)

namespace vrflow
{
    const char* const Tracks[TrackCount] = { "BigForest", "BayBridge", "Acropolis", "Highland", "SandPark" };

    namespace
    {
        const char* const CarCorners[CarTypes] = { "Type0_Formula", "Type1_StockCar", "Type2_Prototype" };

        //Microssegundos entre dois valores do relógio do sistema (268 MHz no Old e no New).
        u32 Micros(u64 ticks) { return (u32)(ticks * 1000000ULL / SYSCLOCK_ARM11); }
    }

    bool ReadFile(const char* path, std::vector<uint8_t>& out)
    {
        FILE* f = std::fopen(path, "rb");
        if (!f)
            return false;
        std::fseek(f, 0, SEEK_END);
        long n = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        out.resize(n);
        bool ok = std::fread(out.data(), 1, n, f) == (size_t)n;
        std::fclose(f);
        return ok;
    }

    bool LoadTrack(int index, TrackFiles& files, int car)
    {
        char path[96];
        std::snprintf(path, sizeof path, "romfs:/tracks/%s/CollisionMap.bytes", Tracks[index]);
        if (!ReadFile(path, files.map)) return false;
        std::snprintf(path, sizeof path, "romfs:/tracks/%s/CollisionData.bytes", Tracks[index]);
        if (!ReadFile(path, files.data)) return false;
        std::snprintf(path, sizeof path, "romfs:/tracks/%s/Segments.bytes", Tracks[index]);
        if (!ReadFile(path, files.segments)) return false;
        std::snprintf(path, sizeof path, "romfs:/tables/Corners_%s.bytes", CarCorners[car]);
        return ReadFile(path, files.corners);
    }

    void Stats::Tick(u64 spent)
    {
        ticks++;
        simSum += spent;
        if (spent > simWorst)
            simWorst = spent;
    }

    void Stats::Frame(int fps, bool counting)
    {
        u64 now = svcGetSystemTick();
        const u64 frameTicks = SYSCLOCK_ARM11 / fps;
        if (counting && lastFrame && now - lastFrame > frameTicks * 3 / 2)
            late++;
        lastFrame = now;
        float gpu = C3D_GetDrawingTime(), cpu = C3D_GetProcessingTime();
        if (frames > 2)
        {
            gpuSum += gpu;
            cpuSum += cpu;
            if (gpu > gpuWorst) gpuWorst = gpu;
            if (cpu > cpuWorst) cpuWorst = cpu;
        }
        frames++;
    }

    bool Game::ToggleStats(u32& down, u32 held)
    {
        if (!(down & KEY_B) || !(held & KEY_L) || !(held & KEY_R))
            return false;
        down &= ~KEY_B;
        showStats = !showStats;
        consoleClear();
        return true;
    }

    void Game::ClearConsole()
    {
        if (showStats)
            consoleClear();
    }

    vrsim::RecordBook& Game::Records()
    {
        if (!records)
        {
            records.reset(new vrsim::RecordBook(tables));
            std::vector<int> longs = save.RankingRecords();
            vrsim::RecordBook::FromLongs(longs, records->Ranking);
            longs = save.BestLapRecords();
            vrsim::RecordBook::FromLongs(longs, records->BestLaps);
            longs = save.TimeAttackRecords();
            vrsim::RecordBook::FromLongs(longs, records->TimeAttack);
        }
        return *records;
    }

    void Game::SaveRecords()
    {
        if (!records)
            return;
        save.SetRecords(vrsim::RecordBook::ToLongs(records->Ranking), vrsim::RecordBook::ToLongs(records->BestLaps),
            vrsim::RecordBook::ToLongs(records->TimeAttack));
        save.Flush();
    }

    int Game::Level()
    {
        int level = save.GetGameplaySetting(SaveSystem::LevelLabel, SaveSystem::DefaultLevel);
        return level < 0 ? 0 : level > 2 ? 2 : level;
    }

    //A segunda linha: a versão do build (Makefile: o arquivo VERSION e a data e hora do link), para saber o que foi
    //testado.
    void Game::PrintHeader(const char* scene) const
    {
        std::printf("\x1b[0;0H%s 3DS%s %d FPS\nversao %s\n%-32s\n\n", isNew ? "New" : "Old",
            isNew ? " (804 MHz)" : " (268 MHz)", fps, VrVersion, scene);
    }

    void Game::PrintStats(const Stats& s) const
    {
        int frames = s.frames ? s.frames : 1;
        std::printf("Quadro: %d+%d draws, %d tri, %d fora   \n", renderer.drawCalls, sprites.drawCalls,
            renderer.triangles, renderer.culled);
        if (vraudio::Available())
            std::printf("Som: %d arquivos, ultimo $%02X     \n\n", sound.Loaded(), sound.LastCommand());
        else
            std::printf("Som: sem o DSP (%s)\n\n", vraudio::DspFirmwareMessage());
        std::printf("                   media    pior\n");
        std::printf("Sim por tick (us) %6lu  %6lu   \n", (unsigned long)Micros(s.simSum / (s.ticks ? s.ticks : 1)),
            (unsigned long)Micros(s.simWorst));
        std::printf("GPU/quadro (ms)   %6.2f  %6.2f   \n", s.gpuSum / frames, s.gpuWorst);
        std::printf("CPU/quadro (ms)   %6.2f  %6.2f   \n", s.cpuSum / frames, s.cpuWorst);
        std::printf("Quadros atrasados: %d de %d   \n", s.late, s.frames);
        std::printf("Orcamento: %.2f ms por quadro\n\n", 1000.0f / fps);
    }
}
