#include "PillowStarsPanel.h"

#include "PillowStarsGameMode.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/SlateFontInfo.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PillowStarsPanel"

namespace
{
const FLinearColor Ink(FColor::FromHex(TEXT("F3F7FF")));
const FLinearColor SecondaryInk(FColor::FromHex(TEXT("BDC7D8")));
const FLinearColor Accent(FColor::FromHex(TEXT("CDDEFA")));
const FLinearColor OnPrimary(FColor::FromHex(TEXT("162235")));
const FSlateRoundedBoxBrush WindowGlass(FLinearColor(FColor(38, 49, 68, 215)), PillowPanelLayout::Window.Radius,
    FLinearColor(FColor(185, 208, 237, 150)), 1.65f);
const FSlateRoundedBoxBrush GlassRim(FLinearColor::Transparent, PillowPanelLayout::Window.Radius,
    FLinearColor(FColor(147, 178, 214, 36)), 6.0f);
const FSlateRoundedBoxBrush Dock(FLinearColor(FColor(32, 43, 61, 227)), PillowPanelLayout::Navigation.Radius,
    FLinearColor(FColor(145, 174, 212, 119)), 1.35f);
const FSlateRoundedBoxBrush Divider(FLinearColor(FColor(150, 175, 209, 55)), 1.0f);
const FSlateRoundedBoxBrush ControlSurface(FLinearColor(FColor(46, 58, 80, 162)), 23.0f,
    FLinearColor(FColor(129, 156, 192, 49)), 1.1f);
const FSlateRoundedBoxBrush Hover(FLinearColor(FColor(65, 85, 116, 218)), 23.0f,
    FLinearColor(FColor(181, 204, 239, 157)), 1.5f);
const FSlateRoundedBoxBrush Down(FLinearColor(FColor(59, 77, 104, 233)), 20.0f);
const FSlateRoundedBoxBrush Choice(FLinearColor(FColor(76, 103, 143, 229)), 20.0f,
    FLinearColor(FColor(190, 222, 255, 207)), 1.65f);
const FSlateRoundedBoxBrush ChoiceHover(FLinearColor(FColor(87, 117, 159, 237)), 20.0f,
    FLinearColor(FColor(217, 235, 255, 231)), 1.65f);
const FSlateRoundedBoxBrush ActiveTab(FLinearColor(FColor(79, 99, 130, 233)), 25.0f,
    FLinearColor(FColor(175, 201, 232, 163)), 1.35f);
const FSlateRoundedBoxBrush Primary(Accent, 21.0f);
const FSlateRoundedBoxBrush PrimaryHover(FLinearColor(FColor::FromHex(TEXT("E5EEFF"))), 21.0f);
const FSlateRoundedBoxBrush PrimaryDown(FLinearColor(FColor::FromHex(TEXT("AEBFDD"))), 21.0f);
const FSlateRoundedBoxBrush Track(FLinearColor(0.60f, 0.70f, 0.88f, 0.22f), 4.0f);
const FSlateRoundedBoxBrush SliderFill(Accent, 4.0f);
const FSlateRoundedBoxBrush SliderThumb(Ink, 10.0f);
const FSlateRoundedBoxBrush ActiveThumb(FLinearColor::White, 10.0f, Accent, 2.0f);
const FSlateNoResource Empty;

struct FGlassPalette
{
    FVector3f Interior;
    FVector3f Light;
    float BevelWidth;
};

const FGlassPalette WindowPalette{{24, 32, 49}, {178, 207, 240}, 18.0f};
const FGlassPalette DockPalette{{28, 38, 56}, {183, 213, 247}, 9.0f};
const FGlassPalette SelectionPalette{{49, 72, 100}, {151, 217, 255}, 14.0f};
const FPillowPanelSurface SelectionSurface{FVector2D::ZeroVector, FVector2D(247, 94), 23.0};

TSharedPtr<FSlateDynamicImageBrush> MakeGlassBrush(const FPillowPanelSurface& Surface, const FGlassPalette& Palette)
{
    const FVector2f Half = FVector2f(Surface.Size) * 0.5f;
    const float Radius = static_cast<float>(Surface.Radius);
    const int32 Width = FMath::CeilToInt(Half.X);
    const int32 Height = FMath::CeilToInt(Half.Y);
    TArray<uint8> Pixels;
    Pixels.SetNumUninitialized(Width * Height * 4);
    uint8* Pixel = Pixels.GetData();

    // Bake the edge lighting once at half resolution. The window follows the tracker
    // using a single Slate image, and open glass never needs scene-color sampling.
    for (int32 Y = 0; Y < Height; ++Y)
    {
        const float SurfaceY = (Y + 0.5f) * 2.0f;
        const float VerticalLight = 1.0f - SurfaceY / Surface.Size.Y;
        for (int32 X = 0; X < Width; ++X)
        {
            const FVector2f Position((X + 0.5f) * 2.0f, SurfaceY);
            const FVector2f Arc(FMath::Abs(Position.X - Half.X) - Half.X + Radius,
                FMath::Abs(Position.Y - Half.Y) - Half.Y + Radius);
            const float Distance = FVector2f(FMath::Max(Arc.X, 0.0f), FMath::Max(Arc.Y, 0.0f)).Size()
                + FMath::Min(FMath::Max(Arc.X, Arc.Y), 0.0f) - Radius;
            const float Coverage = FMath::Clamp(0.5f - Distance * 0.5f, 0.0f, 1.0f);
            const float Edge = FMath::Max(0.0f, -Distance);
            const float CornerLight = 0.40f + 0.60f * FMath::Square(FMath::Abs(Position.X - Half.X) / Half.X);
            const float Rim = FMath::Exp(-FMath::Square(Edge - 1.0f) / 5.0f) * (0.43f + VerticalLight * 0.21f);
            const float Bevel = FMath::Exp(-Edge / Palette.BevelWidth) * (0.12f + VerticalLight * 0.13f) * CornerLight;
            const float Reflection = FMath::Min(0.12f, VerticalLight * 0.038f + Bevel * 0.2f);
            const FVector3f RGB = FMath::Lerp(Palette.Interior, Palette.Light, FMath::Min(0.91f, Reflection + Bevel + Rim));
            Pixel[0] = FMath::RoundToInt(RGB.Z);
            Pixel[1] = FMath::RoundToInt(RGB.Y);
            Pixel[2] = FMath::RoundToInt(RGB.X);
            Pixel[3] = FMath::RoundToInt((215.0f + FMath::Min(33.0f, 53.0f * (Rim + Bevel))) * Coverage);
            Pixel += 4;
        }
    }
    const FName Resource(*FString::Printf(TEXT("PillowStarsGlass_%s"), *FGuid::NewGuid().ToString()));
    return FSlateDynamicImageBrush::CreateWithImageData(Resource, FVector2D(Width, Height), Pixels);
}

class SPillowWindowGlass final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SPillowWindowGlass) : _Navigation(false) {}
        SLATE_ARGUMENT(bool, Navigation)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        bNavigation = Args._Navigation;
        Glass = MakeGlassBrush(GetSurface(), bNavigation ? DockPalette : WindowPalette);
    }

    FVector2D ComputeDesiredSize(float) const override { return GetSurface().Size; }

    int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Draw,
        int32 Layer, const FWidgetStyle& Style, bool) const override
    {
        const FPaintGeometry Paint = Geometry.ToPaintGeometry();
        if (Glass)
        {
            FSlateDrawElement::MakeBox(Draw, Layer, Paint, Glass.Get());
            return Layer;
        }
        if (bNavigation)
        {
            FSlateDrawElement::MakeBox(Draw, Layer, Paint, &Dock, ESlateDrawEffect::None, Dock.GetTint(Style));
            return Layer;
        }
        FSlateDrawElement::MakeBox(Draw, Layer, Paint, &WindowGlass, ESlateDrawEffect::None, WindowGlass.GetTint(Style));
        FSlateDrawElement::MakeBox(Draw, Layer + 1, Paint, &GlassRim, ESlateDrawEffect::None, GlassRim.GetTint(Style));
        return Layer + 1;
    }

