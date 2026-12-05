# 《云栖·枕境（Yunqi: Pillowscape MR）》设计草案（Gemini 独立版）

> **文档定位**：PICO Space Program 2026 参赛方案初稿（我方独立构思版，后续将与 GPT 独立版进行对照并融合输出最终定稿）。  
> **目标平台**：PICO Space Pro（Project Swan） / PICO OS 6（支持 PICO OS 6 模拟器本地验证）  
> **技术路线**：同时提供 **Unity（Unity Spatial / OpenXR 双分支）** 与 **Unreal Engine 5（OpenXR 路线）** 两套完整可落地架构  
> **时间约束参考**：结合工作区记录，中国区作品提交参考节点为 **2026 年 12 月 19 日**（距今约 17 天），方案同时区分 **赛期 MVP 必做项** 与 **进阶加分项**。

---

## 一、 赛事洞察与核心设计哲学

### 1.1 对标 PICO Space Program 2026 评审维度
根据大赛公开信息，评审聚焦六大核心维度：**创新（25分）、功能设计（25分）、界面视觉（15分）、交互体验（15分）** 及工程完整度与 AI 结合度（20分）。针对睡眠类 MR 应用，决定胜负的三个关键命题是：

1. **为什么必须是 MR，而不是传统 VR 或手机 App？**
   - 传统 VR 助眠“一戴上即进入封闭黑盒”，反而引发幽闭感与现实失联焦虑；手机 App 只能在 2D 屏幕播放音频，无法调动视觉与空间声场。
   - **MR 独有价值**：利用 PICO Space Pro 的 **12ms 低延迟彩色透视（VST）+ 空间平面/网格感知**，让真实卧室（天花板、床头柜、窗框）成为梦境的画布，实现**“渐进式融界（Progressive Reality Dissolve）”**——从熟悉安全的卧室逐步软化过渡到微光梦境。
2. **如何利用 PICO Space Pro 的代差硬件特性？**
   - **264g 分体轻量化**：计算盒外置、头部无电池发热，使“半躺/仰卧睡前佩戴 15–30 分钟”与“日间 20–40 分钟小憩佩戴”首次具备真实舒适度基础。
   - **双眼 4K+ Micro-OLED**：具备像素级纯黑对比度（无 LCD 灰光漏光），特别适合夜间极低亮度、低蓝光（≤2200K 琥珀/暮色光谱）护眼视觉，最大限度降低对褪黑素分泌的干扰。
   - **双目眼动追踪 + 26-DoF 裸手追踪**：躺在床上**无需举起手柄**，通过自然视线、微幅捏合与仰卧姿态自适应即可完成全部操作。
3. **直面物理现实：绝不假装用户会戴头显睡满 8 小时**
   - 旗舰头显外置计算盒续航约 2–2.5 小时，且整夜佩戴会影响翻身侧睡。
   - 因此本方案在“睡眠监测”上提出极具诚实度与工程说服力的**“三阶接力监测架构”**：**睡前佩戴期困意感知 + 日间小憩全佩戴监测 + 夜间摘镜“床头哨兵（Bedside Sentinel）”声学接力（及可穿戴扩展）**。

### 1.2 产品定位与一句话概念
- **产品名称**：**《云栖·枕境》（Yunqi: Pillowscape MR）**
- **一句话概念**：一款运行在 PICO OS 6 上的渐进式 MR 睡眠伴侣应用——把真实卧室柔和转化为低蓝光梦境穹顶，以零负担微交互引导呼吸入睡、以静默具身光灵陪伴入眠，并通过“睡前多模态 + 夜间床头哨兵”接力生成晨起 3D 睡眠水晶球复盘。
- **工程传承**：直接吸收并升维工作区中已在 Unity 6 + PICO OS 6 模拟器跑通的「云栖（`ReclineUI`）」原型（已具备平视/半躺/仰卧三姿态面板、1 分钟呼吸引导、45 秒渐暗无铃声退出、4 套自然环境声平滑切换、Shared/Full Space 切换能力）。

