#include "PillowStarsCompanion.h"
#include "PillowStarsCompanionProps.h"
#include "PillowStarsMotionLibrary.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ReferenceSkeleton.h"

DEFINE_LOG_CATEGORY_STATIC(LogPillowStarsCompanion, Log, All);

namespace
{
const FName Tint(TEXT("Tint"));
const FName CompanionTint(TEXT("CompanionTint"));
const FName CompanionFade(TEXT("CompanionFade"));
const FName CompanionBase(TEXT("CompanionBase"));
const FName CompanionCutoff(TEXT("CompanionAlphaCutoff"));
const FName BedCenter(TEXT("CompanionBedCenter"));
const FName BedOutward(TEXT("CompanionBedOutward"));
const FName BedHalfExtents(TEXT("CompanionBedHalfExtents"));
const FName BedEnabled(TEXT("CompanionBedEnabled"));
const FName PillowCenter(TEXT("CompanionPillowCenter"));
const FName PillowOutward(TEXT("CompanionPillowOutward"));
const FName PillowHalfExtents(TEXT("CompanionPillowHalfExtents"));
const FName PillowUp(TEXT("CompanionPillowUp"));
const FName PillowEnabled(TEXT("CompanionPillowEnabled"));
const FName BlinkMorph(TEXT("Blink"));
const FName HeadBone(TEXT("J_Bip_C_Head"));
const FName NeckBone(TEXT("J_Bip_C_Neck"));
const FName HipsBone(TEXT("J_Bip_C_Hips"));
const FName ChestBone(TEXT("J_Bip_C_Chest"));
const FName SpineBone(TEXT("J_Bip_C_Spine"));
const FName BedShiftCurve(TEXT("PillowBedShift"));
const FName BedTurnCurve(TEXT("PillowBedTurn"));
const FName BedPivotCurve(TEXT("PillowBedPivot"));
#if !UE_BUILD_SHIPPING
TAutoConsoleVariable<int32> CVarBedOcclusion(TEXT("pillowstars.BedOcclusion"), 1,
    TEXT("Enable the companion's calibrated mattress and pillow masks. Set to 0 for a comparison capture."));
#endif
constexpr TCHAR AwakePosePath[] = TEXT("/Game/PillowStars/Companion/SeatedOpen.SeatedOpen");
constexpr TCHAR RestPosePath[] = TEXT("/Game/PillowStars/Companion/SeatedClosed.SeatedClosed");
constexpr TCHAR LyingAwakePath[] = TEXT("/Game/PillowStars/Companion/LyingOpen.LyingOpen");
constexpr TCHAR LyingRestPath[] = TEXT("/Game/PillowStars/Companion/LyingClosed.LyingClosed");
constexpr TCHAR DefaultMotionFolder[] = TEXT("/Game/PillowStars/Companion/Motion");
const TCHAR* const PoseClipNames[] = {TEXT("SeatToBack"), TEXT("BackToSide"), TEXT("SideToProne")};
const FLinearColor CloudColor(0.115f, 0.087f, 0.069f);
const FLinearColor FaceColor(0.18f, 0.135f, 0.101f);
const FLinearColor EyeColor(0.018f, 0.011f, 0.009f);
const FLinearColor BedColor(0.036f, 0.039f, 0.052f);

constexpr double PlacementClearance = 40.0;
constexpr double HeadCenterFromJoint = 10.0;
constexpr double SolidHeadRadius = 18.0;
constexpr double SolidTorsoRadius = 20.0;
constexpr double ViewerRadius = 8.0;
constexpr double ContactBoundsMargin = 29.0;
constexpr double FingertipRadius = 0.9;
constexpr double PalmRadius = 3.2;
constexpr float RestVisibilityThreshold = 0.90f;
constexpr float AuthoredFadeStart = 0.82f;
constexpr float MaxPoseStepSeconds = 1.0f / 15.0f;
constexpr double EntranceHalfStance = 11.0;
constexpr double MinimumFootLane = 11.0;
constexpr double ArrivalSitSeconds = 1.38;
constexpr double WalkClipFrames = 39.0;
constexpr double SoleClearance = 0.38;
constexpr double HipRecoveryCmPerSecond = 16.0;
constexpr double FloorCorrectionBlendCm = 0.55;

struct FCompanionMotionAssets
{
    USkeletalMesh* Mesh = nullptr;
    TArray<TObjectPtr<UAnimSequence>> Clips;
    UAnimSequence* Walk = nullptr;
};

enum class EMotionUse : uint8 { Default, Personal, Guest };

bool LoadCompanionMotion(const FString& Folder, FCompanionMotionAssets& Assets, EMotionUse Use)
{
    const auto PathFor = [&Folder](const TCHAR* Asset)
    {
        return Folder / FString::Printf(TEXT("%s.%s"), Asset, Asset);
    };
    Assets.Mesh = LoadObject<USkeletalMesh>(nullptr, *PathFor(TEXT("CompanionRig")), nullptr, LOAD_NoWarn);
    if (!Assets.Mesh || !Assets.Mesh->FindMorphTarget(BlinkMorph))
    {
        return false;
    }
    const auto LoadClip = [&Assets, &PathFor](const TCHAR* Name) -> UAnimSequence*
    {
        UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, *PathFor(Name), nullptr, LOAD_NoWarn);
        return Clip && Clip->GetSkeleton() == Assets.Mesh->GetSkeleton() && Clip->GetPlayLength() > UE_KINDA_SMALL_NUMBER
            ? Clip : nullptr;
    };
    Assets.Walk = LoadClip(TEXT("NaturalWalk"));
    if (!Assets.Walk && Use != EMotionUse::Default) { return false; }
    if (Use == EMotionUse::Guest) { return true; }
    for (const TCHAR* Name : PoseClipNames)
    {
        UAnimSequence* Clip = LoadClip(Name);
        if (!Clip)
        {
            return false;
        }
        Assets.Clips.Add(Clip);
    }
    return true;
}

struct FWalkFootTiming
{
    double Touch;
    double Transfer;
    double Lift;
    double Release;
};

// NaturalWalk samples where the incoming shoe reaches its horizontal foothold.
constexpr FWalkFootTiming WalkFootTiming[2]{{0.65, 13.0, 19.1, 23.1}, {20.35, 32.0, 38.5, 43.2}};

FTransform PlantShoe(const FTransform& Foot, const FVector& Pivot, const FVector& Anchor, double Heading)
{
    FTransform Planted = Foot;
    const double Angle = FMath::FindDeltaAngleDegrees(Foot.Rotator().Yaw, Heading);
    Planted.SetRotation(FQuat(FVector::UpVector, FMath::DegreesToRadians(Angle)) * Foot.GetRotation());
    Planted.SetLocation(Anchor - Planted.TransformVector(Pivot));
    return Planted;
}

FRotator FaceViewer(const FVector& FacingDirection)
{
    return FRotator(0.0, FacingDirection.GetSafeNormal2D().Rotation().Yaw, 0.0);
}

bool HitFigureSphere(const FVector& Origin, const FVector& Direction, const FVector& Center, double Radius,
    double& Closest)
{
    const FVector Difference = Origin - Center;
    const double B = Direction.Dot(Difference);
    const double H = B * B - (Difference.SquaredLength() - Radius * Radius);
    if (H < 0.0 || B > Radius)
    {
        return false;
    }
    const double Hit = FMath::Max(0.0, -B - FMath::Sqrt(H));
    if (Hit >= Closest || -B + FMath::Sqrt(H) < 0.0)
    {
        return false;
    }
    Closest = Hit;
    return true;
}

FVector BedPivotLocation(const FTransform& Seat, const FTransform& Rest, double Turn)
{
    if (Turn <= 0.0)
    {
        return Seat.GetLocation();
    }
    if (Turn >= 1.0)
    {
        return Rest.GetLocation();
    }

    const FVector Travel = Rest.GetLocation() - Seat.GetLocation();
    const double Yaw = FMath::FindDeltaAngleDegrees(Seat.Rotator().Yaw, Rest.Rotator().Yaw);
    // Both edges pivot about a loaded hand. Arbitrary manual headings have no known pivot.
    if (FMath::Abs(FMath::Abs(Yaw) - 90.0) > 20.0 || Travel.SizeSquared2D() <= UE_KINDA_SMALL_NUMBER)
    {
        return FMath::Lerp(Seat.GetLocation(), Rest.GetLocation(), Turn);
    }

    // In seated local coordinates, P - Rotate(P, Yaw) must equal the full planar travel.
    const FVector LocalTravel = Seat.GetRotation().UnrotateVector(Travel);
    const double Radians = FMath::DegreesToRadians(Yaw);
    const double OneMinusCos = 1.0 - FMath::Cos(Radians);
    const double Sin = FMath::Sin(Radians);
    const double Determinant = 2.0 * OneMinusCos;
    const FVector Pivot(
        (OneMinusCos * LocalTravel.X - Sin * LocalTravel.Y) / Determinant,
        (Sin * LocalTravel.X + OneMinusCos * LocalTravel.Y) / Determinant,
        0.0);
    const FQuat Sweep(FVector::UpVector, Turn * Radians);
    const FVector LocalOffset = Pivot - Sweep.RotateVector(Pivot) + FVector(0.0, 0.0, LocalTravel.Z * Turn);
    return Seat.GetLocation() + Seat.GetRotation().RotateVector(LocalOffset);
}

USceneComponent* AddPivot(AActor* Owner, USceneComponent* Parent, const FVector& Location)
{
    USceneComponent* Pivot = NewObject<USceneComponent>(Owner);
    Pivot->SetupAttachment(Parent);
    Pivot->SetRelativeLocation(Location);
    Pivot->SetVisibility(false);
    Pivot->RegisterComponent();
    return Pivot;
}

UStaticMeshComponent* AddPart(AActor* Owner, USceneComponent* Parent, UStaticMesh* Mesh,
    UMaterialInterface* Material, const FVector& Location, const FVector& Scale)
{
    UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Owner);
    Part->SetupAttachment(Parent);
    Part->SetStaticMesh(Mesh);
    if (Material)
    {
        Part->SetMaterial(0, Material);
    }
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetCastShadow(false);
    Part->SetRelativeLocation(Location);
    Part->SetRelativeScale3D(Scale);
    Part->SetVisibility(false);
    Part->RegisterComponent();
    return Part;
}
}

void UPillowStarsCompanionRig::FindContactBones()
{
    // A replacement skeleton can have the same bone count and different rest lengths.
    CachedStand.Reset();
    // Some personal outfits extend well past the knuckles. The cuff covers the
    // mouth on these rigs, so the wrist needs to stop lower than a bare hand.
    const FString RigPath = GetSkeletalMeshAsset()->GetPathName();
    CuffClearance = RigPath.Contains(TEXT("/LocalAvatars/Chiffon/")) ? 5.5f
        : (RigPath.Contains(TEXT("/LocalAvatars/Lime/")) ? 3.6f : 0.0f);
    HeadIndex = GetBoneIndex(HeadBone);
    EyeIndices[0] = GetBoneIndex(TEXT("J_Adj_L_FaceEye"));
    EyeIndices[1] = GetBoneIndex(TEXT("J_Adj_R_FaceEye"));
    HipsIndex = GetBoneIndex(HipsBone);
    NeckIndex = GetBoneIndex(NeckBone);
    ChestIndex = GetBoneIndex(ChestBone);
    SpineIndex = GetBoneIndex(SpineBone);
    const FReferenceSkeleton& Skeleton = GetSkeletalMeshAsset()->GetRefSkeleton();
    ReferencePose.SetNum(Skeleton.GetNum());
    MirrorPartners.SetNum(Skeleton.GetNum());
    Parents.SetNum(Skeleton.GetNum());
    Subtrees.Reset();
    Subtrees.SetNum(Skeleton.GetNum());
    HeadChildren.Reset();
    TailSegments.Reset();
    UpperBodyBones.Reset();
    HeadAndNeckBones.Reset();
    const auto BuildLimb = [&](const TCHAR* Side, const TCHAR* Upper, const TCHAR* Lower, const TCHAR* End,
        const TCHAR* Extension)
    {
        const auto Find = [&](const TCHAR* Part) { return GetBoneIndex(FName(*(FString(TEXT("J_Bip_")) + Side + Part))); };
        return FLimb{Find(Upper), Find(Lower), Find(End), Find(Extension)};
    };
    Legs[0] = BuildLimb(TEXT("L_"), TEXT("UpperLeg"), TEXT("LowerLeg"), TEXT("Foot"), TEXT("ToeBase"));
    Legs[1] = BuildLimb(TEXT("R_"), TEXT("UpperLeg"), TEXT("LowerLeg"), TEXT("Foot"), TEXT("ToeBase"));
    Arms[0] = BuildLimb(TEXT("L_"), TEXT("UpperArm"), TEXT("LowerArm"), TEXT("Hand"), TEXT("Middle1"));
    Arms[1] = BuildLimb(TEXT("R_"), TEXT("UpperArm"), TEXT("LowerArm"), TEXT("Hand"), TEXT("Middle1"));
    IndexFingerBones[0] = GetBoneIndex(TEXT("J_Bip_L_Index1"));
    IndexFingerBones[1] = GetBoneIndex(TEXT("J_Bip_R_Index1"));
    LittleFingerBones[0] = GetBoneIndex(TEXT("J_Bip_L_Little1"));
    LittleFingerBones[1] = GetBoneIndex(TEXT("J_Bip_R_Little1"));
    LeftRingIndex = GetBoneIndex(TEXT("J_Bip_L_Ring1"));
    RightRingIndex = GetBoneIndex(TEXT("J_Bip_R_Ring1"));
    for (int32 Index = 0; Index < Skeleton.GetNum(); ++Index)
    {
        const int32 Parent = Skeleton.GetParentIndex(Index);
        const FString Name = Skeleton.GetBoneName(Index).ToString();
        if (Parent != INDEX_NONE && Name.StartsWith(TEXT("Tail"))
            && Skeleton.GetBoneName(Parent).ToString().StartsWith(TEXT("Tail")))
        {
            TailSegments.Add(Index);
        }
        const bool bLeft = Name.Contains(TEXT("_L_"), ESearchCase::CaseSensitive);
        const FString Twin = bLeft ? Name.Replace(TEXT("_L_"), TEXT("_R_"), ESearchCase::CaseSensitive)
            : Name.Replace(TEXT("_R_"), TEXT("_L_"), ESearchCase::CaseSensitive);
        const int32 Partner = Twin == Name ? Index : Skeleton.FindBoneIndex(FName(*Twin));
        MirrorPartners[Index] = Partner == INDEX_NONE ? Index : Partner;
        Parents[Index] = Parent;
        ReferencePose[Index] = Skeleton.GetRefBonePose()[Index];
        if (Parent != INDEX_NONE)
        {
            ReferencePose[Index] = ReferencePose[Index] * ReferencePose[Parent];
        }
        for (int32 Joint = Index; Joint != INDEX_NONE; Joint = Parents[Joint])
        {
            Subtrees[Joint].Add(Index);
        }
        if (HeadIndex != INDEX_NONE && Index > HeadIndex && Skeleton.BoneIsChildOf(Index, HeadIndex))
        {
            HeadChildren.Add(Index);
        }
        if (SpineIndex != INDEX_NONE && (Index == SpineIndex || Skeleton.BoneIsChildOf(Index, SpineIndex)))
        {
            UpperBodyBones.Add(Index);
        }
        if (NeckIndex != INDEX_NONE && (Index == NeckIndex || Skeleton.BoneIsChildOf(Index, NeckIndex)))
        {
            HeadAndNeckBones.Add(Index);
        }
    }
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FLimb& Leg = Legs[Side];
        if (!Leg.IsValid() || !ReferencePose.IsValidIndex(Leg.Extension))
        {
            continue;
        }
        const FTransform& Foot = ReferencePose[Leg.End];
        const FTransform& Toe = ReferencePose[Leg.Extension];
        // Fit the two load points to the heel and forefoot of the mesh in the reference pose.
        ShoeOffsets[Side][0] = Foot.InverseTransformVector(Side == 0
            ? FVector(-2.13, 0.47, -14.75) : FVector(-3.23, -0.47, -14.57));
        ShoeOffsets[Side][1] = Toe.InverseTransformVector(Side == 0
            ? FVector(2.14, 0.30, -7.48) : FVector(1.84, -0.30, -7.54));
    }
    FindGarmentBones();
}