private:
    const FPillowPanelSurface& GetSurface() const
    {
        return bNavigation ? PillowPanelLayout::Navigation : PillowPanelLayout::Window;
    }

    bool bNavigation = false;
    TSharedPtr<FSlateDynamicImageBrush> Glass;
};

enum class EMenuGlyph : uint8
{
    None, Star, Moon, Moonrise, Cloud, Constellation, Meteor, Landscape, Wave, Heart, Timer, Close, Grip,
};

EMenuGlyph GetGlyph(EPillowControl Control)
{
    switch (Control)
    {
    case EPillowControl::PageScene: return EMenuGlyph::Landscape;
    case EPillowControl::Stars: return EMenuGlyph::Star;
    case EPillowControl::PageAudio: return EMenuGlyph::Wave;
    case EPillowControl::PageCompanion: return EMenuGlyph::Heart;
    case EPillowControl::NightScene:
    case EPillowControl::Goodnight: return EMenuGlyph::Moon;
    case EPillowControl::MoonScene: return EMenuGlyph::Moonrise;
    case EPillowControl::RainScene: return EMenuGlyph::Cloud;
    case EPillowControl::Constellations: return EMenuGlyph::Constellation;
    case EPillowControl::Meteors: return EMenuGlyph::Meteor;
    case EPillowControl::Timer: return EMenuGlyph::Timer;
    case EPillowControl::Close: return EMenuGlyph::Close;
    case EPillowControl::Move: return EMenuGlyph::Grip;
    default: return EMenuGlyph::None;
    }
}

