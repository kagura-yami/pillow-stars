#include "PillowStarsPanel.h"

#include "PillowStarsGameMode.h"
#include "PillowStarsNightArt.h"
#include "Widgets/Images/SImage.h"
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
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#include <initializer_list>

#define LOCTEXT_NAMESPACE "PillowStarsPanel"

namespace
{
const FName RegularFace(TEXT("Regular"));
const FName MediumFace(TEXT("Medium"));
const FLinearColor Ink(FColor::FromHex(TEXT("F6F7F5")));
const FLinearColor SecondaryInk(FColor::FromHex(TEXT("899AAE")));
const FLinearColor Accent(FColor::FromHex(TEXT("B2EBD7")));
const FLinearColor IndicationInk(FColor::FromHex(TEXT("EDC686")));
const FLinearColor DestructiveInk(FColor::FromHex(TEXT("FFBDB5")));
const FLinearColor OnPrimary(FColor::FromHex(TEXT("081C17")));
const FSlateRoundedBoxBrush WindowGlass(FLinearColor(FColor(23, 31, 37, 236)), PillowPanelLayout::Window.Radius,
    FLinearColor(FColor(186, 208, 216, 119)), 1.35f);
const FSlateRoundedBoxBrush GlassRim(FLinearColor::Transparent, PillowPanelLayout::Window.Radius,
    FLinearColor(FColor(178, 200, 208, 29)), 5.0f);
const FSlateRoundedBoxBrush Dock(FLinearColor(FColor(31, 42, 48, 236)), PillowPanelLayout::Navigation.Radius,
    FLinearColor(FColor(186, 208, 216, 112)), 1.35f);
const FSlateRoundedBoxBrush Divider(FLinearColor(FColor(138, 165, 188, 32)), 1.0f);
const FSlateRoundedBoxBrush ControlSurface(FLinearColor(FColor(49, 58, 72, 119)), 23.0f,
    FLinearColor(FColor(187, 215, 245, 25)), 1.0f);
const FSlateRoundedBoxBrush Hover(FLinearColor(FColor(56, 74, 86, 231)), 23.0f,
    FLinearColor(FColor(210, 230, 238, 146)), 1.5f);
const FSlateRoundedBoxBrush Down(FLinearColor(FColor(50, 67, 74, 243)), 23.0f,
    FLinearColor(FColor(178, 207, 216, 130)), 1.5f);
const FSlateRoundedBoxBrush Choice(FLinearColor(FColor(26, 58, 57, 246)), 23.0f,
    FLinearColor(FColor(138, 203, 182, 85)), 1.5f);
const FSlateRoundedBoxBrush ChoiceHover(FLinearColor(FColor(33, 68, 61, 248)), 23.0f,
    FLinearColor(FColor(204, 238, 218, 210)), 1.5f);
const FSlateRoundedBoxBrush ActiveTab(FLinearColor(FColor(22, 73, 66, 255)), 25.0f,
    FLinearColor(FColor(146, 219, 200, 173)), 1.5f);
const FSlateRoundedBoxBrush Primary(Accent, 21.0f);
const FSlateRoundedBoxBrush PrimaryHover(FLinearColor(FColor::FromHex(TEXT("E4F7EB"))), 21.0f);
const FSlateRoundedBoxBrush PrimaryDown(FLinearColor(FColor::FromHex(TEXT("A7C9B5"))), 21.0f);
const FSlateRoundedBoxBrush Track(FLinearColor(FColor(160, 177, 184, 133)), 4.0f);
const FSlateRoundedBoxBrush SliderFill(Accent, 4.0f);
const FSlateRoundedBoxBrush SliderThumb(Ink, 11.0f, OnPrimary, 1.6f);
const FSlateRoundedBoxBrush ActiveThumb(FLinearColor::White, 11.0f, Accent, 2.4f);
const FLinearColor SoftInk(FColor::FromHex(TEXT("DBD2C7")));
const FLinearColor Amber(FColor::FromHex(TEXT("E4C49C")));
const FSlateRoundedBoxBrush SoftFill(Amber, 4.0f);
const FSlateRoundedBoxBrush SoftThumb(SoftInk, 11.0f, FLinearColor(FColor(58, 46, 40)), 1.6f);
const FSlateRoundedBoxBrush SoftAction(FLinearColor(FColor(54, 51, 54, 166)), 26.0f,
    FLinearColor(FColor(217, 207, 195, 49)), 1.3f);
const FSlateRoundedBoxBrush QuietAction(FLinearColor(FColor(62, 46, 35, 213)), 26.0f,
    FLinearColor(FColor(232, 192, 140, 102)), 1.5f);
const FSlateRoundedBoxBrush QuietHover(FLinearColor(FColor(103, 78, 57, 240)), 26.0f, Amber, 1.5f);
const FSlateNoResource Empty;

struct FGlassPalette
{
    FVector3f Interior;
    FVector3f Light;
    float BevelWidth;
    float Opacity;
};

const FGlassPalette WindowPalette{{19, 23, 30}, {184, 206, 216}, 14.0f, 234.0f};
const FGlassPalette DockPalette{{22, 28, 37}, {182, 207, 217}, 8.0f, 236.0f};
const FGlassPalette BedsidePalette{{24, 23, 26}, {202, 182, 162}, 12.0f, 237.0f};

TSharedPtr<FSlateDynamicImageBrush> MakeGlassBrush(const FPillowPanelSurface& Surface, const FGlassPalette& Palette)
{
    const FVector2f Half = FVector2f(Surface.Size) * 0.5f;
    const float Radius = static_cast<float>(Surface.Radius);
    const int32 Width = FMath::CeilToInt(Half.X);
    const int32 Height = FMath::CeilToInt(Half.Y);
    TArray<uint8> Pixels;
    Pixels.SetNumUninitialized(Width * Height * 4);
    uint8* Pixel = Pixels.GetData();

    // Bake the edge lighting at half resolution so the glass uses one Slate image.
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
            const float Rim = FMath::Exp(-FMath::Square(Edge - 0.85f) / 4.0f) * (0.19f + VerticalLight * 0.14f);
            const float Bevel = FMath::Exp(-Edge / Palette.BevelWidth) * (0.045f + VerticalLight * 0.085f) * CornerLight;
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
    SLATE_BEGIN_ARGS(SPillowWindowGlass) : _Navigation(false), _Mini(false) {}
        SLATE_ARGUMENT(bool, Navigation)
        SLATE_ARGUMENT(bool, Mini)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        bNavigation = Args._Navigation;
        bMini = Args._Mini;
        Glass = MakeGlassBrush(GetSurface(), bMini ? BedsidePalette : (bNavigation ? DockPalette : WindowPalette));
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
        if (bMini) { return PillowPanelLayout::MiniWindow; }
        return bNavigation ? PillowPanelLayout::Navigation : PillowPanelLayout::Window;
    }

    bool bNavigation = false;
    bool bMini = false;
    TSharedPtr<FSlateDynamicImageBrush> Glass;
};

enum class EMenuGlyph : uint8
{
    None, Star, Moon, FullMoon, Cloud, Constellation, Meteor, Landscape, Wave, Heart, Timer, Close, Grip,
    Drops, Noise, Ocean, Brook, Cricket, Wind, Flame, Check, Equalizer, Bookmark, Play,
    Gear, Back, Info, Download, Shield, External, Center, Expand, Count,
};

EMenuGlyph GetGlyph(EPillowControl Control)
{
    switch (Control)
    {
    case EPillowControl::Settings: return EMenuGlyph::Gear;
    case EPillowControl::ExpandPanel: return EMenuGlyph::Expand;
    case EPillowControl::Drowsy: return EMenuGlyph::Star;
    case EPillowControl::SettingsGeneral: return EMenuGlyph::Equalizer;
    case EPillowControl::SettingsAbout: return EMenuGlyph::Info;
    case EPillowControl::SettingsUpdates: return EMenuGlyph::Download;
    case EPillowControl::SettingsPrivacy: return EMenuGlyph::Shield;
    case EPillowControl::ResetPanel: return EMenuGlyph::Center;
    case EPillowControl::OpenRelease: return EMenuGlyph::External;
    case EPillowControl::TonightWoodland: return EMenuGlyph::Landscape;
    case EPillowControl::TonightClassic:
    case EPillowControl::PageTonight: return EMenuGlyph::Moon;
    case EPillowControl::PageScene: return EMenuGlyph::Landscape;
    case EPillowControl::Stars: return EMenuGlyph::Star;
    case EPillowControl::TimerApply: return EMenuGlyph::Check;
    case EPillowControl::TimerCustom:
    case EPillowControl::OpenMixer: return EMenuGlyph::Equalizer;
    case EPillowControl::CompanionASMR:
    case EPillowControl::PickSounds:
    case EPillowControl::PageAudio: return EMenuGlyph::Wave;
    case EPillowControl::OpenRoutines:
    case EPillowControl::SaveMix: return EMenuGlyph::Bookmark;
    case EPillowControl::PlayRoutine1:
    case EPillowControl::PlayRoutine2:
    case EPillowControl::PlayRoutine3:
    case EPillowControl::QuickMix:
    case EPillowControl::PlayMix: return EMenuGlyph::Play;
    case EPillowControl::RainLevel: return EMenuGlyph::Drops;
    case EPillowControl::NoiseLevel: return EMenuGlyph::Noise;
    case EPillowControl::NatureLevel: return EMenuGlyph::Wave;
    case EPillowControl::CompanionLevel: return EMenuGlyph::Heart;
    case EPillowControl::OpenCompanionPreferences:
    case EPillowControl::PaceNatural:
    case EPillowControl::Companion:
    case EPillowControl::PageCompanion: return EMenuGlyph::Heart;
    case EPillowControl::PaceQuiet: return EMenuGlyph::Cloud;
    case EPillowControl::PaceGradual:
    case EPillowControl::NightScene:
    case EPillowControl::Goodnight: return EMenuGlyph::Moon;
    case EPillowControl::MoonScene: return EMenuGlyph::FullMoon;
    case EPillowControl::RainScene: return EMenuGlyph::Cloud;
    case EPillowControl::Constellations: return EMenuGlyph::Constellation;
    case EPillowControl::Meteors: return EMenuGlyph::Meteor;
    case EPillowControl::ExtendTimer:
    case EPillowControl::Timer: return EMenuGlyph::Timer;
    case EPillowControl::Close: return EMenuGlyph::Close;
    case EPillowControl::Move: return EMenuGlyph::Grip;
    case EPillowControl::Rain: return EMenuGlyph::Drops;
    case EPillowControl::Noise: return EMenuGlyph::Noise;
    case EPillowControl::Ocean: return EMenuGlyph::Ocean;
    case EPillowControl::Brook: return EMenuGlyph::Brook;
    case EPillowControl::Crickets: return EMenuGlyph::Cricket;
    case EPillowControl::ForestWind: return EMenuGlyph::Wind;
    case EPillowControl::Campfire: return EMenuGlyph::Flame;
    default: return EMenuGlyph::None;
    }
}