bool UPillowStarsCompanionRig::SupportsEntrance() const
{
    return Legs[0].IsValid() && Legs[1].IsValid() && ReferencePose.IsValidIndex(Legs[0].Extension)
        && ReferencePose.IsValidIndex(Legs[1].Extension) && Arms[0].IsValid() && Arms[1].IsValid()
        && ReferencePose.IsValidIndex(ChestIndex) && ReferencePose.IsValidIndex(HeadIndex);
}

void UPillowStarsCompanionRig::ResetWalkContacts()
{
    WalkHipDrop = 0.0;
    LastWalkSolveTime = -1.0;
    for (FWalkFootPlant& Plant : WalkPlants)
    {
        Plant = {};
    }
}

int32 UPillowStarsCompanionRig::GetUnloadedWalkFoot(const FTransform& Floor) const
{
    const double LeftWeight = WalkPlants[0].Weight;
    const double RightWeight = WalkPlants[1].Weight;
    if (!FMath::IsNearlyEqual(LeftWeight, RightWeight, 0.05))
    {
        return LeftWeight < RightWeight ? 0 : 1;
    }
    const FVector LeftToRight = GetBoneTransform(Legs[1].End).GetLocation() - GetBoneTransform(Legs[0].End).GetLocation();
    return (LeftToRight | Floor.GetUnitAxis(EAxis::X)) > 0.0 ? 0 : 1;
}

void UPillowStarsCompanionRig::CaptureStandingFeet(FPillowCompanionEntrancePose& Step) const
{
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FLimb& Leg = Legs[Side];
        const FWalkFootPlant& Plant = WalkPlants[Side];
        const bool bPlanted = Plant.Weight > 0.5;
        const int32 Pivot = bPlanted ? Plant.Pivot : 0;
        const int32 Bone = Pivot == 0 ? Leg.End : Leg.Extension;
        const FTransform Foot = GetBoneTransform(Leg.End);
        const double Yaw = bPlanted ? Plant.Heading : Foot.Rotator().Yaw;
        Step.FootYaw[Side] = FRotator(0.0, Yaw - ReferencePose[Leg.End].Rotator().Yaw, 0.0).Quaternion();
        const FVector Sole = bPlanted ? Plant.Anchor : GetBoneTransform(Bone).TransformPosition(ShoeOffsets[Side][Pivot]);
        const FVector RestOffset = ReferencePose[Bone].TransformPosition(ShoeOffsets[Side][Pivot]) - ReferencePose[Leg.End].GetLocation();
        Step.Feet[Side] = Sole - Step.FootYaw[Side].RotateVector(RestOffset);
        Step.Feet[Side].Z = Step.Floor.GetLocation().Z;
    }

    const FVector Right = Step.Floor.GetUnitAxis(EAxis::Y);
    const double Width = (Step.Feet[1] - Step.Feet[0]) | Right;
    const int32 FreeSide = WalkPlants[0].Weight >= WalkPlants[1].Weight ? 1 : 0;
    Step.Feet[FreeSide] += Right * (FMath::Max(0.0, MinimumFootLane + 1.0 - Width) * (FreeSide == 0 ? -1.0 : 1.0));
}

#if WITH_DEV_AUTOMATION_TESTS
bool UPillowStarsCompanionRig::GetWalkFootContact(int32 Side, FVector& Sole, FVector& Anchor, int32& Pivot, double& Weight) const
{
    if (Side < 0 || Side >= 2 || WalkPlants[Side].Pivot == INDEX_NONE)
    {
        return false;
    }
    const FWalkFootPlant& Plant = WalkPlants[Side];
    const FLimb& Leg = Legs[Side];
    Pivot = Plant.Pivot;
    Weight = Plant.Weight;
    Anchor = Plant.Anchor;
    Sole = GetBoneTransform(Pivot == 0 ? Leg.End : Leg.Extension).TransformPosition(ShoeOffsets[Side][Pivot]);
    return true;
}
#endif

void UPillowStarsCompanionRig::RotateJoint(TArray<FTransform>& Pose, int32 Joint, const FQuat& Rotation) const
{
    if (!Pose.IsValidIndex(Joint) || Rotation.IsIdentity())
    {
        return;
    }
    const FVector Pivot = Pose[Joint].GetLocation();
    for (const int32 Index : Subtrees[Joint])
    {
        if (Pose.IsValidIndex(Index))
        {
            FTransform& Bone = Pose[Index];
            Bone.SetLocation(Pivot + Rotation.RotateVector(Bone.GetLocation() - Pivot));
            Bone.SetRotation(Rotation * Bone.GetRotation());
        }
    }
}

void UPillowStarsCompanionRig::AimJoint(TArray<FTransform>& Pose, int32 Joint, int32 Child, const FVector& Direction) const
{
    if (Pose.IsValidIndex(Joint) && Pose.IsValidIndex(Child) && !Direction.IsNearlyZero())
    {
        const FVector Original = (Pose[Child].GetLocation() - Pose[Joint].GetLocation()).GetSafeNormal();
        if (!Original.IsNearlyZero())
        {
            RotateJoint(Pose, Joint, FQuat::FindBetweenNormals(Original, Direction.GetSafeNormal()));
        }
    }
}

void UPillowStarsCompanionRig::SolveLimb(TArray<FTransform>& Pose, const FLimb& Limb, const FVector& Target,
    const FVector& Pole) const
{
    if (!Limb.IsValid() || !Pose.IsValidIndex(Limb.End))
    {
        return;
    }
    const FVector Start = Pose[Limb.Upper].GetLocation();
    const FVector Bend = Pose[Limb.Lower].GetLocation();
    const FVector End = Pose[Limb.End].GetLocation();
    const double UpperLength = FVector::Distance(Start, Bend);
    const double LowerLength = FVector::Distance(Bend, End);
    if (FMath::Min(UpperLength, LowerLength) <= 0.1)
    {
        return;
    }
    const FVector Reach = Target - Start;
    const FVector Axis = Reach.GetSafeNormal(UE_SMALL_NUMBER, (End - Start).GetSafeNormal());
    const double Distance = FMath::Clamp(Reach.Length(), FMath::Abs(UpperLength - LowerLength) + 0.1,
        UpperLength + LowerLength - 0.15);
    const double Along = (UpperLength * UpperLength - LowerLength * LowerLength + Distance * Distance) / (2.0 * Distance);
    FVector BendAxis = FVector::VectorPlaneProject(Pole, Axis).GetSafeNormal();
    if (BendAxis.IsNearlyZero())
    {
        FVector Unused;
        Axis.FindBestAxisVectors(BendAxis, Unused);
    }
    const FVector Elbow = Axis * Along + BendAxis * FMath::Sqrt(FMath::Max(0.0, UpperLength * UpperLength - Along * Along));
    AimJoint(Pose, Limb.Upper, Limb.Lower, Elbow);
    AimJoint(Pose, Limb.Lower, Limb.End, Start + Axis * Distance - Pose[Limb.Lower].GetLocation());
}

void UPillowStarsCompanionRig::ApplyWalkContacts(TArray<FTransform>& Pose, const FPillowCompanionEntrancePose& Step)
{
    const bool bHasWalkPose = Step.bWalking || Step.WalkBlend > UE_KINDA_SMALL_NUMBER;
    if (!bHasWalkPose && WalkHipDrop > -0.015)
    {
        ResetWalkContacts();
        return;
    }

    const FTransform& ToWorld = GetComponentTransform();
    const double FloorHeight = Step.Floor.GetLocation().Z;
    const FQuat HipFacing = Pose[HipsIndex].GetRotation() * ReferencePose[HipsIndex].GetRotation().Inverse();
    FTransform SolvedFeet[2];
    FVector BendDirections[2];
    double HipDrop = 0.0;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FLimb& Leg = Legs[Side];
        FWalkFootPlant& Plant = WalkPlants[Side];
        const FTransform Foot = Pose[Leg.End] * ToWorld;
        const FVector Forefoot = (Pose[Leg.Extension] * ToWorld).TransformPosition(ShoeOffsets[Side][1]);
        const FVector Pivots[2]{ShoeOffsets[Side][0], Foot.InverseTransformPosition(Forefoot)};
        double FlightClearance = 0.0;

        if (Step.bWalking)
        {
            const FWalkFootTiming& Timing = WalkFootTiming[Side];
            const double SinceTouch = Step.WalkCycle * WalkClipFrames - Timing.Touch;
            const int32 Stride = FMath::FloorToInt(SinceTouch / WalkClipFrames);
            const double Phase = Timing.Touch + SinceTouch - Stride * WalkClipFrames;
            if (Phase < Timing.Release)
            {
                const int32 Pivot = Phase < Timing.Transfer ? 0 : 1;
                if (Plant.Pivot != Pivot || Plant.Stride != Stride)
                {
                    // Transfer the load around the shoe that is already on the floor.
                    // The toe acquires its anchor from that pose as the heel starts rising.
                    const bool bTransferring = Plant.Pivot != INDEX_NONE && Plant.Stride == Stride;
                    const FTransform ContactFoot = bTransferring
                        ? PlantShoe(Foot, Pivots[Plant.Pivot], Plant.Anchor, Plant.Heading) : Foot;
                    Plant = {ContactFoot.TransformPosition(Pivots[Pivot]), ContactFoot.Rotator().Yaw, 0.0, Stride, Pivot};
                    Plant.Anchor.Z = FloorHeight + SoleClearance;
                }
                Plant.Weight = FMath::SmoothStep(Timing.Touch, Timing.Touch + 1.55, Phase)
                    * (1.0 - FMath::SmoothStep(Timing.Lift, Timing.Release, Phase));
            }
            else
            {
                Plant = {};
                // The retargeted shoe reaches floor height before it finishes moving forward.
                // Keep it clear while it approaches its foothold, then finish the descent there.
                const double FramesToTouch = Timing.Touch + WalkClipFrames - Phase;
                FlightClearance = 2.8 * FMath::SmoothStep(0.0, 4.2, FramesToTouch)
                    * (1.0 - FMath::SmoothStep(4.5, 6.5, FramesToTouch));
            }
        }
        else
        {
            Plant.Weight = FMath::Min(Plant.Weight, Step.WalkBlend * 3.0);
        }

        FTransform Target = Foot;
        if (Plant.Pivot != INDEX_NONE && Plant.Weight > UE_SMALL_NUMBER)
        {
            Target.Blend(Foot, PlantShoe(Foot, Pivots[Plant.Pivot], Plant.Anchor, Plant.Heading), Plant.Weight);
        }
        if (bHasWalkPose)
        {
            const double Lowest = FMath::Min(Target.TransformPosition(Pivots[0]).Z, Target.TransformPosition(Pivots[1]).Z);
            const double Gap = FloorHeight + FlightClearance - Lowest;
            // A smooth maximum takes up the last fraction of a centimeter without a vertical velocity step.
            const double Lift = FMath::Abs(Gap) < FloorCorrectionBlendCm
                ? FMath::Square(Gap + FloorCorrectionBlendCm) / (4.0 * FloorCorrectionBlendCm) : FMath::Max(0.0, Gap);
            Target.AddToTranslation(FVector(0.0, 0.0, Lift));
        }
        SolvedFeet[Side] = Target.GetRelativeTransform(ToWorld);

        const FVector Hip = Pose[Leg.Upper].GetLocation();
        const FVector Knee = Pose[Leg.Lower].GetLocation();
        const FVector RawLegAxis = (Pose[Leg.End].GetLocation() - Hip).GetSafeNormal();
        const FVector Forward = HipFacing.RotateVector(FVector(1.0, Side == 0 ? -0.1 : 0.1, 0.0));
        const FVector AnatomicPole = FVector::VectorPlaneProject(Forward, RawLegAxis).GetSafeNormal(UE_SMALL_NUMBER, Forward);
        const FVector RawPole = FVector::VectorPlaneProject(Knee - Hip, RawLegAxis);
        const FVector MeasuredPole = RawPole.GetSafeNormal(UE_SMALL_NUMBER, AnatomicPole);
        // Near extension, small retargeting changes can flip the measured bend plane across the leg axis.
        const double PoleWeight = FMath::SmoothStep(0.35, 1.65, RawPole.Length())
            * FMath::SmoothStep(0.0, 0.7, AnatomicPole | MeasuredPole);
        BendDirections[Side] = FMath::Lerp(AnatomicPole, MeasuredPole, PoleWeight);
        if (Plant.Weight > UE_SMALL_NUMBER)
        {
            const double Reach = FVector::Distance(Hip, Knee) + FVector::Distance(Knee, Pose[Leg.End].GetLocation()) - 0.30;
            const FVector Ankle = SolvedFeet[Side].GetLocation();
            const double VerticalReach = FMath::Sqrt(FMath::Max(0.0, FMath::Square(Reach) - FVector::DistSquared2D(Hip, Ankle)));
            HipDrop = FMath::Min(HipDrop, Ankle.Z + VerticalReach - Hip.Z);
        }
    }

    const double Delta = FMath::Clamp(Step.Elapsed - LastWalkSolveTime, 0.0, static_cast<double>(MaxPoseStepSeconds));
    LastWalkSolveTime = Step.Elapsed;
    const double RequiredDrop = FMath::Max(HipDrop, -7.0);
    // Follow a planted leg's reach immediately. Releasing that constraint can't kick the pelvis up.
    const double Recovery = FMath::FInterpTo(WalkHipDrop, RequiredDrop, Delta, 8.0);
    WalkHipDrop = FMath::Min(Recovery, WalkHipDrop + HipRecoveryCmPerSecond * Delta);
    WalkHipDrop = FMath::Min(WalkHipDrop, RequiredDrop);
    const FVector SupportCompression(0.0, 0.0, WalkHipDrop);
    if (!SupportCompression.IsNearlyZero())
    {
        for (FTransform& Bone : Pose)
        {
            Bone.AddToTranslation(SupportCompression);
        }
    }
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FLimb& Leg = Legs[Side];
        const FTransform& Target = SolvedFeet[Side];
        if (!Pose[Leg.End].GetLocation().Equals(Target.GetLocation(), 0.01))
        {
            SolveLimb(Pose, Leg, Target.GetLocation(), BendDirections[Side]);
        }
        const FQuat Rotation = Target.GetRotation() * Pose[Leg.End].GetRotation().Inverse();
        RotateJoint(Pose, Leg.End, Rotation);
    }
}