---

## 二、 三大核心板块详细设计

### 板块一：睡眠导入（Sleep Onset & Ritual）——「渐进式融界」

目标：帮助用户从高唤醒的日间思绪平稳过渡至副交感神经主导的入睡准备状态（10–25 分钟）。

1. **姿态自适应“卧室天窗”锚定（Posture-Adaptive Sky Dome）**
   - 支持 **平视 / 半躺 / 仰卧** 三态自动/一键切换，UI 面板与呼吸光域随仰角自动映射至天花板正上方最佳舒适视区（仰角 0° / 28° / 64°），用户无需抬颈或频繁转头。
   - 结合空间平面/天花板识别（MR 透视下），在真实天花板区域打开一道柔和羽化的“自然天窗”（夜湖 / 松林 / 海岸 / 雪岭 / 星幕），保留卧室周边真实轮廓，消除突兀隔绝感。
2. **低蓝光多模态呼吸引导（Melatonin-Safe Breathing Guide）**
   - **节奏预设**：提供「4-6 舒缓呼吸（默认，10 秒周期）」「4-7-8 深度放松」「Box 4-4-4-4 减压」三档。
   - **视觉节律**：摒弃高亮 UI 卡片，采用 Micro-OLED 暖琥珀/月白微光粒子波纹随吸呼在天花板缓慢扩散收缩；进入静默期后自动隐藏主菜单（继承 `AutoHide` 机制）。
   - **音频联动**：环境风声/潮声与极轻双耳节拍随呼吸包络线起伏，引导神经同频。
3. **睡前“思绪卸载”微仪式（Thought Dump Ritual）**
   - 针对现代人“躺下大脑还在转”的痛点：用户轻声说出此刻烦心事（或 10 秒语音备忘），本地语音能量/轻转写将其具象化为一颗微弱暖光团，轻捏或默视 2 秒即可让光团缓缓升入“天窗”消散（同时可选择次日晨起归档至待办胶囊，不遗漏灵感也不占用睡前脑力）。
4. **无铃声渐隐护眼机制（Zero-Alarm Fade Out）**
   - 最后 45–60 秒启动四级亮度阶梯衰减与 2 秒音频交叉淡出，界面亮度降至极低暗红微光，结束时绝不触发刺耳闹铃或强光弹窗。

---

### 板块二：睡眠陪伴（Sleep Companionship）——「低打扰具身光灵 + 空间声景工坊」

目标：解决独居/失眠焦虑中的孤独感与环境噪音干扰，同时严格遵守**“陪伴不抢戏、越接近睡着越安静”**的反沉迷原则。

1. **具身微光伴侣：「栖灵（Luma）」**
   - **形态设计**：非写实、无恐怖谷效应的低多边形/流体发光生物（如半透明微光云水母 / 缩成一团的微光小狐 / 浮光萤团），栖息在床头柜平面或床尾空间锚点。
   - **三态陪伴行为机**：
     - **唤醒共鸣态**：用户睡前可轻声倾诉或点选主题（如“今天好累”“讲个慢节奏海岸故事”），「栖灵」以极慢语速、温柔气声回应（支持轻量端侧/云端 TTS + 文本流），光晕随语义微弱脉动。
     - **同频呼吸态**：进入导入流程后，「栖灵」停止对话，躯体明暗与用户的呼吸引导节奏同步。
     - **静默守护态**：当系统监测到用户连续安静/闭眼趋近入睡时，「栖灵」自动收拢身形、将光亮衰减至 5% 极微弱呼吸灯，静静伏于视野边缘陪伴，绝不主动打断。
