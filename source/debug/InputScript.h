//O roteiro de teclas para testes no emulador (Docs/02_Build.md): teclas simuladas no Windows nem sempre chegam à
//janela do emulador (ela pode não ter o foco). Com o arquivo sdmc:/vrport/keys.txt, as teclas dele somam-se às de
//verdade, contadas em quadros desenhados desde o boot. Sem o arquivo, nada muda (no aparelho não existe).
//Formato: uma tecla por linha, "<quadro> <tecla> [quadros segurada, 6 se faltar]"; # comenta. Teclas: A B X Y L R START
//SELECT UP DOWN LEFT RIGHT. Ex.: "600 START", "1000 A 120".
//As cenas leem o controle por estas funções, no lugar do hidScanInput / hidKeysDown / hidKeysHeld.
#pragma once
#include <3ds.h>

namespace vrdebug
{
    void LoadInputScript();
    void ScanInput();
    u32 KeysDown();
    u32 KeysHeld();
}
