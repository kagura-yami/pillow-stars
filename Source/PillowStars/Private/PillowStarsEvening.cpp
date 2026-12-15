#include "PillowStarsEvening.h"

#define LOCTEXT_NAMESPACE "PillowStarsEvening"

namespace PillowEvening
{
constexpr float Dim = 0.28f;
using EAction = EPillowEveningAction;

struct FTemperament
{
    float Curiosity;
    float Sociability;
    float Restlessness;
};

FTemperament Temperament(EPillowControl Avatar)
{
    switch (Avatar)
    {
    case EPillowControl::AvatarEku:      return { 1.4f, 0.8f, 1.2f };
    case EPillowControl::AvatarLime:     return { 0.8f, 1.4f, 1.0f };
    case EPillowControl::AvatarChiffon:  return { 1.2f, 0.7f, 0.6f };
    case EPillowControl::AvatarChocolat: return { 0.9f, 1.2f, 1.5f };
    default:                            return { 1.0f, 1.0f, 0.8f };
    }
}

FText Remark(EPillowScene Scene, EPillowControl Speaker)
{
    const bool bExpressive = Temperament(Speaker).Sociability > 1.0f;
    switch (Scene)
    {
    case EPillowScene::Stars:
        return bExpressive ? LOCTEXT("BrightStar", "那颗好亮呀") : LOCTEXT("Stars", "好多星星");
    case EPillowScene::Rain:
        return bExpressive ? LOCTEXT("Listen", "听，下雨了") : LOCTEXT("Rain", "喜欢这样的雨夜");
    case EPillowScene::Moon:
        return bExpressive ? LOCTEXT("Moonlight", "月亮也没睡呢") : LOCTEXT("Moon", "月光好柔和");
    case EPillowScene::Fireflies:
        return bExpressive ? LOCTEXT("TinyLights", "看，萤火虫") : LOCTEXT("Fireflies", "一闪一闪的");
    case EPillowScene::Embers:
        return bExpressive ? LOCTEXT("Warmth", "好暖和呀") : LOCTEXT("Embers", "像小小的星火");
    default:
        return bExpressive ? LOCTEXT("NightCompany", "再待一会儿吧") : LOCTEXT("Night", "今晚好安静");
    }
}
}

void FPillowEvening::Reset(int32 Seed)
{
    *this = FPillowEvening{};
    if (Seed != 0)
    {
        Random.Initialize(Seed);
    }
    else
    {
        Random.GenerateNewSeed();
    }
}

FPillowEveningBeat FPillowEvening::MakeBeat(EPillowEveningAction Action, bool bGuest)
{
    using EAction = EPillowEveningAction;
    float Duration = Random.FRandRange(2.4f, 3.1f);
    switch (Action)
    {
    case EAction::LookUp:
    case EAction::WatchGlow:
    case EAction::Listen:
    case EAction::LookAround: Duration += 1.5f; break;
    case EAction::Nod: Duration -= 0.6f; break;
    case EAction::Stretch: Duration = 4.1f; break;
    case EAction::Yawn: Duration = 3.6f; break;
    case EAction::Stroll: Duration = 5.0f; break;
    default: break;
    }
    return { Action, bGuest, Duration, FText::GetEmpty() };
}

void FPillowEvening::Respond(EPillowEveningAction Action, bool bGuest)
{
    Reply = MakeBeat(Action, bGuest);
    ReplyAt = Time + Random.FRandRange(1.1f, 1.95f);
}