constexpr int32 GlyphCell = 52;
constexpr int32 GlyphColumns = 6;
constexpr int32 GlyphCount = static_cast<int32>(EMenuGlyph::Count);
constexpr int32 GlyphAtlasWidth = GlyphCell * GlyphColumns;
constexpr int32 GlyphAtlasHeight = GlyphCell * ((GlyphCount + GlyphColumns - 1) / GlyphColumns);
constexpr float GlyphPixelScale = 2.0f;

FIntPoint GetGlyphCellOrigin(int32 Index)
{
    return FIntPoint(Index % GlyphColumns * GlyphCell, Index / GlyphColumns * GlyphCell);
}

void BakeGlyph(TArray<uint8>& Pixels, EMenuGlyph Glyph)
{
    const FIntPoint Cell = GetGlyphCellOrigin(static_cast<int32>(Glyph));
    const auto Stroke = [&](FVector2f A, FVector2f B, float Radius)
    {
        const float Margin = Radius + 1.0f / GlyphPixelScale;
        const auto ToPixel = [](float Position) { return (Position + 1.0f) * GlyphPixelScale; };
        const int32 MinX = FMath::Clamp(FMath::FloorToInt(ToPixel(FMath::Min(A.X, B.X) - Margin)), 0, GlyphCell - 1);
        const int32 MinY = FMath::Clamp(FMath::FloorToInt(ToPixel(FMath::Min(A.Y, B.Y) - Margin)), 0, GlyphCell - 1);
        const int32 MaxX = FMath::Clamp(FMath::CeilToInt(ToPixel(FMath::Max(A.X, B.X) + Margin)), 0, GlyphCell - 1);
        const int32 MaxY = FMath::Clamp(FMath::CeilToInt(ToPixel(FMath::Max(A.Y, B.Y) + Margin)), 0, GlyphCell - 1);
        const FVector2f Direction = B - A;
        const float LengthSquared = Direction.SizeSquared();
        for (int32 Y = MinY; Y <= MaxY; ++Y)
        {
            for (int32 X = MinX; X <= MaxX; ++X)
            {
                const FVector2f Center((X + 0.5f) / GlyphPixelScale - 1.0f, (Y + 0.5f) / GlyphPixelScale - 1.0f);
                const float Progress = LengthSquared > UE_SMALL_NUMBER
                    ? FMath::Clamp(FVector2f::DotProduct(Center - A, Direction) / LengthSquared, 0.0f, 1.0f) : 0.0f;
                const float Distance = (Center - (A + Progress * Direction)).Size();
                const float Coverage = FMath::Clamp((Radius - Distance) * GlyphPixelScale + 0.5f, 0.0f, 1.0f);
                uint8& Alpha = Pixels[((Cell.Y + Y) * GlyphAtlasWidth + Cell.X + X) * 4 + 3];
                Alpha = FMath::Max(Alpha, static_cast<uint8>(FMath::RoundToInt(255.0f * Coverage)));
            }
        }
    };
    const auto Line = [&](std::initializer_list<FVector2f> Points)
    {
        for (size_t Index = 1; Index < Points.size(); ++Index)
        {
            Stroke(Points.begin()[Index - 1], Points.begin()[Index], 1.0f);
        }
    };
    const auto Dot = [&](FVector2f Center, float Radius) { Stroke(Center, Center, Radius); };
    struct FCurve
    {
        FVector2f ControlA;
        FVector2f ControlB;
        FVector2f End;
    };
    const auto Path = [&](FVector2f Start, std::initializer_list<FCurve> Curves)
    {
        FVector2f Previous = Start;
        for (const FCurve& Curve : Curves)
        {
            constexpr int32 Steps = 10;
            for (int32 Step = 1; Step <= Steps; ++Step)
            {
                const float T = static_cast<float>(Step) / Steps;
                const FVector2f Next = FMath::CubicInterp(Start, 3.0f * (Curve.ControlA - Start), Curve.End,
                    3.0f * (Curve.End - Curve.ControlB), T);
                Stroke(Previous, Next, 1.0f);
                Previous = Next;
            }
            Start = Curve.End;
        }
    };
    const auto Circle = [&](FVector2f Center, float Radius)
    {
        FVector2f Previous = Center + FVector2f(Radius, 0);
        for (int32 Step = 1; Step <= 24; ++Step)
        {
            const float Angle = UE_TWO_PI * Step / 24.0f;
            const FVector2f Next = Center + Radius * FVector2f(FMath::Cos(Angle), FMath::Sin(Angle));
            Stroke(Previous, Next, 1.0f);
            Previous = Next;
        }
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
    case EMenuGlyph::FullMoon:
        Circle({11, 13}, 7.3f);
        Dot({8.1f, 10}, 1.25f);
        Dot({13.5f, 14.9f}, 1.0f);
        Line({{20, 2.5f}, {20, 7.5f}});
        Line({{17.5f, 5}, {22.5f, 5}});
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
    case EMenuGlyph::Expand:
        Line({{13, 4}, {20, 4}, {20, 11}});
        Line({{11, 20}, {4, 20}, {4, 13}});
        Line({{4, 20}, {20, 4}});
        break;
    case EMenuGlyph::Grip:
        for (float Y : {6.0f, 12.0f, 18.0f})
        {
            Dot({9, Y}, 1.3f);
            Dot({15, Y}, 1.3f);
        }
        break;
    case EMenuGlyph::Drops:
        Line({{8.5f, 5}, {5.5f, 11}});
        Line({{14, 6.5f}, {9, 16.5f}});
        Line({{18.5f, 11}, {14.5f, 19}});
        break;
    case EMenuGlyph::Noise:
        Line({{2.8f, 12}, {5.5f, 12}, {8, 7}, {11.5f, 17}, {14.5f, 5},
            {17.5f, 15}, {19.1f, 12}, {21.2f, 12}});
        break;
    case EMenuGlyph::Ocean:
        for (float Y : {9.0f, 15.0f})
        {
            const FVector2f Base(0.0f, Y);
            Path(Base + FVector2f(2, 0), {{Base + FVector2f(5, 0), Base + FVector2f(6, -3), Base + FVector2f(9, -3)},
                {Base + FVector2f(12, -3), Base + FVector2f(13, 0), Base + FVector2f(16, 0)},
                {Base + FVector2f(19, 0), Base + FVector2f(20, -3), Base + FVector2f(22, -3)}});
        }
        break;
    case EMenuGlyph::Brook:
        Path({16.5f, 3}, {{{9, 3}, {7, 6.5f}, {12, 9.5f}}, {{19, 13}, {12, 17}, {5, 21}}});
        Path({20, 6}, {{{15, 6}, {15, 7}, {17, 9}}, {{21, 13}, {17, 17}, {11, 21}}});
        break;
    case EMenuGlyph::Cricket:
        Dot({14.6f, 7.5f}, 1.65f);
        Line({{17, 4.5f}, {15.5f, 6.2f}, {15, 10}, {8.2f, 14}, {5, 14.2f}});
        Line({{9.5f, 13.4f}, {11.4f, 9.3f}, {5, 11.5f}, {7.5f, 15.5f}, {4.5f, 18.3f}});
        Line({{13, 11.6f}, {14.3f, 15.5f}, {17.5f, 16.8f}});
        Line({{12, 19.5f}, {20, 19.5f}});
        break;
    case EMenuGlyph::Wind:
        Path({2, 9}, {{{4, 9}, {12, 9}, {15, 9}}, {{19, 9}, {19, 3}, {15, 4}}});
        Path({3, 13.5f}, {{{8, 13.5f}, {14, 13.5f}, {19, 13.5f}},
            {{22, 13.5f}, {22, 17.5f}, {19.5f, 17.5f}}});
        Line({{4.5f, 18}, {12.5f, 18}});
        break;
    case EMenuGlyph::Flame:
        Path({12, 21}, {{{5, 21}, {3.8f, 15}, {7.5f, 10.4f}},
            {{8, 13}, {10.4f, 13}, {10.2f, 10}},
            {{10, 7}, {11.9f, 5.8f}, {13.5f, 3}},
            {{14, 8}, {20.7f, 12}, {18.8f, 17}},
            {{18, 19.5f}, {16.4f, 21}, {12, 21}}});
        break;
    case EMenuGlyph::Equalizer:
        Line({{3, 7}, {6, 7}});
        Circle({9, 7}, 2.6f);
        Line({{12, 7}, {21, 7}});
        Line({{3, 17}, {12, 17}});
        Circle({15, 17}, 2.6f);
        Line({{18, 17}, {21, 17}});
        break;
    case EMenuGlyph::Bookmark:
        Line({{5, 21}, {5, 4}, {6, 3}, {18, 3}, {19, 4}, {19, 21}, {12, 16}, {5, 21}});
        break;
    case EMenuGlyph::Play:
        Line({{6, 4}, {20, 12}, {6, 20}, {6, 4}});
        break;
    case EMenuGlyph::Gear:
        {
            Circle({12, 12}, 3.0f);
            const auto GearPoint = [](float Step, float Radius)
            {
                const float A = UE_TWO_PI * Step / 8.0f;
                return FVector2f(12 + FMath::Cos(A) * Radius, 12 + FMath::Sin(A) * Radius);
            };
            for (int32 Tooth = 0; Tooth < 8; ++Tooth)
            {
                Line({GearPoint(Tooth - 0.50f, 7.1f), GearPoint(Tooth - 0.27f, 7.4f),
                    GearPoint(Tooth - 0.18f, 9.8f), GearPoint(Tooth + 0.18f, 9.8f),
                    GearPoint(Tooth + 0.27f, 7.4f), GearPoint(Tooth + 0.50f, 7.1f)});
            }
        }
        break;
    case EMenuGlyph::Back:
        Line({{11, 5}, {4, 12}, {11, 19}});
        Line({{4, 12}, {21, 12}});
        break;
    case EMenuGlyph::Info:
        Circle({12, 12}, 9.2f);
        Dot({12, 7.5f}, 1.25f);
        Line({{11, 11}, {12, 11}, {12, 16.5f}});
        break;
    case EMenuGlyph::Download:
        Line({{12, 3}, {12, 15}});
        Line({{6, 9}, {12, 15}, {18, 9}});
        Line({{3, 16}, {3, 19}, {4, 20}, {20, 20}, {21, 19}, {21, 16}});
        break;
    case EMenuGlyph::Shield:
        Line({{12, 2}, {20, 5}, {20, 11}, {19, 15}, {17, 18}, {12, 22}, {7, 18}, {5, 15}, {4, 11}, {4, 5}, {12, 2}});
        Line({{8.5f, 11.5f}, {11, 14}, {15.5f, 9.5f}});
        break;
    case EMenuGlyph::External:
        Line({{10, 5}, {5, 5}, {4, 6}, {4, 19}, {5, 20}, {18, 20}, {19, 19}, {19, 14}});
        Line({{13, 3}, {21, 3}, {21, 11}});
        Line({{21, 3}, {10, 14}});
        break;
    case EMenuGlyph::Center:
        Line({{8, 4}, {4, 4}, {4, 8}});
        Line({{16, 4}, {20, 4}, {20, 8}});
        Line({{4, 16}, {4, 20}, {8, 20}});
        Line({{16, 20}, {20, 20}, {20, 16}});
        Circle({12, 12}, 3.3f);
        break;
    case EMenuGlyph::Check:
        Line({{5.5f, 12.6f}, {10.6f, 17.1f}, {19.1f, 7.5f}});
        break;
    default:
        break;
    }
}

