#include "PillowStarsCompanionPreferences.h"

#include "Algo/IndexOf.h"
#include "HAL/PlatformFile.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/ByteSwap.h"
#include "Misc/Crc.h"
#include "Misc/Paths.h"
#include "Templates/UniquePtr.h"

#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

namespace PillowCompanionFile
{
// Append only. The on-disk identifiers must survive changes to menu ordering.
constexpr EPillowCompanionPace Paces[] = {
    EPillowCompanionPace::Natural, EPillowCompanionPace::Gradual, EPillowCompanionPace::Quiet
};
constexpr EPillowControl AvatarIds[] = {
    EPillowControl::None, EPillowControl::AvatarVictoria, EPillowControl::AvatarEku,
    EPillowControl::AvatarLime, EPillowControl::AvatarChiffon, EPillowControl::AvatarChocolat
};

struct FRecord
{
    uint8 Magic[4] = {'P', 'C', 'M', 'P'};
    uint8 Version = 1;
    uint8 PaceId;
    // Zero encodes opt-out, so a disabled record cannot carry the previous choice.
    uint8 AvatarId;
    uint8 Reserved = 0;
    uint32 Checksum;

    uint32 ComputeChecksum() const
    {
        return INTEL_ORDER32(FCrc::MemCrc32(this, STRUCT_OFFSET(FRecord, Checksum)));
    }
};
static_assert(sizeof(FRecord) == 12 && STRUCT_OFFSET(FRecord, Checksum) == 8);

static bool Replace(IPlatformFile& Files, const FString& Path, const FString& Temp)
{
    // Never delete the previous selection before a successful same-directory rename.
#if PLATFORM_WINDOWS
    return ::MoveFileExW(*Files.ConvertToAbsolutePathForExternalAppForWrite(*Temp),
        *Files.ConvertToAbsolutePathForExternalAppForWrite(*Path), MOVEFILE_REPLACE_EXISTING) != 0;
#else
    return Files.MoveFile(*Path, *Temp);
#endif
}
}

bool FPillowCompanionPreferences::Save(const FString& Path) const
{
    using namespace PillowCompanionFile;
    const int32 PaceId = static_cast<int32>(Algo::IndexOf(Paces, Pace));
    const int32 AvatarId = bRememberAvatar ? static_cast<int32>(Algo::IndexOf(AvatarIds, Avatar)) : 0;
    if (Path.IsEmpty() || PaceId == INDEX_NONE || (bRememberAvatar && AvatarId <= 0)) { return false; }
    FRecord Record;
    Record.PaceId = static_cast<uint8>(PaceId);
    Record.AvatarId = static_cast<uint8>(AvatarId);
    Record.Checksum = Record.ComputeChecksum();

    IPlatformFile& Files = FPlatformFileManager::Get().GetPlatformFile();
    const FString Directory = FPaths::GetPath(Path);
    if (!Directory.IsEmpty() && !Files.CreateDirectoryTree(*Directory)) { return false; }
    const FString Temp = FPaths::CreateTempFilename(*Directory, TEXT("PillowCompanion-"));
    TUniquePtr<IFileHandle> Writer(Files.OpenWrite(*Temp));
    const bool bWritten = Writer && Writer->Write(reinterpret_cast<const uint8*>(&Record), sizeof(Record)) && Writer->Flush();
    Writer.Reset();
    if (bWritten && Replace(Files, Path, Temp)) { return true; }
    Files.DeleteFile(*Temp);
    return false;
}

FPillowCompanionPreferences FPillowCompanionPreferences::Load(const FString& Path)
{
    using namespace PillowCompanionFile;
    if (Path.IsEmpty()) { return {}; }
    TUniquePtr<IFileHandle> Reader(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Path));
    FRecord Record;
    if (!Reader || Reader->Size() != static_cast<int64>(sizeof(Record))
        || !Reader->Read(reinterpret_cast<uint8*>(&Record), sizeof(Record))
        || FMemory::Memcmp(Record.Magic, "PCMP", 4) != 0 || Record.Version != 1 || Record.Reserved != 0
        || Record.Checksum != Record.ComputeChecksum() || Record.PaceId >= UE_ARRAY_COUNT(Paces)
        || Record.AvatarId >= UE_ARRAY_COUNT(AvatarIds))
    {
        return {};
    }
    FPillowCompanionPreferences Result;
    Result.Pace = Paces[Record.PaceId];
    Result.bRememberAvatar = Record.AvatarId != 0;
    if (Result.bRememberAvatar) { Result.Avatar = AvatarIds[Record.AvatarId]; }
    return Result;
}
