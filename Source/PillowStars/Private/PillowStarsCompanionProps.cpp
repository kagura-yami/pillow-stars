#include "PillowStarsCompanionProps.h"

#include "PillowStarsBedOcclusion.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "Sound/SoundWave.h"
#include "StaticMeshAttributes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SCanvas.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
enum EBookSurface : int32 { Cover, Edges, Paper, Ink, SurfaceCount };
const FName TintParameter(TEXT("Tint"));
const FColor PagePalette[SurfaceCount] = {FColor::FromHex(TEXT("80545E")), FColor::FromHex(TEXT("C8AA88")),
    FColor::FromHex(TEXT("EBD2B0")), FColor::FromHex(TEXT("9D7E6A"))};
const FVector2D SleepCanvas(142.0, 78.0);
constexpr float SleepVoiceGain = 0.80f;
constexpr float FirstPageTurnSeconds = 5.5f;
constexpr float PageTurnInterval = 8.0f;
constexpr float PageTurnDuration = 1.35f;
constexpr float PageSoundPhase = 0.15f;
constexpr double SpineHeight = 0.12;
constexpr float PageTurnGain = 0.72f;
const FSlateRoundedBoxBrush Cloud(FLinearColor(FColor::FromHex(TEXT("333044"))), 30.0f,
    FLinearColor(FColor::FromHex(TEXT("756C88"))), 1.2f);
const FSlateRoundedBoxBrush Puff(FLinearColor(FColor::FromHex(TEXT("655E75"))), 7.0f);

