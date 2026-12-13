//O save (Docs/07_Flow.md): dois arquivos JSON no formato da reimplementação anterior em C# (os saves são
//intercambiáveis), no cartão SD, na pasta sdmc:/3ds/VirtuousSpeedway3D (criada se não existir; os saves da pasta
//antiga, sdmc:/3ds/VirtuaRacingDeluxe, são copiados para ela na primeira leitura):
//  - playerData.sav: o progresso (versão, a lista label/valor, a cena, os recordes em longs e o último replay);
//  - playerConfig.sav: as configurações (volumes e as de jogo, como o LEVEL das OPTIONS).
//Homebrew não tem o arquivo de save do console nem o commit atômico dele; no lugar, os dois vão primeiro para .tmp
//inteiros e só então substituem os de verdade. Se a energia cair no meio, a leitura acha o
//antigo ou, se ele já tiver sido apagado, o .tmp completo.
//Uma leitura só, na primeira consulta (EnsureLoaded); a gravação só no Flush, e só do que mudou.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace vrflow
{
    //A última corrida com as 5 voltas: o resultado e a fita (Game::StoreReplay / LoadReplay).
    struct ReplayData
    {
        int version = 0, level = 0, carType = 0, manualGearbox = 0, track = 0;
        std::vector<int> laps, tapeLaps;
        int best = 0, tapeBest = 0, tapeCount = 0;
        std::string tape, tapeAnalog;     //base64
    };

    class SaveSystem
    {
    public:
        static const int CurrentSaveVersion = 1;
        //Volumes de 0..100 (a AUDIO SETTINGS mostra de 10 em 10); padrão 80, 8 de 10, escolhido testando no aparelho.
        //VolumeOptionsLabel marca a revisão dos padrões: um save sem ela ou com valor menor que VolumeOptionsVersion
        //tem o Music e o SFX postos em 80 uma vez (saves mais antigos guardavam 100).
        static const int DefaultVolume = 80;
        static const int VolumeOptionsVersion = 2;
        static const int DefaultLevel = 1;          //$0D5A: o boot do original põe NORMAL
        static constexpr const char* MasterVolumeLabel = "Master";
        static constexpr const char* MusicVolumeLabel = "Music";
        static constexpr const char* SFXVolumeLabel = "SFX";
        //Da AUDIO SETTINGS: o ENGINE (padrão 80) e o MASTER (MasterMix, padrão 100). O "Master", que nenhuma tela usa,
        //continua no save como está.
        static constexpr const char* EngineVolumeLabel = "Engine";
        static constexpr const char* MasterMixLabel = "MasterMix";
        static const int DefaultMasterMix = 100;
        static constexpr const char* LanguageLabel = "Language";
        static constexpr const char* LevelLabel = "Level"; //FDA9: 0 EASY, 1 NORMAL, 2 HARD
        static constexpr const char* VolumeOptionsLabel = "VolumeOptions";

        //Grava o que mudou (no main.cpp, a cada troca de cena e na saída; nas OPTIONS e nos recordes, na hora).
        void Flush();
        //Partida nova: zera o progresso e preserva as configurações e os recordes.
        void NewGame();

        int GetContentValue(const std::string& label, int fallback = 0);
        void SetContentValue(const std::string& label, int value);

        //Os recordes (vazios: nunca gravados, valem os padrões da ROM).
        const std::vector<int>& RankingRecords();
        const std::vector<int>& BestLapRecords();
        const std::vector<int>& TimeAttackRecords();
        void SetRecords(const std::vector<int>& ranking, const std::vector<int>& bestLaps,
            const std::vector<int>& timeAttack);
        //O último replay (nullptr: nenhum).
        const ReplayData* Replay();
        void SetReplay(const ReplayData& replay);

        int GetAudioSetting(const std::string& label);
        void SetAudioSetting(const std::string& label, int value);
        int GetGameplaySetting(const std::string& label, int fallback = 0);
        void SetGameplaySetting(const std::string& label, int value);

        //Para o console: o resultado da última gravação.
        bool LastWriteFailed() const { return writeFailed; }

    private:
        using List = std::vector<std::pair<std::string, int>>;
        struct PlayerData
        {
            int version = CurrentSaveVersion;
            List contentProgress;
            std::string lastScene;
            std::vector<int> ranking, bestLaps, timeAttack;
            ReplayData replay;
        };
        struct GameSettings
        {
            List audioSettings, gameplaySettings;
        };

        bool loaded = false, progressDirty = false, settingsDirty = false, writeFailed = false;
        PlayerData progress;
        GameSettings settings;

        void EnsureLoaded();
        bool ReadProgress(const std::string& text);
        bool ReadSettings(const std::string& text);
        std::string WriteProgress() const;
        std::string WriteSettings() const;
        void EnsureEntry(List& list, const char* label, int value);
        static int* Find(List& list, const std::string& label);
        bool SetEntry(List& list, const std::string& label, int value);
    };
}
