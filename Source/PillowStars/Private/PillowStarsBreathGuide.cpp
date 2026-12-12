#include "PillowStarsBreathGuide.h"

#include "Brushes/SlateDynamicImageBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/CompositeFont.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PillowStarsBreathGuide"

PillowStarsBreath::FCue PillowStarsBreath::Sample(double ElapsedSeconds)
{
    if (!(ElapsedSeconds >= 0.0 && ElapsedSeconds < DurationSeconds))
    {
        return {};
    }

    // Use session time, so a dropped frame or a hidden guide cannot shift the next breath.
    const double Phase = FMath::Fmod(ElapsedSeconds, CycleSeconds);
    const bool bInhale = Phase < InhaleSeconds;
    const double Expansion = bInhale ? FMath::SmoothStep(0.0, InhaleSeconds, Phase)
        : 1.0 - FMath::SmoothStep(InhaleSeconds, CycleSeconds, Phase);
    const double Opacity = FMath::SmoothStep(0.0, 0.8, ElapsedSeconds)
        * FMath::SmoothStep(0.0, 2.0, DurationSeconds - ElapsedSeconds);
    return {bInhale, static_cast<float>(Expansion), static_cast<float>(Opacity), static_cast<float>(Phase / CycleSeconds)};
}

namespace
{
constexpr float RingRadius = 0.74f;
constexpr int32 LampSize = 320;

// Bake the amber edge, halo and feathered contrast behind the text just once.
TSharedPtr<FSlateDynamicImageBrush> MakeLampBrush()
{
    constexpr int32 Size = 256;
    TArray<uint8> Pixels;
    Pixels.SetNumUninitialized(Size * Size * 4);
    uint8* Out = Pixels.GetData();
    for (int32 Y = 0; Y < Size; ++Y)
    {
        const float V = (Y + 0.5f) * (2.0f / Size) - 1.0f;
        for (int32 X = 0; X < Size; ++X)
        {
            const float U = (X + 0.5f) * (2.0f / Size) - 1.0f;
            const float R = FMath::Sqrt(U * U + V * V);
            const float Distance = R - RingRadius;
            const float Line = FMath::Exp(-FMath::Square(Distance / 0.014f));
            const float Haze = FMath::Exp(-FMath::Square(Distance / 0.124f));
            const float Core = 1.0f - FMath::SmoothStep(0.27f, 0.70f, R);
            const float Light = FMath::Clamp(0.65f - 0.39f * V + 0.14f * U, 0.0f, 1.0f);
            const FVector3f Amber(243.0f, 153.0f + Light * 34.0f, 76.0f + Light * 32.0f);
            const FVector3f Edge = FMath::Lerp(Amber, FVector3f(255, 238, 187), Line);
            const FVector3f Tint = FMath::Lerp(Edge, FVector3f(28, 25, 34), Core);
            const float Alpha = Core * 172.0f + (Line * 159.0f + Haze * 70.0f) * (0.54f + 0.46f * Light);
            *Out++ = FMath::RoundToInt(Tint.Z);
            *Out++ = FMath::RoundToInt(Tint.Y);
            *Out++ = FMath::RoundToInt(Tint.X);
            *Out++ = FMath::RoundToInt(Alpha);
        }
    }
    const FName Name(*FString::Printf(TEXT("BreathLamp_%s"), *FGuid::NewGuid().ToString()));
    return FSlateDynamicImageBrush::CreateWithImageData(Name, FVector2D(Size, Size), Pixels);
}

class SPillowBreathLamp final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SPillowBreathLamp) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Lamp = MakeLampBrush();
        const TSharedRef<const FCompositeFont> Font = MakeShared<FStandaloneCompositeFont>(TEXT("Pillow Sans"),
            FPaths::ProjectContentDir() / TEXT("Fonts/PillowSans.otf"), EFontHinting::AutoLight, EFontLoadingPolicy::LazyLoad);
        ChildSlot.HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SAssignNew(Word, STextBlock)
            .Font(FSlateFontInfo(Font, 26.0f))
            .ColorAndOpacity(FLinearColor(FColor::FromHex(TEXT("FFE5BC"))))
            .ShadowOffset(FVector2D(0, 1))
            .ShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.52f))
        ];
    }

    void Present(const PillowStarsBreath::FCue& Next)
    {
        if (Cue.bInhale != Next.bInhale || Word->GetText().IsEmpty())
        {
            Word->SetText(Next.bInhale ? LOCTEXT("Inhale", "吸气") : LOCTEXT("Exhale", "呼气"));
        }
        Cue = Next;
        SetRenderOpacity(Cue.Opacity);
        Invalidate(EInvalidateWidgetReason::Paint);
    }

    int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Bounds,
        FSlateWindowElementList& Draw, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override
    {
        const FVector2D Center = FVector2D(Geometry.GetLocalSize()) * 0.5;
        const double HalfSize = FMath::Min(Center.X, Center.Y) * FMath::Lerp(0.68, 1.0, static_cast<double>(Cue.Expansion));
        const double Radius = HalfSize * RingRadius;
        const auto PaintAt = [&](const FVector2D& Point, double HalfWidth, const FSlateBrush& Brush, int32 Z)
        {
            const FVector2D Extent(HalfWidth, HalfWidth);
            FSlateDrawElement::MakeBox(Draw, Z, Geometry.ToPaintGeometry(Extent * 2.0, FSlateLayoutTransform(Point - Extent)),
                &Brush, ESlateDrawEffect::NoPixelSnapping, Brush.GetTint(Style) * Style.GetColorAndOpacityTint());
        };
        if (Lamp)
        {
            PaintAt(Center, HalfSize, *Lamp, Layer);
        }
        else
        {
            static const FSlateRoundedBoxBrush Ring(FLinearColor(0.02f, 0.02f, 0.03f, 0.6f),
                FLinearColor(FColor::FromHex(TEXT("EDC686"))), 2.0f);
            PaintAt(Center, Radius, Ring, Layer);
        }

        // One orbit per cycle keeps the phase legible even at the turnarounds.
        const double Angle = UE_DOUBLE_TWO_PI * Cue.CycleFraction;
        const FVector2D Point = Center + FVector2D(FMath::Sin(Angle), -FMath::Cos(Angle)) * Radius;
        static const FSlateRoundedBoxBrush Glow(FLinearColor(1.0f, 0.51f, 0.18f, 0.15f));
        static const FSlateRoundedBoxBrush Spark(FLinearColor(FColor::FromHex(TEXT("FFF0CF"))));
        PaintAt(Point, 11.0, Glow, Layer + 1);
        PaintAt(Point, 4.5, Spark, Layer + 2);
        return SCompoundWidget::OnPaint(Args, Geometry, Bounds, Draw, Layer + 2, Style, bParentEnabled);
    }