class SPillowMenuGlyph final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SPillowMenuGlyph) : _Glyph(EMenuGlyph::None), _Tint(FSlateColor::UseForeground()), _Size(25.0f) {}
        SLATE_ARGUMENT(EMenuGlyph, Glyph)
        SLATE_ATTRIBUTE(FSlateColor, Tint)
        SLATE_ARGUMENT(float, Size)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Glyph = Args._Glyph;
        Tint = Args._Tint;
        Size = Args._Size;
    }

    FVector2D ComputeDesiredSize(float) const override { return FVector2D(Size, Size); }

    int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Draw,
        int32 Layer, const FWidgetStyle& Style, bool) const override
    {
        const FLinearColor Color = Tint.Get().GetColor(Style);
        const float Scale = Size / 25.0f;
        const FVector2f Offset(Geometry.GetLocalSize() * 0.5 - FVector2D(12.0, 12.0) * Scale);
        const auto Line = [&](TArray<FVector2f> Points)
        {
            for (FVector2f& Point : Points)
            {
                Point = Point * Scale + Offset;
            }
            FSlateDrawElement::MakeLines(Draw, Layer, Geometry.ToPaintGeometry(), MoveTemp(Points),
                ESlateDrawEffect::None, Color, true, 1.8f * Scale);
        };
        const auto Circle = [&](FVector2f Center, float Radius)
        {
            TArray<FVector2f> Points;
            Points.Reserve(21);
            for (int32 Index = 0; Index <= 20; ++Index)
            {
                const float Angle = UE_TWO_PI * Index / 20.0f;
                Points.Add(Center + Radius * FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)));
            }
            Line(MoveTemp(Points));
        };

        switch (Glyph)
        {
        case EMenuGlyph::Star:
            Line({{12, 2}, {14.7, 9.3}, {22, 12}, {14.7, 14.7}, {12, 22},
                  {9.3, 14.7}, {2, 12}, {9.3, 9.3}, {12, 2}});
            break;
        case EMenuGlyph::Moon:
            Line({{12, 3}, {8, 4}, {5, 7}, {3.5, 11}, {4, 15}, {6.5, 18.5}, {10.5, 20.5}, {15, 20.3},
                  {18.8, 18}, {21, 14.5}, {17.1, 15.2}, {13.2, 13.7}, {10.7, 10.4}, {10.4, 6.6}, {12, 3}});
            break;
        case EMenuGlyph::Moonrise:
            Circle({11, 11}, 7.4f);
            Line({{12, 21}, {10, 19}, {10.5, 16.5}, {13, 16}, {15.5, 13}, {19, 13}, {22, 16}, {22, 19.5}, {20.5, 21}, {12, 21}});
            break;
        case EMenuGlyph::Cloud:
            Line({{5, 14}, {2.5, 12}, {3.3, 8.9}, {6.7, 7.6}, {8.3, 4.7}, {12, 3.8},
                  {15.7, 5.5}, {17.3, 8.4}, {20, 8.5}, {22, 11}, {20.5, 14}, {5, 14}});
            Line({{8, 17.5}, {6.5, 21}});
            Line({{14, 17.5}, {12.5, 21}});
            Line({{20, 17.5}, {18.5, 21}});
            break;
        case EMenuGlyph::Constellation:
            Line({{4, 17}, {9, 6}, {15, 12}, {21, 5}});
            Circle({4, 17}, 1.4f);
            Circle({9, 6}, 1.4f);
            Circle({15, 12}, 1.4f);
            Circle({21, 5}, 1.4f);
            break;
        case EMenuGlyph::Meteor:
            Line({{4, 14}, {16, 2}});
            Line({{8, 18}, {20, 6}});
            Line({{14, 19}, {22, 11}});
            Circle({5.5, 20.5}, 1.4f);
            break;
        case EMenuGlyph::Landscape:
            Line({{2, 19}, {10, 7}, {14, 13}, {17, 10}, {22, 19}, {2, 19}});
            break;
        case EMenuGlyph::Wave:
            Line({{3, 11}, {3, 13}});
            Line({{7.5, 8}, {7.5, 16}});
            Line({{12, 4}, {12, 20}});
            Line({{16.5, 7}, {16.5, 17}});
            Line({{21, 10.5}, {21, 13.5}});
            break;
        case EMenuGlyph::Heart:
            Line({{12, 21}, {4, 13.5}, {2.5, 10}, {3.8, 6.4}, {7.3, 4.8}, {10.4, 5.8}, {12, 8},
                  {13.6, 5.8}, {16.7, 4.8}, {20.2, 6.4}, {21.5, 10}, {20, 13.5}, {12, 21}});
            break;
        case EMenuGlyph::Timer:
            Circle({12, 12}, 8.8f);
            Line({{12, 6.5}, {12, 12}, {15.7, 14}});
            break;
        case EMenuGlyph::Close:
            Line({{7, 7}, {17, 17}});
            Line({{17, 7}, {7, 17}});
            break;
        case EMenuGlyph::Grip:
            for (float Y : {6.0f, 12.0f, 18.0f})
            {
                Line({{9, Y}, {9.5, Y}});
                Line({{14.5, Y}, {15, Y}});
            }
            break;
        default:
            break;
        }
        return Layer;
    }