UStaticMesh* BuildBookMesh(UObject* Owner, const TArray<TObjectPtr<UMaterialInstanceDynamic>>& Materials, bool bLoosePage = false)
{
    FMeshDescription Description;
    FStaticMeshAttributes Attributes(Description);
    Attributes.Register();
    Attributes.GetVertexInstanceUVs().SetNumChannels(1);
    FPolygonGroupID Groups[SurfaceCount];
    UStaticMesh* Mesh = NewObject<UStaticMesh>(Owner);
    for (int32 Index = 0; Index < SurfaceCount; ++Index)
    {
        // Fast-built static meshes can compact section indices when a polygon
        // group is empty. The turning sheet has only paper and ink.
        if (bLoosePage && Index != Paper && Index != Ink) { continue; }
        const FName SlotName(*FString::Printf(TEXT("BookSurface%d"), Index));
        Groups[Index] = Description.CreatePolygonGroup();
        Attributes.GetPolygonGroupMaterialSlotNames()[Groups[Index]] = SlotName;
        FStaticMaterial& Slot = Mesh->GetStaticMaterials().Emplace_GetRef(Materials[Index], SlotName);
        Slot.UVChannelData = FMeshUVChannelInfo(0.0f);
    }
    const auto Quad = [&](EBookSurface Surface, const FVector& A, const FVector& B, const FVector& C, const FVector& D)
    {
        const FVector Tangent = (B - A).GetSafeNormal();
        const FVector Normal = FVector::CrossProduct(Tangent, C - A).GetSafeNormal();
        FVertexInstanceID Corners[4];
        const FVector Outline[] = {A, B, C, D};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Outline); ++Index)
        {
            const FVertexID Vertex = Description.CreateVertex();
            Attributes.GetVertexPositions()[Vertex] = FVector3f(Outline[Index]);
            const FVertexInstanceID Corner = Description.CreateVertexInstance(Vertex);
            Attributes.GetVertexInstanceNormals()[Corner] = FVector3f(Normal);
            Attributes.GetVertexInstanceTangents()[Corner] = FVector3f(Tangent);
            Attributes.GetVertexInstanceBinormalSigns()[Corner] = 1.0f;
            Corners[Index] = Corner;
        }
        const FVertexInstanceID First[]{Corners[0], Corners[1], Corners[2]};
        const FVertexInstanceID Second[]{Corners[0], Corners[2], Corners[3]};
        Description.CreateTriangle(Groups[Surface], First);
        Description.CreateTriangle(Groups[Surface], Second);
    };
    constexpr double PageDepth = 5.9;
    constexpr double PageWidth = 9.1;
    constexpr double BandWidth = PageWidth * 0.25;
    const auto Curve = [bLoosePage](double Width)
    {
        return (bLoosePage ? 0.0 : SpineHeight) + 0.42 * FMath::Sin(PI * Width / PageWidth) + 0.035 * Width;
    };
    const auto Height = [&Curve](double Y)
    {
        const double Start = FMath::Min(PageWidth - BandWidth, FMath::FloorToDouble(FMath::Abs(Y) / BandWidth) * BandWidth);
        return FMath::Lerp(Curve(Start), Curve(Start + BandWidth), (FMath::Abs(Y) - Start) / BandWidth);
    };
    const auto Sheet = [&Height, &Quad](EBookSurface Surface, double X0, double X1, double Y0, double Y1, double Offset)
    {
        Quad(Surface, {X0, Y0, Height(Y0) + Offset}, {X1, Y0, Height(Y0) + Offset},
            {X1, Y1, Height(Y1) + Offset}, {X0, Y1, Height(Y1) + Offset});
    };
    for (double Side : {-1.0, 1.0})
    {
        if (bLoosePage && Side < 0.0) { continue; }
        const double Outside = Side * PageWidth;
        for (int32 Band = 0; Band < 4; ++Band)
        {
            const double Inner = Outside * Band * 0.25;
            const double Outer = Outside * (Band + 1) * 0.25;
            Sheet(Paper, -PageDepth, PageDepth, Inner, Outer, 0.0);
            if (bLoosePage) { continue; }
            Sheet(Cover, -6.25, 6.25, Inner, Outer + (Band == 3 ? Side * 0.34 : 0.0), -0.58);
            for (const double X : {-PageDepth, PageDepth})
            {
                Quad(Edges, {X, Inner, Height(Inner)}, {X, Outer, Height(Outer)},
                    {X, Outer, Height(Outer) - 0.51}, {X, Inner, Height(Inner) - 0.51});
            }
        }
        if (!bLoosePage)
        {
            Quad(Edges, {-PageDepth, Outside, Height(Outside)}, {PageDepth, Outside, Height(Outside)},
                {PageDepth, Outside, Height(Outside) - 0.51}, {-PageDepth, Outside, Height(Outside) - 0.51});
        }
        for (int32 Line = 0; Line < 9; ++Line)
        {
            const double X = 4.31 - Line * 0.96;
            const double LineEnd = Line == 0 ? 5.42 : (Line % 4 == 3 ? 6.15 : 7.7 - (Line % 3) * 0.34);
            const double LineWidth = Line == 0 ? 0.32 : 0.15;
            // Split the ink along the page curvature so the lines stay on the paper.
            for (int32 Band = 0; Band < 4; ++Band)
            {
                const double Inner = FMath::Max(1.25, PageWidth * Band * 0.25);
                const double Outer = FMath::Min(LineEnd, PageWidth * (Band + 1) * 0.25);
                if (Inner < Outer)
                {
                    Sheet(Ink, X, X + LineWidth, Side * Inner, Side * Outer, 0.024);
                    if (bLoosePage) { Sheet(Ink, X, X + LineWidth, Inner, Outer, -0.024); }
                }
            }
        }
    }
    if (!bLoosePage) { Sheet(Cover, -6.25, 6.25, -0.28, 0.28, -0.54); }
    UStaticMesh::FBuildMeshDescriptionsParams Options;
    Options.bFastBuild = true;
    Options.bCommitMeshDescription = false;
    Options.bMarkPackageDirty = false;
    return Mesh->BuildFromMeshDescriptions({&Description}, Options) ? Mesh : nullptr;
}
}

