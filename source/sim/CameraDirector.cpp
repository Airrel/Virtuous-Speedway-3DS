//Traduzido da reimplementação anterior em C#; mantido à mão.
#include "sim.h"

namespace vrsim
{

void SceneRecord::CopyFrom(SceneRecord& o)
{
    Cockpit = o.Cockpit; Hidden = o.Hidden; NoShadow = o.NoShadow; Model = o.Model;
    CameraX = o.CameraX; CameraY = o.CameraY; CameraZ = o.CameraZ;
    CameraAX = o.CameraAX; CameraAY = o.CameraAY; CameraAZ = o.CameraAZ;
    CarY = o.CarY; CarAX = o.CarAX; CarAY = o.CarAY; CarAZ = o.CarAZ;
    WheelAX = o.WheelAX; WheelAY = o.WheelAY; SteeringWheelAZ = o.SteeringWheelAZ;
    Fixed = o.Fixed; FixedX = o.FixedX; FixedY = o.FixedY; FixedZ = o.FixedZ; Focus = o.Focus;
}

//$009040: rolagem horizontal do plano de fundo (o céu) = rumo de desenho >> 6, em pixels; no
//cockpit (C04C) desconta f46. 1024 pixels = uma volta ($10000), a largura do plano. (Na pista
//espelhada, FDA8 bit 7, o sinal inverte: não portado.)
void CameraDirector::ScrollSky(Car& e, RaceState& race)
{
    int16_t d0 = (int16_t)(e.Heading + e.DriftHeading);
    if (race.Camera.CockpitMounted != 0)
        d0 = (int16_t)(d0 - e.BodyYaw);
    race.Screen.SkyScroll = (int16_t)(d0 >> 6);
}

//Câmera na largada: vista 1 ($CCA4: C048 = 1, C302 = 4), o deslocamento da tabela do carro
//($C8B2, igual ao quadro de chegada da vista 1) e os ângulos somados de $C8BA (C0C8 = $C0,
//C0CA = C0CC = 0; $C5C6 regrava C0C8 = $C0 no fim da apresentação).
void CameraDirector::InitCamera(RaceState& race, PhysicsTables& t)
{
    race.Camera.RequestedView = 1;
    race.Camera.ViewX4 = 4;
    race.Camera.CycleDown = 0;
    race.Camera.Transitioning = 0;
    race.Camera.CockpitMounted = 0;
    race.Camera.ReturnToCockpit = 0;
    race.Camera.HighView = 0;
    race.Camera.Pitch = 0xC0;
    race.Camera.Heading = 0;
    race.Camera.Roll = 0;
    race.Steering.CockpitWheel = 0;
    //Altura e distância da vista 1. O original as lê do bloco do carro em $C870 ($895488[C8CC],
    //bytes +20/+22: Formula 176/1208, Stock 256/1280, Prototype 256/1024), iguais ao quadro de
    //chegada da transição 0 -> 1, índice C065 >> 2 = antiga x 4 + nova = 1 (não 1 x 4 = 4, que é
    //1 -> 0, o cockpit: 102/168, e deixaria a câmera dentro da carroceria até a primeira troca).
    ReadCameraFrame(race, t, 0 * 4 + 1, 1);
}

//$B77C (com A2 = $FF6114, o jogador 1).
void CameraDirector::SelectView(RaceState& race, PhysicsTables& t)
{
    race.Camera.ViewTicks[race.Camera.RequestedView & 3]++; //lido pela NAME ENTRY ($88FC0A, RaceResult.cpp)
    if (race.Camera.Transitioning != 0)
    {
        TransitionStep(race, t); //$B7EE
        return;
    }
    int newView = race.Camera.RequestedView * 4;
    if ((uint8_t)newView != race.Camera.ViewX4)
    {
        StartTransition(race, t, race.Camera.ViewX4, newView); //$B7FA
        return;
    }
    int buttons = race.Input.Buttons << 8 | race.Input.Shift;
    if (race.Camera.SixButtons == 0)
    {
        if ((buttons & 0x400) != 0) //$B7E6
            CycleViews(race, t);
        return;
    }
    //6 botões: X, Y, Z e C escolhem a vista; a transição começa no tick seguinte
    if ((buttons & 0x400) != 0) race.Camera.RequestedView = 1;
    else if ((buttons & 0x200) != 0) race.Camera.RequestedView = 2;
    else if ((buttons & 0x100) != 0) race.Camera.RequestedView = 3;
    else if ((buttons & 0x020) != 0) race.Camera.RequestedView = 0;
}

//$B802: um botão, vai e volta entre as vistas 0 e 3.
void CameraDirector::CycleViews(RaceState& race, PhysicsTables& t)
{
    int oldView = race.Camera.ViewX4;
    int newView = oldView;
    if (race.Camera.CycleDown == 0)
    {
        newView += 4;
        race.Camera.RequestedView++;
        if (newView >= 0x10)
        {
            race.Camera.CycleDown = 1;
            race.Camera.RequestedView = 2;
            newView = 8;
        }
    }
    else
    {
        newView -= 4;
        race.Camera.RequestedView--;
        if (newView < 0)
        {
            race.Camera.CycleDown = 0;
            race.Camera.RequestedView = 1;
            newView = 4;
        }
    }
    StartTransition(race, t, oldView, newView);
}

//$B844
void CameraDirector::StartTransition(RaceState& race, PhysicsTables& t, int oldView, int newView)
{
    race.Camera.ViewX4 = (uint8_t)newView;
    race.Camera.Transitioning = 1;
    race.Camera.TransitionIndex = (uint8_t)(oldView * 4 + newView);
    race.Camera.TransitionFrames = TransitionFrames;
    TransitionStep(race, t);
}

//As vistas da corrida no replay (fuga do original): o $B77C sem o C0A2 da NAME ENTRY;
//cycle (o X) anda como o botão de um controle de 3 botões.
void CameraDirector::ReplayViewStep(RaceState& race, PhysicsTables& t, bool cycle)
{
    if (race.Camera.Transitioning != 0)
    {
        TransitionStep(race, t);
        return;
    }
    int newView = race.Camera.RequestedView * 4;
    if ((uint8_t)newView != race.Camera.ViewX4)
    {
        StartTransition(race, t, race.Camera.ViewX4, newView);
        return;
    }
    if (cycle)
        CycleViews(race, t);
}

//A entrada nas vistas da corrida no replay: já chegada na vista C048 (o quadro de chegada de uma
//transição para ela, o cockpit montado na 0 e a vista alta na 3).
void CameraDirector::EnterReplayView(RaceState& race, PhysicsTables& t)
{
    int view = race.Camera.RequestedView & 3;
    race.Camera.ViewX4 = (uint8_t)(view * 4);
    race.Camera.Transitioning = 0;
    ReadCameraFrame(race, t, (view == 0 ? 1 : 0) * 4 + view, 1);
    race.Camera.CockpitMounted = (int16_t)(view == 0 ? 1 : 0);
    race.Camera.HighView = (uint8_t)(view == 3 ? 1 : 0);
}

//A saída: a vista 1 com o carro de fora (o near e o modelo que as câmeras de TV do replay usam).
void CameraDirector::LeaveReplayView(RaceState& race)
{
    race.Camera.ViewX4 = 4;
    race.Camera.Transitioning = 0;
    race.Camera.CockpitMounted = 0;
    race.Camera.HighView = 0;
}

//Os handlers $B8A4, $B964 e $B97A.
void CameraDirector::TransitionStep(RaceState& race, PhysicsTables& t)
{
    int handler = TransitionHandler[race.Camera.TransitionIndex >> 2];
    ReadCameraFrame(race, t, race.Camera.TransitionIndex >> 2, race.Camera.TransitionFrames);
    if (handler != 0)
        race.Camera.CockpitMounted = 0;       //$B990: o carro de fora (flags 1, modelos e peças do registro)
    if (handler != 2)
        race.Camera.HighView = 0;
    race.Camera.TransitionFrames--;
    if (race.Camera.TransitionFrames != 0)
        return;
    race.Camera.Transitioning = 0;
    if (handler == 0)
        race.Camera.CockpitMounted = 1;       //$B90A: cockpit montado (flag 2 no carro, rodas e volante)
    else if (handler == 2)
        race.Camera.HighView = 1;
}

void CameraDirector::ReadCameraFrame(RaceState& race, PhysicsTables& t, int transition, int frame)
{
    std::vector<int>& views = t.cars[race.Player.CarType].cameraViews;
    int i = (transition * FramesPerTransition + frame) * 2;
    race.Camera.Height = (int16_t)views[i];       //word alta
    race.Camera.Distance = (int16_t)views[i + 1]; //word baixa
}

//$2984 (fim do tick): os registros CAMERA e PLAYER_CAR. Com C04C = 0 ($2996), a câmera segue o
//rumo de andar (f3C + f96) e não acompanha o pulo da batida (CrashJump); com C04C != 0 ($2ADE,
//cockpit), segue também f46 e o volante é suavizado.
void CameraDirector::WriteCameraRecords(Car& e, RaceState& race)
{
    if (race.Camera.CockpitMounted == 0)
    {
        WriteOutsideRecords(e, race); //$2996
        return;
    }
    SceneRecord& c = race.Scene;
    int16_t pitch = WriteCommonRecords(e, race);
    int16_t roll = (int16_t)(e.GroundRoll >> 3);
    int16_t cockpitHeading = (int16_t)((int16_t)(e.Heading + e.DriftHeading - e.BodyYaw) >> 3);
    c.Cockpit = true;
    c.Hidden = false;
    c.CameraY = race.Camera.Height;
    c.CameraAY = (int16_t)-(int16_t)(cockpitHeading + race.Camera.Heading);
    c.CarAX = (int16_t)-pitch;
    c.CarAY = cockpitHeading;
    c.CarAZ = (int16_t)((e.Lean >> 4) - roll);
    //$2B8A: C088 = (C088 + f8E) / 2 em long; o volante gira -(C088 >> 6 + C088 >> 7) x 2
    int average = ((int)race.Steering.CockpitWheel + e.Steering) >> 1;
    race.Steering.CockpitWheel = (int16_t)average;
    int16_t v = (int16_t)-race.Steering.CockpitWheel;
    c.SteeringWheelAZ = (int16_t)((int16_t)((v >> 6) + (v >> 7)) << 1);
}

//$2996: os registros com o carro de fora (a câmera segue o rumo de andar e não o pulo da batida).
//Também o começo da câmera da demo ($3126).
void CameraDirector::WriteOutsideRecords(Car& e, RaceState& race)
{
    SceneRecord& c = race.Scene;
    int16_t jump = (int16_t)(e.CrashJump << 4);
    int16_t pitch = WriteCommonRecords(e, race);
    int16_t roll = (int16_t)(e.GroundRoll >> 3);
    int16_t heading = (int16_t)((int16_t)(e.Heading + e.DriftHeading) >> 3);
    c.Cockpit = false;
    c.CameraY = (int16_t)(race.Camera.Height - jump);
    c.CameraAY = (int16_t)-(int16_t)(heading + race.Camera.Heading);
    c.CarAX = (int16_t)-(int16_t)((e.CrashDrawPitch >> 3) + pitch);
    c.CarAY = (int16_t)(heading - (e.BodyYaw >> 3));
    c.CarAZ = (int16_t)(((int16_t)(e.DrawRoll + e.Lean) >> 5) - roll);
    //$2A4A: na vista 3, sobre polígono com bit 3 de fE5, nada do jogador é desenhado
    c.Hidden = race.Camera.HighView != 0 && (e.SurfaceFlags & 0x08) != 0;
    c.NoShadow = e.CrashTicks != 0;
}

//$30C6 (último passo das variantes do fim, $5DE0 e $5E38, depois do $2984 e do cenário): com a
//corrida terminada (C30E bit 5), a câmera gira em volta do carro e se aproxima. O rumo do registro
//CAMERA perde C0B0, que cresce $40 por tick enquanto o resultado fica acima de $F000 (com sinal);
//senão o rumo fica em $F000 e o giro para. A distância cai 16 por tick até $280 ($350 com
//C8C8 != 0).
void CameraDirector::EndOrbit(RaceState& race)
{
    if ((race.Rules.Flags & 0x20) == 0)
        return;
    SceneRecord& c = race.Scene;
    int16_t heading = (int16_t)(c.CameraAY - race.Demo.CameraHeading);
    int16_t limit = ((int16_t)0xF000);
    if (heading > limit)
    {
        race.Demo.CameraHeading += 0x40;
        limit = heading;
    }
    c.CameraAY = limit;
    int16_t nearest = (int16_t)(race.Player.CarType != 0 ? 0x350 : 0x280);
    if (race.Camera.Distance > nearest)
        race.Camera.Distance -= 0x10;
    else
        race.Camera.Distance = nearest;
}

//O que os dois ramos de $2984 escrevem igual. Devolve a arfagem do carro (f3A >> 3).
int16_t CameraDirector::WriteCommonRecords(Car& e, RaceState& race)
{
    SceneRecord& c = race.Scene;
    int16_t jump = (int16_t)(e.CrashJump << 4);
    int16_t pitch = (int16_t)(e.GroundPitch >> 3);
    int16_t roll = (int16_t)(e.GroundRoll >> 3);
    c.CarY = (int16_t)(jump + race.Player.DrawHeight + e.Height);
    c.CameraZ = race.Camera.Distance;
    c.CameraAX = (int16_t)(pitch + race.Camera.Pitch);
    c.CameraAZ = (int16_t)(roll + race.Camera.Roll);
    c.WheelAY = (int16_t)(e.SteerAngle >> 3);
    c.WheelAX = (int16_t)(e.WheelRotation >> 3);
    c.Model = e.LimitColumn;
    return pitch;
}

} //namespace vrsim
