# 给 xpgo 生成主界面图标（NSP Forwarder）

目标：在 Switch 的主界面出现一个名为 **xpgo**、使用我们图标的可点击图标，点击后
直接启动 `sdmc:/switch/xpgo/xpgo.nro`。

你选择的是“不在对话中提供 `prod.keys`，而是在自己的设备上生成图标”。下面两条路线
都满足这个要求；路线 A 完全在 Switch 上完成，路线 B 用你电脑上的浏览器/工具完成。
**不需要把 `prod.keys` 发给我。**

## 前提

- `xpgo.nro` 已经放在 `sdmc:/switch/xpgo/xpgo.nro`。
- 已经按 [`LOCKPICK_RCM.zh-CN.md`](LOCKPICK_RCM.zh-CN.md) 导出
  `sdmc:/switch/prod.keys`。
- 你的 Atmosphère / 系统上已安装对应的 sigpatches。NSP forwarder 属于自定义
  NSP，通常需要它们才能安装和启动。
- 生成 NSP 只是桌面上多一个启动器；真正的程序仍然是 SD 卡上的
  `/switch/xpgo/xpgo.nro`。以后移动这个 NRO，图标也要重新生成。

## 路线 A：在 Switch 上生成（推荐，密钥不出主机）

使用 [switch-nsp-forwarder](https://github.com/TooTallNate/switch-nsp-forwarder/releases)。
截至本文写作时最新 release 是 `0.0.8`。

1. 下载 `nsp-forwarder.nro`，放到 `sdmc:/switch/nsp-forwarder.nro`。
2. 确认 `sdmc:/switch/prod.keys` 存在。
3. **以完整内存模式启动**：在主界面按住 `R`，选择一个已安装游戏进入 hbmenu
   （title override），然后在 hbmenu 中选择 `nsp-forwarder`。
   不要从「相册」直接启动它：这个工具需要完整内存模式，相册的 applet 模式不够用。
4. 在工具里选择目标 NRO：`/switch/xpgo/xpgo.nro`。工具会读取 NRO 自带的图标；
   我们的 NRO 已经嵌入了 `xpgo` 图标。
5. 填写：
   - App Title：`xpgo`
   - Publisher：`xpgo`
   - Version：`1.0.1`
   - NRO Path：`/switch/xpgo/xpgo.nro`（确保和实际文件路径完全一致）
   - Title ID：使用工具生成的随机值，不要和已安装游戏重复
   - Icon：如果工具允许替换，可选仓库里的 `branding/xpgo-icon-512.png`
6. 点击生成。工具可以生成 NSP 并安装；如果它只保存文件，就用 DBI 安装生成的
   NSP。
7. 回到主界面。如果没有马上出现图标，重启一次 Switch 或进入一次 hbmenu 再返回。

> 如果步骤 3 中的 `nsp-forwarder.nro` 本身无法在 22.5.0 启动，可以先用
> [hbpatcher](https://hbpatcher.alula.me/) 修补这个 NRO（这是社区针对旧 libnx
> homebrew 的兼容补丁），然后再试。

## 路线 B：在电脑上生成，再拷贝到 Switch

如果 Switch 端工具在 22.5.0 上不可用，可以使用

- [NSP Forwarder Generator](https://nsp-forwarder.n8.io)
- 其开源代码：[TooTallNate/switch-tools](https://github.com/TooTallNate/switch-tools)

步骤：

1. 在电脑浏览器打开上面的网站，选择 **NRO Forwarder**。
2. 选择 `xpgo.nro`（或先只填 NRO 路径），并填写：
   - App Title：`xpgo`
   - Publisher：`xpgo`
   - Version：`1.0.1`
   - NRO Path：`/switch/xpgo/xpgo.nro`
   - Icon：`branding/xpgo-icon-512.png`（仓库内图标文件）
   - Title ID：随机，避免和已有游戏冲突
3. 在 `Prod Keys` 处选择你自己的 `prod.keys`。这个文件由你的浏览器读取；该工具
   的代码是开源的。若你希望密钥完全不出 Switch，使用路线 A。
4. 生成 NSP，把 NSP 拷贝到 SD 卡，用 DBI / Sphaira 等安装器安装。
5. 回到主界面启动。

## 当前固件 22.5.0 的特别提示

你的系统是 22.5.0 + Atmosphère 1.11.2。这个组合较新；社区里一些旧的 homebrew
和旧 forwarder 模板会需要更新。提示如下：

- **如果点击 xpgo 桌面图标后报旧版 homebrew / ABI 错误**：优先确认你使用的是
  forwarder 工具的最新版本，并确认 `prod.keys` 和 NRO 路径都正确。若仍然报错，通常
  是 forwarder 工具内置的 loader 模板还没有跟上 22.5.0，而不是 xpgo.nro 本身的问题。
  这时：
  1. 用路线 B 的最新版工具重新生成；
  2. 或安装 22.5.0 兼容的 **Homebrew Menu NSP**（HATS / Kefir 整合包中的
     `games/Homebrew menu [03DB12780BD84000][v0].nsp`，用 DBI 作为游戏安装），
     从主界面进入 hbmenu 再启动 xpgo；
  3. 也可以把报错截图/错误码发给我，我再帮你判断是工具模板问题还是 NRO 问题。
- **如果 hbmenu 能启动 xpgo，但桌面图标不能**：说明 NRO 本体没问题，问题只在
  NSP forwarder 的模板/兼容性；xpgo 可以通过 hbmenu 正常使用。
- 任天堂系主机上安装自制 NSP forwarder 都有账号风险；请只在自己的机器上使用免费
  的自制软件，并自行评估风险。
- 本交付没有预先生成 NSP：生成 NSP 必须使用你主机专属的 `prod.keys`。你选择不把
  密钥交出来，这个选择是正确的。

## 参考链接

- [switch-nsp-forwarder releases](https://github.com/TooTallNate/switch-nsp-forwarder/releases)
- [NSP Forwarder Generator](https://nsp-forwarder.n8.io)
- [switch-tools 源码](https://github.com/TooTallNate/switch-tools)
- [hbpatcher（社区旧 homebrew 兼容工具）](https://hbpatcher.alula.me/)
- [HATS](https://github.com/sthetix/HATS/releases) /
  [Kefir](https://github.com/rashevskyv/kefir/releases)（包含 22.5.0 适配的
  Homebrew Menu NSP 与系统组件）
