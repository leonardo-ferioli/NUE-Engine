<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="../../assets/nue-logo-dark.png">
    <img alt="NUE Engine 标志" src="../../assets/nue-logo-light.png" width="420">
  </picture>
</p>

<h1 align="center">NUE Engine</h1>

<h3 align="center">每一款游戏都在成为原生软件。<br>NUE 是其下的运行时。</h3>

<p align="center">
  来自任何主机的代码，在 Windows、Linux、Steam Deck、Android、iOS 和 macOS 上原生运行。
</p>

<p align="center">
  <a href="../../README.md">English</a> &middot;
  <a href="README.es.md">Español</a> &middot;
  <a href="README.pt-BR.md">Português</a> &middot;
  <b>简体中文</b> &middot;
  <a href="README.ja.md">日本語</a>
</p>

<p align="center">
  <a href="#what-is-nue-engine">它是什么</a> &middot;
  <a href="#any-console-in">主机</a> &middot;
  <a href="#every-device-out">设备</a> &middot;
  <a href="#what-does-nue-give-a-game">运行时</a> &middot;
  <a href="#upscaling-and-frame-generation">超分辨率</a> &middot;
  <a href="#how-is-a-console-layer-written">层</a> &middot;
  <a href="#build">构建</a> &middot;
  <a href="#faq">常见问题</a> &middot;
  <a href="#documentation">文档</a>
</p>

<p align="center">
  <img alt="运行于 Windows、Linux、Steam Deck、Android、iOS 和 macOS" src="../../assets/i18n/zh/badge-runs-on.svg" height="28">
  <img alt="C API，附带 C++ 封装" src="../../assets/i18n/zh/badge-api.svg" height="28">
  <img alt="基于 SDL3 和 bgfx 构建" src="../../assets/i18n/zh/badge-base.svg" height="28">
  <img alt="许可证：AGPL-3.0 或商业许可" src="../../assets/i18n/zh/badge-licence.svg" height="28">
</p>

<p align="center">
  <img alt="任何主机进，所有设备出：来自 Xbox、PlayStation、任天堂、世嘉和 Windows 的游戏经过 NUE Engine，在 Windows、Linux、Steam Deck、Android、iOS 和 macOS 上原生运行" src="../../assets/i18n/zh/hero.svg" width="860">
</p>

<a name="what-is-nue-engine"></a>

## NUE Engine 是什么？

**NUE Engine 是承载静态重编译游戏的运行时。**

静态重编译把主机游戏的机器码变成能为任何设备构建的源代码。它留在身后的，是机器本身：它的系统、图形、声音、控制器和内存。NUE 就是那台机器，只写一次。

重编译后的游戏链接到 NUE，成为原生程序。中间没有模拟器，也不需要原始硬件。

<p align="center">
  <img alt="从主机游戏到原生游戏：静态重编译器把游戏的机器码转成 C 或 C++，再与 NUE 链接" src="../../assets/i18n/zh/pipeline.svg" width="860">
</p>

<a name="any-console-in"></a>

## 任何主机进

NUE 为每一台曾有游戏为之编写的机器而建。每台机器对应一个 legacy 层，由它应答这台机器上的游戏发出的调用：它的图形 API、音频硬件、系统和内存映射。这一层之下的一切都是共用的，所以一台新主机的代价是一个层。

| 厂商 | 机器 |
|---|---|
| 微软 | Windows（Direct3D 9、Win32、DirectSound、DirectInput）、Xbox、Xbox 360、Xbox One |
| 索尼 | PlayStation、PlayStation 2、PlayStation 3、PlayStation 4、PSP |
| 任天堂 | Nintendo 64、GameCube、Wii、Wii U、Switch、Game Boy、Game Boy Color、Game Boy Advance、Nintendo DS、Nintendo 3DS |
| 世嘉 | Saturn、Dreamcast |

