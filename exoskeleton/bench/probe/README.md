# Probe

`probe_singularity.cpp` is the minimal D3D11 app behind the probe rows in [RESULTS.md](../RESULTS.md). It was built with the same LLVM flags as `src/build.ps1`, against the older `dxgi_min.h` kept here. Its target display is hard-coded as `\\.\DISPLAY5`, which was the portrait monitor on the test machine.

Each run was captured with `PresentMon-2.6.0-x64.exe --process_id <pid> --v1_metrics --timed 6`. The runs went in this order:

0. An earlier build without per-monitor DPI awareness, display in native landscape: borderless flip + tearing for 10 s. At 300 % scaling its window came out 1280×720 -> `probe_landscape_window_not_covering.csv`. That build is not kept here; the source below declares `PER_MONITOR_AWARE_V2`.
1. Display in portrait (orientation 270°): `probe_singularity.exe exclusive` -> `probe_portrait_exclusive_fullscreen.csv`
2. Display switched to native landscape 3840×2160: `probe_singularity.exe borderless` -> `probe_landscape_borderless_flip_tearing.csv`
3. Same landscape display: `probe_singularity.exe exclusive` -> `probe_landscape_exclusive_fullscreen.csv`
