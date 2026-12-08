#include "PillowStarsEntranceDoor.h"

#include "PillowStarsDoorway.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "StaticMeshAttributes.h"

namespace
{
enum EDoorPart : uint8
{
    Back, LeftReturn, RightReturn, Ceiling, Sill, LeftTrim, RightTrim, Header,
    Leaf, UpperPanel, LowerPanel, Plate, Knob, InsideKnob,
};

constexpr int32 ArcSegments = 24;

UStaticMesh* MakeArchedSlab(UObject* Outer, UMaterialInterface* Material, double Width, double Height)
{
    FMeshDescription Description;
    FStaticMeshAttributes Attributes(Description);
    Attributes.Register();
    Attributes.GetVertexInstanceUVs().SetNumChannels(1);
    const FPolygonGroupID Polygon = Description.CreatePolygonGroup();
    Attributes.GetPolygonGroupMaterialSlotNames()[Polygon] = TEXT("DoorFinish");
    const double Half = Width * 0.5;
    const double Spring = Height - Half;
    TArray<FVector2D> Outline{{-Half, 0.0}, {Half, 0.0}};
    for (int32 Segment = 0; Segment <= ArcSegments; ++Segment)
    {
        const double Angle = PI * Segment / ArcSegments;
        Outline.Emplace(Half * FMath::Cos(Angle), Spring + Half * FMath::Sin(Angle));
    }

    TArray<FVertexInstanceID> Front;
    TArray<FVertexInstanceID> Back;
    for (const FVector2D& Point : Outline)
    {
        for (double Depth : {1.0, -1.0})
        {
            const FVertexID Vertex = Description.CreateVertex();
            Attributes.GetVertexPositions()[Vertex] = FVector3f(Depth, Point.X, Point.Y);
            const FVertexInstanceID Corner = Description.CreateVertexInstance(Vertex);
            Attributes.GetVertexInstanceNormals()[Corner] = FVector3f(Depth, 0, 0);
            Attributes.GetVertexInstanceTangents()[Corner] = FVector3f(0, 1, 0);
            Attributes.GetVertexInstanceBinormalSigns()[Corner] = 1.0f;
            (Depth > 0.0 ? Front : Back).Add(Corner);
        }
    }
    for (int32 Index = 2; Index < Outline.Num(); ++Index)
    {
        const FVertexInstanceID A[]{Front[0], Front[Index - 1], Front[Index]};
        const FVertexInstanceID B[]{Back[0], Back[Index], Back[Index - 1]};
        Description.CreateTriangle(Polygon, A);
        Description.CreateTriangle(Polygon, B);
    }
    for (int32 Index = 0; Index < Outline.Num(); ++Index)
    {
        const int32 Next = (Index + 1) % Outline.Num();
        const FVertexInstanceID A[]{Front[Index], Back[Index], Back[Next]};
        const FVertexInstanceID B[]{Front[Index], Back[Next], Front[Next]};
        Description.CreateTriangle(Polygon, A);
        Description.CreateTriangle(Polygon, B);
    }
    UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer);
    FStaticMaterial& Slot = Mesh->GetStaticMaterials().Emplace_GetRef(Material, TEXT("DoorFinish"));
    Slot.UVChannelData = FMeshUVChannelInfo(0.0f);
    UStaticMesh::FBuildMeshDescriptionsParams Options;
    Options.bFastBuild = true;
    Options.bCommitMeshDescription = false;
    Options.bMarkPackageDirty = false;
    return Mesh->BuildFromMeshDescriptions({&Description}, Options) ? Mesh : nullptr;
}
}