2. **房间级空间声景工坊（Spatial Soundscape Stage）**
   - **空间拖拽混音**：利用 PICO 空间音频（3D HRTF），用户可直接在真实房间里“摆放”声音源——例如把「窗外细雨」锚定在真实窗户方向、把「暖炉微火」放在床头左侧、把「林间夜风」置于天花板上方。
   - **单手/眼动直觉调节**：拉近音源物体 = 音量增大、推远 = 音量变轻并增加混响远场感，彻底用空间隐喻替代传统 2D 音量滑条。
3. **Shared Space 多窗口睡前轻陪伴（强契合 PICO OS 6 评审标准）**
   - 在 PICO OS 6 共享空间（Shared Space）中，用户可一边使用系统浏览器/阅读窗口看书、听播客，一边让《云栖·枕境》以轻量空间窗口 + 床头「栖灵」+ 房间雨声的形式伴随运行；准备入睡时一键无缝展开至 Full Space 沉浸态。

---

### 板块三：睡眠监测（Sleep Monitoring & Morning Review）——「三阶接力监测 + 3D 睡眠水晶球」

目标：在尊重头显续航与佩戴舒适度的前提下，提供科学可解释、隐私安全、视觉惊艳的睡眠数据闭环。

1. **阶段一：睡前佩戴期 · 多模态困意与放松度感知（Pre-Sleep Sensing）**
   - **头部 IMU 微动追踪**：统计 30 秒滑动窗口内头显角速度与加速度方差（静止度指标），叠加仰卧时头枕微弱低频周期波动，辅助估算放松趋势与呼吸平稳度。
   - **眼动追踪信号（真机支持 / 模拟器降级模拟）**：监测眨眼频率下降、闭眼时长占比（PERCLOS）升高与注视点漂移减缓，综合计算实时**「入睡临近指数（Sleep Readiness Score, 0–100）」**。
   - **闭环联动**：当指数连续 2 分钟超过阈值（如 >80）且无交互时，系统自动降低声画刺激，并以极微弱低频提示音/余光文字温和提示“你已进入浅眠状态，可轻摘头显交由床头哨兵接管”。
2. **阶段二：双场景睡眠监测接力（Nap vs. Full-Night）**
   - **模式 A：日间小憩 / Power Nap（20–45 分钟，全程佩戴）**
     - 入睡后 Micro-OLED 屏幕进入纯黑省电态；后台持续采样头显 IMU 微动与麦克风声学特征。
     - 临近设定唤醒时刻前 10 分钟，在检测到轻微体动（浅睡窗口）时触发**“空间日出唤醒”**：视野边缘泛起暖橘晨光，空间鸟鸣由远及近，避免深睡期粗暴惊醒导致的睡眠惰性。
   - **模式 B：夜间整晚 · 床头哨兵模式（Bedside Sentinel Mode，摘镜接力）**
     - 用户摘下头显放于床头并接入外置计算盒充电，应用检测到佩戴距离传感器离头后，一键/自动切入低功耗熄屏“床头哨兵态”。
     - 调用**端侧麦克风 + SpatialML（LiteRT 声学事件分类模型，如 YAMNet 轻量微调版）**，全程离线实时分析夜间声学事件：**规律呼吸段 / 鼾声事件 / 翻身织物摩擦声 / 梦话 / 突发环境噪音干扰**。
     - **严格隐私承诺**：仅提取并落盘结构化时间戳与声学标签（JSON/SQLite），原始音频流仅驻留环形内存缓冲区，**绝不落盘、绝不上传云端**。
     - **外设扩展接口（可选加分）**：预留标准 BLE Heart Rate / Android Health Connect 同步协议，可接入智能手表/手环的心率、HRV 与血氧数据，与头显数据融合校正。
