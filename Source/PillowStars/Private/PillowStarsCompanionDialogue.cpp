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
constexpr float ChoiceTimeout = 12.0f;
// The vacant space between the choices is centered on the face.
const FVector2D HeadPivot(0.5, 176.0 / 234.0);
const FLinearColor BubbleText(FColor::FromHex(TEXT("F6F7F5")));
const FLinearColor ActiveText(FColor::FromHex(TEXT("152921")));
const FSlateRoundedBoxBrush Bubble(FLinearColor(FColor::FromHex(TEXT("202D34"))), 29.0f,
    FLinearColor(FColor::FromHex(TEXT("72868B"))), 1.4f);
const FSlateRoundedBoxBrush HoverBubble(FLinearColor(FColor::FromHex(TEXT("CBEDD9"))), 29.0f,
    FLinearColor(FColor::FromHex(TEXT("E4F7EB"))), 2.0f);
const FSlateRoundedBoxBrush ReplyBubble(FLinearColor(FColor::FromHex(TEXT("29463D"))), 28.0f,
    FLinearColor(FColor::FromHex(TEXT("93B9AC"))), 1.5f);

struct FChoice
{
    FVector2D Position;
    FVector2D Size;
    EPillowCompanionDirective Standing;
    EPillowCompanionDirective Seated;
    EPillowCompanionDirective Reclining;

    bool Contains(const FVector2D& Pixel) const
    {
        return Pixel.X >= Position.X && Pixel.X < Position.X + Size.X
            && Pixel.Y >= Position.Y && Pixel.Y < Position.Y + Size.Y;
    }
};

// Rendering and XR ray selection use the same slots. A vacant slot passes the ray through.
using EChoice = EPillowCompanionDirective;
const FChoice Choices[] = {
    {{65, 18}, {158, 58}, EChoice::None, EChoice::LieDown, EChoice::Sit},
    {{263, 18}, {158, 58}, EChoice::Greet, EChoice::Greet, EChoice::ChangePose},
    {{8, 92}, {153, 58}, EChoice::None, EChoice::ChangePose, EChoice::None},
    {{183, 92}, {120, 58}, EChoice::None, EChoice::Lap, EChoice::None},
    {{360, 92}, {58, 58}, EChoice::Dismiss, EChoice::Dismiss, EChoice::Dismiss},
};

FText Label(EPillowCompanionDirective Directive)
{
    switch (Directive)
    {
    case EPillowCompanionDirective::Sit: return LOCTEXT("Sit", "坐一会");
    case EPillowCompanionDirective::LieDown: return LOCTEXT("LieDown", "一起躺");
    case EPillowCompanionDirective::ChangePose: return LOCTEXT("ChangePose", "换个睡姿");
    case EPillowCompanionDirective::Greet: return LOCTEXT("Greet", "打招呼");
    case EPillowCompanionDirective::Lap: return LOCTEXT("Lap", "膝枕");
    case EPillowCompanionDirective::Dismiss: return LOCTEXT("Dismiss", "×");
    default: return FText::GetEmpty();
    }
}

struct FDialogueReply
{
    FText Text;
    EPillowCompanionLine Cue;
};

