<a href="https://afdian.com/item/4e6314aef53e11f1bcc3525400c8052f"><img align="right" width="240" src="assets/afdian.png" alt="爱发电 · 主播的铁碗"></a>

# Renaissance

*Renaissance* is French for rebirth. This repository collects tools that give games built on older engines, and the controllers people play them with, a second life on today's Windows hardware. Every claim comes with the measurement behind it.

*Renaissance* 是法语里的“新生”。这个仓库收集一些工具，让老引擎做的游戏和玩它们的手台，在今天的 Windows 硬件上重新活一次。每个说法都附上背后的实测数据。

If something here saves you a frame, you can buy me a bowl of rice on [afdian (爱发电)](https://afdian.com/item/4e6314aef53e11f1bcc3525400c8052f). 觉得有用的话，欢迎在[爱发电](https://afdian.com/item/4e6314aef53e11f1bcc3525400c8052f)投喂一碗饭。

| Project | What it does | Measured | Release |
|---|---|---|---|
| [**EXOSKELETON**](exoskeleton/) | A drop-in `dxgi.dll` that takes the desktop compositor out of the path between a Unity 2018-era game and a portrait screen.<br>放进游戏目录即生效的 `dxgi.dll`，把桌面合成器从“Unity 2018 时代游戏 → 竖屏”的路径上拿掉。 | Present → screen, median: **42.16 ms → 0.50 ms**<br>Hardware: Independent Flip 1,793 / 1,793 frames, 0 dropped | [v5.3](https://github.com/TOTO-git-q/renaissance/releases/tag/exoskeleton-v5.3) |

License: [MIT](LICENSE).