3. **阶段三：晨起空间复盘 · 3D 睡眠地形水晶球（Morning Spatial Sleep Capsule）**
   - 次日清晨戴上头显或打开空间面板，昨晚的睡眠数据被程序化渲染为一座悬浮在眼前的**微型 3D 睡眠星云/地形水晶球（Sleep Diorama）**：
     - 地形海拔 = 睡眠深度估测（清醒/浅睡/平稳深睡）；
     - 云雾颗粒 = 夜间环境噪音或鼾声干扰片段；
     - 极光色带 = 睡前入睡潜伏时长与呼吸平稳度。
   - **交互式回溯与 AI 自适应闭环**：双手捏合旋转水晶球，点选某一干扰节点可查看时间与原因（如“02:14 检测到环境噪音峰值 58dB”）；系统自动给出今晚优化建议（如“建议今晚窗边雨声白噪音增益 +15% 以掩蔽夜间车流声”），点击一键应用至次夜预设。

---

## 三、 MR 空间交互与视觉安全规范

1. **零负担免手柄优先（Hands-Free & Eye-First）**
   - 支持 **眼动注视 + 轻捏**（躺姿手放被子上即可轻微捏合，无需抬臂悬空造成“大猩猩手臂”疲劳）。
   - 支持 **极简物理手势**：单手缓抬掌心朝向自己维持 1.5 秒 = 呼出/收起控制菜单；右手手柄 `A` 键 / 模拟器 `R` 键回中（兼容开发与评委评测）。
2. **夜间光学与舒适度护栏**
   - 色温限定 **1800K–2400K**，禁用纯白高饱和蓝光界面；
   - UI 锚定采用**缓动阻尼跟随（Lazy Follow）**，绝不刚性锁定头部（防眩晕）；
   - 帧率锁定稳定 **90Hz / 72Hz**，启用注视点渲染（Foveated Rendering）降低功耗与发热。

---

## 四、 双引擎技术架构方案（Unity 完整版 & UE5 完整版）

针对用户的技术选型需求，以下分别给出 **Unity** 与 **Unreal Engine 5** 的完整工程架构，并明确与大赛赛道的对应关系。

### 4.1 Unity 完整技术架构（主力推荐：兼顾 Unity Spatial 与 OpenXR 赛道）

#### 推荐分支策略
- **首选分支 U1：Unity Spatial 赛道（强烈推荐用于本次 17 天冲刺）**
  - **引擎与 SDK**：Unity `6000.3.25f1` + URP + `PICO Unity SDK 6.1.1` + `ByteDance.PICO.SpatialAdapter 6.1.0` + PICO OS `6.2.1` 模拟器（工作区已跑通零报错！）。
  - **赛事优势**：天然满足“Unity 空间应用创作”赛道及 PICO OS 6 多窗口（Shared Space ↔ Full Space）评审核心加分项，支持 Play-to-PICO 秒级热迭代，且可直接复用现有 `Yunqi/ReclineUI` 代码与资产。
- **可选分支 U2：Unity OpenXR 赛道（深度 MR 空间网格路线）**
  - **引擎与 SDK**：Unity 6 + `com.unity.xr.openxr` + PICO OpenXR SDK + AR Foundation（Spatial Mesh / Plane Detection）+ `com.unity.xr.hands` + PICO SpatialML（LiteRT）。
  - **适用场景**：若希望重点展示实时房间网格碰撞、复杂自定义全屏透视 Shader 与深度眼动接口，可切换至 OpenXR 赛道。