FDialogueReply Acknowledge(EPillowCompanionDirective Directive, bool bAccepted)
{
    using ELine = EPillowCompanionLine;
    if (!bAccepted) { return {LOCTEXT("UnavailableReply", "现在不方便这样做"), ELine::Unavailable}; }
    switch (Directive)
    {
    case EPillowCompanionDirective::Sit: return {LOCTEXT("SitReply", "好，陪你坐一会儿"), ELine::Sit};
    case EPillowCompanionDirective::LieDown: return {LOCTEXT("LieDownReply", "嗯，一起躺会儿"), ELine::LieDown};
    case EPillowCompanionDirective::ChangePose: return {LOCTEXT("ChangePoseReply", "我换个舒服的姿势"), ELine::ChangePose};
    case EPillowCompanionDirective::Greet: return {LOCTEXT("GreetReply", "嗨，晚上好"), ELine::Greet};
    default: return {FText::GetEmpty(), ELine::None};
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
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Choices); ++Index)
    {
        const FChoice& Choice = Choices[Index];
        const bool bClose = Choice.Seated == EPillowCompanionDirective::Dismiss;
        Canvas->AddSlot().Position(Choice.Position).Size(Choice.Size)
        [
            SNew(SBorder)
            .Visibility_Lambda([WeakThis, Index]
            {
                return WeakThis.IsValid() && WeakThis->ChoiceAt(Index) != EPillowCompanionDirective::None
                    ? EVisibility::HitTestInvisible : EVisibility::Hidden;
            })
            .BorderImage_Lambda([WeakThis, Index]() -> const FSlateBrush*
            {
                return WeakThis.IsValid() && WeakThis->Hovered == WeakThis->ChoiceAt(Index) ? &HoverBubble : &Bubble;
            })
            .Padding(0)
            .HAlign(HAlign_Center)
            .VAlign(VAlign_Center)
            [
                SNew(STextBlock)
                .Text_Lambda([WeakThis, Index]
                {
                    if (!WeakThis.IsValid())
                    {
                        return FText::GetEmpty();
                    }
                    const EPillowCompanionDirective Command = WeakThis->ChoiceAt(Index);
                    return Command == EPillowCompanionDirective::ChangePose && WeakThis->Display == EDisplay::Seated
                        ? LOCTEXT("RestOnSide", "侧躺") : Label(Command);
                })
                .Font(FSlateFontInfo(Font, bClose ? 24 : 26))
                .ColorAndOpacity_Lambda([WeakThis, Index]() -> FSlateColor
                {
                    return WeakThis.IsValid() && WeakThis->Hovered == WeakThis->ChoiceAt(Index) ? ActiveText : BubbleText;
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
    // Manual redraw alone leaves a Slate component ticking. Each render request
    // now wakes it for one draw. The pawn still updates the world anchor.
    SetTickMode(ETickMode::Disabled);
}

void UPillowStarsCompanionDialogue::Open(bool bStanding, EPillowCompanionPose Pose)
{
    Display = bStanding ? EDisplay::Standing
        : (Pose == EPillowCompanionPose::Seated ? EDisplay::Seated : EDisplay::Reclining);
    RemainingSeconds = ChoiceTimeout;
    Line = EPillowCompanionLine::Listening;
    LineAge = 0.0f;
    Hovered = EPillowCompanionDirective::None;
    if (IsVisible()) { RequestRenderUpdate(); }
}

void UPillowStarsCompanionDialogue::Dismiss()
{
    Display = EDisplay::Hidden;
    Line = EPillowCompanionLine::None;
    LineAge = 0.0f;
    Hovered = EPillowCompanionDirective::None;
    bAnchored = false;
    SetVisibility(false);
    SetComponentTickEnabled(false);
}

void UPillowStarsCompanionDialogue::Respond(EPillowCompanionDirective Command, bool bAccepted)
{
    if (Command == EPillowCompanionDirective::Dismiss || Command == EPillowCompanionDirective::None)
    {
        Dismiss();
        return;
    }
    const FDialogueReply Response = Acknowledge(Command, bAccepted);
    Reply = Response.Text;
    Line = Response.Cue;
    LineAge = 0.0f;
    RemainingSeconds = 2.6f;
    Display = EDisplay::Reply;
    Hovered = EPillowCompanionDirective::None;
    if (IsVisible()) { RequestRenderUpdate(); }
}

void UPillowStarsCompanionDialogue::Say(const FText& Message, EPillowCompanionLine Cue)
{
    if (Display == EDisplay::Hidden && !Message.IsEmpty())
    {
        Reply = Message;
        Line = Cue;
        LineAge = 0.0f;
        RemainingSeconds = 3.4f;
        Display = EDisplay::Ambient;
        if (IsVisible()) { RequestRenderUpdate(); }
    }
}

EPillowCompanionDirective UPillowStarsCompanionDialogue::ChoiceAt(int32 Index) const
{
    switch (Display)
    {
    case EDisplay::Standing: return Choices[Index].Standing;
    case EDisplay::Seated: return Choices[Index].Seated;
    case EDisplay::Reclining: return Choices[Index].Reclining;
    default: return EPillowCompanionDirective::None;
    }
}

bool UPillowStarsCompanionDialogue::HasChoices() const
{
    return Display == EDisplay::Standing || Display == EDisplay::Seated || Display == EDisplay::Reclining;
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
    // Hover extends the choice timeout but must never replay a listening gesture.
    LineAge += FMath::Max(DeltaSeconds, 0.0f);
    const bool bHasAnchor = bTrackingValid && !WorldHead.ContainsNaN() && !Viewer.ContainsNaN()
        && FVector::DistSquared(WorldHead, Viewer) >= FMath::Square(18.0);
    if (bHasAnchor && HasChoices() && Hovered != EPillowCompanionDirective::None)
    {
        RemainingSeconds = ChoiceTimeout;
    }
    else
    {
        RemainingSeconds -= DeltaSeconds;
        if (RemainingSeconds <= 0.0f)
        {
            Dismiss();
            return;
        }
    }
    if (!bHasAnchor)
    {
        SetVisibility(false);
        SetComponentTickEnabled(false);
        Hovered = EPillowCompanionDirective::None;
        bAnchored = false;
        return;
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
    const FVector Lift = Rotation.GetUpVector() * ((bMessage ? 96.0 : 42.0) * Scale);
    SetWorldTransform(FTransform(Rotation, HeadAnchor + Facing * (bMessage ? 13.0 : 7.0) + Lift, FVector(Scale)));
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
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Choices); ++Index)
    {
        const EPillowCompanionDirective Command = ChoiceAt(Index);
        if (Command != EPillowCompanionDirective::None && Choices[Index].Contains(Pixel))
        {
            OutPoint = Point;
            return Command;
        }
    }
    return EPillowCompanionDirective::None;
}

void UPillowStarsCompanionDialogue::SetHovered(EPillowCompanionDirective Directive)
{
    if (Hovered != Directive)
    {
        Hovered = Directive;
        if (IsVisible()) { RequestRenderUpdate(); }
    }
}

#undef LOCTEXT_NAMESPACE
