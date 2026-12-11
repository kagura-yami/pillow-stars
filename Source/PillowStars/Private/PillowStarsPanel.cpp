#include "PillowStarsPanel.h"

#include "PillowStarsGameMode.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/SlateFontInfo.h"
#include "Internationalization/Text.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCanvas.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Text/STextBlock.h"

#include <initializer_list>

#define LOCTEXT_NAMESPACE "PillowStarsPanel"

namespace
{
const FName RegularFace(TEXT("Regular"));
const FName MediumFace(TEXT("Medium"));
const FLinearColor Ink(FColor::FromHex(TEXT("F5F4F1")));
const FLinearColor SecondaryInk(FColor::FromHex(TEXT("CAC8C4")));
const FLinearColor Accent(FColor::FromHex(TEXT("E5DFD2")));
const FLinearColor OnPrimary(FColor::FromHex(TEXT("252420")));
const FSlateRoundedBoxBrush WindowGlass(FLinearColor(FColor(33, 34, 37, 232)), PillowPanelLayout::Window.Radius,
    FLinearColor(FColor(200, 200, 202, 119)), 1.35f);
const FSlateRoundedBoxBrush GlassRim(FLinearColor::Transparent, PillowPanelLayout::Window.Radius,
    FLinearColor(FColor(178, 178, 184, 29)), 5.0f);
const FSlateRoundedBoxBrush Dock(FLinearColor(FColor(39, 39, 42, 231)), PillowPanelLayout::Navigation.Radius,
    FLinearColor(FColor(190, 190, 193, 108)), 1.35f);
const FSlateRoundedBoxBrush Divider(FLinearColor(FColor(199, 196, 189, 48)), 1.0f);
const FSlateRoundedBoxBrush ControlSurface(FLinearColor(FColor(60, 60, 63, 124)), 23.0f,
    FLinearColor(FColor(202, 200, 196, 31)), 1.0f);
const FSlateRoundedBoxBrush Hover(FLinearColor(FColor(81, 80, 82, 221)), 23.0f,
    FLinearColor(FColor(229, 224, 216, 120)), 1.35f);
const FSlateRoundedBoxBrush Down(FLinearColor(FColor(70, 69, 70, 239)), 23.0f);
const FSlateRoundedBoxBrush Choice(FLinearColor(FColor(86, 83, 78, 235)), 23.0f,
    FLinearColor(FColor(230, 223, 209, 119)), 1.35f);
const FSlateRoundedBoxBrush ChoiceHover(FLinearColor(FColor(100, 94, 87, 240)), 23.0f,
    FLinearColor(FColor(242, 234, 219, 153)), 1.35f);
const FSlateRoundedBoxBrush ActiveTab(FLinearColor(FColor(226, 223, 215, 244)), 25.0f,
    FLinearColor(FColor(248, 246, 241, 195)), 1.2f);
const FSlateRoundedBoxBrush Primary(Accent, 21.0f);
const FSlateRoundedBoxBrush PrimaryHover(FLinearColor(FColor::FromHex(TEXT("F3EEE3"))), 21.0f);
const FSlateRoundedBoxBrush PrimaryDown(FLinearColor(FColor::FromHex(TEXT("BEB8AC"))), 21.0f);
const FSlateRoundedBoxBrush Track(FLinearColor(FColor(157, 153, 149, 121)), 4.0f);
const FSlateRoundedBoxBrush SliderFill(Accent, 4.0f);
const FSlateRoundedBoxBrush SliderThumb(Ink, 10.0f);
const FSlateRoundedBoxBrush ActiveThumb(FLinearColor::White, 10.0f, Accent, 2.0f);
const FSlateRoundedBoxBrush GlyphDot(FLinearColor::White);
const FSlateNoResource Empty;

struct FGlassPalette
{
    FVector3f Interior;
    FVector3f Light;
    float BevelWidth;
    float Opacity;
};

const FGlassPalette WindowPalette{{31, 32, 35}, {196, 198, 203}, 15.0f, 231.0f};
const FGlassPalette DockPalette{{37, 37, 40}, {202, 202, 206}, 8.0f, 232.0f};
const FGlassPalette SelectionPalette{{76, 73, 69}, {220, 212, 196}, 12.0f, 236.0f};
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
            const float Rim = FMath::Exp(-FMath::Square(Edge - 0.85f) / 4.0f) * (0.28f + VerticalLight * 0.18f);
            const float Bevel = FMath::Exp(-Edge / Palette.BevelWidth) * (0.08f + VerticalLight * 0.11f) * CornerLight;
            const float Reflection = VerticalLight * 0.034f + Bevel * 0.2f;
            const FVector3f RGB = FMath::Lerp(Palette.Interior, Palette.Light, FMath::Min(0.82f, Reflection + Bevel + Rim));
            Pixel[0] = FMath::RoundToInt(RGB.Z);
            Pixel[1] = FMath::RoundToInt(RGB.Y);
            Pixel[2] = FMath::RoundToInt(RGB.X);
            Pixel[3] = FMath::RoundToInt(FMath::Min(249.0f, Palette.Opacity + 34.0f * (Rim + Bevel)) * Coverage);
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
        const FPaintGeometry Paint = Geometry.ToPaintGeometry();
        const auto Line = [&](TArray<FVector2f> Points)
        {
            for (FVector2f& Point : Points)
            {
                Point = Point * Scale + Offset;
            }
            FSlateDrawElement::MakeLines(Draw, Layer, Paint, MoveTemp(Points),
                ESlateDrawEffect::None, Color, true, 2.0f * Scale);
        };
        const auto Dot = [&](FVector2f Center, float Radius)
        {
            const FVector2f Local = (Center - FVector2f(Radius, Radius)) * Scale + Offset;
            const FVector2f Dimensions(2.0f * Radius * Scale);
            FSlateDrawElement::MakeBox(Draw, Layer + 1, Geometry.ToPaintGeometry(Dimensions, FSlateLayoutTransform(Local)),
                &GlyphDot, ESlateDrawEffect::None, Color);
        };
        struct FCurve
        {
            FVector2f ControlA;
            FVector2f ControlB;
            FVector2f End;
        };
        const auto Path = [&](FVector2f Start, std::initializer_list<FCurve> Curves)
        {
            TArray<FVector2f> Points;
            constexpr int32 Steps = 8;
            Points.Reserve(1 + Steps * static_cast<int32>(Curves.size()));
            Points.Add(Start);
            for (const FCurve& Curve : Curves)
            {
                for (int32 Index = 1; Index <= Steps; ++Index)
                {
                    const float T = static_cast<float>(Index) / Steps;
                    Points.Add(FMath::CubicInterp(Start, 3.0f * (Curve.ControlA - Start), Curve.End,
                        3.0f * (Curve.End - Curve.ControlB), T));
                }
                Start = Curve.End;
            }
            Line(MoveTemp(Points));
        };
        const auto Circle = [&](FVector2f Center, float Radius)
        {
            TArray<FVector2f> Points;
            Points.Reserve(25);
            for (int32 Index = 0; Index <= 24; ++Index)
            {
                const float Angle = UE_TWO_PI * Index / 24.0f;
                Points.Add(Center + Radius * FVector2f(FMath::Cos(Angle), FMath::Sin(Angle)));
            }
            Line(MoveTemp(Points));
        };