#### Unity 系统模块分层架构
```text
┌─────────────────────────────────────────────────────────────────────┐
│                      表现与交互层 (Presentation)                      │
│  PostureUIRig(平视/半躺/仰卧) │ SkyDomeShader(URP渐进融界) │ Luma伴侣  │
│  SpatialSoundStage(3D可拖拽音源) │ SleepDiorama3D(晨起3D水晶球Mesh)   │
├─────────────────────────────────────────────────────────────────────┤
│                       核心业务层 (Domain Logic)                       │
│  SleepSessionFSM(准备→导入→陪伴→小憩/哨兵→晨起复盘)                   │
│  BreathingPacer(4-6/4-7-8节律驱动) │ ThoughtDumpController(思绪光团) │
│  SleepScoreEngine(多模态融合打分)  │ AdaptivePresetRecommender       │
├─────────────────────────────────────────────────────────────────────┤
│                   感知与端侧 AI 层 (Sensing & ML)                     │
│  IMUHeadMotionSampler │ EyeTrackingAdapter(真机+模拟器Mock降级)       │
│  AudioRingBuffer(麦克风实时采样) │ SpatialMLRunner(LiteRT声学分类)    │
│  WearableBridge(可选BLE/HealthConnect) │ LocalSleepStore(JSON/SQLite) │
├─────────────────────────────────────────────────────────────────────┤
│                  PICO 平台适配层 (Platform Adapter)                   │
│  SpatialAdapter (Shared/Full Space, SpatialCamera, EnhancedTouch)    │
│  OR OpenXR (PICO VST Passthrough, XR Hands, Eye Gaze, Spatial Mesh)  │
└─────────────────────────────────────────────────────────────────────┘
```

#### Unity 关键技术实现细节
1. **Shared Space / Full Space 无缝切换**：复用 `SleepImmersion.cs` 中的 `SpatialCamera` 与 `SpatialCameraConfiguration`，Shared Space 展示紧凑桌面级伴侣与声景混音面板，点击「沉浸入眠」切换至 Full Space 穹顶与仰卧布局。
2. **渐进融界 URP Shader**：通过单个归一化参数 `_DissolveProgress (0→1)` 同步控制穹顶穹幕的 Radial Feather Alpha、色温 LUT 插值（日光→2000K 琥珀）与四级亮度衰减，避免材质硬切。
3. **SpatialML 端侧声学监测**：基于 `pico-cli spatialml` 工作流接入轻量 LiteRT 音频分类模型（16kHz 单声道 0.975s 滑窗），输出 `[Silence, Breathing, Snoring, Movement/Rustle, AmbientNoise]` 五类概率分布；在模拟器无真实麦克风输入时，提供**可回放测试音轨 + 模拟器调试面板**，确保评委在模拟器上可 100% 复现监测与晨起水晶球生成流程！
4. **工程复用清单（基于现有 `Yunqi`）**：
   - 直接复用并重构：`ReclineDashboard.cs`（姿态与免打扰自隐）、`SleepGuide.cs`（呼吸节律与无铃声渐隐）、`SleepImmersion.cs`（4 场景与双空间切换）；
   - 新增核心脚本：`LumaCompanionController.cs`、`SpatialSoundSourceNode.cs`、`ThoughtBubbleRitual.cs`、`SleepSensorHub.cs`、`BedsideSentinelService.cs`、`SleepDioramaGenerator.cs`。

---

### 4.2 Unreal Engine 5（UE5）完整技术架构（OpenXR 赛道：视听表现上限路线）

#### 引擎配置与赛道定位
- **对应赛道**：PICO Space Program 2026 **OpenXR 赛道（全沉浸内容创作）**。
- **引擎与 SDK**：Unreal Engine **5.4 / 5.5** + `OpenXR` 插件 + **PICO OpenXR Plugin**（Android SDK/NDK r25b+，ARM64 Vulkan）。
- **移动端 XR 渲染管线（严格控功耗）**：
  - 开启 **Mobile Forward Renderer** + **Mobile HDR（按需精简）** + **Instanced Stereo** + **Vulkan Multi-View** + **Foveated Rendering（ETFR / FFR）**；
  - 禁用 Lumen / Nanite（移动端 XR 开销过高且夜间低光场景不需要复杂实时 GI），改用 **Baked Lightmap + 自发光材质 + Niagara GPU 微光粒子**，在 Micro-OLED 上呈现电影级暗光质感同时稳帧 72/90Hz。

