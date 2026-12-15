#include "PillowStarsPanel.h"

#include "PillowStarsGameMode.h"
#include "PillowStarsVersion.h"
#include "Brushes/SlateDynamicImageBrush.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/SCanvas.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PillowStarsSettingsPanel"

void SPillowStarsPanel::AddSettings(const TSharedRef<SCanvas>& Canvas)
{
    const FLinearColor Title(FColor::FromHex(TEXT("F6F7F5")));
    const FLinearColor Copy(FColor::FromHex(TEXT("B5C6D7")));
    const FLinearColor Highlight(FColor::FromHex(TEXT("B2EBD7")));
    const auto Visible = [WeakSession = Session](EPillowControl Section)
    {
        const auto* Pawn = WeakSession.Get();
        return Pawn && Pawn->IsInSettings() && Pawn->IsControlSelected(Section)
            ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
    };
    const auto Label = [&](EPillowControl Section, double X, double Y, int32 Size,
        const FLinearColor& Color, const FText& Text, bool bMedium = false)
    {
        Canvas->AddSlot().Position(FVector2D(X, Y)).Size(FVector2D(1034 - X, 45))
        [
            SNew(STextBlock).Font(Font(Size, bMedium)).ColorAndOpacity(Color).Text(Text)
            .Visibility_Lambda([Visible, Section] { return Visible(Section); })
        ];
    };

    constexpr auto General = EPillowControl::SettingsGeneral;
    Label(General, 342, 110, 26, Title, LOCTEXT("Panel", "面板与睡前偏好"), true);
    Canvas->AddSlot().Position(FVector2D(342, 161)).Size(FVector2D(692, 42))
    [
        SNew(STextBlock).Font(Font(20)).ColorAndOpacity(Copy)
        .Visibility_Lambda([Visible] { return Visible(EPillowControl::SettingsGeneral); })
        .Text_Lambda([WeakSession = Session]
        {
            return WeakSession.IsValid() && WeakSession->IsControlSelected(EPillowControl::FollowView)
                ? LOCTEXT("Follows", "面板会随视角转动，拖动或调节时暂停跟随")
                : LOCTEXT("Pinned", "面板已固定，收起后重新呼出可回到眼前");
        })
    ];
    Canvas->AddSlot().Position(FVector2D(688, 306)).Size(FVector2D(346, 45))
    [
        SNew(STextBlock).Font(Font(19)).ColorAndOpacity(Highlight)
        .Visibility_Lambda([Visible] { return Visible(EPillowControl::SettingsGeneral); })
        .Text_Lambda([WeakSession = Session]
        {
            return WeakSession.IsValid() && !WeakSession->GetSettingsFeedback().IsEmpty()
                ? WeakSession->GetSettingsFeedback() : LOCTEXT("ClockHint", "隐藏倒计时、进度和结束时刻");
        })
    ];

    constexpr auto About = EPillowControl::SettingsAbout;
    const FText Version = FText::FromString(PillowStarsVersion::Number());
    const FText Platform = FText::FromString(PillowStarsVersion::PlatformName());
    Canvas->AddSlot().Position(FVector2D(342, 122)).Size(FVector2D(230, 149))
    [
        SNew(SImage).Image(NightArt[0].Get())
        .Visibility_Lambda([Visible] { return Visible(EPillowControl::SettingsAbout); })
    ];
    Label(About, 601, 119, 29, Title, LOCTEXT("Product", "枕边星窗"), true);
    Label(About, 601, 175, 21, Highlight, FText::Format(LOCTEXT("Version", "版本 {0}  ·  {1}"), Version, Platform), true);
    Label(About, 601, 223, 20, Copy, LOCTEXT("Author", "开发者   kagura-yami"));
    Label(About, 342, 302, 20, Copy, LOCTEXT("Tagline", "在自己的房间里听雨、看星星，和床边的伙伴道晚安。"));

    constexpr auto Updates = EPillowControl::SettingsUpdates;
    Label(Updates, 342, 106, 24, Title, FText::Format(LOCTEXT("Installed", "当前版本 {0}  ·  {1}"), Version, Platform), true);
    Label(Updates, 342, 154, 21, Highlight, FText::FromString(PillowStarsVersion::PackageHint()), true);
    Label(Updates, 342, 195, 19, Copy, LOCTEXT("Private", "私有仓库，请用有访问权限的 GitHub 账号登录。"));
    Label(Updates, 342, 231, 18, Copy, FText::FromString(FString(PillowStarsVersion::ReleaseUrl()).RightChop(8)));
    Canvas->AddSlot().Position(FVector2D(680, 282)).Size(FVector2D(354, 76))
    [
        SNew(STextBlock).Font(Font(17)).ColorAndOpacity(Copy).WrapTextAt(354)
        .Visibility_Lambda([Visible] { return Visible(EPillowControl::SettingsUpdates); })
        .Text_Lambda([WeakSession = Session]
        {
            return WeakSession.IsValid() && !WeakSession->GetSettingsFeedback().IsEmpty()
                ? WeakSession->GetSettingsFeedback() : LOCTEXT("Manual", "在浏览器查看最新版本，\n手动下载对应安装包。");
        })
    ];

    // Keep the text short enough to read at default MR scale without scrolling.
    const auto Document = [&](EPillowControl Topic, const FText& Text)
    {
        Canvas->AddSlot().Position(FVector2D(342, 167)).Size(FVector2D(692, 199))
        [
            SNew(STextBlock).Tag(TEXT("SettingsDocument")).Font(Font(19)).ColorAndOpacity(Copy).Text(Text)
            .Visibility_Lambda([Visible, Topic] { return Visible(Topic); })
        ];
    };
    Document(EPillowControl::Terms, LOCTEXT("Usage",
        "枕边星窗供睡前短时放松使用。\n"
        "虚拟床沿用于摆放角色，请以真实家具位置为准。\n"
        "不使用空间扫描时，也能手动选择床沿。\n"
        "想结束时点「晚安」，按提示摘下头显。\n"
        "本页为使用说明，尚未提供正式用户协议。"));
    Document(EPillowControl::Privacy, LOCTEXT("Privacy",
        "头部和手部追踪用于定位与互动，可改用手柄。\n"
        "经授权读取房间标记，用于识别门、床和遮挡。\n"
        "应用不录音，也不上传房间画面。\n"
        "面板偏好、收藏混音和睡前方案只保存在本机。\n"
        "点「打开发布页」时，浏览器会访问 GitHub。"));
    Document(EPillowControl::Credits, LOCTEXT("Credits",
        "角色   Victoria Rubin · pixiv · CC0 1.0\n"
        "步态   CMU 37_01 · Bruce Hahne 转换\n"
        "星表   HYG 4.1 · David Nash · CC BY-SA 4.0\n"
        "音效   Pixabay 创作者提供的环境录音\n"
        "字体   改自 Noto Sans SC · SIL OFL 1.1"));
}

#undef LOCTEXT_NAMESPACE