<p align="center">
  <img alt="legacy 层随游戏所来自的主机而变，原生 ABI 和平台层保持不变" src="../../assets/i18n/zh/legacy-layers.svg" width="860">
</p>

一个层由什么构成，见[编写 legacy 层](../LEGACY_LAYERS.md)。工作的先后顺序见[路线图](../ROADMAP.md)。

<a name="every-device-out"></a>

## 所有设备出

游戏的代码为设备而编译，NUE 在那里与它会合，带来该系统真正提供的东西：Windows、Linux、Steam Deck 上的 SteamOS、Android、iOS 和 macOS，运行在 x86-64 和 arm64 上。手机得到它的温控和帧节奏服务，Steam Deck 得到 gamescope 和 GameMode，PC 得到它自己的音频和显示栈。无论在哪里，游戏看到的都是同一套 API。

<p align="center">
  <img alt="NUE 在 Windows、Linux 与 SteamOS、Android、iOS 和 macOS 上使用的原生服务" src="../../assets/i18n/zh/native-systems.svg" width="860">
</p>

<a name="what-does-nue-give-a-game"></a>

## NUE 给游戏提供什么？

一台主机就是处理器、图形芯片、声音芯片、手柄和系统。重编译后的游戏仍然需要其中每一样。NUE 用设备自己的来顶替它们。

<p align="center">
  <img alt="NUE Engine 的层次结构：重编译的游戏位于每台主机各自的 legacy 层之上，其下是原生 ABI 和平台层" src="../../assets/i18n/zh/runtime-stack.svg" width="860">
</p>

| 主机原有的 | NUE 给游戏的 |
|---|---|
| **处理器。** PowerPC、x86、MIPS、ARM、SuperH，以及 Game Boy 的 8 位芯片。 | 为设备重编译的游戏代码，运行在它所期望的内存里：32 位、大端序、主机自己的内存映射。 |
| **图形芯片。** Windows 和每一代 Xbox 上的 Direct3D。PlayStation 的 GPU、GS、RSX、GE 和 GNM。任天堂的 RDP、GX、GX2 和 NVN，以及其掌机的芯片。世嘉的 VDP 和 PowerVR。 | 一个渲染器，运行在 Vulkan、Direct3D 12、Direct3D 11、Metal 和 OpenGL ES 上。游戏的绘制调用和着色器被转译，纹理被转码成设备 GPU 可用的格式。 |
| **声音芯片。** DirectSound 和 XAudio、XMA、PlayStation 的 SPU、GameCube 和 Wii 的 DSP、Game Boy 的声道、SCSP 和 AICA。 | 一个混音器，带 3D 音效、HRTF 和混响，并为游戏用过的每种格式配有解码器：XMA、WMA，PlayStation、GameCube、Xbox 和 EA 的 ADPCM，Vorbis、Opus、FLAC 和 MP3。 |
| **手柄。** | 任何手柄、键盘、鼠标或触摸屏，并显示你手中手柄对应的按键图标。 |
| **系统。** 内核、光盘、记忆卡。 | 文件、存档、线程、时钟、电源和生命周期，在每台设备上都一样。 |
| **固定的屏幕。** | 任意分辨率和刷新率，由 FSR 1、FSR 2、FidelityFX CAS、NVIDIA Image Scaling、Snapdragon GSR 或 Arm ASR 进行超分。 |

新游戏和工具通过带 C++ 封装的稳定 C API 直接使用同一个运行时。NUE 自带工具（`nue_pack`、`nue_texconv`、`nue_audio`、`nue_x360_recomp`、`nue_replay`），并可安装为 SDK，项目用 `find_package(nue)` 即可找到。

一次调用是这样穿过它的：

<p align="center">
  <img alt="一次 Direct3D 9 调用从重编译后的游戏出发，经过 legacy ABI、原生 ABI 和平台层，到达 GPU" src="../../assets/i18n/zh/flow.svg" width="860">
</p>

<a name="upscaling-and-frame-generation"></a>

## 超分辨率与帧生成

