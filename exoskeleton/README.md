<a href="https://afdian.com/item/4e6314aef53e11f1bcc3525400c8052f"><img align="right" width="240" src="../assets/afdian.png" alt="爱发电 · 主播的铁碗"></a>

# EXOSKELETON

**A drop-in `dxgi.dll` that takes the desktop compositor out of the path between a Unity 2018-era game and a portrait screen.**

[中文说明](README.zh-CN.md) · [Download v5.3](https://github.com/TOTO-git-q/renaissance/releases/tag/exoskeleton-v5.3) · [Measured results](bench/RESULTS.md)

If this saved you a frame, you can buy me a bowl of rice on [afdian](https://afdian.com/item/4e6314aef53e11f1bcc3525400c8052f).

Rhythm-game controllers (touch rings, button decks, home-built arcade panels) report a hit within a millisecond. The screen they are judged against does not keep up.

Games built with Unity 2018 and earlier present through a legacy BitBlt swap chain. When such a game runs on a monitor rotated to portrait, Windows cannot hand the frame to the display. The desktop compositor (DWM) copies every frame, rotates it, and shows it on the desktop's schedule. On our test machine that put the median frame **42 ms, two and a half frames at 60 Hz, behind the player's hands**. It held for all 1,015,637 frames of 4.8 hours of real play.

Players have lived with it by dialling in judgement offsets. An offset can cancel a constant delay. It cannot cancel the frames the compositor drops or holds when its clock and the cabinet monitor's clock drift apart. Exclusive fullscreen does not help either when the GPU's scan-out hardware cannot rotate. On our RTX 5060 Laptop GPU, a true exclusive-fullscreen swap chain on the rotated monitor was still composed, at 48 ms.

EXOSKELETON fixes this at the system boundary. It does not modify a single game file.

![How EXOSKELETON reaches the screen](docs/singularity-en.svg)

## How it works

1. **Interpose.** `dxgi.dll` sits next to the game executable, so Windows loads it in place of the system DXGI. It exports the same 20 functions as the system DXGI: 17 are forwarded untouched, and the three factory constructors (`CreateDXGIFactory`, `1`, `2`) are wrapped so it can take over `CreateSwapChain` and `CreateSwapChainForHwnd`. The game keeps drawing its 2160×3840 frame exactly as before.
2. **Arm a watchdog.** Once the game has settled (90 frames), it starts `singularity_watchdog.exe`. The watchdog waits on the game process and puts the monitor back to portrait however the game ends, including a crash or a Task Manager kill. If the watchdog cannot start, nothing is rotated.
3. **Unrotate.** It switches the portrait monitor to its panel's native landscape scan-out (Windows orientation 0).
4. **Open a portal.** It covers that monitor with a borderless, topmost window that owns a `FLIP_DISCARD`, `SCALING_NONE` swap chain. Each frame, one HLSL draw rotates the game's image by 90° or 270° into it, so the physical portrait screen looks the same as before.
5. **Present on the panel's vblank.** With nothing left to compose, Windows promotes the portal to *Hardware: Independent Flip*, and the display engine scans the game's frame straight out.

The same DLL also carries:

- **Audio.** It hooks `IMMDevice::Activate` and moves the game's WASAPI stream to exclusive 16-bit PCM with a 4 ms buffer when the device accepts it. Otherwise it falls back to raw shared mode, which skips the OEM effect chain.
- **Scheduling.** It sets 0.5 ms timer resolution, high process priority, and MMCSS on the render and audio threads.

It is 60 KB of C++ with no C runtime, no .NET and no mod loader.

## Every function

![Every function in EXOSKELETON v5.3, grouped by the thread it runs on](docs/functions-en.svg)

Besides the 20 system exports, the DLL has two of its own for mods: `ExoskeletonQueryState` (@21) fills a 64-byte live status block, and `ExoskeletonSetBootHold` (@22) lets a boot animation hold the portal back, for at most 5,400 frames.

What the last update, v5.3 (2026-12-09), changed. These are the yellow stickers above.

- The default pacing is `Present(1, 0)` on a waitable swap chain with a maximum frame latency of 1. Tearing is opt-in with `singularity_tearing=1`.
- If the game window ever ends up above the portal, the portal raises itself back on top within a second.
- `Present(DXGI_PRESENT_TEST)` is answered by the portal, not by the game window under it.
- Failed presents degrade instead of failing: tearing falls back to `Present(1, 0)`, an occluded portal is raised, and 60 failures in a row hand the screen back to the game's own swap chain.
- The log reaches the disk only on warnings, so nothing is written while you play.

## Measured

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/latency-dark.svg">
  <img alt="Present-to-screen latency: stock 42.16 ms, flip-model upgrade 23.21 ms, EXOSKELETON 0.50 ms (median)" src="docs/latency-light.svg">
</picture>

PresentMon 2.6, real play on a Unity 2018.4 title, 4K 60 Hz monitor mounted in portrait, RTX 5060 Laptop GPU:

| Path | Frames | Present mode | p50 ms | p99 ms | max ms | Dropped |
|---|---|---|---|---|---|---|
| Stock: Unity BitBlt swap chain, DWM composes | 1,015,637 (4.8 h, 13 sessions) | 100.0% Composed: Copy with GPU GDI | **42.16** | 51.81 | 653.66 | 2,185 (7.6/min) |
| Flip-model upgrade only, DWM still composes | 1,729 (30 s) | 100.0% Composed: Flip | **23.21** | 30.43 | 46.58 | 21 (42.1/min) |
| EXOSKELETON Singularity portal (v4.1, tearing present) | 1,793 (30 s) | 100.0% Hardware: Independent Flip | **0.50** | 4.05 | 4.59 | 0 (0.0/min) |

To isolate the cause, we ran a minimal D3D11 probe on the same monitor (6 s per row):

| Path | Frames | Present mode | p50 ms | p99 ms | max ms | Dropped |
|---|---|---|---|---|---|---|
| Portrait (rotated 270°), exclusive fullscreen, vsync | 350 | 100.0% Composed: Flip | **48.09** | 66.20 | 66.35 | 5 |
| Native landscape, borderless flip, tearing present | 353 | 97.5% Hardware: Independent Flip | **0.54** | 33.37 | 50.06 | 3 |
| Native landscape, exclusive fullscreen, vsync | 358 | 100.0% Hardware: Independent Flip | **32.91** | 33.12 | 33.17 | 0 |

The probe pins the cause on rotation. With the monitor rotated, even exclusive fullscreen is composed. With it un-rotated, the same app gets Independent Flip. The third row shows that pacing matters as much as flipping: a plain vsync present still waited about two refreshes.

**What the numbers do and do not say:**

- *Latency* is PresentMon's `msUntilDisplayed`: from the game's `Present` call to the frame reaching the screen. It does not include the game's own input and simulation time or the monitor's pixel response.
- The stock row pools 13 real sessions (2026-11-03 to 11-05). The other game rows are 30-second windows of real play (2026-12-08 and 12-09).
- The 0.50 ms row was captured on v4.1 with the tearing present (`singularity_tearing=1`). In that mode the portal waits for the vblank through D3DKMT, then presents immediately.
- v5.3, released here, keeps that mode but **defaults to `singularity_tearing=0`**: `Present(1, 0)` on a waitable swap chain with a maximum latency of one frame. It never tears, and its latency should be at most one refresh. **No PresentMon capture of the v5.3 default exists yet.**
- All of this comes from one machine: RTX 5060 Laptop GPU plus Intel Arc 140T, Windows 11, a 43-inch 4K 60 Hz monitor in portrait.

Every number above is recomputed from the raw captures by [`bench/analyze.py`](bench/analyze.py) (standard library only). The five captures are in [`bench/captures`](bench/captures). The 13 stock sessions are summarised in [`bench/baseline`](bench/baseline), and their raw CSVs (275 MB, 45 MB zipped) are attached to the release.

```
cd exoskeleton/bench
python analyze.py                          # rebuilds RESULTS.md and docs/latency-*.svg
python analyze.py --baseline-raw <folder>  # also rebuilds the stock summary from the raw CSVs
```

## What is validated, and what is not

- It has been validated on one title: a Unity 2018.4 D3D11 game (`Sinmai.exe`) on Windows 11 x64. That game asks for `SWAP_EFFECT_DISCARD`, the BitBlt model. Newer Unity versions [default to the flip model](https://docs.unity3d.com/ScriptReference/PlayerSettings-useFlipModelSwapchain.html) for D3D11.
- In v5.3, three parts are enabled only for `Sinmai.exe`, the one executable they were validated on: the Singularity portal, the audio path, and the startup self-heal.
- With `any_process=1` in the ini, any other 64-bit D3D11 game gets the swap-chain upgrade and the `scanline`, `waitable` and `native` pacers. The portal does not engage for it yet.
- The portal changes your monitor's orientation while the game runs. If the monitor is ever left in landscape, set it back under Windows Settings → Display → Display orientation.

## Install

1. Download `exoskeleton-v5.3-x64.zip` from the [release](https://github.com/TOTO-git-q/renaissance/releases/tag/exoskeleton-v5.3) and compare it against `SHA256SUMS.txt`.
2. Copy `dxgi.dll`, `singularity_watchdog.exe` and `SinmaiFlip.ini` next to the game executable.
3. In `SinmaiFlip.ini`, set `target_display` and the `self_heal_*` values for your portrait monitor. They let the next launch repair the orientation after a hard power-off. If the picture comes out upside down, flip `rotate_flip180`.
4. Start the game. After its first 90 frames, the monitor switches to landscape scan-out once and the picture comes back upright. When the game exits, the monitor returns to portrait.
5. Check `SinmaiFlip.log` next to the executable for `PROJECT SINGULARITY ACTIVE`.

To uninstall, delete the three files. The config file keeps its historical name, `SinmaiFlip.ini`.

### Already running amdaemon + MaiChartManager + AquaMai?

Nothing in that stack has to change. EXOSKELETON lives in its own `dxgi.dll` next to `Sinmai.exe`, beside MelonLoader's `version.dll`, and amdaemon never loads it.

![Adding EXOSKELETON to a setup that already runs amdaemon, MaiChartManager and AquaMai](docs/install-en.svg)

The settings from the chart in one place. In `AquaMai.toml` next to `Sinmai.exe` (MaiChartManager's AquaMai settings edit the same keys):

```toml
[GameSystem.Window]
Windowed = false
Width = 2160     # your panel's portrait resolution
Height = 3840
#ExclusiveFullscreen = false   # keep commented: exclusive fullscreen bypasses EXOSKELETON

#[Tweaks.LockFrameRate]        # keep commented: EXOSKELETON already paces every frame
```

In `start.bat`, point `sinmai.exe -monitor N` at the portrait screen. If AquaMai's `[GameSystem.Sound] EnableExclusive = true`, give it the sound card:

```ini
[SinmaiFlip]
audio_mode=off
```

## Build

The build needs LLVM only (`clang++`, `lld-link`, `llvm-dlltool`), with no Windows SDK and no MSVC runtime:

```
powershell -ExecutionPolicy Bypass -File exoskeleton/src/build.ps1   # -> exoskeleton/src/build/
```

The release binaries were rebuilt from this source. They match byte for byte except the PE link timestamp.

## License

[MIT](../LICENSE). Made by TOTO-git-q, powered by antigravity.

The diagrams borrow the look of NEEDY GIRL OVERDOSE and show its KAngel as fan art; see [docs/CREDITS.md](docs/CREDITS.md).