TOptional<FPillowEveningBeat> FPillowEvening::Advance(float Step, const FPillowEveningContext& Context)
{
    using namespace PillowEvening;
    if (!FMath::IsFinite(Step) || Step <= 0.0f)
    {
        return {};
    }
    if (!bStarted && Random.GetInitialSeed() == 0)
    {
        Random.GenerateNewSeed();
    }
    Time += Step;
    const bool bChangedCast = !bStarted || Previous.Avatar != Context.Avatar
        || Previous.bHasGuest != Context.bHasGuest
        || (Context.bHasGuest && Previous.GuestAvatar != Context.GuestAvatar);
    const bool bChangedScene = bChangedCast || Previous.Scene != Context.Scene;
    const bool bStartedRest = (Context.bSleeping && !Previous.bSleeping)
        || (Context.bReading && !Previous.bReading && !Context.bSleeping);
    const bool bChangedActivity = Previous.bReading != Context.bReading
        || Previous.bSleeping != Context.bSleeping || Previous.bSeated != Context.bSeated;
    const bool bYawned = !Previous.bYawning && Context.bYawning;
    const bool bJustResumed = Previous.bQuiet;
    Previous = Context;
    bStarted = true;

    if (bChangedCast)
    {
        bFirstWalk = true;
    }
    if (bChangedScene)
    {
        bNewScene = true;
    }
    if (Context.bQuiet)
    {
        Reply.Reset();
        return {};
    }
    if (bChangedScene || bChangedActivity || bJustResumed)
    {
        Reply.Reset();
        NextChoice = Time + Random.FRandRange(2.1f, 3.8f);
    }

    // One quiet glance at the book or the sleeper. A yawn can be initiated
    // by the existing bedtime routine, independently of this director.
    if (Context.bHasGuest && !Context.bGuestBusy && !bJustResumed)
    {
        if (bStartedRest || (bChangedCast && (Context.bSleeping || Context.bReading)))
        {
            Respond(EAction::LookAtFriend, true);
            NextChoice = Time + Random.FRandRange(15.0f, 23.0f);
        }
        else if (bYawned && !Context.bSleeping && !Context.bReading && !Reply.IsSet())
        {
            Respond(EAction::Nod, true);
            NextChoice = Time + Random.FRandRange(9.0f, 15.0f);
        }
    }

    if (Reply.IsSet())
    {
        const bool bUnavailable = Reply->bGuest ? Context.bGuestBusy
            : Context.bPrimaryBusy || Context.bYawning || Context.bSleeping || Context.bReading;
        if (!Context.bHasGuest || bUnavailable || Time > ReplyAt + 0.8)
        {
            Reply.Reset();
        }
        else if (Time >= ReplyAt)
        {
            const FPillowEveningBeat Beat = Reply.GetValue();
            Reply.Reset();
            return Beat;
        }
    }

    if (Context.bSleeping || Context.bYawning || Time < NextChoice || Reply.IsSet())
    {
        return {};
    }
    if (Context.bReading)
    {
        NextChoice = Time + Random.FRandRange(16.0f, 25.0f);
        if (Context.bHasGuest && !Context.bGuestBusy && Context.Brightness > Dim)
        {
            return MakeBeat(EAction::LookAround, true);
        }
        return {};
    }
    return Choose(Context);
}

