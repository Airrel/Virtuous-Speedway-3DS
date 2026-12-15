#include "OptionsPanel.h"
#include <cstdio>
#include <cstring>

namespace vrflow
{
    namespace
    {
        const int MainRowStep = 20, MainTop = 40;
        const int LabelHeight = 16;
        const int ExitRom = 5;               //o EXIT na lista da ROM
        const int ExitY = 184;               //a linha do EXIT da ROM
        const int PageRowStep = 24;          //o passo das linhas da ROM
        const int LabelRight = 128;          //56 + 72: a borda direita dos rótulos da ROM (a do LEVEL)
        const int ValueX = 136;              //a coluna dos valores da ROM
        const int SettingsLeft = 56;         //a borda esquerda da imagem dos rótulos da ROM
        //VIDEO SETTINGS: os rótulos terminam em 130 (o DEPTH OF VIEW, com 116 de largura, começa em 14); as linhas: CAR
        //LOD, SMOOTH SKY e, depois de uma folga, os dois do 3D, o DEFAULT e o EXIT.
        const int VideoLabelRight = 130, VideoValueX = 138;
        const int VideoRows[VideoPage::Items] = { 40, 64, 100, 124, 148, ExitY };
        //A pausa: CONTINUE e QUIT centrados, com o centro dos dois na linha 120 da tela de baixo.
        const char* const PauseTexts[OptionsPanel::PauseItems] = { "CONTINUE", "QUIT" };
        const int PauseY = 100, PauseRowStep = 24, GlyphStep = 8;
        const u32 VolumeOff = 0xFFFFFF48;    //os "I" acima do volume: translúcidos
        const u32 Unlit = 0x8C8C8CFF;        //os textos do SH2 fora do cursor (x 140/255)

        int PageY(int item, int items)
        {
            return item == items - 1 ? ExitY : MainTop + item * PageRowStep;
        }
    }

    bool OptionsInput::Move(int pressed, int& item, int items)
    {
        if ((pressed & (MenuPad::Up | MenuPad::Down)) == 0)
            return false;
        item = (item + ((pressed & MenuPad::Down) ? 1 : -1) + items) % items;
        return true;
    }

    int OptionsInput::Step(int pressed)
    {
        return (pressed & MenuPad::Right) ? 1 : (pressed & MenuPad::Left) ? -1 : 0;
    }

    void VolumePage::Enter(Game& game)
    {
        item = 0;
        for (int i = 0; i < Game::VolumeChannels; i++)
            steps[i] = game.VolumeStep(Game::VolumeLabel(i));
    }

    bool VolumePage::Select(Game& game, int pressed, bool& cursor)
    {
        cursor = OptionsInput::Move(pressed, item, Items);
        if (cursor)
            return false;
        int step = OptionsInput::Step(pressed);
        if (step != 0 && item < Game::VolumeChannels)
        {
            int v = steps[item] + step;
            steps[item] = v < 0 ? 0 : v > vraudio::RaceSound::VolumeSteps ? vraudio::RaceSound::VolumeSteps : v;
            game.SetVolumes(steps);     //antes do som do cursor, que já sai no volume novo
            cursor = true;
            return false;
        }
        if ((pressed & OptionsInput::Back) || ((pressed & OptionsInput::Choose) && item == ExitItem))
        {
            for (int i = 0; i < Game::VolumeChannels; i++)
                game.save.SetAudioSetting(Game::VolumeLabel(i), steps[i] * 10);
            game.save.Flush();
            return true;
        }
        return false;
    }

    bool VideoPage::Select(Game& game, int pressed, bool& cursor)
    {
        SaveSystem& s = game.save;
        cursor = OptionsInput::Move(pressed, item, Items);
        if (cursor)
            return false;
        int step = OptionsInput::Step(pressed);
        if (step != 0)
        {
            switch (item)
            {
                case CarLodItem: VideoSettings::SetCarLod(s, !VideoSettings::CarLod(s)); break;
                case SmoothSkyItem: VideoSettings::SetSmoothSky(s, !VideoSettings::SmoothSky(s)); break;
                case DepthOfViewItem: VideoSettings::StepDepthOfView(s, step); break;
                case DepthLevelItem: VideoSettings::StepDepthLevel(s, step); break;
                default: return false;
            }
            cursor = true;
            return false;
        }
        if (pressed & OptionsInput::Back)
        {
            s.Flush();
            return true;
        }
        if (pressed & OptionsInput::Choose)
        {
            switch (item)
            {
                case CarLodItem: VideoSettings::SetCarLod(s, !VideoSettings::CarLod(s)); break;
                case SmoothSkyItem: VideoSettings::SetSmoothSky(s, !VideoSettings::SmoothSky(s)); break;
                case DefaultItem: VideoSettings::ResetStereo(s); break;
                case ExitItem: s.Flush(); return true;
                default: return false;
            }
            cursor = true;
        }
        return false;
    }