NUE 上的游戏以一种尺寸绘制，以另一种尺寸显示。超分算法铺满屏幕，帧生成填满两帧之间的时间，两者都在同一个 API 和游戏菜单里的同一个开关之后。NUE 询问设备能运行什么，并选出最强的那个。

<p align="center">
  <img alt="一个超分辨率与帧生成 API，其后是 AMD FSR、NVIDIA DLSS 与 RTX Remix、Intel XeSS、Qualcomm Snapdragon GSR、Arm ASR 和 Apple MetalFX" src="../../assets/i18n/zh/upscaling.svg" width="860">
</p>

| 来自 | 超分辨率 | 帧生成及更多 |
|---|---|---|
| NUE | 双线性、双三次 和 Lanczos | |
| AMD | FidelityFX CAS、FSR 1、FSR 2、FSR 3、FSR 3.1、FSR 4 和 FSR Redstone | FSR Frame Generation、FSR Ray Regeneration、FSR Radiance Caching 和 Anti-Lag 2 |
| NVIDIA | NVIDIA Image Scaling、DLSS 1、DLSS 2、DLAA、DLSS 4 和 DLSS 4.5 | DLSS 3 Frame Generation、DLSS 3.5 Ray Reconstruction、DLSS 4 Multi Frame Generation、DLSS 4.5 Dynamic Multi Frame Generation、DLSS 5、Reflex 2 和 RTX Remix |
| Intel | XeSS 1、XeSS 2 和 XeSS 3 | XeSS Frame Generation、XeSS 3 Multi-Frame Generation 和 Xe Low Latency |
| Qualcomm | Snapdragon GSR 1、Snapdragon GSR 2 和 Adreno Neural Fusion | |
| Arm | Accuracy Super Resolution | |
| Apple | MetalFX 空间 和 时间 | MetalFX 帧插值 |

它们都使用同一套质量模式，从带抗锯齿的原生分辨率到输出的三分之一，以及 2x、3x 和 4x 的帧生成。游戏从不直接对接厂商 SDK：它把画面交给 NUE，有深度和运动矢量时一并交出。

**RTX Remix。** Remix 依据经典游戏的 Direct3D 9 绘制调用，用路径追踪重建它。NUE 的 Direct3D 9 层掌握的正是 Remix 所需的一切：游戏的每一次绘制、每一张纹理、每一盏灯和每一个摄像机，这使重编译的 Direct3D 9 游戏成为 Remix 的目标。

详情见[超分辨率](../UPSCALING.md)。

<a name="how-is-a-console-layer-written"></a>

## 主机层是怎么写出来的？

一个层对调用它的游戏了解多少，它就有多忠实。NUE 围绕一个能快速摸清这一点的循环而建：录制游戏发出的调用，存入带版本的 trace，在不运行游戏的情况下回放，再把结果与原始平台对比。有差异，就回到循环的起点。

<p align="center">
  <img alt="逆向工程循环：录制、trace、回放、对比，有差异就回到起点" src="../../assets/i18n/zh/reverse-engineering.svg" width="860">
</p>

工具和工作流程见[用 NUE 做逆向工程](../REVERSE_ENGINEERING.md)。

<a name="build"></a>

## 构建

```
git clone https://github.com/leonardo-ferioli/NUE-Engine.git
cd NUE-Engine
git submodule update --init --depth 1 third_party/SDL
cmake --preset windows-x64
cmake --build --preset windows-x64
ctest --preset windows-x64
```

预设：`windows-x64`、`windows-x86`、`linux-x64`、`android-arm64`、`ios-arm64` 和 `host-debug`。以 `-gfx` 结尾的预设（`windows-x64-gfx`、`android-arm64-gfx`、`ios-arm64-gfx`）加入图形：

```
git submodule update --init --depth 1 third_party/nue_bgfx
cmake --preset windows-x64-gfx
cmake --build --preset windows-x64-gfx
```