        switch (Glyph)
        {
        case EMenuGlyph::Star:
            Path({12, 2.8f}, {{{13.5f, 9.0f}, {15.0f, 10.5f}, {21.2f, 12}},
                {{15.0f, 13.5f}, {13.5f, 15.0f}, {12, 21.2f}},
                {{10.5f, 15.0f}, {9.0f, 13.5f}, {2.8f, 12}},
                {{9.0f, 10.5f}, {10.5f, 9.0f}, {12, 2.8f}}});
            break;
        case EMenuGlyph::Moon:
            Path({11.4f, 3.0f}, {{{6.4f, 3.3f}, {3.4f, 7.4f}, {3.7f, 12.4f}},
                {{4.0f, 17.1f}, {7.9f, 20.5f}, {12.5f, 20.3f}},
                {{16.0f, 20.1f}, {18.9f, 18.0f}, {20.0f, 14.7f}},
                {{13.6f, 16.2f}, {8.0f, 9.7f}, {11.4f, 3.0f}}});
            break;
        case EMenuGlyph::Moonrise:
            Path({5.2f, 14}, {{{3.7f, 8.0f}, {7.4f, 3.2f}, {12, 3.2f}},
                {{16.6f, 3.2f}, {20.3f, 8.0f}, {18.8f, 14}}});
            Line({{3, 14}, {21, 14}});
            Line({{6.5f, 19}, {17.5f, 19}});
            break;
        case EMenuGlyph::Cloud:
            Path({6.1f, 14.5f}, {{{1.8f, 14.5f}, {1.7f, 8.8f}, {6.1f, 8.7f}},
                {{6.8f, 2.6f}, {16.1f, 2.4f}, {17.5f, 8.5f}},
                {{22.4f, 8.0f}, {23.0f, 14.5f}, {18.3f, 14.5f}},
                {{14.2f, 14.5f}, {10.2f, 14.5f}, {6.1f, 14.5f}}});
            Line({{9.2f, 18}, {8.0f, 21}});
            Line({{15.4f, 18}, {14.2f, 21}});
            break;
        case EMenuGlyph::Constellation:
            Line({{3.8f, 17.5f}, {9.5f, 6.0f}, {15.4f, 12.9f}, {20.5f, 6.0f}});
            Dot({3.8f, 17.5f}, 1.65f);
            Dot({9.5f, 6.0f}, 1.65f);
            Dot({15.4f, 12.9f}, 1.65f);
            Dot({20.5f, 6.0f}, 1.65f);
            break;
        case EMenuGlyph::Meteor:
            Line({{6.5f, 17.5f}, {19, 5}});
            Line({{4.2f, 12.6f}, {12.6f, 4.2f}});
            Line({{12.7f, 18.3f}, {20.5f, 10.5f}});
            Dot({5.4f, 18.6f}, 1.8f);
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
            Path({12, 20.8f}, {{{10, 19.1f}, {3.0f, 13.3f}, {3.0f, 9.9f}},
                {{3.0f, 5.4f}, {8.8f, 3.0f}, {12, 7.8f}},
                {{15.2f, 3.0f}, {21, 5.4f}, {21, 9.9f}},
                {{21, 13.3f}, {14, 19.1f}, {12, 20.8f}}});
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
                Dot({9, Y}, 1.3f);
                Dot({15, Y}, 1.3f);
            }
            break;
        default:
            break;
        }
        return Layer + 1;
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