void UPillowStarsCompanionRig::ApplyEntrance(TArray<FTransform>& Pose)
{
    if (!Entrance || Pose.Num() != ReferencePose.Num())
    {
        CachedStand.Reset();
        return;
    }
    const FPillowCompanionEntrancePose& Step = *Entrance;
    if (Step.WalkBlend >= 1.0 - UE_KINDA_SMALL_NUMBER)
    {
        CachedStand.Reset();
        return;
    }
    // Once both feet are down, elapsed time only affects a wave, and the
    // step phase only affects a weighted stride. Never reuse a moving pose.
    const bool bPlanted = !Step.bWalking && !Step.bTurning && !Step.DoorHandle && !Step.bClosingDoor
        && Step.WalkBlend == 0.0 && Step.Sit == 0.0 && Step.TurnWeight == 0.0 && Step.TurnLead == 0.0
        && Step.Peek == 0.0 && Step.Wave == 0.0 && Step.FootLift[0] == 0.0 && Step.FootLift[1] == 0.0;
    const FTransform& World = GetComponentTransform();
    if (bPlanted && CachedStand && CachedStandWorld.Equals(World, 0.0) && CachedStand->Floor.Equals(Step.Floor, 0.0)
        && CachedStand->Feet[0] == Step.Feet[0] && CachedStand->Feet[1] == Step.Feet[1]
        && CachedStand->FootYaw[0] == Step.FootYaw[0] && CachedStand->FootYaw[1] == Step.FootYaw[1])
    {
#if WITH_DEV_AUTOMATION_TESTS
        ++StandCacheHits;
#endif
        for (int32 Index = 0; Index < Pose.Num(); ++Index) { Pose[Index] = StandingScratch[Index]; }
        return;
    }
    CachedStand.Reset();
    TArray<FTransform>& Standing = StandingScratch;
    Standing = ReferencePose;
    const double Sway = FMath::Sin(Step.StepPhase);
    const double Stride = FMath::Clamp(Step.TurnWeight / 0.42, 0.0, 1.0);
    const double WeightShift = Sway * Stride;
    RotateJoint(Standing, HipsIndex, FRotator(0.0, 2.1 * WeightShift, -1.8 * WeightShift).Quaternion());
    FVector Ankles[2];
    // Rise slightly over the supporting leg and return to the standing
    // height at double support, so the start of the sit cannot rebound.
    FVector HipOffset(0.0, 3.8 * WeightShift, -4.5 + 0.45 * FMath::Square(WeightShift));
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FLimb& Leg = Legs[Side];
        const FVector Thigh = Standing[Leg.Upper].GetLocation();
        const FVector Knee = Standing[Leg.Lower].GetLocation();
        const FVector Foot = ReferencePose[Leg.End].GetLocation();
        Ankles[Side] = Step.Floor.InverseTransformPosition(Step.Feet[Side]) + FVector(0.0, 0.0, Foot.Z + Step.FootLift[Side]);
        const double Length = FVector::Distance(Thigh, Knee) + FVector::Distance(Knee, Foot) - 0.46;
        const double Reach = FMath::Sqrt(FMath::Max(0.0, FMath::Square(Length) - FVector::DistSquared2D(Thigh + HipOffset, Ankles[Side])));
        HipOffset.Z = FMath::Min(HipOffset.Z, Ankles[Side].Z + Reach - Thigh.Z);
    }
    HipOffset.Z = FMath::Max(HipOffset.Z, -15.0);
    for (FTransform& Bone : Standing)
    {
        Bone.AddToTranslation(HipOffset);
    }

    // The legs solve toward floor-space ankles. The stance foot remains planted as the root moves.
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FLimb& Leg = Legs[Side];
        const FTransform& ReferenceFoot = ReferencePose[Leg.End];
        const double Sign = Side == 0 ? -1.0 : 1.0;
        const FQuat AnkleYaw = Step.Floor.GetRotation().Inverse() * Step.FootYaw[Side];
        const FVector KneeForward = FMath::Lerp(FVector(1.0, Sign * 0.13, 0.0),
            AnkleYaw.RotateVector(FVector(1.0, Sign * 0.13, 0.0)), 0.6);
        SolveLimb(Standing, Leg, Ankles[Side], KneeForward);
        const FQuat FootRotation = AnkleYaw * ReferenceFoot.GetRotation();
        RotateJoint(Standing, Leg.End, FootRotation * Standing[Leg.End].GetRotation().Inverse());
    }

    const double ReachLean = Step.bClosingDoor ? 14.0 : 6.0;
    RotateJoint(Standing, ChestIndex, FRotator(-ReachLean * Step.Peek - 2.4 * Stride, -4.3 * WeightShift,
        2.5 * Step.Peek + 3.2 * WeightShift).Quaternion());
    RotateJoint(Standing, HeadIndex, FRotator(3.6 * Step.Peek + 0.7 * Stride,
        -7.0 * Step.Peek + 1.6 * WeightShift, -7.0 * Step.Peek - 1.0 * WeightShift).Quaternion());

    const FVector Handle = Step.DoorHandle.IsSet() ? Step.Floor.InverseTransformPosition(*Step.DoorHandle) : FVector::ZeroVector;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FLimb& Arm = Arms[Side];
        const double Sign = Side == 0 ? -1.0 : 1.0;
        const FVector Shoulder = Standing[Arm.Upper].GetLocation();
        const double Swing = 6.2 * FMath::Sin(Step.StepPhase - 0.42) * Stride * Sign;
        const double Follow = FMath::Sin(Step.StepPhase - 0.87) * Stride * Sign;
        // Keep the wrists clear of the skirt as the gait releases. The
        // outside hand trails the shoulders through the change of direction.
        const double ReachForward = 5.2 + Swing + Sign * 0.18 * Step.TurnLead + 1.8 * Follow;
        const FVector RestElbow = Standing[Arm.Lower].GetLocation();
        const double Length = FVector::Distance(Shoulder, RestElbow) + FVector::Distance(RestElbow, Standing[Arm.End].GetLocation());
        FVector Target = Shoulder + FVector(ReachForward, Sign * (10.7 + 1.35 * Stride),
            -0.92 * Length + FMath::Max(0.0, ReachForward) * 0.21);
        FVector HandFacing(0.19 + Follow * 0.14, 0.05 * Sign + 0.055 * Stride * Sway, -1.0);
        if (Side == Step.DoorHand && Step.DoorHandle.IsSet())
        {
            const FVector Reach = (Handle - Shoulder).GetSafeNormal();
            const FVector WristOffset = Step.bClosingDoor ? Reach * 3.5 + FVector(0.0, 0.0, 3.0) : Reach * 5.0;
            Target = FMath::Lerp(Target, Handle - WristOffset, FMath::SmoothStep(0.0, 0.8, Step.Peek));
            HandFacing = FMath::Lerp(HandFacing, Step.bClosingDoor ? Reach * 0.65 + FVector::UpVector : Reach, Step.Peek);
        }
        else if (Side == 1 && Step.Wave > 0.0)
        {
            const double WaveAngle = FMath::Sin(Step.Elapsed * 8.0);
            Target = FMath::Lerp(Target, Shoulder + FVector(20.0, 12.0 + 4.8 * WaveAngle, 6.0), Step.Wave);
            HandFacing = FMath::Lerp(HandFacing, FVector(0.28, 0.31 * WaveAngle, 1.0), Step.Wave);
        }
        const double Reaching = Side == Step.DoorHand && Step.DoorHandle.IsSet() ? Step.Peek : (Side ? Step.Wave : 0.0);
        const FVector Relaxed(-0.85 + 0.12 * Follow, 0.52 * Sign, -0.28);
        SolveLimb(Standing, Arm, Target, FMath::Lerp(Relaxed, FVector(0.2, Sign, -0.68), Reaching));
        AimJoint(Standing, Arm.End, Arm.Extension, HandFacing);
    }

    const FTransform FloorToComponent = Step.Floor.GetRelativeTransform(World);
    const double AnimatedWeight = FMath::Max(FMath::SmoothStep(0.0, 1.0, Step.Sit), Step.WalkBlend);
    if (AnimatedWeight <= UE_KINDA_SMALL_NUMBER)
    {
        for (int32 Index = 0; Index < Pose.Num(); ++Index)
        {
            Pose[Index] = Standing[Index] * FloorToComponent;
        }
        if (bPlanted)
        {
            StandingScratch = Pose;
            CachedStand = Step;
            CachedStandWorld = World;
        }
        return;
    }

    // Keep bone lengths during the handoff between the stationary and recorded poses.
    AnimatedScratch = Pose;
    const TArray<FTransform>& Animated = AnimatedScratch;
    for (FTransform& Bone : Standing)
    {
        Bone = Bone * FloorToComponent;
    }
    for (int32 Index = 0; Index < Pose.Num(); ++Index)
    {
        const int32 Parent = Parents[Index];
        const FTransform From = Parent == INDEX_NONE ? Standing[Index] : Standing[Index].GetRelativeTransform(Standing[Parent]);
        const FTransform To = Parent == INDEX_NONE ? Animated[Index] : Animated[Index].GetRelativeTransform(Animated[Parent]);
        FTransform Local;
        Local.Blend(From, To, AnimatedWeight);
        Pose[Index] = Parent == INDEX_NONE ? Local : Local * Pose[Parent];
    }
    if (Step.Sit <= UE_KINDA_SMALL_NUMBER)
    {
        return;
    }
    // Transfer weight back over the heels before the pelvis descends. Vertical
    // travel depends on the calibrated mattress, not the performer's chair.
    const auto Sit = PillowMotion::SitDown(Step.Sit);
    const double BraceSign = Step.BraceSide == 0 ? -1.0 : 1.0;
    const double Load = FMath::SmoothStep(0.10, 0.57, Step.Sit) * (1.0 - FMath::SmoothStep(0.66, 1.0, Step.Sit));
    const FVector FromHip = Standing[HipsIndex].GetLocation();
    const FVector ToHip = Animated[HipsIndex].GetLocation();
    FVector Hip = FMath::Lerp(FromHip, ToHip, Sit.Travel);
    Hip.Y += 1.65 * Load * BraceSign;
    Hip.Z = FMath::Lerp(FromHip.Z, ToHip.Z, Sit.Drop);
    const FVector Correction = Hip - Pose[HipsIndex].GetLocation();
    for (FTransform& Bone : Pose) { Bone.AddToTranslation(Correction); }
    RotateJoint(Pose, SpineIndex, FRotator(-Sit.Lean * 0.72, 7.5 * BraceSign * Load, 3.5 * BraceSign * Load).Quaternion());
    // Look for support just before folding at the hips, then let the
    // shoulders unload before bringing the head back up.
    const double Check = FMath::SmoothStep(0.0, 0.19, Step.Sit) * (1.0 - FMath::SmoothStep(0.24, 0.59, Step.Sit));
    const double Settle = FMath::SmoothStep(0.48, 0.70, Step.Sit) * (1.0 - FMath::SmoothStep(0.73, 1.0, Step.Sit));
    RotateJoint(Pose, ChestIndex, FRotator(-Sit.Lean * 0.28 + 2.5 * Settle,
        BraceSign * 3.8 * Check, -BraceSign * 2.5 * Settle).Quaternion());
    RotateJoint(Pose, HeadIndex, FRotator(-4.5 * Check - 5.0 * Settle, BraceSign * 6.0 * Check, 0.0).Quaternion());
    RotateJoint(Pose, NeckIndex, FRotator(Sit.Lean - Sit.Gaze, 5.0 * BraceSign * Load, -1.2 * BraceSign * Load).Quaternion());
    for (int32 Side = 0; Side < 2; ++Side)
    {
        // Leave the soles loaded until the seat has taken most of the weight.
        // The nearer leg settles first rather than both shoes sliding together.
        const FLimb& Leg = Legs[Side];
        const double StepAdjust = FMath::SmoothStep(0.51 + 0.08 * Side, 0.92 + 0.08 * Side, Step.Sit);
        const FTransform& From = Standing[Leg.End];
        const FTransform& To = Animated[Leg.End];
        const FVector Original = Pose[Leg.Lower].GetLocation() - Pose[Leg.Upper].GetLocation();
        const double KneeWeight = FMath::SmoothStep(0.0, 0.25, Step.Sit) * (1.0 - FMath::SmoothStep(0.76, 1.0, Step.Sit));
        const FVector Pole = FMath::Lerp(Original.GetSafeNormal(), FVector(1.0, Side ? 0.08 : -0.08, 0), KneeWeight);
        SolveLimb(Pose, Leg, FMath::Lerp(From.GetLocation(), To.GetLocation(), StepAdjust), Pole);
        RotateJoint(Pose, Leg.End, FQuat::Slerp(From.GetRotation(), To.GetRotation(), StepAdjust)
            * Pose[Leg.End].GetRotation().Inverse());
        // The free hand reaches forward for balance. The other checks the
        // mattress beside her hip and returns over the skirt after contact.
        const FLimb& Arm = Arms[Side];
        const double Reach = Sit.Reach[Side];
        RotateJoint(Pose, Arm.Upper, FRotator(Sit.Lean * 0.72 + 9.0 * Reach, 0.0,
            (Side ? 1.0 : -1.0) * 6.0 * Reach).Quaternion());
        if (Side == Step.BraceSide)
        {
            const double ReachBack = FMath::SmoothStep(0.04, 0.49, Step.Sit);
            const double Release = FMath::SmoothStep(0.61, 0.995, Step.Sit);
            const double Contact = FMath::SmoothStep(0.38, 0.61, Step.Sit);
            const FVector Rest(5.5, BraceSign * 27.0, 7.0);
            const FVector Aim = FMath::Lerp(Hip + FVector(-7.0, BraceSign * 27.0, -5.0), Rest, Contact);
            const double Weight = ReachBack * (1.0 - Release);
            const FVector Wrist = FMath::Lerp(Pose[Arm.End].GetLocation(), Aim, Weight)
                + FVector(0.5, BraceSign * 3.3, 5.4) * FMath::Sin(UE_PI * Release);
            const FVector Elbow = Pose[Arm.Lower].GetLocation() - Pose[Arm.Upper].GetLocation();
            SolveLimb(Pose, Arm, Wrist, FMath::Lerp(Elbow.GetSafeNormal(), FVector(-0.84, BraceSign * 0.58, 0.0), FMath::Sqrt(Weight)));
            if (Pose.IsValidIndex(Arm.Extension))
            {
                const FVector Fingers = (Pose[Arm.Extension].GetLocation() - Pose[Arm.End].GetLocation()).GetSafeNormal();
                AimJoint(Pose, Arm.End, Arm.Extension, FMath::Lerp(Fingers, FVector(0.82, 0.41 * BraceSign, -0.37), Weight));
            }
        }
        else
        {
            RotateJoint(Pose, Arm.Lower, FRotator(5.5 * Load + 4.0 * Settle, 0, 0).Quaternion());
            RotateJoint(Pose, Arm.End, FRotator(-6.0 * Settle, 3.5 * BraceSign * Load, 0).Quaternion());
        }
    }
}

bool UPillowStarsCompanionRig::GetContactPose(FVector& Head, FVector& Neck, FVector& Chest) const
{
    const TArray<FTransform>& Pose = GetComponentSpaceTransforms();
    if (!Pose.IsValidIndex(HeadIndex) || !Pose.IsValidIndex(NeckIndex) || !Pose.IsValidIndex(ChestIndex))
    {
        return false;
    }

    const FTransform& ToWorld = GetComponentTransform();
    Head = ToWorld.TransformPosition(Pose[HeadIndex].GetLocation());
    Neck = ToWorld.TransformPosition(Pose[NeckIndex].GetLocation());
    Chest = ToWorld.TransformPosition(Pose[ChestIndex].GetLocation());
    return !Head.ContainsNaN() && !Neck.ContainsNaN() && !Chest.ContainsNaN() && !Head.Equals(Neck);
}

bool UPillowStarsCompanionRig::GetActivityHead(FVector& Head) const
{
    FVector Neck, Chest;
    if (!GetContactPose(Head, Neck, Chest))
    {
        return false;
    }
    Head += (Head - Neck).GetSafeNormal() * HeadCenterFromJoint;
    return true;
}

bool UPillowStarsCompanionRig::GetActivityAnchors(FVector& Head, FVector& LeftHand, FVector& RightHand) const
{
    const TArray<FTransform>& Pose = GetComponentSpaceTransforms();
    if (!Pose.IsValidIndex(Arms[0].End) || !Pose.IsValidIndex(Arms[1].End) || !GetActivityHead(Head))
    {
        return false;
    }
    LeftHand = GetComponentTransform().TransformPosition(Pose[Arms[0].End].GetLocation());
    RightHand = GetComponentTransform().TransformPosition(Pose[Arms[1].End].GetLocation());
    return !LeftHand.ContainsNaN() && !RightHand.ContainsNaN();
}