struct FPanelGlyphAtlas
{
    FPanelGlyphAtlas()
    {
        TArray<uint8> Pixels;
        Pixels.Init(255, GlyphAtlasWidth * GlyphAtlasHeight * 4);
        for (int32 Channel = 3; Channel < Pixels.Num(); Channel += 4)
        {
            Pixels[Channel] = 0;
        }
        for (int32 Index = 1; Index < GlyphCount; ++Index)
        {
            BakeGlyph(Pixels, static_cast<EMenuGlyph>(Index));
        }

        const FName Resource(*FString::Printf(TEXT("PillowStarsGlyphs_%s"), *FGuid::NewGuid().ToString()));
        Texture = FSlateDynamicImageBrush::CreateWithImageData(Resource, FVector2D(GlyphAtlasWidth, GlyphAtlasHeight), Pixels);
        if (Texture)
        {
            for (int32 Index = 1; Index < GlyphCount; ++Index)
            {
                const FIntPoint Cell = GetGlyphCellOrigin(Index);
                const FVector2f AtlasSize(GlyphAtlasWidth, GlyphAtlasHeight);
                FSlateBrush& Brush = Brushes[Index];
                // Only the shared dynamic brush owns the underlying texture.
                Brush = static_cast<const FSlateBrush&>(*Texture);
                Brush.SetImageSize(FVector2D(GlyphCell, GlyphCell));
                Brush.SetUVRegion(FBox2f(FVector2f(Cell.X, Cell.Y) / AtlasSize,
                    FVector2f(Cell.X + GlyphCell, Cell.Y + GlyphCell) / AtlasSize));
            }
        }
    }

    TSharedPtr<FSlateDynamicImageBrush> Texture;
    FSlateBrush Brushes[GlyphCount];
};

TSharedRef<FPanelGlyphAtlas> GetGlyphAtlas()
{
    static TWeakPtr<FPanelGlyphAtlas> CachedAtlas;
    TSharedPtr<FPanelGlyphAtlas> Atlas = CachedAtlas.Pin();
    if (!Atlas)
    {
        Atlas = MakeShared<FPanelGlyphAtlas>();
        CachedAtlas = Atlas;
    }
    return Atlas.ToSharedRef();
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
        Atlas = GetGlyphAtlas();
    }

    FVector2D ComputeDesiredSize(float) const override { return FVector2D(Size, Size); }

    int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Draw,
        int32 Layer, const FWidgetStyle& Style, bool) const override
    {
        if (Atlas->Texture && Glyph != EMenuGlyph::None)
        {
            const FVector2D IconSize(Size, Size);
            const FVector2D Offset((Geometry.GetLocalSize() - IconSize) * 0.5);
            FSlateDrawElement::MakeBox(Draw, Layer, Geometry.ToPaintGeometry(IconSize, FSlateLayoutTransform(Offset)),
                &Atlas->Brushes[static_cast<int32>(Glyph)], ESlateDrawEffect::None, Tint.Get().GetColor(Style));
        }
        return Layer;
    }

private:
    EMenuGlyph Glyph = EMenuGlyph::None;
    TAttribute<FSlateColor> Tint;
    float Size = 25.0f;
    TSharedPtr<FPanelGlyphAtlas> Atlas;
};

class SPillowSliderTrack final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SPillowSliderTrack) : _Control(EPillowControl::None) {}
        SLATE_ARGUMENT(TWeakObjectPtr<APillowStarsPawn>, Session)
        SLATE_ARGUMENT(EPillowControl, Control)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Session = Args._Session;
        Control = Args._Control;
    }

    FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

    int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Draw,
        int32 Layer, const FWidgetStyle& Style, bool) const override
    {
        constexpr double TrackX = PillowPanelLayout::TrackInset;
        constexpr double TrackY = PillowPanelLayout::SliderTrackY;
        constexpr double TrackHeight = 7.0;
        constexpr double ThumbSize = 22.0;
        const double TrackWidth = Geometry.GetLocalSize().X - 2.0 * TrackX;
        if (TrackWidth <= 0.0)
        {
            return Layer;
        }

        const APillowStarsPawn* Pawn = Session.Get();
        const double Filled = TrackWidth * (Pawn ? Pawn->GetSliderValue(Control) : 0.0f);
        const bool bSoft = Pawn && Pawn->IsMiniPanel();
        const FVector2D TrackPosition(TrackX, TrackY);
        const auto DrawAt = [&](const FSlateBrush& Brush, int32 DrawLayer, FVector2D Position, FVector2D Size)
        {
            FSlateDrawElement::MakeBox(Draw, DrawLayer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position)),
                &Brush, ESlateDrawEffect::None, Brush.GetTint(Style));
        };
        DrawAt(Track, Layer, TrackPosition, FVector2D(TrackWidth, TrackHeight));
        if (Filled > 0.0)
        {
            DrawAt(bSoft ? SoftFill : SliderFill, Layer + 1, TrackPosition, FVector2D(Filled, TrackHeight));
        }
        const bool bTargeted = Pawn && (Pawn->IsControlPressed(Control) || Pawn->IsControlHovered(Control));
        DrawAt(bTargeted ? ActiveThumb : (bSoft ? SoftThumb : SliderThumb), Layer + 2,
            TrackPosition + FVector2D(Filled - ThumbSize * 0.5, (TrackHeight - ThumbSize) * 0.5),
            FVector2D(ThumbSize, ThumbSize));
        return Layer + 2;
    }

private:
    TWeakObjectPtr<APillowStarsPawn> Session;
    EPillowControl Control = EPillowControl::None;
};

bool IsTab(EPillowControl Control)
{
    return Control == EPillowControl::PageTonight || Control == EPillowControl::PageScene || Control == EPillowControl::PageAudio
        || Control == EPillowControl::PageCompanion || Control == EPillowControl::TonightClassic
        || Control == EPillowControl::TonightWoodland || Control == EPillowControl::OpenRoutines
        || (Control >= EPillowControl::SettingsGeneral && Control <= EPillowControl::SettingsPrivacy)
        || Control == EPillowControl::Terms || Control == EPillowControl::Privacy || Control == EPillowControl::Credits;
}

