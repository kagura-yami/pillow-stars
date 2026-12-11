#include "PillowStarsPanel.h"

#include "PillowStarsGameMode.h"
#include "Brushes/SlateNoResource.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/SlateFontInfo.h"
#include "Misc/Paths.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCanvas.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PillowStarsPanel"

namespace
{
const FLinearColor Ink(FColor::FromHex(TEXT("EBECF1")));
const FLinearColor SecondaryInk(FColor::FromHex(TEXT("AFB4C3")));
const FLinearColor WarmInk(FColor::FromHex(TEXT("F2D7B6")));
const FLinearColor OnPrimary(FColor::FromHex(TEXT("251E19")));
const FSlateRoundedBoxBrush Surface(FLinearColor(FColor::FromHex(TEXT("171920"))), 24.0f);
const FSlateRoundedBoxBrush Divider(FLinearColor(FColor::FromHex(TEXT("30333F"))), 1.0f);
const FSlateRoundedBoxBrush ControlSurface(FLinearColor(FColor::FromHex(TEXT("242731"))), 11.0f);
const FSlateRoundedBoxBrush Hover(FLinearColor(FColor::FromHex(TEXT("373B48"))), 11.0f);
const FSlateRoundedBoxBrush Down(FLinearColor(FColor::FromHex(TEXT("49404B"))), 11.0f);
const FSlateRoundedBoxBrush Choice(FLinearColor(FColor::FromHex(TEXT("46382F"))), 11.0f);
const FSlateRoundedBoxBrush ChoiceHover(FLinearColor(FColor::FromHex(TEXT("544337"))), 11.0f);
const FSlateRoundedBoxBrush Primary(FLinearColor(FColor::FromHex(TEXT("D0AD88"))), 11.0f);
const FSlateRoundedBoxBrush PrimaryHover(FLinearColor(FColor::FromHex(TEXT("EACEAB"))), 11.0f);
const FSlateRoundedBoxBrush PrimaryDown(FLinearColor(FColor::FromHex(TEXT("B89372"))), 11.0f);
const FSlateRoundedBoxBrush Grip(FLinearColor(FColor::FromHex(TEXT("A6ABBA"))), 2.0f);
const FSlateRoundedBoxBrush SliderTrack(FLinearColor(FColor::FromHex(TEXT("505563"))), 4.0f);
const FSlateRoundedBoxBrush SliderFill(FLinearColor(FColor::FromHex(TEXT("C09975"))), 4.0f);
const FSlateRoundedBoxBrush SliderThumb(FLinearColor(FColor::FromHex(TEXT("E8CAAA"))), 10.0f);
const FSlateRoundedBoxBrush ActiveThumb(FLinearColor(FColor::FromHex(TEXT("FAE4CB"))), 10.0f);
const FSlateNoResource Empty;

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
    const bool bTab = Control == EPillowControl::PageScene || Control == EPillowControl::PageAudio
        || Control == EPillowControl::PageCompanion;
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
        if (Pawn && Pawn->IsControlSelected(Control))
        {
            return Pawn->IsControlHovered(Control) ? &ChoiceHover : &Choice;
        }
        if (Pawn && Pawn->IsControlHovered(Control))
        {
            return &Hover;
        }
        return bTab || Control == EPillowControl::Close ? static_cast<const FSlateBrush*>(&Empty) : &ControlSurface;
    };

    if (Control == EPillowControl::Move)
    {
        return SNew(SBorder).BorderImage_Lambda(GetBrush).Padding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 13, 0)
            [
                SNew(SBox).WidthOverride(29).HeightOverride(4)
                [ SNew(SBorder).BorderImage(&Grip).Padding(0) ]
            ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
            [
                SNew(STextBlock).Text(GetControlLabel(Control)).Font(Font(21)).ColorAndOpacity(SecondaryInk)
            ]
        ];
    }

    return SNew(SBorder).BorderImage_Lambda(GetBrush).Padding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)
    [
        SNew(STextBlock)
        .Text_Lambda([this, Control] { return GetControlLabel(Control); })
        .Font(Font(bTab ? 24 : 26))
        .ColorAndOpacity_Lambda([WeakSession = Session, Control, bTab]() -> FSlateColor
        {
            if (const APillowStarsPawn* Pawn = WeakSession.Get())
            {
                if (UsesPrimaryStyle(*Pawn, Control))
                {
                    return OnPrimary;
                }
                if (Pawn->IsControlSelected(Control))
                {
                    return WarmInk;
                }
            }
            return bTab || Control == EPillowControl::Close ? SecondaryInk : Ink;
        })
    ];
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
    constexpr double TrackY = 46.0;
    constexpr double TrackHeight = 7.0;
    constexpr double ThumbSize = 19.0;
    const double TrackWidth = Bounds.Width - 2.0 * TrackX;

    TSharedRef<SCanvas> Slider = SNew(SCanvas);
    Slider->AddSlot().Position(FVector2D(TrackX, 2)).Size(FVector2D(TrackWidth, 35))
    [
        SNew(STextBlock).Font(Font(24)).ColorAndOpacity(Ink)
        .Text_Lambda([WeakSession, Control]
        {
            const APillowStarsPawn* Pawn = WeakSession.Get();
            if (!Pawn)
            {
                return FText::GetEmpty();
            }
            return Control == EPillowControl::BrightnessSlider ? Pawn->GetBrightnessLabel() : Pawn->GetVolumeLabel();
        })
    ];
    Slider->AddSlot().Position(FVector2D(TrackX, TrackY)).Size(FVector2D(TrackWidth, TrackHeight))
    [ SNew(SBorder).BorderImage(&SliderTrack).Padding(0) ];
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

    TSharedRef<SCanvas> Canvas = SNew(SCanvas);
    Canvas->AddSlot().Position(FVector2D::ZeroVector).Size(PillowPanelLayout::Size)
    [ SNew(SBorder).BorderImage(&Surface).Padding(0) ];
    for (const int32 Y : {81, 301})
    {
        Canvas->AddSlot().Position(FVector2D(26, Y)).Size(FVector2D(1028, 2))
        [ SNew(SBorder).BorderImage(&Divider).Padding(0) ];
    }
    Canvas->AddSlot().Position(FVector2D(266, 99)).Size(FVector2D(2, 144))
    [
        SNew(SBorder).BorderImage(&Divider).Padding(0)
        .Visibility_Lambda([WeakSession = Session]
        {
            const APillowStarsPawn* Pawn = WeakSession.Get();
            return Pawn && Pawn->GetPanelPage() == EPillowPanelPage::Audio ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
        })
    ];

    for (const FPillowControlBounds& Bounds : PillowPanelLayout::Controls)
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

    Canvas->AddSlot().Position(FVector2D(29, 258)).Size(FVector2D(462, 38))
    [
        SNew(STextBlock).Font(Font(22)).ColorAndOpacity(WarmInk).Visibility(EVisibility::HitTestInvisible)
        .Text_Lambda([WeakSession = Session]
        {
            const APillowStarsPawn* Pawn = WeakSession.Get();
            return Pawn && Pawn->GetPanelPage() == EPillowPanelPage::Companion
                ? Pawn->GetCompanionPlacementHint() : FText::GetEmpty();
        })
    ];

    ChildSlot
    [
        SNew(SBox).WidthOverride(PillowPanelLayout::Size.X).HeightOverride(PillowPanelLayout::Size.Y)
        [ Canvas ]
    ];
}

#undef LOCTEXT_NAMESPACE
