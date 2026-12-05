# 《星栖·同频岛》Unity 完整研发与落地实施方案（备选回退路线）

> **文档归属**：PICO Space Program 2026 详细实施方案 · 第 2 册（**团队备选 / 应急回退方案**；当前主力方案为第 3 册 **UE5 OpenXR 路线**）  
> **对应赛道**：若启用本备选路线，推荐申报 **Unity Spatial 赛道**（支持 PICO OS 6 Shared Space / Full Space 与多窗口）；亦通过 `XRFacade` 抽象层 100% 兼容 **OpenXR 赛道**  
> **适用触发条件**：仅当 UE5 Android OpenXR 打包链路在 Phase 1（Day 1–3）出现不可控底层阻塞，或赛后计划专门推出 PICO OS 6 Shared Space 多窗口版本时启用；赛期内切忌双引擎并行开发。  
> **本机已验证基线**：Unity `6000.3.25f1` + URP + `PICO Unity SDK 6.1.1` + `ByteDance.PICO.SpatialAdapter 6.1.0` + PICO OS `6.2.1` 模拟器（`Pico_Emulator_6_2_1`）

---

## 一、 现有工作区工程资产复用与增量改造映射

本工作区已在 `Reference/Unity-Spatial-Samples-ForProjectSwan` 中跑通「云栖（`ReclineUI.unity`）」原型，可直接复用其经过验证的 SpatialAdapter 与 Play-to-PICO 启动链路，避免从零踩坑：

| 现有已验证文件 | 已有成熟能力 | 本项目增量改造方向 |
| :--- | :--- | :--- |
| `ReclineDashboard.cs` | 平视/半躺/仰卧三姿态布局、捏住移动、右手 `A` / `R` 键回中、8 秒闲置自动隐藏菜单、字号缩放、电量/时间状态栏 | 拆出输入层接入 `IInputIntentProvider`；升级顶部导航支持「单人星汐 / 好友同频岛 / 午间小憩 / 晨起回顾 / 隐私设置」切换；增加常驻静音与安全退出键 |
| `SleepGuide.cs` | 4-6 呼吸引导（10s 周期）、4 级亮度衰减（`1 / 0.73 / 0.52 / 0.34`）、最后 45s 渐隐无铃声、2s 音频交叉淡化 | 抽离呼吸相位曲线 `NormalizedBreath (0..1)` 广播给角色胸腔动画、云朵呼吸灯与天花板微光粒子；支持「只听声音 / 关闭视觉」三档；将 `AudioSource` 接入 3 组独立 `AudioMixerGroup` |
| `SleepImmersion.cs` | `SpatialCamera` Shared Space ↔ Full Space 切换、4 套自然环境（夜湖/松林/海岸/雪岭）全景与音轨切换 | 升级为 `SkyDomeDissolveController`：用 URP 渐进羽化 Shader 替代硬切全景球，新增 `静谧星幕` 主题，并在追踪丢失时提供纯静态低亮降级层 |
| `Scripts/PICO/Start-Sample.ps1` | 自动复用/启动 PICO 模拟器、Play-to-PICO 服务与场景切换 | 保留该一键调试脚本，新增 `-Scene StarlightCoSleep` 入口，极大加速 17 天迭代效率 |

---

## 二、 完整代码目录与核心接口蓝图

### 2.1 工程目录结构规范
```text
Assets/StarlightCoSleep/
├── Art/
│   ├── Characters/Hoshino/         # 合规治愈系 VRM 1.0 角色、居家睡衣材质、MToon10 暗光参数
│   ├── Shaders/                    # SG_SkyDomeDissolve.shadergraph, SG_DreamCrystal.shadergraph
│   ├── Audio/                      # Ambience(雨/风/海/壁炉), Voice(离线安抚短语), SoftCue
│   └── VFX/                        # 烦恼折纸鹤、轻拍云灯星屑、同步熄灯星毯微粒
├── Prefabs/
│   ├── UI_PostureDashboard.prefab  # 三姿态主面板 + 隐私透明徽章
│   ├── Companion_Hoshino.prefab    # 星汐角色根预制体（含0.95m安全保护球校验）
│   ├── Friend_AvatarShell.prefab   # 好友简化二次元化身 / 纯陪伴星光点切换体
│   ├── SoundOrb_Node.prefab        # 房间可拖拽 3D 音源光珠
│   └── Diorama_SleepIsland.prefab  # 晨起 3D 睡眠梦境球 / 双人星空岛
├── Scenes/
│   └── StarlightCoSleep.unity      # 唯一主场景（兼顾 Shared Space 卡片与 Full Space 卧室）
└── Scripts/
    ├── Core/                       # SleepSessionDirector, SessionState, PrivacyGuard
    ├── XRFacade/                   # 平台隔离接口 + SpatialAdapter/OpenXR/Mock 三实现
    ├── Character/                  # VrmCompanionRig, CompanionBehaviorFSM, EnvelopeLipSync
    ├── CoSleepNet/                 # ISessionTransport, WebSocketTransport, MockDualClientTransport
    ├── SpatialModules/             # PostureSkyDomeRig, ThoughtPaperCrane, SpatialSoundStage
    └── Data/                       # SleepRecordModels, LocalPrivacyStore, SingleVarPersonalizer
```

