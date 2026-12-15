#if WITH_DEV_AUTOMATION_TESTS

#include "PillowStarsEvening.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPillowStarsEveningTest, "PillowStars.Companion.Evening",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FPillowStarsEveningTest::RunTest(const FString& Parameters)
{
    using EAction = EPillowEveningAction;
    FPillowEvening Evening;
    FPillowEveningContext Room;
    Room.Scene = EPillowScene::Stars;
    Room.bHasGuest = true;
    // Stop at the first beat to leave delayed responses pending.
    auto WaitForBeat = [&](int32 Tenths) -> TOptional<FPillowEveningBeat>
    {
        for (int32 Frame = 0; Frame < Tenths; ++Frame)
        {
            auto Beat = Evening.Advance(0.1f, Room);
            if (Beat.IsSet())
            {
                return Beat;
            }
        }
        return {};
    };

    Evening.Reset(67);
    const auto Star = WaitForBeat(45);
    if (!TestTrue(TEXT("One companion notices the stars"), Star.IsSet() && Star->Action == EAction::LookUp
        && !Star->Message.IsEmpty()))
    {
        return false;
    }
    Room.bGuestBusy = Star->bGuest;
    Room.bPrimaryBusy = !Star->bGuest;
    TestFalse(TEXT("The other companion takes time to notice"), WaitForBeat(10).IsSet());
    const auto Follows = WaitForBeat(15);
    TestTrue(TEXT("They look up together without repeating the line"), Follows.IsSet()
        && Star->bGuest != Follows->bGuest && Follows->Action == EAction::LookUp && Follows->Message.IsEmpty());
    Room.bGuestBusy = Room.bPrimaryBusy = false;
    const auto Walk = WaitForBeat(140);
    TestTrue(TEXT("The guest independently moves on after stargazing"), Walk.IsSet()
        && Walk->bGuest && Walk->Action == EAction::Stroll && Walk->Message.IsEmpty());

    for (EPillowScene Scene : { EPillowScene::Rain, EPillowScene::Moon, EPillowScene::Embers,
        EPillowScene::Fireflies, EPillowScene::Night })
    {
        Room.Scene = Scene;
        Evening.Reset(41);
        const auto First = WaitForBeat(45);
        const auto Second = WaitForBeat(25);
        const EAction Expected = Scene == EPillowScene::Rain ? EAction::Nod
            : Scene == EPillowScene::Moon ? EAction::LookUp
            : Scene == EPillowScene::Embers ? EAction::Smile : EAction::WatchGlow;
        TestTrue(TEXT("A scene prompts different speakers and a nonverbal answer"),
            First.IsSet() && Second.IsSet() && !First->Message.IsEmpty() && Second->Message.IsEmpty()
            && First->bGuest != Second->bGuest && (Scene == EPillowScene::Night
                ? First->Action == EAction::LookAtFriend : Second->Action == Expected));
    }

    Room.Scene = EPillowScene::Stars;
    Evening.Reset(5);
    WaitForBeat(45);
    Room.Scene = EPillowScene::Rain;
    TestFalse(TEXT("Changing the scene cancels the sky response"), WaitForBeat(20).IsSet());
    const auto Rain = WaitForBeat(25);
    TestTrue(TEXT("Scene switches respect the line cooldown"),
        Rain.IsSet() && Rain->Action == EAction::Listen && Rain->Message.IsEmpty());

    Evening.Reset(67);
    WaitForBeat(45);
    Room.bQuiet = true;
    TestFalse(TEXT("User interaction and quiet time suppress the pending reply"), WaitForBeat(300).IsSet());
    Room.bQuiet = false;
    TestFalse(TEXT("No overdue events on resume"), WaitForBeat(20).IsSet());
    Room.bReading = true;
    const auto Book = WaitForBeat(25);
    TestTrue(TEXT("Only the guest peeks at the book"), Book.IsSet() && Book->bGuest
        && Book->Action == EAction::LookAtFriend && Book->Message.IsEmpty());
    Room.bReading = false;
    Room.bYawning = true;
    const auto Drowsy = WaitForBeat(25);
    TestTrue(TEXT("The guest acknowledges a yawn from the sleep routine"), Drowsy.IsSet()
        && Drowsy->bGuest && Drowsy->Action == EAction::Nod && Drowsy->Message.IsEmpty());
    Room.bSleeping = true;
    Room.bYawning = false;
    const auto Sleep = WaitForBeat(25);
    TestTrue(TEXT("A silent glance as the other falls asleep"), Sleep.IsSet() && Sleep->bGuest
        && Sleep->Action == EAction::LookAtFriend && Sleep->Message.IsEmpty());
    TestFalse(TEXT("Nothing disturbs the sleeper afterwards"), WaitForBeat(1800).IsSet());

    Evening.Reset(23);
    Room.bSleeping = false;
    WaitForBeat(45);
    Room.bHasGuest = false;
    Room.bSeated = false;
    TestFalse(TEXT("Dismissing the guest cancels the response"), WaitForBeat(20).IsSet());
    int32 SoloCount = 0;
    for (int32 Frame = 0; Frame < 1200; ++Frame)
    {
        if (const auto Beat = Evening.Advance(0.1f, Room))
        {
            ++SoloCount;
            TestTrue(TEXT("Standing alone never targets an absent companion or a seated pose"),
                !Beat->bGuest && Beat->Action != EAction::Stroll && Beat->Action != EAction::LookAtFriend
                && Beat->Action != EAction::Stretch && Beat->Action != EAction::Yawn && Beat->Message.IsEmpty());
        }
    }
    TestTrue(TEXT("Solo room has quiet intervals and activity"), SoloCount > 1 && SoloCount < 11);

    Room.bSeated = true;
    Room.bHasGuest = true;
    Room.Brightness = 0.12f;
    Room.bPrimaryBusy = true;
    for (int32 Frame = 0; Frame < 1200; ++Frame)
    {
        if (const auto Beat = Evening.Advance(0.1f, Room))
        {
            TestTrue(TEXT("Dim room and occupied host leave only quiet standing reactions"),
                Beat->bGuest && Beat->Action != EAction::Stroll && Beat->Action != EAction::Stretch
                && Beat->Action != EAction::Yawn && Beat->Message.IsEmpty());
        }
    }
    return true;
}

#endif