void UPillowStarsCompanionRig::SetBodyCollisionFrame(float DeltaSeconds, const FVector& Viewer,
    TConstArrayView<FPillowBodyProbe> Hands, bool bTransitioning, bool bLying, bool bAllowReply, const FVector& ViewerUp)
{
    if (bProtectSupport != bTransitioning || bBodyLying != bLying)
    {
        BodyPhysics.ResetViewHistory();
    }
    bProtectSupport = bTransitioning;
    bBodyLying = bLying;
    bAllowContactReply = bAllowReply && !bTransitioning && !bLying && !Entrance;
    LocalViewerUp = GetComponentTransform().InverseTransformVectorNoScale(ViewerUp).GetSafeNormal(
        UE_SMALL_NUMBER, FVector::UpVector);
    BodyProbes.Reset();
    BodyProbes.Add({Viewer, ViewerRadius});
    for (const FPillowBodyProbe& Hand : Hands)
    {
        if (Hand.Radius > 0.0)
        {
            BodyProbes.Add(Hand);
        }
    }
    BodyStepSeconds = DeltaSeconds;
    bBodySolvePending = true;
}

void UPillowStarsCompanionRig::ResetBodyCollision()
{
    BodyPhysics.Reset();
    HandPressure.Reset();
    HandDeflection = {};
    BodyRotation = FQuat::Identity;
    NeckRotation = FQuat::Identity;
    LapTime = CheekTime = LapOffset = 0.0;
    ShoulderTime = LapOffer = LapReady = 0.0;
    Reply = {};
    BodyProbes.Reset();
    bBodySolvePending = false;
}

void UPillowStarsCompanionRig::HoldBodyCollision()
{
    // Hold the published pose but discard velocity samples across tracking gaps.
    BodyPhysics.ResetViewHistory();
    Drape.Hold();
    Ribbon.Hold();
    bBodySolvePending = false;
}

void UPillowStarsCompanionRig::RebaseWorldContacts(const FTransform& Delta)
{
    ResetBodyCollision();
    ResetGarmentMotion();
    ActivityPose.InvitePoint = Delta.TransformPosition(ActivityPose.InvitePoint);
    for (FWalkFootPlant& Plant : WalkPlants)
    {
        Plant.Anchor = Delta.TransformPosition(Plant.Anchor);
        Plant.Heading = FRotator::NormalizeAxis(Plant.Heading + Delta.Rotator().Yaw);
    }
}

void UPillowStarsCompanionRig::ApplyBodyCollision(TArray<FTransform>& Pose)
{
    const bool bHeadOnly = !Pose.IsValidIndex(SpineIndex);
    const int32 PivotIndex = bHeadOnly ? NeckIndex : SpineIndex;
    if (BodyProbes.IsEmpty() || !Pose.IsValidIndex(HeadIndex) || !Pose.IsValidIndex(NeckIndex)
        || !Pose.IsValidIndex(ChestIndex) || !Pose.IsValidIndex(PivotIndex))
    {
        return;
    }

    const FTransform& ToWorld = GetComponentTransform();
    if (!bProtectSupport && !Entrance && AuthoredMotionBounds.IsValid && !HasCloseContact()
        && BodyRotation.IsIdentity(UE_SMALL_NUMBER) && NeckRotation.IsIdentity(UE_SMALL_NUMBER)
        && HandDeflection.Spine.IsIdentity(UE_SMALL_NUMBER) && HandDeflection.Neck.IsIdentity(UE_SMALL_NUMBER))
    {
        // Leave room for the headset's swept collision before suspending work. A hand can still reach the rig
        // while the head is farther away, so each hand probe is checked separately.
        constexpr double SweepMargin = 130.0;
        constexpr double HandMargin = 35.0;
        const FBox Envelope = Bounds.GetBox();
        bool bOutsideContact = Envelope.IsValid != 0;
        for (int32 Index = 0; bOutsideContact && Index < BodyProbes.Num(); ++Index)
        {
            const double Margin = Index == 0 ? SweepMargin : HandMargin;
            const FPillowBodyProbe& Probe = BodyProbes[Index];
            bOutsideContact = Envelope.ComputeSquaredDistanceToPoint(Probe.Center) > FMath::Square(Margin + Probe.Radius);
        }
        if (bOutsideContact)
        {
            ResetBodyCollision();
            return;
        }
    }

    const FVector Pivot = ToWorld.TransformPosition(Pose[PivotIndex].GetLocation());
    const FVector Neck = ToWorld.TransformPosition(Pose[NeckIndex].GetLocation());
    if (bBodySolvePending)
    {
        const auto Joint = [&](int32 Index) { return ToWorld.TransformPosition(Pose[Index].GetLocation()); };
        const FVector Head = Joint(HeadIndex);
        const FVector Skull = Head + (Head - Neck).GetSafeNormal() * HeadCenterFromJoint;
        const FVector Chest = Joint(ChestIndex);
        UpdateCloseContact(Pose, Skull);
        if (!bHeadOnly && (BodyProbes.Num() > 1 || !HandPressure.IsSettled()))
        {
            TArray<FPillowBodyProbe, TInlineAllocator<4>> Hands;
            for (int32 Index = 1; !bProtectSupport && Index < BodyProbes.Num(); ++Index)
            {
                const FPillowBodyProbe& Hand = BodyProbes[Index];
                Hands.Add({Pivot + BodyRotation.UnrotateVector(Hand.Center - Pivot), Hand.Radius});
            }
            HandDeflection = HandPressure.Advance(BodyStepSeconds, Pivot, Neck,
                {Skull, SolidHeadRadius}, {Chest, SolidTorsoRadius}, Hands, bBodyLying);
        }

        const auto AfterHand = [&](const FVector& Point)
        {
            return Pivot + HandDeflection.Spine.RotateVector(Point - Pivot);
        };
        // Only load-bearing anatomy contributes torque. The collision radius includes a small
        // cushion beyond the face for the near plane. Hair and loose sleeves are not rigid levers.
        const FVector HeadAfterHand = AfterHand(Neck + HandDeflection.Neck.RotateVector(Skull - Neck));
        TArray<FPillowBodySphere, TInlineAllocator<4>> Torso;
        if (!bHeadOnly)
        {
            Torso.Add({AfterHand(Chest), 15.0});
            Torso.Add({AfterHand(FMath::Lerp(Chest, Neck, 0.60)), 12.0});
            for (const FLimb& Arm : Arms)
            {
                if (Pose.IsValidIndex(Arm.Upper)) { Torso.Add({AfterHand(Joint(Arm.Upper)), 9.0}); }
            }
        }
        const FPillowJointDeflection Contact = BodyPhysics.Advance(BodyStepSeconds, Pivot, AfterHand(Neck),
            {HeadAfterHand, 17.0}, Torso, BodyProbes[0], bBodyLying, GetLapSupport());
        BodyRotation = Contact.Spine;
        NeckRotation = Contact.Neck;
        bBodySolvePending = false;
    }

    const auto ApplyJoint = [&](const FQuat& Rotation, const FVector& Joint, const TArray<int32>& Bones)
    {
        if (Rotation.IsIdentity())
        {
            return;
        }
        const FQuat ComponentRotation = ToWorld.GetRotation().Inverse() * Rotation * ToWorld.GetRotation();
        for (const int32 Index : Bones)
        {
            FTransform& Bone = Pose[Index];
            const FVector WorldLocation = ToWorld.TransformPosition(Bone.GetLocation());
            Bone.SetLocation(ToWorld.InverseTransformPosition(Joint + Rotation.RotateVector(WorldLocation - Joint)));
            Bone.SetRotation(ComponentRotation * Bone.GetRotation());
        }
    };
    const FQuat LocalNeckCorrection = HandDeflection.Spine.Inverse() * NeckRotation * HandDeflection.Spine;
    // The hand and headset can press simultaneously. Bound their combined deflection too.
    const auto Combine = [](const FQuat& Rotation, double Limit)
    {
        return FQuat::MakeFromRotationVector(Rotation.ToRotationVector().GetClampedToMaxSize(FMath::DegreesToRadians(Limit)));
    };
    ApplyJoint(Combine(LocalNeckCorrection * HandDeflection.Neck, 8.0), Neck, HeadAndNeckBones);
    ApplyJoint(Combine(BodyRotation * HandDeflection.Spine, 6.0), Pivot, bHeadOnly ? HeadAndNeckBones : UpperBodyBones);
    MakeRoomOnLap(Pose);
    if (Reply.IsTorso()) { ApplyComfort(Pose); }
    else if (Reply.Kind == EReply::Caress) { ApplyCaress(Pose); }
    else { ApplyNuzzle(Pose); }
}

void UPillowStarsCompanionRig::FinalizeBoneTransform()
{
    if (bNeedToFlipSpaceBaseBuffers)
    {
        // Apply local expressions and world-space contacts before publishing the animated pose.
        TArray<FTransform>& Pose = GetEditableComponentSpaceTransforms();
#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS
        uint64 Mark = SampleTime ? FPlatformTime::Cycles64() : 0;
        const auto Measure = [&](uint64& Cycles)
        {
            const uint64 Now = FPlatformTime::Cycles64();
            Cycles += Now - Mark;
            Mark = Now;
        };
#endif
        ApplyEntrance(Pose);
#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS
        if (SampleTime) { Measure(SampleTime->Stance); }
#endif
        if (Entrance && Pose.Num() == ReferencePose.Num())
        {
            ApplyWalkContacts(Pose, *Entrance);
            ApplyArmSwing(Pose, *Entrance);
            // Continue the look through braking and the pivot, even when
            // the walking pose has already blended out.
            const double Lead = Entrance->TurnLead;
            if (FMath::Abs(Lead) > 0.01)
            {
                RotateJoint(Pose, ChestIndex, FRotator(-0.10 * FMath::Abs(Lead), 0.33 * Lead, 0.08 * Lead).Quaternion());
                RotateJoint(Pose, NeckIndex, FRotator(-0.22 * FMath::Abs(Lead), 0.67 * Lead, -0.045 * Lead).Quaternion());
            }
        }
        ApplyBedTransfer(Pose);
        ApplyPosture(Pose);
        ApplyMannerisms(Pose);
        ApplyGesture(Pose);
        ApplyActivityPose(Pose);
        ApplyGesturePresets(Pose);
        if (Pose.IsValidIndex(ChestIndex))
        {
            FTransform& Chest = Pose[ChestIndex];
            Chest.SetScale3D(Chest.GetScale3D() * (1.0 + 0.008 * ChestBreath));
            // Expand along the chest's own forward axis when she rolls onto her side.
            // The head and planted wrists stay supported by the bed.
            if (ActivityPose.Sleeping > UE_KINDA_SMALL_NUMBER && ReferencePose.IsValidIndex(ChestIndex))
            {
                const FQuat ChestDelta = Chest.GetRotation() * ReferencePose[ChestIndex].GetRotation().Inverse();
                const FVector Rise = ChestDelta.GetAxisX() * (0.32 * ActivityPose.Sleeping * ChestBreath);
                Chest.AddToTranslation(Rise);
                for (const FLimb& Arm : Arms)
                {
                    if (Arm.IsValid() && Pose.IsValidIndex(Arm.Upper))
                    {
                        Pose[Arm.Upper].AddToTranslation(Rise * 0.55);
                    }
                }
            }
        }
        const FQuat HeadDelta = HeadReaction * GestureHead;
        if (!HeadDelta.IsIdentity() && Pose.IsValidIndex(HeadIndex))
        {
            FTransform& Head = Pose[HeadIndex];
            const FVector Joint = Head.GetLocation();
            Head.SetRotation(HeadDelta * Head.GetRotation());
            for (int32 Index : HeadChildren)
            {
                FTransform& Child = Pose[Index];
                Child.SetLocation(Joint + HeadDelta.RotateVector(Child.GetLocation() - Joint));
                Child.SetRotation(HeadDelta * Child.GetRotation());
            }
        }
        const bool bAdvanceGarment = bBodySolvePending;
        ApplyBodyCollision(Pose);
        ApplyPillowSupport(Pose);
#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS
        if (SampleTime) { Measure(SampleTime->Body); }
#endif
        ApplyGarment(Pose, bAdvanceGarment);
#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS
        if (SampleTime) { Measure(SampleTime->Garment); }
#endif
        ProjectContacts(Pose);
#if PLATFORM_WINDOWS && WITH_DEV_AUTOMATION_TESTS
        if (SampleTime) { Measure(SampleTime->Shadows); }
#endif
    }
    Super::FinalizeBoneTransform();
}

void UPillowStarsCompanionRig::SetAuthoredMotionBounds(const FBox& LocalMotionBounds)
{
    AuthoredMotionBounds = LocalMotionBounds;
    UpdateBounds();
    MarkRenderTransformDirty();
}

FBoxSphereBounds UPillowStarsCompanionRig::CalcBounds(const FTransform& LocalToWorld) const
{
    const FBoxSphereBounds Imported = Super::CalcBounds(LocalToWorld);
    if (!AuthoredMotionBounds.IsValid)
    {
        return Imported;
    }
    // This rig has no physics asset. Its imported bounds cover the standing reference, which can cull
    // the entire lying mesh when the eyes are above the pelvis and the head is still in view.
    return Imported + FBoxSphereBounds(AuthoredMotionBounds).TransformBy(LocalToWorld);
}

void UPillowStarsCompanion::Build()
{
    if (Figure)
    {
        return;
    }

    SetAbsolute(true, true, true);
    UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PillowStars/Room/M_Tint.M_Tint"));
    if (!BuildMotionRig(FString(), false)) { BuildFallback(Base); }
    if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")); Cube && Base)
    {
        UMaterialInstanceDynamic* BedMaterial = UMaterialInstanceDynamic::Create(Base, this);
        BedMaterial->SetVectorParameterValue(Tint, BedColor);
        PreviewBed = AddPart(GetOwner(), this, Cube, BedMaterial, FVector(-67, 0, -15), FVector(1.48, 1.22, 0.30));
    }
    ApplyRoomLighting();
}

bool UPillowStarsCompanion::BuildGuest(const FString& AssetFolder)
{
    // A guest needs a walking rig. Do not instantiate the default avatar first.
    if (Figure) { return false; }
    SetAbsolute(true, true, true);
    if (!BuildMotionRig(AssetFolder, true)) { return false; }
    ApplyRoomLighting();
    return true;
}

void UPillowStarsCompanion::BuildFallback(UMaterialInterface* Base)
{
    UStaticMesh* AwakeMesh = LoadObject<UStaticMesh>(nullptr, AwakePosePath, nullptr, LOAD_NoWarn);
    UStaticMesh* RestMesh = LoadObject<UStaticMesh>(nullptr, RestPosePath, nullptr, LOAD_NoWarn);
    AActor* Owner = GetOwner();
    if (AwakeMesh && RestMesh && AwakeMesh->GetBoundingBox().IsValid && RestMesh->GetBoundingBox().IsValid)
    {
        Figure = AddPivot(Owner, this, FVector::ZeroVector);
        BuildStaticPoses(AwakeMesh, RestMesh);
        UE_LOG(LogPillowStarsCompanion, Display, TEXT("Loaded the seated companion awake and resting poses."));
    }
    else if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")); Sphere && Base)
    {
        CloudMaterial = UMaterialInstanceDynamic::Create(Base, this);
        FaceMaterial = UMaterialInstanceDynamic::Create(Base, this);
        EyeMaterial = UMaterialInstanceDynamic::Create(Base, this);

        Figure = AddPivot(Owner, this, FVector::ZeroVector);
        Body = AddPart(Owner, Figure, Sphere, CloudMaterial, FVector(-6, 0, 16), FVector(0.39, 0.49, 0.32));
        AddPart(Owner, Figure, Sphere, CloudMaterial, FVector(11, -15, 4), FVector(0.24, 0.13, 0.15));
        AddPart(Owner, Figure, Sphere, CloudMaterial, FVector(11, 15, 4), FVector(0.24, 0.13, 0.15));

        HeadPivot = AddPivot(Owner, Figure, FVector(2, 0, 35));
        AddPart(Owner, HeadPivot, Sphere, FaceMaterial, FVector::ZeroVector, FVector(0.34, 0.39, 0.33));
        LeftEye = AddPart(Owner, HeadPivot, Sphere, EyeMaterial, FVector(15.3, -7.6, 2.0), FVector(0.036, 0.045, 0.035));
        RightEye = AddPart(Owner, HeadPivot, Sphere, EyeMaterial, FVector(15.3, 7.6, 2.0), FVector(0.036, 0.045, 0.035));
        UE_LOG(LogPillowStarsCompanion, Display, TEXT("Using the cloud companion fallback because the seated poses were unavailable."));
    }

}

