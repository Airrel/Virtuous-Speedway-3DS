//Ferramenta de conferência (Docs/06_Sound.md): grava a mixagem final do DSP (ndspSetCapture) em
//sdmc:/vrport/capture.wav, para conferir o som no emulador sem ouvir. Não fica ligada no jogo: para usar, chame
//SoundCaptureStart depois do vraudio::Init e SoundCapturePoll depois de cada RaceSound::Update (o WAV é gravado quando
//o buffer enche).
#pragma once

namespace vrdebug
{
    void SoundCaptureStart(float seconds);
    void SoundCapturePoll();
}