| 选项 | 加入什么 |
|---|---|
| `NUE_WITH_GFX` | 图形模块和超分算法 |
| `NUE_WITH_LEGACY_D3D9` | Direct3D 9 层，在 Windows 上还有 `d3d9.dll` |
| `NUE_WITH_LEGACY_DSOUND` | DirectSound 层，在 Windows 上还有 `dsound.dll` |
| `NUE_WITH_LEGACY_WIN32` | Win32 子集层和 DirectInput 层 |
| `NUE_WITH_LEGACY_X360` | Xbox 360 重编译器和 XMA 单元 |

Android AAR 及其示例应用在 [`android/`](../PLATFORM_ANDROID.md) 中用 Gradle 构建。iOS framework 在 [`ios/`](../PLATFORM_IOS.md) 中用 Xcode 构建。

<a name="faq"></a>

## 常见问题

### 什么是静态重编译？

静态重编译把游戏原始的机器码（PowerPC、x86、MIPS、ARM）提前转译为 C 或 C++ 源代码。这份源代码和其他任何程序一样，为目标设备编译。游戏的逻辑仍是开发者当初发行的那一份，变的只有运行它的处理器。

### NUE Engine 是模拟器吗？

不是。模拟器用软件重建一台主机，并在其中运行原始代码。NUE 被链接进一个已经重编译好的游戏，所以你启动的就是游戏本身。

| | 模拟器 | NUE 上的重编译游戏 |
|---|---|---|
| 游戏的代码 | 在游戏运行的同时转译 | 提前转译一次，并为设备编译 |
| 你启动的是什么 | 模拟器，由它加载游戏 | 游戏，一个原生程序 |
| 主机 | 它的硬件由软件建模 | 它的 API 由原生代码应答 |
| 运行期代码生成 | 通常是 JIT | 没有，所以适用于禁止 JIT 的系统，例如 iOS |

### NUE Engine 面向哪些主机？

Windows 游戏（Direct3D 9、Win32、DirectSound、DirectInput）、Xbox、Xbox 360、Xbox One、PlayStation 1 到 4、PSP、Nintendo 64、GameCube、Wii、Wii U、Switch、Game Boy 系列、Nintendo DS 和 3DS、Sega Saturn 和 Dreamcast。每一个都是同一个运行时上的一个 legacy 层。

### 基于 NUE 的游戏能在哪些设备上运行？

Windows、Linux、Steam Deck 上的 SteamOS、Android、iOS 和 macOS，运行在 x86-64 和 arm64 处理器上。

### NUE 与 XenonRecomp、N64Recomp 这类重编译器有什么不同？

重编译器转译游戏的代码。NUE 是转译后的代码运行的地方：游戏期望从主机得到的图形、音频、输入、存储和系统服务。NUE 也自带一个 Xbox 360 重编译器，它以 ReXenon 为起点，而 ReXenon 是 XenonRecomp 的一个分支。

### NUE 与 Wine、Proton 或 DXVK 有什么不同？

它们为未经修改的 Windows 程序应答 Windows 调用，而这个程序仍然需要一颗能运行其原始代码的处理器。NUE 被链接进重编译后的代码，所以结果是面向设备的原生程序，手机和 ARM 处理器也包括在内。和 DXVK 一样，NUE 的 Direct3D 9 层也可以作为 `d3d9.dll` 直接放到 Windows 游戏旁边。

### 我可以用 NUE 做新游戏或工具吗？

可以。原生 C API 及其 C++ 封装直接为程序提供窗口、输入、音频、存储、图形和电源服务。原生程序不链接任何 legacy 代码。

### NUE Engine 包含游戏、固件或 SDK 代码吗？

不包含。NUE 不含游戏数据，不含主机固件，也不含取自主机 SDK 的代码。重编译项目自行提供游戏文件。

### NUE Engine 是开源的吗？