bool UsesPrimaryStyle(const APillowStarsPawn& Pawn, EPillowControl Control)
{
    if (Pawn.IsMiniPanel()) { return false; }
    return Control == EPillowControl::ResumeBedtime || Control == EPillowControl::SaveMix || Control == EPillowControl::ExtendTimer
        || Control == EPillowControl::OpenRelease || Control == EPillowControl::TimerApply
        || (Control == EPillowControl::GuestPicker && !Pawn.IsChoosingGuest() && !Pawn.HasGuest())
        || (Control == EPillowControl::Companion && !Pawn.IsCompanionOn() && !Pawn.IsWaitingForRoom());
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
    case EPillowControl::Settings: return Session.IsValid() && Session->IsInSettings()
        ? LOCTEXT("Back", "返回") : LOCTEXT("Settings", "设置");
    case EPillowControl::SettingsGeneral: return LOCTEXT("General", "通用设置");
    case EPillowControl::SettingsAbout: return LOCTEXT("About", "关于软件");
    case EPillowControl::SettingsUpdates: return LOCTEXT("Updates", "版本更新");
    case EPillowControl::SettingsPrivacy: return LOCTEXT("Policies", "协议与隐私");
    case EPillowControl::FollowView: return Session.IsValid() && Session->IsControlSelected(Control)
        ? LOCTEXT("Following", "跟随视角 · 开") : LOCTEXT("Pinned", "跟随视角 · 关");
    case EPillowControl::ResetPanel: return LOCTEXT("ResetPanel", "回中并恢复大小");
    case EPillowControl::HideTime: return Session.IsValid() && Session->IsTimeHidden()
        ? LOCTEXT("HiddenOn", "不看时间 · 开") : LOCTEXT("HiddenOff", "不看时间 · 关");
    case EPillowControl::ExpandPanel: return LOCTEXT("ExpandPanel", "展开");
    case EPillowControl::Drowsy:
        if (Session.IsValid() && Session->IsDrowsy()) { return LOCTEXT("Awake", "退出安静"); }
        return Session.IsValid() && Session->IsControlSelected(EPillowControl::TimerOff)
            ? LOCTEXT("DrowsyTen", "我困了 · 10分钟") : LOCTEXT("Drowsy", "我困了");
    case EPillowControl::OpenRelease: return LOCTEXT("ReleasePage", "打开发布页");
    case EPillowControl::Terms: return LOCTEXT("Terms", "使用约定");
    case EPillowControl::Privacy: return LOCTEXT("Privacy", "隐私说明");
    case EPillowControl::Credits: return LOCTEXT("Credits", "素材致谢");
    case EPillowControl::Move: return LOCTEXT("Move", "按住移动");
    case EPillowControl::TonightClassic: return LOCTEXT("Classic", "星月雨声");
    case EPillowControl::TonightWoodland: return LOCTEXT("Woodland", "山林静夜");
    case EPillowControl::OpenRoutines: return LOCTEXT("MyRoutines", "我的方案");
    case EPillowControl::RoutineBreath: return Session.IsValid() && Session->IsControlSelected(Control)
        ? LOCTEXT("BreathOn", "呼吸开场 · 开") : LOCTEXT("BreathOff", "呼吸开场 · 关");
    case EPillowControl::PlayRoutine1:
    case EPillowControl::PlayRoutine2:
    case EPillowControl::PlayRoutine3: return LOCTEXT("PlayRoutine", "播放");
    case EPillowControl::SaveRoutine1:
    case EPillowControl::SaveRoutine2:
    case EPillowControl::SaveRoutine3:
        return Session.IsValid() && Session->GetRoutineArt(PillowPanelLayout::RoutineIndex(Control)) != INDEX_NONE
            ? LOCTEXT("UpdateRoutine", "更新") : LOCTEXT("SaveRoutine", "保存当前");
    case EPillowControl::DeleteRoutine1:
    case EPillowControl::DeleteRoutine2:
    case EPillowControl::DeleteRoutine3: return LOCTEXT("DeleteRoutine", "删除");
    case EPillowControl::CancelRoutine1:
    case EPillowControl::CancelRoutine2:
    case EPillowControl::CancelRoutine3: return LOCTEXT("CancelRoutine", "取消");
    case EPillowControl::ConfirmRoutine1:
    case EPillowControl::ConfirmRoutine2:
    case EPillowControl::ConfirmRoutine3:
        return Session.IsValid() && Session->IsDeletingRoutine(PillowPanelLayout::RoutineIndex(Control))
            ? LOCTEXT("ConfirmDelete", "确认删除") : LOCTEXT("ConfirmUpdate", "确认更新");
    case EPillowControl::PageTonight: return LOCTEXT("Tonight", "今晚");
    case EPillowControl::ResumeBedtime: return Session.IsValid() && Session->IsBreathing()
        ? LOCTEXT("ResumeBreath", "回到引导") : LOCTEXT("ContinueRelaxing", "继续放松");
    case EPillowControl::SkipBreath: return LOCTEXT("SkipBreath", "跳过引导");
    case EPillowControl::BedtimeSky:
        if (Session.IsValid() && Session->GetSliderValue(EPillowControl::SkyLevel) == 0.0f)
        {
            return LOCTEXT("LightSettings", "调节光效");
        }
        return Session.IsValid() && Session->IsSkyOff() ? LOCTEXT("ShowSky", "显示光效") : LOCTEXT("HideSky", "隐藏光效");
    case EPillowControl::ExitBedtime: return LOCTEXT("ExitProgram", "退出本段");
    case EPillowControl::PageScene: return LOCTEXT("PageScene", "场景");
    case EPillowControl::PageAudio: return LOCTEXT("PageAudio", "声音");
    case EPillowControl::OpenMixer: return LOCTEXT("Mixer", "调音台");
    case EPillowControl::PickSounds: return LOCTEXT("PickSources", "选声音");
    case EPillowControl::SaveMix: return Session.IsValid() && Session->HasSavedMix()
        ? LOCTEXT("ReplaceMix", "更新收藏") : LOCTEXT("SaveMix", "收藏混音");
    case EPillowControl::QuickMix:
    case EPillowControl::PlayMix: return LOCTEXT("PlayMix", "播放收藏");
    case EPillowControl::PageCompanion: return LOCTEXT("PageCompanion", "陪伴");
    case EPillowControl::OpenCompanionPreferences:
        return Session.IsValid() && Session->GetPanelPage() == EPillowPanelPage::CompanionPreferences
            ? LOCTEXT("Back", "返回") : LOCTEXT("CompanionPreferences", "陪伴偏好");
    case EPillowControl::PaceNatural: return LOCTEXT("Natural", "自然陪伴");
    case EPillowControl::PaceGradual: return LOCTEXT("Gradual", "慢慢入睡");
    case EPillowControl::PaceQuiet: return LOCTEXT("Quiet", "安静陪伴");
    case EPillowControl::RememberAvatar: return Session.IsValid() && Session->IsControlSelected(Control)
        ? LOCTEXT("RememberOn", "记住角色 · 开") : LOCTEXT("RememberOff", "记住角色 · 关");
    case EPillowControl::CompanionASMR: return Session.IsValid() && Session->IsControlSelected(Control)
        ? LOCTEXT("ASMRon", "近耳 ASMR · 开") : LOCTEXT("ASMRoff", "近耳 ASMR · 关");
    case EPillowControl::AvatarVictoria: return LOCTEXT("AvatarVictoria", "维多利亚");
    case EPillowControl::AvatarEku: return LOCTEXT("AvatarEku", "Eku");
    case EPillowControl::AvatarLime: return LOCTEXT("AvatarLime", "Lime");
    case EPillowControl::AvatarChiffon: return LOCTEXT("AvatarChiffon", "Chiffon");
    case EPillowControl::AvatarChocolat: return LOCTEXT("AvatarChocolat", "Chocolat");
    case EPillowControl::NightScene: return LOCTEXT("NightScene", "无光效");
    case EPillowControl::FireflyScene: return LOCTEXT("Fireflies", "萤火");
    case EPillowControl::EmberScene: return LOCTEXT("Embers", "余烬");
    case EPillowControl::Stars: return LOCTEXT("Stars", "星空");
    case EPillowControl::RainScene: return LOCTEXT("RainScene", "雨夜");
    case EPillowControl::MoonScene: return LOCTEXT("MoonScene", "月夜");
    case EPillowControl::Constellations: return LOCTEXT("Constellations", "星座连线");
    case EPillowControl::Meteors: return LOCTEXT("Meteors", "流星雨");
    case EPillowControl::Rain: return LOCTEXT("Rain", "细雨");
    case EPillowControl::Noise: return LOCTEXT("Noise", "白噪音");
    case EPillowControl::Companion:
        if (const APillowStarsPawn* Pawn = Session.Get())
        {
            if (Pawn->IsWaitingForRoom())
            {
                return LOCTEXT("CancelSummon", "取消召唤");
            }
            if (Pawn->IsCompanionOn())
            {
                return Pawn->HasGuest() ? LOCTEXT("DismissBoth", "全部收回") : LOCTEXT("DismissCompanion", "收回");
            }
        }
        return LOCTEXT("SummonCompanion", "召唤");
    case EPillowControl::GuestPicker:
        if (Session.IsValid() && Session->IsChoosingGuest()) { return LOCTEXT("Back", "返回"); }
        return Session.IsValid() && Session->HasGuest() ? LOCTEXT("ManageGuest", "管理同伴") : LOCTEXT("InviteGuest", "再邀一位");
    case EPillowControl::DismissGuest:
        return Session.IsValid() && Session->HasGuest()
            ? FText::Format(LOCTEXT("DismissGuest", "收回 {0}"), GetControlLabel(Session->GetGuestAvatar())) : FText::GetEmpty();
    case EPillowControl::BedsidePlacement: return Session.IsValid() && Session->IsPlacingCompanion()
        ? LOCTEXT("CancelBedside", "取消") : LOCTEXT("PlaceBedside", "选床沿");
    case EPillowControl::BedsideLower: return LOCTEXT("LowerBedside", "降低");
    case EPillowControl::BedsideHigher: return LOCTEXT("RaiseBedside", "升高");
    case EPillowControl::MeasureBed: return Session.IsValid() && Session->IsMeasuringBed()
        ? LOCTEXT("CancelBedMeasurement", "取消") : LOCTEXT("MeasureBed", "标床面");
    case EPillowControl::SceneScan: return Session.IsValid() ? Session->GetSceneScanLabel() : FText::GetEmpty();
    case EPillowControl::UndoCorner: return LOCTEXT("UndoCorner", "撤回上一点");
    case EPillowControl::Timer5: return LOCTEXT("FiveMinutes", "5 分钟");
    case EPillowControl::TimerCustom:
        return Session.IsValid() ? Session->GetTimerSetting(Control) : FText::GetEmpty();
    case EPillowControl::MinuteLess: return LOCTEXT("MinuteLess", "− 1 分钟");
    case EPillowControl::MinuteMore: return LOCTEXT("MinuteMore", "+ 1 分钟");
    case EPillowControl::TimerApply:
        return Session.IsValid() && Session->IsControlSelected(EPillowControl::TimerOff)
            ? LOCTEXT("StartTimer", "开始计时") : LOCTEXT("RestartTimer", "重新计时");
    case EPillowControl::ExtendTimer:
        return Session.IsValid() && Session->IsControlSelected(EPillowControl::TimerOff)
            ? LOCTEXT("ListenFive", "听 5 分钟") : LOCTEXT("ExtendTimer", "再听 5 分钟");
    case EPillowControl::TimerOff: return LOCTEXT("NoTimer", "不定时");
    case EPillowControl::Timer10: return LOCTEXT("TenMinutes", "10 分钟");
    case EPillowControl::Timer20: return LOCTEXT("TwentyMinutes", "20 分钟");
    case EPillowControl::Timer15: return LOCTEXT("QuarterHour", "15 分钟");
    case EPillowControl::Timer30: return LOCTEXT("HalfHour", "30 分钟");
    case EPillowControl::Ocean: return LOCTEXT("Ocean", "海浪");
    case EPillowControl::Brook: return LOCTEXT("Brook", "溪水");
    case EPillowControl::Crickets: return LOCTEXT("Crickets", "夜虫");
    case EPillowControl::ForestWind: return LOCTEXT("ForestWind", "林风");
    case EPillowControl::Campfire: return LOCTEXT("Campfire", "篝火");
    case EPillowControl::Timer:
        if (Session.IsValid() && Session->GetPanelPage() == EPillowPanelPage::CustomTimer)
        {
            return LOCTEXT("CancelEdit", "取消");
        }
        if (Session.IsValid() && Session->GetPanelPage() == EPillowPanelPage::Timer)
        {
            return LOCTEXT("Back", "返回");
        }
        if (Session.IsValid() && Session->GetPanelPage() == EPillowPanelPage::Tonight && Session->GetNightProgram())
        {
            return LOCTEXT("ChangeTimer", "定时");
        }
        return Session.IsValid() ? Session->GetTimerLabel() : FText::GetEmpty();
    case EPillowControl::Goodnight: return LOCTEXT("Goodnight", "晚安");
    case EPillowControl::Close: return LOCTEXT("Close", "收起");
    default: return FText::GetEmpty();
    }
}

