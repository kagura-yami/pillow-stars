#include "PillowStarsRoutine.h"

#include "Algo/IndexOf.h"
#include "HAL/PlatformFile.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/ByteSwap.h"
#include "Misc/Crc.h"
#include "Misc/Paths.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace PillowRoutineFile
{
// Keep both lists append-only. Reordering menu controls must not change a saved routine.
constexpr EPillowScene Scenes[] = {
    EPillowScene::Night, EPillowScene::Stars, EPillowScene::Rain,
    EPillowScene::Moon, EPillowScene::Fireflies, EPillowScene::Embers
};
constexpr EPillowControl Recordings[] = {
    EPillowControl::None, EPillowControl::Ocean, EPillowControl::Brook,
    EPillowControl::Crickets, EPillowControl::ForestWind, EPillowControl::Campfire
};

constexpr uint8 RainFlag = 1;
constexpr uint8 NoiseFlag = 2;
constexpr uint8 ConstellationsFlag = 4;
constexpr uint8 BreathFlag = 8;
constexpr uint8 AllFlags = RainFlag | NoiseFlag | ConstellationsFlag | BreathFlag;
constexpr uint8 LegacyVersion = 1;
constexpr uint8 CustomTimerVersion = 2;

struct FRecord
{
    uint8 Magic[4] = {'P', 'R', 'T', 'N'};
    uint8 Version;
    uint8 SceneId;
    uint8 RecordingId;
    uint8 Flags;
    uint16 Minutes;
    uint8 Sky;
    uint8 RainLevel;
    uint8 NoiseLevel;
    uint8 NatureLevel;
    uint8 CompanionLevel;
    uint8 FadeMinutes; // Reserved and always zero in v1.
    uint32 Checksum;

    uint32 ComputeChecksum() const
    {
        return INTEL_ORDER32(FCrc::MemCrc32(this, STRUCT_OFFSET(FRecord, Checksum)));
    }
};
static_assert(sizeof(FRecord) == 20 && STRUCT_OFFSET(FRecord, Checksum) == 16);

static bool FitsLegacyTimer(int32 Minutes, int32 FadeMinutes)
{
    return Minutes % 5 == 0 && FadeMinutes == 0;
}

static bool ValidTimer(uint8 Version, int32 Minutes, int32 FadeMinutes)
{
    if (Minutes < 0 || Minutes > MAX_uint16) { return false; }
    if (Version == LegacyVersion) { return FitsLegacyTimer(Minutes, FadeMinutes); }
    return Version == CustomTimerVersion && (FadeMinutes == 0
        || (FadeMinutes >= 2 && FadeMinutes <= FPillowTimerDraft::MaxFadeMinutes && FadeMinutes < Minutes));
}

static bool EncodePercent(float Value, uint8& Out)
{
    if (!FMath::IsFinite(Value) || Value < 0.0f || Value > 1.0f) { return false; }
    Out = static_cast<uint8>(FMath::RoundToInt(Value * 100.0f));
    return true;
}

static bool Replace(IPlatformFile& Files, const FString& Path, const FString& Temp)
{
    // The temporary file is a sibling, so either the old or new slot survives a failed rename.
#if PLATFORM_WINDOWS
    return ::MoveFileExW(*Files.ConvertToAbsolutePathForExternalAppForWrite(*Temp),
        *Files.ConvertToAbsolutePathForExternalAppForWrite(*Path), MOVEFILE_REPLACE_EXISTING) != 0;
#else
    return Files.MoveFile(*Path, *Temp);
#endif
}
}