void UPillowStarsCompanion::BuildStaticPoses(UStaticMesh* AwakeMesh, UStaticMesh* RestMesh)
{
    AActor* Owner = GetOwner();
    AuthoredPivot = AddPivot(Owner, Figure, FVector::ZeroVector);
    AwakePose = AddPart(Owner, AuthoredPivot, AwakeMesh, nullptr, FVector::ZeroVector, FVector::OneVector);
    RestPose = AddPart(Owner, AuthoredPivot, RestMesh, nullptr, FVector::ZeroVector, FVector::OneVector);
    SeatedBounds = AwakeMesh->GetBoundingBox() + RestMesh->GetBoundingBox();

    UStaticMesh* LyingAwake = LoadObject<UStaticMesh>(nullptr, LyingAwakePath, nullptr, LOAD_NoWarn);
    UStaticMesh* LyingRest = LoadObject<UStaticMesh>(nullptr, LyingRestPath, nullptr, LOAD_NoWarn);
    if (LyingAwake && LyingRest && LyingAwake->GetBoundingBox().IsValid && LyingRest->GetBoundingBox().IsValid)
    {
        LyingAwakePose = AddPart(Owner, AuthoredPivot, LyingAwake, nullptr, FVector::ZeroVector, FVector::OneVector);
        LyingRestPose = AddPart(Owner, AuthoredPivot, LyingRest, nullptr, FVector::ZeroVector, FVector::OneVector);
        LyingBounds = LyingAwake->GetBoundingBox() + LyingRest->GetBoundingBox();
    }

    RebuildAuthoredMaterials();
}

namespace
{
// The FBX importer can reorder and duplicate mesh slots. MI_Surface_NN keeps
// the original VRM surface number, including separate cutouts for hair and eyes.
FLinearColor SurfaceResponse(const UMaterialInterface& Material)
{
    const FString Name = Material.GetName();
    if (!Name.StartsWith(TEXT("MI_Surface_"))) { return FLinearColor::Black; }
    const FString Number = Name.RightChop(11);
    if (!Number.IsNumeric()) { return FLinearColor::Black; }
    const int32 Slot = FCString::Atoi(*Number);
    const FString Path = Material.GetPathName();
    // RGB: face, hair, skin. A selects the painted iris layout in ImportCompanion.
    // Never apply atlas coordinates to the separate expression overlays.
    const FLinearColor Face(1, 0, 1, 0), Hair(0, 1, 0, 0), Skin(0, 0, 1, 0);
    const FLinearColor Iris(1, 0, 1, 1), UpperAtlas(1, 0, 1, 2), LowerAtlas(1, 0, 1, 3);
    if (Path.Contains(TEXT("/Companion/MI_Surface_")))
    {
        if (Slot == 5 || Slot == 6) { return Iris; }
        if (Slot <= 8) { return Face; }
        if (Slot == 9) { return Skin; }
        if (Slot >= 12 && Slot <= 15) { return Hair; }
    }
    else if (Path.Contains(TEXT("/Chiffon/")))
    {
        if (Slot == 0) { return Face; }
        if (Slot == 1) { return UpperAtlas; }
        if (Slot == 2) { return Skin; }
        if (Slot == 4) { return Hair; }
    }
    else if (Path.Contains(TEXT("/Eku/")))
    {
        if (Slot == 2) { return LowerAtlas; }
        if (Slot == 3) { return Face; }
        if (Slot == 4) { return Skin; }
        if (Slot == 1) { return Hair; }
    }
    else if (Path.Contains(TEXT("/Lime/")) || Path.Contains(TEXT("/Chocolat/")))
    {
        if (Slot == 1) { return UpperAtlas; }
        if (Slot == 2) { return Face; }
        if (Slot == 3) { return Skin; }
        // Chocolat's fifth surface is a painted shadow, not a highlight layer.
        if (Path.Contains(TEXT("/Lime/")) ? (Slot == 5 || Slot == 6) : Slot == 4) { return Hair; }
    }
    return FLinearColor::Black;
}
}

void UPillowStarsCompanion::RebuildAuthoredMaterials()
{
    AuthoredMaterials.Reset();
    TMap<UMaterialInterface*, UMaterialInstanceDynamic*> Instances;
    UMeshComponent* PoseMeshes[] = {AwakePose, RestPose, LyingAwakePose, LyingRestPose, MotionRig};
    for (UMeshComponent* Pose : PoseMeshes)
    {
        if (!Pose)
        {
            continue;
        }
        Pose->EmptyOverrideMaterials();
        for (int32 Index = 0; Index < Pose->GetNumMaterials(); ++Index)
        {
            UMaterialInterface* Material = Pose->GetMaterial(Index);
            if (!Material)
            {
                continue;
            }

            UMaterialInstanceDynamic*& Instance = Instances.FindOrAdd(Material);
            if (!Instance)
            {
                Instance = UMaterialInstanceDynamic::Create(Material, this);
                Instance->SetScalarParameterValue(CompanionFade, 1.0f);
                Instance->SetVectorParameterValue(TEXT("CompanionSurface"), SurfaceResponse(*Material));
                AuthoredMaterials.Add(Instance);
            }
            // Eye and clothing cutouts share their alpha mask with the color map.
            // Request those mips on a rig change, without blocking on the entire wardrobe.
            if (Pose == MotionRig.Get() && Instance->K2_GetScalarParameterValue(CompanionCutoff) > 0.0f)
            {
                if (UTexture2D* Texture = Cast<UTexture2D>(Instance->K2_GetTextureParameterValue(CompanionBase)))
                {
                    Texture->SetForceMipLevelsToBeResident(1.0f);
                }
            }
            Pose->SetMaterial(Index, Instance);
        }
    }
}

bool UPillowStarsCompanion::BuildMotionRig(const FString& AssetFolder, bool bStandingOnly)
{
    const bool bDefaultAvatar = AssetFolder.IsEmpty();
    FCompanionMotionAssets Assets;
    const EMotionUse Use = bStandingOnly ? EMotionUse::Guest : EMotionUse::Default;
    if (!LoadCompanionMotion(bDefaultAvatar ? FString(DefaultMotionFolder) : AssetFolder, Assets, Use))
    {
        return false;
    }

    Figure = AddPivot(GetOwner(), this, FVector::ZeroVector);
    AuthoredPivot = AddPivot(GetOwner(), Figure, FVector::ZeroVector);
    PoseClips = MoveTemp(Assets.Clips);
    NaturalWalk = Assets.Walk;
    MotionRig = NewObject<UPillowStarsCompanionRig>(GetOwner());
    MotionRig->SetupAttachment(AuthoredPivot);
    MotionRig->SetSkeletalMeshAsset(Assets.Mesh);
    BindFaceControls();
    // Bed fit and render visibility both use the measured endpoint envelopes.
    SeatedBounds = FBox(FVector(-44.0, -32.0, -52.0), FVector(49.0, 32.0, 87.0));
    LyingBounds = FBox(FVector(-90.0, -51.0, 0.75), FVector(92.0, 51.0, 55.0));
    ConfigureRigBounds(bDefaultAvatar);
    MotionRig->FindContactBones();
    MotionRig->AddTickPrerequisiteActor(GetOwner());
    MotionRig->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MotionRig->SetCastShadow(false);
    MotionRig->bEnableUpdateRateOptimizations = false;
    MotionRig->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    MotionRig->SetVisibility(false);
    MotionRig->RegisterComponent();
    MotionRig->SetComponentTickEnabled(false);
    if (auto* Shadow = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/PillowStars/Companion/M_CompanionContact.M_CompanionContact")))
    {
        ContactMaterial = UMaterialInstanceDynamic::Create(Shadow, this);
        MotionRig->BuildContactShadows(ContactMaterial);
    }
    ActivityProps = NewObject<UPillowStarsCompanionProps>(GetOwner());
    ActivityProps->SetupAttachment(AuthoredPivot);
    ActivityProps->RegisterComponent();
    ActivityProps->Build(bStandingOnly);
    RebuildAuthoredMaterials();
    UE_LOG(LogPillowStarsCompanion, Display, TEXT("Loaded %s and %d bed transitions."), *Assets.Mesh->GetPathName(), PoseClips.Num());
    return true;
}

void UPillowStarsCompanion::ConfigureRigBounds(bool bDefaultAvatar)
{
    const FBox BodyEnvelope = SeatedBounds + LyingBounds;
    const FBox RenderEnvelope = bDefaultAvatar ? BodyEnvelope
        : BodyEnvelope + FBox(FVector(-110.0, -85.0, -80.0), FVector(110.0, 85.0, 110.0));
    MotionRig->SetAuthoredMotionBounds(RenderEnvelope.ExpandBy(FVector(ContactBoundsMargin, ContactBoundsMargin, 16.0)));
}

bool UPillowStarsCompanion::SetAvatarRig(const FString& AssetFolder)
{
    const bool bDefaultAvatar = AssetFolder.IsEmpty();
    FCompanionMotionAssets Assets;
    const EMotionUse Use = bDefaultAvatar ? EMotionUse::Default : EMotionUse::Personal;
    if (!MotionRig || !LoadCompanionMotion(bDefaultAvatar ? FString(DefaultMotionFolder) : AssetFolder, Assets, Use))
    {
        return false;
    }

    Clear();
    ActiveClip = nullptr;
    PoseClips = MoveTemp(Assets.Clips);
    NaturalWalk = Assets.Walk;
    MotionRig->SetSkeletalMesh(Assets.Mesh, true);
    BindFaceControls();
    MotionRig->FindContactBones();
    ConfigureRigBounds(bDefaultAvatar);
    RebuildAuthoredMaterials();
    ApplyRoomLighting();
    UpdateBedOcclusion(true);
    UE_LOG(LogPillowStarsCompanion, Display, TEXT("Selected companion rig %s."), *Assets.Mesh->GetPathName());
    return true;
}

bool UPillowStarsCompanion::SupportsPose(EPillowCompanionPose Pose) const
{
    return Pose == EPillowCompanionPose::Seated || (HasMotionRig() && !PoseClips.IsEmpty())
        || (Pose == EPillowCompanionPose::Supine && LyingAwakePose && LyingRestPose);
}

void UPillowStarsCompanion::SetMotionFrame(UAnimSequence* Clip, float Time)
{
    if (ActiveClip != Clip)
    {
        ActiveClip = Clip;
        MotionRig->PlayAnimation(Clip, false);
        MotionRig->SetPlayRate(0.0f);
        for (FFaceControl& Control : FaceControls) { Control.Applied = -1.0f; }
    }
    MotionRig->SetPosition(Time, false);
}

void UPillowStarsCompanion::Place(const FVector& SeatLocation, const FVector& FacingDirection, bool bShowBedPreview, bool bLieDown)
{
    if (!Figure || SeatLocation.ContainsNaN() || FacingDirection.ContainsNaN() || (bLieDown && !CanLieDown()))
    {
        return;
    }

    ResetEntrance();
    ResetActivity();
    SetWorldLocationAndRotation(SeatLocation, FaceViewer(FacingDirection));
    PillowOccluder = {};
    SetBedOccluder({});
    bPlaced = true;
    RequestedPose = CurrentPose = StepPose = bLieDown ? EPillowCompanionPose::Supine : EPillowCompanionPose::Seated;
    if (bLieDown)
    {
        RestPlacement = GetComponentTransform();
    }
    else
    {
        SeatedPlacement = GetComponentTransform();
    }
    if (MotionRig)
    {
        MotionRig->TransferClip = INDEX_NONE;
        MotionRig->BedMirror = MotionRig->BraceWeight = MotionRig->BedShoulderLead = 0.0;
        // A standing visitor starts on the walk clip, then the foot solver plants the base pose.
        UAnimSequence* Clip = PoseClips.IsEmpty() ? NaturalWalk.Get() : PoseClips[0].Get();
        SetMotionFrame(Clip, bLieDown ? Clip->GetPlayLength() : 0.0f);
        ClosedEyes = bLieDown ? 1.0f : 0.0f;
        MotionRig->SetMorphTarget(BlinkMorph, ClosedEyes);
        MotionRig->ResetBodyCollision();
        MotionRig->ResetGarmentMotion();
    }
    ResetHandReaction();
    bViewerTracked = false;
    bViewRenderable = false;
    bShowPreview = bShowBedPreview;
    ElapsedSeconds = 0.0f;
    ActiveGesture.Reset();
    bResting = false;
    bAuthoredEyesClosed = false;
    SetSessionFade(1.0f);
    UpdateVisibility();
    UE_LOG(LogPillowStarsCompanion, Display, TEXT("Companion placed in its %s pose."), bLieDown ? TEXT("lying") : TEXT("seated"));
}

bool UPillowStarsCompanion::BeginDoorEntrance(const FTransform& FloorPose, const FPillowStarsBedOccluder& Bed)
{
    if (!NaturalWalk || !MotionRig || !MotionRig->SupportsEntrance() || !FloorPose.IsValid())
    {
        return false;
    }
    Place(FloorPose.GetLocation(), FloorPose.GetUnitAxis(EAxis::X));
    // The bed still occludes the walk, including when there is no clear route to a seat.
    if (Bed.IsValid())
    {
        SetBedOccluder(Bed);
    }
    bEntering = true;
    SetAutonomous(true);
    SetDoorEntranceFrame(FloorPose, 0.0, 0.0, 0.0, 0.0);
    UE_LOG(LogPillowStarsCompanion, Display, TEXT("Companion began doorway entrance."));
    return true;
}

TOptional<FVector> UPillowStarsCompanion::SetDoorWalkFrame(const FTransform& FloorPose, double TravelCm, double SpeedFraction,
    double UpcomingTurn)
{
    if (!bEntering || bArrivalSitting || !FloorPose.IsValid() || !FMath::IsFinite(TravelCm))
    {
        return {};
    }

    const FTransform Floor(FaceViewer(FloorPose.GetUnitAxis(EAxis::X)), FloorPose.GetLocation());
    const double PreviousCycle = EntrancePose.bWalking ? EntrancePose.WalkCycle : WalkStartPhase;
    const double Cycle = WalkStartPhase + FMath::Max(0.0, TravelCm) / WalkCycleCm;
    if (!EntrancePose.bWalking || Cycle < EntrancePose.WalkCycle)
    {
        MotionRig->ResetWalkContacts();
    }
    EntrancePose.WalkCycle = Cycle;
    EntrancePose.bWalking = true;
    SetMotionFrame(NaturalWalk, static_cast<float>(FMath::Frac(Cycle) * NaturalWalk->GetPlayLength()));
    TargetWalkWeight = FMath::SmoothStep(0.04, 0.62, SpeedFraction);
    TargetTurnLead = FMath::Clamp(UpcomingTurn * 0.55, -24.0, 24.0);
    TargetTurnWeight = 0.0;
    EntranceStep = INDEX_NONE;
    EntrancePose.Floor = Floor;
    EntrancePose.bTurning = false;
    EntrancePose.Peek = 0.0;
    EntrancePose.Wave = 0.0;
    EntrancePose.DoorHandle.Reset();
    EntrancePose.bClosingDoor = false;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const double Sign = Side == 0 ? -1.0 : 1.0;
        EntrancePose.Feet[Side] = Floor.TransformPosition(FVector(0.0, Sign * EntranceHalfStance, 0.0));
        EntrancePose.FootYaw[Side] = Floor.GetRotation() * FRotator(0.0, Sign * 4.0, 0.0).Quaternion();
        TargetFootLift[Side] = 0.0;
    }
    SetWorldLocationAndRotation(Floor.GetLocation(), Floor.GetRotation());
    if (Cycle > PreviousCycle)
    {
        static const FName ShoeBones[]{FName(TEXT("J_Bip_L_Foot")), FName(TEXT("J_Bip_R_Foot"))};
        for (int32 Side = 0; Side < UE_ARRAY_COUNT(WalkFootTiming); ++Side)
        {
            const double Touch = WalkFootTiming[Side].Touch / WalkClipFrames;
            if (FMath::FloorToInt(Cycle - Touch) > FMath::FloorToInt(PreviousCycle - Touch))
            {
                FVector Contact = MotionRig->GetBoneLocation(ShoeBones[Side]);
                Contact.Z = Floor.GetLocation().Z;
                return Contact;
            }
        }
    }
    return {};
}

