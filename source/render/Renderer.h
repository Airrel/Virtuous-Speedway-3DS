//Render com o citro3d (Docs/04_Render.md): os alvos das duas telas (a de cima com os dois olhos do 3D), os shaders
//de paleta e do céu, e o desenho dos modelos convertidos (.vrm).
//
//Convenções (o espaço dos .vrm, Docs/03_Data.md): mundo canhoto, x à direita, y para cima, z para a frente; a câmera
//olha para +z. As matrizes do citro3d são por linhas (C3D_Mtx), v' = M v.
#pragma once
#include <citro3d.h>
#include "ModelFile.h"

namespace vrrender
{
    class Renderer
    {
    public:
        bool Init();
        void Exit();

        //Um quadro: começa (espera o quadro anterior) e lê o controle do 3D. Depois, para cada olho (Eyes(): 1 com o
        //3D desligado, 2 com ele ligado), BeginEye limpa a imagem daquele olho e o desenho da cena se repete.
        void BeginFrame();
        int Eyes() const { return iod > 0.0f ? 2 : 1; }
        void BeginEye(int eye);
        //A janela do 3D na tela de cima (FF60C8/FF60CA; as faixas pretas da demo): linhas first..end-1 de 240.
        //Fora dela, preto; o 3D é recortado (scissor). first >= end: sem 3D (ViewHidden). Vale do próximo BeginEye
        //em diante.
        void SetViewWindow(int first, int end) { viewFirst = first; viewEnd = end; }
        bool ViewHidden() const { return viewFirst >= viewEnd; }

        //A tela de baixo: limpa de preto e passa a desenhar nela (o 2D). Só nos quadros em que ela não está com o
        //console do libctru.
        void BeginBottom();
        //Limpa só a profundidade do olho atual, depois do que já foi desenhado nele (o cockpit é desenhado por cima
        //da pista, sem disputar profundidade com ela).
        void ClearDepth();
        //Fecha o quadro. Antes chama o overlay (FpsCounter) todo quadro; com a tela de baixo desenhada neste quadro
        //(BeginBottom), ele desenha por cima de tudo nela.
        void EndFrame();
        void SetBottomOverlay(void (*draw)(void*, bool bottomDrawn), void* context) { overlay = draw; overlayContext = context; }

        //O 3D da câmera (depthOfView e depthLevel de cada câmera), como a câmera estéreo do SDK: o plano da tela fica
        //a depthLevel unidades e a paralaxe no infinito é fixa, proporcional ao controle do 3D x depthOfView (o
        //fator). A separação dos olhos é então controle x depthOfView x depthLevel x a escala abaixo.
        void SetStereo(float depthOfView, float depthLevel);
        //Separação por unidade de depthOfView e de depthLevel, medida na reimplementação anterior em C# rodando no
        //3DS (ver SetStereo).
        static constexpr float MeasuredStereoScale = 0.425f;
        float StereoSeparation(float depthOfView, float depthLevel) const
        {
            return slider * depthOfView * depthLevel * MeasuredStereoScale;
        }

        //A câmera do quadro: a vista (mundo -> câmera) e a projeção em perspectiva (campo de visão vertical em
        //radianos).
        void SetCamera(const C3D_Mtx& view, float fovY, float nearZ, float farZ);
        //Uma câmera ortográfica (a do mapa, na tela de baixo): mostra halfWidth x halfHeight unidades para cada lado do
        //centro, sem 3D. O corte de perto é o próprio near (só a perspectiva usa o near efetivo menor de SetCamera).
        void SetOrthoCamera(const C3D_Mtx& view, float halfWidth, float halfHeight, float nearZ, float farZ);
        //Uma câmera em perspectiva fora do centro (a dos menus, que divide o frustum entre as duas telas): os lados do
        //frustum em tangentes (x / z e y / z no plano z = 1; y para cima), com o 3D do SetStereo.
        void SetOffCenterCamera(const C3D_Mtx& view, float left, float right, float bottom, float top, float nearZ,
            float farZ);
        //A direção da luz no espaço da vista, para onde ela vai. A da corrida, (0, -1, 0), é a padrão.
        void SetLight(float x, float y, float z) { light = FVec4_New(x, y, z, 0.0f); }
        //Depois de desenhar com outro programa (o SpriteBatch) entre dois DrawModel: o próximo religa o da paleta.
        void ForgetProgram() { boundProgram = 0; }