bool FPillowRoutine::Save(const FString& Path) const
{
    using namespace PillowRoutineFile;
    const int32 SceneId = static_cast<int32>(Algo::IndexOf(Scenes, Scene));
    const int32 RecordingId = static_cast<int32>(Algo::IndexOf(Recordings, Mix.Recording));
    FRecord Record;
    Record.Version = FitsLegacyTimer(Minutes, FadeMinutes) ? LegacyVersion : CustomTimerVersion;
    if (Path.IsEmpty() || SceneId == INDEX_NONE || RecordingId == INDEX_NONE || !ValidTimer(Record.Version, Minutes, FadeMinutes)
        || !EncodePercent(SkyBrightness, Record.Sky) || !EncodePercent(Mix.Levels.Rain, Record.RainLevel)
        || !EncodePercent(Mix.Levels.Noise, Record.NoiseLevel) || !EncodePercent(Mix.Levels.Nature, Record.NatureLevel)
        || !EncodePercent(Mix.Levels.Companion, Record.CompanionLevel))
    {
        return false;
    }
    Record.SceneId = static_cast<uint8>(SceneId);
    Record.RecordingId = static_cast<uint8>(RecordingId);
    Record.Flags = (Mix.bRain ? RainFlag : 0) | (Mix.bNoise ? NoiseFlag : 0)
        | (bConstellations ? ConstellationsFlag : 0) | (bBreath ? BreathFlag : 0);
    Record.Minutes = INTEL_ORDER16(static_cast<uint16>(Minutes));
    Record.FadeMinutes = static_cast<uint8>(FadeMinutes);
    Record.Checksum = Record.ComputeChecksum();

    IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
    const FString Directory = FPaths::GetPath(Path);
    if (!Directory.IsEmpty() && !Files.CreateDirectoryTree(*Directory)) { return false; }
    const FString Temp = FPaths::CreateTempFilename(*Directory, TEXT("PillowRoutine-"));
    TUniquePtr<IFileHandle> Writer(Files.OpenWrite(*Temp));
    const bool bWritten = Writer && Writer->Write(reinterpret_cast<const uint8*>(&Record), sizeof(Record)) && Writer->Flush();
    Writer.Reset();
    if (bWritten && Replace(Files, Path, Temp)) { return true; }
    Files.DeleteFile(*Temp);
    return false;
}

TOptional<FPillowRoutine> FPillowRoutine::Load(const FString& Path)
{
    using namespace PillowRoutineFile;
    if (Path.IsEmpty()) { return {}; }
    TUniquePtr<IFileHandle> Reader(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Path));
    FRecord Record;
    if (!Reader || Reader->Size() != static_cast<int64>(sizeof(Record))
        || !Reader->Read(reinterpret_cast<uint8*>(&Record), sizeof(Record))
        || FMemory::Memcmp(Record.Magic, "PRTN", 4) != 0 || Record.Checksum != Record.ComputeChecksum()
        || !ValidTimer(Record.Version, INTEL_ORDER16(Record.Minutes), Record.FadeMinutes) || (Record.Flags & ~AllFlags) != 0
        || Record.SceneId >= UE_ARRAY_COUNT(Scenes) || Record.RecordingId >= UE_ARRAY_COUNT(Recordings)
        || Record.Sky > 100 || Record.RainLevel > 100
        || Record.NoiseLevel > 100 || Record.NatureLevel > 100 || Record.CompanionLevel > 100)
    {
        return {};
    }
    FPillowRoutine Routine;
    Routine.Scene = Scenes[Record.SceneId];
    Routine.Mix.Recording = Recordings[Record.RecordingId];
    Routine.Mix.bRain = (Record.Flags & RainFlag) != 0;
    Routine.Mix.bNoise = (Record.Flags & NoiseFlag) != 0;
    Routine.Mix.Levels = {Record.RainLevel / 100.0f, Record.NoiseLevel / 100.0f,
        Record.NatureLevel / 100.0f, Record.CompanionLevel / 100.0f};
    Routine.Minutes = INTEL_ORDER16(Record.Minutes);
    Routine.FadeMinutes = Record.FadeMinutes;
    Routine.SkyBrightness = Record.Sky / 100.0f;
    Routine.bConstellations = (Record.Flags & ConstellationsFlag) != 0;
    Routine.bBreath = (Record.Flags & BreathFlag) != 0;
    return Routine;
}
