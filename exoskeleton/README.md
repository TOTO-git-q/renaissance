<a href="https://afdian.com/item/4e6314aef53e11f1bcc3525400c8052f"><img align="right" width="240" src="../assets/afdian.png" alt="爱发电 · 主播的铁碗"></a>

# EXOSKELETON

**A drop-in `dxgi.dll`. Unity 2018-era games on a portrait screen no longer go through the desktop compositor: present-to-screen median 42.16 ms → 0.50 ms.**

[中文说明](README.zh-CN.md) · [Download v5.3](https://github.com/TOTO-git-q/renaissance/releases/tag/exoskeleton-v5.3) · [Measured results](bench/RESULTS.md)

If this saved you a frame, you can buy me a bowl of rice on [afdian](https://afdian.com/item/4e6314aef53e11f1bcc3525400c8052f).

![How EXOSKELETON reaches the screen](docs/singularity-en.svg)

## How it works

1. **Interpose**: `dxgi.dll` next to the game executable loads in place of the system DXGI. Of its 20 exports, 17 are forwarded; `CreateDXGIFactory` / `1` / `2` are wrapped to take over `CreateSwapChain` and `CreateSwapChainForHwnd`. The game is not modified.
2. **Watchdog**: at frame 90 it starts `singularity_watchdog.exe`, which turns the monitor back to portrait when the game exits, crashes or is killed. No watchdog, no rotation.
3. **Unrotate**: the monitor switches to its panel's native landscape scan-out (orientation 0).
4. **Portal**: a full-screen, borderless, topmost window with a `FLIP_DISCARD` + `SCALING_NONE` swap chain; one HLSL draw per frame rotates the image 90° / 270°.
5. **Present on vblank**: the portal gets *Hardware: Independent Flip*; the display engine scans the game's frame out directly.

Also in the same DLL:

- **Audio**: hooks `IMMDevice::Activate`; exclusive 16-bit PCM with a 4 ms buffer when the device accepts it, raw shared mode otherwise.
- **Scheduling**: 0.5 ms timer resolution, high priority, MMCSS on the render and audio threads.

60 KB of C++. No C runtime, no .NET, no mod loader.

## Every function

![Every function in EXOSKELETON v5.3, grouped by the thread it runs on](docs/functions-en.svg)

Two extra exports for mods: `ExoskeletonQueryState` (@21) returns a 64-byte live status block; `ExoskeletonSetBootHold` (@22) lets a boot animation hold the portal back, for at most 5,400 frames.

v5.3 (2026-12-09) changes, the yellow stickers above:

- Default pacing `Present(1, 0)` on a waitable swap chain, maximum frame latency 1. Tearing is opt-in: `singularity_tearing=1`.
- If the game window ends up above the portal, the portal is raised back within a second.
- `Present(DXGI_PRESENT_TEST)` is answered by the portal.
- Failed presents degrade: tearing falls back to `Present(1, 0)`, an occluded portal is raised, 60 failures in a row hand back to the game's own swap chain.
- The log hits the disk only on warnings; nothing is written during play.

## Measured

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/latency-dark.svg">
  <img alt="Present-to-screen latency across 10 paths: stock 42.16 ms, EXOSKELETON 0.50 ms (median)" src="docs/latency-light.svg">
</picture>

Test machine:

| | |
|---|---|
| Laptop | Lenovo YOGA Pro 16 IAH10 (83L0) |
| CPU | Intel Core Ultra 7 255H |
| Memory | 32 GB LPDDR5 6400 MT/s |
| GPU | NVIDIA GeForce RTX 5060 Laptop GPU + Intel Arc 140T |
| OS | Windows 11 Pro 26300 |
| Portrait screen | Philips 438P1, 43-inch 4K 60 Hz, mounted in portrait (rotated 270°), on the RTX 5060 |
| Capture | PresentMon 2.6 |

Game, real play on a Unity 2018.4 title (`Sinmai.exe`):

| Path | Frames | Present mode | p50 ms | p95 ms | p99 ms | max ms | Dropped |
|---|---|---|---|---|---|---|---|
| Stock: Unity BitBlt swap chain, DWM composes | 1,015,637 (4.8 h, 13 sessions) | 100.0% Composed: Copy with GPU GDI | **42.16** | 50.52 | 51.81 | 653.66 | 2,185 (7.6/min) |
| Flip-model upgrade (v1.0), DWM still composes | 1,729 (30 s) | 100.0% Composed: Flip | **23.21** | 30.33 | 30.43 | 46.58 | 21 (42.1/min) |
| Flip model + SetRotation(270) pre-rotation (v2.0), run 1 | 1,791 (30 s) | 100.0% Composed: Flip | **58.96** | 66.89 | 72.62 | 76.03 | 262 (525.6/min) |
| Flip model + SetRotation(270) pre-rotation (v2.0.1), run 2 | 1,646 (30 s) | 100.0% Composed: Flip | **28.54** | 36.56 | 37.99 | 46.73 | 174 (349.0/min) |
| Pre-rotation + D3DKMT vblank lock + tearing present (v3.0) | 1,644 (30 s) | 100.0% Composed: Flip | **33.30** | 33.38 | 33.41 | 49.93 | 75 (150.3/min) |
| EXOSKELETON Singularity portal (v4.1, tearing present) | 1,793 (30 s) | 100.0% Hardware: Independent Flip | **0.50** | 2.71 | 4.05 | 4.59 | 0 (0.0/min) |

Minimal D3D11 probe, same monitor:

| Path | Frames | Present mode | p50 ms | p95 ms | p99 ms | max ms | Dropped |
|---|---|---|---|---|---|---|---|
| Portrait (rotated 270°), exclusive fullscreen, vsync | 350 (6 s) | 100.0% Composed: Flip | **48.09** | 49.63 | 66.20 | 66.35 | 5 (51.1/min) |
| Native landscape, borderless flip + tearing, window 1280×720 (no DPI awareness) | 475 (8 s) | 100.0% Composed: Flip | **33.31** | 33.39 | 33.42 | 35.14 | 23 (174.1/min) |
| Native landscape, borderless flip + tearing, full screen | 353 (6 s) | 97.5% Hardware: Independent Flip | **0.54** | 3.72 | 33.37 | 50.06 | 3 (30.1/min) |
| Native landscape, exclusive fullscreen, vsync | 358 (6 s) | 100.0% Hardware: Independent Flip | **32.91** | 33.08 | 33.12 | 33.17 | 0 (0.0/min) |

- Latency = PresentMon `msUntilDisplayed`, from the `Present` call to the frame reaching the screen; excludes the game's own input handling and the monitor's pixel response.
- Stock: 13 real sessions (2026-11-03 to 11-05). Other game rows: 30-second windows of real play (2026-12-08, 12-09).
- The two pre-rotation runs use the same method. Between them: v2.0.1 fixed the picture orientation, and the display mode went from 59.94 Hz to 60 Hz.
- v3.0 presents with `ALLOW_TEARING`; the portrait screen is still composed by DWM (`AllowsTearing = 0`).
- Probe row 2 did not declare DPI awareness; at 300 % scaling its window came out 1280×720, did not cover the screen, and was composed.
- 0.50 ms was captured on v4.1 with `singularity_tearing=1`. v5.3 defaults to `singularity_tearing=0`; **no PresentMon capture of that default yet**.

Every number is recomputed from the raw captures by [`bench/analyze.py`](bench/analyze.py) (standard library only). The nine captures are in [`bench/captures`](bench/captures). Stock summary: [`bench/baseline`](bench/baseline). Raw stock CSVs (275 MB, 45 MB zipped) are attached to the release.

```
cd exoskeleton/bench
python analyze.py                          # rebuilds RESULTS*.md, results.json and docs/latency-*.svg
python analyze.py --baseline-raw <folder>  # also rebuilds the stock summary from the raw CSVs
```

## Scope

- Validated on one title: a Unity 2018.4 D3D11 game (`Sinmai.exe`) on Windows 11 x64, `SWAP_EFFECT_DISCARD` (BitBlt model). Newer Unity versions [default to the flip model](https://docs.unity3d.com/ScriptReference/PlayerSettings-useFlipModelSwapchain.html) for D3D11.
- The portal, the audio path and the startup self-heal are enabled only for `Sinmai.exe`.
- With `any_process=1`, other 64-bit D3D11 games get the swap-chain upgrade and the `scanline` / `waitable` / `native` pacers, without the portal.
- If the monitor is ever left in landscape: Windows Settings → Display → Display orientation.

## Install

1. Download `exoskeleton-v5.3-x64.zip` from the [release](https://github.com/TOTO-git-q/renaissance/releases/tag/exoskeleton-v5.3) and check it against `SHA256SUMS.txt`.
2. Drop `dxgi.dll`, `singularity_watchdog.exe` and `SinmaiFlip.ini` next to the game executable.
3. In `SinmaiFlip.ini`, set `target_display` and `self_heal_*` for the portrait monitor so a hard power-off is repaired on the next launch. Upside down: flip `rotate_flip180`.
4. Start the game. The screen blinks once after frame 90. On exit the monitor returns to portrait.
5. `SinmaiFlip.log` shows `PROJECT SINGULARITY ACTIVE` when it works.

Uninstall: delete the three files.

### Already running amdaemon + MCM + AquaMai?

Keep all of it. EXOSKELETON is one more `dxgi.dll` next to `Sinmai.exe`, beside MelonLoader's `version.dll`. amdaemon never loads it.

![Adding EXOSKELETON to a setup that already runs amdaemon, MCM and AquaMai](docs/install-en.svg)

`AquaMai.toml` next to `Sinmai.exe` (MCM's AquaMai settings edit the same keys):

```toml
[GameSystem.Window]
Windowed = false
Width = 2160     # your panel's portrait resolution
Height = 3840
#ExclusiveFullscreen = false   # keep commented: with exclusive fullscreen EXOSKELETON does nothing

#[Tweaks.LockFrameRate]        # keep commented: EXOSKELETON already paces the frames
```

In `start.bat`, `sinmai.exe -monitor N` with N = the portrait screen. If AquaMai's audio exclusive is on (`[GameSystem.Sound] EnableExclusive = true`), turn EXOSKELETON's audio off:

```ini
[SinmaiFlip]
audio_mode=off
```

## Build

LLVM only (`clang++`, `lld-link`, `llvm-dlltool`); no Windows SDK, no MSVC runtime:

```
powershell -ExecutionPolicy Bypass -File exoskeleton/src/build.ps1   # -> exoskeleton/src/build/
```

The release binaries were rebuilt from this source and match byte for byte except the PE link timestamp.

## License

[MIT](../LICENSE). Made by TOTO-git-q, powered by antigravity. Diagram style after NEEDY GIRL OVERDOSE, see [docs/CREDITS.md](docs/CREDITS.md).