void UPillowStarsCompanionProps::Build(bool bStandingOnly)
{
    AActor* Owner = GetOwner();
    if (!Owner || InteractionAudio)
    {
        return;
    }
    const auto MakeSpatialAudio = [Owner, this](FName Name, float Radius, float Falloff)
    {
        UAudioComponent* Audio = NewObject<UAudioComponent>(Owner, Name);
        Audio->SetupAttachment(this);
        Audio->bAutoActivate = false;
        Audio->bOverrideAttenuation = true;
        Audio->AttenuationOverrides.bSpatialize = true;
        Audio->AttenuationOverrides.AttenuationShapeExtents = FVector(Radius, 0.0, 0.0);
        Audio->AttenuationOverrides.FalloffDistance = Falloff;
        Audio->RegisterComponent();
        return Audio;
    };
    InteractionAudio = MakeSpatialAudio(TEXT("PillowCompanionFoley"), 30.0f, 145.0f);
    HeadStroke = LoadObject<USoundWave>(nullptr, TEXT("/Game/PillowStars/Audio/S_PetStroke.S_PetStroke"));
    ClothTouch = LoadObject<USoundWave>(nullptr, TEXT("/Game/PillowStars/Audio/S_ClothTouch.S_ClothTouch"));
    // The walking guest can respond to touch but never occupies the bed.
    if (bStandingOnly) { return; }

    UMaterialInterface* ReadingMaterial = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/PillowStars/Companion/M_CompanionBook.M_CompanionBook"));
    if (ReadingMaterial)
    {
        Book = NewObject<UStaticMeshComponent>(Owner);
        Book->SetupAttachment(this);
        Book->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Book->SetCastShadow(false);
        Book->SetVisibility(false);
        for (int32 Index = 0; Index < SurfaceCount; ++Index)
        {
            BookMaterials.Add(UMaterialInstanceDynamic::Create(ReadingMaterial, Book));
        }
        Book->SetStaticMesh(BuildBookMesh(Book, BookMaterials));
        Book->RegisterComponent();

        // One reusable sheet shares the book's tint, pillow and mattress masks.
        TurningPage = NewObject<UStaticMeshComponent>(Owner);
        TurningPage->SetupAttachment(Book);
        TurningPage->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        TurningPage->SetCastShadow(false);
        TurningPage->SetVisibility(false);
        TurningPage->SetStaticMesh(BuildBookMesh(TurningPage, BookMaterials, true));
        TurningPage->RegisterComponent();
    }

    SleepBubble = NewObject<UWidgetComponent>(Owner);
    SleepBubble->SetupAttachment(this);
    SleepBubble->SetWidgetSpace(EWidgetSpace::World);
    SleepBubble->SetBlendMode(EWidgetBlendMode::Masked);
    SleepBubble->SetBackgroundColor(FLinearColor::Transparent);
    SleepBubble->SetDrawSize(SleepCanvas);
    SleepBubble->SetPivot(FVector2D(0.5, 0.60));
    SleepBubble->SetWorldScale3D(FVector(0.102));
    SleepBubble->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SleepBubble->SetManuallyRedraw(true);
    SleepBubble->SetTickWhenOffscreen(true);
    SleepBubble->SetVisibility(false);
    const TSharedRef<SCanvas> Canvas = SNew(SCanvas).Visibility(EVisibility::HitTestInvisible);
    Canvas->AddSlot().Position(FVector2D(19, 2)).Size(FVector2D(119, 57))
        [SNew(SBorder).BorderImage(&Cloud)];
    Canvas->AddSlot().Position(FVector2D(25, 58)).Size(FVector2D(11, 11))
        [SNew(SBorder).BorderImage(&Puff)];
    Canvas->AddSlot().Position(FVector2D(13, 69)).Size(FVector2D(6, 6))
        [SNew(SBorder).BorderImage(&Puff)];
    const TWeakObjectPtr<UPillowStarsCompanionProps> WeakThis(this);
    for (int32 Letter = 0; Letter < 3; ++Letter)
    {
        Canvas->AddSlot().Position(FVector2D(44 + 24 * Letter, 29 - 9 * Letter)).Size(FVector2D(35, 40))
        [
            SNew(STextBlock)
            .Font(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 15 + 5 * Letter))
            .Text(FText::AsCultureInvariant(TEXT("Z")))
            .ColorAndOpacity_Lambda([WeakThis, Letter]() -> FSlateColor
            {
                const float Phase = WeakThis.IsValid() ? WeakThis->SleepSeconds - Letter * 0.24f : 0.0f;
                FLinearColor Color(FColor::FromHex(TEXT("DACEED")));
                Color.A = 0.66f + 0.25f * (0.5f + 0.5f * FMath::Sin(Phase * 1.8f));
                return Color;
            })
        ];
    }
    SleepBubble->SetSlateWidget(Canvas);
    SleepBubble->RegisterComponent();
    SleepBubble->SetTickMode(ETickMode::Disabled);

    SleepBreath = MakeSpatialAudio(TEXT("PillowSleepBreath"), 35.0f, 170.0f);
    SleepBreath->SetSound(LoadObject<USoundWave>(nullptr, TEXT("/Game/PillowStars/Audio/S_CompanionSleep.S_CompanionSleep")));
    PageTurn = LoadObject<USoundWave>(nullptr, TEXT("/Game/PillowStars/Audio/S_PageTurn.S_PageTurn"));
    NextPageTurnSeconds = FirstPageTurnSeconds;
}