private:
    EMenuGlyph Glyph = EMenuGlyph::None;
    TAttribute<FSlateColor> Tint;
    float Size = 25.0f;
};

bool IsTab(EPillowControl Control)
{
    return Control == EPillowControl::PageScene || Control == EPillowControl::PageAudio
        || Control == EPillowControl::PageCompanion;
}

bool UsesPrimaryStyle(const APillowStarsPawn& Pawn, EPillowControl Control)
{
    return Control == EPillowControl::Companion && !Pawn.IsCompanionOn() && !Pawn.IsPlacingCompanion();
}
}

FSlateFontInfo SPillowStarsPanel::Font(int32 Size) const
{
    return FSlateFontInfo(PanelFont, static_cast<float>(Size));
}

FText SPillowStarsPanel::GetControlLabel(EPillowControl Control) const
{
    switch (Control)
    {
    case EPillowControl::Move: return LOCTEXT("Move", "按住移动");
    case EPillowControl::PageScene: return LOCTEXT("PageScene", "场景");
    case EPillowControl::PageAudio: return LOCTEXT("PageAudio", "声音");
    case EPillowControl::PageCompanion: return LOCTEXT("PageCompanion", "陪伴");
    case EPillowControl::AvatarVictoria: return LOCTEXT("AvatarVictoria", "维多利亚");
    case EPillowControl::AvatarEku: return LOCTEXT("AvatarEku", "Eku");
    case EPillowControl::AvatarLime: return LOCTEXT("AvatarLime", "Lime");
    case EPillowControl::AvatarChiffon: return LOCTEXT("AvatarChiffon", "Chiffon");
    case EPillowControl::AvatarChocolat: return LOCTEXT("AvatarChocolat", "Chocolat");
    case EPillowControl::NightScene: return LOCTEXT("NightScene", "夜间");
    case EPillowControl::Stars: return LOCTEXT("Stars", "星空");
    case EPillowControl::RainScene: return LOCTEXT("RainScene", "雨夜");
    case EPillowControl::MoonScene: return LOCTEXT("MoonScene", "月夜");
    case EPillowControl::Constellations: return LOCTEXT("Constellations", "星座");
    case EPillowControl::Meteors: return LOCTEXT("Meteors", "流星");
    case EPillowControl::Rain: return LOCTEXT("Rain", "细雨");
    case EPillowControl::Noise: return LOCTEXT("Noise", "白噪音");
    case EPillowControl::Companion:
        if (const APillowStarsPawn* Pawn = Session.Get())
        {
            if (Pawn->IsPlacingCompanion() && !Pawn->IsPlacingLyingPose())
            {
                return LOCTEXT("SelectingBedside", "选位中");
            }
            if (Pawn->IsCompanionOn())
            {
                return LOCTEXT("DismissCompanion", "收回");
            }
        }
        return LOCTEXT("SummonCompanion", "召唤");
    case EPillowControl::BedsidePlacement: return Session.IsValid() && Session->IsPlacingCompanion()
        ? LOCTEXT("CancelBedside", "取消") : LOCTEXT("PlaceBedside", "选床沿");
    case EPillowControl::BedsideLower: return LOCTEXT("LowerBedside", "降低");
    case EPillowControl::BedsideHigher: return LOCTEXT("RaiseBedside", "升高");
    case EPillowControl::MeasureBed: return Session.IsValid() && Session->IsMeasuringBed()
        ? LOCTEXT("CancelBedMeasurement", "取消") : LOCTEXT("MeasureBed", "标床面");
    case EPillowControl::SceneScan: return Session.IsValid() ? Session->GetSceneScanLabel() : FText::GetEmpty();
    case EPillowControl::CompanionPose:
        if (Session.IsValid() && Session->IsBedTooSmallForLying())
        {
            return LOCTEXT("BedTooSmall", "床太小");
        }
        if (Session.IsValid() && Session->IsPlacingLyingPose())
        {
            return LOCTEXT("CancelLyingPlacement", "取消");
        }
        return Session.IsValid() && Session->IsCompanionLying()
            ? LOCTEXT("SitUp", "坐起") : LOCTEXT("LieDown", "躺下");
    case EPillowControl::CompanionSupine: return LOCTEXT("SupineRest", "仰躺");
    case EPillowControl::CompanionSide: return LOCTEXT("SideRest", "侧躺");
    case EPillowControl::CompanionProne: return LOCTEXT("ProneRest", "趴睡");
    case EPillowControl::Ocean: return LOCTEXT("Ocean", "海浪");
    case EPillowControl::Brook: return LOCTEXT("Brook", "溪水");
    case EPillowControl::Crickets: return LOCTEXT("Crickets", "夜虫");
    case EPillowControl::ForestWind: return LOCTEXT("ForestWind", "林风");
    case EPillowControl::Campfire: return LOCTEXT("Campfire", "篝火");
    case EPillowControl::Timer: return Session.IsValid() ? Session->GetTimerLabel() : FText::GetEmpty();
    case EPillowControl::Goodnight: return LOCTEXT("Goodnight", "晚安");
    case EPillowControl::Close: return LOCTEXT("Close", "收起");
    default: return FText::GetEmpty();
    }
}

