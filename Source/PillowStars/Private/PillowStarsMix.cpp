#include "PillowStarsMix.h"

#include "Algo/IndexOf.h"
#include "HAL/PlatformFileManager.h"
#include "HAL/PlatformFile.h"
#include "Misc/ByteSwap.h"
#include "Misc/Crc.h"
#include "Misc/Paths.h"
#include "Templates/UniquePtr.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace
{
// On-disk IDs are append-only, independent of the panel's control order.
constexpr EPillowControl MixRecordings[] = {
    EPillowControl::None, EPillowControl::Ocean, EPillowControl::Brook,
    EPillowControl::Crickets, EPillowControl::ForestWind, EPillowControl::Campfire
};

int32 GetMixRecordingId(EPillowControl Control)
{
    return static_cast<int32>(Algo::IndexOf(MixRecordings, Control));
}

struct FMixFile
{
    uint8 Magic[4] = {'P', 'M', 'I', 'X'};
    uint8 Version = 1;
    uint8 RainEnabled;
    uint8 NoiseEnabled;
    uint8 RecordingId;
    uint8 Rain;
    uint8 Noise;
    uint8 Nature;
    uint8 Companion;
    uint32 Checksum;

    uint32 ComputeChecksum() const
    {
        return INTEL_ORDER32(FCrc::MemCrc32(this, STRUCT_OFFSET(FMixFile, Checksum)));
    }
};
static_assert(sizeof(FMixFile) == 16 && STRUCT_OFFSET(FMixFile, Checksum) == 12);

bool IsValidGain(float Value)
{
    return FMath::IsFinite(Value) && Value >= 0.0f && Value <= 1.0f;
}

uint8 Percent(float Gain)
{
    return static_cast<uint8>(FMath::RoundToInt(Gain * 100.0f));
}

bool ReplaceMixFile(IPlatformFile& Files, const FString& Path, const FString& Temp)
{
    // IFileManager::Move deletes the existing file before attempting a replacement.
#if PLATFORM_WINDOWS
    return ::MoveFileExW(*Files.ConvertToAbsolutePathForExternalAppForWrite(*Temp),
        *Files.ConvertToAbsolutePathForExternalAppForWrite(*Path), MOVEFILE_REPLACE_EXISTING) != 0;
#else
    // On Android this maps both paths to local storage and calls rename().
    return Files.MoveFile(*Path, *Temp);
#endif
}
}

bool FPillowSavedMix::HasAudibleLayer() const
{
    return IsValidGain(Levels.Rain) && IsValidGain(Levels.Noise) && IsValidGain(Levels.Nature)
        && IsValidGain(Levels.Companion) && GetMixRecordingId(Recording) != INDEX_NONE
        && ((bRain && Percent(Levels.Rain) > 0) || (bNoise && Percent(Levels.Noise) > 0)
            || (Recording != EPillowControl::None && Percent(Levels.Nature) > 0));
}

bool FPillowSavedMix::Save(const FString& Path) const
{
    if (Path.IsEmpty() || !HasAudibleLayer())
    {
        return false;
    }

    FMixFile File;
    File.RainEnabled = bRain;
    File.NoiseEnabled = bNoise;
    File.RecordingId = static_cast<uint8>(GetMixRecordingId(Recording));
    File.Rain = Percent(Levels.Rain);
    File.Noise = Percent(Levels.Noise);
    File.Nature = Percent(Levels.Nature);
    File.Companion = Percent(Levels.Companion);
    File.Checksum = File.ComputeChecksum();

    IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
    const FString Directory = FPaths::GetPath(Path);
    if (!Directory.IsEmpty() && !Files.CreateDirectoryTree(*Directory))
    {
        return false;
    }
    const FString Temp = FPaths::CreateTempFilename(*Directory, TEXT("PillowMix-"));
    TUniquePtr<IFileHandle> Writer(Files.OpenWrite(*Temp));
    const bool bWritten = Writer && Writer->Write(reinterpret_cast<const uint8*>(&File), sizeof(File)) && Writer->Flush();
    Writer.Reset();
    if (bWritten && ReplaceMixFile(Files, Path, Temp))
    {
        return true;
    }
    Files.DeleteFile(*Temp);
    return false;
}

TOptional<FPillowSavedMix> FPillowSavedMix::Load(const FString& Path)
{
    if (Path.IsEmpty())
    {
        return {};
    }
    TUniquePtr<IFileHandle> Reader(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Path));
    FMixFile File;
    if (!Reader || Reader->Size() != static_cast<int64>(sizeof(File)) || !Reader->Read(reinterpret_cast<uint8*>(&File), sizeof(File))
        || FMemory::Memcmp(File.Magic, "PMIX", 4) != 0 || File.Version != 1
        || File.Checksum != File.ComputeChecksum() || File.RainEnabled > 1 || File.NoiseEnabled > 1
        || File.RecordingId >= UE_ARRAY_COUNT(MixRecordings))
    {
        return {};
    }
    FPillowSavedMix Mix;
    Mix.bRain = File.RainEnabled != 0;
    Mix.bNoise = File.NoiseEnabled != 0;
    Mix.Recording = MixRecordings[File.RecordingId];
    Mix.Levels = {File.Rain / 100.0f, File.Noise / 100.0f, File.Nature / 100.0f, File.Companion / 100.0f};
    if (!Mix.HasAudibleLayer())
    {
        return {};
    }
    return Mix;
}