是的。NUE Engine 以 GNU Affero 通用公共许可证第 3 版（AGPL-3.0）发布。在 NUE 上发行闭源游戏的工作室则改用商业许可证。两者都在 [LICENSING.md](../../LICENSING.md) 中说明。

### 在哪里可以看到现在能运行什么？

[docs/STATUS.md](../STATUS.md) 列出了每个模块、层和平台，以及其中已经测试的内容。

<a name="documentation"></a>

## 文档

从这里开始：

- [架构](../ARCHITECTURE.md)
- [原生 API](../API.md) 和 [API 变更](../API_CHANGES.md)
- [两套 ABI](../ABI.md)
- [路线图](../ROADMAP.md)
- [状态](../STATUS.md)

模块：

- [图形](../GFX.md)、[NUE 自己的 bgfx](../NUE_BGFX.md) 和 [Direct3D 9 接缝](../GFX_D3D9_SEAM.md)
- [超分辨率](../UPSCALING.md)
- [音频](../AUDIO.md)
- [纹理](../TEXTURE.md)
- [资源格式](../ASSET_FORMATS.md) 和 [`.nuepack` 格式](../NUEPACK.md)

legacy 层：

- [编写 legacy 层](../LEGACY_LAYERS.md)
- [用 NUE 做逆向工程](../REVERSE_ENGINEERING.md)
- [客户机内存](../GUEST_MEMORY.md)
- [Direct3D 9](../../src/legacy/d3d9/docs/D3D9_BGFX.md)
- [DirectSound](../LEGACY_DSOUND.md)
- [Win32 和 DirectInput](../LEGACY_WIN32.md)
- [Xbox 360](../LEGACY_X360.md)

平台：

- [Windows](../PLATFORM_WINDOWS.md)、[Linux 和 SteamOS](../PLATFORM_LINUX.md)、[Android](../PLATFORM_ANDROID.md) 和 [iOS](../PLATFORM_IOS.md)
- [平台移植](../PORTING.md)

开发 NUE：

- [参与贡献](../../CONTRIBUTING.md)
- [在仓库中工作](../AGENT_GUIDE.md)

## 基于以下项目

- **平台与图形**：[SDL3](https://github.com/libsdl-org/SDL)、[bgfx](https://github.com/bkaradzic/bgfx) 和 SPIRV-Cross。
- **纹理**：[astc-encoder](https://github.com/ARM-software/astc-encoder)、[etcpak](https://github.com/wolfpld/etcpak)、[bcdec](https://github.com/iOrange/bcdec) 和 [stb_image](https://github.com/nothings/stb)。
- **音频**：[Opus](https://github.com/xiph/opus)、[dr_flac](https://github.com/mackron/dr_libs)、[stb_vorbis](https://github.com/nothings/stb)、[minimp3](https://github.com/lieff/minimp3)、[libebur128](https://github.com/jiixyj/libebur128) 和 [libmysofa](https://github.com/hoene/libmysofa) 等。
- **Xbox 360**：重编译器以 [ReXenon](https://github.com/zer0ducksgiven/ReXenon) 为起点，它是 [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) 的一个分支。

版本、许可证和其余第三方代码按模块列出：[图形](../THIRD_PARTY_GFX.md)、[超分辨率](../../src/upscale/THIRD_PARTY_NOTICES.md)、[音频](../THIRD_PARTY_AUDIO.md)、[纹理](../THIRD_PARTY_TEXTURE.md)、[资源](../THIRD_PARTY_ASSETS.md)、[DirectSound](../THIRD_PARTY_DSOUND.md)、[Win32](../THIRD_PARTY_WIN32.md) 和 [Xbox 360](../THIRD_PARTY_X360.md)。

## 许可证

NUE Engine 是开源软件，采用 [GNU Affero 通用公共许可证第 3 版](../../LICENSE)。不以 AGPL 发布的游戏和产品可以使用商业许可证。[LICENSING.md](../../LICENSING.md) 说明了哪一种适用于你。

来自其他项目的代码保留各自的许可证。
