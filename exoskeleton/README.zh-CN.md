<a href="https://afdian.com/item/4e6314aef53e11f1bcc3525400c8052f"><img align="right" width="240" src="../assets/afdian.png" alt="爱发电 · 主播的铁碗"></a>

# EXOSKELETON

**一个放进游戏目录就生效的 `dxgi.dll`：把桌面合成器从“Unity 2018 时代的游戏 → 竖屏”这条路上拿掉。**

[English](README.md) · [下载 v5.3](https://github.com/TOTO-git-q/renaissance/releases/tag/exoskeleton-v5.3) · [实测结果](bench/RESULTS.md)

如果它帮你省下了一帧，欢迎在[爱发电](https://afdian.com/item/4e6314aef53e11f1bcc3525400c8052f)投喂一碗饭。

音游手台（触摸环、按键台、自制街机面板）一毫秒内就能把你的这一下报上去，可判定所依据的那块屏幕跟不上。

Unity 2018 及更早版本做的游戏，用的是老式 BitBlt 交换链出图。这样的游戏一旦跑在转成竖屏的显示器上，Windows 就没法把画面直接交给显示器，只能由桌面合成器（DWM）每帧拷一遍、转个方向，再按桌面自己的节拍送上屏。在我们的测试机上，这让画面的中位延迟达到 **42 ms，也就是 60 Hz 下整整 2.5 帧，一直落在你的手后面**。4.8 小时真实游玩、1,015,637 帧，帧帧如此。

玩家一直靠调判定偏移来凑合。偏移只能抵掉固定的那部分延迟。合成器的时钟和机台显示器的时钟对不齐时会丢帧、压帧，这部分偏移抵不掉。如果显卡的出图硬件不支持旋转，开独占全屏也没用。在我们的 RTX 5060 笔记本显卡上，转成竖屏的显示器即使用真正的独占全屏，照样要走合成，延迟 48 ms。

EXOSKELETON 在系统边界上解决这个问题，不改游戏的任何一个文件。

![EXOSKELETON 的出图路径](docs/singularity-zh.svg)

## 怎么做到的

1. **接管。** `dxgi.dll` 放在游戏 exe 旁边，Windows 会优先加载它，而不是系统自带的 DXGI。它导出和系统 DXGI 一样的 20 个函数：17 个原样转发，3 个工厂函数（`CreateDXGIFactory`、`1`、`2`）套了一层，以便接管 `CreateSwapChain` 和 `CreateSwapChainForHwnd`。游戏照旧画它的 2160×3840。
2. **先挂看门狗。** 等游戏跑稳（90 帧）后，先启动 `singularity_watchdog.exe`。看门狗盯着游戏进程，不管游戏怎么结束，正常退出、崩溃还是被任务管理器强杀，它都会把显示器转回竖屏。看门狗起不来，就一下都不转。
3. **转回原生方向。** 把竖屏显示器切回面板原生的横向扫描（Windows 方向 0）。
4. **开传送门。** 在这块显示器上盖一个无边框、置顶的窗口，它带一条 `FLIP_DISCARD`、`SCALING_NONE` 交换链。每帧用一次 HLSL 绘制，把游戏画面转 90° 或 270° 放进去，所以竖着的屏幕上看起来和原来一模一样。
5. **对准显示器的 vblank 提交。** 没东西可合成了，Windows 就把传送门升级成 *Hardware: Independent Flip*，显示引擎直接扫描出游戏那一帧。

同一个 DLL 里还有：

- **音频**：挂钩 `IMMDevice::Activate`。设备接受的话，把游戏的 WASAPI 音频流改成 16-bit PCM 独占、4 ms 缓冲；不接受就退回 RAW 共享模式，绕过厂商的音效处理链。
- **调度**：0.5 ms 定时器精度、高优先级进程，渲染线程和音频线程挂 MMCSS。

整个 DLL 只有 60 KB C++，不依赖 C 运行库、.NET 或任何 Mod 加载器。

## 每个函数

![EXOSKELETON v5.3 的全部函数，按所在线程分组](docs/functions-zh.svg)

除了系统的 20 个导出，DLL 还有两个给 Mod 用的：`ExoskeletonQueryState`（@21）填一块 64 字节的实时状态，`ExoskeletonSetBootHold`（@22）让启动动画先按住传送门，最多 5,400 帧。

最后一次更新 v5.3（2026-12-09）改了这些，也就是图里贴着黄色标签的地方：

- 默认节拍改成 `Present(1, 0)` 加可等待交换链，最大帧延迟 1。撕裂提交要手动开 `singularity_tearing=1`。
- 游戏窗口一旦跑到传送门上面，传送门会在一秒内把自己拉回最上层。
- `Present(DXGI_PRESENT_TEST)` 由传送门回答，而不是压在下面的游戏窗口。
- 提交失败会逐级退让而不是直接报错：撕裂模式退回 `Present(1, 0)`，被遮挡就拉起传送门，连续 60 帧失败就把屏幕交还给游戏自己的交换链。
- 日志只在出警告时写盘，打歌时一个字都不写。

## 实测

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/latency-dark.svg">
  <img alt="提交到上屏的延迟中位数：原版 42.16 ms，只升级翻转模型 23.21 ms，EXOSKELETON 0.50 ms" src="docs/latency-light.svg">
</picture>

PresentMon 2.6，Unity 2018.4 游戏真实游玩，4K 60 Hz 显示器竖装，RTX 5060 笔记本显卡：

| 出图路径 | 帧数 | 出图模式 | p50 ms | p99 ms | 最大 ms | 丢帧 |
|---|---|---|---|---|---|---|
| 原版：Unity BitBlt 交换链，DWM 合成 | 1,015,637（4.8 小时，13 局） | 100.0% Composed: Copy with GPU GDI | **42.16** | 51.81 | 653.66 | 2,185（7.6/分钟） |
| 只升级成翻转模型，DWM 仍在合成 | 1,729（30 秒） | 100.0% Composed: Flip | **23.21** | 30.43 | 46.58 | 21（42.1/分钟） |
| EXOSKELETON 传送门（v4.1，撕裂提交） | 1,793（30 秒） | 100.0% Hardware: Independent Flip | **0.50** | 4.05 | 4.59 | 0（0.0/分钟） |

为了把原因单独拎出来，我们在同一台显示器上跑了一个最小的 D3D11 探针程序（每行 6 秒）：

| 出图路径 | 帧数 | 出图模式 | p50 ms | p99 ms | 最大 ms | 丢帧 |
|---|---|---|---|---|---|---|
| 竖屏（旋转 270°），独占全屏，垂直同步 | 350 | 100.0% Composed: Flip | **48.09** | 66.20 | 66.35 | 5 |
| 原生横屏，无边框翻转，撕裂提交 | 353 | 97.5% Hardware: Independent Flip | **0.54** | 33.37 | 50.06 | 3 |
| 原生横屏，独占全屏，垂直同步 | 358 | 100.0% Hardware: Independent Flip | **32.91** | 33.12 | 33.17 | 0 |

探针结果说明问题就出在旋转上。显示器转着的时候，连独占全屏都要走合成；转回原生方向，同一个程序就拿到了独立翻转。第三行说明光有独立翻转还不够：普通的垂直同步提交仍然要等大约两次刷新，什么时候提交和怎么翻转同样要紧。

**这些数字说明了什么、没说明什么：**

- 这里的“延迟”是 PresentMon 的 `msUntilDisplayed`，从游戏调用 `Present` 算到这一帧上屏。不包括游戏自己处理输入和逻辑的时间，也不包括显示器像素的响应时间。
- 原版那一行合并了 13 局真实游玩（2026-11-03 至 11-05）。其余两行游戏数据是真实游玩中截取的 30 秒（2026-12-08、12-09）。
- 0.50 ms 那一行是 v4.1 在撕裂提交模式（`singularity_tearing=1`）下测的。这个模式下，传送门先通过 D3DKMT 等到 vblank，然后马上提交。
- 这里发布的 v5.3 保留了这个模式，但**默认改成了 `singularity_tearing=0`**：在可等待交换链上 `Present(1, 0)`，最大延迟 1 帧，永不撕裂，延迟应当不超过一次刷新。**v5.3 默认模式目前还没有 PresentMon 实测。**
- 以上全部来自同一台机器：RTX 5060 笔记本显卡加 Intel Arc 140T 核显，Windows 11，43 英寸 4K 60 Hz 显示器竖装。

上面每个数字都由 [`bench/analyze.py`](bench/analyze.py) 从原始抓包重新算出（只用 Python 标准库）。5 份抓包在 [`bench/captures`](bench/captures)，13 局原版数据的汇总在 [`bench/baseline`](bench/baseline)，原始 CSV（275 MB，压缩后 45 MB）附在 Release 里。

```
cd exoskeleton/bench
python analyze.py                          # 重算 RESULTS.md 和 docs/latency-*.svg
python analyze.py --baseline-raw <文件夹>    # 连原版汇总也从原始 CSV 重算
```

## 验证过什么、没验证什么

- 只在一个游戏上验证过：Windows 11 x64 上的一款 Unity 2018.4 D3D11 游戏（`Sinmai.exe`）。这个游戏申请的是 `SWAP_EFFECT_DISCARD`，即 BitBlt 模型。较新的 Unity 版本在 D3D11 下[默认就用翻转模型](https://docs.unity3d.com/ScriptReference/PlayerSettings-useFlipModelSwapchain.html)。
- v5.3 里有三项只对 `Sinmai.exe` 开放，因为只在它上面验证过：传送门、音频接管、开机自愈。
- 在 ini 里设 `any_process=1`，其他 64 位 D3D11 游戏也能用上交换链升级，以及 `scanline`、`waitable`、`native` 三种节奏模式，但传送门暂时不会对它们生效。
- 传送门会在游戏运行期间改变显示器方向。万一显示器停在了横屏，到 Windows 设置 → 显示 → 显示器方向 改回来即可。

## 安装

1. 从 [Release](https://github.com/TOTO-git-q/renaissance/releases/tag/exoskeleton-v5.3) 下载 `exoskeleton-v5.3-x64.zip`，用 `SHA256SUMS.txt` 核对一下。
2. 把 `dxgi.dll`、`singularity_watchdog.exe`、`SinmaiFlip.ini` 复制到游戏 exe 旁边。
3. 在 `SinmaiFlip.ini` 里填好竖屏显示器的 `target_display` 和 `self_heal_*`。这样即使硬断电，下次启动也能把方向修回来。画面上下颠倒的话，切换一下 `rotate_flip180`。
4. 启动游戏。前 90 帧过后，显示器会切换一次到横向扫描，画面随即恢复正立。游戏退出时显示器转回竖屏。
5. 在 exe 旁边的 `SinmaiFlip.log` 里看到 `PROJECT SINGULARITY ACTIVE` 就说明生效了。

卸载就是删掉这三个文件。配置文件沿用历史名字 `SinmaiFlip.ini`。

### 已经装好 amdaemon + MaiChartManager + AquaMai？

那一套一样都不用改。EXOSKELETON 只是 `Sinmai.exe` 旁边的一个 `dxgi.dll`，和 MelonLoader 的 `version.dll` 并排放着，amdaemon 根本不会加载它。

![在已经跑着 amdaemon、MaiChartManager、AquaMai 的环境里加上 EXOSKELETON](docs/install-zh.svg)

图里要改的设置汇总在这里。`Sinmai.exe` 旁边的 `AquaMai.toml`（用 MaiChartManager 的 AquaMai 设置改也是同几项）：

```toml
[GameSystem.Window]
Windowed = false
Width = 2160     # 你的屏幕，竖着量的分辨率
Height = 3840
#ExclusiveFullscreen = false   # 保持注释：独占全屏会绕过 EXOSKELETON

#[Tweaks.LockFrameRate]        # 保持注释：EXOSKELETON 已经在给每一帧定节拍
```

`start.bat` 里让 `sinmai.exe -monitor N` 指向竖屏。如果 AquaMai 开了 `[GameSystem.Sound] EnableExclusive = true`，声卡就让给它：

```ini
[SinmaiFlip]
audio_mode=off
```

## 编译

只需要 LLVM（`clang++`、`lld-link`、`llvm-dlltool`），不需要 Windows SDK，也不需要 MSVC 运行库：

```
powershell -ExecutionPolicy Bypass -File exoskeleton/src/build.ps1   # 输出到 exoskeleton/src/build/
```

Release 里的二进制已经用这份源码重新编译核对过，除了 PE 链接时间戳以外逐字节一致。

## 许可

[MIT](../LICENSE)。Made by TOTO-git-q，powered by antigravity。

示意图借用了《主播女孩重度依赖》（NEEDY GIRL OVERDOSE）的画风，KAngel 以同人形式出场，出处见 [docs/CREDITS.md](docs/CREDITS.md)。