void UPillowStarsCompanion::SettleWalkFeet()
{
    if (EntrancePose.bWalking)
    {
        MotionRig->CaptureStandingFeet(EntrancePose);
        EntrancePose.bWalking = false;
    }
}

TOptional<FVector> UPillowStarsCompanion::SetDoorEntranceFrame(const FTransform& FloorPose, double TurnStep, double MotionWeight,
    double PeekAlpha, double WaveAlpha, const TOptional<FVector>& DoorHandle, bool bTurningInPlace,
    const TOptional<FTransform>& AnticipatedFloor, bool bClosingDoor, double RemainingTurn)
{
    if ((!bEntering && !bStanding) || bArrivalSitting || !FloorPose.IsValid() || !FMath::IsFinite(TurnStep))
    {
        return {};
    }
    const bool bWasWalking = EntrancePose.bWalking;
    SettleWalkFeet();
    FTransform Floor(FaceViewer(FloorPose.GetUnitAxis(EAxis::X)), FloorPose.GetLocation());
    const double Progress = FMath::Max(0.0, TurnStep);
    const int32 Step = FMath::FloorToInt(Progress);
    const double Phase = Progress - Step;
    const int32 PreviousStep = EntranceStep;
    const int32 PreviousSwingFoot = SwingFoot;
    const double PreviousPhase = EntrancePose.StepPhase / PI - PreviousSwingFoot;
    const auto ShoeYaw = [](const FQuat& Heading, int32 Side)
    {
        return Heading * FRotator(0.0, Side == 0 ? -4.0 : 4.0, 0.0).Quaternion();
    };
    const bool bFirst = EntranceStep == INDEX_NONE;
    const bool bChangedMode = EntrancePose.bTurning != bTurningInPlace;
    const bool bNewStep = Step != EntranceStep || bChangedMode;
    if (bNewStep)
    {
        if (bFirst && !bChangedMode && !bWasWalking)
        {
            for (int32 Side = 0; Side < 2; ++Side)
            {
                PlantedFeet[Side] = Floor.TransformPosition(FVector(0.0, Side == 0 ? -EntranceHalfStance : EntranceHalfStance, 0.0));
                PlantedFootYaw[Side] = ShoeYaw(Floor.GetRotation(), Side);
            }
        }
        else if (!bFirst && !bChangedMode && Step == EntranceStep + 1)
        {
            PlantedFeet[SwingFoot] = FootSwingEnd;
            PlantedFootYaw[SwingFoot] = FootSwingEndYaw;
        }
        else
        {
            // A change from walking to turning starts with the feet the viewer just saw.
            for (int32 Side = 0; Side < 2; ++Side)
            {
                PlantedFeet[Side] = EntrancePose.Feet[Side];
                PlantedFootYaw[Side] = EntrancePose.FootYaw[Side];
            }
        }
        if (bChangedMode && bTurningInPlace && AnticipatedFloor.IsSet())
        {
            const double Turn = FMath::FindDeltaAngleDegrees(EntrancePose.Floor.Rotator().Yaw, AnticipatedFloor->Rotator().Yaw);
            SwingFoot = bWasWalking && FMath::Abs(Turn) < 1.0 ? MotionRig->GetUnloadedWalkFoot(Floor) : (Turn < 0.0 ? 0 : 1);
            if (!bClosingDoor && FMath::Abs(Turn) >= 1.0)
            {
                EntrancePose.BraceSide = Turn < 0.0 ? 0 : 1;
                const double FootGap = (PlantedFeet[1] - PlantedFeet[0]) | Floor.GetUnitAxis(EAxis::X);
                // A long final stride leaves one shoe behind the pelvis.
                // Return that foot first instead of pivoting around a leg
                // stretched across the back of the body.
                if (bWasWalking && FMath::Abs(FootGap) > 13.0) { SwingFoot = FootGap < 0.0 ? 1 : 0; }
            }
        }
        else if (!bFirst)
        {
            SwingFoot = 1 - SwingFoot;
        }
        FootSwingStart = PlantedFeet[SwingFoot];
        FootSwingStartYaw = PlantedFootYaw[SwingFoot];
        EntranceStep = Step;
    }
    const int32 Support = 1 - SwingFoot;
    const double Sign = SwingFoot == 0 ? -1.0 : 1.0;
    constexpr double LiftOff = 0.10;
    constexpr double TouchDown = 0.91;
    if (bNewStep || (Phase < LiftOff && AnticipatedFloor.IsSet()))
    {
        const FTransform Landing = AnticipatedFloor.IsSet() && AnticipatedFloor->IsValid() ? AnticipatedFloor.GetValue()
            : Floor;
        FootSwingEnd = Landing.TransformPosition(FVector(0.0, Sign * EntranceHalfStance, 0.0));
        FootSwingEnd.Z = Floor.GetLocation().Z;
        const FVector LandingRight = Landing.GetUnitAxis(EAxis::Y);
        const double FootLane = ((FootSwingEnd - PlantedFeet[Support]) | LandingRight) * Sign;
        FootSwingEnd += LandingRight * (Sign * FMath::Max(0.0, MinimumFootLane + 4.0 - FootLane));
        FootSwingEndYaw = ShoeYaw(Landing.GetRotation(), SwingFoot);
    }

    const double Swing = FMath::SmoothStep(LiftOff, TouchDown, Phase);
    EntrancePose.Feet[SwingFoot] = FMath::Lerp(FootSwingStart, FootSwingEnd, Swing);
    EntrancePose.FootYaw[SwingFoot] = FQuat::Slerp(FootSwingStartYaw, FootSwingEndYaw, Swing);
    EntrancePose.Feet[Support] = PlantedFeet[Support];
    EntrancePose.FootYaw[Support] = PlantedFootYaw[Support];

    // The pelvis can lag a tight heading change until the next foot is planted on its proper side.
    const FVector BetweenFeet = EntrancePose.Feet[1] - EntrancePose.Feet[0];
    const double Width = BetweenFeet.Size2D();
    if (Width > UE_SMALL_NUMBER)
    {
        const double StanceYaw = BetweenFeet.Rotation().Yaw - 90.0;
        const double MaxYaw = FMath::RadiansToDegrees(FMath::Acos(FMath::Min(1.0, MinimumFootLane / Width)));
        const double Difference = FMath::FindDeltaAngleDegrees(StanceYaw, Floor.Rotator().Yaw);
        if (FMath::Abs(Difference) > MaxYaw)
        {
            Floor.SetRotation(FRotator(0.0, StanceYaw + FMath::Clamp(Difference, -MaxYaw, MaxYaw), 0.0).Quaternion());
        }
    }

    const double AirPhase = FMath::Clamp((Phase - LiftOff) / (TouchDown - LiftOff), 0.0, 1.0);
    const double Lift = FMath::Sin(PI * AirPhase);
    const double Moving = bTurningInPlace ? FMath::SmoothStep(0.0, 0.26, MotionWeight) : 0.0;
    const double StepLength = FVector::Dist2D(FootSwingStart, FootSwingEnd);
    TargetFootLift[SwingFoot] = FMath::Lerp(1.5, 4.4, FMath::SmoothStep(1.5, 22.0, StepLength)) * Lift * Moving;
    TargetFootLift[Support] = 0.0;
    // A newly planted shoe must start its support phase fully on the floor.
    if (bNewStep && !bChangedMode)
    {
        EntrancePose.FootLift[Support] = 0.0;
    }
    TargetWalkWeight = 0.0;
    TargetTurnLead = bTurningInPlace ? FMath::Clamp(RemainingTurn * 0.72, -25.0, 25.0) : 0.0;
    TargetTurnWeight = bTurningInPlace ? FMath::Clamp(MotionWeight, 0.0, 1.0) : 0.0;
    EntrancePose.Floor = Floor;
    EntrancePose.bTurning = bTurningInPlace;
    EntrancePose.Peek = FMath::Clamp(PeekAlpha, 0.0, 1.0);
    EntrancePose.Wave = FMath::Clamp(WaveAlpha, 0.0, 1.0);
    if (!EntrancePose.DoorHandle.IsSet() && DoorHandle.IsSet() && !DoorHandle->ContainsNaN())
    {
        EntrancePose.DoorHand = Floor.InverseTransformPosition(*DoorHandle).Y > 0.0 ? 1 : 0;
    }
    EntrancePose.DoorHandle = DoorHandle.IsSet() && !DoorHandle->ContainsNaN() ? DoorHandle : TOptional<FVector>{};
    EntrancePose.bClosingDoor = bClosingDoor;
    EntrancePose.StepPhase = (Phase + SwingFoot) * PI;
    SetWorldLocationAndRotation(Floor.GetLocation(), Floor.GetRotation());
    MotionRig->Entrance = EntrancePose;
    if (Moving > UE_SMALL_NUMBER && !bChangedMode && PreviousStep != INDEX_NONE && PreviousPhase < TouchDown
        && ((Step == PreviousStep && Phase >= TouchDown) || Step == PreviousStep + 1))
    {
        return EntrancePose.Feet[PreviousSwingFoot];
    }
    return {};
}

void UPillowStarsCompanion::BeginArrivalSit(const FTransform& Seat, const FPillowStarsBedOccluder& Bed)
{
    if ((!bEntering && !bStanding) || bArrivalSitting || PoseClips.IsEmpty() || !Seat.IsValid())
    {
        return;
    }
    SettleWalkFeet();
    bEntering = true;
    bStanding = false;
    bArrivalSitting = true;
    TargetTurnLead = 0.0;
    EntrancePose.WalkBlend = TargetWalkWeight = 0.0;
    SegmentElapsed = 0.0f;
    SeatedPlacement = Seat;
    // Keep the standing transforms in floor space while the existing seat clip is evaluated at the bed anchor.
    SetWorldLocationAndRotation(Seat.GetLocation(), Seat.GetRotation());
    SetBedOccluder(Bed);
    SetMotionFrame(PoseClips[0], 0.0f);
}

bool UPillowStarsCompanion::BeginGuestWalk()
{
    if (!bPlaced || !bStanding || bEntering || bArrivalSitting || !MotionRig || !NaturalWalk || bResting)
    {
        return false;
    }
    // Resume from the standing feet, including the last turn's support foot.
    bStanding = false;
    bEntering = true;
    EntranceStep = INDEX_NONE;
    return true;
}

void UPillowStarsCompanion::FinishEntranceStanding()
{
    if (!bEntering || bArrivalSitting)
    {
        return;
    }
    SettleWalkFeet();
    bStanding = true;
    bEntering = false;
    TargetTurnLead = 0.0;
    EntrancePose.DoorHandle.Reset();
    TargetWalkWeight = 0.0;
    TargetTurnWeight = 0.0;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        TargetFootLift[Side] = 0.0;
    }
    UE_LOG(LogPillowStarsCompanion, Display, TEXT("Companion finished arrival and stayed standing."));
}

void UPillowStarsCompanion::ResetEntrance()
{
    bEntering = false;
    bArrivalSitting = false;
    bStanding = false;
    EntranceStep = INDEX_NONE;
    SwingFoot = 0;
    TargetTurnLead = 0.0;
    TargetWalkWeight = 0.0;
    TargetTurnWeight = 0.0;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        TargetFootLift[Side] = 0.0;
    }
    EntrancePose = FPillowCompanionEntrancePose{};
    if (MotionRig)
    {
        MotionRig->Entrance.Reset();
        MotionRig->ResetWalkContacts();
    }
}

void UPillowStarsCompanion::TransitionTo(const FTransform& Placement, EPillowCompanionPose Pose, const FPillowStarsBedOccluder& Bed)
{
    if (!bPlaced || bEntering || bStanding || !Placement.IsValid() || !SupportsPose(Pose))
    {
        return;
    }
    if (!MotionRig)
    {
        Place(Placement.GetLocation(), Placement.GetUnitAxis(EAxis::X), bShowPreview, Pose != EPillowCompanionPose::Seated);
        SetBedOccluder(Bed);
        return;
    }

    if (Pose == EPillowCompanionPose::Seated)
    {
        SeatedPlacement = Placement;
    }
    else
    {
        RestPlacement = Placement;
    }
    // After the first request, respect the chosen pose until this wind-down ends.
    bDrowsyPoseChosen = Routine == EPillowCompanionRoutine::Drowsy;
    SleepStillTime = 0.0f;
    RequestedPose = Pose;
    SetBedOccluder(Bed);
    if (!IsTransitioningPose())
    {
        StartPoseTransition();
    }
}

void UPillowStarsCompanion::StartPoseTransition()
{
    if (RequestedPose == CurrentPose || PoseClips.IsEmpty())
    {
        return;
    }
    ResetHandReaction();
    const int32 From = static_cast<int32>(CurrentPose);
    const int32 To = static_cast<int32>(RequestedPose);
    const bool bForward = From < To;
    StepPose = static_cast<EPillowCompanionPose>(From + (bForward ? 1 : -1));
    SegmentStart = GetComponentTransform();
    SegmentEnd = StepPose == EPillowCompanionPose::Seated ? SeatedPlacement : RestPlacement;
    SegmentElapsed = 0.0f;
    SegmentRate = bSleepTurning ? 0.76f : 1.0f;
    UAnimSequence* Clip = PoseClips[bForward ? From : From - 1];
    SetMotionFrame(Clip, bForward ? 0.0f : Clip->GetPlayLength());
}

