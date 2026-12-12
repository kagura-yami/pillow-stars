# 枕边星窗

为 PICO 制作的睡前混合现实体验。保留房间透视，在视野中叠加北半球冬夜星空预设。星点来自真实星表，保留星等和相对位置，可辨认猎户座、金牛座、双子座、仙后座、北斗七星、昴星团和银河星带。星空预设可离线使用，不读取所在地或当前天象。

参赛首版范围与验收见 [《星栖·同频岛》参赛首版执行方案](方案/详细实施方案/05-参赛首版执行方案.md)。

裸手操作需要先在头显上开启手部追踪。拇指和食指捏合约半秒可以呼出控制条。对准按钮后短捏并松开来确认，对准面板持续捏合约四分之一秒即可抓取并移动。点「收起」可隐藏控制条。

## 操作

| 功能 | PICO 4 Pro | Windows 预览 |
| --- | --- | --- |
| 选择控制项 | 指向按钮后短按食指扳机。裸手可短捏 | 鼠标单击 |
| 移动控制条 | 指向面板按住侧面握键，或指向顶部按住食指扳机 | 按住顶部后拖动 |
| 调整控制条远近和大小 | 抓住面板后，用同一只手柄的摇杆前推移远、后拉移近、右拨放大、左拨缩小 |  |
| 将控制条摆回当前视线前 | 指向面板之外，按一下握键；面板收起时按握键可回中并呼出 | R |
| 呼出或收起控制条 | 短按右手柄 B 或左手柄 Y，或裸手捏住呼出后点「收起」 | Tab |
| 开关星点 | 右手柄 A | 2 |
| 开关星座连线 | 控制条「星座」 | C |
| 播放一轮流星雨 | 控制条「流星」 | M |
| 切换场景 | 面板「夜间」「星空」「雨夜」「月夜」 | 1 进入夜间，2 切换星空，其余从面板选择 |
| 调整房间透视或总音量 | 指向对应滑块，按住食指扳机或捏合，左右移动光标 | 点击或拖动滑块，音量支持 +、− |
| 选择录音 | 「海浪」「溪水」「夜虫」，再次点击取消 | 面板 |
| 白噪音、细雨、召唤角色、定时 | 控制条 | 3、4、5、6 |
| 定位陪伴 | 点「选床沿」，用「升高」或「降低」对齐光点，指向床沿后短按扳机或捏合确认 | 同一面板操作，鼠标点击确认 |
| 标记真实床面 | 陪伴页点「标床面」，调好床面高度，依次点床尾角、同侧床头角、对侧床头角 |  |
| 读取房间与扫描 | 运行时支持场景数据时，点「召唤」读取已标记的房间，点「空间扫描」打开系统界面 |  |

真机没有可用的床位时，点「召唤」会显示「选位中」。从床外指向床沿，把光点调到床面高度，看到「点击确认位置」后再短按扳机或捏合。

面板随视角平滑转向，保留拖动后的相对位置和大小。按住按钮、滑块或拖动面板时，面板暂停跟随。面板上方的「场景」「声音」「陪伴」可以直接切换。用握把或「按住移动」区域拖动面板，食指扳机和捏合用来选择。陪伴页可选角色、召唤、收回和重新定位床沿。
| 给角色发指令 | 指向角色并按扳机或捏合，松开后从头边气泡选「坐一会」「一起躺」「换个睡姿」或「打招呼」 | 鼠标点击角色，再选气泡 |
| 与陪伴互动 | 在头显里开启手部追踪。用手掌或指尖在头顶轻扫，或伸出食指轻戳头部、胸前 |  |
| 结束 | 面板「晚安」，或按住 B／Y 约一秒 | Esc |

定时按钮在 15 分钟、30 分钟和关闭之间切换。定时结束或主动点「晚安」时，虚拟场景和音轨约 5 秒淡出，房间透视保留原设定，淡出后显示摘镜提示。