#### UE5 核心杀手锏架构设计
```text
┌─────────────────────────────────────────────────────────────────────┐
│                 UE5 场景与视听表现层 (Visual & Audio)                 │
│  BP_PillowscapePawn (OpenXR HMD + HandTracking + EyeGaze)            │
│  NS_BreathingNebula (Niagara呼吸粒子/星尘) │ M_MRSkyDome(透视融界材质) │
│  MS_SleepSoundscape (MetaSounds实时程序化音频合成 + 3D空间衰减)       │
│  BP_LumaCompanion (ControlRig+程序化呼吸材质+BehaviorTree状态机)      │
│  BP_SleepCrystalDiorama (ProceduralMeshComponent晨起3D睡眠地形)       │
├─────────────────────────────────────────────────────────────────────┤
│                 UE5 核心子系统层 (C++ GameInstanceSubsystems)         │
│  USleepSessionSubsystem (全局睡眠状态机：导入→陪伴→监测→晨起复盘)      │
│  USleepSensingSubsystem (HMD IMU采样 + EyeGaze闭眼率 + 音频特征提取)   │
│  UBedsideSentinelSubsystem (离头检测 + 熄屏低帧率节电 + 声学事件分类)  │
│  USleepDataSubsystem (SQLite/Json本地持久化 + 晨起参数自适应推荐)     │
├─────────────────────────────────────────────────────────────────────┤
│                 Android / OpenXR 底层桥接 (Native Layer)              │
│  PICO OpenXR Passthrough Layer (XrCompositionLayerPassthroughFB/PICO)│
│  OpenXR Hand Tracking & Eye Tracking Extensions                      │
│  UE AudioCapture + ONNX Runtime / TFLite C++ Plugin (端侧声学分类)    │
│  Android JNI Bridge (离头广播、低功耗唤醒锁、可选HealthConnect接入)   │
└─────────────────────────────────────────────────────────────────────┘
```

#### UE5 独有技术亮点（为什么 UE 方案值得单独列举）
1. **MetaSounds 程序化睡眠声景（远胜传统固定 WAV 循环）**：
   - 使用 UE5 原生 **MetaSounds** 构建实时声景图谱：以粉红/布朗噪声发生器 + 低通/带通动态滤波器模拟风声与海浪，并将呼吸节律曲线（0→1）直接作为 MetaSound Input Parameter 驱动滤波截止频率与音量包络，实现**永不重复、零拼接痕迹、与呼吸 100% 实时共振**的 3D 空间声场。
2. **Niagara 暗光微粒与思绪光团**：
   - 利用 Niagara GPU Simulation 渲染 3,000–5,000 颗超低功耗 Micro-OLED 暖色微粒，通过 `User.BreathPhase` 参数实时控制 Curl Noise 湍流与向心聚散；“思绪卸载”光团可直接接入麦克风实时频谱振幅驱动粒子绽放后向天窗升空消散。
3. **Passthrough 渐进融界材质与渲染层**：
   - 通过 PICO OpenXR Passthrough Underlay + 顶部穹顶 Mask Mesh（`M_MRSkyDome`，使用 `Translucent / AlphaHoldout` 混合模式）实现真实卧室与虚拟天窗边缘的柔光羽化；随着入睡倒计时推进，动态收紧暗角 Mask，直至纯黑省电态。
4. **ProceduralMesh / DynamicMesh 晨起 3D 地形**：
   - C++ `USleepDataSubsystem` 读取整晚睡眠分段与声学事件，驱动 `UDynamicMeshComponent` 生成可交互的 3D 睡眠峡谷/水晶球，并结合 Niagara 粒子标记夜间干扰事件节点。

---

### 4.3 Unity vs. UE5 综合决策对比表

