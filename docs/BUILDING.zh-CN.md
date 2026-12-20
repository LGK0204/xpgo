# 构建与验证记录

> **只安装 xpgo？本文不是安装指南。** 普通用户和 AI 助手请直接下载
> [GitHub Release](https://github.com/LGK0204/xpgo/releases/latest) 的 `xpgo.nro`，
> 或阅读 [AI_INSTALL.md](../AI_INSTALL.md)。Windows 原生 Switch 构建不受支持；不要
> 为了安装创建 `pkg-config` 包装脚本。

## 交付物

GitHub Release 提供预编译 `xpgo.nro`（当前版本 `1.0.1`）和校验文件。下文记录用于
生成该发布资产的本地构建与验证方法，**不是普通安装步骤**。

本次交付的 NRO 是在 macOS arm64 上使用本地 devkitPro / devkitA64 交叉编译的
`build/switch/xpgo.nro`，构建时的 `version.txt` 为 `1.0.1`。这是一个基于
LunarNX 0.3.3 的修改版本。

> 说明：本机没有 Docker / sudo，因此本次使用的是仓库自带的原生 devkitPro 构建脚本
> 和本地提取的 devkitPro 包。这只是这次 macOS 构建的环境记录；不要把同样的原生
> 构建方法套到 Windows 上。Windows 开发者请使用 Docker Desktop 或 WSL2。CI 仍可
> 使用 `scripts/build_switch_in_container.sh` 的标准路径。

## 工具链

本次实际使用的主要版本：

- devkitA64（GCC）15.2.0
- libnx 4.12.0（firmware 21.0.0+ 的 TLS ABI 修复版本）
- switch-tools 1.13.1
- deko3d 0.5.0
- switch-ffmpeg 7.1-5（提供 FFmpeg / libswscale）
- CMake、pkg-config 使用构建环境中的 host 工具；chiaki 构建辅助脚本以
  `xpgo-pkg-config` 安装，并通过 `XPGO_HOST_PKG_CONFIG` 指向真实 host pkg-config。
  不要把它改回名为 `pkg-config` 的自我调用包装脚本
- Borealis `240223f3`
- libpeer `9319aa4`
- chiaki-ng fork `1597a48`

依赖源码位于仓库的 `lib/borealis`、`lib/libpeer`、`github_repos/chiaki-ng-fork`
（这些目录通常不提交到 Git，但当前工作区中保留着，便于直接重建和满足 AGPL 的
对应源码提供要求）。

## 从干净源码复现

本节面向开发者；普通安装请使用 Release。Windows 不支持原生 devkitPro 构建，
请使用 Docker Desktop 或 WSL2，并且不要创建 `pkg-config` 包装脚本。

1. 安装 devkitPro 的 Switch 工具链：devkitA64、libnx、switch-tools、deko3d、
   switch-cmake、switch-pkg-config，以及 `switch-ffmpeg` 7.1-5 和所需的 portlibs。
2. 拉取并固定依赖版本：

   ```bash
   ./scripts/setup_dependencies.sh
   ./scripts/setup_chiaki_dependencies.sh
   ```

3. 构建 chiaki-ng 的 Switch 库和头文件：

   ```bash
   ./tools/chiaki_switch/build_in_container.sh
   ```

   有 Docker 时也可以改用：

   ```bash
   ./tools/chiaki_switch/build_in_docker.sh
   ```

4. 构建 libpeer 相关库并编译 xpgo：

   ```bash
   ./scripts/build_switch_in_container.sh
   ```

   成功后在 `build/switch/xpgo.nro` 得到 NRO。

脚本默认会把 `APP_TITLE` 设为 `xpgo`，`APP_VERSION` 读取 `version.txt`。如果只
需要增量构建，也可以直接调用 Makefile；本次生成的 NRO 使用的关键配置是：

```bash
make -f Makefile.switch -j"$BUILD_JOBS" \
  NETWORK_DIAG=0 APP_DIAG=0 DROP_DIAG=1 LATENCY_DIAG=0 XBOX_RESPONSE_TRACE=0 \
  IPV6=0 CURL_PROVIDER=moonlight CURL_VERIFY=0 CURL_VERBOSE=0 CURL_TIMEOUT_MS=30000
```

## Windows 与 AI 助手

- **只安装**：直接使用 Release NRO，不要执行本文的构建步骤。按
  [AI_INSTALL.md](../AI_INSTALL.md) 下载、校验并复制到 `/switch/xpgo/xpgo.nro`。
- **只开发**：Windows 使用 Docker Desktop（`devkitpro/devkita64:20251117`）或
  WSL2 Linux。不要使用 Windows CMD/PowerShell 直接运行 Switch Makefile，也不要把
  devkitPro 装到系统 PATH 后自建构建工具。
- **禁止包装脚本**：不要在 PATH 中创建名为 `pkg-config` 的脚本、批处理或别名。
  本仓库的 chiaki helper 已修复自我递归；如果您的环境仍有自我调用的包装器，请把它
  从 PATH 删除，而不是再造一个包装器。递归时常见表现是 CPU 长时间接近 100%。
- 无法访问 SD 卡或 DBI MTP 时，完成下载和校验后停止，把本地文件路径交给用户；
  不要退回源码构建。

## 本次验证

已通过：

- `build/switch/xpgo.nro` 成功链接；NRO 大小约 23 MB。
- `tests/switch_nro_bss_test.py`：Switch NRO BSS = **20.4 MiB**（要求低于 32 MiB）。
- 与本次改动相关的静态/结构回归：
  `platform_navigation_ui_test.py`、`ui_redesign_structure_test.py`、
  `about_page_test.py`、`dev_bridge_client_test.py`、
  `changelog_resource_test.py`、`github_release_workflow_test.py`、
  `github_actions_switch_build_test.py`、`stream_loading_activity_test.py`、
  `stream_quick_menu_test.py`、`stream_overlay_layout_test.py`、
  `stream_presentation_lock_test.py`、`ui_lifecycle_shutdown_test.py`、
  `auth_startup_laziness_test.py`、`i18n_structure_test.py`、
  `stream_controls_quality_test.py`、`ps_page_flow_test.py`、
  `ps_launch_flow_test.py`、`stream_exit_navigation_test.py`、
  `pkg_config_wrapper_test.py`、`ai_install_docs_test.py`。
- 版本与更新资源：`version.txt` 为 `1.0.1`，`CHANGELOG.md` 与生成的
  `changelog.json` 中最新版本均为 `1.0.1`。

**实机验证结果**：用户已在一台 **Nintendo Switch OLED**（Atmosphère 1.11.2 /
固件 22.5.0）上验证主要功能可用。v1.0.1 集中修复了焦点高亮、串流退出、登录页
返回崩溃、PS5 清理崩溃与唤醒重试，并加入退出快捷键设置、顶部下滑画质面板、
PS 自动局域网搜索、PS 页面精简和统一的加载/图标风格；这一版仍需要再跑一轮
实机回归，特别是 PS5 首次连接和画质切换重连路径。

仓库中另有部分上游 host 测试依赖 Docker、可选仓库或旧的补丁脚本布局；它们没有
作为本次 NRO 的验证结论。NRO 本身已完成编译、BSS 检查和上述界面/打包相关回归。
