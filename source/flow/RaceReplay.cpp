//O INSTANT REPLAY entre as cenas (Docs/07_Flow.md): a fita da última corrida fica no Game (tape, replayPlaying,
//replayReturning, replaySaved). Fuga do original: a corrida com as 5 voltas fica no save (StoreReplay), com o carro, o
//câmbio, o LEVEL e a pista, e LoadReplay a devolve para o RESULT da corrida gravada (o 2P do MODE SELECT, que fica
//escurecido). A fita vai em base64 padrão, legível pela reimplementação anterior em C# (versão 2: o d-pad e o Circle
//Pad).
#include "Game.h"
#include <algorithm>
#include <cstring>

using namespace vrsim;

namespace vrflow
{
    const int Game::LapChoices[Game::LapChoiceCount] = { 5, 10, 15, 20 };

    namespace
    {
        const int ReplayVersion = 2;
        const char Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

        std::string ToBase64(const uint8_t* data, int count)
        {
            std::string out;
            out.reserve((count + 2) / 3 * 4);
            for (int i = 0; i < count; i += 3)
            {
                int n = count - i;
                u32 v = data[i] << 16 | (n > 1 ? data[i + 1] << 8 : 0) | (n > 2 ? data[i + 2] : 0);
                out += Alphabet[v >> 18 & 63];
                out += Alphabet[v >> 12 & 63];
                out += n > 1 ? Alphabet[v >> 6 & 63] : '=';
                out += n > 2 ? Alphabet[v & 63] : '=';
            }
            return out;
        }

        int Sextet(char c)
        {
            if (c >= 'A' && c <= 'Z') return c - 'A';
            if (c >= 'a' && c <= 'z') return c - 'a' + 26;
            if (c >= '0' && c <= '9') return c - '0' + 52;
            if (c == '+') return 62;
            if (c == '/') return 63;
            return -1;
        }

        //false com caractere inválido ou tamanho errado (os espaços são ignorados).
        bool FromBase64(const std::string& text, std::vector<uint8_t>& out)
        {
            out.clear();
            u32 v = 0;
            int bits = 0, pad = 0, chars = 0;
            for (char c : text)
            {
                if (c == ' ' || c == '\n' || c == '\r' || c == '\t')
                    continue;
                chars++;
                if (c == '=')
                {
                    pad++;
                    continue;
                }
                int s = Sextet(c);
                if (s < 0 || pad > 0)
                    return false;
                v = v << 6 | s;
                bits += 6;
                if (bits >= 8)
                {
                    bits -= 8;
                    out.push_back((uint8_t)(v >> bits));
                }
            }
            return chars % 4 == 0 && pad <= 2;
        }
    }

    void Game::StoreReplay(RecordBook& book)
    {
        ReplayData d;
        d.version = ReplayVersion;
        d.level = replayLevel;
        d.carType = replayCar;
        d.manualGearbox = replayManual ? 1 : 0;
        d.track = book.Track;
        d.laps = book.Laps;
        d.best = book.RaceBest;
        d.tapeLaps = tape.LapTimes;
        d.tapeBest = tape.Best;
        d.tapeCount = tape.Count;
        d.tape = ToBase64(tape.Pad.data(), tape.Count);
        d.tapeAnalog = ToBase64(reinterpret_cast<const uint8_t*>(tape.Analog.data()), tape.Count);
        save.SetReplay(d);
        save.Flush();
    }

    bool Game::LoadReplay(RecordBook& book)
    {
        const ReplayData* d = save.Replay();
        if (!d || d->laps.empty() || d->tapeLaps.empty())
            return false;
        //Um save editado à mão não derruba o jogo: carro e pista fora da faixa contam como ilegíveis.
        if (d->carType < 0 || d->carType >= CarTypes || d->track < 0 || d->track >= TrackCount)
            return false;
        std::vector<uint8_t> pad, analog;
        if (!FromBase64(d->tape, pad) || (int)pad.size() != d->tapeCount || (int)pad.size() > ReplayTape::Capacity)
            return false;
        bool hasAnalog = d->version >= 2 && !d->tapeAnalog.empty();
        if (hasAnalog && (!FromBase64(d->tapeAnalog, analog) || analog.size() != pad.size()))
            return false;

        tape.Clear();
        std::copy(pad.begin(), pad.end(), tape.Pad.begin());
        std::fill(tape.Analog.begin(), tape.Analog.end(), 0); //replay de antes da versão 2: só o d-pad
        if (hasAnalog)
            std::memcpy(tape.Analog.data(), analog.data(), analog.size());
        tape.Count = (int)pad.size();
        std::fill(tape.LapTimes.begin(), tape.LapTimes.end(), 0);
        std::copy_n(d->tapeLaps.begin(), std::min(d->tapeLaps.size(), tape.LapTimes.size()), tape.LapTimes.begin());
        tape.Best = d->tapeBest;
        replayLevel = d->version >= 1 ? d->level : SaveSystem::DefaultLevel;
        replayCar = d->carType;
        replayManual = d->manualGearbox != 0;

        book.HasRace = true;
        book.Type = d->carType;
        book.Track = d->track;
        std::fill(book.Laps.begin(), book.Laps.end(), 0);
        std::copy_n(d->laps.begin(), std::min(d->laps.size(), book.Laps.size()), book.Laps.begin());
        book.RaceBest = d->best;
        book.NewRecordFlags = 0; //sem NAME ENTRY
        book.TimeAttackLaps = 0; //o replay é sempre de uma corrida normal
        return true;
    }
}
