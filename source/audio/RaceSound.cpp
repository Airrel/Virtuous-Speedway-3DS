#include "RaceSound.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace vraudio
{
    namespace
    {
        struct Entry { int command; const char* file; };

        //Os bancos, com os nomes de arquivo do convert_sounds.py (espaços -> _, .vrs). Música: tocada do romfs.
        const Entry DemoMusic[] = {
            { 0x9B, "Music/OriginalSoundtrack/01._Demonstration" },   //música da demo
            { 0x9D, "SFX/DEMOSTART" },                                //START na demo (toca na fonte da música)
        };
        //Nos menus a música volta ao começo no fim.
        const Entry MenuMusic[] = {
            { 0x81, "Music/OriginalSoundtrack/02._Select_BGM" },      //MODE / CAR / COURSE SELECT
            { 0x8F, "Music/OriginalSoundtrack/23._Records" },         //a RECORDS do MODE SELECT
            { 0x92, "Music/OriginalSoundtrack/21._Name_Entry" },      //a NAME ENTRY (cena Records)
            { 0x8E, "Music/OriginalSoundtrack/24._Result" },          //o RESULT e a TA RESULT
        };
        //Só no sound test das OPTIONS: a música que nenhum banco usa ($98) e a voz $C9.
        const Entry TestMusic[] = {
            { 0x98, "Music/OriginalSoundtrack/25._2P_Battle" },
        };
        const Entry TestEffects[] = {
            { 0xC9, "Voices/3_TITLELOGO" },
        };
        //Os efeitos dos menus (cursor e confirmação), no mesmo canal dos da corrida.
        const Entry MenuEffects[] = {
            { 0xA9, "SFX/13_SELECT" }, { 0xA8, "SFX/14_DECIDE" },
        };
        const Entry RaceMusic[] = {
            { 0x82, "Music/OriginalSoundtrack/03._Big_Forest" },      //tema da pista (GO / luz verde)
            { 0x83, "Music/OriginalSoundtrack/04._Bay_Bridge" },
            { 0x84, "Music/OriginalSoundtrack/05._Acropolis" },
            { 0x99, "Music/OriginalSoundtrack/06._Highland" },
            { 0x9E, "Music/OriginalSoundtrack/07._Sand_Park" },
            { 0x85, "Music/OriginalSoundtrack/08._Time_Extend_1" },
            { 0x86, "Music/OriginalSoundtrack/09._Time_Extend_2" },
            { 0x87, "Music/OriginalSoundtrack/10._Time_Extend_3" },
            { 0x88, "Music/OriginalSoundtrack/11._Time_Extend_4" },
            { 0x89, "Music/OriginalSoundtrack/12._Time_Extend_5" },
            { 0x94, "Music/OriginalSoundtrack/13._Laps_1" },
            { 0x8A, "Music/OriginalSoundtrack/14._Laps_2" },
            { 0x8B, "Music/OriginalSoundtrack/15._Laps_3" },
            { 0x8C, "Music/OriginalSoundtrack/16._Laps_4" },
            { 0x8D, "Music/OriginalSoundtrack/17._Laps_5" },
            { 0x90, "Music/OriginalSoundtrack/18._Pit_In" },
            { 0x91, "Music/OriginalSoundtrack/19._Pit_Out" },
            { 0x96, "Music/OriginalSoundtrack/20._Get_Goal" },
            { 0x95, "Music/OriginalSoundtrack/28._Game_Over" },
            { 0x9A, "Music/OriginalSoundtrack/22._Replay" },
            { 0x93, "Music/OriginalSoundtrack/26._Time_Attack" },
            { 0x97, "Music/OriginalSoundtrack/27._Fastest_Lap" },
        };
        //Efeitos e vozes da corrida (Sound Test do original). Os motores de loop único ($A0..$A2) não entram: os três
        //carros têm os loops por valor (engineLoops).
        const Entry RaceEffects[] = {
            { 0xBC, "SFX/0_PASSINGV8" }, { 0xBB, "SFX/1_PASSINGV10" }, { 0xB3, "SFX/2_PASSINGV12" },
            { 0xB1, "SFX/3_BRAKE" }, { 0xD2, "SFX/4_ROADNOISE" }, { 0xB7, "SFX/5_BOUNDING" },
            { 0xB5, "SFX/6_HITOBJECT1" }, { 0xB8, "SFX/7_HITOBJECT2" }, { 0xB0, "SFX/8_CRUSH" },
            { 0xB4, "SFX/9_SLIP1" }, { 0xBD, "SFX/10_SLIP2" }, { 0xB2, "SFX/11_SPIN" }, { 0xBA, "SFX/12_PITWORK" },
            { 0xA6, "SFX/STARTLIGHT1" }, { 0xA7, "SFX/STARTLIGHT2" },
            { 0xBF, "Voices/0_TIMEBONUS" }, { 0xBE, "Voices/1_FINALLAP" }, { 0xC5, "Voices/2_CONGRATULATIONS" },
            { 0xCB, "Voices/4_FASTESTLAP" }, { 0xC4, "Voices/5_GETGOAL" }, { 0xC0, "Voices/6_THREE" },
            { 0xC1, "Voices/7_TWO" }, { 0xC2, "Voices/8_ONE" }, { 0xC3, "Voices/9_GO" },
        };

        //Os loops do motor (tools/engine_loops.py, das gravações do 32X com o valor travado): valores $1A5E + $40 x i,
        //cada um no tom do próprio valor, até o mais próximo do teto do carro (Docs/06_Sound.md).
        const char* const LoopCars[] = { "StockCar", "Prototype", "Formula" };   //$A0, $A1, $A2
        const int LoopStep = 0x40;
        //A troca de loop: só quando o valor passa da metade do caminho mais esta folga, e em FadeFrames quadros
        //(potência constante: os dois loops não têm fase em comum).
        const int LoopHysteresis = 4;
        const int FadeFrames = 4;
        //Loops mais longos que isso (amostras) ganham pontos de busca: o do Prototype cobre uma volta inteira da
        //ondulação lenta do timbre (~3 s), e a troca de loop continua na mesma fração da volta, em vez de recomeçá-la.
        const u32 LongLoop = 44100;

        //$32B30: prioridade de cada comando de $A0 a $D2 (a dos efeitos; a música é $80).
        const uint8_t EffectPriority[] = {
            0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, //A0
            0x78, 0x73, 0x78, 0x76, 0x73, 0x74, 0x71, 0x74, 0x74, 0x74, 0x78, 0x76, 0x76, 0x71, 0x7E, 0x7E, //B0
            0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x72, 0x7E, 0x7F, 0x7E, 0x76, 0x76, 0x76, 0x76, //C0
            0x76, 0x76, 0x73                                                                                //D0
        };
        const int StopEffect = 0xC8;

        //O volume base de cada fonte (o motor fica abaixo da música e dos efeitos).
        const float MusicVolume = 1.0f, EngineVolume = 0.45f, EffectVolume = 1.0f;
        const float EnginePitchScale = 1.0f;     //a opção de pitch do motor da versão japonesa (sem efeito em 1)

        const int EngineIdleFrequency = 0x1A5E;  //o valor do motor na marcha lenta
        //Por comando do motor ($A0 Stock Car, $A1 Prototype, $A2 Formula): valor do motor por marcha lenta a mais.
        const float EngineSteps[] = { 118.0f, 174.0f, 94.0f };
        //A cópia do túnel: quanto o valor do motor fica abaixo (BizHawk: 16 e 32 exatos).
        const int TunnelDetune[] = { 16, 32, 32 };
        const float TunnelLevel = 0.92f;          //cada uma das duas vozes (RMS total 1,30 vez o normal)
        const float MaxPitch = 3.0f;              //teto do pitch, como na reimplementação anterior em C#
        //Passa-baixa do motor, no DSP: os loops do 32X vêm do BizHawk, sem o filtro analógico da saída do Mega Drive,
        //e soavam agudos demais no aparelho; 2,5 kHz foi o corte escolhido de ouvido.
        const float EngineLowPass = 2500.0f;

        //Canais do DSP: 0 e 1 a música, 2..5 o motor, 6 o efeito.
        const int MusicLeft = 0, MusicRight = 1, EngineFirst = 2, EffectChannel = 6;

        float Ratio(int car, int frequency)
        {
            return 1.0f + (frequency - EngineIdleFrequency) / EngineSteps[car];
        }

    }

    bool RaceSound::Load()
    {
        music.Bind(MusicLeft, MusicRight);
        for (int i = 0; i < EngineVoices; i++)
        {
            engine[i].Bind(EngineFirst + i);
            engine[i].SetLowPass(EngineLowPass);
        }
        effect.Bind(EffectChannel);
        music.SetVolume(MusicVolume * musicGain);
        effect.SetVolume(EffectVolume * sfxGain);
        bool ok = true;
        char path[96];
        auto loadEffect = [&](const Entry& e)
        {
            std::snprintf(path, sizeof path, "romfs:/sound/%s.vrs", e.file);
            if (effects[e.command - 0xA0].Load(path))
                loaded++;
            else
                ok = false;
        };
        for (const Entry& e : RaceEffects)
            loadEffect(e);
        for (const Entry& e : MenuEffects)
            loadEffect(e);
        for (const Entry& e : TestEffects)
            loadEffect(e);
        for (int c = 0; c < Cars; c++)
        {
            LoopSet& set = engineLoops[c];
            set.count = 0;
            //Até o primeiro que falta (o número de loops depende do teto do carro).
            for (int i = 0; i < LoopsPerCar; i++)
            {
                EngineLoop& loop = set.loops[i];
                loop.value = EngineIdleFrequency + LoopStep * i;
                std::snprintf(path, sizeof path, "romfs:/sound/EngineLoops32X/%s_%04X.vrs", LoopCars[c], loop.value);
                if (!loop.sound.Load(path))
                    break;
                //Os loops longos (uma volta da ondulação do Prototype) continuam do mesmo ponto da volta na troca.
                if (loop.sound.samples > LongLoop)
                    loop.sound.BuildSeekTable();
                loaded++;
                set.count++;
            }
            if (set.count == 0)
                ok = false;
        }
        return ok;
    }

    void RaceSound::Free()
    {
        StopAll();
        music.Stop();
        for (vrassets::Sound& s : effects)
            s.Free();
        for (LoopSet& set : engineLoops)
        {
            for (EngineLoop& loop : set.loops)
                loop.sound.Free();
            set.count = 0;
        }
    }

    void RaceSound::SetBank(Bank b)
    {
        bank = b;
    }

    const vrassets::Sound* RaceSound::FindEffect(int command) const
    {
        if (command < 0xA0 || command >= 0xE0)
            return nullptr;
        //Cada banco só com os seus: os do menu são $A8 e $A9.
        bool menuEffect = command == 0xA8 || command == 0xA9;
        if ((bank == Bank::Menu) != menuEffect || bank == Bank::Demo)
            return nullptr;
        const vrassets::Sound& s = effects[command - 0xA0];
        return s.channels ? &s : nullptr;
    }

    const char* RaceSound::FindMusic(int command) const
    {
        if (bank == Bank::Demo)
        {
            for (const Entry& e : DemoMusic)
                if (e.command == command)
                    return e.file;
            return nullptr;
        }
        if (bank == Bank::Menu)
        {
            for (const Entry& e : MenuMusic)
                if (e.command == command)
                    return e.file;
            return nullptr;
        }
        for (const Entry& e : RaceMusic)
            if (e.command == command)
                return e.file;
        return nullptr;
    }

    void RaceSound::Play(int command)
    {
        lastCommand = command;
        if (command >= 0xF0)
        {
            StopAll();
            return;
        }
        //$A6/$A7: as luzes; $A8/$A9: os menus
        if ((command >= 0xB0 && command <= 0xD2) || (command >= 0xA6 && command <= 0xA9))
        {
            PlayEffect(command);
            return;
        }
        if (command == 0xAB || (command >= 0xAD && command <= 0xAF))
        {
            SetTunnel(command != 0xAB);
            return;
        }
        if (command >= 0xA0 && command <= 0xA2)
        {
            //Os loops do motor não dependem do banco: valem também na demo.
            engineCommand = command;
            engineOn = true;
            engineSet = engineLoops[command - 0xA0].count ? &engineLoops[command - 0xA0] : nullptr;
            StopEngine();
            SetEngine(engineFrequency);
            return;
        }
        if (command >= 0x81 && command <= 0x9F)
        {
            const char* file = FindMusic(command);
            if (!file)
                return;
            char path[96];
            std::snprintf(path, sizeof path, "romfs:/sound/%s.vrs", file);
            //A troca volta ao volume cheio, mesmo depois de um fade.
            musicFadeStep = 0.0f;
            musicLevel = 1.0f;
            music.SetVolume(MusicVolume * musicGain);
            //O replay ($9A) também fica em laço, como no driver do original: a gravação da ROM tem um laço só (~176 s) e
            //o replay pode durar mais.
            music.Play(path, bank == Bank::Menu || command == 0x9A);
        }
    }

    //O sound test das OPTIONS: o arquivo do comando em qualquer banco, direto na fonte (sem a prioridade do driver); a
    //música toca uma vez (as vinhetas não têm laço). O $9D (START da demo) fica de fora.
    void RaceSound::PlayTest(int command)
    {
        lastCommand = command;
        if (command >= 0xA0 && command < 0xE0)
        {
            const vrassets::Sound& s = effects[command - 0xA0];
            if (s.channels)
            {
                effect.Play(s, false);
                effectPriority = 0;
            }
            return;
        }
        const char* file = nullptr;
        auto search = [&](const Entry* list, size_t count)
        {
            for (size_t i = 0; i < count && !file; i++)
                if (list[i].command == command)
                    file = list[i].file;
        };
        search(DemoMusic, sizeof DemoMusic / sizeof DemoMusic[0]);
        search(MenuMusic, sizeof MenuMusic / sizeof MenuMusic[0]);
        search(RaceMusic, sizeof RaceMusic / sizeof RaceMusic[0]);
        search(TestMusic, sizeof TestMusic / sizeof TestMusic[0]);
        if (!file || command == 0x9D)
            return;
        char path[96];
        std::snprintf(path, sizeof path, "romfs:/sound/%s.vrs", file);
        musicFadeStep = 0.0f;
        musicLevel = 1.0f;
        music.SetVolume(MusicVolume * musicGain);
        music.Play(path, false);
    }

    //Canal FM5: um efeito por vez, com a prioridade do driver.
    void RaceSound::PlayEffect(int command)
    {
        if (!effect.IsPlaying())
            effectPriority = 0;
        int priority = EffectPriority[command - 0xA0];
        if (priority < effectPriority)
            return;
        if (command == StopEffect)
        {
            effect.Stop();
            effectPriority = 0;
            return;
        }
        const vrassets::Sound* clip = FindEffect(command);
        if (!clip)
            return;
        effectPriority = priority;
        effect.Play(*clip, false);
    }

    void RaceSound::SetEngine(int frequency)
    {
        engineFrequency = frequency;
        //Parado pelo silêncio: o SetEngine de cada quadro não religa os loops.
        if (!engineOn || !engineSet)
            return;
        int car = engineCommand >= 0xA0 && engineCommand <= 0xA2 ? engineCommand - 0xA0 : 2;
        const EngineLoop* loops = engineSet->loops;
        int count = engineSet->count;
        //O loop mais próximo do valor; a troca espera a anterior terminar.
        int nearest = (int)std::lround((float)(frequency - EngineIdleFrequency) / LoopStep);
        nearest = nearest < 0 ? 0 : nearest >= count ? count - 1 : nearest;
        if (zone < 0)
        {
            zone = nearest;
            fade = 0;
        }
        else if (nearest != zone && fade == 0 && std::abs(frequency - loops[zone].value) > LoopStep / 2 + LoopHysteresis)
        {
            fadingZone = zone;
            zone = nearest;
            slot ^= 1;
            fade = FadeFrames;
        }
        if (fade > 0)
            fade--;
        const float HalfPi = 1.5707963f;
        float t = 1.0f - (float)fade / FadeFrames;
        float level = tunnel ? TunnelLevel : 1.0f;
        float ratio = Ratio(car, frequency);
        float detuned = Ratio(car, frequency - TunnelDetune[car]);
        int other = slot ^ 1;
        PlayLoop(car, slot, zone, std::sin(t * HalfPi) * level, ratio);
        if (tunnel)
            PlayLoop(car, slot + 2, zone, std::sin(t * HalfPi) * level, detuned);
        if (fadingZone >= 0 && fade > 0)
        {
            PlayLoop(car, other, fadingZone, std::cos(t * HalfPi) * level, ratio);
            if (tunnel)
                PlayLoop(car, other + 2, fadingZone, std::cos(t * HalfPi) * level, detuned);
        }
        else if (fadingZone >= 0)
        {
            for (int v = other; v < EngineVoices; v += 2)
            {
                engine[v].Stop();
                sourceLoop[v] = -1;
            }
            fadingZone = -1;
        }
    }

    void RaceSound::PlayLoop(int car, int voice, int k, float weight, float ratio)
    {
        Voice& v = engine[voice];
        const EngineLoop& loop = engineSet->loops[k];
        float pitch = ratio / Ratio(car, loop.value) * EnginePitchScale;
        if (pitch > MaxPitch)
            pitch = MaxPitch;
        v.SetVolume(EngineVolume * weight * engineGain);
        v.SetPitch(pitch);
        if (sourceLoop[voice] != k)
        {
            //A mesma fração do loop que a outra voz (a que sai na troca, ou a principal para a cópia do túnel) toca.
            u32 offset = 0;
            for (int ref : { voice ^ 1, voice ^ 2 })
                if (sourceLoop[ref] >= 0 && engine[ref].IsPlaying())
                {
                    const vrassets::Sound& r = engineSet->loops[sourceLoop[ref]].sound;
                    if (r.samples)
                        offset = (u32)((u64)(engine[ref].Position() % r.samples) * loop.sound.samples / r.samples);
                    break;
                }
            sourceLoop[voice] = k;
            v.Play(loop.sound, true, offset);
        }
    }

    void RaceSound::StopEngine()
    {
        tunnel = false;
        for (int i = 0; i < EngineVoices; i++)
        {
            engine[i].Stop();
            sourceLoop[i] = -1;
        }
        zone = fadingZone = -1;
        fade = slot = 0;
    }

    //$AD..$AF liga a cópia; o $AB a desliga e o motor volta ao volume normal, sem reiniciar.
    void RaceSound::SetTunnel(bool on)
    {
        tunnel = on;
        if (!on)
            for (int i = 2; i < EngineVoices; i++)
            {
                engine[i].Stop();
                sourceLoop[i] = -1;
            }
        SetEngine(engineFrequency);
    }

    //$2066 no fim do replay: a música sai em frames quadros. MusicFrame, a cada quadro, a abaixa.
    void RaceSound::FadeMusic(int frames)
    {
        if (frames > 0)
            musicFadeStep = music.Volume() / frames;
    }

    void RaceSound::SetMusicLevel(float level)
    {
        musicLevel = level;
        music.SetVolume(MusicVolume * level * musicGain);
    }

    void RaceSound::SetVolumes(int masterStep, int engineStep, int musicStep, int sfxStep)
    {
        auto gain = [](int step)
        {
            if (step <= 0)
                return 0.0f;
            if (step >= VolumeSteps)
                return 1.0f;
            return std::pow(10.0f, -0.15f * (VolumeSteps - step));   //-3 dB por passo
        };
        float master = gain(masterStep);
        musicGain = master * gain(musicStep);
        sfxGain = master * gain(sfxStep);
        engineGain = master * gain(engineStep);
        effect.SetVolume(EffectVolume * sfxGain);
        //A música que toca muda na hora (a que está saindo no fade segue o fade); o motor, no próximo SetEngine.
        if (musicFadeStep <= 0.0f)
            music.SetVolume(MusicVolume * musicLevel * musicGain);
    }

    void RaceSound::MusicFrame()
    {
        if (musicFadeStep <= 0.0f)
            return;
        float v = music.Volume() - musicFadeStep;
        if (v < 0.0f)
            v = 0.0f;
        music.SetVolume(v);
        if (v <= 0.0f)
        {
            music.Stop();
            musicFadeStep = 0.0f;
        }
    }

    void RaceSound::StopAll()
    {
        music.Stop();
        StopEngine();
        engineOn = false;
        effect.Stop();
        effectPriority = 0;
    }

    void RaceSound::SetPaused(bool paused)
    {
        music.SetPaused(paused);
        for (Voice& v : engine)
            v.SetPaused(paused);
        effect.SetPaused(paused);
    }

    void RaceSound::Update()
    {
        music.Update();
        for (Voice& v : engine)
            v.Update();
    }
}
