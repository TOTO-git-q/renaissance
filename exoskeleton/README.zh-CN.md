<a href="https://afdian.com/item/4e6314aef53e11f1bcc3525400c8052f"><img align="right" width="240" src="../assets/afdian.png" alt="爱发电 · 主播的铁碗"></a>

# EXOSKELETON

**放进游戏目录就生效的 `dxgi.dll`。Unity 2018 及更早的游戏跑在竖屏上不再经过桌面合成器：提交到上屏中位延迟 42.16 ms → 0.50 ms。**

[English](README.md) · [下载 v5.3](https://github.com/TOTO-git-q/renaissance/releases/tag/exoskeleton-v5.3) · [实测结果](bench/RESULTS.zh-CN.md)

如果它帮你省下了一帧，欢迎在[爱发电](https://afdian.com/item/4e6314aef53e11f1bcc3525400c8052f)投喂一碗饭。

![EXOSKELETON 的出图路径](docs/singularity-zh.svg)

## 做法

1. **接管**：`dxgi.dll` 放在游戏 exe 旁边，代替系统 DXGI 加载。20 个导出里 17 个原样转发，`CreateDXGIFactory` / `1` / `2` 包一层，接管 `CreateSwapChain` 和 `CreateSwapChainForHwnd`。游戏本身不改。
2. **看门狗**：第 90 帧启动 `singularity_watchdog.exe`。游戏退出、崩溃、被强杀后，由它把显示器转回竖屏。看门狗起不来就不转屏。
3. **转回原生方向**：显示器切到面板原生的横向扫描（方向 0）。
4. **传送门**：盖一个全屏、无边框、置顶的窗口，带 `FLIP_DISCARD` + `SCALING_NONE` 交换链，每帧一次 HLSL 绘制转 90° / 270°。
5. **vblank 提交**：传送门拿到 *Hardware: Independent Flip*，显示引擎直接扫描出游戏画面。

同一个 DLL 里还有：

- **音频**：挂钩 `IMMDevice::Activate`，设备支持就改成 16-bit PCM 独占、4 ms 缓冲，不支持就用 RAW 共享模式。
- **调度**：0.5 ms 定时器精度、高优先级，渲染和音频线程挂 MMCSS。

60 KB C++，不依赖 C 运行库、.NET 和 Mod 加载器。

## 全部函数

![EXOSKELETON v5.3 的全部函数，按所在线程分组](docs/functions-zh.svg)

另外两个给 Mod 用的导出：`ExoskeletonQueryState`（@21）返回 64 字节实时状态；`ExoskeletonSetBootHold`（@22）让启动动画按住传送门，最多 5,400 帧。

v5.3（2026-12-09）改动，图里贴黄色标签的地方：

- 默认 `Present(1, 0)` + 可等待交换链，最大帧延迟 1；撕裂提交改成手动开 `singularity_tearing=1`。
- 游戏窗口跑到传送门上面时，一秒内拉回。
- `Present(DXGI_PRESENT_TEST)` 由传送门回答。
- 提交失败逐级退让：撕裂退回 `Present(1, 0)`，被遮挡拉起传送门，连续 60 帧失败交还游戏自己的交换链。
- 日志只在警告时写盘，游玩时零写入。

## 实测

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/latency-dark.svg">
  <img alt="提交到上屏的延迟，10 种出图路径：原版 42.16 ms，EXOSKELETON 0.50 ms（中位数）" src="docs/latency-light.svg">
</picture>

测试机：

| | |
|---|---|
| 笔记本 | Lenovo YOGA Pro 16 IAH10（83L0） |
| CPU | Intel Core Ultra 7 255H |
| 内存 | 32 GB LPDDR5 6400 MT/s |
| 显卡 | NVIDIA GeForce RTX 5060 Laptop GPU + Intel Arc 140T |
| 系统 | Windows 11 专业版 26300 |
| 竖屏 | Philips 438P1，43 英寸 4K 60 Hz，竖装（旋转 270°），接 RTX 5060 |
| 抓包 | PresentMon 2.6 |

游戏，Unity 2018.4（`Sinmai.exe`）真实游玩：

| 出图路径 | 帧数 | 出图模式 | p50 ms | p95 ms | p99 ms | 最大 ms | 丢帧 |
|---|---|---|---|---|---|---|---|
| 原版：Unity BitBlt 交换链，DWM 合成 | 1,015,637（4.8 小时，13 局） | 100.0% Composed: Copy with GPU GDI | **42.16** | 50.52 | 51.81 | 653.66 | 2,185（7.6/分钟） |
| 只升级翻转模型（v1.0），DWM 仍在合成 | 1,729（30 秒） | 100.0% Composed: Flip | **23.21** | 30.33 | 30.43 | 46.58 | 21（42.1/分钟） |
| 翻转模型 + SetRotation(270) 预旋转（v2.0），第 1 次 | 1,791（30 秒） | 100.0% Composed: Flip | **58.96** | 66.89 | 72.62 | 76.03 | 262（525.6/分钟） |
| 翻转模型 + SetRotation(270) 预旋转（v2.0.1），第 2 次 | 1,646（30 秒） | 100.0% Composed: Flip | **28.54** | 36.56 | 37.99 | 46.73 | 174（349.0/分钟） |
| 预旋转 + D3DKMT 锁 vblank + 撕裂提交（v3.0） | 1,644（30 秒） | 100.0% Composed: Flip | **33.30** | 33.38 | 33.41 | 49.93 | 75（150.3/分钟） |
| EXOSKELETON 传送门（v4.1，撕裂提交） | 1,793（30 秒） | 100.0% Hardware: Independent Flip | **0.50** | 2.71 | 4.05 | 4.59 | 0（0.0/分钟） |

最小 D3D11 探针，同一台显示器：

| 出图路径 | 帧数 | 出图模式 | p50 ms | p95 ms | p99 ms | 最大 ms | 丢帧 |
|---|---|---|---|---|---|---|---|
| 竖屏（旋转 270°），独占全屏，垂直同步 | 350（6 秒） | 100.0% Composed: Flip | **48.09** | 49.63 | 66.20 | 66.35 | 5（51.1/分钟） |
| 原生横屏，无边框翻转 + 撕裂，窗口只有 1280×720（没声明 DPI 感知） | 475（8 秒） | 100.0% Composed: Flip | **33.31** | 33.39 | 33.42 | 35.14 | 23（174.1/分钟） |
| 原生横屏，无边框翻转 + 撕裂，盖满全屏 | 353（6 秒） | 97.5% Hardware: Independent Flip | **0.54** | 3.72 | 33.37 | 50.06 | 3（30.1/分钟） |
| 原生横屏，独占全屏，垂直同步 | 358（6 秒） | 100.0% Hardware: Independent Flip | **32.91** | 33.08 | 33.12 | 33.17 | 0（0.0/分钟） |

- 延迟 = PresentMon `msUntilDisplayed`，从 `Present` 调用到上屏，不含游戏自身的输入处理和显示器像素响应。
- 原版：13 局真实游玩（2026-11-03 至 11-05）。其余游戏行：真实游玩中截取的 30 秒（2026-12-08、12-09）。
- 预旋转两次是同一做法，中间改了两处：v2.0.1 修正画面方向；显示模式从 59.94 Hz 改成 60 Hz。
- v3.0 带了 `ALLOW_TEARING`，竖屏下照样被 DWM 合成（`AllowsTearing = 0`）。
- 探针第 2 行没声明 DPI 感知，300% 缩放下窗口只有 1280×720，没盖满就被合成。
- 0.50 ms 是 v4.1、`singularity_tearing=1` 测的。v5.3 默认 `singularity_tearing=0`，**还没有 PresentMon 实测**。

所有数字由 [`bench/analyze.py`](bench/analyze.py) 从原始抓包重算（只用 Python 标准库）。9 份抓包在 [`bench/captures`](bench/captures)，原版 13 局汇总在 [`bench/baseline`](bench/baseline)，原始 CSV（275 MB，压缩后 45 MB）在 Release 里。

```
cd exoskeleton/bench
python analyze.py                          # 重算 RESULTS*.md、results.json 和 docs/latency-*.svg
python analyze.py --baseline-raw <文件夹>    # 连原版汇总也从原始 CSV 重算
```

## 适用范围

- 只在一个游戏上验证过：Windows 11 x64 上的 Unity 2018.4 D3D11 游戏 `Sinmai.exe`，用的是 `SWAP_EFFECT_DISCARD`（BitBlt 模型）。较新的 Unity 在 D3D11 下[默认用翻转模型](https://docs.unity3d.com/ScriptReference/PlayerSettings-useFlipModelSwapchain.html)。
- 传送门、音频接管、开机自愈只对 `Sinmai.exe` 开放。
- `any_process=1` 时，其他 64 位 D3D11 游戏可以用交换链升级和 `scanline` / `waitable` / `native` 节奏模式，没有传送门。
- 万一显示器停在横屏：Windows 设置 → 显示 → 显示器方向 改回竖屏。

## 安装

1. 从 [Release](https://github.com/TOTO-git-q/renaissance/releases/tag/exoskeleton-v5.3) 下载 `exoskeleton-v5.3-x64.zip`，用 `SHA256SUMS.txt` 核对。
2. 把 `dxgi.dll`、`singularity_watchdog.exe`、`SinmaiFlip.ini` 丢到游戏 exe 旁边。
3. `SinmaiFlip.ini` 里填竖屏的 `target_display` 和 `self_heal_*`，硬断电后下次启动会自动转回竖屏。画面倒了就改 `rotate_flip180`。
4. 启动游戏。第 90 帧后屏幕闪一下，之后正常显示。退出游戏后显示器转回竖屏。
5. `SinmaiFlip.log` 里有 `PROJECT SINGULARITY ACTIVE` 就是生效了。

卸载：删掉这三个文件。

### 已经装了 amdaemon + MCM + AquaMai 那一大堆东西？

原来的都不用动。EXOSKELETON 就是 `Sinmai.exe` 旁边多一个 `dxgi.dll`，跟 MelonLoader 的 `version.dll` 放一起，amdaemon 不会加载它。

![在已经装了 amdaemon、MCM、AquaMai 的环境里加上 EXOSKELETON](docs/install-zh.svg)

`Sinmai.exe` 旁边的 `AquaMai.toml`（用 MCM 的 AquaMai 设置改也是这几项）：

```toml
[GameSystem.Window]
Windowed = false
Width = 2160     # 竖屏的分辨率
Height = 3840
#ExclusiveFullscreen = false   # 保持注释：开了独占全屏 EXOSKELETON 等于没装

#[Tweaks.LockFrameRate]        # 保持注释：出帧节奏交给 EXOSKELETON
```

`start.bat` 里 `sinmai.exe -monitor N`，N 填竖屏是第几块屏。AquaMai 开了音频独占（`[GameSystem.Sound] EnableExclusive = true`）的话，EXOSKELETON 的音频关掉：

```ini
[SinmaiFlip]
audio_mode=off
```

## 编译

只要 LLVM（`clang++`、`lld-link`、`llvm-dlltool`），不需要 Windows SDK 和 MSVC 运行库：

```
powershell -ExecutionPolicy Bypass -File exoskeleton/src/build.ps1   # 输出到 exoskeleton/src/build/
```

Release 里的二进制用这份源码重编过，除 PE 链接时间戳外逐字节一致。

## 许可

[MIT](../LICENSE)。Made by TOTO-git-q，powered by antigravity。示意图画风来自《主播女孩重度依赖》，出处见 [docs/CREDITS.md](docs/CREDITS.md)。
