#pragma once

#include "Math/RandomStream.h"
#include "PillowStarsBedtime.h"

enum class EPillowEveningAction : uint8
{
    LookUp,
    WatchGlow,
    Listen,
    LookAround,
    LookAtFriend,
    Smile,
    Nod,
    Stretch,
    Yawn,
    Stroll,
};

struct FPillowEveningContext
{
    EPillowControl Avatar = EPillowControl::AvatarVictoria;
    EPillowControl GuestAvatar = EPillowControl::AvatarEku;
    EPillowScene Scene = EPillowScene::Night;
    float Brightness = 1.0f;
    bool bHasGuest = false;
    bool bSeated = true;
    bool bReading = false;
    bool bSleeping = false;
    bool bYawning = false;
    bool bPrimaryBusy = false;
    bool bGuestBusy = false;
    bool bQuiet = false; // Interaction, lost tracking, guide or explicit quiet time.
};

struct FPillowEveningBeat
{
    EPillowEveningAction Action = EPillowEveningAction::LookAround;
    bool bGuest = false;
    float Duration = 0.0f;
    FText Message;
};

// Runs on active session time. An unfinished response belongs to the current
// pair and scene only. Neither waiting nor quiet time accrues a backlog.
struct FPillowEvening
{
    void Reset(int32 Seed = 0);
    TOptional<FPillowEveningBeat> Advance(float Step, const FPillowEveningContext& Context);

private:
    enum class EIntent : uint8 { Observe, Exchange, Wander, Unwind, Rest, Count };
    static constexpr int32 IntentCount = static_cast<int32>(EIntent::Count);
    FRandomStream Random;
    FPillowEveningContext Previous;
    bool bStarted = false;
    bool bNewScene = true;
    bool bFirstWalk = true;
    bool bLastGuest = false;
    double Time = 0.0;
    double NextChoice = 0.0;
    double NextLine = 0.0;
    double NextIntent[IntentCount] = {};
    uint32 SpokenScenes = 0;
    TOptional<FPillowEveningBeat> Reply;
    double ReplyAt = 0.0;

    FPillowEveningBeat MakeBeat(EPillowEveningAction Action, bool bGuest);
    void Respond(EPillowEveningAction Action, bool bGuest);
    TOptional<FPillowEveningBeat> Choose(const FPillowEveningContext& Context);
};