TSharedRef<SWidget> SPillowStarsPanel::MakeControl(EPillowControl Control, bool bMini) const
{
    if (const FPillowNightProgram* Program = FPillowNightProgram::Find(Control))
    {
        return MakeProgramTile(*Program, false);
    }
    if (const auto* SceneEntry = FPillowNightProgram::ForScene(Control))
    {
        return MakeSceneTile(*SceneEntry);
    }
    const bool bTab = IsTab(Control);
    const bool bUtility = Control == EPillowControl::Close || Control == EPillowControl::Move || Control == EPillowControl::Settings
        || Control == EPillowControl::ExpandPanel || Control == EPillowControl::OpenCompanionPreferences
        || Control == EPillowControl::OpenMixer || Control == EPillowControl::PickSounds || Control == EPillowControl::QuickMix;
    const auto GetBrush = [WeakSession = Session, Control, bTab]() -> const FSlateBrush*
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
        if (Pawn && Control == EPillowControl::Drowsy)
        {
            return Pawn->IsControlHovered(Control) ? &QuietHover : &QuietAction;
        }
        if (Pawn && Pawn->IsControlSelected(Control))
        {
            if (bTab)
            {
                return Pawn->IsControlHovered(Control) ? &ChoiceHover : &ActiveTab;
            }
            if (Pawn->IsControlHovered(Control))
            {
                return &ChoiceHover;
            }
            return &Choice;
        }
        if (Pawn && Pawn->IsControlHovered(Control))
        {
            return &Hover;
        }
        if (Pawn && Pawn->IsMiniPanel() && Control != EPillowControl::Move) { return &SoftAction; }
        return bTab || Control == EPillowControl::Move
            ? static_cast<const FSlateBrush*>(&Empty) : &ControlSurface;
    };
    const auto GetInk = [WeakSession = Session, Control, bTab, bUtility]() -> FSlateColor
    {
        if (const APillowStarsPawn* Pawn = WeakSession.Get())
        {
            if (Control == EPillowControl::Drowsy) { return Amber; }
            if (Pawn->IsMiniPanel()) { return SoftInk; }
            if (Control >= EPillowControl::PlayRoutine1 && Control <= EPillowControl::PlayRoutine3) { return Accent; }
            if (Control >= EPillowControl::ConfirmRoutine1 && Control <= EPillowControl::ConfirmRoutine3)
            {
                return Pawn->IsDeletingRoutine(PillowPanelLayout::RoutineIndex(Control)) ? DestructiveInk : IndicationInk;
            }
            if (UsesPrimaryStyle(*Pawn, Control))
            {
                return OnPrimary;
            }
            if (Pawn->IsControlSelected(Control))
            {
                return bTab ? Ink : Accent;
            }
        }
        return bTab || bUtility ? SecondaryInk : Ink;
    };
    const auto IsSelected = [WeakSession = Session, Control]
    {
        const APillowStarsPawn* Pawn = WeakSession.Get();
        return Pawn && Pawn->IsControlSelected(Control);
    };

    const EMenuGlyph Glyph = GetGlyph(Control);
    const bool bAvatar = PillowPanelLayout::IsAvatar(Control);
    const bool bPace = Control == EPillowControl::PaceNatural || Control == EPillowControl::PaceGradual
        || Control == EPillowControl::PaceQuiet;
    const bool bEmphasize = bTab || bPace || Control == EPillowControl::Companion || Control == EPillowControl::GuestPicker
        || Control == EPillowControl::ExtendTimer || Control == EPillowControl::TimerApply
        || (Control >= EPillowControl::PlayRoutine1 && Control <= EPillowControl::PlayRoutine3)
        || Control == EPillowControl::SaveMix || Control == EPillowControl::ResumeBedtime || Control == EPillowControl::OpenRelease;
    const bool bCompactLabel = bAvatar || bTab || bUtility || bPace || Control == EPillowControl::RememberAvatar || Control == EPillowControl::Timer
        || Control == EPillowControl::CompanionASMR
        || Control == EPillowControl::RoutineBreath || PillowPanelLayout::RoutineIndex(Control) != INDEX_NONE
        || Control == EPillowControl::Drowsy || Control == EPillowControl::ExtendTimer || Control == EPillowControl::TimerCustom;
    // The headset can show five actions across, including a four-character label beside the heart.
    const int32 TextSize = bCompactLabel || Control == EPillowControl::Companion ? 22 : 25;
    const bool bSkyEvent = Control == EPillowControl::Constellations || Control == EPillowControl::Meteors;
    const auto IconInk = [Control, GetInk, IsSelected]() -> FSlateColor
    {
        if (!IsSelected())
        {
            switch (Control)
            {
            case EPillowControl::Stars:
            case EPillowControl::Meteors: return IndicationInk;
            case EPillowControl::RainScene:
            case EPillowControl::Rain: return FLinearColor(FColor::FromHex(TEXT("65BDFF")));
            case EPillowControl::MoonScene:
            case EPillowControl::Constellations: return FLinearColor(FColor::FromHex(TEXT("BE99FF")));
            default: break;
            }
        }
        return GetInk();
    };

    TSharedRef<SHorizontalBox> Content = SNew(SHorizontalBox);
    if (Control == EPillowControl::Settings || Control == EPillowControl::OpenCompanionPreferences)
    {
        const auto IsBack = [WeakSession = Session, Control]
        {
            return WeakSession.IsValid() && (Control == EPillowControl::Settings ? WeakSession->IsInSettings()
                : WeakSession->GetPanelPage() == EPillowPanelPage::CompanionPreferences);
        };
        Content->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 9, 0)
        [
            SNew(SOverlay)
            + SOverlay::Slot()
            [ SNew(SPillowMenuGlyph).Glyph(Glyph).Tint_Lambda(IconInk).Size(27.0f)
                .Visibility_Lambda([IsBack] { return IsBack() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; }) ]
            + SOverlay::Slot()
            [ SNew(SPillowMenuGlyph).Glyph(EMenuGlyph::Back).Tint_Lambda(IconInk).Size(27.0f)
                .Visibility_Lambda([IsBack] { return IsBack() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; }) ]
        ];
    }
    else if (Glyph != EMenuGlyph::None)
    {
        Content->AddSlot().AutoWidth().VAlign(VAlign_Center)
        [
            SNew(SBox).Padding(FMargin(0, 0, bMini && Control == EPillowControl::Close ? 0 : 10, 0))
            .Visibility_Lambda([WeakSession = Session, Control]
            {
                return Control == EPillowControl::Drowsy && WeakSession.IsValid() && !WeakSession->IsDrowsy()
                    && WeakSession->IsControlSelected(EPillowControl::TimerOff) ? EVisibility::Collapsed : EVisibility::HitTestInvisible;
            })
            [ SNew(SPillowMenuGlyph).Glyph(Glyph).Tint_Lambda(IconInk).Size(bSkyEvent || (bMini && Control == EPillowControl::Close) ? 32.0f : 26.0f) ]
        ];
    }
    if (!bMini || Control != EPillowControl::Close)
    {
        Content->AddSlot().AutoWidth().VAlign(VAlign_Center)
        [
            SNew(STextBlock).Text_Lambda([this, Control] { return GetControlLabel(Control); })
            .Font(Font(TextSize, bEmphasize)).ColorAndOpacity_Lambda(GetInk)
        ];
    }
    if (!bTab && Control != EPillowControl::Timer && Control != EPillowControl::Companion)
    {
        Content->AddSlot().AutoWidth().VAlign(VAlign_Center)
        [
            SNew(SBox).Padding(FMargin(8, 0, 0, 0))
            .Visibility_Lambda([IsSelected] { return IsSelected() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
            [ SNew(SPillowMenuGlyph).Glyph(EMenuGlyph::Check).Tint(FSlateColor(Accent)).Size(21.0f) ]
        ];
    }
    if (bPace)
    {
        const FText Description = Control == EPillowControl::PaceNatural
            ? LOCTEXT("NaturalDetail", "她会张望，偶尔邀你坐下\n安静一会儿就去休息")
            : Control == EPillowControl::PaceGradual
                ? LOCTEXT("GradualDetail", "静静看书，或侧身躺下\n慢慢闭上眼睛")
                : LOCTEXT("QuietDetail", "不主动上床或发出邀请\n仍会回应你的触碰");
        return SNew(SBorder).BorderImage_Lambda(GetBrush).Padding(0)
            .HAlign(HAlign_Center).VAlign(VAlign_Center)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
                [ Content ]
                + SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
                [ SNew(STextBlock).Text(Description).Justification(ETextJustify::Center).Font(Font(18)).ColorAndOpacity(Ink) ]
            ];
    }
    return SNew(SBorder).BorderImage_Lambda(GetBrush).Padding(0)
        .HAlign(HAlign_Center).VAlign(VAlign_Center)
        [ Content ];
}

TSharedRef<SWidget> SPillowStarsPanel::MakeSceneTile(const FPillowNightProgram& Program) const
{
    static const FSlateRoundedBoxBrush Rim(FLinearColor::Transparent, 13.0f, FLinearColor(FColor(192, 217, 236, 66)), 1.0f);
    static const FSlateRoundedBoxBrush Selected(FLinearColor::Transparent, 13.0f, Accent, 3.0f);
    static const FSlateRoundedBoxBrush Focus(FLinearColor(FColor(197, 235, 243, 28)), 13.0f, Ink, 2.0f);
    static const FSlateRoundedBoxBrush Press(FLinearColor(FColor(2, 10, 20, 85)), 13.0f, Accent, 3.0f);
    const EPillowControl Control = Program.SceneControl;
    const auto IsChosen = [WeakSession = Session, Control]
    {
        return WeakSession.IsValid() && WeakSession->IsControlSelected(Control);
    };
    return SNew(SOverlay)
        + SOverlay::Slot()
        [ SNew(SImage).Image(NightArt[Program.Art].Get()) ]
        + SOverlay::Slot().VAlign(VAlign_Bottom).HAlign(HAlign_Left).Padding(14, 0, 0, 6)
        [
            SNew(STextBlock).Text(GetControlLabel(Control)).Font(Font(21, true))
            .ColorAndOpacity_Lambda([IsChosen]() -> FSlateColor { return IsChosen() ? Accent : Ink; })
        ]
        + SOverlay::Slot().VAlign(VAlign_Bottom).HAlign(HAlign_Right).Padding(0, 0, 14, 11)
        [
            SNew(SPillowMenuGlyph).Glyph(EMenuGlyph::Check).Tint(FSlateColor(Accent)).Size(23.0f)
            .Visibility_Lambda([IsChosen] { return IsChosen() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
        ]
        + SOverlay::Slot()
        [
            SNew(SBorder).Padding(0).BorderImage_Lambda([WeakSession = Session, Control, IsChosen]() -> const FSlateBrush*
            {
                if (const auto* Pawn = WeakSession.Get())
                {
                    if (Pawn->IsControlPressed(Control)) { return &Press; }
                    if (Pawn->IsControlHovered(Control)) { return &Focus; }
                }
                return IsChosen() ? &Selected : &Rim;
            })
        ];
}

TSharedRef<SWidget> SPillowStarsPanel::MakeSlider(const FPillowControlBounds& Bounds) const
{
    return SNew(SPillowSliderTrack).Session(Session).Control(Bounds.Control);
}

TSharedRef<SWidget> SPillowStarsPanel::MakeProgramTile(const FPillowNightProgram& Program, bool bPlaying) const
{
    static const FSlateRoundedBoxBrush DurationPill(FLinearColor(FColor(10, 17, 28, 207)), 18.0f);
    static const FSlateRoundedBoxBrush Focus(FLinearColor(FColor(210, 239, 255, 11)), 23.0f, Accent, 3.0f);
    static const FSlateRoundedBoxBrush Press(FLinearColor(FColor(5, 14, 23, 92)), 23.0f, Ink, 3.0f);
    static const FSlateRoundedBoxBrush Outline(FLinearColor::Transparent, 23.0f,
        FLinearColor(FColor(195, 219, 240, 48)), 1.0f);
    const FText Duration = FText::Format(LOCTEXT("ProgramMinutes", "{0} 分钟"), Program.Minutes);
    return SNew(SOverlay)
        + SOverlay::Slot()
        [ SNew(SImage).Image(NightArt[Program.Art].Get()) ]
        + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0, 12, 13, 0)
        [
            SNew(SBorder).BorderImage(&DurationPill).Padding(FMargin(12, 3))
            .Visibility_Lambda([WeakSession = Session]
            {
                return WeakSession.IsValid() && WeakSession->IsTimeHidden() ? EVisibility::Collapsed : EVisibility::HitTestInvisible;
            })
            [
                SNew(STextBlock).Font(Font(17, true)).ColorAndOpacity(Ink)
                .Text_Lambda([WeakSession = Session, bPlaying, Duration]
                {
                    const APillowStarsPawn* Pawn = WeakSession.Get();
                    if (bPlaying && Pawn)
                    {
                        return Pawn->IsControlSelected(EPillowControl::TimerOff) ? LOCTEXT("Forever", "不定时")
                            : FText::Format(LOCTEXT("Remaining", "剩余 {0}"), Pawn->GetTimerLabel());
                    }
                    return Duration;
                })
            ]
        ]
        + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(19, 0, 6, 14)
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight()
            [
                SNew(STextBlock).Font(Font(26, true, 12)).ColorAndOpacity(Ink)
                .Text_Lambda([WeakSession = Session, bPlaying, Name = Program.Name]
                {
                    const auto* Current = bPlaying && WeakSession.IsValid() ? WeakSession->GetNightProgram() : nullptr;
                    return Current ? Current->Name : Name;
                })
            ]
            + SVerticalBox::Slot().AutoHeight().Padding(0, 1, 0, 0)
            [
                SNew(STextBlock).Text(bPlaying ? LOCTEXT("Playing", "正在播放") : Program.Description)
                .Font(Font(18)).ColorAndOpacity(FLinearColor(FColor::FromHex(TEXT("B0C3D7"))))
            ]
        ]
        + SOverlay::Slot()
        [
            SNew(SBorder).Padding(0).BorderImage_Lambda([WeakSession = Session, Control = Program.Control, bPlaying]() -> const FSlateBrush*
            {
                if (!bPlaying && WeakSession.IsValid())
                {
                    if (WeakSession->IsControlPressed(Control)) { return &Press; }
                    if (WeakSession->IsControlHovered(Control)) { return &Focus; }
                }
                return &Outline;
            })
        ];
}