void UPillowStarsCompanion::AdvancePoseTransition(float DeltaSeconds)
{
    if (!IsTransitioningPose())
    {
        return;
    }
    const float Duration = ActiveClip->GetPlayLength();
    // A stalled frame should not skip several contact poses at once.
    SegmentElapsed = FMath::Min(SegmentElapsed + SegmentRate * FMath::Clamp(DeltaSeconds, 0.0f, MaxPoseStepSeconds), Duration);
    const float Alpha = SegmentElapsed / Duration;
    const bool bForward = CurrentPose < StepPose;
    const auto Transfer = PillowMotion::BedTransfer(bForward ? Alpha : 1.0f - Alpha,
        ActiveClip == PoseClips[0], ActiveClip == PoseClips[2]);
    const float ClipAlpha = Transfer.ClipPhase;
    MotionRig->TransferPhase = ClipAlpha;
    MotionRig->TransferClip = FMath::Min(static_cast<int32>(CurrentPose), static_cast<int32>(StepPose));
    MotionRig->BedShoulderLead = Transfer.ShoulderLead;
    const float ClipTime = Duration * ClipAlpha;
    SetMotionFrame(ActiveClip, ClipTime);

    // The bones and placement share the authored clip time so the loaded hand stays on the mattress.
    const FAnimExtractContext Context(static_cast<double>(ClipTime));
    if (ActiveClip == PoseClips[0] && ActiveClip->HasCurveData(BedPivotCurve, false))
    {
        // Play the same arc in reverse when sitting up.
        const FTransform& Seat = bForward ? SegmentStart : SegmentEnd;
        const FTransform& Rest = bForward ? SegmentEnd : SegmentStart;
        const double Turn = FMath::Clamp(ActiveClip->EvaluateCurveData(BedPivotCurve, Context), 0.0f, 1.0f);
        SetWorldLocationAndRotation(BedPivotLocation(Seat, Rest, Turn),
            FQuat::Slerp(Seat.GetRotation(), Rest.GetRotation(), Turn));
        const double Yaw = FMath::FindDeltaAngleDegrees(Seat.Rotator().Yaw, Rest.Rotator().Yaw);
        const bool bQuarterTurn = FMath::Abs(FMath::Abs(Yaw) - 90.0) <= 20.0;
        const bool bMirror = bQuarterTurn && Yaw < 0.0;
        MotionRig->BedMirror = bMirror ? FMath::SmoothStep(0.0f, 0.055f, ClipAlpha) : 0.0;
        MotionRig->ActivityPose.BedSupport = FMath::SmoothStep(0.54f, 0.87f, ClipAlpha);
        // The clip is authored with a 58.5 cm seat offset. Hold the wrist in world space
        // across the weight-bearing part of the arc, including on narrower mattresses.
        MotionRig->BraceWeight = bQuarterTurn ? FMath::SmoothStep(0.14f, 0.30f, ClipAlpha)
            * (1.0f - FMath::SmoothStep(0.66f, 0.85f, ClipAlpha)) : 0.0;
        MotionRig->BraceTarget = Seat.TransformPosition(FVector(-24.87, bMirror ? 31.1 : -31.1, 2.9));
    }
    else
    {
        MotionRig->ActivityPose.SideSupport = ActiveClip == PoseClips[1]
            ? FMath::SmoothStep(0.52f, 0.83f, ClipAlpha) : 1.0f - FMath::SmoothStep(0.0f, 0.18f, ClipAlpha);
        const float Shift = ActiveClip->HasCurveData(BedShiftCurve, false)
            ? ActiveClip->EvaluateCurveData(BedShiftCurve, Context) : FMath::SmoothStep(0.22f, 0.79f, ClipAlpha);
        const float Turn = ActiveClip->HasCurveData(BedTurnCurve, false)
            ? ActiveClip->EvaluateCurveData(BedTurnCurve, Context) : FMath::SmoothStep(0.15f, 0.76f, ClipAlpha);
        SetWorldLocationAndRotation(
            FMath::Lerp(SegmentStart.GetLocation(), SegmentEnd.GetLocation(), bForward ? Shift : 1.0f - Shift),
            FQuat::Slerp(SegmentStart.GetRotation(), SegmentEnd.GetRotation(), bForward ? Turn : 1.0f - Turn));
    }

    if (SegmentElapsed >= Duration)
    {
        MotionRig->TransferClip = INDEX_NONE;
        CurrentPose = StepPose;
        StartPoseTransition();
    }
}

void UPillowStarsCompanion::Clear()
{
    ResetEntrance();
    SetAutonomous(false);
    PillowOccluder = {};
    SetBedOccluder({});
    bPlaced = false;
    RequestedPose = CurrentPose = StepPose = EPillowCompanionPose::Seated;
    bViewerTracked = false;
    bViewRenderable = false;
    ResetHandReaction();
    if (MotionRig)
    {
        MotionRig->ResetBodyCollision();
    }
    bResting = false;
    bAuthoredEyesClosed = false;
    UpdateVisibility();
}

void UPillowStarsCompanion::SetBedOccluder(const FPillowStarsBedOccluder& Bed)
{
    BedOccluder = Bed;
    BedOccluder.Outward = Bed.Outward.GetSafeNormal2D();
    if (MotionRig) { MotionRig->GarmentBed = BedOccluder; }
    if (BedOccluder.IsValid())
    {
        UE_LOG(LogPillowStarsCompanion, Display, TEXT("Calibrated mattress mask."));
    }
    UpdateBedOcclusion(true);
}

void UPillowStarsCompanion::SetPillowOccluder(const FPillowStarsBedOccluder& Pillow)
{
    PillowOccluder = Pillow;
    PillowOccluder.Outward = Pillow.Outward.GetSafeNormal();
    PillowOccluder.Up = Pillow.Up.GetSafeNormal();
    UpdateBedOcclusion(true);
}

void UPillowStarsCompanion::RebaseWorldAnchors(const FTransform& Delta)
{
    if (!bPlaced)
    {
        return;
    }

    SetWorldTransform(GetComponentTransform() * Delta);
    EveningEye = Delta.TransformPosition(EveningEye);
    EveningFocus = Delta.TransformPosition(EveningFocus);
    Social.Signals.Reset();
    SeatedPlacement *= Delta;
    RestPlacement *= Delta;
    SegmentStart *= Delta;
    SegmentEnd *= Delta;
    if (bEntering || bStanding)
    {
        EntrancePose.Floor *= Delta;
        FootSwingStart = Delta.TransformPosition(FootSwingStart);
        FootSwingEnd = Delta.TransformPosition(FootSwingEnd);
        FootSwingStartYaw = Delta.TransformRotation(FootSwingStartYaw);
        FootSwingEndYaw = Delta.TransformRotation(FootSwingEndYaw);
        for (int32 Side = 0; Side < 2; ++Side)
        {
            EntrancePose.Feet[Side] = Delta.TransformPosition(EntrancePose.Feet[Side]);
            EntrancePose.FootYaw[Side] = Delta.TransformRotation(EntrancePose.FootYaw[Side]);
            PlantedFeet[Side] = Delta.TransformPosition(PlantedFeet[Side]);
            PlantedFootYaw[Side] = Delta.TransformRotation(PlantedFootYaw[Side]);
        }
        if (EntrancePose.DoorHandle)
        {
            *EntrancePose.DoorHandle = Delta.TransformPosition(*EntrancePose.DoorHandle);
        }
    }
    if (MotionRig)
    {
        MotionRig->RebaseWorldContacts(Delta);
        if (MotionRig->Entrance)
        {
            MotionRig->Entrance = EntrancePose;
        }
    }
    InvitationPoint = Delta.TransformPosition(InvitationPoint);
    ActivityMattress.Rebase(Delta);
    PillowOccluder.Rebase(Delta);
    FPillowStarsBedOccluder RebasedOccluder = BedOccluder;
    RebasedOccluder.Rebase(Delta);
    SetBedOccluder(RebasedOccluder);
    ResetHandReaction();
}

void UPillowStarsCompanion::UpdateBedOcclusion(bool bGeometryChanged)
{
    bool bEnabled = true;
#if !UE_BUILD_SHIPPING
    bEnabled = CVarBedOcclusion.GetValueOnGameThread() != 0;
#endif
    const bool bMaskBed = bEnabled && BedOccluder.IsValid();
    const bool bMaskPillow = bEnabled && PillowOccluder.IsValid();
    if (!bGeometryChanged && bMaskBed == bAppliedBedOcclusion && bMaskPillow == bAppliedPillowOcclusion)
    {
        return;
    }
    bAppliedBedOcclusion = bMaskBed;
    bAppliedPillowOcclusion = bMaskPillow;
    const auto UpdateMask = [&](UMaterialInstanceDynamic* Material)
    {
        Material->SetScalarParameterValue(BedEnabled, bMaskBed ? 1.0f : 0.0f);
        Material->SetScalarParameterValue(PillowEnabled, bMaskPillow ? 1.0f : 0.0f);
        if (bGeometryChanged && BedOccluder.IsValid())
        {
            Material->SetVectorParameterValue(BedCenter, FLinearColor(BedOccluder.Center));
            Material->SetVectorParameterValue(BedOutward, FLinearColor(BedOccluder.Outward));
            Material->SetVectorParameterValue(BedHalfExtents, FLinearColor(BedOccluder.HalfExtents));
        }
        if (bGeometryChanged && PillowOccluder.IsValid())
        {
            Material->SetVectorParameterValue(PillowCenter, FLinearColor(PillowOccluder.Center));
            Material->SetVectorParameterValue(PillowOutward, FLinearColor(PillowOccluder.Outward));
            Material->SetVectorParameterValue(PillowHalfExtents, FLinearColor(PillowOccluder.HalfExtents));
            Material->SetVectorParameterValue(PillowUp, FLinearColor(PillowOccluder.Up));
        }
    };
    for (UMaterialInstanceDynamic* Material : AuthoredMaterials) { UpdateMask(Material); }
    if (ContactMaterial) { UpdateMask(ContactMaterial); }
    if (ActivityProps)
    {
        ActivityProps->SetBedOccluders(BedOccluder, PillowOccluder, bEnabled);
    }
}

bool UPillowStarsCompanion::HasPlacementClearance(const FVector& Seat, const FVector& FacingDirection, const FVector& ViewOrigin,
    bool bLieDown) const
{
    if (!UsesAuthoredModel())
    {
        return true;
    }
    const FVector FromSeat = ViewOrigin - Seat;
    const FVector ViewerInPose = FaceViewer(FacingDirection).UnrotateVector(FromSeat);
    const FBox& PoseBounds = bLieDown ? LyingBounds : SeatedBounds;
    return PoseBounds.IsValid && PoseBounds.ComputeSquaredDistanceToPoint(ViewerInPose) >= FMath::Square(PlacementClearance);
}

bool UPillowStarsCompanion::GetHandContactTargets(FVector& OutHead, FVector& OutChest) const
{
    if (!MotionRig || !bPlaced || !bViewerTracked || bEntering || IsTransitioningPose() || SessionVisibility <= RestVisibilityThreshold)
    {
        return false;
    }

    FVector Head, Neck, Chest;
    if (!MotionRig->GetContactPose(Head, Neck, Chest))
    {
        return false;
    }
    OutHead = Head + (Head - Neck).GetSafeNormal() * HeadCenterFromJoint;
    OutChest = FMath::Lerp(Chest, Neck, 0.20);
    return true;
}

bool UPillowStarsCompanion::GetActionAnchor(FVector& OutHead) const
{
    // Replies follow the moving head during a roll. Touch and body selection stay disabled until it settles.
    return MotionRig && bPlaced && bViewerTracked && !bEntering && SessionVisibility > RestVisibilityThreshold
        && MotionRig->GetActivityHead(OutHead);
}

bool UPillowStarsCompanion::RayHit(const FVector& Origin, const FVector& Direction, double& Distance) const
{
    FVector Head, Chest;
    const FVector Ray = Direction.GetSafeNormal();
    if (Origin.ContainsNaN() || Ray.IsNearlyZero() || !GetHandContactTargets(Head, Chest))
    {
        return false;
    }
    double Hit = TNumericLimits<double>::Max();
    const bool bHead = HitFigureSphere(Origin, Ray, Head, SolidHeadRadius + 2.0, Hit);
    const bool bChest = HitFigureSphere(Origin, Ray, Chest, SolidTorsoRadius + 4.0, Hit);
    if (bHead || bChest)
    {
        Distance = Hit;
        return true;
    }
    return false;
}

bool UPillowStarsCompanion::IsHandContactInsideBed(const FVector& WorldPoint) const
{
    return BedOccluder.ContainsPoint(WorldPoint) || PillowOccluder.ContainsPoint(WorldPoint);
}

void UPillowStarsCompanion::SetHandCollisionProbe(int32 Hand, const FVector& Finger, const FVector& Palm, bool bValid)
{
    check(Hand == 0 || Hand == 1);
    const bool bFingerExposed = bValid && !Finger.ContainsNaN() && !IsHandContactInsideBed(Finger);
    const bool bPalmExposed = bValid && !Palm.ContainsNaN() && !IsHandContactInsideBed(Palm);
    HandCollisionProbes[Hand][0] = {Finger, bFingerExposed ? FingertipRadius : 0.0};
    HandCollisionProbes[Hand][1] = {Palm, bPalmExposed ? PalmRadius : 0.0};
}

void UPillowStarsCompanion::ReactToHandContact(bool bPetting, const FVector& ContactWorldPosition)
{
    FVector HeadCenter, ChestCenter;
    if (ContactWorldPosition.ContainsNaN() || IsHandContactInsideBed(ContactWorldPosition)
        || !GetHandContactTargets(HeadCenter, ChestCenter))
    {
        return;
    }
    // Let an in-progress stroke settle before another gentle reaction. A tap
    // can interrupt it, but it starts from the head's current orientation.
    if (bPetting && HandReactionAge < 0.68f)
    {
        return;
    }

    FVector Head, Neck, Chest;
    if (!MotionRig->GetContactPose(Head, Neck, Chest))
    {
        return;
    }
    const FVector HeadUp = (Head - Neck).GetSafeNormal();
    const FVector TouchDirection = (ContactWorldPosition - HeadCenter).GetSafeNormal();
    FVector Axis = HeadUp.Cross(TouchDirection).GetSafeNormal();
    if (CurrentPose != EPillowCompanionPose::Seated)
    {
        // A resting head turns parallel to the mattress and keeps its pillow support.
        Axis = FVector::UpVector * (Axis.Z < 0.0 ? -1.0 : 1.0);
    }
    else if (Axis.IsNearlyZero())
    {
        Axis = HeadUp.Cross(MotionRig->GetForwardVector()).GetSafeNormal();
    }
    HandReactionAxis = MotionRig->GetComponentTransform().InverseTransformVectorNoScale(Axis * (bPetting ? 1.0 : -1.0));
    InitialHeadReaction = MotionRig->HeadReaction;
    bPettingReaction = bPetting;
    HandReactionAge = 0.0f;
    const bool bSoftContact = MotionRig->HasCloseContact() || (bPetting && FMath::Abs(HeadUp | TouchDirection) < 0.52);
    if (!bSoftContact) { ReactToComicTouch(bPetting); }
    if (bPetting && !bSoftContact && bAutonomous && !bUserInteracting && !bConversing && !bStanding && !bEntering
        && !ActiveGesture && Routine == EPillowCompanionRoutine::Normal && ThanksCooldown <= 0.0f)
    {
        RequestGesture(EPillowCompanionGesture::Thanks);
    }
    const bool bClothContact = !bPetting
        && FVector::DistSquared(ContactWorldPosition, ChestCenter) < FVector::DistSquared(ContactWorldPosition, HeadCenter);
    if (ActivityProps && !bResting && (bPetting || bClothContact))
    {
        ActivityProps->PlayTouchSound(bPetting, bPetting ? HeadCenter : ChestCenter, ActivityVolume);
    }
}