        //O deslocamento horizontal, em pixels, de um plano a `distance` unidades de uma câmera com o 3D depthOfView /
        //depthLevel e meia largura tanHalfX (tangente), no olho atual; 0 com o 3D desligado. Para o HUD da tela de
        //cima e para o fundo dos menus, que são planos 2D postos a uma distância fixa da câmera.
        float PlaneShift(float distance, float tanHalfX, float depthOfView, float depthLevel) const;

        //O céu: quad na tela inteira, sem profundidade, desenhado antes de tudo. u0 = o u da borda
        //esquerda da tela (pixels / 1024 do plano), com a rolagem já somada. No 3D, o céu fica no infinito: cada olho o
        //vê deslocado como um ponto muito longe.
        void DrawSky(C3D_Tex& sky, float u0);

        //Um modelo com a paleta dele. Passada opaca: as submalhas opaca e sem luz; passada transparente
        //(depois de todos os opacos): a transparente, com blend e sem escrever profundidade. depthBias = o viés de
        //profundidade dos carros em unidades; 0 = sem viés (pista e cenário). mirrored = a matriz tem escala
        //negativa (efeitos espelhados): troca o lado do culling.
        void DrawModel(const vrassets::Model& model, C3D_Tex& palette, const C3D_Mtx& modelMatrix, bool transparentPass,
            float depthBias = 0.0f, bool mirrored = false);

        //A origem do viés por objeto: por padrão a do próprio modelo; com uma raiz, a dela (as peças do carro do
        //jogador, desenhadas em separado, recuam todas pela origem do carro, como um objeto só). nullptr volta ao
        //padrão. A matriz precisa existir até o último DrawModel que a usa.
        void SetBiasRoot(const C3D_Mtx* rootMatrix) { biasRoot = rootMatrix; }

        //Contagem do quadro (para a tela de baixo): culled = grupos fora da vista, não desenhados.
        int drawCalls = 0, triangles = 0, culled = 0;

    private:
        C3D_RenderTarget* top = nullptr;
        C3D_RenderTarget* topRight = nullptr;
        float slider = 0.0f, iod = 0.0f, screen = 2.0f;
        int eye = 0;                    //0 esquerdo, 1 direito
        int viewFirst = 0, viewEnd = 240;
        C3D_RenderTarget* bottom = nullptr;
        float fovY = 1.0f;
        DVLB_s* paletteDvlb = nullptr;
        DVLB_s* skyDvlb = nullptr;
        shaderProgram_s paletteProgram, skyProgram;
        int locProjection = -1, locModelView = -1, locMaterial = -1, locBias = -1, locLight = -1, locBiasOrigin = -1;
        const C3D_Mtx* biasRoot = nullptr;
        C3D_FVec light = FVec4_New(0.0f, -1.0f, 0.0f, 0.0f);
        float nearPlane = 1.0f, clipNear = 0.5f, farPlane = 255.0f; //near da câmera (viés); o do corte (SetCamera)
        int locSkyProjection = -1, locSkyScroll = -1;
        C3D_Mtx projection, view, skyProjection;
        float* skyVertices = nullptr;   //memória linear: 4 x (x, y, z, u, v)
        int boundProgram = 0;           //1 paleta, 2 céu: evita religar o mesmo programa
        bool bottomDrawn = false;       //BeginBottom neste quadro
        void (*overlay)(void*, bool) = nullptr;
        void* overlayContext = nullptr;
    };

    //Rotação por ângulos de Euler em graus: gira z, depois x, depois y (M = Ry Rx Rz).
    void EulerRotation(C3D_Mtx& out, float xDeg, float yDeg, float zDeg);

    //A vista de uma câmera posta em `position` com a rotação `rotation` (só rotação): M = R^T (v - position).
    void ViewMatrix(C3D_Mtx& out, const C3D_Mtx& rotation, const C3D_FVec& position);

    //Ângulo do SH2 ($2000 = volta) interpolado pelo caminho curto, em graus.
    inline float AngleLerp(int16_t previous, int16_t current, float t)
    {
        int delta = ((current - previous + 0x1000) & 0x1FFF) - 0x1000;
        return (previous + delta * t) * (360.0f / 0x2000);
    }

    inline float LinearLerp(float previous, float current, float t) { return previous + (current - previous) * t; }
}
