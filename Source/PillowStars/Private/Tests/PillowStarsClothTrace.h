#pragma once

#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS

#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/FileHelper.h"

// Both captures keep their own leading columns and share the same skinning data.
class FPillowStarsClothTrace
{
public:
    explicit FPillowStarsClothTrace(const USkeletalMeshComponent& InRig) : Rig(InRig) {}

    bool Begin(FString& Header, const FString& Path, int32 FrameCount)
    {
        const USkeletalMesh* Mesh = Rig.GetSkeletalMeshAsset();
        if (!Mesh) { return false; }
        const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
        TArray<FName> Bones{TEXT("J_Bip_C_Hips"), TEXT("J_Bip_L_UpperLeg"), TEXT("J_Bip_R_UpperLeg"),
            TEXT("J_Bip_L_LowerLeg"), TEXT("J_Bip_R_LowerLeg"), TEXT("J_Bip_L_Foot"), TEXT("J_Bip_R_Foot"),
            TEXT("J_Bip_C_Spine"), TEXT("J_Bip_C_Chest"), TEXT("J_Bip_C_Neck"), TEXT("J_Bip_C_Head"),
            TEXT("J_Bip_L_UpperArm"), TEXT("J_Bip_R_UpperArm"), TEXT("J_Bip_L_LowerArm"), TEXT("J_Bip_R_LowerArm"),
            TEXT("J_Bip_L_Hand"), TEXT("J_Bip_R_Hand"), TEXT("J_Bip_L_Middle1"), TEXT("J_Bip_R_Middle1")};
        for (int32 Index = 0; Index < Skeleton.GetNum(); ++Index)
        {
            const FName Bone = Skeleton.GetBoneName(Index);
            const FString Name = Bone.ToString();
            if (Name.StartsWith(TEXT("PS_Drape_")) || Name.Contains(TEXT("skirt"))
                || Name.Contains(TEXT("sailor_belt")) || Name.Contains(TEXT("Ribbon_Cardigan")))
            {
                Bones.Add(Bone);
            }
        }

        // The reference row has the same schema as every frame, starting with seconds,phase.
        int32 PrefixColumns = 1;
        for (TCHAR C : Header) { PrefixColumns += C == TEXT(','); }
        FString Reference = TEXT("0,bind");
        for (int32 I = 2; I < PrefixColumns; ++I) { Reference += TEXT(",0"); }
        TArray<FTransform> Bind = Skeleton.GetRefBonePose();
        for (int32 I = 0; I < Bind.Num(); ++I)
        {
            const int32 Parent = Skeleton.GetParentIndex(I);
            if (Parent != INDEX_NONE) { Bind[I] = Bind[I] * Bind[Parent]; }
        }
        Indices.Reset(Bones.Num());
        for (const FName& Bone : Bones)
        {
            const int32 I = Rig.GetBoneIndex(Bone);
            if (!Bind.IsValidIndex(I)) { return false; }
            Indices.Add(I);
            const FString Name = Bone.ToString();
            for (const auto* Suffix : {TEXT("x"), TEXT("y"), TEXT("z"), TEXT("qx"), TEXT("qy"), TEXT("qz"),
                TEXT("qw"), TEXT("sx"), TEXT("sy"), TEXT("sz")})
            {
                Header += FString::Printf(TEXT(",%s_%s"), *Name, Suffix);
            }
            Append(Reference, Bind[I]);
        }
        Header += TEXT("\n");
        Header.Reserve(FrameCount * (PrefixColumns * 10 + Bones.Num() * 115));
        return FFileHelper::SaveStringToFile(Header + Reference + TEXT("\n"), *(Path + TEXT("-bind.csv")),
            FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    }

    void AppendFrame(FString& Trace) const
    {
        for (int32 I : Indices) { Append(Trace, Rig.GetBoneTransform(I)); }
        Trace += TEXT("\n");
    }

private:
    static void Append(FString& Row, const FTransform& T)
    {
        const FVector P = T.GetLocation(), S = T.GetScale3D();
        const FQuat Q = T.GetRotation();
        Row += FString::Printf(TEXT(",%.4f,%.4f,%.4f,%.8f,%.8f,%.8f,%.8f,%.5f,%.5f,%.5f"),
            P.X, P.Y, P.Z, Q.X, Q.Y, Q.Z, Q.W, S.X, S.Y, S.Z);
    }

    const USkeletalMeshComponent& Rig;
    TArray<int32> Indices;
};

#endif
