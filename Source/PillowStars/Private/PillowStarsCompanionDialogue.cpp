#include "PillowStarsCompanionDialogue.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/SlateFontInfo.h"
#include "Math/RotationMatrix.h"
#include "Misc/Paths.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SCanvas.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PillowStarsCompanionDialogue"

namespace
{
const FVector2D CanvasSize(486.0, 234.0);
// The vacant space between the choices is centered on the face.
const FVector2D HeadPivot(0.5, 176.0 / 234.0);
const FLinearColor BubbleText(FColor::FromHex(TEXT("F0E2D1")));
const FLinearColor ActiveText(FColor::FromHex(TEXT("FFF2DA")));
const FLinearColor DismissText(FColor::FromHex(TEXT("B8AEC0")));
const FSlateRoundedBoxBrush Bubble(FLinearColor(FColor::FromHex(TEXT("282530"))), 29.0f,
    FLinearColor(FColor::FromHex(TEXT("756272"))), 1.4f);
const FSlateRoundedBoxBrush HoverBubble(FLinearColor(FColor::FromHex(TEXT("55424A"))), 29.0f,
    FLinearColor(FColor::FromHex(TEXT("D9AD8F"))), 2.0f);
const FSlateRoundedBoxBrush CloseBubble(FLinearColor(FColor::FromHex(TEXT("25232C"))), 21.0f,
    FLinearColor(FColor::FromHex(TEXT("5A5162"))), 1.3f);
const FSlateRoundedBoxBrush HoverClose(FLinearColor(FColor::FromHex(TEXT("55424A"))), 21.0f,
    FLinearColor(FColor::FromHex(TEXT("D9AD8F"))), 2.0f);
const FSlateRoundedBoxBrush ReplyBubble(FLinearColor(FColor::FromHex(TEXT("302831"))), 29.0f,
    FLinearColor(FColor::FromHex(TEXT("A27C79"))), 1.5f);

struct FChoice
{
    EPillowCompanionDirective Directive;
    FVector2D Position;
    FVector2D Size;

    bool Contains(const FVector2D& Pixel) const
    {
        return Pixel.X >= Position.X && Pixel.X < Position.X + Size.X
            && Pixel.Y >= Position.Y && Pixel.Y < Position.Y + Size.Y;
    }
};

const FChoice Choices[] = {
    {EPillowCompanionDirective::Sit, {65, 18}, {158, 58}},
    {EPillowCompanionDirective::Greet, {263, 18}, {158, 58}},
    {EPillowCompanionDirective::LieDown, {8, 92}, {153, 58}},
    {EPillowCompanionDirective::ChangePose, {322, 92}, {156, 58}},
    {EPillowCompanionDirective::Dismiss, {415, 171}, {42, 42}},
};

FText Label(EPillowCompanionDirective Directive)
{
    switch (Directive)
    {
    case EPillowCompanionDirective::Sit: return LOCTEXT("Sit", "坐一会");
    case EPillowCompanionDirective::LieDown: return LOCTEXT("LieDown", "一起躺");
    case EPillowCompanionDirective::ChangePose: return LOCTEXT("ChangePose", "换个睡姿");
    case EPillowCompanionDirective::Greet: return LOCTEXT("Greet", "打招呼");
    case EPillowCompanionDirective::Dismiss: return LOCTEXT("Dismiss", "×");
    default: return FText::GetEmpty();
    }
}

FText Acknowledge(EPillowCompanionDirective Directive)
{
    switch (Directive)
    {
    case EPillowCompanionDirective::Sit: return LOCTEXT("SitReply", "好，陪你坐一会儿");
    case EPillowCompanionDirective::LieDown: return LOCTEXT("LieDownReply", "嗯，一起躺会儿");
    case EPillowCompanionDirective::ChangePose: return LOCTEXT("ChangePoseReply", "我换个舒服的姿势");
    case EPillowCompanionDirective::Greet: return LOCTEXT("GreetReply", "嗨，晚上好");
    default: return FText::GetEmpty();
    }
}
}

UPillowStarsCompanionDialogue::UPillowStarsCompanionDialogue(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    SetWidgetSpace(EWidgetSpace::World);
    SetBlendMode(EWidgetBlendMode::Masked);
    SetBackgroundColor(FLinearColor::Transparent);
    SetDrawSize(CanvasSize);
    SetPivot(HeadPivot);
    SetRelativeScale3D(FVector(0.105));
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetManuallyRedraw(true);
    SetTickWhenOffscreen(true);
    SetVisibility(false);
}

