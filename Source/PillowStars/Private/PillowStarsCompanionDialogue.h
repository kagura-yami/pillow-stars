#pragma once

#include "Components/WidgetComponent.h"
#include "PillowStarsCompanionDialogue.generated.h"

enum class EPillowCompanionDirective : uint8
{
    None,
    Sit,
    LieDown,
    ChangePose,
    Greet,
    Dismiss,
};

UCLASS()
class UPillowStarsCompanionDialogue final : public UWidgetComponent
{
    GENERATED_BODY()

public:
    explicit UPillowStarsCompanionDialogue(const FObjectInitializer& ObjectInitializer);

    void Build();
    void Open();
    void Dismiss();
    void Respond(EPillowCompanionDirective Command, bool bAccepted = true);
    void Say(const FText& Message);
    void Advance(float DeltaSeconds, const FVector& WorldHead, const FVector& Viewer, bool bTrackingValid);
    bool HasChoices() const;
    bool IsConversing() const;
    EPillowCompanionDirective HitTest(const FVector& RayOrigin, const FVector& RayDirection, FVector& OutPoint) const;
    void SetHovered(EPillowCompanionDirective Directive);

private:
    enum class EDisplay : uint8 { Hidden, Choices, Reply, Ambient };

    bool HasMessage() const;

    EDisplay Display = EDisplay::Hidden;
    EPillowCompanionDirective Hovered = EPillowCompanionDirective::None;
    FText Reply;
    FVector HeadAnchor = FVector::ZeroVector;
    float ReplySeconds = 0.0f;
    bool bAnchored = false;
};
