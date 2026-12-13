#include "SaveSystem.h"
#include <cstdio>
#include <sys/stat.h>
#include "Json.h"

using vrassets::JsonValue;
using vrassets::JsonWriter;

namespace vrflow
{
    namespace
    {
        const char* const RootFolder = "sdmc:/3ds";
        const char* const SaveFolder = "sdmc:/3ds/VirtuousSpeedway3D";
        const char* const ProgressPath = "sdmc:/3ds/VirtuousSpeedway3D/playerData.sav";
        const char* const SettingsPath = "sdmc:/3ds/VirtuousSpeedway3D/playerConfig.sav";
        //A pasta antiga: os saves dela são copiados para a nova (Migrate).
        const char* const OldProgressPath = "sdmc:/3ds/VirtuaRacingDeluxe/playerData.sav";
        const char* const OldSettingsPath = "sdmc:/3ds/VirtuaRacingDeluxe/playerConfig.sav";
        const char* const TempSuffix = ".tmp";
        const long MaxFileBytes = 1 << 20;          //um save maior que isto não é nosso

        bool ReadText(const std::string& path, std::string& out)
        {
            out.clear();
            FILE* f = std::fopen(path.c_str(), "rb");
            if (!f)
                return false;
            std::fseek(f, 0, SEEK_END);
            long size = std::ftell(f);
            std::fseek(f, 0, SEEK_SET);
            bool ok = size > 0 && size <= MaxFileBytes;
            if (ok)
            {
                out.resize((size_t)size);
                ok = std::fread(&out[0], 1, (size_t)size, f) == (size_t)size;
            }
            std::fclose(f);
            return ok;
        }

        bool WriteText(const std::string& path, const std::string& text)
        {
            FILE* f = std::fopen(path.c_str(), "wb");
            if (!f)
                return false;
            bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
            ok = std::fflush(f) == 0 && ok;
            ok = std::fclose(f) == 0 && ok;
            return ok;
        }

        //O arquivo inteiro, ou o .tmp completo se o de verdade sumiu (a energia caiu entre o remove e o rename) ou não
        //se lê. parse decide se o texto serve.
        template <class Parse> bool ReadSave(const char* path, Parse parse)
        {
            std::string text;
            if (ReadText(path, text) && parse(text))
                return true;
            return ReadText(std::string(path) + TempSuffix, text) && parse(text);
        }

        //O save da pasta antiga, se a nova ainda não tem o dela: copiado inteiro (pelo .tmp, como no Flush), sem apagar
        //o antigo. Uma vez por arquivo; depois a nova pasta já tem o dela e o antigo é ignorado.
        void Migrate(const char* oldPath, const char* path)
        {
            struct stat st;
            if (stat(path, &st) == 0 || stat((std::string(path) + TempSuffix).c_str(), &st) == 0)
                return;
            std::string text;
            if (!ReadText(oldPath, text) && !ReadText(std::string(oldPath) + TempSuffix, text))
                return;
            mkdir(RootFolder, 0777);
            mkdir(SaveFolder, 0777);
            std::string temp = std::string(path) + TempSuffix;
            if (WriteText(temp, text))
                std::rename(temp.c_str(), path);
        }

        bool Replace(const char* path)
        {
            std::string temp = std::string(path) + TempSuffix;
            std::remove(path);
            return std::rename(temp.c_str(), path) == 0;
        }

        void WriteList(JsonWriter& w, const char* key, const std::vector<std::pair<std::string, int>>& list)
        {
            w.BeginArray(key);
            for (const auto& e : list)
            {
                w.BeginObject(nullptr);
                w.Text("label", e.first);
                w.Int("value", e.second);
                w.EndObject();
            }
            w.EndArray();
        }

        void ReadList(const JsonValue& root, const char* key, std::vector<std::pair<std::string, int>>& list)
        {
            list.clear();
            const JsonValue* v = root.Find(key);
            if (!v || v->type != JsonValue::Type::Array)
                return;
            for (const JsonValue& item : v->items)
                if (item.type == JsonValue::Type::Object)
                    list.emplace_back(item.TextAt("label"), item.IntAt("value"));
        }
    }

    //Leitura