void SPillowStarsPanel::AddTonight(const TSharedRef<SCanvas>& Canvas)
{
    const auto IsPlaying = [WeakSession = Session]
    {
        const APillowStarsPawn* Pawn = WeakSession.Get();
        return Pawn && Pawn->GetPanelPage() == EPillowPanelPage::Tonight && Pawn->GetNightProgram();
    };
    for (const auto& Rect : PillowPanelLayout::Controls)
    {
        if (const auto* Program = FPillowNightProgram::Find(Rect.Control))
        {
            NightArt[Program->Art] = PillowStarsNightArt::MakeBrush(Program->Art);
            Canvas->AddSlot().Position(FVector2D(46, Rect.Y)).Size(FVector2D(Rect.Width, Rect.Height))
            [
                SNew(SBox).Visibility_Lambda([IsPlaying, WeakSession = Session, Program]
                {
                    return IsPlaying() && WeakSession->GetNightProgram()->Art == Program->Art
                        ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
                })
                [ MakeProgramTile(*Program, true) ]
            ];
        }
    }
    Canvas->AddSlot().Position(FVector2D(46, 102)).Size(FVector2D(758, 37))
    [
        SNew(SHorizontalBox)
        .Visibility_Lambda([WeakSession = Session]
        {
            return WeakSession.IsValid() && WeakSession->GetPanelPage() == EPillowPanelPage::Tonight
                ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
        })
        + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
        [
            SNew(STextBlock).Font(Font(21, true)).ColorAndOpacity(Ink)
            .Text_Lambda([IsPlaying] { return IsPlaying() ? LOCTEXT("Now", "今晚的声景") : LOCTEXT("Pick", "今晚，想怎样放松？"); })
        ]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [
            SNew(STextBlock).Font(Font(17)).ColorAndOpacity(SecondaryInk)
            .Text_Lambda([IsPlaying, WeakSession = Session]
            {
                if (!IsPlaying())
                {
                    return FText::GetEmpty();
                }
                return WeakSession->IsControlSelected(EPillowControl::TimerOff) ? LOCTEXT("EndByHand", "点「晚安」结束")
                    : LOCTEXT("Soften", "先收暗光效，再淡出声音");
            })
        ]
    ];
    Canvas->AddSlot().Position(FVector2D(392, 145)).Size(FVector2D(642, 108))
    [
        SNew(SVerticalBox)
        .Visibility_Lambda([IsPlaying] { return IsPlaying() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(STextBlock).Font(Font(26, true)).ColorAndOpacity(Ink)
            .Text_Lambda([WeakSession = Session] { return WeakSession.IsValid() ? WeakSession->GetNightStage() : FText::GetEmpty(); })
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
        [
            SNew(STextBlock).Font(Font(20)).ColorAndOpacity(SecondaryInk)
            .Text_Lambda([WeakSession = Session] { return WeakSession.IsValid() ? WeakSession->GetNightDetail() : FText::GetEmpty(); })
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0, 14, 0, 0)
        [
            SNew(SBox).HeightOverride(5)
            .Visibility_Lambda([WeakSession = Session]
            {
                return WeakSession.IsValid() && (WeakSession->IsTimeHidden() || WeakSession->IsControlSelected(EPillowControl::TimerOff))
                    ? EVisibility::Collapsed : EVisibility::HitTestInvisible;
            })
            [
                SNew(SOverlay)
                + SOverlay::Slot()
                [ SNew(SBorder).Padding(0).BorderImage(&Divider) ]
                + SOverlay::Slot().HAlign(HAlign_Left)
                [
                    SNew(SBox).WidthOverride_Lambda([WeakSession = Session]
                    {
                        return FOptionalSize(WeakSession.IsValid() ? 642.0f * WeakSession->GetNightProgress() : 0.0f);
                    })
                    [ SNew(SBorder).Padding(0).BorderImage(&SliderFill) ]
                ]
            ]
        ]
    ];
}

void SPillowStarsPanel::AddRoutines(const TSharedRef<SCanvas>& Canvas)
{
    static const FSlateRoundedBoxBrush Placeholder(FLinearColor(FColor(49, 58, 72, 100)), 8.0f,
        FLinearColor(FColor(187, 215, 245, 38)), 1.0f);
    const TSharedRef<SCanvas> Page = SNew(SCanvas)
        .Visibility_Lambda([WeakSession = Session]
        {
            return WeakSession.IsValid() && WeakSession->GetPanelPage() == EPillowPanelPage::Routines
                ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
        });
    Canvas->AddSlot().Position(FVector2D::ZeroVector).Size(PillowPanelLayout::Size)[ Page ];
    Page->AddSlot().Position(FVector2D(46, 98)).Size(FVector2D(708, 49))
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [ SNew(STextBlock).Text(GetControlLabel(EPillowControl::OpenRoutines)).Font(Font(21, true)).ColorAndOpacity(Ink) ]
        + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(28, 0, 0, 0)
        [
            SNew(STextBlock).Font(Font(18)).ColorAndOpacity(IndicationInk)
            .Text_Lambda([WeakSession = Session]
            {
                return WeakSession.IsValid() ? WeakSession->GetRoutineFeedback() : FText::GetEmpty();
            })
        ]
    ];
    for (int32 Index = 0; Index < FPillowRoutine::Count; ++Index)
    {
        const int32 Y = PillowPanelLayout::RoutineRowY(Index);
        const auto GetArt = [WeakSession = Session, Index]
        {
            return WeakSession.IsValid() ? WeakSession->GetRoutineArt(Index) : INDEX_NONE;
        };
        Page->AddSlot().Position(FVector2D(46, Y)).Size(FVector2D(94, 60))
        [
            SNew(SOverlay)
            + SOverlay::Slot()
            [
                SNew(SImage).Image_Lambda([this, GetArt]() -> const FSlateBrush*
                {
                    const int32 Art = GetArt();
                    return Art == INDEX_NONE ? static_cast<const FSlateBrush*>(&Placeholder) : NightArt[Art].Get();
                })
            ]
            + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
            [
                SNew(SPillowMenuGlyph).Glyph(EMenuGlyph::Bookmark).Tint(FSlateColor(SecondaryInk)).Size(24.0f)
                .Visibility_Lambda([GetArt] { return GetArt() == INDEX_NONE ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
            ]
        ];
        Page->AddSlot().Position(FVector2D(158, Y)).Size(FVector2D(458, 60))
        [
            SNew(SBox).VAlign(VAlign_Center)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(STextBlock).Font(Font(19, true)).ColorAndOpacity(Ink)
                    .Text_Lambda([WeakSession = Session, Index]
                    {
                        return WeakSession.IsValid() ? WeakSession->GetRoutineName(Index) : FText::GetEmpty();
                    })
                ]
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(STextBlock).Font(Font(17)).ColorAndOpacity(SecondaryInk)
                    .Text_Lambda([WeakSession = Session, Index]
                    {
                        return WeakSession.IsValid() ? WeakSession->GetRoutineDetail(Index) : FText::GetEmpty();
                    })
                ]
            ]
        ];
    }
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

    TSharedRef<SCanvas> Canvas = SNew(SCanvas);
    using namespace PillowPanelLayout;
    Canvas->AddSlot().Position(Window.Position).Size(Window.Size)
    [ SNew(SPillowWindowGlass) ];
    Canvas->AddSlot().Position(Navigation.Position).Size(Navigation.Size)
    [ SNew(SPillowWindowGlass).Navigation(true) ];
    Canvas->AddSlot().Position(FVector2D(43, 37)).Size(FVector2D(34, 36))
    [ SNew(SPillowMenuGlyph).Glyph(EMenuGlyph::Star).Tint(FSlateColor(IndicationInk)).Size(31.0f) ];
    Canvas->AddSlot().Position(FVector2D(89, 31)).Size(FVector2D(296, 47))
    [
        SNew(STextBlock).Text(LOCTEXT("WindowTitle", "枕边星窗")).Font(Font(30, true, 18)).ColorAndOpacity(Ink)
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
    // Collapse each inactive subtree once, before Slate visits its labels, tiles and controls.
    TMap<EPillowPanelPage, TSharedRef<SCanvas>> Pages;
    const auto LayerFor = [&](EPillowPanelPage Page)
    {
        if (const auto* Existing = Pages.Find(Page)) { return *Existing; }
        TSharedRef<SCanvas> Layer = SNew(SCanvas)
            .Visibility_Lambda([PageVisibility, Page] { return PageVisibility(Page); });
        Canvas->AddSlot().Position(FVector2D::ZeroVector).Size(Size) [ Layer ];
        Pages.Add(Page, Layer);
        return Layer;
    };
    AddTonight(LayerFor(EPillowPanelPage::Tonight));
    AddRoutines(LayerFor(EPillowPanelPage::Routines));
    AddSettings(LayerFor(EPillowPanelPage::Settings));
    const auto AddSectionLabel = [&](double X, EPillowPanelPage Page, const FText& Text)
    {
        Canvas->AddSlot().Position(FVector2D(X, Page == EPillowPanelPage::Scene ? 100 : 105)).Size(FVector2D(214, 36))
        [
            SNew(STextBlock).Text(Text).Font(Font(20, false, 14)).ColorAndOpacity(SecondaryInk)
            .Visibility_Lambda([PageVisibility, Page] { return PageVisibility(Page); })
        ];
    };
    Canvas->AddSlot().Position(FVector2D(46, 100)).Size(FVector2D(558, 36))
    [
        SNew(STextBlock).Font(Font(20, false, 14)).ColorAndOpacity(SecondaryInk)
        .Visibility_Lambda([PageVisibility] { return PageVisibility(EPillowPanelPage::Scene); })
        .Text_Lambda([WeakSession = Session]
        {
            return WeakSession.IsValid() && WeakSession->GetSliderValue(EPillowControl::SkyLevel) == 0.0f
                ? LOCTEXT("LightsOff", "光效已关闭 · 向右滑动调亮")
                : LOCTEXT("Environment", "画面 · 不换声音");
        })
    ];
    AddSectionLabel(650, EPillowPanelPage::Scene, LOCTEXT("SkyEvents", "星空特效"));
    AddSectionLabel(46, EPillowPanelPage::Audio, LOCTEXT("Mix", "底音 · 可叠加"));
    AddSectionLabel(347, EPillowPanelPage::Audio, LOCTEXT("NatureSounds", "自然声 · 单选"));
    Canvas->AddSlot().Position(FVector2D(46, 105)).Size(FVector2D(988, 45))
    [
        SNew(SHorizontalBox)
        .Visibility_Lambda([PageVisibility] { return PageVisibility(EPillowPanelPage::Timer); })
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [ SNew(STextBlock).Text(LOCTEXT("SleepTimer", "睡眠定时")).Font(Font(24, true)).ColorAndOpacity(Ink) ]
        + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).HAlign(HAlign_Right)
        [
            SNew(STextBlock).Font(Font(22, true)).ColorAndOpacity(Accent)
            .Text_Lambda([WeakSession = Session] { return WeakSession.IsValid() ? WeakSession->GetTimerSummary() : FText::GetEmpty(); })
        ]
    ];
    const auto CompanionHeading = [WeakSession = Session]
    {
        const auto* Pawn = WeakSession.Get();
        return Pawn && (Pawn->GetPanelPage() == EPillowPanelPage::Companion
            || Pawn->GetPanelPage() == EPillowPanelPage::CompanionPreferences)
            ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
    };
    Canvas->AddSlot().Position(FVector2D(46, 97)).Size(FVector2D(988, 46))
    [
        SNew(SHorizontalBox).Visibility_Lambda(CompanionHeading)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [
            SNew(STextBlock).Font(Font(21, true)).ColorAndOpacity(Ink)
            .Text_Lambda([WeakSession = Session]
            {
                const APillowStarsPawn* Pawn = WeakSession.Get();
                if (Pawn && Pawn->IsPlacingCompanion())
                {
                    return Pawn->IsMeasuringBed() ? LOCTEXT("MarkBed", "标记床面") : LOCTEXT("PickSeat", "选择位置");
                }
                if (Pawn && Pawn->GetPanelPage() == EPillowPanelPage::CompanionPreferences)
                {
                    return LOCTEXT("Pace", "陪伴节奏");
                }
                if (Pawn && Pawn->IsChoosingGuest())
                {
                    return Pawn->HasGuest() ? LOCTEXT("ManageGuest", "管理同伴") : LOCTEXT("ChooseGuest", "邀请同伴");
                }
                return Pawn && Pawn->HasAvatarChoices() && Pawn->IsCompanionOn()
                    ? LOCTEXT("SelectMain", "选择主角") : LOCTEXT("Avatar", "陪伴角色");
            })
        ]
        + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).HAlign(HAlign_Right)
        [
            SNew(STextBlock).Font(Font(18)).ColorAndOpacity(IndicationInk)
            .Text_Lambda([this, WeakSession = Session]
            {
                const APillowStarsPawn* Pawn = WeakSession.Get();
                if (!Pawn || Pawn->IsPlacingCompanion()) { return FText::GetEmpty(); }
                if (Pawn->IsChoosingGuest())
                {
                    return FText::Format(LOCTEXT("MainName", "主角 · {0}"), GetControlLabel(Pawn->GetMainAvatar()));
                }
                const FText Feedback = Pawn->GetCompanionPreferenceFeedback();
                if (!Feedback.IsEmpty()) { return Feedback; }
                if (Pawn->GetPanelPage() == EPillowPanelPage::Companion && Pawn->HasGuest())
                {
                    return FText::Format(LOCTEXT("GuestName", "同伴 · {0}   ·   {1}"),
                        GetControlLabel(Pawn->GetGuestAvatar()), Pawn->GetCompanionPaceLabel());
                }
                return Pawn->GetPanelPage() == EPillowPanelPage::CompanionPreferences
                    ? LOCTEXT("RestSurface", "确认床面后，她才能躺下") : Pawn->GetCompanionPaceLabel();
            })
        ]
    ];
    const auto HintLeft = [WeakSession = Session] { return WeakSession.IsValid() && WeakSession->HasAvatarChoices() ? 382 : 46; };
    Canvas->AddSlot().Position_Lambda([HintLeft] { return FVector2D(HintLeft(), 294); })
        .Size_Lambda([HintLeft] { return FVector2D(698 - HintLeft(), 62); })
    [
        SNew(SBox).VAlign(VAlign_Center).HAlign(HAlign_Center)
        .Visibility_Lambda([PageVisibility] { return PageVisibility(EPillowPanelPage::CompanionPreferences); })
        [
            SNew(STextBlock).Font(Font(17)).ColorAndOpacity(SecondaryInk).Justification(ETextJustify::Center)
            .Text_Lambda([WeakSession = Session]
            {
                const APillowStarsPawn* Pawn = WeakSession.Get();
                if (!Pawn) { return FText::GetEmpty(); }
                if (Pawn->HasAvatarChoices() && Pawn->IsControlHovered(EPillowControl::RememberAvatar))
                {
                    return Pawn->IsControlSelected(EPillowControl::RememberAvatar)
                        ? LOCTEXT("RecallAvatar", "下次默认选中她\n仍需手动召唤")
                        : LOCTEXT("DefaultAvatar", "下次预选维多利亚\n仍需手动召唤");
                }
                if (!Pawn->IsControlSelected(EPillowControl::CompanionASMR))
                {
                    return LOCTEXT("ASMRdisabled", "近耳声已关闭\n她仍会用动作回应");
                }
                if (Pawn->GetSliderValue(EPillowControl::VolumeSlider) == 0.0f)
                {
                    return LOCTEXT("ASMRmasterMuted", "膝枕、靠肩或贴脸时触发\n总音量已静音");
                }
                if (Pawn->GetSliderValue(EPillowControl::CompanionLevel) == 0.0f)
                {
                    return LOCTEXT("ASMRlayerMuted", "膝枕、靠肩或贴脸时触发\n「陪伴音效」已静音");
                }
                return LOCTEXT("ASMRhelp", "膝枕、靠肩或贴脸时触发\n音量跟随「陪伴音效」");
            })
        ]
    ];
    // A single installed avatar is information, not an inactive button.
    Canvas->AddSlot().Position(FVector2D(46, 146)).Size(FVector2D(988, 74))
    [
        SNew(SHorizontalBox).Visibility_Lambda([WeakSession = Session, PageVisibility]
        {
            const APillowStarsPawn* Pawn = WeakSession.Get();
            return Pawn && !Pawn->HasAvatarChoices() && !Pawn->IsPlacingCompanion()
                ? PageVisibility(EPillowPanelPage::Companion) : EVisibility::Collapsed;
        })
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [ SNew(SPillowMenuGlyph).Glyph(EMenuGlyph::Heart).Tint(FSlateColor(Accent)).Size(36.0f) ]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0)
        [ SNew(STextBlock).Font(Font(27, true)).ColorAndOpacity(Ink).Text(GetControlLabel(EPillowControl::AvatarVictoria)) ]
    ];
    Canvas->AddSlot().Position(FVector2D(624, 105)).Size(FVector2D(410, 36))
    [
        SNew(STextBlock).Font(Font(21)).ColorAndOpacity(IndicationInk).Justification(ETextJustify::Right)
        .Visibility_Lambda([PageVisibility] { return PageVisibility(EPillowPanelPage::Audio); })
        .Text_Lambda([WeakSession = Session] { return WeakSession.IsValid() ? WeakSession->GetAudioStatus() : FText::GetEmpty(); })
    ];
    const auto TimerEditor = LayerFor(EPillowPanelPage::CustomTimer);
    TimerEditor->AddSlot().Position(FVector2D(46, 105)).Size(FVector2D(988, 45))
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [ SNew(STextBlock).Text(LOCTEXT("CustomTimerTitle", "自定义定时")).Font(Font(24, true)).ColorAndOpacity(Ink) ]
        + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).HAlign(HAlign_Right)
        [ SNew(STextBlock).Text(LOCTEXT("TimerEffect", "先调暗光效，再减弱声音")).Font(Font(21)).ColorAndOpacity(SecondaryInk) ]
    ];
    TimerEditor->AddSlot().Position(FVector2D(FadeSlider.X + TrackInset, FadeSlider.Y + 41)).Size(FVector2D(440, 40))
    [
        SNew(STextBlock).Font(Font(19)).ColorAndOpacity(SecondaryInk)
        .Visibility_Lambda([WeakSession = Session]
        {
            return WeakSession.IsValid() && !WeakSession->IsControlVisible(EPillowControl::TimerFade)
                ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
        })
        .Text(LOCTEXT("ShortTimerHint", "定时 3 分钟起可调整渐暗时长"))
    ];

    const auto AddSectionLine = [&](double X, EPillowPanelPage Page)
    {
        Canvas->AddSlot().Position(FVector2D(X, 111)).Size(FVector2D(1.5, 228))
        [
            SNew(SBorder).BorderImage(&Divider).Padding(0)
            .Visibility_Lambda([PageVisibility, Page] { return PageVisibility(Page); })
        ];
    };
    AddSectionLine(315, EPillowPanelPage::Settings);
    AddSectionLine(627, EPillowPanelPage::Scene);
    AddSectionLine(323, EPillowPanelPage::Audio);

    Canvas->AddSlot().Position(FVector2D(60, 305)).Size(FVector2D(530, 42))
    [
        SNew(STextBlock).Font(Font(20)).ColorAndOpacity(SecondaryInk)
        .Visibility_Lambda([PageVisibility] { return PageVisibility(EPillowPanelPage::Mixer); })
        .Text_Lambda([WeakSession = Session] { return WeakSession.IsValid() ? WeakSession->GetMixerStatus() : FText::GetEmpty(); })
    ];
    Canvas->AddSlot().Position(FVector2D(46, 281)).Size(FVector2D(988, 1.5))
    [
        SNew(SBorder).BorderImage(&Divider).Padding(0)
        .Visibility_Lambda([PageVisibility] { return PageVisibility(EPillowPanelPage::Mixer); })
    ];

    const auto AddSliderLabel = [&](const FPillowControlBounds& Bounds, FText Label)
    {
        const EPillowControl Control = Bounds.Control;
        const bool bMixer = IsMixerSlider(Control);
        const bool bTimer = Control == EPillowControl::TimerDuration || Control == EPillowControl::TimerFade;
        TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
        if (Control == EPillowControl::SkyLevel)
        {
            Row->SetVisibility(TAttribute<EVisibility>::CreateLambda([PageVisibility] { return PageVisibility(EPillowPanelPage::Scene); }));
        }
        if (bMixer)
        {
            Row->SetVisibility(TAttribute<EVisibility>::CreateLambda([PageVisibility] { return PageVisibility(EPillowPanelPage::Mixer); }));
            const FLinearColor Tint = Control == EPillowControl::RainLevel ? FLinearColor(FColor::FromHex(TEXT("75C9FF")))
                : Control == EPillowControl::NoiseLevel ? FLinearColor(FColor::FromHex(TEXT("C5B6FF")))
                : Control == EPillowControl::CompanionLevel ? IndicationInk : Accent;
            Row->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)
            [ SNew(SPillowMenuGlyph).Glyph(GetGlyph(Control)).Tint(FSlateColor(Tint)).Size(27.0f) ];
        }
        Row->AddSlot().FillWidth(1).VAlign(VAlign_Center)
        [
            SNew(STextBlock).Font(Font(21, bMixer || bTimer)).ColorAndOpacity(bMixer || bTimer ? Ink : SecondaryInk)
            .Text_Lambda([this, Control, Label]
            {
                if (Control == EPillowControl::NatureLevel && Session.IsValid())
                {
                    return GetControlLabel(Session->GetNatureChoice());
                }
                if (Control == EPillowControl::CompanionLevel && Session.IsValid() && !Session->IsCompanionOn())
                {
                    return LOCTEXT("UnplacedCompanion", "陪伴音效 · 未召唤");
                }
                return Label;
            })
        ];
        Row->AddSlot().AutoWidth().VAlign(VAlign_Center)
        [
            SNew(STextBlock).Font(Font(22, true)).ColorAndOpacity(bTimer ? Accent : Ink)
                .Text_Lambda([WeakSession = Session, Control, bTimer]
                {
                    const APillowStarsPawn* Pawn = WeakSession.Get();
                    if (!Pawn)
                    {
                        return FText::GetEmpty();
                    }
                    if (bTimer) { return Pawn->GetTimerSetting(Control); }
                    const float Value = Pawn->GetSliderValue(Control);
                    if (Value == 0.0f && PillowPanelLayout::IsMixerSlider(Control))
                    {
                        return Control == EPillowControl::CompanionLevel ? LOCTEXT("Silenced", "静音") : LOCTEXT("Off", "关闭");
                    }
                    static const FNumberFormattingOptions WholePercent =
                        FNumberFormattingOptions().SetMaximumFractionalDigits(0);
                    return FText::AsPercent(Value, &WholePercent);
                })
        ];
        (bTimer ? TimerEditor : Canvas)->AddSlot().Position(FVector2D(Bounds.X + TrackInset, Bounds.Y + 1))
            .Size(FVector2D(Bounds.Width - 2 * TrackInset, 36))[ Row ];
    };
    AddSliderLabel(DurationSlider, LOCTEXT("TimerDuration", "定时时长"));
    AddSliderLabel(FadeSlider, LOCTEXT("TimerFade", "开始渐暗"));
    AddSliderLabel(SkySlider, LOCTEXT("SkyLevel", "光效亮度"));
    AddSliderLabel(BrightnessSlider, LOCTEXT("RoomTransparency", "房间透视"));
    AddSliderLabel(VolumeSlider, LOCTEXT("VolumeControl", "总音量"));
    for (const auto& Slider : MixerSliders)
    {
        const EPillowControl Control = Slider.Control;
        AddSliderLabel(Slider, Control == EPillowControl::CompanionLevel ? LOCTEXT("CompanionMix", "陪伴音效")
            : GetControlLabel(Control == EPillowControl::RainLevel ? EPillowControl::Rain : EPillowControl::Noise));
    }

    for (const FPillowControlBounds& Bounds : Controls)
    {
        const EPillowControl Control = Bounds.Control;
        if (Control == EPillowControl::ExpandPanel) { continue; }
        const auto Page = GetControlPage(Control);
        const auto Parent = Page ? LayerFor(*Page) : Canvas;
        const bool bMinuteStep = Control == EPillowControl::MinuteLess || Control == EPillowControl::MinuteMore;
        const auto Button = SNew(SBox).Visibility_Lambda([WeakSession = Session, Control, bMinuteStep]
        {
            const APillowStarsPawn* Pawn = WeakSession.Get();
            if (bMinuteStep) { return EVisibility::HitTestInvisible; }
            return Pawn && Pawn->IsControlVisible(Control) ? EVisibility::Visible : EVisibility::Collapsed;
        })
        [ PillowPanelLayout::IsSlider(Control) ? MakeSlider(Bounds) : MakeControl(Control) ];
        if (bMinuteStep)
        {
            // Keep the pair aligned at the endpoints. The panel ray skips the disabled step.
            Button->SetEnabled(TAttribute<bool>::CreateLambda([WeakSession = Session, Control]
            {
                return WeakSession.IsValid() && WeakSession->IsControlVisible(Control);
            }));
        }
        if (HasVariableBounds(Control))
        {
            const auto Resolve = [WeakSession = Session, Bounds]
            {
                const APillowStarsPawn* Pawn = WeakSession.Get();
                return Pawn ? Pawn->GetPanelBounds(Bounds) : Bounds;
            };
            Parent->AddSlot()
            .Position_Lambda([Resolve] { const auto Rect = Resolve(); return FVector2D(Rect.X, Rect.Y); })
            .Size_Lambda([Resolve] { const auto Rect = Resolve(); return FVector2D(Rect.Width, Rect.Height); })
            [ Button ];
        }
        else
        {
            Parent->AddSlot().Position(FVector2D(Bounds.X, Bounds.Y)).Size(FVector2D(Bounds.Width, Bounds.Height))
            [ Button ];
        }
    }

    Canvas->AddSlot().Position_Lambda([WeakSession = Session]
    {
        return FVector2D(46, WeakSession.IsValid() && WeakSession->IsPlacingCompanion() ? 158 : 306);
    }).Size(FVector2D(988, 56))
    [
        SNew(SBox).VAlign(VAlign_Center)
        .Visibility_Lambda([PageVisibility] { return PageVisibility(EPillowPanelPage::Companion); })
        [
            SNew(STextBlock).Font(Font(22))
            .ColorAndOpacity_Lambda([WeakSession = Session]() -> FSlateColor
            {
                return WeakSession.IsValid() && !WeakSession->GetGuestFeedback().IsEmpty() ? DestructiveInk : IndicationInk;
            })
            .Text_Lambda([WeakSession = Session]
            {
                const APillowStarsPawn* Pawn = WeakSession.Get();
                if (!Pawn)
                {
                    return FText::GetEmpty();
                }
                const FText Hint = Pawn->GetCompanionPlacementHint();
                if (!Hint.IsEmpty())
                {
                    return Hint;
                }
                if (Pawn->HasGuest())
                {
                    return LOCTEXT("TalkPair", "点击主角选择动作，点击同伴打招呼");
                }
                if (Pawn->IsCompanionOn())
                {
                    return Pawn->IsCompanionLying() || Pawn->IsDrowsy()
                        ? LOCTEXT("Talk", "点击角色，选择互动动作")
                        : LOCTEXT("Respond", "收起面板后，面向她挥挥手，或轻轻点两下头。点击她也能互动");
                }
                return Pawn->HasAvatarChoices() ? LOCTEXT("PickCompanion", "选择角色后点击召唤，也可以先选床沿")
                    : LOCTEXT("SummonHint", "点击召唤，或选择床沿指定她坐的位置");
            })
        ]
    ];

    TSharedRef<SCanvas> Mini = SNew(SCanvas);
    Mini->AddSlot().Position(MiniWindow.Position).Size(MiniWindow.Size)
    [ SNew(SPillowWindowGlass).Mini(true) ];
    Mini->AddSlot().Position(FVector2D(192, 151)).Size(FVector2D(36, 40))
    [ SNew(SPillowMenuGlyph).Glyph(EMenuGlyph::Moon).Tint(FSlateColor(Amber)).Size(31.0f) ];
    Mini->AddSlot().Position(FVector2D(240, 149)).Size(FVector2D(210, 44))
    [
        SNew(STextBlock).Font(Font(25, true)).ColorAndOpacity(SoftInk)
        .Text_Lambda([WeakSession = Session] { return WeakSession.IsValid() ? WeakSession->GetMiniTitle() : FText::GetEmpty(); })
    ];
    Mini->AddSlot().Position(FVector2D(192, 216)).Size(FVector2D(696, 1.5))
    [ SNew(SBorder).BorderImage(&Divider).Padding(0) ];
    Mini->AddSlot().Position(FVector2D(198, 240)).Size(FVector2D(108, 42))
    [ SNew(STextBlock).Text(LOCTEXT("MiniVolume", "总音量")).Font(Font(22)).ColorAndOpacity(SoftInk) ];
    for (const auto& Rect : MiniControls)
    {
        Mini->AddSlot().Position(FVector2D(Rect.X, Rect.Y)).Size(FVector2D(Rect.Width, Rect.Height))
        [ PillowPanelLayout::IsSlider(Rect.Control) ? MakeSlider(Rect) : MakeControl(Rect.Control, true) ];
    }
    const auto ShowMini = [WeakSession = Session] { return WeakSession.IsValid() && WeakSession->IsMiniPanel(); };
    ChildSlot
    [
        SNew(SBox).WidthOverride(Size.X).HeightOverride(Size.Y)
        [
            SNew(SOverlay)
            + SOverlay::Slot()
            [ SNew(SBox).Visibility_Lambda([ShowMini] { return ShowMini() ? EVisibility::Collapsed : EVisibility::Visible; }) [ Canvas ] ]
            + SOverlay::Slot()
            [ SNew(SBox).Visibility_Lambda([ShowMini] { return ShowMini() ? EVisibility::Visible : EVisibility::Collapsed; }) [ Mini ] ]
        ]
    ];
}

#undef LOCTEXT_NAMESPACE