| 评估维度 | Unity 方案（Spatial / OpenXR） | Unreal Engine 5 方案（OpenXR） |
| :--- | :--- | :--- |
| **匹配赛道** | **Unity Spatial 赛道**（首推）或 OpenXR 赛道 | **OpenXR 赛道（全沉浸内容创作）** |
| **PICO OS 6 多窗口（Shared Space）** | **原生支持**（SpatialAdapter 6.1，评委高频加分项） | 不原生支持 SpatialAdapter 多窗口，仅 Full Space 沉浸运行 |
| **本地模拟器与开发效率** | **极高**（工作区已有 Unity 6 + Play-to-PICO + 云栖原型） | 中等（需配置 Android NDK/Vulkan 打包至模拟器/真机，迭代周期更长） |
| **视听表现上限** | 优秀（URP 自定义 Shader + Shader Graph + Particle System） | **极高**（MetaSounds 程序化声景 + Niagara 粒子 + 电影级材质） |
| **SpatialML 端侧 AI 集成** | **官方原生工作流支持**（`pico-cli spatialml` + LiteRT） | 需自行集成 ONNX Runtime / TFLite C++ Android 插件，工程风险较高 |
| **APK 包体与启动速度** | 轻快（约 80–180 MB，启动 < 3s，契合日常轻量应用） | 偏重（约 300–600 MB，移动端优化与功耗控制门槛更高） |
| **17 天冲刺建议** | **主力交付首选（推荐率 90%）** | 适合团队具备资深 UE5 移动 XR 经验、或冲刺 OpenXR 视觉特效大奖时采用 |

---

## 五、 17 天赛期冲刺路线图（以 Unity Spatial 主力路线为例，附 UE 对应里程碑）

| 阶段 | 时间窗口 | 核心交付目标（Unity 主力 / UE 对照） | 验收标准 |
| :--- | :--- | :--- | :--- |
| **Phase 1：骨架整合** | Day 1–3 | 搭建统一 `SleepSessionFSM` 状态机；重构现有 `Yunqi` 导入界面为三板块导航；搭建 Shared/Full Space 切换骨架。（UE：完成 OpenXR + Passthrough 打包出真机/模拟器首帧） | 模拟器稳定启动，三板块入口与姿态切换零报错 |
| **Phase 2：导入+陪伴** | Day 4–8 | 完成渐进式天窗 Shader、4-6/4-7-8 呼吸引导、「栖灵」三态伴侣、空间 3D 音源拖拽摆放、思绪卸载光团交互。（UE：完成 MetaSounds 动态声景 + Niagara 呼吸粒子 + 伴侣原型） | 完整跑通 10 分钟睡前导入与伴侣静默过渡流程 |
| **Phase 3：监测闭环** | Day 9–12 | 实现 IMU 静止度 + 眼动/模拟器模拟困意打分；跑通“床头哨兵”端侧音频监测（SpatialML/能量频谱双保底）+ 本地持久化；完成晨起 **3D 睡眠水晶球** 交互复盘。 | 可通过真实语音/预设测试音轨现场演示完整监测→3D复盘→次夜参数推荐闭环 |
| **Phase 4：打磨与交付** | Day 13–17 | 暗光护眼色温校准、90Hz 性能优化、录制 **3 分钟高质量 Demo 视频**、整理开源仓库 README / APK / 架构图与答辩 PPT。 | 达成可提交 APK + 3 分钟视频 + 完整工程文档 |

---

## 六、 风险与兜底策略

1. **模拟器缺少真实眼动与物理佩戴传感器**：内置“开发者仿真控制器（Simulation Harness）”，允许演示时通过快捷键或调试面板注入模拟困意上升曲线、模拟夜间鼾声/噪音音轨，确保无真机评审时也能完整验证三大板块闭环。
2. **SpatialML 模型集成耗时风险**：采用“双轨保底”——优先接入 SpatialML LiteRT 声学分类模型；同时保留纯 C#/C++ 轻量 DSP 声学特征算法（分贝阈值 + 短时能量 + 过零率 + 低频鼾声频段 100–500Hz 能量比）作为零依赖兜底，保证绝不卡死交付。
3. **中文路径打包隐患**：延续工作区经验，Android APK 构建统一在纯 ASCII 英文路径副本中执行。