    bool ControlPage::Capture(Game& game, u32 down)
    {
        if (!capturing || down == 0)
            return false;
        if (!(down & (KEY_START | KEY_SELECT)))
        {
            RaceBindings::Button b = RaceBindings::Pressed(down);
            if (b == RaceBindings::None)
                return false;
            RaceBindings::Set(game.save, item, b);
        }
        capturing = false;
        return true;
    }

    bool ControlPage::Select(Game& game, int pressed, bool& cursor)
    {
        cursor = false;
        if (capturing)
            return false;
        cursor = OptionsInput::Move(pressed, item, Items);
        if (cursor)
            return false;
        if ((pressed & OptionsInput::Back) || ((pressed & OptionsInput::Choose) && item == ExitItem))
        {
            game.save.Flush();
            return true;
        }
        if (pressed & OptionsInput::Choose)
        {
            if (item == DefaultItem)
                RaceBindings::ResetDefaults(game.save);
            else
                capturing = true;
            cursor = true;
        }
        return false;
    }

    void OptionsPanel::Quad(int u, int v, int width, int height, int x, int y, u32 color)
    {
        batch->Image(*tex, u, v, width, height, x, y + margin, color);
    }

    void OptionsPanel::Piece(const char* key, int x, int y)
    {
        const std::vector<int>& r = l->Get(key);
        if (r.size() >= 4)
            Quad(r[0], r[1], r[2], r[3], x, y);
    }

    //Um rótulo montado, com a borda direita em right.
    void OptionsPanel::Word(const char* key, int right, int y)
    {
        const std::vector<int>& r = l->Get(key);
        if (r.size() >= 4)
            Quad(r[0], r[1], r[2], r[3], right - r[2], y);
    }

    //Um rótulo da ROM (o pedaço dele na imagem dos rótulos, ou o destaque), com a borda direita em right.
    void OptionsPanel::RomLabel(int rom, bool on, int right, int y)
    {
        const std::vector<int>& labels = l->Get("labels");
        const std::vector<int>& spots = l->Get("labelSpots");
        const std::vector<int>& labelOn = l->Get("labelOn");
        if (labels.size() < 6 || (int)spots.size() < rom * 2 + 2)
            return;
        int width = labels[2];
        if (on && (int)labelOn.size() >= rom * 4 + 4)
            Quad(labelOn[rom * 4], labelOn[rom * 4 + 1], labelOn[rom * 4 + 2], labelOn[rom * 4 + 3], right - width, y);
        else
            Quad(labels[0], labels[1] + spots[rom * 2 + 1] - labels[5], width, LabelHeight, right - width, y);
    }

    void OptionsPanel::Item(const char* key, int index, int x, int y)
    {
        const std::vector<int>& s = l->Get(key);
        if (index >= 0 && index * 4 + 3 < (int)s.size())
            Quad(s[index * 4], s[index * 4 + 1], s[index * 4 + 2], s[index * 4 + 3], x, y);
    }

    void OptionsPanel::Bar(int steps, bool on, int x, int y)
    {
        const std::vector<int>& bar = l->Get(on ? "volumeBarOn" : "volumeBar");
        int step = l->Value("volumeBarStep", 6);
        if (bar.size() < 4)
            return;
        for (int i = 0; i < vraudio::RaceSound::VolumeSteps; i++)
            Quad(bar[0], bar[1], bar[2], bar[3], x + step * i, y, i < steps ? 0xFFFFFFFF : VolumeOff);
    }

    void OptionsPanel::OnOff(bool value, bool on, int x, int y)
    {
        Piece(value ? (on ? "valueOnOn" : "valueOn") : (on ? "valueOffOn" : "valueOff"), x, y);
    }

