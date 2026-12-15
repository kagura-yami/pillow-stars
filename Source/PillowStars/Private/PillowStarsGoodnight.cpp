#include "PillowStarsGoodnight.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/SlateFontInfo.h"
#include "Misc/Paths.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PillowStarsGoodnight"

namespace
{
    const FSlateRoundedBoxBrush Card(FLinearColor(FColor::FromHex(TEXT("202127"))), 16.0f);
    const FLinearColor TextColor(FColor::FromHex(TEXT("CBBEAF")));
}

UPillowStarsGoodnight::UPillowStarsGoodnight(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    SetWidgetSpace(EWidgetSpace::World);
    SetBlendMode(EWidgetBlendMode::Transparent);
    SetDrawSize(FVector2D(380.0, 72.0));
    SetRelativeScale3D(FVector(0.085));
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetManuallyRedraw(true);
    SetVisibility(false);
}

void UPillowStarsGoodnight::Build()
{
    const TSharedRef<const FCompositeFont> Font = MakeShared<FStandaloneCompositeFont>(TEXT("Pillow Sans"),
        FPaths::ProjectContentDir() / TEXT("Fonts/PillowSans.otf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    SetSlateWidget(
        SNew(SBorder)
        .BorderImage(&Card)
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Center)
        .Padding(FMargin(20.0f, 0.0f))
        .Visibility(EVisibility::HitTestInvisible)
        [
            SNew(STextBlock)
            .Text(LOCTEXT("RemoveHeadset", "晚安，可以摘下头显"))
            .Font(FSlateFontInfo(Font, 29.0f))
            .ColorAndOpacity(TextColor)
        ]
    );
    SetTickMode(ETickMode::Disabled);
}

void UPillowStarsGoodnight::SetHintVisible(bool bShow)
{
    SetVisibility(bShow);
    if (bShow)
    {
        RequestRenderUpdate();
    }
    else
    {
        SetComponentTickEnabled(false);
    }
}

#undef LOCTEXT_NAMESPACE