TSharedRef<SWidget> SPillowStarsPanel::MakeControl(EPillowControl Control) const
{
    const bool bTab = IsTab(Control);
    const bool bUtility = Control == EPillowControl::Close || Control == EPillowControl::Move;
    const bool bEnvironment = Control == EPillowControl::NightScene || Control == EPillowControl::Stars
        || Control == EPillowControl::RainScene || Control == EPillowControl::MoonScene;
    const auto GetBrush = [WeakSession = Session, Control, bTab, bEnvironment, Selection = EnvironmentSelection]() -> const FSlateBrush*
    {
        const APillowStarsPawn* Pawn = WeakSession.Get();
        if (Pawn && UsesPrimaryStyle(*Pawn, Control))
        {
            if (Pawn->IsControlPressed(Control))
            {
                return &PrimaryDown;
            }
            return Pawn->IsControlHovered(Control) ? &PrimaryHover : &Primary;
        }
        if (Pawn && Pawn->IsControlPressed(Control))
        {
            return &Down;
        }
        if (Pawn && Pawn->IsControlSelected(Control))
        {
            if (bTab)
            {
                return &ActiveTab;
            }
            if (bEnvironment && Selection)
            {
                return Selection.Get();
            }
            return Pawn->IsControlHovered(Control) ? &ChoiceHover : &Choice;
        }
        if (Pawn && Pawn->IsControlHovered(Control))
        {
            return &Hover;
        }
        return bTab || Control == EPillowControl::Move
            ? static_cast<const FSlateBrush*>(&Empty) : &ControlSurface;
    };
    const auto GetInk = [WeakSession = Session, Control, bTab, bUtility]() -> FSlateColor
    {
        if (const APillowStarsPawn* Pawn = WeakSession.Get())
        {
            if (UsesPrimaryStyle(*Pawn, Control))
            {
                return OnPrimary;
            }
            if (Pawn->IsControlSelected(Control))
            {
                return Accent;
            }
        }
        return bTab || bUtility ? SecondaryInk : Ink;
    };

    const EMenuGlyph Glyph = GetGlyph(Control);
    const int32 TextSize = Control == EPillowControl::SceneScan ? 19 : (bTab || bUtility ? 23 : 26);
    const bool bSkyEvent = Control == EPillowControl::Constellations || Control == EPillowControl::Meteors;
    if (bEnvironment)
    {
        return SNew(SBorder).BorderImage_Lambda(GetBrush).Padding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 4)
            [
                SNew(SPillowMenuGlyph).Glyph(Glyph).Tint_Lambda(GetInk).Size(39.0f)
            ]
            + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
            [
                SNew(STextBlock).Text(GetControlLabel(Control)).Font(Font(26)).ColorAndOpacity_Lambda(GetInk)
            ]
        ];
    }

    TSharedRef<SHorizontalBox> Content = SNew(SHorizontalBox);
    if (Glyph != EMenuGlyph::None)
    {
        Content->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
        [
            SNew(SPillowMenuGlyph).Glyph(Glyph).Tint_Lambda(GetInk).Size(bSkyEvent ? 31.0f : 25.0f)
        ];
    }
    Content->AddSlot().AutoWidth().VAlign(VAlign_Center)
    [
        SNew(STextBlock).Text_Lambda([this, Control] { return GetControlLabel(Control); })
        .Font(Font(TextSize)).ColorAndOpacity_Lambda(GetInk)
    ];
    return SNew(SBorder).BorderImage_Lambda(GetBrush).Padding(0)
        .HAlign(HAlign_Center).VAlign(VAlign_Center)
        [ Content ];
}