    //Décimos como "2.0": os dígitos dos tempos dos menus, um a cada numberStep, e o ponto.
    void OptionsPanel::Number(int tenths, bool on, int x, int y)
    {
        const std::vector<int>& digits = l->Get(on ? "numbersOn" : "numbers");
        const std::vector<int>& point = l->Get(on ? "numberPointOn" : "numberPoint");
        int step = l->Value("numberStep", 8);
        if (digits.size() < 40)
            return;
        char whole[12];
        std::snprintf(whole, sizeof whole, "%d", tenths / 10);
        for (const char* c = whole; *c; c++, x += step)
            Quad(digits[(*c - '0') * 4], digits[(*c - '0') * 4 + 1], digits[(*c - '0') * 4 + 2], digits[(*c - '0') * 4 + 3],
                x, y);
        if (point.size() >= 4)
        {
            Quad(point[0], point[1], point[2], point[3], x, y);
            x += point[2] + 2;
        }
        int d = tenths % 10;
        Quad(digits[d * 4], digits[d * 4 + 1], digits[d * 4 + 2], digits[d * 4 + 3], x, y);
    }

    //Texto na fonte do SH2 (maiúsculas, números e símbolos), um caractere a cada 8 pixels, nas cores claras dos valores:
    //aceso no item do cursor, esmaecido nos outros.
    void OptionsPanel::Text(const char* text, bool lit, int x, int y)
    {
        const std::vector<int>& glyphs = l->Get("font");
        int first = l->Value("fontFirst", 32);
        for (const char* c = text; *c; c++, x += GlyphStep)
        {
            int ch = *c >= 'a' && *c <= 'z' ? *c - 32 : *c;
            int k = (ch - first) * 4;
            if (ch != ' ' && k >= 0 && k + 3 < (int)glyphs.size())
                Quad(glyphs[k], glyphs[k + 1], glyphs[k + 2], glyphs[k + 3], x, y, lit ? 0xFFFFFFFF : Unlit);
        }
    }

    //Os 4 lados da moldura tracejada na fase.
    void OptionsPanel::Frame(int phase)
    {
        const std::vector<int>& f = l->Get("frame");
        const std::vector<int>& atlas = l->Get("frameAtlas");
        int p = phase * 8;
        if (f.size() < 16 || (int)atlas.size() < p + 8)
            return;
        for (int k = 0; k < 4; k++)
            Quad(atlas[p + k * 2], atlas[p + k * 2 + 1], f[k * 4 + 2], f[k * 4 + 3], f[k * 4], f[k * 4 + 1]);
    }

    void OptionsPanel::Draw(Game& game, vrrender::SpriteBatch& sprites, int phase, Page page, int cursor, bool lit,
        const int* values, const VolumePage* volume, const ControlPage* control)
    {
        if (!l || !tex)
            return;
        batch = &sprites;
        if (page == Page::Pause)
        {
            DrawPause(cursor);
            return;
        }
        int phases = l->Value("phases", 8);
        Frame(phase % (phases > 0 ? phases : 1));
        Piece("title", l->Get("title").size() >= 6 ? l->Get("title")[4] : 0, l->Get("title").size() >= 6 ? l->Get("title")[5] : 0);
        if (page == Page::Audio && volume)
            DrawAudio(cursor, lit, *volume);
        else if (page == Page::Video)
            DrawVideo(game, cursor, lit);
        else if (page == Page::Control && control)
            DrawControl(game, cursor, lit, *control);
        else if (values)
            DrawMain(cursor, lit, values);
    }

    void OptionsPanel::DrawMain(int cursor, bool lit, const int* values)
    {
        for (int i = 0; i < Items; i++)
        {
            bool on = lit && cursor == i;
            int y = MainTop + i * MainRowStep;
            if (i == ControlItem)
                Piece(on ? "controlSettingsLabelOn" : "controlSettingsLabel", SettingsLeft, y);
            else if (i == AudioItem)
                Piece(on ? "audioSettingsLabelOn" : "audioSettingsLabel", SettingsLeft, y);
            else if (i == VideoItem)
                Piece(on ? "videoSettingsLabelOn" : "videoSettingsLabel", SettingsLeft, y);
            else
                RomLabel(i == ExitItem ? ExitRom : i, on, LabelRight, y);
        }
        const char* const normal[4] = { "levels", "bgms", "ses", "voices" };
        const char* const highlighted[4] = { "levelsOn", "bgmsOn", "sesOn", "voicesOn" };
        const char* const spot[4] = { "levelsSpot", "bgmsSpot", "sesSpot", "voicesSpot" };
        for (int i = 0; i < 4; i++)
        {
            const std::vector<int>& at = l->Get(spot[i]);
            if (at.size() >= 2)
                Item(lit && cursor == i ? highlighted[i] : normal[i], values[i], at[0], MainTop + i * MainRowStep);
        }
    }

