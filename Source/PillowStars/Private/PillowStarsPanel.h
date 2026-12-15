#pragma once

#include "PillowStarsPanelLayout.h"
#include "Widgets/SCompoundWidget.h"

class APillowStarsPawn;
class SCanvas;
struct FPillowNightProgram;
struct FCompositeFont;
struct FSlateDynamicImageBrush;

class SPillowStarsPanel final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SPillowStarsPanel) {}
        SLATE_ARGUMENT(TWeakObjectPtr<APillowStarsPawn>, Session)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);

private:
    void AddSettings(const TSharedRef<SCanvas>& Canvas);
    void AddTonight(const TSharedRef<SCanvas>& Canvas);
    void AddRoutines(const TSharedRef<SCanvas>& Canvas);
    TSharedRef<SWidget> MakeProgramTile(const FPillowNightProgram& Program, bool bPlaying) const;
    TSharedRef<SWidget> MakeSceneTile(const FPillowNightProgram& Program) const;
    TSharedRef<SWidget> MakeControl(EPillowControl Control, bool bMini = false) const;
    TSharedRef<SWidget> MakeSlider(const FPillowControlBounds& Bounds) const;
    FText GetControlLabel(EPillowControl Control) const;
    FSlateFontInfo Font(int32 Size, bool bMedium = false, int32 LetterSpacing = 0) const;

    TWeakObjectPtr<APillowStarsPawn> Session;
    TSharedPtr<const FCompositeFont> PanelFont;
    TSharedPtr<FSlateDynamicImageBrush> NightArt[6];
};