void UPillowStarsEntranceDoor::Build(UStaticMesh* Cube, UStaticMesh* Sphere, UMaterialInterface* Tint)
{
    if (!Cube || !Sphere || !Tint)
    {
        return;
    }
    BoxMesh = Cube;
    Hinge = NewObject<USceneComponent>(GetOwner());
    Hinge->SetupAttachment(this);
    Hinge->RegisterComponent();

    const auto Add = [this, Tint](USceneComponent* Parent, UStaticMesh* Mesh, const TCHAR* Hex)
    {
        UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(GetOwner());
        Part->SetupAttachment(Parent);
        Part->SetStaticMesh(Mesh);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCastShadow(false);
        UMaterialInstanceDynamic* Color = UMaterialInstanceDynamic::Create(Tint, Part);
        Color->SetVectorParameterValue(TEXT("Tint"), FLinearColor(FColor::FromHex(Hex)));
        Part->SetMaterial(0, Color);
        Part->RegisterComponent();
        return Part;
    };
    Parts.Add(Add(this, Cube, TEXT("211F22")));
    Parts.Add(Add(this, Cube, TEXT("362B23")));
    Parts.Add(Add(this, Cube, TEXT("3A3027")));
    Parts.Add(Add(this, Cube, TEXT("33271F")));
    Parts.Add(Add(this, Cube, TEXT("34291E")));
    Parts.Add(Add(this, Cube, TEXT("322417")));
    Parts.Add(Add(this, Cube, TEXT("322417")));
    Parts.Add(Add(this, Cube, TEXT("322417")));
    Parts.Add(Add(Hinge, Cube, TEXT("39291B")));
    Parts.Add(Add(Hinge, Cube, TEXT("342517")));
    Parts.Add(Add(Hinge, Cube, TEXT("322316")));
    Parts.Add(Add(Hinge, Cube, TEXT("665540")));
    Handle = Add(Hinge, Sphere, TEXT("8B7251"));
    Parts.Add(Handle);
    Parts.Add(Add(Hinge, Sphere, TEXT("8B7251")));
    for (int32 Index = 0; Index < ArcSegments; ++Index)
    {
        ArchTrim.Add(Add(this, Cube, TEXT("322417")));
    }
    Hide();
}