### 2.2 核心 C# 接口与数据契约设计（可直接落地编码）

#### 1. 平台抽象层（彻底隔离 SpatialAdapter、OpenXR 与无真机 Mock）
```csharp
using System;
using UnityEngine;

namespace StarlightCoSleep.XRFacade
{
    public enum SpacePresentationMode { SharedWindow, FullSpace }
    public enum InputIntent { Confirm, CancelOrBack, ToggleMenu, ToggleMute, Recenter, HoldVoiceStart, HoldVoiceEnd, EmergencyExit }
    public enum TrackingHealth { Normal, HandsLost, SpaceTrackingLost, HmdRemoved }

    public interface IXRPlatformFacade
    {
        SpacePresentationMode CurrentSpaceMode { get; }
        TrackingHealth CurrentHealth { get; }
        bool IsPassthroughAvailable { get; }

        event Action<InputIntent> OnInputIntent;
        event Action<TrackingHealth> OnTrackingHealthChanged;

        void RequestSpaceMode(SpacePresentationMode mode);
        bool TryPlaceBedsideAnchor(Vector3 desiredWorldPos, out Pose safeAnchoredPose);
        Pose GetHeadPose();
        void TriggerGentleHaptic(float intensity01, float durationSec);
    }
}
```

#### 2. 好友跨空间共眠极简低频同步协议（< 0.5 KB/s，零隐私泄露）
```csharp
using System;

namespace StarlightCoSleep.CoSleepNet
{
    public enum CoSleepSyncEventType
    {
        Join, Ready, PostureChanged, EmoteTriggered, SoundscapeChanged,
        EnterQuietMode, RequestLightsOut, Leave, Heartbeat
    }

    /// <summary>
    /// 严禁包含任何 VST 画面、空间网格、精确骨骼坐标或原始音频。
    /// </summary>
    [Serializable]
    public struct CoSleepEventPacket
    {
        public string roomCode;         // 4位数字房间号
        public string anonMemberId;     // 会话级匿名随机ID
        public int sequence;            // 单调递增序号
        public long unixTimeMs;
        public CoSleepSyncEventType eventType;
        public string avatarPresetId;   // 预设二次元形象ID 或 "LightOrbOnly"
        public int posturePreset;       // 0=坐姿, 1=半躺, 2=休息态
        public string emoteId;          // "Wave", "GoodnightHeart", "None"
        public string soundscapeId;     // 本地同步播放的音景ID，不传音频流
    }

    public interface ISessionTransport
    {
        bool IsConnected { get; }
        event Action<CoSleepEventPacket> OnRemotePacketReceived;
        event Action<string> OnDisconnectedNeutral; // 仅返回中性原因，绝不推断对方睡着

        void ConnectRoom(string roomCode, string avatarPresetId);
        void SendEvent(CoSleepEventPacket packet);
        void DisconnectGracefully();
    }
}
```

#### 3. 诚实监测本地存储模型（强制来源标签与无痕模式）
```csharp
using System;
using System.Collections.Generic;

namespace StarlightCoSleep.Data
{
    public enum DataSourceTag
    {
        MrSessionLog,            // [来源：本次 MR 会话]
        UserSelfReport,          // [来源：用户晨起自评]
        BedsideRelativeAmbient,  // [来源：床边相对环境波动（零原音）]
        ExternalWearableImport   // [来源：外部穿戴设备估算]
    }

    [Serializable]
    public sealed class SleepRecordEntry
    {
        public string recordId;
        public string dateIso;
        public string mode;                     // SoloCompanion / FriendCoSleep / AudioOnly / PowerNap
        public DataSourceTag sessionSource = DataSourceTag.MrSessionLog;
        public int durationMinutes;
        public string ritualUsed;
        public List<string> activeSoundscapes = new();
        public bool completedFadeOut;

        // 晨起 45s 轻自评
        public bool hasMorningReport;
        public DataSourceTag reportSource = DataSourceTag.UserSelfReport;
        public int restFeeling1To5;
        public List<string> disturbanceTags = new();
        public string optionalFriendNote;
    }
}
```

