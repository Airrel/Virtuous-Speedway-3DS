//Traduzido da reimplementação anterior em C# (ROM: o estado da corrida; parâmetros do carro, $A056); mantido à mão.
#include "sim.h"

namespace vrsim
{

void PlayerState::SetCarType(int typeIndex)
{
    CarType = (int16_t)typeIndex;
    CarType2 = (int16_t)(typeIndex * 2);
    CarType4 = (int16_t)(typeIndex * 4);
}

CarParameters::CarParameters(std::vector<int>& values)
{
    All = std::vector<int16_t>(len(values));
    for (int i = 0; i < len(values); i++)
        All[i] = (int16_t)values[i];
    SpeedFactor = All[0];
    MaxTurnFactor = All[1];
    MaxForce = All[2];
    MinForce = All[3];
    DriftDivisor = All[4];
    SlideThreshold = All[5];
    SpinThreshold = All[6];
    DriftDecay = All[7];
    DriftCounterSteer = All[8];
    //ordem da cópia em $A056 (lida na ROM): $C0E6..$C0F6, $C8CE, $C8D0, $C8D2, $C0F8, $C0FA
    ContactPushSpeed = All[9];
    ContactSpinSpeed = All[10];
    GrassDriftLimit = All[11];
    AiMaxAccel = All[12];
    AiMaxBrake = All[13];
}

} //namespace vrsim
