//O firmware do DSP para o ndsp (Docs/06_Sound.md). O libctru o lê de sdmc:/3ds/dspfirm.cdc, o mesmo arquivo para
//todo homebrew; ele é da Nintendo e não pode vir com o jogo. Se o arquivo não existe, o port o extrai do próprio
//console na primeira execução e o grava lá (os outros homebrew também passam a ter som), como o DSP1 (zoogie/DSP1,
//licença MIT; código reescrito aqui): o .code do Menu HOME (por região), descomprimido, com o componente achado pela
//marca "DSP1". Os hashes SHA-256 das seções escolhem o candidato certo; sem nenhum que confira, grava o primeiro de
//cabeçalho coerente, como o DSP1.
#pragma once

namespace vraudio
{
    enum class DspFirmwareStatus
    {
        Present,      //o arquivo já existia
        Extracted,    //extraído agora do Menu HOME (e gravado no SD, se deu)
        Failed,       //sem o arquivo e sem como extrair: o jogo roda mudo
    };

    DspFirmwareStatus EnsureDspFirmware();
    //Detalhe da última tentativa (para o console de estatísticas), em português sem acento.
    const char* DspFirmwareMessage();
}