bool UPillowStarsEntranceDoor::ShowAt(const FPillowStarsDoorway& Door, double UnitsPerCentimeter)
{
    if (!Hinge || !Door.IsValid() || UnitsPerCentimeter <= UE_SMALL_NUMBER)
    {
        return false;
    }

    const double Width = Door.Width / UnitsPerCentimeter;
    const double Height = Door.Height / UnitsPerCentimeter;
    const double Half = Width * 0.5;
    constexpr double Recess = 75.0;
    const double KnobHeight = FMath::Clamp(Height * 0.54, 92.0, 110.0);
    const double KnobY = Width - 10.0;
    const FVector2D Size(Width - 2.0, Height - 2.0);
    if (Door.bArched && (!ArchedSlab || !ArcSize.Equals(Size)))
    {
        ArchedSlab = MakeArchedSlab(this, Parts[Leaf]->GetMaterial(0), Size.X, Size.Y);
        ArcSize = Size;
    }
    const bool bArched = Door.bArched && ArchedSlab != nullptr;
    const double Spring = bArched ? Height - Half : Height;
    SetWorldTransform(FTransform(Door.Inward.Rotation(), Door.Threshold, FVector(UnitsPerCentimeter)));
    Hinge->SetRelativeLocation(FVector(PillowStarsDoorway::HingeDepthCm, -Half + PillowStarsDoorway::HingeInsetCm, 0.0));
    ClosingPalm = FVector(-2.4, Width - 3.5, FMath::Clamp(Height * 0.54, 105.0, 113.0));

    const auto Place = [this](EDoorPart Which, const FVector& Center, const FVector& Size)
    {
        Parts[Which]->SetRelativeLocation(Center);
        Parts[Which]->SetRelativeScale3D(Size / 100.0);
    };
    // A small virtual vestibule masks the real leaf through the opening while the model leaf swings.
    Place(Back, {-Recess, 0.0, Height * 0.5}, {2.0, Width, Height});
    Place(LeftReturn, {-Recess * 0.5, -Half - 1.0, Spring * 0.5}, {Recess, 2.0, Spring});
    Place(RightReturn, {-Recess * 0.5, Half + 1.0, Spring * 0.5}, {Recess, 2.0, Spring});
    Place(Ceiling, {-Recess * 0.5, 0.0, Height + 1.0}, {Recess, Width, 2.0});
    Place(Sill, {-Recess * 0.5, 0.0, -1.0}, {Recess, Width, 2.0});
    Place(LeftTrim, {1.5, -Half, Spring * 0.5}, {6.0, 5.0, Spring});
    Place(RightTrim, {1.5, Half, Spring * 0.5}, {6.0, 5.0, Spring});
    Place(Header, {1.5, 0.0, Height}, {6.0, Width + 5.0, 5.0});
    Place(Leaf, {0.0, Half - 1.0, Height * 0.5}, {3.4, Width - 2.0, Height - 2.0});
    Place(UpperPanel, {1.75, Half - 1.0, Height * 0.63}, {0.8, Width * 0.72, Height * 0.30});
    Place(LowerPanel, {1.75, Half - 1.0, Height * 0.23}, {0.8, Width * 0.72, Height * 0.37});
    Place(Plate, {1.9, KnobY, KnobHeight}, {1.4, 5.0, 10.0});
    Place(Knob, {-4.2, KnobY, KnobHeight}, {5.5, 4.8, 4.8});
    Place(InsideKnob, {4.2, KnobY, KnobHeight}, {5.5, 4.8, 4.8});
    Parts[Leaf]->SetStaticMesh(bArched ? ArchedSlab.Get() : BoxMesh.Get());
    Parts[Back]->SetStaticMesh(bArched ? ArchedSlab.Get() : BoxMesh.Get());
    if (bArched)
    {
        Parts[Leaf]->SetRelativeLocation(FVector(0.0, Half - 1.0, 1.0));
        Parts[Leaf]->SetRelativeScale3D(FVector(1.7, 1.0, 1.0));
        Parts[Back]->SetRelativeLocation(FVector(-Recess, 0.0, 0.0));
        Parts[Back]->SetRelativeScale3D(FVector(1.0, Width / Size.X, Height / Size.Y));
        const double Radius = Half + 1.0;
        const double SegmentLength = 2.0 * Radius * FMath::Sin(PI / (2.0 * ArcSegments));
        for (int32 Index = 0; Index < ArchTrim.Num(); ++Index)
        {
            const double Angle = PI * (Index + 0.5) / ArcSegments;
            const FVector Radial(0.0, FMath::Cos(Angle), FMath::Sin(Angle));
            const FVector Tangent(0.0, -FMath::Sin(Angle), FMath::Cos(Angle));
            ArchTrim[Index]->SetRelativeLocation(FVector((3.5 - Recess) * 0.5, 0.0, Spring) + Radial * Radius);
            ArchTrim[Index]->SetRelativeRotation(FRotationMatrix::MakeFromXY(FVector::ForwardVector, Tangent).Rotator());
            ArchTrim[Index]->SetRelativeScale3D(FVector(Recess + 3.5, SegmentLength + 0.7, 4.0) / 100.0);
        }
    }
    SetOpen(0.0);
    SetHiddenInGame(false, true);
    SetVisibility(true, true);
    Parts[Header]->SetVisibility(!bArched);
    Parts[Ceiling]->SetVisibility(!bArched);
    for (UStaticMeshComponent* Segment : ArchTrim)
    {
        Segment->SetVisibility(bArched);
    }
    return true;
}

void UPillowStarsEntranceDoor::SetOpen(double Fraction)
{
    if (Hinge)
    {
        Hinge->SetRelativeRotation(FRotator(0.0, -PillowStarsDoorway::HingeSwingDegrees * FMath::Clamp(Fraction, 0.0, 1.0), 0.0));
    }
}

double UPillowStarsEntranceDoor::GetOpen() const
{
    return Hinge ? -Hinge->GetRelativeRotation().Yaw / PillowStarsDoorway::HingeSwingDegrees : 0.0;
}

FVector UPillowStarsEntranceDoor::GetHandleLocation() const
{
    return Handle ? Handle->GetComponentLocation() : GetComponentLocation();
}

FVector UPillowStarsEntranceDoor::GetClosingPalm() const
{
    return Hinge ? Hinge->GetComponentTransform().TransformPosition(ClosingPalm) : GetComponentLocation();
}

void UPillowStarsEntranceDoor::Hide()
{
    SetVisibility(false, true);
}