    void SaveSystem::EnsureLoaded()
    {
        if (loaded)
            return;
        loaded = true;
        Migrate(OldProgressPath, ProgressPath);
        Migrate(OldSettingsPath, SettingsPath);
        //Save ilegível vira save novo: é melhor que travar o jogo.
        if (!ReadSave(ProgressPath, [this](const std::string& t) { return ReadProgress(t); }))
            progress = PlayerData();
        if (!ReadSave(SettingsPath, [this](const std::string& t) { return ReadSettings(t); }))
            settings = GameSettings();
        //Os padrões de quem nunca salvou, ou de opção nova adicionada depois do save.
        EnsureEntry(settings.audioSettings, MasterVolumeLabel, DefaultVolume);
        EnsureEntry(settings.audioSettings, MusicVolumeLabel, DefaultVolume);
        EnsureEntry(settings.audioSettings, SFXVolumeLabel, DefaultVolume);
        EnsureEntry(settings.audioSettings, EngineVolumeLabel, DefaultVolume);
        EnsureEntry(settings.audioSettings, MasterMixLabel, DefaultMasterMix);
        EnsureEntry(settings.gameplaySettings, LanguageLabel, 0);
        EnsureEntry(settings.gameplaySettings, LevelLabel, DefaultLevel);
        const int* volumeOptions = Find(settings.gameplaySettings, VolumeOptionsLabel);
        if (!volumeOptions || *volumeOptions < VolumeOptionsVersion)
        {
            SetEntry(settings.audioSettings, MusicVolumeLabel, DefaultVolume);
            SetEntry(settings.audioSettings, SFXVolumeLabel, DefaultVolume);
            SetEntry(settings.gameplaySettings, VolumeOptionsLabel, VolumeOptionsVersion);
            settingsDirty = true;
        }
    }

    bool SaveSystem::ReadProgress(const std::string& text)
    {
        JsonValue root;
        if (!vrassets::ParseJson(text, root) || root.type != JsonValue::Type::Object)
            return false;
        PlayerData d;
        d.version = root.IntAt("version", CurrentSaveVersion);
        ReadList(root, "contentProgress", d.contentProgress);
        d.lastScene = root.TextAt("lastScene");
        d.ranking = root.IntsAt("ranking");
        d.bestLaps = root.IntsAt("bestLaps");
        d.timeAttack = root.IntsAt("timeAttack");
        if (const JsonValue* r = root.Find("replay"))
        {
            ReplayData& p = d.replay;
            p.version = r->IntAt("version");
            p.level = r->IntAt("level");
            p.carType = r->IntAt("carType");
            p.manualGearbox = r->IntAt("manualGearbox");
            p.track = r->IntAt("track");
            p.laps = r->IntsAt("laps");
            p.best = r->IntAt("best");
            p.tapeLaps = r->IntsAt("tapeLaps");
            p.tapeBest = r->IntAt("tapeBest");
            p.tapeCount = r->IntAt("tapeCount");
            p.tape = r->TextAt("tape");
            p.tapeAnalog = r->TextAt("tapeAnalog");
        }
        progress = std::move(d);
        return true;
    }

    bool SaveSystem::ReadSettings(const std::string& text)
    {
        JsonValue root;
        if (!vrassets::ParseJson(text, root) || root.type != JsonValue::Type::Object)
            return false;
        GameSettings s;
        ReadList(root, "audioSettings", s.audioSettings);
        ReadList(root, "gameplaySettings", s.gameplaySettings);
        settings = std::move(s);
        return true;
    }

    //Gravação: os campos na ordem em que a reimplementação anterior em C# os grava.

    std::string SaveSystem::WriteProgress() const
    {
        JsonWriter w;
        w.BeginObject();
        w.Int("version", progress.version);
        WriteList(w, "contentProgress", progress.contentProgress);
        w.Text("lastScene", progress.lastScene);
        w.Ints("ranking", progress.ranking);
        w.Ints("bestLaps", progress.bestLaps);
        w.Ints("timeAttack", progress.timeAttack);
        const ReplayData& p = progress.replay;
        w.BeginObject("replay");
        w.Int("version", p.version);
        w.Int("level", p.level);
        w.Int("carType", p.carType);
        w.Int("manualGearbox", p.manualGearbox);
        w.Int("track", p.track);
        w.Ints("laps", p.laps);
        w.Int("best", p.best);
        w.Ints("tapeLaps", p.tapeLaps);
        w.Int("tapeBest", p.tapeBest);
        w.Int("tapeCount", p.tapeCount);
        w.Text("tape", p.tape);
        w.Text("tapeAnalog", p.tapeAnalog);
        w.EndObject();
        w.EndObject();
        return w.Result();
    }

    std::string SaveSystem::WriteSettings() const
    {
        JsonWriter w;
        w.BeginObject();
        WriteList(w, "audioSettings", settings.audioSettings);
        WriteList(w, "gameplaySettings", settings.gameplaySettings);
        w.EndObject();
        return w.Result();
    }