    void OptionsPanel::DrawAudio(int cursor, bool lit, const VolumePage& volume)
    {
        const char* const normal[Game::VolumeChannels] = { "masterLabel", "engineLabel", "musicLabel", "sfxLabel" };
        const char* const highlighted[Game::VolumeChannels] = { "masterLabelOn", "engineLabelOn", "musicLabelOn",
            "sfxLabelOn" };
        for (int i = 0; i < VolumePage::Items; i++)
        {
            bool on = lit && cursor == i;
            int y = PageY(i, VolumePage::Items);
            if (i < Game::VolumeChannels)
            {
                Word(on ? highlighted[i] : normal[i], LabelRight, y);
                Bar(volume.steps[i], on, ValueX, y);
            }
            else
                RomLabel(ExitRom, on, LabelRight, y);
        }
    }

    void OptionsPanel::DrawVideo(Game& game, int cursor, bool lit)
    {
        SaveSystem& s = game.save;
        for (int i = 0; i < VideoPage::Items; i++)
        {
            bool on = lit && cursor == i;
            int y = VideoRows[i];
            switch (i)
            {
                case VideoPage::CarLodItem:
                    Word(on ? "carLodLabelOn" : "carLodLabel", VideoLabelRight, y);
                    OnOff(VideoSettings::CarLod(s), on, VideoValueX, y);
                    break;
                case VideoPage::SmoothSkyItem:
                    Word(on ? "smoothSkyLabelOn" : "smoothSkyLabel", VideoLabelRight, y);
                    OnOff(VideoSettings::SmoothSky(s), on, VideoValueX, y);
                    break;
                case VideoPage::DepthOfViewItem:
                    Word(on ? "depthViewLabelOn" : "depthViewLabel", VideoLabelRight, y);
                    Number(VideoSettings::DepthOfViewTenths(s), on, VideoValueX, y);
                    break;
                case VideoPage::DepthLevelItem:
                    Word(on ? "depthLevelLabelOn" : "depthLevelLabel", VideoLabelRight, y);
                    Number(VideoSettings::DepthLevelTenths(s), on, VideoValueX, y);
                    break;
                case VideoPage::DefaultItem:
                    Word(on ? "defaultLabelOn" : "defaultLabel", VideoLabelRight, y);
                    break;
                default:
                    RomLabel(ExitRom, on, VideoLabelRight, y);
                    break;
            }
        }
    }

    //As 5 ações (rótulo e botão; na espera, "PRESS BUTTON" piscando), DEFAULT e EXIT. O botão do cursor fica aceso sem
    //piscar; o rótulo pisca como os da ROM.
    void OptionsPanel::DrawControl(Game& game, int cursor, bool lit, const ControlPage& control)
    {
        const char* const normal[RaceBindings::Count] = { "accelLabel", "brakeLabel", "shiftUpLabel", "shiftDownLabel",
            "viewLabel" };
        const char* const highlighted[RaceBindings::Count] = { "accelLabelOn", "brakeLabelOn", "shiftUpLabelOn",
            "shiftDownLabelOn", "viewLabelOn" };
        for (int i = 0; i < ControlPage::Items; i++)
        {
            bool on = (lit || control.capturing) && cursor == i;
            int y = PageY(i, ControlPage::Items);
            if (i < RaceBindings::Count)
            {
                Word(on ? highlighted[i] : normal[i], LabelRight, y);
                const char* name = RaceBindings::Names[RaceBindings::Get(game.save, i)];
                if (cursor == i && control.capturing)
                    name = lit ? "PRESS BUTTON" : "";
                Text(name, cursor == i, ValueX, y);
            }
            else if (i == ControlPage::DefaultItem)
                Word(on ? "defaultLabelOn" : "defaultLabel", LabelRight, y);
            else
                RomLabel(ExitRom, on, LabelRight, y);
        }
    }

    //CONTINUE e QUIT: o do cursor aceso (sem piscar), o outro esmaecido.
    void OptionsPanel::DrawPause(int cursor)
    {
        for (int i = 0; i < PauseItems; i++)
        {
            const char* text = PauseTexts[i];
            Text(text, cursor == i, 160 - (int)std::strlen(text) * GlyphStep / 2, PauseY + i * PauseRowStep);
        }
    }
}