TOptional<FPillowEveningBeat> FPillowEvening::Choose(const FPillowEveningContext& Context)
{
    using namespace PillowEvening;
    const bool bPrimary = !Context.bPrimaryBusy;
    const bool bGuest = Context.bHasGuest && !Context.bGuestBusy;
    const bool bPair = bPrimary && bGuest;
    const bool bDim = Context.Brightness <= Dim;
    if (!bPrimary && !bGuest)
    {
        NextChoice = Time + 0.7;
        return {};
    }

    const FTemperament Host = Temperament(Context.Avatar);
    const FTemperament Friend = Temperament(Context.GuestAvatar);
    // Pauses are part of the performance. After each choice, exclude that
    // intention for a while instead of cycling through all available poses.
    float Total = 0.0f;
    EIntent Choice = EIntent::Count;
    auto Consider = [&](EIntent Intent, float Weight)
    {
        if (Time < NextIntent[static_cast<int32>(Intent)])
        {
            return;
        }
        Total += Weight;
        if (Random.FRand() * Total < Weight)
        {
            Choice = Intent;
        }
    };
    if (bNewScene && !bDim)
    {
        Choice = Context.Scene == EPillowScene::Night && bPair ? EIntent::Exchange : EIntent::Observe;
    }
    else if (bFirstWalk && bGuest && !bDim && (Friend.Restlessness >= 1.2f || Random.FRand() < Friend.Restlessness * 0.55f))
    {
        Choice = EIntent::Wander;
    }
    else
    {
        Consider(EIntent::Observe, (bGuest ? Friend.Curiosity : Host.Curiosity) * (bDim ? 0.3f : 1.0f));
        Consider(EIntent::Unwind, 0.9f);
        if (bPair)
        {
            Consider(EIntent::Exchange, Friend.Sociability * Host.Sociability);
        }
        if (bGuest && !bDim)
        {
            Consider(EIntent::Wander, Friend.Restlessness);
        }
        if (bPrimary && Context.bSeated)
        {
            Consider(EIntent::Rest, bDim ? 2.0f : 0.65f);
        }
    }
    if (Choice == EIntent::Count)
    {
        NextChoice = Time + Random.FRandRange(3.0f, 5.0f);
        return {};
    }

    const float GuestWeight = (bLastGuest ? 0.55f : 1.35f)
        * (Choice == EIntent::Exchange ? Friend.Sociability : Friend.Curiosity);
    const float HostWeight = Choice == EIntent::Exchange ? Host.Sociability : Host.Curiosity;
    bool bGuestStarts = bGuest && (!bPrimary || Random.FRand() * (GuestWeight + HostWeight) < GuestWeight);
    EAction Action = EAction::LookAround;
    float Cooldown = 18.0f;
    switch (Choice)
    {
    case EIntent::Observe:
        if (!bDim && (Context.Scene == EPillowScene::Stars || Context.Scene == EPillowScene::Moon))
        {
            Action = EAction::LookUp;
        }
        else if (Context.Scene == EPillowScene::Rain) { Action = EAction::Listen; }
        else if (!bDim && (Context.Scene == EPillowScene::Fireflies || Context.Scene == EPillowScene::Embers))
        {
            Action = EAction::WatchGlow;
        }
        if (bPair && (bNewScene || Random.FRand() < 0.55f))
        {
            // The second companion follows a gaze, listens, or turns toward the speaker.
            const EAction Answer = Context.Scene == EPillowScene::Rain ? EAction::Nod
                : Context.Scene == EPillowScene::Embers ? EAction::Smile : Action;
            Respond(Answer, !bGuestStarts);
        }
        Cooldown = 24.0f;
        break;
    case EIntent::Exchange:
        Action = EAction::LookAtFriend;
        Respond(Random.FRand() < 0.5f ? EAction::Smile : EAction::LookAtFriend, !bGuestStarts);
        Cooldown = 27.0f;
        break;
    case EIntent::Wander:
        bFirstWalk = false;
        bGuestStarts = true;
        Action = EAction::Stroll;
        Cooldown = 42.0f / Friend.Restlessness;
        break;
    case EIntent::Rest:
        bGuestStarts = false;
        Action = bDim || Random.FRand() < 0.5f ? EAction::Yawn : EAction::Stretch;
        // Wait for the actual yawn edge. The rig can decline the gesture while
        // recovering from a previous yawn or finishing a posture shift.
        Cooldown = 52.0f;
        break;
    case EIntent::Unwind:
        Action = Random.FRand() < 0.5f ? EAction::Smile : EAction::LookAround;
        break;
    default: break;
    }

    FPillowEveningBeat Beat = MakeBeat(Action, bGuestStarts);
    const uint32 SceneBit = 1u << static_cast<uint8>(Context.Scene);
    if (bNewScene && !bDim && Time >= NextLine && !(SpokenScenes & SceneBit)
        && (bPair || !Context.bHasGuest))
    {
        Beat.Message = Remark(Context.Scene, bGuestStarts ? Context.GuestAvatar : Context.Avatar);
        SpokenScenes |= SceneBit;
        NextLine = Time + Random.FRandRange(42.0f, 57.0f);
    }
    bNewScene = false;
    bLastGuest = bGuestStarts;
    NextIntent[static_cast<int32>(Choice)] = Time + Cooldown * Random.FRandRange(0.9f, 1.25f);
    const float Pause = bDim ? Random.FRandRange(14.0f, 22.0f)
        : Context.bHasGuest ? Random.FRandRange(4.0f, 8.0f) : Random.FRandRange(10.0f, 16.0f);
    NextChoice = Time + Beat.Duration + Pause;
    return Beat;
}

#undef LOCTEXT_NAMESPACE