---

## 三、 二次元角色（VRM 1.0）暗光渲染与防穿模管线

### 3.1 角色资产硬指标（确保 Micro-OLED 暗场高颜值且稳帧）
- **模型来源与合规**：选用开源/可商用合规的 **VRM 1.0** 治愈系居家睡衣模型（如通过 VRoid Studio 定制宽松针织家居服+云朵抱枕），提前核查许可证并写入开源仓库 `THIRD_PARTY_NOTICES.md`。
- **性能预算**：
  - 三角面数：**15,000 – 25,000 Tris**；
  - 材质/DrawCall：合并纹理图集，角色总 Draw Call **≤ 4**；
  - 骨骼与物理：标准 Humanoid 骨骼 + 极简 `VRM10SpringBone`（仅保留前刘海与马尾/衣角低频阻尼微动，**禁用全身重型布料碰撞**）；
  - BlendShapes：必备 `Blink_L/R`、`Neutral`、`Happy_Gentle`、`Relaxed_EyesClosed`、`Yawn`、`Aa/Ih/Ou/Ee/Oh`（口型）。

### 3.2 暗光卧室融光着色策略（避免角色“惨白假悬浮”）
在 `MToon10 (URP)` 基础上通过 `MaterialPropertyBlock` 统一注入夜间调光参数，与 `SleepGuide` 的四级亮度阶梯完全同步：
- `_Color` 与 `_ShadeColor` 随 `Tone (0→3)` 乘算衰减系数 `1.0 → 0.73 → 0.52 → 0.25`；
- 混入暖琥珀色乘算 `_NightWarmTint = (1.0, 0.84, 0.68)`（约 2000K–2200K）；
- Rim Light（边缘光）强度压低至 `0.15–0.25` 且仅保留柔和暖金色，确保在纯黑 Micro-OLED 背景或昏暗 VST 卧室中轮廓清晰却绝不刺眼。

### 3.3 安全保护球、离线口型与深度 MR 同步约束
- **0.95m 防贴脸保护球**：在 `VrmCompanionRig.SetAnchorPose()` 中强制校验 `Vector3.Distance(candidatePos, headPos) >= 0.95f`；若用户向角色靠近至 `< 0.85m`，角色自动平滑降低不透明度至 `0.35` 并柔和后退复位，彻底消除穿模与贴脸感。
- **与 UE5 主线保持一致的深度 MR 底线**：若启用 Unity 备选路线，同样通过不可变 `RoomSnapshot` + 床沿有限平面每眼遮挡裁片 + 床面/柜顶局部椭圆 Unlit 接触阴影 + 墙角折转/柜边裁齐微光 + 暗光四态滞回（候选 1s → 锁定 → 短暂下降 0.5–1s 缓冲 → 跳变当帧隐藏）保证真 MR 质感，严禁退化为“透明背景悬浮贴纸”；无真机时使用合成卧室（Tier 2）回放验证。
- **零延迟离线振幅口型（`EnvelopeLipSync`）**：采样角色 `AudioSource.GetOutputData(samples, 0)` 计算 30ms 滑动窗口 RMS 振幅，经低通平滑后直接映射至 `Aa/Ou` BlendShape 权重；当角色处于静默态或关闭语音时直接禁用 `Update()` 零开销。

---

## 四、 房间 3D 声景工坊与低频好友联机落地细节

### 4.1 三独立音轨与空间化混音
建立 `SleepAudioMixer.mixer`，包含三条严格隔离的 Group：
1. `Ambience`（默认上限 `-14 dB`）：挂载 `窗边细雨 / 壁炉微火 / 松林夜风 / 远方潮汐` 4 个 3D `SpatialSoundNode`，拖拽改变与头部距离时实时映射 `AudioSource.volume` 与 `reverbZoneMix`；
2. `CompanionVoice`（默认上限 `-12 dB` + 内置 Limiter 防突发爆音）：承载星汐轻语 TTS/预录温和语音，支持一键独立静音；
3. `SoftCue`（默认上限 `-20 dB`）：极轻纸鹤升空风铃、同步熄灯柔音，结束阶段零响铃。