void UPillowStarsCompanionProps::PlayInteractionSound(USoundWave* Sound, const FVector& Position, float Gain, float Volume)
{
    if (!InteractionAudio || !Sound || Volume <= UE_KINDA_SMALL_NUMBER)
    {
        return;
    }
    StopInteractionAudio();
    InteractionGain = Gain;
    InteractionAudio->SetSound(Sound);
    InteractionAudio->SetWorldLocation(Position);
    InteractionAudio->SetVolumeMultiplier(Volume * Gain);
    InteractionAudio->Play();
}

void UPillowStarsCompanionProps::PlayTouchSound(bool bHeadStroke, const FVector& Position, float Volume)
{
    USoundWave* Sound = bHeadStroke ? HeadStroke.Get() : ClothTouch.Get();
    if (!Sound || TouchSoundCooldown > 0.0f || Volume <= UE_KINDA_SMALL_NUMBER)
    {
        return;
    }
    PlayInteractionSound(Sound, Position, bHeadStroke ? 0.72f : 0.58f, Volume);
    TouchSoundCooldown = FMath::Max(0.85f, Sound->GetDuration() + 0.08f);
}

void UPillowStarsCompanionProps::StopInteractionAudio()
{
    if (InteractionAudio && InteractionAudio->IsPlaying())
    {
        InteractionAudio->Stop();
    }
}

void UPillowStarsCompanionProps::SetBedOccluders(const FPillowStarsBedOccluder& Bed, const FPillowStarsBedOccluder& Pillow,
    bool bEnabled)
{
    static const FName BedEnabled(TEXT("CompanionBedEnabled"));
    static const FName BedCenter(TEXT("CompanionBedCenter"));
    static const FName BedOutward(TEXT("CompanionBedOutward"));
    static const FName BedHalfExtents(TEXT("CompanionBedHalfExtents"));
    static const FName PillowEnabled(TEXT("CompanionPillowEnabled"));
    static const FName PillowCenter(TEXT("CompanionPillowCenter"));
    static const FName PillowOutward(TEXT("CompanionPillowOutward"));
    static const FName PillowUp(TEXT("CompanionPillowUp"));
    static const FName PillowHalfExtents(TEXT("CompanionPillowHalfExtents"));

    const bool bMaskBed = bEnabled && Bed.IsValid();
    const bool bMaskPillow = bEnabled && Pillow.IsValid();
    for (UMaterialInstanceDynamic* Material : BookMaterials)
    {
        Material->SetScalarParameterValue(BedEnabled, bMaskBed ? 1.0f : 0.0f);
        Material->SetScalarParameterValue(PillowEnabled, bMaskPillow ? 1.0f : 0.0f);
        if (bMaskBed)
        {
            Material->SetVectorParameterValue(BedCenter, FLinearColor(Bed.Center));
            Material->SetVectorParameterValue(BedOutward, FLinearColor(Bed.Outward.GetSafeNormal2D()));
            Material->SetVectorParameterValue(BedHalfExtents, FLinearColor(Bed.HalfExtents));
        }
        if (bMaskPillow)
        {
            Material->SetVectorParameterValue(PillowCenter, FLinearColor(Pillow.Center));
            Material->SetVectorParameterValue(PillowOutward, FLinearColor(Pillow.Outward.GetSafeNormal()));
            Material->SetVectorParameterValue(PillowUp, FLinearColor(Pillow.Up.GetSafeNormal()));
            Material->SetVectorParameterValue(PillowHalfExtents, FLinearColor(Pillow.HalfExtents));
        }
    }
}

