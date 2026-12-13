//Traduzido da reimplementação anterior em C#; mantido à mão.
#include "sim.h"

namespace vrsim
{

//A instalação ($88FFA2): o cursor no A e os nomes novos em branco.
NameEntry::NameEntry(RecordBook& book, std::vector<uint8_t>& chars)
{
    this->book = &book;
    this->chars = chars;
    book.ClearNames();
}

//O nome sendo digitado (3 letras ASCII, espaço = vazia).
uint8_t NameEntry::Letter(int index)
{
    if (Ranking())
        return book->Ranking[book->NewRankingIndex + index];
    return book->BestLaps[book->NewBestLapIndex + index];
}

//Uma passada; pad = C86C.
void NameEntry::Pass(int pad)
{
    Sound = 0;
    MusicFade = false;
    if (State == Step::Input)
        InputPass(pad);
    else if (State == Step::Finishing)
        FinishingPass();
}

//Os estados 0 e 1 ($89017A + $890244, ou $89035C + $8903C4).
void NameEntry::InputPass(int pad)
{
    //$890796: o pisca da letra atual
    if (BlinkCounter-- == 0)
    {
        Visible ^= 1;
        BlinkCounter = 0;
    }
    if (FadeMode == 1)
    {
        if (--FadeLeft == 0)
            FadeMode = 0;
        return;
    }
    if ((pad & ButtonB) != 0)
    {
        Erase();
        return;
    }
    if ((pad & (ButtonA | ButtonC | Start)) == 0)
    {
        Cursor(pad);
        return;
    }
    Visible = 1;
    BlinkCounter = 0;
    Sound = SoundDecide;
    if ((pad & Start) != 0 || CursorChar == End)
    {
        Finish();
        return;
    }
    if (CursorChar == Backspace)
    {
        Erase();
        return;
    }
    Write(LetterCount, (uint8_t)CursorChar);
    if (++LetterCount >= Letters)
        Finish();
}

//$8902E0: apaga a letra anterior (com nenhuma gravada, nada).
void NameEntry::Erase()
{
    if (LetterCount == 0)
        return;
    Write(LetterCount, Space);
    LetterCount--;
    Write(LetterCount, Space);
}

//A letra vai para o recorde do ranking e, se também foi a melhor volta, para o dela.
void NameEntry::Write(int index, uint8_t c)
{
    if (index >= Letters)
        return;
    if (Ranking())
        book->Ranking[book->NewRankingIndex + index] = c;
    if ((book->NewRecordFlags & 2) != 0)
        book->BestLaps[book->NewBestLapIndex + index] = c;
}

void NameEntry::Finish()
{
    State = Step::Finishing;
}

//$89084C: a repetição de quem segura e o cursor.
void NameEntry::Cursor(int pad)
{
    int held = pad >> 8 & 0xFF;
    if (held == PreviousHeld)
    {
        if (++RepeatCounter >= RepeatStart)
        {
            RepeatCounter = RepeatAgain;
            pad = held;
        }
    }
    else
        RepeatCounter = 0;
    PreviousHeld = (uint8_t)held;

    if ((pad & Left) != 0)
    {
        Moved();
        if (CursorIndex == 0)
            CursorIndex = LastIndex;
        else if (--CursorIndex == FirstSymbol - 1)
            CursorIndex = LastLetter;
    }
    else if ((pad & Right) != 0)
    {
        Moved();
        if (CursorIndex >= LastIndex)
            CursorIndex = 0;
        else if (++CursorIndex == LastLetter + 1)
            CursorIndex = FirstSymbol;
    }
    else if ((pad & Up) != 0)
    {
        if (Lowercase != 0)
        {
            Moved();
            Lowercase = 0;
        }
    }
    else if ((pad & Down) != 0)
    {
        if (Lowercase == 0)
        {
            Moved();
            Lowercase = 1;
        }
    }
    int index = CursorIndex;
    if (index <= LastLetter && Lowercase != 0)
        index += LowerOffset;
    CursorChar = chars[index];
}

void NameEntry::Moved()
{
    Visible = 1;
    BlinkCounter = 0;
    Sound = SoundCursor;
}

//O estado 2 ($8904A2): pisca, espera, fade de saída.
void NameEntry::FinishingPass()
{
    if (BlinksLeft < 0)
    {
        Visible = 1;
        BlinkCounter = 1;
        if (WaitAfterBlink-- == 0)
        {
            FadeMode = 2;
            FadeLeft = FadePasses;
            MusicFade = true;
            WaitAfterBlink = 0xBB8;
        }
    }
    if (FadeMode == 2)
    {
        if (--FadeLeft == 0)
        {
            FadeMode = 0;
            State = Step::Done;
        }
        return;
    }
    if (BlinkCounter-- == 0)
    {
        Visible ^= 1;
        BlinkCounter = 1;
        if (Visible != 0)
            BlinksLeft--;
    }
}

} //namespace vrsim