陪伴角色使用 pixiv 以 CC0 发布的 Victoria Rubin。OS 6 开发包会读取已授权房间里的门、床和家具边界。识别到可通行的门时，虚拟门贴在门口。角色推门、跨过门槛并挥手，有可达床沿时再走到床边坐下。她会自己转头、挥手、伸懒腰，有合适床垫时也会在安静一阵后躺下。模拟卧室使用已校准的拱门和床垫。缺少可用门位时可在床边召唤，点「空间扫描」可以更新房间数据。

有床面范围时，角色会根据透视亮度设置、头部活动和交互逐步放松，较亮时先阅读，昏暗且安静时侧躺并慢慢闭眼。对话和触碰会打断这段流程。手部追踪开启后，靠近角色时会显示由实时关节驱动的手部模型，轻触头部或上身会触发退让。晚安时角色闭眼淡出。短暂丢失追踪后，角色在同一参考空间内恢复到原床位。 [模型署名](Content/CompanionCredits/ATTRIBUTION.txt)

手部施压采用独立的颈部和躯干关节，按 5 毫秒固定步长积分。质量分布以 ReflexBody skill11b 为参考，在本角色上取约 3 公斤的头颈和 17 公斤的上身与手臂，力臂从当前 VRM 骨骼姿势计算。指尖和手掌的力来自虚拟碰撞深度，关节限位与阻尼按坐姿和床面支撑调整。 [ReflexBody 模型参数](https://github.com/sola1039/HAST-SEC/blob/9803808424481dda250b60ed963168981b5dd9a3/ReflexBody/model/body_torque.xml#L12-L80) · [仿真说明](https://github.com/sola1039/HAST-SEC/blob/main/ReflexBody/README.md)

星空中偶尔会有一颗流星划过。点「流星」可以观赏一轮从双子座流星雨辐射区划出的流星。打开「星座」还能辨认御夫座、英仙座和冬季大三角。雨夜有近远两层雨丝，月夜可以在月牙深处看见淡淡的地照。星座连线默认关闭。

「房间透视」控制现实画面的合成强度，范围为 0% 到 100%，默认 100% 使用原生透视。0% 隐去透视画面。陪伴角色随滑块一起调暗，在低亮度保留轮廓。各场景有独立的星月光效。「音量」控制应用内所有声音。海浪、溪水、夜虫、林风和篝火在选中后从本地加载，切换时柔和淡入淡出。它们也可以叠加窗边细雨、白噪音和陪伴呼噜声。门闩、木地板脚步、抚摸和翻页声从动作发生的位置传来。录音署名随 APK 分发，详见 `Content/AudioCredits/ATTRIBUTION.txt`。

## 开发

使用 Windows、Unreal Engine 5.6 和 PICO Unreal OpenXR 1.6.1。通过 Epic Games Launcher 为引擎安装 Android 目标平台，将 PICO Unreal OpenXR 安装到 UE 5.6，并安装 Visual Studio 2022 的 C++ 游戏开发组件。Android 工具链使用 NDK r27c，SDK 平台按下表安装。在编辑器的项目设置中检查 `Platforms > Android SDK` 的 SDK、NDK 和 JDK 路径。构建时建议用路径较短的英文工程目录。 [UE 5.6 Android 开发要求](https://dev.epicgames.com/documentation/en-us/unreal-engine/android-development-requirements-for-unreal-engine?application_version=5.6) · [PICO Unreal OpenXR 文档](https://developer.picoxr.com/document/unreal-openxr/)

打开仓库根目录的 [PillowStars.uproject](PillowStars.uproject)，在 `Night` 关卡点击运行即可预览。桌面以暗灰底显示星点，房间透视来自头显。

### Android 构建目标

| 目标 | 最低 Android API | 编译和目标 API | 包名 | 构建脚本 |
| --- | --- | --- | --- | --- |
| PICO 4 Pro | 29（Android 10） | 34 | `com.kagurayami.pillowstars` | [BuildPico4.ps1](Scripts/BuildPico4.ps1) |
| PICO OS 6 模拟器 | 36（Android 16） | 36 | `com.kagurayami.pillowstars.spacepro` | [BuildSpacePro.ps1](Scripts/BuildSpacePro.ps1) |

两种开发包都使用 ASTC、Vulkan 和 ARM64。用 PowerShell 在仓库根目录执行对应命令，将 `$EngineRoot` 改为本机引擎目录。

```powershell
$EngineRoot = 'C:\Program Files\Epic Games\UE_5.6'

# PICO 4 Pro
.\Scripts\BuildPico4.ps1 -EngineRoot $EngineRoot

# PICO OS 6 模拟器
.\Scripts\BuildSpacePro.ps1 -ProjectRoot (Get-Location).Path -EngineRoot $EngineRoot
```

PICO 4 Pro 的 APK 输出到 `Artifacts/Android/<版本>/PillowStars-arm64.apk`，PICO OS 6 模拟器的 APK 输出到 `Artifacts/Android/SpacePro/<版本>/PillowStars-arm64.apk`。版本号读取 `Config/DefaultGame.ini` 的 `ProjectVersion`。APK 可以通过 PICO Developer Center 或 `adb install -r <APK路径>` 侧载。

PICO 4 Pro 的历史验证环境为 PICO OS 5.13.7、Android 10（API 29）。0.1.15 的 PICO 4 Pro 构建配置沿用该 Android 安装门槛。OS 6 模拟器包从 API 36 起装，PICO 4 Pro 调试应从第一行构建。

### GitHub Releases

每次交付新版 APK 时，将通过本轮验证的 PICO 4 Pro 和 OS 6 模拟器包一起发布到 [GitHub Releases](https://github.com/kagura-yami/pillow-stars/releases/latest)。发布前核对两个 APK 的签名、包名和版本号。用 `v<版本>` 标记该版 APK 对应的源码提交，并将本次验证范围写入发布说明。

用 GitHub CLI 发布时，从仓库根目录执行以下步骤。将 `$Commit` 设为已推送、实际用于构建这两个 APK 的提交，`$NotesFile` 设为本次发布说明的路径。

```powershell
$Version = ((Select-String '^ProjectVersion=' Config/DefaultGame.ini).Line -split '=', 2)[1].Trim()
$ReleaseDir = New-Item -ItemType Directory -Path "Artifacts/Release/$Version" -Force
$Pico4 = Join-Path $ReleaseDir.FullName "PillowStars-$Version-PICO4Pro-arm64.apk"
$OS6 = Join-Path $ReleaseDir.FullName "PillowStars-$Version-OS6-arm64.apk"
Copy-Item -LiteralPath "Artifacts/Android/$Version/PillowStars-arm64.apk" -Destination $Pico4
Copy-Item -LiteralPath "Artifacts/Android/SpacePro/$Version/PillowStars-arm64.apk" -Destination $OS6
gh release create "v$Version" $Pico4 $OS6 --target $Commit --title "枕边星窗 v$Version" --notes-file $NotesFile --latest
gh release view "v$Version" --json url,isDraft,assets
```

确认发行页已发布且两个安装包都可下载。升级交付使用新版本号和新标签，保留已发布版本的安装包供回退。

### PICO OS 6 模拟器

脚本在 `Intermediate/SpacePro/arm64` 创建独立的构建输入，并应用 [OS 6 配置](Config/Variants/SpacePro/AndroidEngine.ini)。应用名显示为 `Pillow Stars Space Pro`。

0.1.15 的模拟器验证使用 PICO Emulator 6.2.1，来宾系统为 PICO OS 6.2.0（Android 16 / API 36）。该镜像的 OpenXR 运行库是 ARM64，应用通过模拟器的 ARM 转译运行。房间透视从 35% 开始，用独立的虚拟遮光层调暗模拟房间。星点、雨丝与月亮在遮光层前绘制，保留各自的亮度。启用模拟器的键盘输入时，可用 `[`／`]` 调整房间透视，用 `1`／`2`／`7`／`8` 选择夜间、星空、雨夜、月夜。

开发包启动时在 `LogPillowOS6` 记录运行时、合成模式、手部追踪和空间扩展。「空间扫描」也可用键盘 `9` 触发。已有房间的读取需要用户授权空间数据，放置和遮挡需要扫描返回有稳定定位的三维床边界。

### 资源与桌面回归

白噪音、呼噜声、晚安提示音和面板字体由 `Scripts/GenerateMedia.py` 生成。`Scripts/CreateAssets.py` 创建星点材质和 XR 输入映射。更新资源时，用 `UnrealEditor-Cmd.exe` 启动项目并传入 `-run=pythonscript -script=绝对路径/CreateAssets.py -AllowCommandletAudio -NullRHI -Unattended`。

更新录制音效时，运行 `python Scripts/PrepareSoundPack.py "音效.zip 的完整路径"`，然后用同样的编辑器参数执行 `Scripts/ImportSoundPack.py`。原始录音由本地 ZIP 提供，工程使用裁剪、混音和淡入淡出处理后的音效。

编辑陪伴资源时，从 `Content/CompanionCredits/ATTRIBUTION.txt` 的来源取得 VRM 文件，用 Blender 后台命令 `blender -b --python Scripts/BakeCompanion.py -- <VRM路径> Saved/VRMCompanion/Baked` 烘焙坐姿和躺姿的睁眼、合眼版本。再用 `UnrealEditor-Cmd.exe` 执行 `-run=pythonscript -script=绝对路径/ImportCompanion.py -NoShaderCompile -NullRHI -Unattended` 更新 UE 资产。

更新骨骼动画时，用 `blender -b --python Scripts/BakeCompanionMotion.py -- <VRM路径> Saved/VRMCompanion/Motion` 导出共享骨架和三段动画，然后用相同的 UE 命令行参数执行 `ImportCompanionMotion.py`。导入脚本检查材质、单位、朝向和片段接点。

个人角色从拥有使用授权的 VRM 0 文件导入。先生成维多利亚的参考骨架和动画，再运行 `blender -b --python Scripts/PrepareAvatarRig.py -- <VRM路径> Saved/AvatarRoster/Eku`。其余角色使用 `Lime`、`Chiffon`、`Chocolat` 作为输出目录，之后执行 `ImportLocalAvatars.py`。个人角色位于 Git 忽略的 `Content/PillowStars/LocalAvatars`，可以在编辑器中选择。

使用 `BuildPico4.ps1 -IncludeLocalAvatars` 或 `BuildSpacePro.ps1 -IncludeLocalAvatars` 构建个人测试包。输出在 `Artifacts/Personal`。默认构建使用公开版的资源范围，并输出到 `Artifacts/Android`。

导入录音前运行 `python Scripts/PrepareAmbience.py`，需要 FFmpeg 和 NumPy。APK 中的录音可离线播放。

Windows 测试 `PillowStars.Desktop.Session` 在 `Night` 启动后的游戏进程中运行，验证光标、射线命中、点击、拖动、快捷键、定时器和场景渲染。使用 `-game -NoHMD -RenderOffscreen -d3d12 -nosound -unattended -ExecCmds="Automation RunTests PillowStars.Desktop.Session" -TestExit="Automation Test Queue Empty"` 运行，场景截图输出到 `Saved/DesktopChecks`。

星表由 `python Scripts/BuildStarCatalog.py path/to/hygdata_v41.csv` 从 Astronexus HYG v4.1 生成，数据署名和授权随星表一并打包。流星辐射点参考国际流星组织。 [HYG 星表](https://github.com/astronexus/HYG-Database/blob/main/hyg/README.md) · [IMO 2026 流星雨日历](https://www.imo.net/files/meteor-shower/cal2026.pdf)