void UPillowStarsCompanionProps::Update(float DeltaSeconds, const FVector& Viewer, const FVector& Head,
    const FVector& LeftHand, const FVector& RightHand, bool bSleeping, bool bReading, float Brightness, float Volume, bool bQuiet)
{
    // No bed props on the guest. Keep touch cooldowns and volume changes live.
    const bool bShowBook = Book && Book->GetStaticMesh() && bReading && !bSleeping && Brightness > UE_KINDA_SMALL_NUMBER
        && !Head.ContainsNaN() && !LeftHand.ContainsNaN() && !RightHand.ContainsNaN()
        && FVector::DistSquared2D(LeftHand, RightHand) > FMath::Square(7.0);
    if (Book)
    {
        if (Book->IsVisible() != bShowBook)
        {
            Book->SetVisibility(bShowBook);
        }
        if (bShowBook)
        {
            const FVector Mid = (LeftHand + RightHand) * 0.5;
            const FVector Across = (RightHand - LeftHand).GetSafeNormal2D();
            const FVector TowardHead = (Head - Mid).GetSafeNormal2D();
            const FVector Normal = (FVector::UpVector + 0.25 * TowardHead).GetSafeNormal();
            const FQuat Facing = FRotationMatrix::MakeFromZY(Normal, Across).ToQuat();
            Book->SetWorldLocationAndRotation(Mid + Normal * 2.2 - TowardHead * 2.8, Facing);
            if (!FMath::IsNearlyEqual(BookBrightness, Brightness))
            {
                BookBrightness = Brightness;
                const float Gain = FMath::Lerp(0.09f, 0.83f, FMath::Pow(FMath::Clamp(Brightness, 0.0f, 1.0f), 1.65f));
                for (int32 Index = 0; Index < BookMaterials.Num(); ++Index)
                {
                    BookMaterials[Index]->SetVectorParameterValue(TintParameter, FLinearColor(PagePalette[Index]) * Gain);
                }
            }
        }
    }

    TouchSoundCooldown = FMath::Max(0.0f, TouchSoundCooldown - DeltaSeconds);
    if (bShowBook && !bQuiet)
    {
        const float Step = FMath::Clamp(DeltaSeconds, 0.0f, 1.0f / 15.0f);
        NextPageTurnSeconds -= Step;
        if (TurnProgress > 0.0f || NextPageTurnSeconds <= 0.0f)
        {
            if (NextPageTurnSeconds <= 0.0f) { NextPageTurnSeconds = PageTurnInterval; }
            const float Previous = TurnProgress;
            TurnProgress += Step / PageTurnDuration;
            if (Previous < PageSoundPhase && TurnProgress >= PageSoundPhase)
            {
                PlayInteractionSound(PageTurn.Get(), Book->GetComponentLocation(), PageTurnGain, Volume);
            }
            if (TurnProgress >= 1.0f) { TurnProgress = 0.0f; }
        }
    }
    else
    {
        NextPageTurnSeconds = FirstPageTurnSeconds;
        TurnProgress = 0.0f;
    }
    if (TurningPage)
    {
        const bool bTurning = TurnProgress > 0.0f;
        if (bTurning)
        {
            const double Angle = UE_DOUBLE_PI * FMath::SmoothStep(0.10f, 0.91f, TurnProgress);
            // The paper straightens at the upright point and bends the other way
            // as it settles. Keep a non-zero scale even when viewed edge-on.
            const double Bend = FMath::Cos(Angle);
            const double Arch = Bend < 0.0 ? FMath::Min(-0.06, Bend) : FMath::Max(0.06, Bend);
            TurningPage->SetRelativeTransform(FTransform(FQuat(FVector::ForwardVector, Angle),
                FVector(0.0, 0.0, SpineHeight + 0.065), FVector(1.0, 1.0, Arch)));
        }
        if (TurningPage->IsVisible() != bTurning) { TurningPage->SetVisibility(bTurning); }
    }
    if (InteractionAudio && InteractionAudio->IsPlaying())
    {
        const bool bPageSound = PageTurn && InteractionAudio->GetSound() == PageTurn.Get();
        if (Volume <= UE_KINDA_SMALL_NUMBER || (bPageSound && (!bShowBook || bQuiet)))
        {
            StopInteractionAudio();
        }
        else
        {
            if (bPageSound)
            {
                InteractionAudio->SetWorldLocation(Book->GetComponentLocation());
            }
            const float Level = Volume * InteractionGain;
            if (!FMath::IsNearlyEqual(InteractionAudio->VolumeMultiplier, Level))
            {
                InteractionAudio->SetVolumeMultiplier(Level);
            }
        }
    }

    if (!SleepBubble) { return; }
    const bool bValidSleep = bSleeping && !Head.ContainsNaN() && !Viewer.ContainsNaN();
    if (bValidSleep && !bQuiet)
    {
        const bool bStarting = !SleepBubble->IsVisible();
        SleepSeconds += DeltaSeconds;
        const FVector TowardViewer = (Viewer - Head).GetSafeNormal();
        const FVector Cross = FVector::CrossProduct(FVector::UpVector, TowardViewer);
        const FVector Side = Cross.GetSafeNormal(0.04, SleepBubble->GetRightVector());
        const FVector BubblePosition = Head + Side * 9.0 + FVector(0.0, 0.0, 23.0 + 2.6 * FMath::Sin(SleepSeconds * 1.35))
            + TowardViewer * 3.0;
        const FVector Facing = (Viewer - BubblePosition).GetSafeNormal(UE_SMALL_NUMBER, GetForwardVector());
        SleepBubble->SetWorldLocationAndRotation(BubblePosition, FRotationMatrix::MakeFromXY(Facing, Side).ToQuat());
        if (bStarting)
        {
            SleepBubble->SetVisibility(true);
        }
        RedrawSeconds += DeltaSeconds;
        if (bStarting || RedrawSeconds > 0.085f)
        {
            RedrawSeconds = 0.0f;
            SleepBubble->RequestRenderUpdate();
        }
    }
    else if (SleepBubble->IsVisible())
    {
        SleepBubble->SetVisibility(false);
        SleepBubble->SetComponentTickEnabled(false);
        SleepSeconds = 0.0f;
    }

    if (SleepBreath && SleepBreath->GetSound())
    {
        const float Level = FMath::Clamp(Volume, 0.0f, 1.0f) * SleepVoiceGain;
        if (bValidSleep && Level > UE_KINDA_SMALL_NUMBER)
        {
            SleepBreath->SetWorldLocation(Head);
            if (!bSleepVoiceActive)
            {
                SleepBreath->Stop();
                SleepBreath->SetVolumeMultiplier(Level);
                SleepBreath->FadeIn(0.30f, 1.0f);
                SleepVolume = Level;
                bSleepVoiceActive = true;
            }
            else if (!FMath::IsNearlyEqual(Level, SleepVolume))
            {
                SleepBreath->SetVolumeMultiplier(Level);
                SleepVolume = Level;
            }
        }
        else if (bSleepVoiceActive)
        {
            if (Level <= UE_KINDA_SMALL_NUMBER)
            {
                SleepBreath->Stop();
            }
            else
            {
                SleepBreath->FadeOut(0.28f, 0.0f);
            }
            bSleepVoiceActive = false;
        }
    }
}

void UPillowStarsCompanionProps::Clear()
{
    StopInteractionAudio();
    TouchSoundCooldown = 0.0f;
    NextPageTurnSeconds = FirstPageTurnSeconds;
    TurnProgress = 0.0f;
    if (TurningPage) { TurningPage->SetVisibility(false); }
    if (SleepBreath)
    {
        SleepBreath->Stop();
    }
    if (SleepBubble)
    {
        SleepBubble->SetVisibility(false);
        SleepBubble->SetComponentTickEnabled(false);
    }
    if (Book)
    {
        Book->SetVisibility(false);
    }
    bSleepVoiceActive = false;
    SleepSeconds = 0.0f;
    RedrawSeconds = 0.0f;
}
