# 枕边星窗 · 参赛版安装包

PICO OS 6 评审备用下载。已获 GitHub 网页下载权限时，可直接从 [v0.1.90 Release](https://github.com/kagura-yami/pillow-stars/releases/tag/v0.1.90) 获取单个 APK。只有 Git 只读权限时，请拉取本分支后合并两段文件。合并后再校验，无需执行项目代码。

## Windows（在 cmd.exe 中）

    copy /b app.part1+app.part2 PillowStars-0.1.90-OS6-arm64.apk
    certutil -hashfile PillowStars-0.1.90-OS6-arm64.apk SHA256

## macOS 或 Linux

    cat app.part1 app.part2 > PillowStars-0.1.90-OS6-arm64.apk
    shasum -a 256 PillowStars-0.1.90-OS6-arm64.apk

正确的 SHA-256 为 `23eeeaa41602749196fb8313222bd3777300a3a2171906199730c5ff8ad000be`。请只安装校验一致的包。这是与源代码标签 v0.1.90 对应的独立交付分支，不参与编译。

## 说明

枕边星窗  /  PICO OS 6  /  沉浸内容创作
三人团队，首次参赛。Unreal Engine 5.6、PICO Unreal OpenXR 1.6.1、Full Space。

安装文件   PillowStars-0.1.90-OS6-arm64.apk
应用列表   Pillow Stars Space Pro
版本名称   0.1.90-spacepro（91）
应用标识   com.kagurayami.pillowstars.spacepro
环境要求   PICO OS 6，ARM64，Android API 36。无需应用账号或单独数据包。
构建类型   Development，Android Debug 签名。请在允许安装此类包的测试环境中使用。
Commit     2f128d1e8922673f234825546d2905a5c50acad3
APK SHA-256
23eeeaa41602749196fb8313222bd3777300a3a2171906199730c5ff8ad000be

先试「今晚」里的「星河呼吸」。用 B 或 Y 呼出面板，食指扳机确认。保持房间透视，体验一分钟呼吸，接着进入「声音」叠加雨声和篝火。选择「陪伴」后可手选床沿，完整躺姿请标定床面。试试挥手，最后点「我困了」或长按 B 或 Y 提前结束。操作和构建说明见同目录 PDF。

手势依赖系统手部追踪。自动选位需要房间标注和空间权限，手选床沿与基础声景可独立体验。参赛包仅含默认角色 Victoria Rubin。

图标和海报为插画，详情图为桌面运行预览。宣传片中头显外观、卧室和部分交互采用三维合成，含合成女声，非真机录屏。角色、动作、音源、字体及星表的来源和许可见「素材署名」。

安装前请核对 SHA-256。应用的空间数据和手部追踪功能依赖系统授权。若无空间数据，可先体验声景、呼吸和定时，再手选床沿。若手部追踪不可用，使用手柄确认和移动面板。该版本为参赛测试包，尚未完成 OS 6 真机与 30 分钟连续运行验证。
