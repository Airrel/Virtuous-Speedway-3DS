//A linha do trace da simulação: ver SimTrace.h. Os campos e a ordem são os do TraceTick do SimTest em C#.
#include "SimTrace.h"
#include "csformat.h"

namespace vrsim
{

using csfmt::F;

std::string HexBytes(const std::vector<uint8_t>& b, int start, int count)
{
    static const char* d = "0123456789ABCDEF";
    std::string s;
    for (int i = start; i < start + count; i++)
    {
        s += d[b[i] >> 4];
        s += d[b[i] & 15];
    }
    return s;
}

std::string TraceLine(int k, RaceState& race, bool camera)
{
    std::string s;
    s += F("{0} C082={1} C084={2} C07A={3} C8AA={4} C304={5} C050={6}", k, race.Demo.Record, race.Demo.Ticks,
        race.Pipeline.Current, race.Rules.PhaseTicks, race.Rules.Position, race.Clock.TimeLeft);
    s += F(" C8E2={0}", race.Scenery.Timer);
    if (camera)
    {
        SceneRecord& r = race.Scene;
        s += F(" C313={0} C0BA={1},{2},{3},{4},{5},{6},{7} C0AE={8},{9},{10} C054={11},{12} C0C8={13} C07C={14}",
            race.Replay.Director, race.Replay.FixedX, race.Replay.FixedY, race.Replay.FixedZ, race.Replay.FixedPitch, race.Replay.FixedHeading,
            race.Replay.FixedRoll, race.Replay.Zoom, race.Demo.CameraPitch, race.Demo.CameraHeading, race.Demo.CameraRoll,
            race.Camera.Height, race.Camera.Distance, race.Camera.Pitch, race.Rules.EndSequence);
        s += F(" CAM={0},{1},{2},{3},{4},{5},{6}", r.Fixed ? 2 : 1, r.Fixed ? r.FixedX : r.CameraX,
            r.Fixed ? r.FixedY : r.CameraY, r.Fixed ? r.FixedZ : r.CameraZ, r.CameraAX, r.CameraAY, r.CameraAZ);
        s += F(" SKY={0},{1}", race.Screen.Sky, race.Screen.SkyScroll);
        s += F(" HUD={0}", HexBytes(race.Hud.Sprites, 0, len(race.Hud.Sprites)));
    }
    s += F(" C008={0} B={1},{2},{3},{4},{5},{6},{7}", race.Scenery.BannerFrame, race.Scenery.Banner.Flag, race.Scenery.Banner.X,
        race.Scenery.Banner.Y, race.Scenery.Banner.Z, race.Scenery.Banner.AY, race.Scenery.Banner.Extra, race.Scenery.Banner.Frame);
    for (int i = 0; i < len(race.Scenery.Pieces); i++)
    {
        SceneryRecord& r = race.Scenery.Pieces[i];
        s += F(" S{0}={1},{2},{3},{4},{5},{6}", i, r.Flag, r.X, r.Y, r.Z, r.AY, r.AZ);
    }
    for (int i = 0; i < len(race.Cars); i++)
    {
        Car& e = race.Cars[i];
        const int v[] = {
            0x02, e.Flags, 0x04, e.Speed, 0x06, e.DisplaySpeed, 0x08, e.TargetSpeed,
            0x0A, e.MaxSpeed, 0x0C, e.SpeedDelta, 0x0E, e.Throttle, 0x10, e.Brake,
            0x14, e.DragTicks, 0x16, e.EffectiveSpeed, 0x1C, e.SegmentW(), 0x1E, e.TrackHeading,
            0x20, e.SegmentCenterX, 0x22, e.SegmentCenterZ, 0x24, e.LineW(), 0x26, e.PreviousLineW(),
            0x28, e.LapProgress, 0x2A, e.Position, 0x2C, e.Laps, 0x2E, e.LineCrossings,
            0x30, e.X, 0x32, e.Height, 0x34, e.Z, 0x3A, e.GroundPitch, 0x3C, e.Heading,
            0x3E, e.GroundRoll, 0x40, e.MoveHeading, 0x46, e.BodyYaw, 0x4A, e.DrawRoll, 0x4C, e.Lean,
            0x54, e.SpinRequestFlags, 0x62, e.RicochetTicks, 0x6A, e.SpinTicks, 0x72, e.LateralOffset,
            0x74, e.GearSpeed, 0x76, e.TurnFactor, 0x78, e.Grip, 0x7A, e.Gear,
            0x7E, e.SmoothedGearSpeed, 0x88, e.ContactCorners, 0x8C, e.CrashTicks, 0x8E, e.Steering,
            0x92, e.GuidedTicks, 0x94, e.Drift, 0x96, e.DriftHeading, 0xA4, e.CarAhead,
            0xA6, e.CarBehind, 0xA8, e.DraftTicks, 0xAC, e.PitStopsLeft, 0xAE, e.PitSlot,
            0xB6, e.BaseSpeed, 0xBE, e.FastBounce, 0xC0, e.DrawDetail, 0xC2, e.SpeedProfile,
            0xE2, e.LongitudinalOffset };
        s += F(" |{0}", i);
        for (int n = 0; n < (int)(sizeof v / sizeof v[0]); n += 2)
            s += F(" {0:X2}={1}", v[n], (int16_t)v[n + 1]);
    }
    return s;
}


} //namespace vrsim