    void SaveSystem::Flush()
    {
        EnsureLoaded();
        if (!progressDirty && !settingsDirty)
            return;
        mkdir(RootFolder, 0777);
        mkdir(SaveFolder, 0777);
        //Primeiro os dois .tmp inteiros; só com os dois prontos os de verdade são trocados, para os dois arquivos
        //mudarem juntos.
        std::string progressTemp = std::string(ProgressPath) + TempSuffix;
        std::string settingsTemp = std::string(SettingsPath) + TempSuffix;
        bool progressOk = !progressDirty || WriteText(progressTemp, WriteProgress());
        bool settingsOk = !settingsDirty || WriteText(settingsTemp, WriteSettings());
        writeFailed = !progressOk || !settingsOk;
        if (writeFailed)
        {
            //Falha não derruba o jogo (cartão cheio, protegido): a flag continua suja e a próxima tentativa reescreve.
            if (progressDirty)
                std::remove(progressTemp.c_str());
            if (settingsDirty)
                std::remove(settingsTemp.c_str());
            return;
        }
        if (progressDirty && Replace(ProgressPath))
            progressDirty = false;
        if (settingsDirty && Replace(SettingsPath))
            settingsDirty = false;
        writeFailed = progressDirty || settingsDirty;
    }

    void SaveSystem::NewGame()
    {
        EnsureLoaded();
        PlayerData fresh;
        fresh.ranking = progress.ranking;           //recorde não é progresso da partida
        fresh.bestLaps = progress.bestLaps;
        fresh.timeAttack = progress.timeAttack;
        fresh.replay = progress.replay;
        progress = std::move(fresh);
        progressDirty = true;
        Flush();
    }

    //Listas label/valor

    void SaveSystem::EnsureEntry(List& list, const char* label, int value)
    {
        if (!Find(list, label))
        {
            list.emplace_back(label, value);
            settingsDirty = true;
        }
    }

    int* SaveSystem::Find(List& list, const std::string& label)
    {
        for (auto& e : list)
            if (e.first == label)
                return &e.second;
        return nullptr;
    }

    bool SaveSystem::SetEntry(List& list, const std::string& label, int value)
    {
        if (int* v = Find(list, label))
        {
            if (*v == value)
                return false;                       //nada mudou: não suja o save à toa
            *v = value;
        }
        else
            list.emplace_back(label, value);
        return true;
    }

    int SaveSystem::GetContentValue(const std::string& label, int fallback)
    {
        EnsureLoaded();
        int* v = Find(progress.contentProgress, label);
        return v ? *v : fallback;
    }

    void SaveSystem::SetContentValue(const std::string& label, int value)
    {
        EnsureLoaded();
        if (SetEntry(progress.contentProgress, label, value))
            progressDirty = true;
    }

    int SaveSystem::GetAudioSetting(const std::string& label)
    {
        EnsureLoaded();
        int* v = Find(settings.audioSettings, label);
        return v ? *v : DefaultVolume;
    }

    void SaveSystem::SetAudioSetting(const std::string& label, int value)
    {
        EnsureLoaded();
        if (SetEntry(settings.audioSettings, label, value))
            settingsDirty = true;
    }

    int SaveSystem::GetGameplaySetting(const std::string& label, int fallback)
    {
        EnsureLoaded();
        int* v = Find(settings.gameplaySettings, label);
        return v ? *v : fallback;
    }

    void SaveSystem::SetGameplaySetting(const std::string& label, int value)
    {
        EnsureLoaded();
        if (SetEntry(settings.gameplaySettings, label, value))
            settingsDirty = true;
    }

    //Recordes e replay

    const std::vector<int>& SaveSystem::RankingRecords()
    {
        EnsureLoaded();
        return progress.ranking;
    }

    const std::vector<int>& SaveSystem::BestLapRecords()
    {
        EnsureLoaded();
        return progress.bestLaps;
    }

    const std::vector<int>& SaveSystem::TimeAttackRecords()
    {
        EnsureLoaded();
        return progress.timeAttack;
    }

    void SaveSystem::SetRecords(const std::vector<int>& ranking, const std::vector<int>& bestLaps,
        const std::vector<int>& timeAttack)
    {
        EnsureLoaded();
        progress.ranking = ranking;
        progress.bestLaps = bestLaps;
        progress.timeAttack = timeAttack;
        progressDirty = true;
    }

    const ReplayData* SaveSystem::Replay()
    {
        EnsureLoaded();
        return progress.replay.tapeCount > 0 ? &progress.replay : nullptr;
    }

    void SaveSystem::SetReplay(const ReplayData& replay)
    {
        EnsureLoaded();
        progress.replay = replay;
        progressDirty = true;
    }
}