### 4.2 好友共眠轻量联机与单机演示方案
- **极简中继服（约 80 行 Node.js WebSocket）**：仅按 `roomCode` 维护内存房间字典（最多 2 人），转发 `CoSleepEventPacket` JSON，**不落盘任何数据、不存聊天记录、断连 30 秒自动销毁房间**。
- **单机/无网/模拟器双人演示器（`MockDualClientTransport`）**：按下模拟器快捷键（或调试面板按钮）即可在本地自动模拟一名“远方好友”依次执行：`加入房间 → 切换雨声音景 → 隔空挥手 → 进入安静模式 → 同步熄灯 → 模拟断线中性提示`，保证赛场无网或单头显也能 100% 稳定展示好友模式！

---

## 五、 17 天逐阶段研发 WBS 与交付验收 Checklist

### 5.1 17 天冲刺 WBS（对标 2026-12-19 截稿）

| 阶段 | 天数 | 核心任务拆解 | 阶段完成标志 |
| :--- | :---: | :--- | :--- |
| **Phase 1：骨架与平台隔离** | Day 1–3 | 创建 `StarlightCoSleep` 目录与 `XRFacade` 接口；接入现有 `Yunqi` 的 `SpatialCamera` 双空间切换与三姿态面板；搭起隐私透明开场页 | Play-to-PICO 模拟器零报错启动，Shared/Full Space 切换正常 |
| **Phase 2：星汐角色与导入** | Day 4–6 | 导入合规 VRM 1.0 角色；调通 `MToon10` 四级暗光暖色融合、0.95m 保护球、坐/半躺/呼吸/打哈欠渐睡动画；落地 URP 羽化天窗与**烦恼纸鹤**微仪式 | 单人「星汐」在床侧自然融光呼吸，纸鹤可升入天窗消散 |
| **Phase 3：声景与收敛闭环** | Day 7–9 | 搭建 3 独立 `AudioMixer` 轨 + 房间 3D 声源光珠拖拽；完成 `CompanionBehaviorFSM` 四态收敛（含反依赖话术库）与 45s 无铃声渐隐摘镜 | 跑通 10 分钟单人完整睡前体验，Shared Space 窗口边陪伴可用 |
| **Phase 4：好友同频岛联机** | Day 10–12 | 实现 `WebSocketTransport` + 80 行中继房服 + `MockDualClientTransport` 单机模拟；完成入房隐私清单、好友化身状态同步、同步熄灯与中性断线礼仪 | 模拟器双开或单机模拟完整演示好友加入→同频雨声→熄灯→断线降级 |
| **Phase 5：诚实监测与复盘** | Day 13–14 | 实现 `LocalPrivacyStore`（含无痕模式与一键清除）、45s 晨起快评、带来源铭牌的 **3D 睡眠梦境球 / 双人星空岛**、单变量微调与 Power Nap 晨光轻唤 | 晨起闭环与 3D 立体复盘交互顺滑，来源标签清晰 |
| **Phase 6：降级压测与封包** | Day 15–17 | 暗光手势/追踪丢失/低电量降级全测；Unity Profiler 帧率与内存排查；纯英文路径构建最终 Android APK；录制 3 分钟 Demo 视频与开源整理 | APK 在 PICO OS 6 模拟器独立安装运行零崩溃，材料齐全 |

### 5.2 构建与验收硬检查项
- [ ] **路径检查**：最终 Android Build 在纯 ASCII 英文路径副本下完成，避免中文路径触发 Gradle/NDK 异常。
- [ ] **隐私自检**：检查 `AndroidManifest.xml`，**绝不申请非必要定位/后台长驻录音/摄像头原图上传权限**；无痕模式开启后确认本地零文件写入。
- [ ] **性能自检**：角色 + 天窗 + 3 颗光珠同屏下 Draw Calls ≤ 35，无明显 GC Alloc 抖动，面板隐藏后粒子与无关脚本暂停更新。
- [ ] **降级自检**：通过调试面板一键触发 `HandsLost`、`SpaceTrackingLost`、`Disconnected`、`HmdRemoved` 四类异常，均无闪烁、无弹窗惊吓、可顺畅退出。
