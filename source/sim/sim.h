//A simulação do Virtua Racing portada do 68000 (traduzida da reimplementação anterior em C#; mantida à mão):
//ver Docs/01_Plan.md.
#pragma once
#include "cs.h"

namespace vrsim
{

struct SceneRecord;
struct CameraDirector;
struct Car;
struct CarContact;
struct CarDrift;
struct CarEffects;
struct CrashRecovery;
struct DemoDirector;
struct DemoOverlay;
struct Fx;
struct Gearbox;
struct GroundFollow;
struct HudList;
struct ReplayTape;
struct InstantReplay;
struct NameEntry;
struct OpponentDriver;
struct PhysicsTables;
struct CarTable;
struct PitStop;
struct PlayerSpeed;
struct PlayerSteering;
struct RaceRanking;
struct RaceResult;
struct RaceRules;
struct RaceState;
struct InputState;
struct SteeringState;
struct PlayerState;
struct CollisionScratch;
struct PipelineState;
struct CameraState;
struct ScreenState;
struct SoundState;
struct ClockState;
struct RulesState;
struct LapState;
struct HudState;
struct PitState;
struct EffectsState;
struct SceneryState;
struct TimeAttackState;
struct DemoState;
struct OverlayState;
struct ReplayState;
struct RankingRow;
struct CarParameters;
struct RaceTick;
struct RecordBook;
struct ResultSheet;
struct SceneryAnimation;
struct SceneryRecord;
struct SoundMailbox;
struct TimeAttackRules;
struct TrackCollision;
struct Trig;

struct SceneRecord
{
    bool Cockpit{}; //C04C != 0 no tick: o carro é desenhado preso à câmera
    bool Hidden{}; //vista 3 sobre polígono com fE5 bit 3: carro e câmera com flag 0
    bool NoShadow{}; //f8C != 0 (batida forte): o registro extra (sombra) com flag 0
    int16_t Model{}; //f8A: 0 corpo, 1 variante +$38, 2+ variante +$3C (cockpit: +$40)
    int16_t CameraX{}; //+$02: deslocamento para o lado (só a demo, C086; 0 na corrida)
    int16_t CameraY{}, CameraZ{}; //+$04, +$06: deslocamento da câmera (para cima, para trás)
    int16_t CameraAX{}, CameraAY{}, CameraAZ{}; //+$08..+$0C: ângulos da câmera (matriz de vista)
    int16_t CarY{}; //+$18: altura do carro (CrashJump x 16 + C0E4 + f32)
    int16_t CarAX{}, CarAY{}, CarAZ{}; //+$1C..+$20: ângulos do carro
    int16_t WheelAX{}, WheelAY{}; //peças: giro (fBC >> 3) e esterço (f90 >> 3)
    int16_t SteeringWheelAZ{}; //+$70: giro do volante do cockpit
    //Replay ($3160): flag 2 do registro CAMERA, a câmera parada no mundo (unidades do 68000: x e z / 16,
    //y / 256), com CameraAX..AZ = os ângulos dela; Focus = FF60CC (distância da projeção, $100 = normal).
    bool Fixed{};
    int16_t FixedX{}, FixedY{}, FixedZ{};
    int16_t Focus = 0x100;
    void CopyFrom(SceneRecord& o);
};

struct CameraDirector
{
    //$009040: rolagem horizontal do plano de fundo (o céu) = rumo de desenho >> 6, em pixels; no
    //cockpit (C04C) desconta f46. 1024 pixels = uma volta ($10000), a largura do plano. (Na pista
    //espelhada, FDA8 bit 7, o sinal inverte: não portado.)
    static void ScrollSky(Car& e, RaceState& race);
    //Handler de cada transição (tabela $B864, antiga x 4 + nova): 0 = $B8A4 (para o cockpit),
    //1 = $B964 (para as vistas 1 e 2), 2 = $B97A (para a vista 3). As da diagonal nunca acontecem.
    static inline const std::vector<uint8_t> TransitionHandler = {
        0, 1, 1, 2,
        0, 0, 1, 2,
        0, 1, 0, 2,
        0, 1, 1, 0 };
    static constexpr int TransitionFrames = 20; //$B858: C303 = $14
    static constexpr int FramesPerTransition = 21; //longs por transição na tabela (quadros 0..20)
    //Câmera na largada: vista 1 ($CCA4: C048 = 1, C302 = 4), o deslocamento da tabela do carro
    //($C8B2, igual ao quadro de chegada da vista 1) e os ângulos somados de $C8BA (C0C8 = $C0,
    //C0CA = C0CC = 0; $C5C6 regrava C0C8 = $C0 no fim da apresentação).
    static void InitCamera(RaceState& race, PhysicsTables& t);
    //$B77C (com A2 = $FF6114, o jogador 1).
    static void SelectView(RaceState& race, PhysicsTables& t);
    //$B802: um botão, vai e volta entre as vistas 0 e 3.
    static void CycleViews(RaceState& race, PhysicsTables& t);
    //$B844
    static void StartTransition(RaceState& race, PhysicsTables& t, int oldView, int newView);
    //As vistas da corrida no replay (fuga do original): o $B77C sem o C0A2 da NAME ENTRY;
    //cycle (o X) anda como o botão de um controle de 3 botões.
    static void ReplayViewStep(RaceState& race, PhysicsTables& t, bool cycle);
    //A entrada nas vistas da corrida no replay: já chegada na vista C048 (o quadro de chegada de uma
    //transição para ela, o cockpit montado na 0 e a vista alta na 3).
    static void EnterReplayView(RaceState& race, PhysicsTables& t);
    //A saída: a vista 1 sem transição, cockpit nem vista alta (o near da câmera e o carro de fora das outras câmeras).
    static void LeaveReplayView(RaceState& race);
    //Os handlers $B8A4, $B964 e $B97A.
    static void TransitionStep(RaceState& race, PhysicsTables& t);
    static void ReadCameraFrame(RaceState& race, PhysicsTables& t, int transition, int frame);
    //$2984 (fim do tick): os registros CAMERA e PLAYER_CAR. Com C04C = 0 ($2996), a câmera segue o
    //rumo de andar (f3C + f96) e não acompanha o pulo da batida (CrashJump); com C04C != 0 ($2ADE,
    //cockpit), segue também f46 e o volante é suavizado.
    static void WriteCameraRecords(Car& e, RaceState& race);
    //$2996: os registros com o carro de fora (a câmera segue o rumo de andar e não o pulo da batida).
    //Também o começo da câmera da demo ($3126).
    static void WriteOutsideRecords(Car& e, RaceState& race);
    //$30C6 (último passo das variantes do fim, $5DE0 e $5E38, depois do $2984 e do cenário): com a
    //corrida terminada (C30E bit 5), a câmera gira em volta do carro e se aproxima. O rumo do registro
    //CAMERA perde C0B0, que cresce $40 por tick enquanto o resultado fica acima de $F000 (com sinal);
    //senão o rumo fica em $F000 e o giro para. A distância cai 16 por tick até $280 ($350 com
    //C8C8 != 0). Conferido com o trace do BizHawk (C056, C0B0).
    static void EndOrbit(RaceState& race);
    //O que os dois ramos de $2984 escrevem igual. Devolve a arfagem do carro (f3A >> 3).
    static int16_t WriteCommonRecords(Car& e, RaceState& race);
};

struct Car
{
    //Movimento
    int16_t Flags{}; //+$02 bits $1000/$2000: pedido de rodada na grama ($7CF0 -> $A350);
    //  $4000: tempo extra pedido ($7F50 -> $81D8); $0200: ver $81D8
    int16_t Speed{}; //+$04 velocidade (índice da tabela; = display * $48 / 256)
    int16_t DisplaySpeed{}; //+$06 velocidade integrada pela força
    int16_t TargetSpeed{}; //+$08 oponentes: velocidade alvo ($A470): base + perfil x fator da linha
    int16_t MaxSpeed{}; //+$0A limite de DisplaySpeed (tabela $88A218)
    int16_t SpeedDelta{}; //+$0C variação de DisplaySpeed neste tick ("slope")
    int16_t Throttle{}; //+$0E acelerador: -51..255, +-48 por tick (botão B)
    int16_t Brake{}; //+$10 freio: 0..255, +-48 por tick (botão A)
    int16_t DragTicks{}; //+$14 ticks de arrasto extra ($738) depois de batida/rodada
    int16_t EffectiveSpeed{}; //+$16 velocidade da tabela de atrito, com multiplicadores
    //Posição na pista
    uint8_t RacingLine{}; //+$18 oponentes: a linha de corrida (0..3)
    bool OnPitLine{}; //+$18 jogador: ponteiro da linha de corrida, a principal (+$B2) ou
    //  a do box ($C70C), escolhido a cada tick em $5970
    uint8_t UnusedSegmentHigh{}; //+$1C byte alto do trecho (nunca escrito no jogo: 0)
    uint8_t Segment{}; //+$1D trecho da pista (byte +$1B do polígono sob o centro)
    int16_t TrackHeading{}; //+$1E direção da pista (byte +$1A do polígono x 256), "snap"
    int16_t SegmentCenterX{}; //+$20 centro do trecho ($C700), para o desvio lateral
    int16_t SegmentCenterZ{}; //+$22
    uint8_t UnusedLineHigh{}; //+$24 byte alto do índice da linha (nunca escrito: 0)
    uint8_t Line{}; //+$25 índice na linha de corrida ($C704 do trecho)
    uint8_t UnusedPreviousLineHigh{}; //+$26 byte alto do índice anterior (nunca escrito: 0)
    uint8_t PreviousLine{}; //+$27
    //Voltas ($7F50)
    int16_t LapProgress{}; //+$28 maior índice da linha nesta volta
    int16_t Position{}; //+$2A colocação (1..16, $9CCE); 1 na largada ($CD04)
    int16_t Laps{}; //+$2C voltas fechadas (-1 na largada, atrás da linha; o byte baixo
    //  +$2D é o que se compara com o total de voltas)
    int16_t LineCrossings{}; //+$2E passagens pela linha (para a frente +1, para trás -1)
    int16_t X{}; //+$30 posição X (1 célula da grade = 1024)
    int16_t Height{}; //+$32 altura do chão no centro, suavizada (1/256 de mundo)
    int16_t Z{}; //+$34 posição Z ("y_position" na análise)
    int16_t PreviousX{}; //+$36 posição/rumo do fim do tick anterior, para a
    int16_t PreviousZ{}; //+$38   busca binária da colisão
    int16_t GroundPitch{}; //+$3A arfagem pelo chão (cantos 2 - 0, $70AA)
    int16_t Heading{}; //+$3C rumo integrado ("heading_mirror")
    int16_t GroundRoll{}; //+$3E rolagem pelo chão (cantos 1 - 0, $70AA)
    int16_t MoveHeading{}; //+$40 rumo usado para andar (= Heading + DriftHeading)
    int16_t PreviousHeading{}; //+$42
    int16_t CrashDrawPitch{}; //+$44 arfagem extra de desenho (batida: CrashPitch); zerado no início do tick
    int16_t BodyYaw{}; //+$46 somado ao rumo para escolher os cantos ("scale" na análise)
    int16_t PreviousBodyYaw{}; //+$48
    int16_t DrawRoll{}; //+$4A rolagem de desenho pela direção ($70AA)
    int16_t Lean{}; //+$4C deriva pela direção x velocidade ($70AA); move o drift lateral ($9802)
    int16_t ReturnStepX{}; //+$4E volta à pista: passo por tick até o centro do trecho
    int16_t ReturnStepZ{}; //+$50
    int16_t ReturnStepHeading{}; //+$52   e até a direção da pista
    int16_t SpinRequestFlags{}; //+$54 oponentes (word; bits 0 e 3: pedido de rodada)
    //Colisão com a pista (track_boundary_collision_detection, $789C)
    uint8_t CollisionFlags{}; //+$55 OU dos 4 cantos; bit 0 = parede ou fora da pista
    std::vector<uint8_t> CornerSurfaces = std::vector<uint8_t>(4); //+$56..+$59 classificação da superfície por canto
    int16_t GroundHeight1{}; //+$5A altura do chão no canto 1 (a análise chama de rastro)
    int16_t GroundHeight2{}; //+$5C altura do chão no canto 2
    int16_t GroundHeight3{}; //+$5E altura do chão no canto 3
    //Batidas e rodadas
    int16_t RicochetTicks{}; //+$62 ticks de ricochete na parede (drift_init_057 arma 4; "mode")
    int16_t RicochetHeading{}; //+$64 rumo em que o ricochete empurra o carro
    int16_t RicochetSpin{}; //+$66 giro do rumo durante o ricochete
    int16_t RicochetSide{}; //+$68 -1/+1: lado da pista (sinal de LateralOffset) na batida
    int16_t SpinTicks{}; //+$6A ticks de rodada na grama (a análise: "colisão")
    int16_t SpinIndex{}; //+$6C índice na tabela de rumo da rodada
    int16_t SpinHeading{}; //+$6E
    int16_t LateralOffset{}; //+$72 desvio lateral do centro do trecho ($764E)
    //Motor e direção
    int16_t GearSpeed{}; //+$74 velocidade na escala da marcha (0..17000)
    int16_t TurnFactor{}; //+$76 escala da curva ("camera_dist" na análise)
    int16_t Grip{}; //+$78 8.8 ($100 = 1.0)
    int16_t Gear{}; //+$7A 0..6
    int16_t SmoothedGearSpeed{}; //+$7E GearSpeed com variação limitada a +-1024 por tick
    //Temporizadores dos efeitos (CarEffects.cpp): descontam 1 por tick ($8548)
    int16_t SkidTimer{}; //+$80 freada/derrapagem: fumaça e chiado
    int16_t WheelspinTimer{}; //+$82 patinada em 1ª: fumaça e chiado $B4 ($93F0)
    int16_t DownshiftTimer{}; //+$84 redução: escapamento (10..1)
    int16_t SparksTimer{}; //+$86 faíscas do quique ($A434: 15)
    int16_t ContactCorners{}; //+$88 (byte baixo +$89): cantos encostados no outro carro ($AE0A), bit por canto
    int16_t LimitColumn{}; //+$8A coluna da tabela de limite de velocidade; sobe a cada batida no turbo
    int16_t CrashTicks{}; //+$8C ticks da batida forte (a análise: "lateral")
    int16_t Steering{}; //+$8E direção suavizada, 8.8
    int16_t SteerAngle{}; //+$90 ângulo das rodas da frente ("drift rate" na análise)
    int16_t GuidedTicks{}; //+$92 ticks em que a linha de corrida conduz o carro ("slide")
    int16_t Drift{}; //+$94
    int16_t DriftHeading{}; //+$96 somado ao rumo para andar ("extra heading")
    int16_t GrassLeftTimer{}; //+$98 grama no canto 2
    int16_t GrassRightTimer{}; //+$9A grama no canto 3
    int16_t CrashJump{}, CrashPitch{}, CrashYaw{}, CrashRoll{}; //+$9C..+$A2 deslocamentos de desenho da batida ($939EEC)
    //Corrida
    int16_t CarAhead{}; //+$A4 índice (0..15) do carro logo à frente na pista ($9CCE)
    int16_t CarBehind{}; //+$A6 índice do carro logo atrás
    int16_t DraftTicks{}; //+$A8 vácuo: 12 colado no carro da frente ($9E6E), desconta 1 por tick
    int16_t SteeringActivity{}; //+$AA 0..200: soma das mudanças da direção ("drift accumulator")
    int16_t PitStopsLeft{}; //+$AC pit stops que ainda pode fazer (3 na largada, $CD16)
    int16_t PitSlot{}; //+$AE índice do carro no estado do box (RaceState.Pit.Slots)
    int16_t PitTicks{}; //+$B0 contagem do box: progresso dos mecânicos na largada e
    //  duração do pit stop (120 ticks)
    int16_t BaseSpeed{}; //+$B6 oponentes: cópia da velocidade-base ($A80A)
    int16_t WheelRotation{}; //+$BC giro das rodas da frente (desenho)
    int16_t FastBounce{}; //+$BE 1 se o último quique ($A434) foi a $C8 ou mais
    int16_t DrawDetail{}; //+$C0 detalhe do desenho ($86FE): byte baixo 0 escondido, 1 perto,
    //  2 médio, 3 longe; bit 15 = medir as alturas do chão ($7AB6)
    int16_t SpeedProfile{}; //+$C2 oponentes: coluna do perfil de velocidade (0, 16, 32, 48)
    int16_t RearWheelRotation{}; //+$C4 giro das rodas de trás (desenho)
    int16_t FrontGroundHeight{}, SideGroundHeight{}; //+$C6/+$C8 alturas do chão na frente e do lado ($7AB6)
    //Ponteiros para o polígono de superfície onde estava cada ponto (offset nos dados de
    //colisão; -1 = nunca achado). Ficam com o último valor quando o ponto sai da pista.
    int CenterPolygon = -1; //+$CE
    std::vector<int> CornerPolygons = { -1, -1, -1, -1 }; //+$D2, +$D6, +$DA, +$DE
    int16_t LongitudinalOffset{}; //+$E2 avanço sobre o centro do trecho ($764E)
    uint8_t AlternateTable{}; //+$E4 bit 0 de SurfaceFlags
    uint8_t SurfaceFlags{}; //+$E5 byte +$19 do polígono sob o centro (bits 1-2: box)
    int16_t DirtLeftTimer{}; //+$E6 terra no canto 2
    int16_t DirtRightTimer{}; //+$E8 terra no canto 3
    //Words +$1C e +$24: o jogo lê o par de bytes como índice.
    int16_t SegmentW() const { return (int16_t)(UnusedSegmentHigh << 8 | Segment); }
    int16_t LineW() const { return (int16_t)(UnusedLineHigh << 8 | Line); }
    int16_t PreviousLineW() const { return (int16_t)(UnusedPreviousLineHigh << 8 | PreviousLine); }
    Car Copy();
};

struct CarContact
{
    //$009E6E: o vácuo. Colado no carro da frente (+$A4: desvio lateral até $30 e |dx| + |dz| até $70),
    //+$A8 = 12; senão desconta 1 por tick. Com +$A8 > 4 o atrito cai para 11/16 ($9312).
    static void Slipstream(Car& e, RaceState& race);
    //ai_opponent_select ($00A434), que é do jogador: acima de $59 sobre o polígono do tipo 4 (a zebra),
    //o som $B7 (BOUNDING), no máximo a cada 15 ticks (+$86). Não no Stock Car (C8C8 = 1). É a única
    //rotina que liga as faíscas (+$86 só é gravado aqui; conferido na ROM).
    static void CurbBounce(Car& e, RaceState& race);
    //$00ACD4: a batida do jogador com os vizinhos na pista (o da frente, +$A4, e o de trás, +$A6; os
    //oponentes não batem entre si). Não roda durante a rodada, a volta à pista nem a batida forte.
    //No contato, o som $B8. Com velocidades parecidas (diferença de f04 até C8CE), só o jogador é
    //empurrado ($AED8). Senão a soma de f06 se divide: 3/4 para o mais rápido, 3/8 para o outro (até
    //$4DC); se o jogador vem bem mais rápido (acima de C8D0), só o outro roda e o jogador fica com a
    //sua f06; se não, os dois rodam (o lado pelo canto encostado) com o som $B2.
    static void ResolveContacts(Car& e, RaceState& race, TrackCollision& track);
    //$00ADC4: perto o bastante (altura < $200, |dx| e |dz| < $40) e algum canto dentro da caixa.
    static bool Touching(Car& a0, Car& a1, RaceState& race, TrackCollision& track);
    static int HitTest(Car& a0, Car& a1, RaceState& race, TrackCollision& track);
    //$00AED8: o empurrão leve, 24 na diagonal por canto encostado (bits 0..3 de +$88).
    static void ContactPush(Car& e);
};

struct CarDrift
{
    //suspension_steering_damping ($009802): despacho por C8CC (tipo x 4) na tabela em $980C.
    static void ApplyLateralDrift(Car& e, RaceState& race);
    //$009818 (Formula): f94 += 1,5 x (f4C >> 7) enquanto |f4C| > $37; f96 = f94 / 2.
    static void DriftFormula(Car& e);
    //Fim comum dos três ($9862 / $998E / $9AEA): com o sinal de antes, se o valor novo ainda é do
    //mesmo lado, não cresceu e é no máximo 15, zera f94.
    static void ClearSmallDrift(Car& e, int16_t d1, int16_t d0);
    //$00987E (Prototype): o grip cai com |direção| x freio; a deriva soma em f94 escalada por
    //($200 - grip) e dividida por DriftDivisor; acima de SlideThreshold o carro "desliza" (C31B), f94 cresce mais
    //devagar, o rumo f3C gira contra (f94 x DriftCounterSteer >> 8) e, passando de SpinThreshold, pede uma rodada.
    static void DriftPrototype(Car& e, RaceState& race);
    //$0099AA (Stock Car): como o Prototype, mas o grip cai também com o acelerador acima de 200 km/h
    //e fica em $40..$FF; f96 = 2 x f94; acima de SlideThreshold a deriva entra pela metade.
    static void DriftStockCar(Car& e, RaceState& race);
    //Pedido de rodada ($993E / $9A98): bit $2000 com f94 negativo, $1000 com positivo; som $B2.
    //effect_timer_mgmt ($A350) atende no tick seguinte.
    static void RequestSpin(Car& e, RaceState& race);
    //Decaimento dos tipos 1 e 2 ($9950 / $9AA6): tira f94 x DriftDecay >> 8, com |f94| tratado como no
    //mínimo 'piso'; se cruzar o zero, zera. Stock Car: f96 = 1,5 x f94; Prototype: f96 = f94.
    static void DecayDrift(Car& e, int16_t c0F4, int16_t ground, bool stock);
    static int16_t Abs(int16_t v);
    //$0070AA (lida na ROM): inclinação e deslocamentos de desenho, e a deriva f4C do próximo tick.
    //  f3E rolagem = tabela $93A02C pela altura do canto 1 menos a do 0 (largura);
    //  f3A arfagem = tabela $93A42C pela altura do canto 2 menos a do 0 (comprimento);
    //  DrawRoll = rolagem pela direção x velocidade + CrashRoll (batida); CrashDrawPitch = CrashPitch (giro da batida);
    //  f46 = f4C + (CrashYaw da batida, ou f94 x 8 + f6E da rodada);
    //  f4C = -(f8E >> 8) x f04 >> 5.
    static void UpdateTilt(Car& e, PhysicsTables& t);
    //ADD.W D0,D0 / BMI: índice = diferença x 2 & $3FF (em bytes); negativa, pela simetria.
    static int16_t ApplyTilt(std::vector<int>& table, int16_t diff);
};

struct CarEffects
{
    //timer_decrement_multi ($008548), lida na ROM: oito timers, cada um decrementa se for > 0.
    static void TickTimers(Car& e);
    //$007C4E: grama e terra das rodas traseiras. Com o carro andando, cada temporizador zerado arma
    //com 15 se o canto dele está na superfície: +$58 (canto 2, traseiro esquerdo) e +$59 (canto 3,
    //traseiro direito); bit 3 = tipo 3 (grama), bit 4 = tipo 8 (terra). Cada disparo toca $D2 se
    //não houver outro som no tick.
    static void ArmSprayTimers(Car& e, RaceState& race);
    static void SpraySound(RaceState& race);
    //$009B54: os quadros dos efeitos. Fumaça, faíscas e escapamento começam desligados a cada tick;
    //sem o carro de fora à vista (FF6114: flag do PLAYER_CAR, 0 com o carro escondido; aqui o registro
    //do tick anterior, como no original, que roda antes do $2984) ou no cockpit (C048 = 0), nada
    //aparece. Abaixo de $14 de velocidade, nem grama nem terra.
    static void UpdateFrames(Car& e, RaceState& race);
    //addq #1 / andi #3 sobre o quadro anterior (o -1 vira 0), +4 devagar; temporizador zerado desliga.
    static int16_t Spray(int16_t frame, int16_t timer, int16_t speed);
    //Tabelas embutidas em $009C9C (quique lento, 9 words) e $009CAE (rápido, 16); a última de cada uma
    //nunca é lida (índice = 15 - f86, até 7 e até 14).
    static inline const std::vector<int16_t> SparksSlow = { 0, 1, 2, 3, 4, 6, 8, 9, 10 };
    static inline const std::vector<int16_t> SparksFast = { 0, 1, 1, 2, 3, 3, 4, 5, 5, 6, 7, 7, 8, 9, 9, 10 };
};

struct CrashRecovery
{
    //Variantes $005BE0 (parado = true: zera f06/f74 e cai na seguinte) e $005BEC, lidas na ROM.
    //Sem acelerador, drift nem posição: o carro anda pelos passos de $7084 até C02C acabar, e então
    //C07A volta ao pipeline normal. As duas terminam pulando para $005B10 (Cauda).
    static void TrackReturnVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track, bool stopped);
    //$0049EE: anula o controle durante a volta à pista. $C970 recebe $FFFF0000 (C971 = $FF:
    //esquerda e direita juntas = direção neutra; C972/C973 = 0: sem câmera nem troca). As máscaras de
    //$C86C/$C86E e a cópia em $C974 não são lidas pela física portada.
    static void NeutralizeInput(RaceState& race);
    //effect_timer_mgmt ($00A350): rodada na grama. Os bits $2000/$1000 de f02 (pedidos em $7CF0)
    //armam 30 ticks de f6A, com arrasto (f14) e acelerador cortado; durante eles f6E segue a
    //tabela $88A2D8 (usada no desenho, $70AA).
    static void GrassSpin(Car& e, PhysicsTables& t);
    //Exceção da pista 1 em $8170 e $80CC: com o polígono do box (bits 1-2 de fE5), nos índices da
    //linha 'de'..'ate', o fim do ricochete/batida não devolve o carro à linha de corrida.
    static bool Track1PitException(Car& e, RaceState& race, int until);
    //object_timer_expire ($008170): é aqui que f62 (o ricochete) é decrementado. Ao zerar, f92 = 40
    //ticks de condução pela linha de corrida, com o acelerador limitado (C0AC, ver tilt_adjust).
    static void TickRicochet(Car& e, RaceState& race);
    //field_check_guard ($0080CC): batida forte. Enquanto f8C conta, os deslocamentos de desenho
    //CrashJump..CrashRoll seguem a tabela $939EEC (4 words por tick); no fim, o carro volta com f06 >= $11C e
    //f92 = 40 ticks de condução pela linha de corrida.
    static void TickHardCrash(Car& e, RaceState& race, PhysicsTables& t);
    //object_anim_timer_speed_clear+6 ($007E7A): 80 ticks seguidos sem nenhum canto em pista (bit 1
    //de f55, do tick anterior) param o carro e o levam de volta ao trecho ($7EA4).
    static void CheckOffTrack(Car& e, RaceState& race, TrackCollision& track);
    //camera_position_smooth ($007008): a posição durante o ricochete (f62 != 0). Se o carro continua
    //do mesmo lado da pista em que bateu (sinal de f72 = f68), o rumo gira f66/8 por tick e o rumo
    //final fica f66 adiante; se cruzou para o outro lado, os três rumos vão pela metade até a
    //direção da pista. Em seguida anda $1AB na direção de f64 (para longe da parede).
    static void RicochetMove(Car& e);
    //$007084: um passo da volta à pista (os passos vêm de $7EB8).
    static void StepTowardSegment(Car& e);
    //rotational_offset_calc ($00764E): posição relativa ao centro do trecho, na direção da pista.
    //f72 = desvio lateral (lado da pista), fE2 = avanço.
    static void UpdateSegmentOffset(Car& e);
    //multi_flag_test ($007CD8) e as rotinas em que ela cai sem RTS: collision_flag_check_054
    //($7CF0) e object_drift_check_sfx_trigger ($7D56), que escolhe entre o raspão (drift_init_057,
    //$7E0C) e a batida forte (race_state_read_sound_trigger, $7D82).
    static void ReactToWall(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //drift_init_057 ($007E0C), D0 = |rumo - direção da pista|. Arma o ricochete: 4 ticks de f62, o
    //lado (f68, pelo sinal de f72) e o giro (f66 = 2 x (D0 + $1000), para o lado oposto ao da
    //parede). De frente na parede, ou a mais de $3000 da pista, volta à pista parado ($7EA4).
    static void StartRicochet(Car& e, RaceState& race, TrackCollision& track, int16_t d0);
    //race_state_read_sound_trigger ($007D82): batida forte. 40 ticks de f8C e de arrasto, variante
    //$5BEC, levando o carro ao centro do trecho que $C708 dá para 2 pontos adiante na linha.
    static void HardCrash(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //conditional_return_on_state_match ($007EA4) + object_movement_velocity_calc ($7EB2): volta à
    //pista parado, em 20 ticks, até o centro do trecho 'indice'. Não arma na variante C098.
    static void ReturnStopped(Car& e, RaceState& race, TrackCollision& track, int16_t index);
    //$007EB8: passos por tick até o centro do trecho (DIVS, +1 nos dois eixos, como o original) e
    //até a direção da pista.
    static void PlanReturnSteps(Car& e, RaceState& race, TrackCollision& track, int16_t index, int16_t ticks);
    //collision_avoidance_speed_calc ($00A470) do jogador: o ponto 2 adiante na linha de corrida (+$18:
    //a principal ou a do box). A rotina inteira, a mesma dos oponentes (OpponentDriver.LineDrive): o
    //alvo f08 e o desvio dos carros da frente e de trás mudam o rumo antes de physics_integration
    //($A666). Sem isso o jogador da demo sai da linha do original no tick 113 (trace do BizHawk).
    static void DriveAlongLine(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //physics_integration ($00A666): gira o rumo em direção ao alvo, dividindo a diferença pelo
    //número de ticks que faltam para chegar (no mínimo 1; 2 se estiver batendo), e anda com f06.
    static void TurnTowardTarget(Car& e, PhysicsTables& t, int16_t targetX, int16_t targetZ);
    //ai_steering_calc ($00A7A0): ângulo de (d0, d1) para (d2, d3) pela tangente (d3 - d1) * 256 /
    //(d2 - d0) e atan2_calc. Com DIVS estourado, +-$4000 pelo sinal.
    static int16_t AngleBetween(int16_t d0, int16_t d1, int16_t d2, int16_t d3, PhysicsTables& t);
    //$00A7A4: o mesmo, com as diferenças já em d2 (x) e d3 (y).
    static int16_t AngleOfDelta(int16_t d2, int16_t d3, PhysicsTables& t);
    //atan2_calc ($008FC8): arco-tangente da razão 8.8 em três faixas (duas tabelas e uma reta),
    //resultado em ângulo de 16 bits. O teste de $A2F8 no original compara o valor já trocado por
    //$FE (nunca passa), então acima de $517C o resultado é sempre $FE.
    static int16_t Atan2(int d0, PhysicsTables& t);
};

struct DemoDirector
{
    //Offsets das variantes da demo na tabela $599C (escritos direto em C07A, não copiados de $8997EC).
    static constexpr int16_t DemoStartOffset = 0x20; //$633A: o primeiro tick ($BA64)
    static constexpr int16_t DemoOffset = 0x1C; //$6394: o jogo guia ($BCD2, comando 0 do roteiro)
    static constexpr int ScriptInts = 9; //ints por registro em PhysicsTables.demoScript
    static constexpr int ScriptEnd = 0x10;
    //$BE50: linhas de cada faixa fechada, por passo (A0F0 = 0..11).
    static inline const std::vector<int16_t> CurtainSteps = { 0, 2, 4, 8, 12, 18, 26, 36, 48, 62, 78, 96 };
    //$B6D0 e $B722: o valor de FF60D5 em cada passo dos fades de entrada e de saída.
    static inline const std::vector<int8_t> FadeInSteps = { -1, -2, -3, -4, -5, -6, -7, -8, -8, ((int8_t)0x80) };
    static inline const std::vector<int8_t> FadeOutSteps = { 1, 2, 3, 4, 5, 6, 7, 8, 8, 0 };
    //Montagem da demo, com o tipo e as marchas já postos pelo chamador: PrepareStart, InitCamera e, na
    //ordem de $548E..$5584, o jogador no carro 0 do grid da demo ($CDD2 com d0 = d1 = 0: voltas em 0,
    //os 16 carros em fila), $BA5E (variante $20, vista 1, o registro 1 do roteiro já na câmera), o
    //fade de entrada (C80E bit 6, $5524) e a música $9B mandada direto ao driver ($2080).
    static void Init(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //Um tick da demo. O despacho do jogador ($596A) é o da corrida; na demo só passam as duas
    //variantes dela, que montam a câmera ($3126) e o céu ($90A4) por conta própria. start: START
    //apertado desde o tick anterior (C86F/C86D bit 7, lido por $BAD4).
    static void Tick(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track, bool start);
    //Comandos que a demo manda ao driver, um por quadro: a caixa C822 ($21CA, todas as fases) e o
    //que foi escrito direto em $850A (a música no começo, $9D no START).
    static uint8_t SoundFrame(RaceState& race);
    //Variante $00633A (C07A = $20): só o primeiro tick, antes de o roteiro passar à $6394. O carro
    //assenta, sem acelerador; os oponentes ficam parados neste tick (C26C, OpponentDriver.Tick).
    static void StartVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //Variante $006394 (C07A = $1C): o jogo guia. Pad falso com B (acelera, $C970 = $00100010) e a
    //linha de corrida conduzindo (f92 = 2) a cada tick, como a variante do fim ($5E38), com menos
    //rotinas: sem direção, drift, batida ($7CD8), fora da pista, voltas nem a troca de vista ($B77C).
    //O bit 4 de C30E (o GO) é zerado a cada tick.
    static void GuidedVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$00877A: o detalhe do desenho dos oponentes na demo, como o $86FE sem o degrau de $1C0: mais de
    //$1000 escondido; até $1000 longe (3); até $2C0 médio (2); até $140 perto ($8001).
    static void OpponentsDetail(RaceState& race);
    //$0090A4: a rolagem do céu na demo, a do $9040 com o ângulo do roteiro (C0B0 x 8, de unidades do
    //SH2 para as do 68000).
    static void ScrollSky(Car& e, RaceState& race);
    //$003126: a câmera da demo. Os registros de $2996 (sem o teste do cockpit), com o deslocamento
    //lateral C086 em +$02 e os ângulos do roteiro somados aos da câmera; nos carros 1 e 2, a câmera
    //fica $E0 mais longe.
    static void WriteCamera(Car& e, RaceState& race);
    //$00BC40: o roteiro da câmera. Cada registro dura duração + 1 ticks; C8AA conta os ticks dele.
    static void RunScript(RaceState& race, PhysicsTables& t);
    //O registro anterior que não é um "segura" ($C): de onde parte a interpolação.
    static int ScriptPrevious(std::vector<int>& s, int record);
    //$BCDA / $BD00: os 6 valores de um registro direto na câmera.
    static void ScriptSet(RaceState& race, PhysicsTables& t, int record);
    //$BD2A: anterior + (alvo - anterior) x C8AA / (duração + 1), em words (muls.w / divs.w).
    static void ScriptInterpolate(RaceState& race, std::vector<int>& s, int record);
    static int16_t Interpolate(int previous, int target, int ticks, int duration);
    //$00BDD6: as faixas fechando. A cada tick a linha do 3D desce ($BE50) e as duas metades do logo
    //(sprites $B e $C, de 320 x 96) aparecem nas faixas, a de cima pela base e a de baixo pelo
    //topo; no passo 12 o logo está inteiro e o 3D some.
    static void CloseCurtain(RaceState& race);
    //$00BAD4: a saída. Fim do roteiro (C308): fade de saída e, terminado, o título com a próxima
    //pista e carro (DemoFinished = 1). START: as faixas fecham com o logo, o som $9D, 75 ticks
    //até o fade de saída e o menu (DemoFinished = 2).
    static void UpdateExit(RaceState& race, bool start);
    //$00B6DA: fade de saída, um passo a cada C809 ticks.
    static void FadeOut(RaceState& race);
    //$00B684: fade de entrada (no primeiro passo, $48EA carrega a paleta do Mega Drive).
    static void FadeIn(RaceState& race);
};

struct DemoOverlay
{
    static constexpr int16_t OverlayOff = 0x38; //o estado 14 ($C028)
    static constexpr int RankingRows = 5;
    static constexpr int RankingRecords = 20; //recordes por pista e tipo de carro
    static constexpr int RecordBytes = 8;
    static constexpr int OverlayWait = 0x78;
    static constexpr int RowChars = 28; //caracteres do texto de uma linha (SH2)
    //Estados de $BE72, na ordem: espera, liga, e 4 x (carrega, escreve, apaga), e o fim.
    enum class OverlayStep {Wait, Show, Load, Write, Erase, Off};
    static inline const std::vector<OverlayStep> OverlaySteps = {
        OverlayStep::Wait, OverlayStep::Show,
        OverlayStep::Load, OverlayStep::Write, OverlayStep::Erase,
        OverlayStep::Load, OverlayStep::Write, OverlayStep::Erase,
        OverlayStep::Load, OverlayStep::Write, OverlayStep::Erase,
        OverlayStep::Load, OverlayStep::Write, OverlayStep::Erase,
        OverlayStep::Off };
    //$548E ($CA10: a lista $899700 em FF6800, só o © SEGA ligado) e $BA5E (zera os contadores). Os
    //recordes são os do RecordBook (o chamador põe em Overlay.Records); sem eles, os padrões da ROM.
    static void Init(RaceState& race, PhysicsTables& t);
    //$00BE68
    static void Frame(RaceState& race);
    static void NextOverlayStep(RaceState& race);
    //$BF14: os 5 recordes da página, de $EF08 + (C89C + C8CA + C8CC) x 160 + A0EE x 8. Recorde: 3
    //letras, o ícone, os minutos, os segundos em BCD, a centena dos milésimos e as dezenas e unidades
    //em BCD.
    static void LoadRankingPage(RaceState& race);
    //$06004084 (SH2): o texto de 28 caracteres de uma linha; 0 = nada desenhado ali.
    static void RankingText(RankingRow& row, PhysicsTables& t, std::vector<uint8_t>& text);
};

struct Fx
{
    //MULS.W: word baixa x word baixa, com sinal, resultado em 32 bits.
    static int Muls(int a, int b);
    //MULU.W: word baixa x word baixa, sem sinal, resultado em 32 bits (sem sinal).
    static uint32_t Mulu(int a, int b);
    //DIVS.W <divisor>,Dn: dividendo de 32 bits, quociente na word baixa (arredonda para zero) e
    //resto na alta. Estouro: o destino fica como estava. Divisão por zero: o 68000 gera exceção;
    //aqui o destino fica como estava (o jogo nunca divide por zero nos trechos portados).
    static int Divs(int dividend, int divisor);
    //DIVU.W: dividendo de 32 bits sem sinal, divisor word sem sinal.
    static int Divu(int dividend, int divisor);
    //Word baixa de um registrador de 32 bits, com sinal (o que um MOVE.W Dn,<ea> grava).
    static int16_t W(int reg);
    //LSR.L: shift lógico (sem sinal) de 32 bits.
    static int Lsr(int variable, int n);
    static int16_t Clamp(int variable, int minimum, int maximum);
};

struct Gearbox
{
    //entity_speed_acceleration_and_braking ($009182), lida na ROM. Troca de marcha:
    //  - durante batida forte ou rodada (f8C + f6A != 0, $9300): acelerador em -51 e só a redução
    //    automática;
    //  - manual (C30F != 0), a não ser com o carro no estado 1 do box (C05C): botões do C973;
    //  - automático: sobe acima de upshiftThreshold (com f04 != 0), desce abaixo de downshiftThreshold.
    //No fim, f7E segue f74 com passo de no máximo 1024.
    static void ShiftGears(Car& e, RaceState& race, PhysicsTables& t);
    //Subida de marcha ($91BE / $9274): f74 na escala da marcha nova. Com f74 em $1F40 ou mais
    //(giro alto na marcha nova) e até a 4ª, a fumaça (f82 = 15) e o som $B4. A ROM pula com
    //CMPI.W #$1F40,$74(A0) / BLT ($91D8, $9288).
    static void Upshift(Car& e, RaceState& race, PhysicsTables& t, int16_t d2);
    //$0092AE: redução automática, abaixo de downshiftThreshold da marcha atual.
    static void AutoDownshift(Car& e, PhysicsTables& t);
};

struct GroundFollow
{
    //entity_pos_update ($006F98), os três caminhos (lidos na ROM). Todos terminam em JMP para a
    //colisão, sem RTS entre as duas: o normal em $7700 (com busca binária), os outros em $7816
    //(só sonda e altura, sem busca e sem guardar a posição anterior).
    static void Move(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //Entrada $007816 de collision_response_surface_tracking: JSR track_boundary e a altura, sem a
    //busca binária (a desmontagem marca essa JSR como código morto; é a entrada dos caminhos
    //especiais da posição e das variantes de volta à pista).
    static void CollideWithoutSearch(Car& e, RaceState& race, TrackCollision& track);
    //track_boundary_collision_detection ($00789C): centro e 4 cantos do carro contra os
    //polígonos de superfície. Canto fora de todo polígono, ou em parede, = colisão (bit 0).
    static void ClassifyCorners(Car& e, RaceState& race, TrackCollision& track);
    //collision_response_surface_tracking ($007700): se bateu, refaz o movimento do tick em 4
    //quartos e para no último que não bate; depois atualiza a altura do chão (média com a anterior).
    static void Collide(Car& e, RaceState& race, TrackCollision& track);
    //Segunda metade de $7700: altura do chão nos cantos 1..3 e no centro, nova = (antiga + chão) / 2,
    //só quando o plano dá altura positiva.
    static void UpdateGroundHeight(Car& e, RaceState& race, TrackCollision& track);
    static int16_t SmoothHeight(int16_t current, TrackCollision& track, int polygon, int16_t d1, int16_t d2);
};

struct HudList
{
    static constexpr int HudRecords = 32;
    static constexpr int HudRecordBytes = 16;
    static constexpr int HudLapRow = 13; //o registro da primeira linha de volta
    static constexpr int HudLapMessage = 20, HudLapTime = 21, HudExtend = 22, HudPitWork = 23;
    static constexpr int HudCountdown = 24, HudPitStart = 25;
    static constexpr int HudBoardRecords = 8; //o placar do fim ocupa os registros 0..7
    //Sprites que o 68000 escreve nos registros (ponteiros da ROM vistos pelo SH2).
    static constexpr int LapTimeSprite = 0x222E070C, BestLapSprite = 0x222DFB7C; //$330A, $334C
    static constexpr int BoardTensSprite = 0x222EA436; //$421C: o "1" grande das dezenas da colocação
    static constexpr int BoardSlide = 30; //$435A: pixels por passo da entrada do placar
    static inline const std::vector<int> CountdownSprites = { 0, 0x222F002C, 0x222F038A, 0x222F095A, 0x222EEF3A }; //sinal 1, 2, 3, GO ($9F5C..$9FA6)
    //$C9B6 (a cópia da lista) e o resto da preparação da corrida ($4B20..$4B46): a marcha só no câmbio
    //manual ($CA4C), o nome da pista ($D054) e a escala do conta-giros do tipo de carro ($CAD0).
    static void InitHud(RaceState& race, PhysicsTables& t);
    //$CA20 (chamada pelo $41E4, estado 5 da sequência do fim) e $4202..$4272: o placar. A lista recebe
    //os 8 registros de $898E80 (0 RESULT, 1 o sufixo, 2 e 3 os dígitos da colocação, 4 TOTAL TIME,
    //5 BEST LAP, 6 e 7 os dois tempos; tipos 7 sprite de linhas, A sprite cru e 8 linha de tempo, os
    //três com o x no +2, que o $434A desliza), os outros 24 se apagam (só o tipo) e somem o ponteiro
    //(FF6740) e o mapa (FF672C). Depois: a colocação C30C em dígitos de $8997C4 (acima de 9, o "1" das
    //dezenas no registro 3), o sufixo de $899780, o tempo total (C260) e a melhor volta (C254, se houver).
    static void ShowResultBoard(RaceState& race, PhysicsTables& t);
    //$434A: um passo da entrada do placar, 30 pixels para a esquerda nos 8 registros.
    static void SlideBoard(RaceState& race);
    //$4280: um tempo BCD (minutos, segundos, word dos milésimos) nos bytes 9..15 do registro, um dígito
    //por byte (os bytes 10..15 com AND $0F, como o $42AA/$42B0).
    static void BoardTime(std::vector<uint8_t>& hud, int record, int time);
    //$B260 (d3 = 3, pelo $B21E; 18 no Time Attack, $B25E): o tempo total em C260, a soma em BCD das
    //d3 + 2 primeiras linhas do buffer C200 (5 ou 20).
    //Milésimos: centena num byte e dezena/unidade no outro, "vai um" em 1000 ($B28A, ORI #$10,CCR).
    //Segundos: passando de 99 o "vai um" vai aos minutos e somam-se $40 (100 + s - 60, $B2A0); de 60
    //para cima, -60 e um minuto a mais ($B2AA). Minutos acima de 99 ou o total de 60 minutos ou mais
    //viram 60'00"000 ($B2C2).
    static void TotalTime(RaceState& race, int count);
    //ABCD: a + b + vai um, em BCD (um byte), com o vai um de saída.
    static int AddBcd(int a, int b, int carryIn, int& carryOut);
    //O que a fase de quadro do tick ($4D1A) e a anterior ($4CDA) escrevem antes das entidades: o
    //relógio da volta na linha atual ($B144), a velocidade ($B504), o tempo ($B4DC), a colocação
    //($B522), o ponteiro ($B02C) e a marcha ($B632). Usam o estado do tick anterior. O laço do replay
    //($885618) não chama os dois relógios ($B144, $B4DC).
    static void HudFrame(Car& e, RaceState& race, PhysicsTables& t);
    //Os registros que a lógica do tick liga e apaga (o pisca do tempo extra, do PIT START e do pit
    //stop, a contagem): a lógica guarda o estado em campos próprios (RaceRules.cpp, PitStop.cpp)
    //e aqui ele vai para a lista, como os MOVE.B do original para FF6960/FF6970/FF6980/FF6990.
    static void HudSync(RaceState& race);
    //$00B144: com o relógio correndo (sem o fim do tempo nem as voltas cumpridas), acende a linha f2C
    //e escreve nela minutos, segundos (BCD de $899884) e os milésimos da tabela $89980C.
    static void LapClockRow(Car& e, RaceState& race, PhysicsTables& t, std::vector<uint8_t>& hud);
    //$00B15E: acende o registro (tipo 2) e escreve nele o relógio da volta.
    static void ClockToRow(RaceState& race, PhysicsTables& t, std::vector<uint8_t>& hud, int record);
    //$00B06A: rotação do motor (f7E) -> ângulo do ponteiro, de $800 (6000) a $1000 ($2000 por volta).
    static int16_t NeedleAngle(int rpm);
    //$00B2E4 / $00B2EC: o ajuste fino do tempo da volta pela posição dentro do tick: subtrai, em BCD,
    //min(50, ($B2D8[pista] + fE2) x 800 / f06) dos milésimos do registro index do buffer $C200, com o
    //empréstimo passando aos segundos (60 -> 59) e aos minutos (no máximo 59). Nada com 60 minutos
    //ou mais, avanço negativo ou f06 zerada.
    static void AdjustLapTime(Car& e, RaceState& race, PhysicsTables& t, int index);
    //$00B304: o núcleo do ajuste, com a base da pista; também o das parciais do Time Attack ($B386).
    static int AdjustTime(Car& e, int time, int base0);
    //Um tempo BCD menos outro, como $B304 e $B478: os milésimos em BCD (a centena com AND $0F), o
    //empréstimo dos segundos tira $40 (100 - 60) e os minutos ficam em no máximo 59 (comparação com sinal).
    static int SubTime(int a, int b);
    //$00B422: o tempo do registro index do buffer vai à linha index (dígitos em +9..+15) e
    //a linha inteira (+8..+15) ao tempo do centro (registro 21).
    static void LapTimeToRow(RaceState& race, int index);
    //$00B43C: só os dígitos da linha (o $D0F6 do replay escreve as 5 assim).
    static bool LapRowDigits(RaceState& race, int index);
    //$00B43C: um tempo nos dígitos +9..+15 do registro.
    static void RowDigits(std::vector<uint8_t>& hud, int record, int time);
    //O tempo da volta que fechou ($3272 e $B1B8): minutos e segundos em BCD e a word dos milésimos.
    static int LapClockBcd(RaceState& race, PhysicsTables& t);
    //$89980C: os milésimos de cada quadro do segundo, em BCD (o último dígito não é uniforme).
    static int FrameMilliseconds(PhysicsTables& t, int frames);
    //Os dois dígitos de um byte BCD em dois bytes ($B54C).
    static void HudDigits(std::vector<uint8_t>& hud, int a, int bcd);
    static void SetHudLong(std::vector<uint8_t>& hud, int record, int offset, int value);
    //Como a tabela $899884: o valor em BCD (0..399).
    static int Bcd(int v);
    //SBCD: a - b - empréstimo, em BCD, com o empréstimo de saída.
    static int SubBcd(int a, int b, int borrowIn, int& borrowOut);
};

struct ReplayTape
{
    static constexpr int Capacity = 0xEF00 - 0xC9A0;
    std::vector<uint8_t> Pad = std::vector<uint8_t>(Capacity);
    std::vector<int8_t> Analog = std::vector<int8_t>(Capacity); //port: o AnalogSteering de cada tick (0 sem o Circle Pad)
    int Count{}; //C8C0 - $C9A0
    int Read{}; //o ponteiro da leitura no replay ($5676)
    std::vector<int> LapTimes = std::vector<int>(8); //$EEE0..$EEFF
    int Best = 0x61000000; //$EEFC
    void Clear();
};

struct InstantReplay
{
    //$4D3A: um byte por tick da corrida, até $EF00. O C971 e o C973 do pad, antes das variantes (a do
    //fim e a da volta à pista os trocam dentro do tick).
    static void RecordInput(RaceState& race, ReplayTape& tape);
    //No fim da corrida: os tempos que o $D0F6 copia de volta ($EEE0 -> C200, $EEFC -> C254).
    static void SaveReplayLaps(RaceState& race, ReplayTape& tape);
    //$00D0F6, no fim da preparação da corrida ($4BB0, antes da primeira passada dos oponentes): os
    //tempos gravados nas 5 linhas do HUD ($B43C), a melhor volta em vermelho (fonte 1; C960 guarda a
    //linha), as câmeras de TV ($6C46), uma passada do diretor e os valores das câmeras livre e de
    //perseguição.
    static void Init(Car& e, RaceState& race, PhysicsTables& t, ReplayTape& tape);
    //$0016A2: o contador de quadros (C964, long) que o pisca do replay lê no byte de baixo.
    static void CountFrame(RaceState& race);
    //Um tick do laço do replay ($885618, as 3 fases): o diretor ($88BE, fase 0); o ponteiro e a marcha
    //($B02C, $B632, fase 1); a velocidade e a colocação ($B504, $B522), C8AA, o byte gravado
    //(C970 = $FFFF0000 e depois C971/C973), o HUD do replay ($B5CA), as entidades ($593C) e os fades.
    //O START (pause) e a saída pelo pause ficam na RaceScene.
    static void Tick(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track, ReplayTape& tape);
    //$005EEA: o pipeline normal ($5AB6) no replay.
    static void NormalVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$005F40 (normal) e $00607A (volta à pista): a cauda, a da corrida ($5B10) sem o tempo extra
    //($81D8) e o HUD das voltas, com os desenhos do replay e JMP $6C08.
    static void Tail(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$006008 (parado: f06/f74 zerados no despacho) e $006014: a volta à pista ($5BEC) no replay.
    static void ReturnVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$005F9A: o pit stop ($5B6E) no replay, terminando em $6C08 (a corrida usa $6BEA).
    static void PitVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$0060D4: o carro preso na contagem ($5C5A) no replay.
    static void HeldVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$00617A: o primeiro segundo ($5D08) no replay (o caminho de 2 jogadores, C80E bit 0, não é portado).
    static void StartVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$006292: as voltas acabaram ($5E38) no replay: o fim é $442E, sem a câmera do fim.
    static void FinishVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //Os desenhos das variantes do replay: a câmera da demo ($3126) com a de TV por cima ($3160), o
    //cenário ($37B6), a equipe do box ($3CC4, no pit e na contagem) e o céu ($7624 e $9064).
    //$7624/$734E/$36DE/$3F86: desenho.
    static void Draw(Car& e, RaceState& race, PhysicsTables& t, bool crew = false);
    //$003160: o registro CAMERA ($FF6100). Flag 1 = presa ao carro (a de $3126); com C0BA != 0, flag
    //2 = posição absoluta (C0BA, C0BC, C0BE) e os ângulos C0C0..C0C4 >> 3 (hle.c: x e z << 12, y << 8,
    //os ângulos direto na matriz de vista). FF60CE = 112 + C0C6.
    static void WriteTvCamera(RaceState& race);
    //$007624 (o rumo do céu em +$CC: na câmera de TV, -C0C2; senão o da demo, (C0CA + C0B0) x 8 + rumo)
    //e $009064: com C313 bit 3 (câmera livre ou de TV marcada) o céu some (FF8000 = 0); senão a rolagem
    //é +$CC >> 6 e C882 (a linha do céu, da arfagem do registro CAMERA) é guardado. A linha do céu
    //não é desenhada (o render só rola o céu na horizontal).
    static void ScrollSky(Car& e, RaceState& race);
    //$0086C8: o detalhe dos oponentes ($86FE) medido da câmera de TV (C0BA, C0BE) quando há uma; os
    //limites do escondido e do longe são $FA0 e $800 (câmera livre, C313 bit 0: $800 e $400).
    static void OpponentsDetail(RaceState& race);
    //$00B5CA: o HUD do replay. Volta fechada (C305): a linha anterior acesa ($200; a da melhor volta,
    //C960, fica vermelha, $201) e C305 zerado. Senão a linha da volta atual (f2C, até 4) pisca com o
    //bit 4 de C967, e o "REPLAY" (registro 11, tipo 9) com o bit 5.
    static void UpdateHud(Car& e, RaceState& race);
    static constexpr int HudReplaySign = 11; //o "REPLAY" na lista $898F00 (no lugar do tempo da corrida)
    //$00442E: o fim do replay (C048 = 1 a cada tick; estados em C07C). 0: C800 = 1. 1: no tick 1 a
    //música sai ($2066), no $3C o fade de saída começa. 2: o fim do fade. 3 ($44A6): volta ao RESULT
    //($8909AE), sem a NAME ENTRY.
    static void EndSequence(RaceState& race);
    //$0088BE: o diretor das câmeras do replay, uma vez por tick. No original A ou C (C86D & $60) troca
    //entre as câmeras de TV e a livre (C313 bit 0) e B troca o conjunto das de TV. Aqui,
    //diferente do original, um botão por câmera, que não faz nada se ela já está escolhida: A as de TV
    //(o diretor, que alterna sozinho), B as da corrida (atrás do carro; o X anda entre as 4 vistas,
    //como na corrida) e Y (o C) a de cima, a livre. O segundo conjunto de TV fica sem botão.
    static constexpr uint8_t ReplayTv = 0, ReplayRace = 1, ReplayTop = 2;
    static void DirectCamera(Car& e, RaceState& race, PhysicsTables& t);
    static void SetReplayView(RaceState& race, PhysicsTables& t, uint8_t view);
    //As vistas da corrida: os ângulos e a projeção dela, com céu, e a altura e a distância das
    //transições ($B77C); o registro sai do $2984 (CameraDirector.WriteCameraRecords, com o cockpit), não do $3126.
    static void RaceViewCamera(RaceState& race, PhysicsTables& t, bool cycle);
    //$0088DC: a câmera livre, atrás do carro, sem céu e sem a arfagem C0C8. Cima/baixo seguros afastam
    //ou aproximam (C8D8, $500..$7800), num passo que dobra a cada tick até $400 (C8E0).
    static void FreeCamera(RaceState& race);
    static int16_t FreeStep(RaceState& race);
    //$0089C4: as câmeras de TV. No original B troca o conjunto (C313 bit 2; aqui o B é a câmera da
    //corrida, DirectCamera). A base é a de perseguição (C8DA..C8DE);
    //a lista da pista ($8A68; em Big Forest, C8A0 = 0) dá a primeira câmera a até $640 do carro em x
    //e em z. Bay Bridge (C8A0 = 4) passa antes pela $8A26 (BridgeCamera) e Sand Park (C8A0 = 16), pela
    //$8A42, o fim dela (LineCamera).
    static void TvCamera(Car& e, RaceState& race, PhysicsTables& t);
    static constexpr int CameraWords = 8; //x, y, z, arfagem, rumo, rolagem, zoom, tipo ($89B844)
    //$008A26, só em Bay Bridge (C8A0 = 4): fE5 bit 2 (a ponte) ou, depois do trecho $E0,
    //fE5 bit 1 dão a câmera de perseguição ($8B7C, NoCamera); depois do trecho $E0, nas linhas $42..$47,
    //a câmera parada da ponte, fora da lista ($8B5C, ou $8B6C com C313 bit 2: BridgeCameraBase + 0 ou 1).
    //Fora disso, -1: a lista da pista ($8A68).
    static constexpr int NoCamera = -2;
    static constexpr int BridgeCameraBase = 0x1000; //C288 das câmeras da ponte (no original, o endereço)
    static inline const std::vector<int> BridgeCameras =
    {
        ((int16_t)0xFA30), 0x5800, 0x1D58, 0, 0, 0, 0, 0x24,      //$008B5C
        ((int16_t)0xED68), 0x4400, 0x1E93, 0, 0, 0, 0x100, 0x24,  //$008B6C
    };
    static int BridgeCamera(Car& e, RaceState& race);
    //$008A42: a entrada de Sand Park cai direto aqui, com os mesmos registros da ponte.
    static int LineCamera(Car& e, RaceState& race);
    //$008C16 (tipo $30, as câmeras de Bay Bridge): como a $8BF2, presa ao carro com a altura (+6) e a
    //distância (+10) do registro, mas o +8 vai à arfagem (C0AE) e o y do registro (+2, C0BC) ao rumo.
    static void ChaseAngles(RaceState& race);
    //$008B7C: nenhuma câmera de TV perto: fica a de perseguição (C313 bit 1).
    static void NoTvCamera(RaceState& race);
    //$008BF2: presa ao carro, com a altura, o rumo e a distância do registro (+6, +8, +10).
    static void ChaseOffset(RaceState& race);
    //$008DC0: parada, olhando o carro. Rumo = $4000 - ângulo da câmera ao carro ($A7A0); arfagem = -o
    //ângulo da altura (f32 - C0BC, >> 4) pela distância no chão (o lado maior dividido pelo seno ou
    //cosseno do rumo; $A7A4). Os dois fazem a média com o anterior (C102, C100).
    static void FixedLookAt(Car& e, RaceState& race, PhysicsTables& t);
    //$008DDA: a média com o ângulo anterior (sem anterior, 0, fica o novo). Com sinais iguais ou o
    //novo entre $4000 e $BFFF, a média sem sinal; senão a com sinal (o caminho curto perto de 0).
    static int16_t AverageAngle(int16_t d0, int16_t previous);
};

struct OpponentDriver
{
    static constexpr int Opponents = 15;
    //$CDD2 / $CD4C / $A80A, na inicialização da corrida: os 15 oponentes no grid da pista (a tabela
    //$9382BA tem os 16 carros; o 0 é o jogador), com voltas em -1 (largam atrás da linha), a linha
    //de corrida e o perfil de cada um, os vizinhos iniciais (o anterior e o seguinte no grid) e a
    //velocidade-base (+$0A = +$B6) pelo tipo de carro e pela dificuldade.
    //$4B58: as voltas são -1 só em Big Forest (a largada no box, atrás da linha); nas outras pistas o
    //grid fica depois da linha e elas são 0.
    static void InitOpponents(Car& player, RaceState& race, PhysicsTables& t, TrackCollision& track);
    static constexpr int GroundPasses = 9;
    //$A7E2, a velocidade-base na demo: $938F2E[C89C x 32], sem olhar o carro nem a
    //dificuldade. As 5 linhas são iguais à do Formula no normal de aiBaseSpeed.
    static constexpr int DemoSpeeds = 16;
    //$CDD2 também põe no jogador (carro 0) a altura da tabela do grid; o assentamento do
    //PrepareStart parte dela (partindo do 0, o carro não assenta na altura do original).
    static int16_t GridHeight(RaceState& race, PhysicsTables& t);
    //grids: o grid da corrida (t.grid) ou o da demo (t.demoGrid, DemoDirector.cpp); laps: o d1 de
    //$CDD2, as voltas com que os oponentes largam (-1 na corrida de Big Forest, 0 na demo).
    static void InitOpponents(Car& player, RaceState& race, PhysicsTables& t, TrackCollision& track, std::vector<int>& grids, int16_t laps);
    //$58C8 / $5908 / $593C: os três grupos de oponentes (o original divide os 15 pelos quadros; aqui
    //os 15 no tick). Em Big Forest param só na largada (C094), no fim do tempo e na variante $20
    //(C26C & $130, a variante do jogador em um bit, $6B8A).
    static void Tick(RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$0059EC: um oponente.
    static void TickOne(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$007AB6: a altura do chão de um oponente. Sem +$C0 bit 7 (longe do jogador, UpdateDrawDetail),
    //só o centro ($7BAC), copiado em +$C6/+$C8 (arfagem e rolagem 0). Com ele, também o ponto
    //lateral (+$C6) e o traseiro (+$C8) da tabela $93661E pelo rumo, cada um em média com o valor
    //anterior, e o centro; o ponto lateral guarda o tile e o polígono em $A000/$A004, e os pontos
    //seguintes no mesmo tile testam esse polígono antes da lista do tile.
    static void MeasureGround(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$7B48 / $7B8E: no tile do ponto lateral, o polígono dele, se tiver o ponto; senão a lista do tile.
    static int CachedPolygon(RaceState& race, TrackCollision& track, int tile, int16_t d1, int16_t d2);
    //$007BAC: o polígono sob o centro (polygon; -2 = procurar na lista do tile), a superfície (+$55:
    //1 parede, 2 pista, 4/8/$10 grama e areia, como $7A40, sem o freio do jogador) e a altura ($75C8),
    //média com a anterior.
    static void GroundUnderCenter(Car& e, TrackCollision& track, int tile, int polygon);
    //$00A3BA: o atrito pela velocidade (a tabela $93925E fixa, a do Formula AT, e não a C27C; no Prototype / 4) e o arrasto extra (+$14).
    static void Friction(Car& e, RaceState& race, PhysicsTables& t);
    //$00A3EA: f06 vai para o alvo f08, subindo no máximo ($899DA4[f04] - f16) / $67 (e AiMaxAccel) e
    //descendo no máximo AiMaxBrake.
    static void Accelerate(Car& e, RaceState& race, PhysicsTables& t);
    //collision_avoidance_speed_calc ($00A470) para um oponente: o ponto 2 adiante na sua linha; o
    //alvo f08 = base + (perfil C280[+$C2 >> 4] x fator do ponto) >> 8 (rodando: 150); na pista
    //(+$55 bit 1), o desvio do carro de trás (+$A6) e a frenagem atrás do da frente (+$A4) ou do
    //jogador ($A6F8); e a integração ($A666).
    static void Drive(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$00A470 de qualquer carro: dos oponentes (Drive, a linha de +$18) e do jogador conduzido
    //pela linha (DriveAlongLine: f92 > 0, a demo, a volta à pista e o piloto automático do fim). O
    //alvo é o ponto 2 adiante e factor o fator de velocidade do ponto atual.
    static void LineDrive(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track, int16_t targetX, int16_t targetZ, int16_t factor);
    //$00A4EC: o carro de trás (+$A6). Perto (Manhattan < 320; ou < 160 sem ser mais lento que ele)
    //e na mesma faixa (lateral +$72 a menos de 64), o rumo é empurrado para longe dele (x 6; x 36 na
    //variante $1C); muito perto (< 112) e virado para o mesmo lado, acompanha metade do rumo dele.
    static void AvoidBehind(Car& e, Car& a1, RaceState& race);
    //$00A582: o carro da frente (+$A4; o jogador se ele estiver até 4 pontos à frente do da frente):
    //sendo mais lento e perto (Manhattan 64..480, lateral até 48), o alvo cai (x 2^((480 - d) >> 6));
    //sendo mais lento ou bem perto, desvia de lado (x 4); muito perto, acompanha o rumo dele.
    static void FollowAhead(Car& e, cs::RefArray<Car>& cars);
    //Fim de $A4EC/$A582: virado para o mesmo lado do outro (diferença de rumo, com o sinal do lado,
    //entre 0 e $1800), metade da diferença.
    static void FollowHeading(Car& e, Car& a1, int d3, bool allowZero);
    //$00A6F8: o jogador como referência (sem carro da frente). Mais lento que ele e perto (Manhattan
    //< 560, lateral até 64, f04 > 100): o alvo cai (x 2^((560 - d) >> 6), não abaixo de 0) e, na
    //mesma faixa, desvia de lado (x 24).
    static void AvoidPlayer(Car& e, Car& a1);
    //$0086FE: o detalhe do desenho de cada oponente pela distância ao jogador (a maior entre x e z):
    //mais de $1000 escondido; até $1000 longe (3); até $2C0 médio (2); até $1C0 médio com as alturas
    //do chão ($8002); até $140 perto ($8001: rodas e pose).
    static void UpdateDrawDetail(RaceState& race);
    static int16_t Abs16(int v);
    //$00AE0A: os 4 cantos de cada carro (a tabela de cantos pelo rumo relativo) contra a caixa fixa
    //em x/z do outro, C8E4..C8F2; o canto k dentro liga o bit k de +$89. Devolve o +$89 do jogador.
    //Na segunda passada o original carrega $AE06 em a2 a cada acerto (e soma $800, como para a página
    //seguinte): os cantos depois de um acerto saem de bytes do código ($B606, $BE06, $C606).
    static inline const std::vector<int8_t> CodeBytes = { 0, -1, 0, 0x10, 0, 3 };
    //$009DE2: para cada posição, compara com todas as seguintes e troca se a seguinte for maior; no
    //empate, desempata pela posição ao longo da direção da pista do primeiro (+$1E, em quadrantes).
    static void Sort(std::vector<int>& order, std::vector<int16_t>& key, cs::RefArray<Car>& cars);
};

struct CarTable
{
    std::string name{};
    std::vector<int> gears{}; //tabela de marchas do carro (RAM $C278 aponta para ela)
    std::vector<int> parameters{}; //14 words copiadas para a RAM $C0E6..$AiMaxBrake (ver CarParameters)
    //Câmeras ($C744 -> 16 transições x 21 quadros x (altura $C054, distância $C056)): índice da
    //transição = vista antiga x 4 + nova; o quadro 1 é a vista de chegada (CameraDirector.cpp).
    std::vector<int> cameraViews{};
    std::vector<int> hitBox{}; //$9305D6: as 8 words da caixa da batida entre carros (RaceState.Collision.HitBox)
};

struct PitStop
{
    //$3C2A: posição do box da largada por pista (x, altura, z), indexada por C8A0 + C89E.
    static inline const std::vector<int16_t> CrewBase = {
        -3696, 2554, -3600,  -3696, 2624, -3600,  -5520, 947, -1200,
        -5888, 2800, 2048,   -5520, 947, -1200,   -3696, 2554, -3600
    };
    //$3C4E: posição de cada mecânico em volta do carro, por tipo de carro: 4 x (dx, dz); o mecânico
    //fica em (x + dx, z - dz), cada um numa roda.
    static inline const std::vector<int16_t> CrewOffset = {
        48, 43, 49, -3, -41, 43, -50, -3,
        52, 33, 53, -13, -45, 33, -54, -13,
        52, 23, 53, -18, -45, 23, -54, -18
    };
    //$A868: vagas do box por pista, 4 x (x, z), indexadas por C8A0 x 4 + fAE x 4 (as 5 pistas da ROM).
    static inline const std::vector<int16_t> BoxSlot = {
        -3696, -3600, -3800, -4000, -3800, -4400, -3800, -4800,
        -3800, -3200, -3800, -4000, -3800, -4800, -3800, -5600,
        -5520, -1200, -5520, -1400, -5520, -1600, -5520, -1800,
        -5888, 2048, -3800, -4000, -3800, -4800, -3800, -5600,
        -3800, -3200, -3800, -4000, -3800, -4800, -3800, -5600
    };
    //$A8C8: deslocamento lateral do alvo na aproximação da vaga, por pista (C89E).
    static inline const std::vector<int16_t> BoxSideOffset = { 256, 128, 128, 128, 128 };
    //$003C7E: cria a equipe (4 objetos em $FF66DC) na posição do box da pista, com o quadro 0.
    static void CreateCrew(RaceState& race);
    static void RemoveCrew(RaceState& race);
    //$00A034: na contagem, o quadro dos mecânicos anda com o contador fB0 (x 0,2333, até 27).
    static void CrewProgress(Car& e, RaceState& race);
    //$003CC4: com a equipe animando (C026 >= 0), as rodas do carro somem enquanto os pneus são
    //trocados (quadros 7..18) e o barulho do box ($BA, PITWORK) sai nos quadros 4 e 22. No cockpit
    //(C04C) só as duas da frente são mexidas; no Formula, as 4. (Os ponteiros dos quadros de cada
    //mecânico, $895B7E + C026 x 16, ficam para a apresentação.)
    static void CrewAnimate(RaceState& race);
    //$00A8F8: o motor com o carro parado. Andando, f74 sai da velocidade e da marcha, como no
    //pipeline normal; parado, f74 segue o acelerador (f0E x 64, +$400 / -$300 por tick, até $3E80),
    //o que faz o motor subir na contagem e no box.
    static void EngineWhileStopped(Car& e, RaceState& race);
    //$00AC3E, nas variantes da largada, do carro preso e normal: o tempo de vida da equipe depois do
    //pit stop (C8AE) e a entrada no box: polígono tipo $0D, corrida não acabada, vaga livre, pit
    //stops sobrando (fAC, 3 na largada) e sem contramão. Gasta um pit stop, ocupa a vaga, cala o
    //próximo jingle de checkpoint (f02 bit 9), passa à variante do box e toca "Pit In" ($90).
    static void PitEntry(Car& e, RaceState& race);
    //Variante $005B6E (C08E): o pit stop. A máquina do box ($A8E0) controla o carro; o resto é o
    //pipeline sem direção do jogador, sem voltas, sem tempo extra e sem o fim do tempo ($6BEA: o
    //relógio para com C30E bit 1).
    static void PitVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$006BEA: o fim de $6C08 sem a checagem do tempo esgotado.
    static void RaceEndNoTimeOver(RaceState& race);
    //$00A8E0: o estado da vaga (C05C[fAE], tabela $A8D0): 1 entrando, 2 parado, 3 saindo.
    static void UpdateBox(Car& e, RaceState& race, PhysicsTables& t);
    //$00ACC0: o letreiro do pit stop pisca (C8AB bit 2 apagado = aceso).
    static void PitSignBlink(RaceState& race);
    //$00A972: entrando no box. O carro vai sozinho até a vaga ($A868), pela distância em z: perto, o
    //alvo é a vaga e a velocidade 32; mais longe, o alvo recua e se afasta para o lado ($A8C8) e a
    //velocidade cresce com a distância (até 200). Direção para o alvo por $A7A0 (até $140 por
    //tick), velocidade aproximada em até +$2F/-$50 por tick. Na vaga (menos de 2 em z), o carro
    //para, alinhado, e a vaga passa a "parado" com 120 ticks.
    static void BoxApproach(Car& e, RaceState& race, PhysicsTables& t);
    //$00AB88: parado na vaga. Os mecânicos andam com o tempo (C026 = (120 - fB0) x 0,2333); no
    //quadro 20 os pneus novos entram (f8A = 0 e o limite de velocidade é refeito, $A1FC). Com fB0 em
    //0, o letreiro apaga e a vaga passa a "saindo". O motor segue o acelerador ($A8F8).
    static void BoxStop(Car& e, RaceState& race, PhysicsTables& t);
    //$00ABCE: saindo. Espera enquanto uma vaga anterior está "entrando" (1) ou uma posterior está
    //no estado 4; senão libera ($AC08): tempo extra (f02 bit 14, mensagem), vaga livre, a equipe
    //some em 60 ticks, variante normal, relógio de volta e "Pit Out" ($91).
    static void BoxRelease(Car& e, RaceState& race);
};

struct PlayerSpeed
{
    //speed_degrade_calc ($00859A)
    static void SpinFrontWheels(Car& e);
    //entity_force_integration_and_speed_calc, entrada principal ($009312)
    static void IntegrateForce(Car& e, RaceState& race, PhysicsTables& t);
    //speed_calc_multiplier_chain ($009458)
    static void ApplySpeedMultipliers(Car& e, RaceState& race, PhysicsTables& t);
    //speed_modifier ($009B32)
    static int16_t SoftGroundDrag(Car& e, RaceState& race);
    //entity_speed_clamp ($009B12)
    static void ClampSpeed(Car& e);
    //$00A1FC (a desmontagem chama de race_state_read; physics_lookup_accessor é a entrada $A200):
    //f0A = limite de velocidade da tabela $88A218, linha C8CA + C30F (soma em byte: tipo x 2 +
    //câmbio), coluna f8A.
    static void UpdateSpeedLimit(Car& e, RaceState& race, PhysicsTables& t);
    //tilt_adjust ($00961E): na verdade o acelerador (+$0E, botão B) e o freio (+$10, botão A).
    static void ThrottleAndBrake(Car& e, RaceState& race);
};

struct PlayerSteering
{
    //Tabela embutida em $0094F4: aceleração da direção por sentido (-1, 0, +1).
    static inline const std::vector<int16_t> SteeringAcceleration = { -24, 0, 24 };
    //steering_input_processing_and_velocity_update ($0094FA)
    static void ReadSteering(Car& e, RaceState& race);
    //Port: o analógico inclinado em parte é um d-pad com teto. A velocidade da direção sobe 24 por tick
    //como no d-pad, mas para em |analog|; acima dele (o analógico voltou um pouco) desce 24 por tick até
    //ele, como o d-pad solto. No fim do curso (127) é igual ao d-pad.
    static void AnalogLimit(RaceState& race, int16_t before, int analog);
    //drift_physics_and_camera_offset_calc ($009688): direção -> rumo, e o fator de curva f76.
    static void TurnCar(Car& e, RaceState& race);
};

struct RaceRanking
{
    //$009CCE: a classificação. Ordena os 16 carros, de maior para menor, pela posição na linha (+$24)
    //(vizinhos: +$A4 = o anterior na lista, o da frente; +$A6 = o seguinte; a lista dá a volta) e
    //por voltas x 256 + posição (o jogador conta as passagens, f2E; os oponentes, f2C): a colocação
    //+$2A (1..16), a do jogador em C304. No fim, o som de passagem ($9D84).
    static void Update(RaceState& race);
    //$009D84..$9DD4: o jogador passou o carro da frente (o antigo +$A4 agora é o +$A6) ou foi passado
    //(o antigo +$A6 agora é o +$A4): com diferença de velocidade acima de $14, o som do motor do
    //outro pela cor (+$C2 >> 4) e pelo tipo de carro ($9DD6). Na pista 4, só se os dois estiverem do
    //mesmo lado do box (bits 1-2 de +$E5).
    static inline const std::vector<uint8_t> PassingSounds =
    {
        0xB3, 0xBB, 0xB3, 0xBC, 0xCC, 0xCD, 0xCC, 0xCE, 0xCF, 0xD0, 0xCF, 0xD1
    };
    static void PassingSound(RaceState& race, int16_t oldAhead, int16_t oldBehind);
};

struct RaceRules
{
    //$D050: tempo inicial em segundos por dificuldade (FDA9: 0 fácil, 1 normal, 2 difícil).
    static inline const std::vector<uint8_t> InitialTime = { 0x50, 0x4B, 0x46 };
    //$81C0: segundos somados a cada checkpoint e volta, 8 por tipo de carro (C8CC x 2), um por pista (C89C).
    static inline const std::vector<uint8_t> ExtraTime = {
        0x0A, 0x0A, 0x0E, 0x0A, 0x12, 0x0A, 0x00, 0x00,
        0x0B, 0x0B, 0x10, 0x0B, 0x14, 0x0B, 0x00, 0x00,
        0x0A, 0x0A, 0x0E, 0x0A, 0x12, 0x0A, 0x00, 0x00 };
    //$8989EE: voz da volta (C8A5) por f2C, no pisca da linha nova ($3204).
    static inline const std::vector<uint8_t> LapVoice = { 0x8A, 0x8A, 0x8B, 0x8C, 0x8D, 0x85, 0x86, 0x87 };
    //$8256: som do locutor por volta (C8A5), tocado com a mensagem do tempo extra.
    static inline const std::vector<uint8_t> LapSound = { 0x85, 0x86, 0x87, 0x88, 0x89, 0x00 };
    //Início da corrida, como a inicialização de $4AFA: relógio e tempo ($D054 -> $D00C), número de
    //voltas ($4B4C), voltas do carro: $CDD2 põe -1 nos 16 carros (d1 = -1 em Big Forest), mas
    //logo depois zera as do jogador ($CDF8: move.l #0,$902C): em Big Forest o jogador larga no box
    //depois da linha e a volta do box já é a volta 1 (cronometrada desde o GO, com o Time Extend 1
    //nos checkpoints, como no vídeo de referência; 5 passagens). fAC = 3 e Position = 1 ($CD04),
    //variante da largada ($CC98). A
    //RAM e a entidade começam zeradas ($CD92), como os objetos recém-criados aqui.
    static void InitRace(Car& e, RaceState& race);
    //A passada do 68000 antes do primeiro tick (trace do BizHawk, quadro 1554): o $37B6
    //(C8E2 += 3, C008 += 1) e também a classificação ($9CCE) com o $5B64 (C304 e C30C passam a 1 nesse
    //quadro; o HUD do tick 1 já mostra "1ST").
    static void FirstPass(Car& e, RaceState& race, PhysicsTables& t);
    //Começo de cada tick, na fase de quadro que roda o jogo ($4D36, antes das entidades): o
    //contador de ticks que a contagem, a largada e as mensagens usam.
    static void CountTick(RaceState& race);
    //$00B09E, chamado a cada quadro (60 por segundo) nas fases do laço da corrida ($4CE2, $4D04,
    //$4D22, $4D82), não por tick. C806/C807/C808 = minutos, segundos e quadros DA VOLTA (o $3272
    //zera a cada passagem pela linha); segundos e quadros
    //contam de $C4 até estourar (60 passos). Cada segundo inteiro tira 1 de C050, fora se o tempo
    //acabou, a corrida terminou (C30E bits 0, 1, 5) ou C30D != 0. Só corre com C30E bit 4 (o GO).
    static void ClockFrame(RaceState& race);
    //Variante $005D08 (C094): o primeiro segundo, antes da contagem. Sem câmera nem acelerador;
    //o carro assenta na pista. Com C8AA = 20, passa ao carro preso (C092) e a contagem começa.
    static void StartVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$003D5A: a cada tick do primeiro segundo das pistas sem box, o painel READY com as
    //luzes apagadas (FF6980) e o poste (FF6990), com as posições e os sprites daqui, e a luz (FF69C0,
    //tipo 9; o sprite da lista é a luz verde, trocado no $3DA6).
    static void StartLights(RaceState& race);
    static constexpr int HudStartLight = 28;
    static constexpr int LightsBoardAt = 0x040268F8, LightsBoardSprite = 0x222F0FBE;
    static constexpr int LightsPostAt = 0x0402C8EC, LightsPostSprite = 0x222F22A2;
    static constexpr int LightRedSprite = 0x222F1D4A, LightGreenSprite = 0x222F29EE, PostGreenSprite = 0x222F1716;
    //$3E52: a música da pista por C89C (Big Forest não passa por aqui: o $82 vem da contagem do box)
    static inline const std::vector<uint8_t> TrackMusic = { 0x83, 0x83, 0x84, 0x99, 0x9E, 0x99 };
    //Variante $005C5A (C092): o carro preso durante a contagem. Sem direção, força nem drift: só o
    //acelerador e o freio ($961E, o motor "acelera" parado) e a contagem. No GO (C30E bit 4), o
    //pipeline normal assume.
    static void HeldVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //Variante $005DE0 (C096): o tempo acabou. O carro para onde está (sem força nem posição) e a
    //sequência do fim ($4084) segue; depois do cenário, a câmera do fim ($30C6, em PlayerTick).
    static void TimeOverVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //Variante $005E38 (C098): as voltas acabaram. O jogo guia o carro sozinho: pad com B (acelera,
    //$C970 = $00100010) e a linha de corrida conduzindo (f92 = 2) a cada tick; depois, o pipeline
    //normal sem o tempo extra, a contagem nem o fim ($6C08).
    static void FinishVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$007F50: voltas e checkpoints pelo índice da linha de corrida (UnusedLineHigh, de 0 a 162 em Big Forest;
    //o box usa índices perto da largada). Um salto de mais de 100 entre dois ticks é a linha de
    //chegada: para trás tira uma passagem (f2E); para a frente soma, e se as passagens alcançam a
    //volta seguinte, a volta fecha. Fora da linha, f28 guarda o maior índice da volta; quando ele
    //avança sobre um polígono com o bit 7 de +$18 (C319: os checkpoints, trechos 55 e 110 em Big
    //Forest), há tempo extra.
    static void LapCheck(Car& e, RaceState& race);
    //$0081D8: com o pedido do $7F50 (f02 bit 14), soma o tempo extra da tabela $81C0 e pede o som do
    //checkpoint ($BF, se não for o da última volta). Depois conta a mensagem (C04E, 80 ticks):
    //FF6960 = 1 a cada 4 ticks (C8AB bit 2) faz o texto piscar; no tick 60, o locutor da volta.
    static void CheckpointTime(Car& e, RaceState& race);
    //$009EC0: a contagem da largada, por fases em C8AC (x 4), com o tempo de cada uma em ticks
    //(C8AA). As fases caem uma na outra no mesmo tick quando o tempo acaba:
    //  $04: zera C8AA; $08: 60 ticks (3 s), mostra "3" (som $C0); $0C: 20 ticks, "2" ($C1);
    //  $10: 20 ticks, "1" ($C2); $14: 20 ticks, "GO" ($C3) e o relógio liga (C30E bit 4);
    //  $18: "GO" pisca 60 ticks (o som $82 da largada no tick 5) e some; $1C: fim.
    //FF6980/FF6988/FF6990 são os slots do HUD (o sinal e as luzes); aqui viram CountdownSign e
    //CountdownBlink para a apresentação. O gerador de números para as luzes ($A034) não é portado.
    static void Countdown(Car& e, RaceState& race);
    //$00A022: nas fases de espera, o letreiro "PIT START" pisca (FF6990 = C8AB bit 2) e os mecânicos
    //andam ($A034).
    static void PitStartBlink(Car& e, RaceState& race);
    //$0031A6 (1 jogador; $337A é o de 2): a linha do tempo de volta, por estados em C305 (x 4).
    //  $04 ($3272): grava a volta no buffer $C200 (C806 = minutos, C807/C808 - $C4 = segundos e
    //       quadros) e zera o relógio; acende a linha f2C - 1 (C258) e o tempo do centro (FF6950 = 3);
    //       ajusta ($B2E4) e escreve ($B422) o tempo do registro f2C - 1 do buffer na linha e no centro;
    //       confere a melhor volta com o long recém-gravado: "BEST LAP" e a fonte de destaque na
    //       linha (C307), senão "LAP TIME" (FF6948); acende FF6940; vai a $0C..$18 (C8AB & 3)
    //  $08..$14 ($31DE): acende e avança; $18..$20 ($322A): apaga e avança (o pisca, enquanto C04E)
    //  $24 ($3204): no 2º ciclo (C308), a voz da volta; volta ao pisca
    //  sem C04E ($3250): a linha fica acesa, a mensagem do centro apaga e C305 = 0
    //A linha f2C - 1 é o endereço FF68D0 + (f2C - 1) x 16, escrito mesmo fora das 5 linhas (como na ROM).
    static void LapHud(Car& e, RaceState& race, PhysicsTables& t);
    //$003250
    static void LapHudEnd(RaceState& race);
    //O tipo da linha C258 (2 = acesa, 0 = apagada).
    static void SetRow(RaceState& race, uint8_t value);
    //$004084: sequência do fim, máquina de estados em C07C (tabela $4094, 13 estados), chamada a cada
    //tick pela variante das voltas cumpridas ($5E38, começa no estado 0) e pela do fim do tempo
    //($5DE0, que começa no 5: RaceEnd põe C07C = $14). As voltas cumpridas passam por todos: "GOAL"
    //e Get Goal ($96), e no estado 4 o carro para (variante do fim do tempo). Daí em diante é igual:
    //silêncio ($F3), o placar (estado 5: a lista do HUD vira RESULT, colocação e tempos, $CA20), "GAME
    //OVER" e a música de Game Over ($95), o placar entra pela direita ($434A, 11 passos), a tela
    //escurece ($4390: o fade de saída $B6DA, 10 ticks) e a corrida termina no estado 12 ($43D0 vai à
    //NAME ENTRY, $88FB98; aqui, com EndSequenceDone, a RaceScene grava o resultado e vai à NAME ENTRY). O
    //"GOAL" e o "GAME OVER" são modelos 3D (registro FF6754: altura, distância e giro em torno do x;
    //desenhados pelo RaceHud). Não feitos aqui: os recordes e as pistas liberadas ($4196..$41E2, gravados
    //no save; os recordes a RaceScene grava pelo RaceResult) e o C802 do $4390.
    static constexpr int EndSequenceDone = 12 * 4;
    static void EndSequence(Car& e, RaceState& race, PhysicsTables& t);
    //$40C8 / $42BA: o registro FF6754 do texto 3D do fim ("GOAL" = 1, "GAME OVER" = 2): longe ($40),
    //abaixo (-32) e girado ($F600); C25C acompanha a distância.
    static void StartEndText(RaceState& race, uint8_t text);
    //$00B1B8, primeiro estado da sequência do fim ($4084, C07C = 0, pelo $40C8): a última volta,
    //que o $7F50 não manda ao $3272 (zera C305 ao fechar a corrida). Vai ao índice f2C do buffer
    //(5 vira 4), com o ajuste fino ($B2EC), à linha do mesmo índice e ao centro ($B422), e conta para
    //a melhor volta (o registro 4 do buffer, C210) só com as 5 voltas: a fonte de destaque passa à
    //última linha (FF6911) e C307 = $50. Antes da melhor volta, o total das 5 linhas ($B260, C260).
    static void FinalLap(Car& e, RaceState& race, PhysicsTables& t);
    //$0043D0, o estado 12 da sequência do fim, antes da NAME ENTRY ($88FB98): sem as 5 voltas (C30E
    //bit 5), o total vira 60'00"000 e a volta incompleta (o registro f2C do buffer, que o $B1B8 gravou)
    //é zerada, para nada entrar no ranking nem na melhor volta: um GAME OVER na 1ª volta não entra no
    //ranking (conferido no BizHawk: A014 = 0).
    static void DiscardUnfinishedRace(Car& e, RaceState& race);
    //$006C08, no fim do pipeline normal e das voltas à pista (JMP depois de $5B64): com o tempo
    //esgotado ou as voltas cumpridas (C30E bits 0 e 5), o relógio para e, nas voltas cumpridas, a
    //variante passa a $5E38. Senão, $6C26: tempo negativo = fim do tempo (bit 0, variante $5DE0).
    static void RaceEnd(RaceState& race);
};

struct InputState
{
    uint8_t Pad{}; //$C971
    uint8_t Shift{}; //$C973 câmbio manual: bit 1 sobe, bit 0 desce
    uint8_t Buttons{}; //$C972 botões extras (bit 2 = X: troca a câmera, $B7E6); com $C973, a
    //  word $C972 que camera_state_selector lê (bit 10 = X)
    uint8_t PadCurrent{}; //$C300 cópia de Pad feita pela direção
    uint8_t PadPrevious{}; //$C301
    int8_t Analog{}; //port, não existe no 32X: o Circle Pad, -127..127 (+ = esquerda,
};

struct SteeringState
{
    int16_t Speed{}; //$C000 velocidade da direção (-127..127)
    int16_t SnapCounter{}; //$C002 quadros seguidos perto do rumo de referência
    int16_t LastDirection{}; //$C006 -1, 0, +1
    int16_t ThrottleLimit{}; //$C0AC tilt_adjust: acelera só se ThrottleLimit >= Car.GuidedTicks
    int16_t CockpitWheel{}; //$C088 direção suavizada para o volante do cockpit ($2B8A)
};

struct PlayerState
{
    uint8_t ManualGearbox{}; //$C30F 0 = AT, != 0 = MT ("surface" na análise)
    uint8_t SoftCorners{}; //$C31A nº de cantos em grama/areia neste tick (speed_modifier)
    uint8_t CenterSurface{}; //$C319 tipo do polígono sob o centro do carro
    uint8_t Sliding{}; //$C31B != 0: Prototype deslizando ($987E): curva e arrasto maiores (a análise: "vento")
    uint8_t Turbo{}; //$C826 multiplicador de turbo
    int16_t DrawHeight = 0x40; //$C0E4 somado à altura do carro no desenho ($3038); $40 na largada ($CCB6)
    //Tipo do carro (0 Formula, 1 Stock Car, 2 Prototype) em três escalas, gravadas juntas em $D1C2:
    //CarType = tipo (a direção acelera menos a favor do drift se != 0; o ricochete usa == 2),
    //CarType2 = tipo x 2 (linha da tabela de limite de velocidade), CarType4 = tipo x 4 (tabelas de longs).
    int16_t CarType{}; //$C8C8
    int16_t CarType2{}; //$C8CA
    int16_t CarType4{}; //$C8CC
    void SetCarType(int typeIndex);
    std::vector<int> Gears{}; //$C278 tabela de marchas do carro
    //$A18E: $C27C aponta para a tabela de atrito por velocidade do tipo de carro e do câmbio (a lista
    //em $A1CA, índice CarType4 x 2 + 4 no MT: Formula AT/MT, Stock Car AT/MT e o Prototype com as do
    //Stock Car). As 4 tabelas ficam seguidas em PhysicsTables.speed, 400 words cada; aqui, o começo.
    //A demo ($A050) fixa a do Formula AT, como a IA dos oponentes ($A3BA).
    static inline const std::vector<int> SpeedTables = { 0, 1, 2, 3, 2, 3 };
    int SpeedTableStart() const { return DemoProfile ? 0 : SpeedTables[CarType2 + (ManualGearbox != 0 ? 1 : 0)] * 400; }
    bool DemoProfile{}; //$C280 = $88A0B4 (PhysicsTables.demoProfile): o $A050 do roteiro
};

struct CollisionScratch
{
    //track_data_extract_033: deslocamento de cada canto do carro para o rumo atual
    //($C02E..$C044, bytes com sinal das 4 páginas da tabela de cantos)
    std::vector<int16_t> CornerX = std::vector<int16_t>(4);
    std::vector<int16_t> CornerZ = std::vector<int16_t>(4);
    //Coordenadas dentro do tile (0..1022) do centro e de cada canto, gravadas pela colisão e
    //usadas pela altura ($C0D0..$C0E2)
    int16_t TileCenterX{}, TileCenterZ{}; //$C0D0, $C0D2
    std::vector<int16_t> TileCornerX = std::vector<int16_t>(4); //$C0D4..
    std::vector<int16_t> TileCornerZ = std::vector<int16_t>(4);
    //O (A4) do original: tile e polígono do centro, -1 = nenhum
    int CenterTile = -1;
    int CenterPolygon = -1;
    //A caixa da batida entre carros ($C8E4; $CCFA: 8 words da tabela $9305D6 do tipo de carro): [0] x mín,
    //[1] z máx, [2] x máx, [3] z mín (os cantos do outro carro); [4..7] x mín, x máx, z mín, z máx (os
    //cantos do jogador).
    std::vector<int16_t> HitBox = std::vector<int16_t>(8);
    //$A000/$A004 ($7AB6): o tile e o polígono em que caiu o ponto lateral do último oponente medido
    //(-1 = nenhum); os pontos seguintes no mesmo tile testam esse polígono antes da lista
    int GroundTile = -1,  GroundPolygon = -1;
};

struct PipelineState
{
    int16_t Current{}; //$C07A
    int16_t Normal = 0x00; //$C08C: $5AB6, pipeline normal
    int16_t PitStop = 0x04; //$C08E: $5B6E, o pit stop no meio da corrida (PitStop.cpp)
    int16_t StoppedReturn = 0x08; //$C090: $5BE0, volta à pista com o carro parado
    int16_t Held = 0x0C; //$C092: $5C5A, carro preso durante a contagem
    int16_t Start = 0x10; //$C094: $5D08, o primeiro segundo da largada (20 ticks)
    int16_t TimeOver = 0x14; //$C096: $5DE0, o tempo acabou
    int16_t End = 0x18; //$C098: $5E38, voltas cumpridas (piloto automático); nela a volta à pista não arma
    int16_t Crash = 0x24; //$C09A: $5BEC, volta à pista depois da batida forte
    int16_t VariantTicks{}; //$C02C ticks restantes da variante de volta à pista
    int16_t OffTrackTicks{}; //$C02A ticks seguidos sem nenhum canto em pista ($7E7A)
    uint8_t ReverseReturn{}; //$C312 != 0: volta à pista mira 2 pontos atrás (nunca ligado aqui)
    int16_t ReturnMode{}; //$C26C == 4: a volta à pista não integra a força
};

struct CameraState
{
    int16_t CockpitMounted{}; //$C04C
    int16_t ReturnToCockpit{}; //$C004
    int16_t RequestedView{}; //$C048
    uint8_t ViewX4{}; //$C302 vista atual x 4 (a da câmera, que segue RequestedView por transição)
    uint8_t CycleDown{}; //$C311 ciclo com um botão: 0 = subindo (0, 1, 2, 3), 1 = descendo
    uint8_t Transitioning{}; //$C064 != 0: transição em andamento
    uint8_t TransitionIndex{}; //$C065 transição em bytes: antiga x 16 + nova x 4
    uint8_t TransitionFrames{}; //$C303 quadros restantes da transição (20 a 1)
    std::vector<uint16_t> ViewTicks = std::vector<uint16_t>(4); //$C0A2 ticks em cada vista ($B77C); a NAME ENTRY grava a mais usada
    uint8_t SixButtons{}; //$C314 != 0: controle de 6 botões (X/Y/Z/C escolhem a vista direto)
    uint8_t HighView{}; //$C31C != 0: chegou à vista 3; com SurfaceFlags bit 3, o carro não é desenhado
    int16_t Height{}, Distance{}; //$C054, $C056 deslocamento da câmera (1/256 de unidade)
    int16_t Pitch = 0xC0, Heading{}, Roll{}; //$C0C8, $C0CA, $C0CC somados aos ângulos
};

struct ScreenState
{
    int16_t ViewTop = 0x10,  ViewBottom = 0xCF; //$FF60C8, $FF60CA linhas do 3D (de 224); -1 = sem 3D
    int16_t Focus = 0x100; //$FF60CC distância da projeção ($100 = a da corrida)
    int16_t Horizon = 112; //$FF60CE centro vertical da projeção (112 + Replay.Zoom)
    int16_t Sky = ((int16_t)0xFEC0); //$FF8000 0 = céu apagado ($9064)
    int16_t SkyLine{}; //$C882 deslocamento vertical do céu ($9064, -16..8)
    //Rolagem horizontal do céu (plano B do Mega Drive), em pixels: $9040 a cada tick. 1024 = uma volta.
    int16_t SkyScroll{}; //$C8002
    //Fades ($B684 entrada, ModeFlags bit 6; $B6DA saída, bit 7): um passo a cada FadeRate ticks, 10 passos;
    //Fade é o valor que o SH2 recebe (entrada: -1..-8, -8, $80; saída: 1..8, 8, 0).
    uint8_t FadeRate{}, FadeWait{}, FadeStep{}; //$C809, $C80A, $C825
    int8_t Fade = ((int8_t)0x80); //$FF60D5
};

struct SoundState
{
    uint8_t Request{}; //$C8A4 último comando de som ($B0 batida, $B2 grama, $B5 raspão)
    uint8_t Mailbox{}; //$C8A5 caixa das músicas ($81..$9E) e do motor ($A0..$AF)
    uint8_t PriorityMailbox{}; //$C822 caixa de prioridade alta (silêncio, troca de modo)
    uint8_t LastSfx{}, LastMusic{}; //$C8A6, $C8A7 último efeito / última música mandados ao driver
    uint8_t SquealTimer{}; //$C8A2 ticks até esquecer o último efeito ($85C4)
    uint8_t EngineVariant{}; //$C823 1 = motor na variante de superfície (SurfaceFlags bit 4)
    uint8_t EngineLevel{}, EngineLevel2{}; //$C827, $C828 níveis do motor ($21EE; o volume do driver)
    int16_t EngineFrequency{}; //$C8760 frequência do motor do jogador ($232E): $1A5E = marcha lenta
    uint8_t Direct{}; //$C850A comando escrito direto na caixa do driver: $9D no START
};

struct ClockState
{
    int16_t TimeLeft{}; //$C050 tempo restante em segundos (a análise: "scroll_state")
    //Relógio da VOLTA ($31A6): zera a cada passagem; segundos e quadros de $C4 a $FF
    uint8_t Minutes{}, Seconds{}, Frames{}; //$C806, $C807, $C808
    uint8_t Stopped{}; //$C30D != 0: o tempo não desce (nunca ligado aqui)
};

struct RulesState
{
    uint8_t TotalLaps{}; //$C310 voltas da corrida (5)
    uint8_t Flags{}; //$C30E bit 0 = acabou o tempo, bit 4 = relógio correndo, bit 5 = voltas cumpridas
    int16_t PhaseTicks{}; //$C8AA ticks da fase atual (contagem, largada); zerado no tempo extra
    int16_t Countdown{}; //$C8AC fase da contagem x 4 ($9EC0); 0 = parada
    uint8_t Starting{}; //$C800 1 durante a variante da largada
    int16_t ExtraTimeMessage{}; //$C04E ticks da mensagem do tempo extra (80)
    uint8_t LapHud{}; //$C305 4 = volta fechada (a animação do HUD de volta, $337A, não é portada)
    int16_t EndSequence{}; //$C07C fase da sequência do fim ($4084) x 4; $14 no fim do tempo
    int16_t HudSlide{}; //$C084 passos da saída do HUD no fim ($434A, até 11)
    uint8_t Position{}; //$C304 colocação do jogador (1..16), $9CCE
    //A colocação do HUD ($B522: "POSITION 7TH/16"): cópia de Position no fim das variantes normal, de
    //volta à pista, do box, do carro preso e da largada; no fim do tempo e no fim das voltas fica
    //parada (a colocação com que o jogador terminou). Zerada com Position na preparação ($5858).
    uint8_t DisplayPosition{}; //$C30C
};

struct HudState
{
    //A lista de sprites do HUD ($FF6800, 32 x 16 bytes), como na RAM
    std::vector<uint8_t> Sprites = std::vector<uint8_t>(HudList::HudRecords * HudList::HudRecordBytes);
    int16_t Needle = 0x800; //$FF674C ângulo do ponteiro do conta-giros ($B02C)
    int16_t NeedleY = -1; //$FF6744 altura do ponteiro ($CAA0 a troca no Time Attack; -1 = a do tipo de carro, $CB02)
    //Registros 3D que o placar do fim apaga ($CA20): o mapa ($FF672C, $CBCA) e o ponteiro do
    //conta-giros ($FF6740, $CAD0). 1 = desenhado.
    int16_t MapShown = 1,  NeedleShown = 1;
    //Do port: a lista $FF6800 é o placar do fim ($CA20); a apresentação a desenha inteira na tela de cima
    //(no original é a mesma tela).
    bool ResultBoard{};
    uint8_t ExtraTimeMessage{}; //$FF6960 mensagem do tempo extra visível
    uint8_t PitStart{}; //$FF6990 letreiro "PIT START" aceso (pisca na contagem)
    uint8_t CountdownSign{}; //sinal da contagem (0 nada, 3, 2, 1, 4 = GO)
    uint8_t CountdownBlink{}; //  e se aparece neste tick
    uint8_t PitSign{}; //$FF6970 letreiro do pit stop aceso (pisca)
    //Texto 3D do fim ($FF6754, desenhado pelo SH2 em $06001E7E): 0 nenhum, 1 "GOAL" ($2229660C),
    //2 "GAME OVER" ($22295ADE); +4 altura, +6 distância (a cópia de $C25C, de $40 a $100, 8 por tick) e
    //+8 giro em torno do eixo x ($2000 = volta; de $F600 a $2000, $1C0 por tick).
    uint8_t EndSprite{}; //$FF6754
    int16_t EndSpriteScale{}; //$C25C
    int16_t EndY{}, EndZ{}, EndAngle{}; //$FF6758, $FF675A, $FF675C
    uint8_t Blink{}; //$C967 pisca do REPLAY e da volta atual ($B5CA)
    int BestRowHighlight = -1; //$C960 a linha do HUD da melhor volta ($D0F6), fica vermelha
};

struct PitState
{
    //Estado do box de cada carro (índice Car.PitSlot): 0 = normal; 1, 2, 3 = entrando/parado/saindo
    //($A972, $AB88, $ABCE). Com 1, o câmbio fica automático ($9182).
    std::vector<int16_t> Slots = std::vector<int16_t>(16); //$C05C
    int16_t CrewFrame = -1; //$C026 quadro da animação dos mecânicos (0..27; -1 = nenhum)
    int16_t CrewTimer{}; //$C8AE ticks até os mecânicos sumirem depois do pit stop
    //Os 4 mecânicos ($FF66DC, $14 bytes cada): ativo e posição
    std::vector<bool> CrewActive = std::vector<bool>(4);
    std::vector<int16_t> CrewX = std::vector<int16_t>(4),  CrewY = std::vector<int16_t>(4),  CrewZ = std::vector<int16_t>(4);
    uint8_t Wheels = 0x0F; //$FF6128 as 4 rodas do carro à vista (bit por roda; somem enquanto os pneus são trocados)
};

struct EffectsState
{
    int16_t Smoke = -1,  Sparks = -1,  Exhaust = -1; //$C00C, $C012, $C018
    int16_t GrassLeft = -1,  GrassRight = -1; //$C01E, $C024
    int16_t DirtLeft = -1,  DirtRight = -1; //$C00E, $C010
    //x dos dois registros da fumaça ($FF617A, $FF618E), em 1/256 de unidade de mundo: só o Stock Car
    //grava, a cada tick ($99AA -> $9B04: $B5, ou $B5 -+ $7F derrapando); -1 = o da tabela $8955CC.
    int16_t SmokeX = -1,  SmokeMirrorX = -1;
};

struct TimeAttackState
{
    int Split1{}, Split2{}; //$C270, $C274
    int SplitShown{}, SplitOther{}; //$A000, $A004
    cs::Shared<uint8_t> Best; //$FDAA (aponta para o RecordBook::TimeAttack)
    uint8_t ManualGearbox{}; //$FEAA o câmbio do Time Attack: o $6840 o põe em Player.ManualGearbox a cada tick
    bool Done{}; //o $47E4 rodou: o laço passa à TA RESULT ($88FB98)
};

struct DemoState
{
    int ScriptStart{}; //primeiro registro do roteiro da pista (PhysicsTables.demoScriptStart)
    int16_t Record{}; //$C082 registro atual do roteiro da câmera ($BC40)
    int16_t Ticks{}; //$C084 ticks restantes do registro (passa de 0 a -1: o próximo)
    uint8_t ScriptEnd{}; //$C308 1: o roteiro chegou ao comando $10
    int16_t Exit{}; //$C080 saída ($BAD4): 0 rodando, 1 fim do roteiro, 2 START
    int16_t CameraX{}; //$C086 deslocamento lateral da câmera (registro CAMERA +$02)
    int16_t CameraPitch{}, CameraHeading{}, CameraRoll{}; //$C0AE, $C0B0, $C0B2 somados aos ângulos da câmera ($3126)
    int16_t Blink{}; //$A0E8 contador do pisca do "PRESS START BUTTON" (bit 3)
    int16_t Curtain{}; //$A0F0 passo das faixas fechando ($BDD6): 0 abertas, 12 o logo inteiro
    int16_t CurtainLine{}; //$A0E6 linha do 3D abaixo da faixa de cima (16 + $BE50[passo])
    int16_t ExitFrames{}; //$A0F4 quadros de espera depois do START
    uint8_t PressStart{}; //$FF6830 1: "PRESS START BUTTON" aceso neste tick
    uint8_t BigLogo{}; //$FF6850 9: o "V.R." grande desenhado no lugar do 3D (extra 1)
    uint8_t CurtainDrawn{}; //$FF6860 != 0: as duas metades do logo desenhadas nas faixas ($B e $C)
    uint8_t Finished{}; //o $BAD4 terminou: 1 volta ao título (gira pista e carro), 2 menu
};

struct ReplayState
{
    bool Active{};
    uint8_t PadHeld{}, PadPressed{}; //$C86C, $C86D o pad de verdade (segurados, apertos): o diretor o lê
    uint8_t Director{}; //$C313 0 câmera livre (A/C), 1 sem câmera de TV, 2 o outro conjunto (B),
    //  3 sem céu, 4 repete a câmera CameraIndex
    int16_t FixedX{}, FixedY{}, FixedZ{}; //$C0BA, $C0BC, $C0BE a câmera de TV (0 em x = presa ao carro)
    int16_t FixedPitch{}, FixedHeading{}, FixedRoll{}; //$C0C0, $C0C2, $C0C4 ângulos x 8 (>> 3 no registro)
    int16_t Zoom{}; //$C0C6 +12 do registro: soma 2 x em Screen.Focus e muda Screen.Horizon
    int16_t PreviousPitch{}, PreviousHeading{}, PreviousRoll{}; //$C100, $C102, $C104 os anteriores, para a média ($8DC0)
    int CameraIndex = -1; //$C288 índice do registro atual (PhysicsTables.replayCameras)
    int16_t Height{}, Distance{}; //$C892, $C894
    int16_t FreePitch{}, FreeHeight{}, FreeDistance{}, FreeStep{}; //$C8D4, $C8D6, $C8D8, $C8E0 a câmera livre
    int16_t ChasePitch{}, ChaseHeight{}, ChaseDistance{}; //$C8DA, $C8DC, $C8DE sem câmera de TV
    //Diferente do original: a câmera do replay escolhida por botão
    //(InstantReplay.ReplayTv/ReplayRace/ReplayTop); o original só alterna TV e livre com A ou C.
    uint8_t View{};
    bool NextView{}; //o X apertado no tick: a próxima vista da corrida
    bool MusicFade{}; //$2066 no fim: a música sai
    bool Done{}; //$44A6: volta ao RESULT
};

struct RankingRow
{
    int16_t Reveal{};
    uint8_t Rank{}, View{};
    std::vector<uint8_t> Name = std::vector<uint8_t>(3);
    uint8_t Minutes{}, Seconds10{}, Seconds1{}, Millis100{}, Millis10{}, Millis1{};
};

struct CarParameters
{
    int16_t SpeedFactor{}; //$C0E6 multiplica a velocidade de atrito (>> 8)
    int16_t MaxTurnFactor{}; //$C0E8 teto de Car.TurnFactor
    int16_t MaxForce{}; //$C0EA acima disto o grip cai
    int16_t MinForce{}; //$C0EC força mínima = -MinForce
    //Words 4..8: drift lateral dos tipos 1 e 2 ($99AA/$987E)
    int16_t DriftDivisor{}; //$C0EE divide a deriva (Lean) que entra no drift
    int16_t SlideThreshold{}; //$C0F0 acima disto o carro "desliza" (Player.Sliding)
    int16_t SpinThreshold{}; //$C0F2 passando disto, pede uma rodada
    int16_t DriftDecay{}; //$C0F4 decaimento do drift (Drift x DriftDecay >> 8)
    int16_t DriftCounterSteer{}; //$C0F6 o rumo gira contra o drift (Drift x DriftCounterSteer >> 8)
    int16_t ContactPushSpeed{}; //$C8CE word 9: na batida entre carros, diferença de Speed até a qual só empurra ($ACD4)
    int16_t ContactSpinSpeed{}; //$C8D0 word 10: acima disto (Speed do jogador - do outro) só o outro roda
    int16_t GrassDriftLimit{}; //$C8D2 word 11: drift acima disto na grama pede rodada
    int16_t AiMaxAccel{}, AiMaxBrake{}; //$C0F8, $C0FA words 12 e 13: aceleração máxima e frenagem máxima da IA por tick ($A3EA)
    std::vector<int16_t> All{}; //as 14, para os campos ainda não portados
    CarParameters(std::vector<int>& values);
    CarParameters() = default; //o membro existe vazio (no C# seria null)
};

struct RaceTick
{
    //Despacho do jogador ($5986, lido na ROM): C07A é o offset da variante na tabela $599C. Antes
    //dele, $5970 escolhe a linha de corrida (+$18): a do box se o polígono sob o centro tem os
    //bits 1-2. O bit 3 de $C80E troca de tabela (outro modo de jogo, não portado).
    static void Tick(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    static void PlayerTick(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //Largada. Os valores iniciais vêm da inicialização do jogador ($CCB6..$CD4A, lida na ROM). A
    //colisão roda parada uma vez (cada passada faz a média da altura com a anterior; o carro termina de
    //assentar nos primeiros ticks: com 1 bate com o trace do BizHawk em Big Forest e em Bay Bridge, onde a
    //altura da tabela do grid fica 11 abaixo do chão),
    //e o trecho, a direção da pista e o desvio lateral são preenchidos antes do primeiro tick, para
    //o primeiro quadro já sair certo. Sai no pipeline normal (carro livre);
    //a corrida com contagem chama InitRace depois (RaceRules.cpp).
    static constexpr int StartSettlePasses = 1;
    static void PrepareStart(Car& e, RaceState& race, TrackCollision& track);
    //Pipeline normal do jogador ($005AB6), conferido na ROM chamada a chamada. As que faltam ficam
    //nos comentários, no lugar em que rodam.
    static void NormalVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //A parte final dos pipelines ($005B10, para onde as variantes de volta à pista também pulam).
    static void Tail(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
};

struct RecordBook
{
    static constexpr int RecordBytes = 8;
    static constexpr int Records = 20; //por tipo e pista
    static constexpr int Tracks = 6;
    static constexpr int Types = 3;
    static constexpr int TrackBytes = Records * RecordBytes; //$A0
    static constexpr int TypeBytes = Tracks * TrackBytes; //$3C0
    static constexpr int BestTypeBytes = Tracks * RecordBytes; //48
    static constexpr int RankingBytes = Types * TypeBytes; //$B40
    static constexpr int BestLapBytes = Types * BestTypeBytes; //$90
    static constexpr int NoTime = 0x60000000; //tempo estourado (60'00"000)
    static constexpr int TimeAttackEntryBytes = 12; //melhor volta, parcial 1, parcial 2
    static constexpr int TimeAttackTrackBytes = Types * TimeAttackEntryBytes; //36
    static constexpr int TimeAttackBytes = Tracks * TimeAttackTrackBytes; //216
    std::vector<uint8_t> Ranking = std::vector<uint8_t>(RankingBytes); //$EF08
    std::vector<uint8_t> BestLaps = std::vector<uint8_t>(BestLapBytes); //$FA48
    std::vector<uint8_t> TimeAttack = std::vector<uint8_t>(TimeAttackBytes); //FDAA
    //O resultado da última corrida ($88FB98).
    uint8_t NewRecordFlags{}; //$A014 bit 0: entrou no ranking; bit 1: melhor volta
    int NewRankingIndex = -1; //$A018 o recorde novo em Ranking
    int NewBestLapIndex = -1; //$A01C o recorde da melhor volta em BestLaps
    uint8_t MostUsedView{}; //$A021 a vista mais usada na corrida
    int16_t NewRank{}; //$A022 0..19
    int ResultTotal{}; //$A032 o TOTAL do RESULT ($C260, ou a soma das voltas)
    //A corrida, para a NAME ENTRY e o RESULT (no original, a RAM da corrida continua lá).
    bool HasRace{};
    int Type{}, Track{}; //FEB1, FEA5
    std::vector<int> Laps = std::vector<int>(LapSlots); //C200: as voltas (0 = não feita)
    int RaceBest = NoBest; //$C254 a melhor volta da corrida
    int TimeAttackLaps{}; //C310 de uma corrida do Time Attack (C80E bit 5; 0 = não é): a TA RESULT
    static constexpr int LapSlots = 20;
    static constexpr int NoBest = 0x61000000;
    RecordBook(PhysicsTables& t);
    //$D0CC / $8334 / $366A: a entrada do Time Attack (C89C << 5 + C8A0 + C8C8 << 3 + C8CC).
    static int TimeAttackOffset(int type, int track);
    static int RankingOffset(int type, int track);
    static int BestLapOffset(int type, int track);
    static int ReadLong(std::vector<uint8_t>& data, int offset);
    static void WriteLong(std::vector<uint8_t>& data, int offset, int value);
    //Os longs, na ordem da RAM, para o save.
    static std::vector<int> ToLongs(std::vector<uint8_t>& data);
    //O inverso; um save de tamanho diferente é ignorado (fica o que já estava).
    static void FromLongs(std::vector<int>& longs, std::vector<uint8_t>& data);
    //$88FFDE: na instalação da NAME ENTRY, os nomes dos recordes novos viram 3 espaços.
    void ClearNames();
    static void SetName(std::vector<uint8_t>& data, int offset, uint8_t a, uint8_t b, uint8_t c);
    RecordBook() = default; //o membro existe vazio (no C# seria null)
};

struct ResultSheet
{
    static constexpr int Blank = ((int)0xCCCC0CCC);
    static constexpr int ShownRows = 5; //a janela do quadro ($4010038, 80 linhas)
    std::vector<int> Rows = std::vector<int>(RecordBook::LapSlots);
    int Total{}; //$A046
    bool NoFifthLap{}; //$A042
    int RedRow = -1; //a linha pintada de vermelho ($890DEE), -1 = nenhuma
    int BestLapRow = -1; //a linha do "BEST LAP!" (A01E / $D80), -1 = sem melhor volta
    bool TimeAttack{}; //C80E bit 5: a TA RESULT
    int ScrollLimit{}; //$A02A a rolagem máxima, em linhas de pixel (/ $D8)
    ResultSheet(RecordBook& book);
    ResultSheet() = default; //o membro existe vazio (no C# seria null)
};

struct SceneryAnimation
{
    static constexpr int SceneryInts = 10; //PhysicsTables.sceneryBigForest: base e peça, 5 cada
    static constexpr int SceneryRange = 0xC80; //200 unidades em x e z
    static constexpr int SceneryHeightRange = 0x1400;
    static constexpr int BannersPerTrack = 3;
    static constexpr int BannerInts = 6; //PhysicsTables.bannerTable: x, altura, z, rumo, largura, tipo
    static constexpr int BannerFrames = 6;
    static constexpr int BannerCounter = 12; //C008: 0..11, quadro = C008 >> 1 (2 ticks por quadro)
    //$0037B6: as faixas e depois o cenário da pista ($383A, por C8A0).
    static void Tick(Car& e, RaceState& race, PhysicsTables& t);
    //$0037B6..$003838: a primeira das 3 faixas da pista a até $C80 em x e z (sem teste de altura) vai
    //para FF659C com a flag 1 (hle.c: posição, rumo e a largura / 256 só no x local). C008 só avança
    //com uma faixa no alcance: fora dele, o pano fica parado no quadro em que estava.
    static void BannerTick(Car& e, RaceState& race, PhysicsTables& t);
    //$00385E. C80F (2 jogadores) desligaria tudo; aqui é sempre 0.
    static void BigForestScenery(Car& e, RaceState& race, PhysicsTables& t);
    //$00395C: a primeira das 4 barreiras listradas a até $C80 em x e z e $300 na altura
    //($39EC) vai para FF65B0 com a flag 1; C80F (2 jogadores) pararia aqui. O moinho ($38C0, como a
    //roda-gigante, em FF65D8/FF65EC) gira as pás $1E por tick (C8E2) e, com ele no alcance, a torre
    //vai para FF65C4.
    static constexpr int BarrierInts = 5;
    static constexpr int BayBridgeBarriers = 4;
    static constexpr int BarrierHeightRange = 0x300;
    static constexpr int TowerAt = BayBridgeBarriers * BarrierInts, WindmillAt = TowerAt + BarrierInts;
    static constexpr int16_t WindmillStep = 0x1E;
    static void BayBridgeScenery(Car& e, RaceState& race, PhysicsTables& t);
    //$003AAA (Highland): a estátua gira $3C por tick (C8E2). O rumo vai para o registro sempre,
    //mesmo fora do alcance; o teste é x, altura ($1400) e z, e no alcance vêm a flag 1 e o resto. O quarto
    //word da tabela (0) vai para o +$C, e não para o rumo como em SetSingle. C80F (2 jogadores) não existe aqui.
    static constexpr int16_t StatueStep = 0x3C;
    static void HighlandScenery(Car& e, RaceState& race, PhysicsTables& t);
    //Flag 1 (objeto sozinho): x, altura, z, rumo e +$E.
    static void SetSingle(SceneryRecord& r, std::vector<int>& data, int a);
    //$0038C0: com o jogador a até $C80 em x e z e $1400 na altura, base e peça com a flag 2 (a peça
    //desenhada relativa à base, hle.c). A rolagem da peça (+$20) já foi escrita.
    static bool PlaceScenery(Car& e, std::vector<int>& data, int a1, SceneryRecord& root, SceneryRecord& piece);
};

struct SceneryRecord
{
    int16_t Flag{}, X{}, Y{}, Z{}, AY{}, AZ{}, Extra{};
    int Frame{};
};

struct SoundMailbox
{
    //$4CB8: comando do motor por tipo de carro (Formula, Stock Car, Prototype), mandado na largada.
    static inline const std::vector<uint8_t> EngineStart = { 0xA2, 0xA0, 0xA1 };
    //$232A: variante do som do motor com fE5 bit 4 (superfície especial; não há em Big Forest).
    static inline const std::vector<uint8_t> EngineSurface = { 0xAF, 0xAD, 0xAE };
    static constexpr int16_t EngineIdle = 0x1A5E; //frequência mínima do motor (marcha lenta)
    //Largada ($4C42): o motor começa (C8A5, se C80B bit 0 estiver limpo) e $21EE põe os níveis.
    static void InitSound(RaceState& race);
    //Um quadro do laço da corrida: devolve o comando mandado ao driver (0 = nenhum). frame = fase do
    //tick na RaceScene (0 = o quadro do tick, antes dele; o original roda o jogo na fase 2, depois do
    //envio de C822, e manda C8A4 e C8A5 nos dois quadros seguintes).
    static uint8_t SoundFrame(RaceState& race, int frame);
    //$00232E, a cada quadro: frequência do motor do jogador (o campo de frequência de um canal de
    //efeito do driver, $8790 -> $8760) pela velocidade bruta f74, com a fórmula de cada carro, média
    //com o valor anterior, mínimo $1A5E e teto por carro; parado no mesmo valor, sorteia 0..15 a menos
    //(o zumbido do limitador). Com fE5 bit 4 o som do motor troca de variante (C823).
    static void EngineFrame(Car& e, RaceState& race);
    //$00496E: gerador do jogo. Semente $EF00 (0 vira $2A6D365A); x 41; devolve a soma das duas
    //metades de 16 bits, e a semente nova é (soma << 16) | metade baixa.
    static int Random(RaceState& race);
    //tire_squeal_check ($0085C4), passo 3 do pipeline normal: com o drift |f94| acima de $20 o chiado
    //começa ($BD; C8A2 conta 32 ticks e então esquece o último efeito mandado, para o chiado poder
    //recomeçar); com |f94| <= $10 e o chiado tocando (último efeito mandado = $BD), ele para ($C8).
    //O $BD é um efeito de duração fixa (SLIP2, ~1,3 s), não um loop: depois dos 32 ticks o $C8 já
    //não sai, e é o fim do próprio som que o encerra.
    static void TireSqueal(Car& e, RaceState& race);
};

struct TimeAttackRules
{
    static constexpr uint8_t TimeAttackMode = 0x20; //C80E bit 5
    static constexpr int TimeAttackLaps = 20; //$B25E: o total soma as 20 linhas do buffer
    static constexpr int16_t TimeAttackCrash = 0x1C; //C09A em $8997FC (d0 = 16 em $CC74)
    static constexpr int FastestLapSprite = 0x222E0508; //$368C
    static constexpr int HudFastest = 14, HudSplit = 15;
    static constexpr uint8_t FastestLapVoice = 0x97; //$3574
    static constexpr int NoSplit = ((int)0xDDDD0DDD); //$835C: a parcial estourada (dígitos apagados)
    static constexpr uint8_t SlowerGlyph = 12, FasterGlyph = 13, EqualGlyph = 14; //+, - e ± ($8334)
    //$B36E: a base do ajuste fino das duas parciais por pista (como $B2D8 para a volta).
    static inline const std::vector<int16_t> SplitAdjust = {
        0xD0, 0xC0, 0x90, 0x90, 0xA0, 0x100, 0x80, 0x80, 0xE0, 0xD0, 0x100, 0x100 };
    //$CAA0: a altura do ponteiro do conta-giros no Time Attack (FF6744), Formula e os outros.
    static constexpr int16_t NeedleYFormula = 0x4E, NeedleYOthers = 0x50;
    static bool IsActive(RaceState& race);
    //A parte da preparação $885100 que difere da corrida ($4AFA), antes de InitHud: o modo (C80E bit 5),
    //a variante da batida ($CC74 com d0 = 16), as voltas (C310 = C81A, $D44C[FEA8]), o câmbio do Time
    //Attack (FEAA) e as melhores voltas (FDAA). O jogador fica sozinho na lista dos carros, com os vizinhos
    //e a caixa da batida de $CC88/$CCFA (na corrida, InitOpponents).
    static void Init(Car& e, RaceState& race, PhysicsTables& t, int laps, std::vector<uint8_t>& best);
    //Depois de InitHud (que já copiou a lista $899300): $D0CC, o FASTEST LAP do FDAA no registro 14;
    //$D450, o "/N" das voltas no registro 2 (o painel LAPS); $CAA0, a altura do ponteiro.
    static void InitHud(RaceState& race, PhysicsTables& t, int lapChoice);
    //A passada da preparação ($523E chama o $6840 uma vez, com a variante da largada e C8AA = 0): só o
    //cenário ($37B6) muda algo que o primeiro tick não refaz (como o FirstPass da corrida, sem a
    //classificação, que o Time Attack não tem).
    static void FirstPass(Car& e, RaceState& race, PhysicsTables& t);
    //O tick ($53xx, a fase 2 do laço $885308): o HUD ($B11A, $B504, $B5A4; $B02C e $B632 da fase 0),
    //C8AA, o jogador ($6840) e os fades.
    static void Tick(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$B11A: o relógio da volta sempre no registro 13 (sem olhar C30E); $B504: a velocidade; $B5A4: a volta
    //atual (f2C + 1, registro 9) até as voltas acabarem; $B02C, $B632: o ponteiro e a marcha.
    static void HudFrame(Car& e, RaceState& race, PhysicsTables& t);
    //$006840: fAC = 2 a cada tick (o box sempre liberado), o câmbio do Time Attack de volta (a variante
    //das voltas cumpridas o zera), C26C pela variante ($6BBE), a linha do box (+$18) e a variante; depois
    //o que todas fazem.
    static void PlayerTick(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$0068C8: o pipeline normal, sem a classificação, os oponentes, a batida entre carros, o tempo extra
    //e o HUD da volta da corrida (que vão para o fim do $6840 nas versões do Time Attack).
    static void NormalVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$006ACC: o pit stop, sem a direção do jogador.
    static void PitVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$00694A: a volta à pista depois da batida forte (e, pelo $693E, com o carro parado): o controle
    //anulado ($4A0C), a força só fora da volta parada (C26C != 4) e, acabados os ticks (C02C), o
    //pipeline normal.
    static void ReturnVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$0069D0: o carro preso na contagem; no GO (C30E bit 4), o pipeline normal.
    static void HeldVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$006A3A: o primeiro segundo, como $5D08: a equipe do box (Big Forest) ou as luzes, e com C8AA = 20
    //o carro preso e a contagem.
    static void StartVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$006B04: as voltas cumpridas. O jogo acelera (C970 = $00100010) no câmbio automático e a linha de
    //corrida conduz (f92 = 2); a sequência do fim ($476A) e $3116 (C0B0 += $40, que a câmera da corrida
    //não lê).
    static void FinishVariant(Car& e, RaceState& race, PhysicsTables& t, TrackCollision& track);
    //$00476A: a sequência do fim do Time Attack (C07C), com a câmera perto (C048 = 1):
    //  0: o total das 20 linhas ($B25E, C260);
    //  1: 40 ticks depois, o fade de saída (um passo por tick);
    //  2: no fim do fade, silêncio ($F3);
    //  3: sem as voltas cumpridas, o total estourado; a TA RESULT ($88FB98; aqui, TimeAttackDone).
    static void EndSequence(RaceState& race);
    //$00825C: as parciais. Com o pedido do $7F50 (f02 bit 14; no Time Attack em cada checkpoint e em cada
    //volta), pelo tipo do polígono (C319 bits 6-7): o 1º checkpoint ($82FA) e o 2º ($8318) medem o
    //relógio da volta (C270, C274, com o ajuste fino da pista, $B386) e comparam com a parcial do recorde
    //($8334): a fonte (+1) e o sinal (+8) do registro 15 e os dígitos da diferença (+9..+15, $839A). Na
    //linha (bits 6-7 = 0 ou 1) só os dígitos são reescritos, com a fonte = o índice e o sinal de antes.
    //Depois, enquanto C04E conta (80 ticks), o registro 15 pisca (3 com C8AB bit 2 apagado) se o HUD da
    //volta (C305) está parado; no fim, apaga.
    static void Splits(Car& e, RaceState& race, PhysicsTables& t);
    //$B386: a base do ajuste fino da parcial (0 ou 1) da pista.
    static int SplitBase(RaceState& race, int split);
    //$008334: a parcial contra a do recorde (FDAA + 4 ou + 8): estourada, os traços (fonte 1); mais
    //rápida, a diferença com "-" (fonte 2); igual, zero com "±" (fonte 0); mais lenta, com "+" (fonte 1).
    //A000 é o mostrado, A004 o outro ($B478 faz A000 - A004).
    static void CompareSplit(Car& e, RaceState& race, int split, int offset, int& font, int& sign);
    //Um long do FDAA da pista e do carro (0 a melhor volta, 4 e 8 as parciais).
    static int BestTime(RaceState& race, int offset);
    //$0034E8: o HUD da volta do Time Attack, por estados em C305 (x 4):
    //  $04 ($35B4): a volta fecha: o tempo no buffer C200 (C076) e o relógio zera; o ajuste fino ($B2E4);
    //       os dígitos no registro 13 e no centro (21, aceso); LAP TIME, ou BEST LAP se é a melhor da
    //       corrida (C254, C307), ou FASTEST LAP se é também a melhor do FDAA (que recebe a volta e as
    //       parciais; o registro 14 a copia); a mensagem (20) acende; vai a $0C..$18 (C8AB & 3) ou, nas
    //       voltas cumpridas, a $2C (tudo aceso até o fim). C308 = 2 só na penúltima volta.
    //  $08..$14 ($3524): acende e avança; $18..$20 ($3580): apaga e avança (o pisca, enquanto C04E)
    //  $24 ($3540): no 1º ciclo (no 2º na penúltima volta), a voz da volta ($8989EE[f2C]; $97, "fastest
    //       lap", com o FASTEST LAP); volta ao pisca
    //  sem C04E ($359C): a mensagem e o tempo do centro apagam e C305 = 0
    static void LapHud(Car& e, RaceState& race, PhysicsTables& t);
    //$00359C
    static void LapHudEnd(RaceState& race);
    static int HudLong(std::vector<uint8_t>& hud, int record, int offset);
};

struct TrackCollision
{
    static constexpr int AlternateMap = 0x2000; //64 x 64 words
    std::vector<uint8_t> map{};
    std::vector<uint8_t> data{};
    std::vector<uint8_t> corners{};
    //Segments.bytes (extrator, write_segments): cabeçalho de 8 words com o offset de cada tabela,
    //depois as cópias da ROM. Endereços de Big Forest; as outras pistas vêm do bloco em $898A04.
    std::vector<uint8_t> segments{};
    int target{}; //$C708 ($964004): byte por índice -> trecho alvo da volta à pista
    int line{}; //$C704 ($96414E): byte por trecho -> índice na linha de corrida
    int center{}; //$C700 ($9641FC): (x, z) por trecho
    int raceLine{}; //+$18 do carro ($9644B4): (x, z, fator) por índice
    int box{}; //$C70C ($96542C): idem, linha do box
    int lanes{}; //$898A7C: a primeira das 4 linhas dos oponentes
    int laneStep{}; //a distância entre elas
    TrackCollision(std::vector<uint8_t>& map, std::vector<uint8_t>& data, std::vector<uint8_t>& corners, std::vector<uint8_t>& segments);
    //move.b 0(a1,d0.w): índice com sinal, como o original (d0 nunca fica negativo aqui).
    uint8_t Target(int16_t index);
    uint8_t Line(int segment);
    int16_t CenterX(int16_t index4);
    int16_t CenterZ(int16_t index4);
    //Linha de corrida: (12,a3,d1.w) com d1 = índice * 6, ou seja, o ponto 2 adiante.
    int16_t RacingLineX(bool inPit, int16_t d1);
    int16_t RacingLineZ(bool inPit, int16_t d1);
    int16_t RacingLineFactor(bool inPit, int16_t d1);
    //As 4 linhas de corrida dos oponentes (+$18 de cada um, $898A7C), contíguas: a primeira é a do
    //jogador, menos em Sand Park, onde a do jogador é outra. d1 = índice x 6; +4 = fator de velocidade do ponto
    //($A4A2), +12/+14 = o ponto 2 adiante.
    int16_t LineX(int lineIndex, int16_t d1);
    int16_t LineZ(int lineIndex, int16_t d1);
    int16_t LineFactor(int lineIndex, int16_t d1);
    int LineBase(int lineIndex);
    static int16_t W(std::vector<uint8_t>& b, int o);
    //track_data_index_calc_table_lookup ($0073E8): ponto -> offset do registro do tile, no mapa
    //alternativo com o +$E4 do carro ligado (o polígono sob o centro tem o bit 0 de +$19).
    int Tile(Car& e, int16_t x, int16_t z);
    //track_data_extract_033 ($0076A2): cantos do carro para o ângulo (rumo + escala).
    void ExtractCorners(int16_t angle, RaceState& race);
    //Um byte da tabela de cantos ($C268, a mesma de ExtractCorners): a batida entre carros ($AE0A).
    int8_t Corner(int offset);
    //Normalização do início de angle_normalize: posição -> coordenada dentro do tile (0..1022).
    static int16_t Normalize(int16_t v);
    //angle_normalize ($00748C, ponto já normalizado = entrada +24): o ponto (d1, d2) cai em algum
    //polígono do registro? Devolve o offset do polígono, ou -1.
    int FindPolygon(int record, int16_t d1, int16_t d2);
    //Laço interno de angle_normalize / angle_normalize_alt ($007534): as 4 arestas de um polígono.
    //Cada aresta lê 2 bits do seletor (qual coordenada, coeficiente ou valor direto) e um
    //terceiro, que diz de que lado da aresta é "dentro".
    bool InsidePolygon(int a2, int16_t d1, int16_t d2);
    //ASL.W #1: o bit 15 vai para o carry.
    static bool Bit(int& d3);
    //plane_eval_signed ($0075E0): altura do plano do polígono no ponto (d1, d2) do tile.
    int Height(int polygon, int16_t d1, int16_t d2);
    //$0075C8: a altura do plano sem olhar o +$19 (sempre >> 6), a dos oponentes ($7AB6 / $7BAC).
    int PlaneHeight(int polygon, int16_t d1, int16_t d2);
    //object_type_dispatch ($007A40) e as rotinas em $7A8A..$7AB2 (lidas na ROM): 0 = parede (1,
    //colisão); 2, 3 e 8 = grama/areia (contam em $C31A, que freia o carro); o resto = 2.
    uint8_t Classify(int polygon, RaceState& race);
    uint8_t SurfaceType(int polygon);
    //object_link_copy_table_lookup ($00714A), lida na ROM: com o polígono sob o centro, trecho,
    //índice na linha de corrida ($C704), centro do trecho ($C700), direção da pista (word +$1A com
    //o byte baixo zerado) e flags (+$E4 = bit 0: a tabela alternativa de colisão, Tile).
    void UpdateReference(Car& e);
    TrackCollision() = default; //o membro existe vazio (no C# seria null)
};

struct Trig
{
    static inline std::vector<int> table;
    static void Init(std::vector<int>& sine);
    //$008F52
    static int16_t Sine(int angle);
    //$008F4E: soma $4000 e cai no seno.
    static int16_t Cosine(int angle);
};

struct NameEntry
{
    enum class Step {Input, Finishing, Done};
    static constexpr int Letters = 3;
    static constexpr int FadePasses = 10; //C809 = 1: um passo do fade ($B684 / $B6DA) por passada
    static constexpr uint8_t Space = 0x20, Backspace = 0x08, End = 0x03;
    static constexpr uint8_t SoundCursor = 0xA9, SoundDecide = 0xA8;
    //Bits do controle (C86C: o byte de cima é o segurado, o de baixo os apertos novos).
    static constexpr int Up = 0x01, Down = 0x02, Left = 0x04, Right = 0x08, ButtonB = 0x10, ButtonC = 0x20,
        ButtonA = 0x40, Start = 0x80;
    static constexpr int LastIndex = 0x39, LastLetter = 0x19, FirstSymbol = 0x34, LowerOffset = 0x1A;
    static constexpr int RepeatStart = 15, RepeatAgain = 12;
    Step State = Step::Input;
    uint8_t LetterCount{}; //$A020 letras gravadas
    int CursorChar = 0x41; //$A024 o caractere do cursor
    int16_t CursorIndex{}; //$A026 o cursor na tabela
    int16_t Lowercase{}; //$A028 != 0: minúsculas
    uint8_t PreviousHeld = 0xFF, RepeatCounter{}; //$A02A, $A02B o segurado da passada anterior e o contador da repetição
    uint8_t Visible = 1, BlinkCounter{}; //$A02C, $A02D o pisca
    int16_t BlinksLeft = 0x0E; //$A02E piscadas do nome no fim
    int16_t WaitAfterBlink = 0x4A; //$A030 passadas paradas depois de piscar
    int16_t FadeMode = 1; //$A036 1: fade de entrada; 2: de saída
    int FadeLeft = FadePasses; //passadas que faltam no fade em curso
    uint8_t Sound{}; //o efeito pedido nesta passada (C8A4), 0 = nenhum
    bool MusicFade{}; //a música começou a sair nesta passada ($88205E)
    std::vector<uint8_t> chars{}; //$890974
    RecordBook* book = nullptr; //o livro do chamador (por referência; uma cópia perderia as letras)
    //A instalação ($88FFA2): o cursor no A e os nomes novos em branco.
    NameEntry(RecordBook& book, std::vector<uint8_t>& chars);
    //Entrou no ranking ($890128) ou só fez a melhor volta ($890148): muda a tela e onde vão as letras.
    bool Ranking() const { return (book->NewRecordFlags & 1) != 0; }
    //Passadas por quadro: 2 quadros por passada na digitação, 1 no fim.
    int PassFrames() const { return State == Step::Input ? 2 : 1; }
    //O nome sendo digitado (3 letras ASCII, espaço = vazia).
    uint8_t Letter(int index);
    //Uma passada; pad = C86C.
    void Pass(int pad);
    //Os estados 0 e 1 ($89017A + $890244, ou $89035C + $8903C4).
    void InputPass(int pad);
    //$8902E0: apaga a letra anterior (com nenhuma gravada, nada).
    void Erase();
    //A letra vai para o recorde do ranking e, se também foi a melhor volta, para o dela.
    void Write(int index, uint8_t c);
    void Finish();
    //$89084C: a repetição de quem segura e o cursor.
    void Cursor(int pad);
    void Moved();
    //O estado 2 ($8904A2): pisca, espera, fade de saída.
    void FinishingPass();
    NameEntry() = default; //o membro existe vazio (no C# seria null)
};

struct PhysicsTables
{
    std::vector<int> sine{}; //$930000: quarto de onda, 257 entradas, amplitude 256
    std::vector<int> gearRatio{}; //$88A1F0: subir = v*r>>8, descer = (v<<8)/r
    std::vector<int> upshiftThreshold{}; //$88A1E2: câmbio automático sobe acima disto
    std::vector<int> downshiftThreshold{}; //$939EDE: desce abaixo disto
    std::vector<int> dragMT{}; //$93910E: índice = velocidade bruta >> 7
    std::vector<int> dragAT{}; //$938FCE
    std::vector<int> speed{}; //$93925E: atrito por velocidade, 4 tabelas de 400 (RaceState.Player.SpeedTableStart)
    std::vector<int> speedLimit{}; //$88A218: 6 linhas de 16 (carro x AT/MT)
    std::vector<CarTable> cars{}; //$898818: um por tipo de carro
    //Batida e volta à pista (CrashRecovery.cpp)
    std::vector<int> atanRange1{}; //$930202: atan2_calc ($8FC8), |razão| < $400
    std::vector<int> atanRange2{}; //$930402: idem, $400 <= |razão| < $D8F
    std::vector<int> crashOffsets{}; //$939EEC: field_check_guard ($80CC), CrashJump/CrashPitch/CrashYaw/CrashRoll por tick
    std::vector<int> spinHeading{}; //$88A2D8: effect_timer_mgmt ($A350), f6E por tick de rodada
    std::vector<int> targetShift{}; //$887E74: bytes por pista, shift do índice de $C708
    //Inclinação (CarDrift.cpp) e a dos oponentes
    std::vector<int> sideTilt{}; //$93A02C: $70AA, rolagem pela diferença de altura cantos 1 - 0
    std::vector<int> frontTilt{}; //$93A42C: $70AA, arfagem pela diferença cantos 2 - 0
    std::vector<int> opponentRoll{}; //$93A82C: $7AB6, rolagem dos oponentes por +$32 - +$C6
    std::vector<int> opponentPitch{}; //$93AC2C: $7AB6, arfagem dos oponentes por +$C8 - +$32
    //IA dos oponentes (OpponentDriver.cpp)
    std::vector<int> aiAccel{}; //$899DA4: $A3EA, aceleração por f04
    std::vector<int> aiBaseSpeed{}; //$937E7E (FAD8): tipo x 48 + dificuldade x 16 + oponente -> +$0A
    std::vector<int> aiProfile{}; //$937F9E (FBF8, C280): tipo x 72 + dificuldade x 24 + pista x 4 + (+$C2 >> 4)
    std::vector<int> aiProfileIndex{}; //$93814E: +$C2 de cada oponente
    std::vector<int> aiLine0{}; //$898A7C: linha de corrida (0..3) de cada oponente em Big Forest
    std::vector<int> grid{}; //$9382BA: tipo x 320 + pista x 64 + carro x 4 -> (x, altura, z, rumo)
    //Demo da tela de título (DemoDirector.cpp)
    std::vector<int> demoGrid{}; //$9382BA[tipo][pista x 4] ($CDD2 com d0 = 0), no arranjo de grid
    std::vector<int> demoScript{}; //$897000: roteiro da câmera, 9 ints por registro (comando, duração,
    //C086, C054, C056, C0AE, C0B0, C0B2, extra)
    std::vector<int> demoScriptStart{}; //primeiro registro de cada pista em demoScript
    std::vector<int> demoProfile{}; //$88A0B4 (C280 na demo, $A050): tipo x 24 + pista x 4 + (+$C2 >> 4)
    //Cenário animado (SceneryAnimation.cpp)
    std::vector<int> sceneryBigForest{}; //$883924 ($385E): por objeto, base e peça (x, altura, z, rumo, +$E)
    std::vector<int> sceneryBayBridge{}; //$395C: 4 barreiras, a torre, a casa e as pás do moinho (x, altura, z, rumo, +$E)
    std::vector<int> sceneryHighland{}; //$3AAA: a estátua (x, altura, z, +$C, +$E)
    std::vector<int> bannerTable{}; //$895A64 ($37B6): pista x 3 faixas x (x, altura, z, rumo, largura, tipo)
    //Sobreposições da demo (DemoOverlay.cpp)
    std::vector<int> rankingDefaults{}; //$89AF3C (Kosinski, $C7E8 -> $EF08): os recordes padrão
    std::vector<int> bestLapDefaults{}; //$89B6AC ($C7E8 -> $FA48): as melhores voltas padrão (3 tipos x 6 pistas x 8 bytes)
    std::vector<int> rankLabels{}; //$0600410C (SH2): 4 caracteres do lugar, "    ", " 1st" .. "29th"
    std::vector<int> viewIconChars{}; //$06004184 (SH2): 8 caracteres por ícone do V.R. MODE (7 desenhados)
    //HUD da corrida (HudList.cpp)
    std::vector<int> hudRecords{}; //$898C80: a lista dos 32 registros de sprite (16 bytes cada), copiada em FF6800
    std::vector<int> hudSuffixes{}; //$898C24: sprite ST/ND/RD/TH por colocação (0..16)
    std::vector<int> hudTrackNames{}; //$898C0C: sprite do nome de cada pista (registro 6)
    std::vector<int> hudTachSprites{}; //$898C68: escala do conta-giros por tipo de carro (registro 5)
    std::vector<int> hudBoardRecords{}; //$898E80: os 8 registros do placar do fim ($CA20), 16 bytes cada
    std::vector<int> hudReplayRecords{}; //$898F00: a lista do HUD no replay ($C9BC, C80E bit 3)
    //Time Attack (TimeAttackRules.cpp)
    std::vector<int> hudTimeAttackRecords{}; //$899300: a lista do HUD do Time Attack ($CA00)
    std::vector<int> hudLapsSprites{}; //$898BFC: o "/N" das voltas por painel LAPS (registro 2, $D450)
    std::vector<int> timeAttackDefaults{}; //$89B73C ($C80A -> FDAA): melhor volta e parciais padrão, 216 bytes
    //As câmeras de TV do replay ($89B844, copiadas em FF304A por $6C46): 8 words por câmera (x, y, z,
    //arfagem, rumo, rolagem, zoom, tipo); replayCameraSets = (primeira, quantas) por pista x 2 conjuntos.
    std::vector<int> replayCameras{};
    std::vector<int> replayCameraSets{};
    std::vector<int> hudBoardDigits{}; //$8997C4: dígito grande da colocação no placar (0..9)
    std::vector<int> hudBoardSuffixes{}; //$899780: sufixo grande (ST, ND, RD, TH) por colocação (0..16)
    std::vector<int> frameMilliseconds{}; //$89980C: milésimos (BCD) de cada quadro do segundo
    std::vector<int> lapAdjust{}; //$88B2D8: base do ajuste fino do tempo da volta por pista ($B2E4)
    //Inclinação dos oponentes (OpponentDriver.cpp)
    std::vector<int> groundPoints{}; //$93661E ($7AB6): por rumo >> 6, (dx, dz) em bytes com sinal; a
};

struct RaceResult
{
    static constexpr int LapSlots = RecordBook::LapSlots; //$C200: 20 longs (aqui Laps.Times, os que existem)
    //$88FBD8: põe o tempo no ranking e a melhor volta na tabela dela (A014 diz quais; com A014 == 0
    //o original vai direto ao RESULT, $8909AE). Fora do modo normal (C80E bits 4 e 5; FDA8 bit 7, o
    //modo de 2 jogadores, não portado) nada é gravado. Tempo estourado: só a melhor volta.
    static void RecordResult(RaceState& race, RecordBook& book);
    //$88FC0A..$88FCDA: a vista mais usada (C0A2..C0A8, o empate fica com a de número maior) e a
    //inserção: o tempo entra antes do primeiro recorde maior e os de baixo descem; o último sai.
    static void InsertRanking(RaceState& race, RecordBook& book, int b, int total);
    //$88FD78: a soma em BCD de todas as voltas de C200 (o TOTAL do RESULT quando o tempo estourou).
    static int SumLaps(RaceState& race);
    static int SumLaps(std::vector<int>& laps);
    //Uma volta somada byte a byte (ABCD): milésimos; a centena, cujo vai-um vai aos segundos;
    //segundos com vai-um de 60; minutos.
    static int AddTime(int sum, int lap);
    static int Abcd(int a, int b, int x, int& carry);
    static int Sbcd(int a, int b);
};

struct LapState
{
    std::vector<int> Times = std::vector<int>(RecordBook::LapSlots); //$C200
    int Count{}; //$C076
    uint8_t BestRow{}; //$C307 linha da melhor volta x 16 (o +1 dela = fonte de destaque)
    int BlinkRow{}; //$C258 a linha que pisca ($3272: Car.Laps - 1)
    int Best = 0x61000000; //$C254 melhor volta (min, s, ms em BCD); $61000000 = nenhuma ($D02A)
    int Total = 0x60000000; //$C260 tempo total das 5 voltas ($B260; BCD, no máximo 60'00"000)
    uint8_t NewBest{}; //$C30B
    uint8_t VoiceCycles{}; //$C308 ciclos do pisca até a voz da volta
};

struct SceneryState
{
    //Timer += 3 por tick (o ângulo da roda-gigante e do barco) e os 4 registros de $FF65B0 (roda-gigante:
    //base e peça; barco: base e peça).
    int16_t Timer{}; //$C8E2
    std::vector<SceneryRecord> Pieces = { SceneryRecord(), SceneryRecord(), SceneryRecord(), SceneryRecord() };
    //Faixas START/C.P. ($37B6): BannerFrame conta 0..11 só com uma faixa no alcance (quadro = >> 1) e
    //Banner ($FF659C) é a faixa desenhada (flag 1), com a largura e o quadro (0..5 START, 6..11 C.P.).
    int16_t BannerFrame{}; //$C008
    SceneryRecord Banner = SceneryRecord();
};

struct OverlayState
{
    int16_t State{}; //$A0EA estado x 4 (tabela $BE72); $38 = apagadas (START)
    int16_t Ticks{}; //$A0EC ticks do estado
    int16_t FirstRecord{}; //$A0EE primeiro recorde da página (0, 5, 10, 15)
    uint8_t Header{}, Ranking{}, TrackName{}, Sega{}; //$FF6800, $FF6810, $FF6820, $FF6840
    std::vector<RankingRow> Rows = { RankingRow(), RankingRow(), RankingRow(), RankingRow(), RankingRow() }; //$FF6900
    cs::Shared<uint8_t> Records; //$EF08 (aponta para o ranking do RecordBook) os recordes (3 tipos x 6 pistas x 20 x 8 bytes): os do RecordBook
};

struct RaceState
{
    InputState Input = InputState();
    SteeringState Steering = SteeringState();
    PlayerState Player = PlayerState();
    CollisionScratch Collision = CollisionScratch();
    PipelineState Pipeline = PipelineState();
    CameraState Camera = CameraState();
    ScreenState Screen = ScreenState();
    SoundState Sound = SoundState();
    ClockState Clock = ClockState();
    RulesState Rules = RulesState();
    LapState Laps = LapState();
    HudState Hud = HudState();
    PitState Pit = PitState();
    EffectsState Effects = EffectsState();
    SceneryState Scenery = SceneryState();
    TimeAttackState TimeAttack = TimeAttackState();
    DemoState Demo = DemoState();
    OverlayState Overlay = OverlayState();
    ReplayState Replay = ReplayState();
    //Os 16 carros ($9000 + n x $100): 0 = o jogador, 1..15 = os oponentes (OpponentDriver.cpp). Vazio
    //(sem oponentes) até o InitOpponents.
    cs::RefArray<Car> Cars;
    CarParameters Parameters{};
    SceneRecord Scene = SceneRecord();
    int16_t Track{}; //$C89C índice da pista (0 = Big Forest); a análise: "race_substate"
    uint8_t Difficulty = 1; //$FDA9 0 fácil, 1 normal (padrão do boot, $0D5A), 2 difícil
    uint32_t Seed{}; //$EF00 semente do gerador do jogo ($496E)
    //$C80E: bit 3 = INSTANT REPLAY, bit 5 = Time Attack (e mensagem também no fim), bit 6 = fade de
    //entrada, bit 7 = fade de saída; 0 na corrida normal
    uint8_t ModeFlags{};
};

} //namespace vrsim
