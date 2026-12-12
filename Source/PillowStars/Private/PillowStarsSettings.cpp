#include "PillowStarsGameMode.h"

#include "PillowStarsVersion.h"
#include "Components/WidgetComponent.h"
#include "HAL/PlatformProcess.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"

#define LOCTEXT_NAMESPACE "PillowStarsSettings"

namespace
{
constexpr const TCHAR* PanelSettingsSection = TEXT("PillowStars.Panel");
constexpr const TCHAR* FollowPanelKey = TEXT("FollowView");
constexpr const TCHAR* HideTimeKey = TEXT("HideTime");

bool CanUsePanelPreferences()
{
    // Desktop automation exercises the switch without changing anyone's saved choice.
    return GConfig && !GGameUserSettingsIni.IsEmpty() && !GIsAutomationTesting && !FApp::IsUnattended();
}
}

void APillowStarsPawn::ReadPanelPreferences()
{
    if (CanUsePanelPreferences())
    {
        GConfig->GetBool(PanelSettingsSection, FollowPanelKey, bFollowPanel, GGameUserSettingsIni);
        GConfig->GetBool(PanelSettingsSection, HideTimeKey, bHideTime, GGameUserSettingsIni);
    }
}

void APillowStarsPawn::ActivateSettings(EPillowControl Control)
{
    if (!IsControlVisible(Control)) { return; }

    SettingsFeedback = FText::GetEmpty();
    switch (Control)
    {
    case EPillowControl::Settings:
        // This is a temporary layer. Returning also restores an open timer picker.
        SettingsSection = IsInSettings() ? EPillowControl::None : EPillowControl::SettingsGeneral;
        SettingsDocument = EPillowControl::Terms;
        break;
    case EPillowControl::SettingsGeneral:
    case EPillowControl::SettingsAbout:
    case EPillowControl::SettingsUpdates:
    case EPillowControl::SettingsPrivacy:
        SettingsSection = Control;
        break;
    case EPillowControl::Terms:
    case EPillowControl::Privacy:
    case EPillowControl::Credits:
        SettingsDocument = Control;
        break;
    case EPillowControl::FollowView:
        bFollowPanel = !bFollowPanel;
        if (bFollowPanel)
        {
            // Rebase on the current view so turning while pinned cannot throw the panel offscreen.
            Recenter();
        }
        if (CanUsePanelPreferences())
        {
            GConfig->SetBool(PanelSettingsSection, FollowPanelKey, bFollowPanel, GGameUserSettingsIni);
            GConfig->Flush(false, GGameUserSettingsIni);
        }
        break;
    case EPillowControl::HideTime:
        bHideTime = !bHideTime;
        if (CanUsePanelPreferences())
        {
            GConfig->SetBool(PanelSettingsSection, HideTimeKey, bHideTime, GGameUserSettingsIni);
            GConfig->Flush(false, GGameUserSettingsIni);
        }
        break;
    case EPillowControl::ResetPanel:
        RestorePanelSizeAndPosition();
        SettingsFeedback = LOCTEXT("Restored", "已回中并恢复大小");
        break;
    case EPillowControl::OpenRelease:
        {
            // Only hand the fixed HTTPS destination to the OS. No background requests or embedded credentials.
            const TCHAR* Url = PillowStarsVersion::ReleaseUrl();
            FString Error;
            const bool bLaunch = !FApp::IsUnattended() && !GIsAutomationTesting && FPlatformProcess::CanLaunchURL(Url);
            if (bLaunch) { FPlatformProcess::LaunchURL(Url, nullptr, &Error); }
            SettingsFeedback = bLaunch && Error.IsEmpty()
                ? LOCTEXT("RequestedBrowser", "已请求打开浏览器。\n也可在电脑访问上方网址。")
                : LOCTEXT("BrowserUnavailable", "无法打开浏览器。\n请在电脑访问上方网址。");
        }
        break;
    default: return;
    }
    Panel->RequestRenderUpdate();
}

#undef LOCTEXT_NAMESPACE