private:
    TSharedPtr<FSlateDynamicImageBrush> Lamp;
    TSharedPtr<STextBlock> Word;
    PillowStarsBreath::FCue Cue;
};
}

UPillowStarsBreathGuide::UPillowStarsBreathGuide(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    SetWidgetSpace(EWidgetSpace::World);
    SetBlendMode(EWidgetBlendMode::Transparent);
    SetBackgroundColor(FLinearColor::Transparent);
    SetDrawSize(FVector2D(LampSize, LampSize));
    SetRelativeScale3D(FVector(0.10));
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetManuallyRedraw(true);
    SetVisibility(false);
}

void UPillowStarsBreathGuide::Build()
{
    SetSlateWidget(SNew(SPillowBreathLamp).Visibility(EVisibility::HitTestInvisible));
    SetComponentTickEnabled(false);
    PresentedFrame = INDEX_NONE;
}

void UPillowStarsBreathGuide::ShowCue(double ElapsedSeconds, bool bShow)
{
    if (!bShow || !(ElapsedSeconds >= 0.0 && ElapsedSeconds < PillowStarsBreath::DurationSeconds))
    {
        if (PresentedFrame != INDEX_NONE)
        {
            SetVisibility(false);
            SetComponentTickEnabled(false);
            PresentedFrame = INDEX_NONE;
        }
        return;
    }

    const int32 Frame = FMath::FloorToInt(ElapsedSeconds * 30.0);
    if (Frame == PresentedFrame || !GetSlateWidget())
    {
        return;
    }
    StaticCastSharedPtr<SPillowBreathLamp>(GetSlateWidget())->Present(PillowStarsBreath::Sample(ElapsedSeconds));
    if (PresentedFrame == INDEX_NONE)
    {
        SetVisibility(true);
        SetComponentTickEnabled(true);
    }
    PresentedFrame = Frame;
    RequestRenderUpdate();
}

#undef LOCTEXT_NAMESPACE
