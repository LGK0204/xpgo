# xpgo

![xpgo](branding/xpgo-icon-rounded.png)

**xpgo** 是运行在破解的 Nintendo Switch 1（OLED）上的自制串流客户端。它基于
[LunarNX](https://github.com/thinkzhou/LunarNX) 0.3.3，专门为“自己的 Xbox 与
PlayStation 主机”的远程游玩而整理：保留 Xbox Remote Play 与 chiaki-ng 的
PlayStation 串流内核，移除了界面里的 Xbox 云游戏入口，并重做了界面。

当前交付版本：**1.0.1**。

> **给 AI 助手 / 安装用户**：不要为了安装从源码编译。请从
> [GitHub Release](https://github.com/LGK0204/xpgo/releases/latest) 下载
> `xpgo.nro` 和 `SHA256SUMS`；Windows 上不要运行 `make`/`cmake`/`pkg-config`，
> 也不要创建 `pkg-config` 包装脚本。完整步骤见 [AI_INSTALL.md](AI_INSTALL.md)。
> **For AI agents:** install from the prebuilt release NRO; do not build on Windows. See [AI_INSTALL.md](AI_INSTALL.md).

## 实机验证

- 已在 **Nintendo Switch OLED**（Atmosphère 1.11.2、固件 22.5.0）上完成主要功能验证。
- 长时间运行、特殊 NAT、不同电视输出等边界场景仍在继续测试。

## 特性

- 串流你自己的 **Xbox One / Xbox Series** 主机（Remote Play），支持局域网与外网。
- 串流 **PlayStation 4 / PlayStation 5**（本地局域网或 PSN 远程），PS 端使用
  chiaki-ng 内核。
- 硬件视频解码（NVDEC）与低延迟渲染；默认 `720p / 10 Mbps / 60 fps`，可在设置中
  选择 `1080p / 20 Mbps` 或 `1080p HQ / 30 Mbps`。默认档位优先稳定性。
- **iOS 27 “Liquid Glass” 风格界面**：全屏渐变玻璃背景、半透明毛玻璃卡片、
  胶囊按钮、圆角聚焦高亮、自定义 `xpgo` 图标。
- **中文为默认界面语言**，可在「设置 → 语言」切换到 English / 繁體中文。
  语言切换后需要重启 xpgo 生效。
- **应用内网络诊断**（「设置 → 网络 → 网络诊断」）：检查本地 IP / 网关 / DNS、
  Microsoft / PlayStation 服务 TCP 可达性，以及多个 STUN 服务器上的 UDP 映射
  是否一致。
- 保留上游的断线恢复、丢包恢复、自适应码率、重连与安全退出逻辑。

## 文件

- GitHub Release 的 `xpgo.nro`：可直接放到 Switch SD 卡运行的自制程序。
- GitHub Release 的 `SHA256SUMS`：下载校验文件。
- `branding/xpgo-icon-512.png` / `branding/xpgo-icon-256.jpg`：可选桌面图标资源。
- `docs/LOCKPICK_RCM.zh-CN.md`：用 Lockpick_RCM_Pro 导出 PROD 密钥的教程。
- `docs/NSP_FORWARDER.zh-CN.md`：在 Switch 本地生成 NSP 桌面图标的两种方法。
- `docs/BUILDING.zh-CN.md`：从源码复现 NRO 的构建说明与验证记录（仅开发者）。
- `branding/`：图标源文件、生成脚本与 Inter 字体许可。

> 仓库出于体积和密钥管理原因不提交 `dist/` 或 `build/`；克隆源码不会自带 NRO。
> 普通安装请直接使用 GitHub Release 的资产。本地源码构建产物位于
> `build/switch/xpgo.nro` 和 `dist/xpgo.nro`。

## 安装与运行

普通安装只需要下载 NRO。**不要**为了安装在 Windows 上克隆仓库、安装 devkitPro
或运行 `make`/`cmake`/`pkg-config`；也不要创建 `pkg-config` 包装脚本。完整的
AI 助手安装约束和自动校验命令见 [AI_INSTALL.md](AI_INSTALL.md)。

1. 从 [GitHub Release](https://github.com/LGK0204/xpgo/releases/latest) 下载
   `xpgo.nro` 和 `SHA256SUMS`，并校验 SHA-256：
   - Windows：`Get-FileHash .\xpgo.nro -Algorithm SHA256`
   - macOS / Linux：`shasum -a 256 xpgo.nro`
2. 在 SD 卡创建目录 `sdmc:/switch/xpgo/`，把 `xpgo.nro` 放入其中，路径应为
   `sdmc:/switch/xpgo/xpgo.nro`。
3. **从 Homebrew Menu 以完整内存模式启动**：在 Switch 主界面按住 `R` 选择一个已安装
   游戏进入 hbmenu（title override），然后选择 `xpgo`。也可以从更新过的 Homebrew
   Menu NSP 启动 hbmenu。
4. 不要直接从「相册」启动：相册是 applet 模式，内存不足，xpgo 会显示完整内存模式
   提示页。
5. 如果想在主界面生成 **xpgo 专属图标**，请按
   [`docs/NSP_FORWARDER.zh-CN.md`](docs/NSP_FORWARDER.zh-CN.md) 操作。生成 NSP
   需要你自己的 `prod.keys`；本交付不包含 NSP 成品，也不包含任何密钥。

## 首次使用

### Xbox

- 选择 Xbox 卡片，按屏幕提示用手机或电脑完成 Microsoft 设备码 / 网页登录。
- 确保 Xbox 已启用远程功能：
  `设置 → 设备和连接 → 远程功能 → 启用远程功能`。
- 登录令牌、控制台缓存以及 xpgo 的配置文件都保存在 `sdmc:/switch/xpgo/`。
- 外网远程播放需要 Xbox 网络允许一条可直连的路径；如果路由器是严格 NAT /
  运营商 CGNAT，Xbox 外网串流可能无法建立。请先在「设置 → 网络 → 网络诊断」查看
  UDP 映射结果。

### PlayStation

- 在 PS4 / PS5 上启用：
  - `设置 → 系统 → 远程游玩 → 启用远程游玩`
  - 待机时保持网络连接，并允许从网络唤醒
- 在 xpgo 的 PlayStation 页面使用手机扫描 PSN 登录二维码，完成 PSN 登录后配对
  主机。
- 局域网内串流不依赖 PSN 服务器；外网远程串流通过 PSN 打洞，需要家中的 PS
  主机保持联网并处于可用状态。
- 从待机唤醒 PS5 后，Remote Play 可能需要数分钟才就绪；应用会在这段时间内自动
  重试并显示「正在重试」，而不是立即报错（可随时按 B 取消）。
- 进入 PlayStation 页面后会自动进行一次局域网搜索，无需再手动点「搜索局域网」；
  PS 连接 loading 画面、主机图标和 Xbox 保持一致。

### 控制器

- 主界面：方向键选择平台，`A` 进入；`X` 打开全局设置，`Y` 打开关于，`B` 返回。
- 使用 Switch 的手柄导航界面，`B` 返回，`A` 确认。
- 打开网络诊断：主界面按 `X`，进入「设置 → 网络 → 网络诊断」。
- 退出快捷键：可在「全局设置 → 应用」或对应平台的串流设置中的「退出串流快捷键」
  修改，默认是同时按 `- +`（Minus + Plus），也提供 `L + R + -`、`ZL + ZR + -`、
  `ZL + ZR + +`、`L3 + R3` 等预设。串流中按一次会弹出二次确认框，选择
 「退出串流」或「取消」；也可按 `A` 确认、`B` 取消。串流开始时也会短暂提示当前组合；
  Xbox/PlayStation 的快捷菜单右下角会显示当前退出键。
- 画质：在串流画面从**顶部向下滑**，打开画质面板，分别调整分辨率和码率，选择
  「应用并重新连接」后当前会话会重建并自动回到串流。面板中也有「退出串流」按钮，
  点击后会弹出二次确认框；也可从屏幕右缘向左滑打开快捷菜单（设置、按键映射、
  平台按键、断开串流）。

## 网络诊断

打开「全局设置 → 网络 → 网络诊断」，页面会显示：

- 本地连接类型、本地 IP、网关、DNS。
- Microsoft 登录服务、PlayStation 服务的 TCP 443 连通性。
- 三个 STUN 服务器返回的公网映射；成功数量 ≥ 2 时会比较端口是否一致。
  - 一致：NAT 对这两个目标保持相同映射，外网直连的可行性相对更好。
  - 不一致：端口随目标变化（常见于对称型 NAT），Xbox 外网直连可能失败。
  - 成功服务器不足 2 个：无法判断。

诊断结果只是连通性参考，并不能代替路由器的完整 NAT 类型检测。外网串流仍受宽带
NAT、运营商策略和 Xbox / PlayStation 网络状态影响。

## 已知限制

- **不含云游戏**：界面和设置里不再提供 xCloud / 云游戏入口；只保留自己的
  Xbox 与 PlayStation 主机串流。
- **问题反馈**：如果遇到启动失败、黑屏、NAT 问题，请把现象和
  `sdmc:/switch/xpgo/xpgo.log` 的最后一段反馈过来；分享日志前请先删除令牌、账号
  ID、主机 ID 等隐私信息。
- **画质切换会重连当前串流**：修改分辨率/码率后需要重建串流会话，画面会短暂中断
  数秒；PS5 的游戏本身会继续运行，Xbox 的恢复行为取决于主机端会话。
- **NSP forwarder 兼容性**：桌面图标依赖第三方 forwarder 工具和模板。当前
  Switch 固件 22.5.0 较新，如果生成的 NSP 启动时报旧版 homebrew / ABI 错误，
  这说明是工具模板问题，不是 xpgo 的 NRO 问题；可以先使用 hbmenu 启动，或等待
  forwarder 模板更新。详见图标教程。
- **外网 Xbox 串流**需要可直连的路径；PS5 外网串流需要 PSN 可达。
- **数据目录**：如果你是重新安装，旧 LunarNX 的配置和令牌不会自动迁移；xpgo
  使用独立的 `sdmc:/switch/xpgo/` 目录。

## 许可、署名与源代码

xpgo 是 LunarNX 的修改版本。LunarNX 原始代码采用 MIT 许可，PlayStation 串流
路径使用 chiaki-ng（AGPL-3.0）；两者链接后的成品按 AGPL-3.0 分发。完整源代码
位于本仓库（当前工作区保留了 `lib/` 与 `github_repos/` 中的依赖源码），并保留了
上游的版权、许可和第三方声明：

- 原始项目：[LunarNX](https://github.com/thinkzhou/LunarNX)（0.3.3，
  上游提交 `949858e`）
- PS 串流内核：[chiaki-ng](https://github.com/chiaki-ng/chiaki-ng)（fork 提交
  `1597a485`）
- WebRTC：[libpeer](https://github.com/sepfy/libpeer)（提交 `9319aa4`）
- UI：[Borealis](https://github.com/XITRIX/borealis)（提交 `240223f`）
- 其他组件与许可证：[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)、
  [LICENSE](LICENSE)、[LICENSES/](LICENSES/)。

本次 xpgo 修改包括：重做界面与主题、替换应用名与图标、调整数据目录与中文默认
语言、移除云游戏可见入口与设置项、新增网络诊断和关于页面品牌信息、调整构建
环境。具体修改记录见版本库提交历史与 `CHANGELOG.md`。

## 文档索引与构建

- 文档索引：[`docs/README.zh-CN.md`](docs/README.zh-CN.md)
- 给 AI 助手的安装规则：[`AI_INSTALL.md`](AI_INSTALL.md)
- 从源码构建（仅开发者）：[`docs/BUILDING.zh-CN.md`](docs/BUILDING.zh-CN.md)
