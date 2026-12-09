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
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PillowStarsPanel"

namespace
{
const FLinearColor Ink(FColor::FromHex(TEXT("CFD1D5")));
const FLinearColor SecondaryInk(FColor::FromHex(TEXT("9CA1AC")));
const FLinearColor WarmInk(FColor::FromHex(TEXT("E9CDAD")));
const FSlateRoundedBoxBrush Row(FLinearColor(FColor::FromHex(TEXT("1A1C22"))), 19.0f);
const FSlateRoundedBoxBrush Handle(FLinearColor(FColor::FromHex(TEXT("262932"))), 18.0f);
const FSlateRoundedBoxBrush Hover(FLinearColor(FColor::FromHex(TEXT("313542"))), 12.0f);
const FSlateRoundedBoxBrush Down(FLinearColor(FColor::FromHex(TEXT("4B4138"))), 12.0f);
const FSlateRoundedBoxBrush Choice(FLinearColor(FColor::FromHex(TEXT("302B29"))), 12.0f);
const FSlateRoundedBoxBrush Accent(FLinearColor(FColor::FromHex(TEXT("BE9D7B"))), 2.0f);
const FSlateRoundedBoxBrush Grip(FLinearColor(FColor::FromHex(TEXT("9FA3AF"))), 2.0f);
const FSlateRoundedBoxBrush SliderTrack(FLinearColor(FColor::FromHex(TEXT("555962"))), 4.0f);
const FSlateRoundedBoxBrush SliderFill(FLinearColor(FColor::FromHex(TEXT("AE9378"))), 4.0f);
const FSlateRoundedBoxBrush SliderThumb(FLinearColor(FColor::FromHex(TEXT("E0C6A9"))), 10.0f);
const FSlateRoundedBoxBrush ActiveThumb(FLinearColor(FColor::FromHex(TEXT("FAE4CB"))), 10.0f);
const FSlateNoResource Empty;
}

FSlateFontInfo SPillowStarsPanel::Font(int32 Size) const
{
    return FSlateFontInfo(PanelFont, static_cast<float>(Size));
}

FText SPillowStarsPanel::GetControlLabel(EPillowControl Control) const
{
    switch (Control)
    {
    case EPillowControl::Move:
        if (const APillowStarsPawn* Pawn = Session.Get())
        {
            FText Hint = Pawn->GetCompanionPlacementHint();
            if (!Hint.IsEmpty())
            {
                return Hint;
            }
        }
        return LOCTEXT("Move", "按住移动");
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
                return LOCTEXT("CompanionSummoned", "已召唤");
            }
        }
        return LOCTEXT("SummonCompanion", "召唤");
    case EPillowControl::BedsidePlacement: return Session.IsValid() && Session->IsPlacingCompanion()
        ? LOCTEXT("CancelBedside", "取消") : LOCTEXT("PlaceBedside", "床侧");
    case EPillowControl::BedsideLower: return LOCTEXT("LowerBedside", "降低");
    case EPillowControl::BedsideHigher: return LOCTEXT("RaiseBedside", "升高");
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
    const auto GetBrush = [WeakSession = Session, Control]() -> const FSlateBrush*
    {
        const APillowStarsPawn* Pawn = WeakSession.Get();
        if (Pawn && Pawn->IsControlPressed(Control))
        {
            return &Down;
        }
        if (Pawn && Pawn->IsControlHovered(Control))
        {
            return &Hover;
        }
        if (Control == EPillowControl::Move)
        {
            return Pawn && Pawn->IsPlacingCompanion() ? &Choice : &Handle;
        }
        if (PillowPanelLayout::IsCompanionPoseControl(Control))
        {
            return Pawn && Pawn->IsControlSelected(Control) ? &Choice : &Handle;
        }
        return Pawn && Pawn->IsControlSelected(Control) ? static_cast<const FSlateBrush*>(&Choice) : &Empty;
    };

    if (Control == EPillowControl::Move)
    {
        return SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SBox)
            .WidthOverride_Lambda([WeakSession = Session]()
            {
                const APillowStarsPawn* Pawn = WeakSession.Get();
                return FOptionalSize(Pawn && Pawn->IsPlacingCompanion() ? 295.0f : 230.0f);
            })
            .HeightOverride(39)
            [
                SNew(SBorder).BorderImage_Lambda(GetBrush).Padding(0).HAlign(HAlign_Center).VAlign(VAlign_Center)
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 15, 0)
                    [
                        SNew(SBox).WidthOverride(31).HeightOverride(4)
                        [ SNew(SBorder).BorderImage(&Grip).Padding(0) ]
                    ]
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                    [
                        SNew(STextBlock).Text_Lambda([this, Control] { return GetControlLabel(Control); }).Font(Font(19))
                        .ColorAndOpacity_Lambda([WeakSession = Session]() -> FSlateColor
                        {
                            const APillowStarsPawn* Pawn = WeakSession.Get();
                            return Pawn && Pawn->IsPlacingCompanion() ? WarmInk : SecondaryInk;
                        })
                    ]
                ]
            ]
        ];
    }

    return SNew(SBorder).BorderImage_Lambda(GetBrush).Padding(0)
    [
        SNew(SOverlay)
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0, 0, 0, 4)
        [
            SNew(STextBlock)
            .Text_Lambda([this, Control] { return GetControlLabel(Control); })
            .Font(Font(Control == EPillowControl::Companion ? 20 : 26))
            .ColorAndOpacity_Lambda([WeakSession = Session, Control]() -> FSlateColor
            {
                const APillowStarsPawn* Pawn = WeakSession.Get();
                if (Pawn && (Pawn->IsControlSelected(Control) || Pawn->IsControlPressed(Control)))
                {
                    return WarmInk;
                }
                return Control == EPillowControl::Close ? SecondaryInk : Ink;
            })
        ]
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 7)
        [
            SNew(SBox).WidthOverride(21).HeightOverride(3)
            .Visibility_Lambda([WeakSession = Session, Control]
            {
                const APillowStarsPawn* Pawn = WeakSession.Get();
                return Pawn && Pawn->IsControlSelected(Control) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
            })
            [ SNew(SBorder).BorderImage(&Accent).Padding(0) ]
        ]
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
    Canvas->AddSlot().Position(FVector2D(16, 54)).Size(FVector2D(688, 88))
    [ SNew(SBorder).BorderImage(&Row).Padding(0) ];
    Canvas->AddSlot().Position(FVector2D(713, 54)).Size(FVector2D(351, 88))
    [ SNew(SBorder).BorderImage(&Row).Padding(0) ];
    Canvas->AddSlot().Position(FVector2D(16, 148)).Size(FVector2D(1048, 88))
    [ SNew(SBorder).BorderImage(&Row).Padding(0) ];
    for (const int32 X : {16, 363, 714})
    {
        Canvas->AddSlot().Position(FVector2D(X, 245)).Size(FVector2D(340, 82))
        [ SNew(SBorder).BorderImage(&Row).Padding(0) ];
    }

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

    ChildSlot
    [
        SNew(SBox).WidthOverride(PillowPanelLayout::Size.X).HeightOverride(PillowPanelLayout::Size.Y)
        [ Canvas ]
    ];
}

#undef LOCTEXT_NAMESPACE