FSlateFontInfo SPillowStarsPanel::Font(int32 Size, bool bMedium, int32 LetterSpacing) const
{
    FSlateFontInfo Info(PanelFont, static_cast<float>(Size), bMedium ? MediumFace : RegularFace);
    Info.LetterSpacing = LetterSpacing;
    return Info;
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
            return bTab && Pawn->IsControlSelected(Control) ? &PrimaryDown : &Down;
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
                return bTab ? OnPrimary : Ink;
            }
        }
        return bTab || bUtility ? SecondaryInk : Ink;
    };

    const EMenuGlyph Glyph = GetGlyph(Control);
    const bool bScanStatus = Control == EPillowControl::SceneScan;
    const int32 TextSize = bScanStatus ? 19 : (bTab || bUtility ? 23 : 26);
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
                SNew(STextBlock).Text(GetControlLabel(Control)).Font(Font(25, true)).ColorAndOpacity_Lambda(GetInk)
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
        .Font(Font(TextSize, !bUtility && !bScanStatus)).ColorAndOpacity_Lambda(GetInk)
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
    const FString FontDirectory = FPaths::ProjectContentDir() / TEXT("Fonts");
    TSharedRef<FStandaloneCompositeFont> Typeface = MakeShared<FStandaloneCompositeFont>(RegularFace,
        FontDirectory / TEXT("PillowSans.otf"), EFontHinting::AutoLight, EFontLoadingPolicy::LazyLoad);
    Typeface->DefaultTypeface.AppendFont(MediumFace, FontDirectory / TEXT("PillowSans-Medium.ttf"),
        EFontHinting::AutoLight, EFontLoadingPolicy::LazyLoad);
    PanelFont = Typeface;
    EnvironmentSelection = MakeGlassBrush(SelectionSurface, SelectionPalette);

    TSharedRef<SCanvas> Canvas = SNew(SCanvas);
    using namespace PillowPanelLayout;
    Canvas->AddSlot().Position(Window.Position).Size(Window.Size)
    [ SNew(SPillowWindowGlass) ];
    Canvas->AddSlot().Position(Navigation.Position).Size(Navigation.Size)
    [ SNew(SPillowWindowGlass).Navigation(true) ];
    Canvas->AddSlot().Position(FVector2D(43, 37)).Size(FVector2D(34, 36))
    [ SNew(SPillowMenuGlyph).Glyph(EMenuGlyph::Star).Tint(FSlateColor(Accent)).Size(30.0f) ];
    Canvas->AddSlot().Position(FVector2D(89, 31)).Size(FVector2D(296, 47))
    [
        SNew(STextBlock).Text(LOCTEXT("WindowTitle", "枕边星窗")).Font(Font(31, true, 42)).ColorAndOpacity(Ink)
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
        Canvas->AddSlot().Position(FVector2D(X, 105)).Size(FVector2D(214, 36))
        [
            SNew(STextBlock).Text(Text).Font(Font(22, true, 26)).ColorAndOpacity(SecondaryInk)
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

    const auto AddSliderLabel = [&](const FPillowControlBounds& Bounds, FText Label)
    {
        Canvas->AddSlot().Position(FVector2D(Bounds.X + TrackInset, Bounds.Y + 1))
            .Size(FVector2D(Bounds.Width - 2 * TrackInset, 36))
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
            [
                SNew(STextBlock).Text(MoveTemp(Label)).Font(Font(22)).ColorAndOpacity(SecondaryInk)
            ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
            [
                SNew(STextBlock).Font(Font(22, true)).ColorAndOpacity(Ink)
                .Text_Lambda([WeakSession = Session, Control = Bounds.Control]
                {
                    const APillowStarsPawn* Pawn = WeakSession.Get();
                    if (!Pawn)
                    {
                        return FText::GetEmpty();
                    }
                    static const FNumberFormattingOptions WholePercent =
                        FNumberFormattingOptions().SetMaximumFractionalDigits(0);
                    return FText::AsPercent(Pawn->GetSliderValue(Control), &WholePercent);
                })
            ]
        ];
    };
    AddSliderLabel(BrightnessSlider, LOCTEXT("RoomTransparency", "房间透视"));
    AddSliderLabel(VolumeSlider, LOCTEXT("VolumeControl", "音量"));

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