void UPillowStarsCompanionDialogue::Build()
{
    const TSharedRef<const FCompositeFont> Font = MakeShared<FStandaloneCompositeFont>(TEXT("Pillow Sans"),
        FPaths::ProjectContentDir() / TEXT("Fonts/PillowSans.otf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    const TWeakObjectPtr<UPillowStarsCompanionDialogue> WeakThis(this);
    const TSharedRef<SCanvas> Canvas = SNew(SCanvas).Visibility(EVisibility::HitTestInvisible);
    for (const FChoice& Choice : Choices)
    {
        const EPillowCompanionDirective Command = Choice.Directive;
        const bool bClose = Command == EPillowCompanionDirective::Dismiss;
        Canvas->AddSlot().Position(Choice.Position).Size(Choice.Size)
        [
            SNew(SBorder)
            .Visibility_Lambda([WeakThis]
            {
                return WeakThis.IsValid() && WeakThis->HasChoices() ? EVisibility::HitTestInvisible : EVisibility::Hidden;
            })
            .BorderImage_Lambda([WeakThis, Command, bClose]() -> const FSlateBrush*
            {
                const bool bHovered = WeakThis.IsValid() && WeakThis->Hovered == Command;
                if (bClose)
                {
                    return bHovered ? &HoverClose : &CloseBubble;
                }
                return bHovered ? &HoverBubble : &Bubble;
            })
            .Padding(0)
            .HAlign(HAlign_Center)
            .VAlign(VAlign_Center)
            [
                SNew(STextBlock)
                .Text(Label(Command))
                .Font(FSlateFontInfo(Font, bClose ? 24 : 26))
                .ColorAndOpacity_Lambda([WeakThis, Command, bClose]() -> FSlateColor
                {
                    return WeakThis.IsValid() && WeakThis->Hovered == Command ? ActiveText : bClose ? DismissText : BubbleText;
                })
            ]
        ];
    }

    Canvas->AddSlot().Position(FVector2D(103, 19)).Size(FVector2D(280, 56))
    [
        SNew(SBorder)
        .Visibility_Lambda([WeakThis]
        {
            return WeakThis.IsValid() && WeakThis->HasMessage() ? EVisibility::HitTestInvisible : EVisibility::Hidden;
        })
        .BorderImage(&ReplyBubble)
        .Padding(0)
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Center)
        [
            SNew(STextBlock)
            .Text_Lambda([WeakThis] { return WeakThis.IsValid() ? WeakThis->Reply : FText::GetEmpty(); })
            .Font(FSlateFontInfo(Font, 24))
            .ColorAndOpacity(BubbleText)
        ]
    ];
    SetSlateWidget(Canvas);
}

void UPillowStarsCompanionDialogue::Open()
{
    Display = EDisplay::Choices;
    Hovered = EPillowCompanionDirective::None;
    RequestRenderUpdate();
}

void UPillowStarsCompanionDialogue::Dismiss()
{
    Display = EDisplay::Hidden;
    Hovered = EPillowCompanionDirective::None;
    bAnchored = false;
    SetVisibility(false);
}

void UPillowStarsCompanionDialogue::Respond(EPillowCompanionDirective Command, bool bAccepted)
{
    if (Command == EPillowCompanionDirective::Dismiss || Command == EPillowCompanionDirective::None)
    {
        Dismiss();
        return;
    }
    Reply = bAccepted ? Acknowledge(Command) : LOCTEXT("UnavailableReply", "现在不方便这样做");
    ReplySeconds = 2.6f;
    Display = EDisplay::Reply;
    Hovered = EPillowCompanionDirective::None;
    RequestRenderUpdate();
}

void UPillowStarsCompanionDialogue::Say(const FText& Message)
{
    if (Display == EDisplay::Hidden && !Message.IsEmpty())
    {
        Reply = Message;
        ReplySeconds = 3.4f;
        Display = EDisplay::Ambient;
        RequestRenderUpdate();
    }
}

bool UPillowStarsCompanionDialogue::HasChoices() const
{
    return Display == EDisplay::Choices;
}

bool UPillowStarsCompanionDialogue::IsConversing() const
{
    return HasChoices() || Display == EDisplay::Reply;
}

bool UPillowStarsCompanionDialogue::HasMessage() const
{
    return Display == EDisplay::Reply || Display == EDisplay::Ambient;
}

void UPillowStarsCompanionDialogue::Advance(float DeltaSeconds, const FVector& WorldHead, const FVector& Viewer, bool bTrackingValid)
{
    if (Display == EDisplay::Hidden)
    {
        return;
    }
    if (!bTrackingValid || WorldHead.ContainsNaN() || Viewer.ContainsNaN()
        || FVector::DistSquared(WorldHead, Viewer) < FMath::Square(12.0))
    {
        SetVisibility(false);
        Hovered = EPillowCompanionDirective::None;
        bAnchored = false;
        return;
    }
    if (HasMessage())
    {
        ReplySeconds -= DeltaSeconds;
        if (ReplySeconds <= 0.0f)
        {
            Dismiss();
            return;
        }
    }

    const bool bReanchor = !bAnchored || FVector::DistSquared(HeadAnchor, WorldHead) > FMath::Square(55.0);
    HeadAnchor = bReanchor ? WorldHead : FMath::VInterpTo(HeadAnchor, WorldHead, DeltaSeconds, 15.0);
    const FVector Facing = (Viewer - HeadAnchor).GetSafeNormal();
    FVector Right = FVector::CrossProduct(FVector::UpVector, Facing);
    if (Right.SizeSquared() < 0.0225)
    {
        // Hold the last roll while viewing a lying companion almost from directly overhead.
        const FVector PreviousRight = bReanchor ? FVector::RightVector : GetRightVector();
        Right = FVector::VectorPlaneProject(PreviousRight, Facing);
    }
    const FQuat DesiredRotation = FRotationMatrix::MakeFromXY(Facing, Right).ToQuat();
    const FQuat Rotation = bReanchor ? DesiredRotation : FMath::QInterpTo(GetComponentQuat(), DesiredRotation, DeltaSeconds, 15.0);
    const double Scale = FMath::Clamp(FVector::Dist(Viewer, HeadAnchor) * 0.00063, 0.080, 0.142);
    const bool bMessage = HasMessage();
    const FVector MessageLift = bMessage ? Rotation.GetUpVector() * (96.0 * Scale) : FVector::ZeroVector;
    SetWorldTransform(FTransform(Rotation, HeadAnchor + Facing * (bMessage ? 13.0 : 7.0) + MessageLift, FVector(Scale)));
    bAnchored = true;
    if (!IsVisible())
    {
        SetVisibility(true);
        RequestRenderUpdate();
    }
}

EPillowCompanionDirective UPillowStarsCompanionDialogue::HitTest(const FVector& RayOrigin, const FVector& RayDirection, FVector& OutPoint) const
{
    if (!HasChoices() || !IsVisible())
    {
        return EPillowCompanionDirective::None;
    }
    const FTransform& Transform = GetComponentTransform();
    const FVector Normal = Transform.GetUnitAxis(EAxis::X);
    const FVector Direction = RayDirection.GetSafeNormal();
    const double Facing = FVector::DotProduct(Direction, Normal);
    if (Facing >= -0.001)
    {
        return EPillowCompanionDirective::None;
    }
    const double Distance = FVector::DotProduct(Transform.GetLocation() - RayOrigin, Normal) / Facing;
    if (!(Distance >= 0.0 && Distance <= 420.0))
    {
        return EPillowCompanionDirective::None;
    }
    const FVector Point = RayOrigin + Direction * Distance;
    const FVector Local = Transform.InverseTransformPosition(Point);
    const FVector2D Pixel = FVector2D(-Local.Y, -Local.Z) + CanvasSize * HeadPivot;
    for (const FChoice& Choice : Choices)
    {
        if (Choice.Contains(Pixel))
        {
            OutPoint = Point;
            return Choice.Directive;
        }
    }
    return EPillowCompanionDirective::None;
}

void UPillowStarsCompanionDialogue::SetHovered(EPillowCompanionDirective Directive)
{
    if (Hovered != Directive)
    {
        Hovered = Directive;
        RequestRenderUpdate();
    }
}

#undef LOCTEXT_NAMESPACE