TSharedRef<SWidget> SPillowStarsPanel::MakeSlider(const FPillowControlBounds& Bounds) const
{
    const EPillowControl Control = Bounds.Control;
    const auto WeakSession = Session;
    const auto Value = [WeakSession, Control]
    {
        const APillowStarsPawn* Pawn = WeakSession.Get();
        return Pawn ? Pawn->GetSliderValue(Control) : 0.0f;
    };
    constexpr double TrackX = PillowPanelLayout::TrackInset;
    constexpr double TrackY = PillowPanelLayout::SliderTrackY;
    constexpr double TrackHeight = 7.0;
    constexpr double ThumbSize = 19.0;
    const double TrackWidth = Bounds.Width - 2.0 * TrackX;

    TSharedRef<SCanvas> Slider = SNew(SCanvas);
    Slider->AddSlot().Position(FVector2D(TrackX, TrackY)).Size(FVector2D(TrackWidth, TrackHeight))
    [ SNew(SBorder).BorderImage(&Track).Padding(0) ];
    Slider->AddSlot().Position(FVector2D(TrackX, TrackY))
    .Size(TAttribute<FVector2D>::CreateLambda([Value, TrackWidth]
    {
        return FVector2D(TrackWidth * Value(), TrackHeight);
    }))
    [ SNew(SBorder).BorderImage(&SliderFill).Padding(0) ];
    Slider->AddSlot().Size(FVector2D(ThumbSize, ThumbSize))
    .Position(TAttribute<FVector2D>::CreateLambda([Value, TrackWidth]
    {
        return FVector2D(TrackX + TrackWidth * Value() - ThumbSize * 0.5, TrackY + (TrackHeight - ThumbSize) * 0.5);
    }))
    [
        SNew(SBorder).Padding(0)
        .BorderImage_Lambda([WeakSession, Control]() -> const FSlateBrush*
        {
            const APillowStarsPawn* Pawn = WeakSession.Get();
            return Pawn && (Pawn->IsControlPressed(Control) || Pawn->IsControlHovered(Control)) ? &ActiveThumb : &SliderThumb;
        })
    ];
    return Slider;
}

