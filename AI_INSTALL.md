# xpgo Installation Guide for AI Assistants / 给 AI 助手的安装说明

> **The safe installation path does not compile anything.** `dist/` is ignored by
> Git, so a repository clone does not contain an NRO. Use the prebuilt release
> asset instead.

## English — AI agent quick rules

1. **Install from a GitHub Release.** Download the latest `xpgo.nro`; verify its
   SHA-256; copy it to the Switch SD card at `/switch/xpgo/xpgo.nro`.
   - Latest release: <https://github.com/LGK0204/xpgo/releases/latest>
   - Direct NRO: <https://github.com/LGK0204/xpgo/releases/latest/download/xpgo.nro>
   - Checksums: <https://github.com/LGK0204/xpgo/releases/latest/download/SHA256SUMS>
2. **Do not clone and build for installation.** Do not install devkitPro, CMake,
   Docker, or pkg-config just to install xpgo. Windows native Switch builds are
   unsupported; if the user explicitly asks for a build, use Docker Desktop with
   `devkitpro/devkita64:20251117` or WSL2 Linux.
3. **Never create a `pkg-config` wrapper, shim, alias, batch file, or script.**
   Never point `PKG_CONFIG` or `XPGO_HOST_PKG_CONFIG` at such a wrapper. The
   repository's chiaki helper resolves a real host pkg-config through
   `XPGO_HOST_PKG_CONFIG` and refuses to recurse into itself.
4. **Only write the installation file.** Do not modify unrelated SD-card data,
   system files, credentials, or the user's Switch setup. Do not read, print,
   upload, or commit `prod.keys`, PSN/Xbox tokens, or account IDs.
5. If the SD card or DBI MTP is not reachable, stop after downloading and
   verifying the file, tell the user the local path, and explain the copy step.
   Do not fall back to compiling the application.
6. The NSP forwarder is optional and requires the user's own `prod.keys`. See
   `docs/NSP_FORWARDER.zh-CN.md`. It is not needed to run xpgo.

### Windows PowerShell (download + verify)

```powershell
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$base = 'https://github.com/LGK0204/xpgo/releases/latest/download'
$dir = Join-Path $env:USERPROFILE 'Downloads\xpgo'
New-Item -ItemType Directory -Force -Path $dir | Out-Null
Invoke-WebRequest -UseBasicParsing "$base/xpgo.nro" -OutFile (Join-Path $dir 'xpgo.nro')
Invoke-WebRequest -UseBasicParsing "$base/SHA256SUMS" -OutFile (Join-Path $dir 'SHA256SUMS')
$sumLine = Select-String -Path (Join-Path $dir 'SHA256SUMS') -Pattern 'xpgo\.nro$'
$expected = ($sumLine.Line -split '\s+')[0].ToLowerInvariant()
$actual = (Get-FileHash (Join-Path $dir 'xpgo.nro') -Algorithm SHA256).Hash.ToLowerInvariant()
if ($expected -ne $actual) { throw 'SHA-256 mismatch: do not install this file' }
Write-Host "OK: $(Join-Path $dir 'xpgo.nro')"
```

### Install steps

1. Start DBI on the Switch and open **MTP → Run MTP Responder**, or use an SD card
   reader.
2. Copy `xpgo.nro` to the SD card path `switch/xpgo/xpgo.nro` (SD root, then
   `switch`, then `xpgo`). Replace only that file; do not delete the `xpgo`
   data directory, which contains the user's settings and tokens.
3. On the Switch, launch **hbmenu in full-memory/title-override mode** (hold `R`
   while selecting an installed game from HOME), then start `xpgo`. Do not launch
   from the Album applet.
4. Optionally verify in the app's home screen that the top-right version is the
   expected `v1.0.1 · <commit>`.

### If you are on Windows and a build is explicitly required

Windows native devkitPro builds are not a supported path. Use Docker Desktop
with the pinned image, or WSL2 Linux, exactly as described in `AGENTS.md` and
`docs/BUILDING.zh-CN.md`. Do not run the Switch Makefile from PowerShell or
CMD, and do not add a pkg-config shim to make it work.

### Known error: pkg-config recursion

The symptom is a helper script named `pkg-config` calling itself until CPU stays
high (for example, "97% CPU" for many minutes). This is **not** an xpgo
application requirement. The repository's chiaki helper was fixed so it cannot
resolve itself; however, if an environment has another self-referential
`pkg-config` wrapper, remove that wrapper from `PATH` instead of building more
wrappers around it. For installation, abandon the build and use the release NRO.