float UPillowStarsCompanion::AdvanceHandReaction(float DeltaSeconds)
{
    const float Duration = bPettingReaction ? 0.90f : 0.34f;
    if (HandReactionAge >= Duration)
    {
        return 0.0f;
    }

    HandReactionAge += FMath::Clamp(DeltaSeconds, 0.0f, MaxPoseStepSeconds);
    if (HandReactionAge >= Duration)
    {
        // A tap ends at 0.34 s, before the blink and stroking guards expire.
        // Return to the same idle state as placement instead of freezing that clock.
        ResetHandReaction();
        return 0.0f;
    }
    const float Attack = FMath::SmoothStep(0.0f, bPettingReaction ? 0.28f : 0.12f, HandReactionAge);
    const float Release = 1.0f - FMath::SmoothStep(bPettingReaction ? 0.37f : 0.14f, Duration, HandReactionAge);
    const bool bSeated = CurrentPose == EPillowCompanionPose::Seated;
    const float Degrees = bPettingReaction ? (bSeated ? 1.8f : 1.3f) : (bSeated ? 2.6f : 1.6f);
    const float Response = Routine == EPillowCompanionRoutine::Drowsy ? 0.45f : 1.0f;
    const FQuat Target(HandReactionAxis, FMath::DegreesToRadians(Degrees * Release * Response));
    MotionRig->HeadReaction = FQuat::Slerp(InitialHeadReaction, Target, Attack);
    // A stroke keeps its relaxed head tilt after the brief blink ends.
    return bPettingReaction
        ? FMath::SmoothStep(0.0f, 0.07f, HandReactionAge) * (1.0f - FMath::SmoothStep(0.095f, 0.21f, HandReactionAge))
        : Attack * Release;
}

void UPillowStarsCompanion::ResetHandReaction()
{
    HandReactionAge = 1.0f;
    if (MotionRig)
    {
        MotionRig->HeadReaction = FQuat::Identity;
    }
}

void UPillowStarsCompanion::SetAutonomous(bool bEnabled)
{
    bAutonomous = bEnabled;
    ResetActivity();
}

bool UPillowStarsCompanion::OfferLap()
{
    if (!bPlaced || !MotionRig || bStanding || bEntering || bResting || bShowPreview
        || Routine != EPillowCompanionRoutine::Normal || IsTransitioningPose()
        || CurrentPose != EPillowCompanionPose::Seated) { return false; }
    DeferAutonomousRest();
    bAnnounceSeatInvitation = false;
    MotionRig->OfferLap();
    return true;
}

void UPillowStarsCompanion::RequestGesture(EPillowCompanionGesture Gesture)
{
    if (!bPlaced || bEntering || bResting || !MotionRig || IsTransitioningPose()
        || CurrentPose != EPillowCompanionPose::Seated)
    {
        return;
    }
    if (Gesture == EPillowCompanionGesture::Yawn || Gesture == EPillowCompanionGesture::Thanks)
    {
        if (bStanding || ActiveGesture || Routine != EPillowCompanionRoutine::Normal)
        {
            return;
        }
        if (Gesture == EPillowCompanionGesture::Yawn) { YawnCooldown = ExpressionRandom.FRandRange(92.0f, 156.0f); }
        else { ThanksCooldown = 16.0f; }
    }
    if (Gesture == EPillowCompanionGesture::Greet && ActiveGesture == Gesture)
    {
        return;
    }
    if (Gesture == EPillowCompanionGesture::Greet) { MotionRig->CancelLapOffer(); }
    ActiveGesture = Gesture;
    GestureTime = 0.0f;
    GestureCooldown = GestureRandom.FRandRange(14.0f, 24.0f);
    UE_LOG(LogPillowStarsCompanion, Display, TEXT("Companion gesture %d started."), static_cast<int32>(Gesture));
}

void UPillowStarsCompanion::SetRoomBrightness(float Brightness)
{
    const float NewBrightness = FMath::Clamp(Brightness, 0.0f, 1.0f);
    if (FMath::IsNearlyEqual(RoomBrightness, NewBrightness))
    {
        return;
    }
    RoomBrightness = NewBrightness;
    if (ActivityProps && BedAction == EPillowCompanionBedAction::Read && RoomBrightness <= UE_KINDA_SMALL_NUMBER)
    {
        BedAction = EPillowCompanionBedAction::Daydream;
        ActivityProps->Clear();
    }
    ApplyRoomLighting();
}

void UPillowStarsCompanion::ApplyRoomLighting()
{
    // Exposure belongs to room transmission. A scene change only tints the key.
    const float Gain = FMath::Lerp(0.075f, 0.90f, FMath::Pow(RoomBrightness, 1.75f));
    if (UsesAuthoredModel())
    {
        const FHashedMaterialParameterInfo TintParameter(CompanionTint);
        for (UMaterialInstanceDynamic* Material : AuthoredMaterials)
        {
            Material->SetScalarParameterValue(TEXT("CompanionWarmth"), LightWarmth);
            FLinearColor BaseTint;
            if (Material->Parent && Material->Parent->GetVectorParameterValue(TintParameter, BaseTint))
            {
                Material->SetVectorParameterValue(CompanionTint,
                    FLinearColor(BaseTint.R * Gain, BaseTint.G * Gain, BaseTint.B * Gain, BaseTint.A));
            }
        }
    }
    else if (CloudMaterial)
    {
        const float Glow = Gain * FMath::Lerp(0.34f, 1.0f, SessionVisibility);
        CloudMaterial->SetVectorParameterValue(Tint, CloudColor * Glow);
        FaceMaterial->SetVectorParameterValue(Tint, FaceColor * Glow);
        EyeMaterial->SetVectorParameterValue(Tint, EyeColor * Glow);
    }
}

void UPillowStarsCompanion::SetSessionFade(float Visibility)
{
    const float NewVisibility = FMath::Clamp(Visibility, 0.0f, 1.0f);
    if (!Figure || FMath::IsNearlyEqual(SessionVisibility, NewVisibility))
    {
        return;
    }

    SessionVisibility = NewVisibility;
    const bool bNewResting = bPlaced && NewVisibility <= RestVisibilityThreshold;
    if (bNewResting != bResting)
    {
        bResting = bNewResting;
        bAuthoredEyesClosed = bResting;
        if (bResting)
        {
            ResetHandReaction();
            if (ActivityProps)
            {
                ActivityProps->StopInteractionAudio();
            }
            UE_LOG(LogPillowStarsCompanion, Display, TEXT("Companion entered its resting pose before fade completion."));
        }
    }

    if (!UsesAuthoredModel())
    {
        ApplyRoomLighting();
        Figure->SetRelativeScale3D(FVector(FMath::SmoothStep(0.0f, 0.40f, NewVisibility)));
    }
    UpdateVisibility();
}

void UPillowStarsCompanion::Advance(float DeltaSeconds, const FVector& ViewOrigin, bool bViewValid, const FVector& ViewUp)
{
    const FPillowBodyProbe Hands[] = {HandCollisionProbes[0][0], HandCollisionProbes[0][1],
        HandCollisionProbes[1][0], HandCollisionProbes[1][1]};
    for (auto& Hand : HandCollisionProbes)
    {
        for (FPillowBodyProbe& Probe : Hand)
        {
            Probe.Radius = 0.0;
        }
    }
    if (!bPlaced)
    {
        return;
    }

    if (MotionRig) { MotionRig->AdvanceLight(FMath::Clamp(DeltaSeconds, 0.0f, MaxPoseStepSeconds), !bViewRenderable); }
    if (LightWarmth != TargetWarmth)
    {
        // Limit traffic to the active material instances during a short scene change.
        LightWarmth = bViewRenderable ? FMath::FInterpConstantTo(LightWarmth, TargetWarmth,
            FMath::Clamp(DeltaSeconds, 0.0f, MaxPoseStepSeconds), 2.0f) : TargetWarmth;
        static const FName Warmth(TEXT("CompanionWarmth"));
        for (UMaterialInstanceDynamic* Material : AuthoredMaterials)
        {
            Material->SetScalarParameterValue(Warmth, LightWarmth);
        }
    }
    const bool bWasTracked = bViewerTracked;
    bViewerTracked = bViewValid && !ViewOrigin.ContainsNaN();
#if !UE_BUILD_SHIPPING
    if (UsesAuthoredModel())
    {
        UpdateBedOcclusion();
    }
#endif
    if (bViewerTracked)
    {
        bViewRenderable = true;
    }
    else if (bWasTracked && MotionRig)
    {
        MotionRig->HoldBodyCollision();
        if (Comic.Face != EComicFace::None)
        {
            Comic.Face = EComicFace::None;
            const float Neutral[BasicFaceCount] = {ClosedEyes};
            ApplyFaceWeights(Neutral, EComicFace::None, 0.0f);
        }
    }

    if (!bViewRenderable || SessionVisibility <= UE_KINDA_SMALL_NUMBER)
    {
        ResetHandReaction();
        if (ActivityProps)
        {
            ActivityProps->Clear();
        }
        if (MotionRig)
        {
            MotionRig->ResetBodyCollision();
        }
        UpdateVisibility();
        return;
    }
    if (!bViewerTracked)
    {
        if (ActivityProps)
        {
            ActivityProps->StopInteractionAudio();
            // Head tracking may briefly stall while the looping sound continues.
            if (ActivityProps->HasSleepVoice()) { Breath.Advance(DeltaSeconds, 1.0f, 0.0f, 0.0f, true); }
        }
        UpdateVisibility();
        return;
    }

    if (bEntering || bStanding)
    {
        const float Step = FMath::Clamp(DeltaSeconds, 0.0f, MaxPoseStepSeconds);
        EntrancePose.Elapsed += Step;
        EntrancePose.TurnWeight = FMath::FInterpConstantTo(EntrancePose.TurnWeight, TargetTurnWeight, Step, 4.4);
        EntrancePose.TurnLead = FMath::FInterpTo(EntrancePose.TurnLead, TargetTurnLead, Step, 9.0);
        EntrancePose.WalkBlend = FMath::FInterpConstantTo(EntrancePose.WalkBlend, TargetWalkWeight, Step, 4.4);
        for (int32 Side = 0; Side < 2; ++Side)
        {
            EntrancePose.FootLift[Side] = FMath::FInterpConstantTo(EntrancePose.FootLift[Side], TargetFootLift[Side], Step, 58.0);
        }
        if (bStanding)
        {
            EntrancePose.Peek = FMath::FInterpConstantTo(EntrancePose.Peek, 0.0, Step, 3.6);
            EntrancePose.Wave = FMath::FInterpConstantTo(EntrancePose.Wave, 0.0, Step, 3.6);
        }
        if (bArrivalSitting)
        {
            SegmentElapsed += Step;
            EntrancePose.Sit = FMath::Min(1.0, SegmentElapsed / ArrivalSitSeconds);
            if (SegmentElapsed >= ArrivalSitSeconds)
            {
                ResetEntrance();
                UE_LOG(LogPillowStarsCompanion, Display, TEXT("Companion finished arrival at the bedside."));
            }
        }
        if (bEntering || bStanding)
        {
            MotionRig->Entrance = EntrancePose;
        }
    }
    else
    {
        AdvancePoseTransition(DeltaSeconds);
    }
    ElapsedSeconds += DeltaSeconds;
    const float Blink = AdvanceBlink(FMath::Clamp(DeltaSeconds, 0.0f, MaxPoseStepSeconds));
    const float Rest = 1.0f - FMath::SmoothStep(0.23f, 0.92f, SessionVisibility);
    const float AwakeBreath = FMath::Sin(ElapsedSeconds * (2.0f * PI / 5.4f));
    if (UsesAuthoredModel())
    {
        bAuthoredEyesClosed = bResting || CurrentPose != EPillowCompanionPose::Seated || Blink > 0.6f;
        if (MotionRig)
        {
            AdvanceGestures(DeltaSeconds, ViewOrigin);
            const bool bTransitioning = IsTransitioningPose() || bEntering;
            const bool bBedSupported = !bEntering && !bStanding
                && (IsTransitioningPose() || CurrentPose != EPillowCompanionPose::Seated);
            const bool bReply = !bStanding && !bResting && !bShowPreview && !ActiveGesture && !bConversing
                && Routine == EPillowCompanionRoutine::Normal && !ViewUp.ContainsNaN();
            MotionRig->SetBodyCollisionFrame(DeltaSeconds, ViewOrigin, Hands, bTransitioning, bBedSupported, bReply,
                bReply ? ViewUp : FVector::UpVector);
            const float TouchBlink = AdvanceHandReaction(DeltaSeconds);
            UpdateActivityPresentation(DeltaSeconds, ViewOrigin, Blink, TouchBlink);

            // Audio can start or stop in UpdateActivityPresentation. Sample its
            // state here so both clocks see the same edge, even during a roll.
            const auto& Activity = MotionRig->ActivityPose;
            const float Dim = RoomBrightness < 0.30f ? 0.65f * FMath::SmoothStep(4.0f, 14.0f, QuietTime) : 0.0f;
            const float Calm = FMath::Max3(Rest, static_cast<float>(Activity.Sleeping),
                Routine == EPillowCompanionRoutine::Drowsy ? 0.9f : FMath::Max(Dim, SettlingCalm));
            Breath.Advance(DeltaSeconds, Calm, Activity.Yawn, Activity.PresetBlend, ActivityProps && ActivityProps->HasSleepVoice());
            MotionRig->ChestBreath = Breath.Chest;
        }
        else
        {
            AuthoredPivot->SetRelativeScale3D(FVector(1.0, 1.0, 1.0 + 0.006f * AwakeBreath));
        }
        UpdateVisibility();
        return;
    }

    UpdateVisibility();
    Body->SetRelativeScale3D(FVector(0.39, 0.49, 0.32 + 0.008 * AwakeBreath));
    HeadPivot->SetRelativeLocation(FVector(2 + 3.5 * Rest, 0, 35 + 0.7 * AwakeBreath - 4 * Rest));
    HeadPivot->SetRelativeRotation(FRotator(-12.0 * Rest, 0, 0));

    const double EyeHeight = FMath::Lerp(0.035, 0.010, FMath::Max(Blink, Rest));
    LeftEye->SetRelativeScale3D(FVector(0.036, 0.045, EyeHeight));
    RightEye->SetRelativeScale3D(FVector(0.036, 0.045, EyeHeight));
}

void UPillowStarsCompanion::UpdateVisibility()
{
    const bool bShowFigure = bPlaced && bViewRenderable && SessionVisibility > UE_KINDA_SMALL_NUMBER;
    if (Figure && Figure->IsVisible() != bShowFigure)
    {
        Figure->SetVisibility(bShowFigure, !UsesAuthoredModel());
    }
    if (UsesAuthoredModel())
    {
        const float Opacity = bShowFigure ? FMath::Min(SessionVisibility / AuthoredFadeStart, 1.0f) : 0.0f;
        if (!FMath::IsNearlyEqual(AppliedAuthoredOpacity, Opacity))
        {
            AppliedAuthoredOpacity = Opacity;
            for (UMaterialInstanceDynamic* Material : AuthoredMaterials)
            {
                Material->SetScalarParameterValue(CompanionFade, Opacity);
            }
        }
        const bool bShowStatic = bShowFigure && !MotionRig;
        const bool bLying = CurrentPose != EPillowCompanionPose::Seated;
        if (AwakePose && RestPose)
        {
            AwakePose->SetVisibility(bShowStatic && !bLying && !bAuthoredEyesClosed);
            RestPose->SetVisibility(bShowStatic && !bLying && bAuthoredEyesClosed);
        }
        if (LyingAwakePose && LyingRestPose)
        {
            LyingAwakePose->SetVisibility(bShowStatic && bLying && !bAuthoredEyesClosed);
            LyingRestPose->SetVisibility(bShowStatic && bLying && bAuthoredEyesClosed);
        }
        if (MotionRig)
        {
            MotionRig->SetVisibility(bShowFigure);
            MotionRig->SetContactVisibility(Opacity * FMath::Lerp(0.24f, 1.0f, RoomBrightness));
            const bool bAnimate = bShowFigure && bViewerTracked;
            if (MotionRig->IsComponentTickEnabled() != bAnimate)
            {
                MotionRig->SetComponentTickEnabled(bAnimate);
            }
        }
    }
    if (PreviewBed)
    {
        const bool bShowBed = bPlaced && bViewRenderable && bShowPreview;
        if (PreviewBed->IsVisible() != bShowBed)
        {
            PreviewBed->SetVisibility(bShowBed);
        }
    }
}