void SPillowStarsPanel::Construct(const FArguments& Args)
{
    Session = Args._Session;
    PanelFont = MakeShared<FStandaloneCompositeFont>(TEXT("Pillow Sans"),
        FPaths::ProjectContentDir() / TEXT("Fonts/PillowSans.otf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    EnvironmentSelection = MakeGlassBrush(SelectionSurface, SelectionPalette);

    TSharedRef<SCanvas> Canvas = SNew(SCanvas);
    using namespace PillowPanelLayout;
    Canvas->AddSlot().Position(Window.Position).Size(Window.Size)
    [ SNew(SPillowWindowGlass) ];
    Canvas->AddSlot().Position(Navigation.Position).Size(Navigation.Size)
    [ SNew(SPillowWindowGlass).Navigation(true) ];
    Canvas->AddSlot().Position(FVector2D(43, 37)).Size(FVector2D(34, 36))
    [ SNew(SPillowMenuGlyph).Glyph(EMenuGlyph::Star).Tint(FSlateColor(Accent)).Size(32.0f) ];
    Canvas->AddSlot().Position(FVector2D(89, 31)).Size(FVector2D(296, 47))
    [
        SNew(STextBlock).Text(LOCTEXT("WindowTitle", "枕边星窗")).Font(Font(34)).ColorAndOpacity(Ink)
    ];

    for (const int32 Y : {94, 370})
    {
        Canvas->AddSlot().Position(FVector2D(46, Y)).Size(FVector2D(988, 1.5))
        [ SNew(SBorder).BorderImage(&Divider).Padding(0) ];
    }

    const auto PageVisibility = [WeakSession = Session](EPillowPanelPage Page)
    {
        const APillowStarsPawn* Pawn = WeakSession.Get();
        return Pawn && Pawn->GetPanelPage() == Page ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
    };
    const auto AddSectionLabel = [&](double X, EPillowPanelPage Page, const FText& Text)
    {
        Canvas->AddSlot().Position(FVector2D(X, 109)).Size(FVector2D(210, 30))
        [
            SNew(STextBlock).Text(Text).Font(Font(22)).ColorAndOpacity(SecondaryInk)
            .Visibility_Lambda([PageVisibility, Page] { return PageVisibility(Page); })
        ];
    };
    AddSectionLabel(46, EPillowPanelPage::Scene, LOCTEXT("Environment", "环境"));
    AddSectionLabel(607, EPillowPanelPage::Scene, LOCTEXT("SkyEvents", "天象"));
    AddSectionLabel(46, EPillowPanelPage::Audio, LOCTEXT("Mix", "混音"));
    AddSectionLabel(347, EPillowPanelPage::Audio, LOCTEXT("NatureSounds", "自然声"));
    AddSectionLabel(46, EPillowPanelPage::Companion, LOCTEXT("Avatar", "角色"));

    const auto AddSectionLine = [&](double X, EPillowPanelPage Page)
    {
        Canvas->AddSlot().Position(FVector2D(X, 111)).Size(FVector2D(1.5, 228))
        [
            SNew(SBorder).BorderImage(&Divider).Padding(0)
            .Visibility_Lambda([PageVisibility, Page] { return PageVisibility(Page); })
        ];
    };
    AddSectionLine(580, EPillowPanelPage::Scene);
    AddSectionLine(323, EPillowPanelPage::Audio);

    const auto AddSliderLabel = [&](double X, double Width, EPillowControl Control)
    {
        Canvas->AddSlot().Position(FVector2D(X, 384)).Size(FVector2D(Width, 65))
        [
            SNew(SBox).VAlign(VAlign_Center)
            [
                SNew(STextBlock).Font(Font(19)).ColorAndOpacity(Ink)
                .Text_Lambda([WeakSession = Session, Control]
                {
                    const APillowStarsPawn* Pawn = WeakSession.Get();
                    if (!Pawn)
                    {
                        return FText::GetEmpty();
                    }
                    return Control == EPillowControl::BrightnessSlider ? Pawn->GetBrightnessLabel() : Pawn->GetVolumeLabel();
                })
            ]
        ];
    };
    AddSliderLabel(46, 176, EPillowControl::BrightnessSlider);
    AddSliderLabel(423, 127, EPillowControl::VolumeSlider);

    for (const FPillowControlBounds& Bounds : Controls)
    {
        const EPillowControl Control = Bounds.Control;
        Canvas->AddSlot().Position(FVector2D(Bounds.X, Bounds.Y)).Size(FVector2D(Bounds.Width, Bounds.Height))
        [
            SNew(SBox).Visibility_Lambda([WeakSession = Session, Control]
            {
                const APillowStarsPawn* Pawn = WeakSession.Get();
                return Pawn && Pawn->IsControlVisible(Control) ? EVisibility::Visible : EVisibility::Collapsed;
            })
            [ PillowPanelLayout::IsSlider(Control) ? MakeSlider(Bounds) : MakeControl(Control) ]
        ];
    }

    Canvas->AddSlot().Position(FVector2D(46, 333)).Size(FVector2D(449, 30))
    [
        SNew(STextBlock).Font(Font(21)).ColorAndOpacity(Accent).Visibility(EVisibility::HitTestInvisible)
        .Text_Lambda([WeakSession = Session]
        {
            const APillowStarsPawn* Pawn = WeakSession.Get();
            return Pawn && Pawn->GetPanelPage() == EPillowPanelPage::Companion
                ? Pawn->GetCompanionPlacementHint() : FText::GetEmpty();
        })
    ];

    ChildSlot
    [
        SNew(SBox).WidthOverride(Size.X).HeightOverride(Size.Y)
        [ Canvas ]
    ];
}

#undef LOCTEXT_NAMESPACE