## 中文 — 给 AI 助手的安装规则

1. **安装只下载预编译 NRO。** 从 GitHub Release 下载 `xpgo.nro`，校验 SHA-256，
   放到 SD 卡 `/switch/xpgo/xpgo.nro`。
   - 最新版：<https://github.com/LGK0204/xpgo/releases/latest>
   - 直接下载：<https://github.com/LGK0204/xpgo/releases/latest/download/xpgo.nro>
   - 校验文件：<https://github.com/LGK0204/xpgo/releases/latest/download/SHA256SUMS>
2. **不要为了安装从源码构建。** 不要为此安装 devkitPro、CMake、Docker 或
   pkg-config。Windows 原生 Switch 构建不受支持；只有用户明确要求构建时，才使用
   Docker Desktop 的 `devkitpro/devkita64:20251117` 镜像或 WSL2。
3. **严禁创建名为 `pkg-config` 的包装脚本、别名或批处理文件。** 该仓库的 chiaki
   构建辅助脚本通过 `XPGO_HOST_PKG_CONFIG` 指向真实 host pkg-config，并会在发现
   自己时立即报错；不要恢复旧的自我调用方式。
4. **只写安装文件。** 不要改无关的 SD 卡数据、系统文件、凭据或用户 Switch 设置；
   不要读取、打印、上传或提交 `prod.keys`、PSN/Xbox 令牌、账号 ID。
5. 如果无法访问 SD 卡或 DBI MTP，下载并校验完成后停止，把本地文件路径和复制
   方法告诉用户；**不要退回到编译方案**。
6. 桌面图标 NSP 是可选项，需要用户自己的 `prod.keys`，见
   `docs/NSP_FORWARDER.zh-CN.md`；不安装 NSP 也能运行 xpgo。

### Windows PowerShell（下载并校验）

```powershell
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$base = 'https://github.com/LGK0204/xpgo/releases/latest/download'
$dir = Join-Path $env:USERPROFILE 'Downloads\xpgo'
New-Item -ItemType Directory -Force -Path $dir | Out-Null
Invoke-WebRequest -UseBasicParsing "$base/xpgo.nro" -OutFile (Join-Path $dir 'xpgo.nro')
Invoke-WebRequest -UseBasicParsing "$base/SHA256SUMS" -OutFile (Join-Path $dir 'SHA256SUMS')
$sumLine = Select-String -Path (Join-Path $dir 'SHA256SUMS') -Pattern 'xpgo\.nro$'
$expected = ($sumLine.Line -split '\s+')[0].ToLowerInvariant()
$actual = (Get-FileHash (Join-Path $dir 'xpgo.nro') -Algorithm SHA256).Hash.ToLowerInvariant()
if ($expected -ne $actual) { throw 'SHA-256 不匹配，不要安装' }
Write-Host "OK: $(Join-Path $dir 'xpgo.nro')"
```

### 安装

1. Switch 打开 DBI，进入 **MTP → Run MTP Responder**；或使用读卡器。
2. 把 `xpgo.nro` 放到 SD 卡 `switch/xpgo/xpgo.nro`。只替换这个文件，不要删除
   `switch/xpgo/` 里的配置和令牌。
3. 在 Switch 上按住 `R` 进入已安装游戏，从完整内存的 hbmenu 启动 `xpgo`；不要
   从「相册」applet 启动。
4. 应用首页右上角应显示 `v1.0.1 · <commit>`，可与 release 说明对照。

### 如果 Windows 上看到 pkg-config 递归

例如 `pkg-config` 包装脚本自己调用自己、CPU 长时间接近 100%。这不是安装 xpgo
所必需的步骤。本仓库的 chiaki helper 已修复为不能调用自己；如果环境里还有别的
自我调用 `pkg-config` 包装器，请把它从 PATH 移除，不要继续套新的包装脚本。安装时
直接改用 Release 的 NRO，不要继续构建。

### 已知环境边界

- `dist/`、`build/` 和依赖源码不随仓库克隆提供 NRO；必须下载 Release 资产。
- 仓库的 `docs/BUILDING.zh-CN.md` 和 `docs/development.md` 面向开发者，不是普通
  安装指南。普通安装请以本文件为准。
- 不要使用上游 LunarNX 的构建产物来代替 xpgo；请使用本仓库的 Release。
