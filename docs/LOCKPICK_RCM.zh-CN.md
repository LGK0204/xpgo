# 用 Lockpick_RCM_Pro 导出 `prod.keys`

适用于本交付的 Switch 1（大气层 1.11.2，系统 22.5.0）。`prod.keys` 是你这台
主机的加密密钥，只应该在你自己的设备上使用。**不要把它发给我，也不要上传到公开
网盘、聊天群或代码仓库。** 生成桌面图标时，它只需要留在你的 SD 卡或你自己的电脑
上。

> 先用一句话说清楚：`prod.keys` 是给 NSP forwarder 打包工具用的；xpgo 的 NRO
> 本体不需要它，平时启动 xpgo 也不需要它。

## 准备

### 1. 准备支持 22.5.0 的 Lockpick_RCM_Pro

不要使用年代过久的普通 Lockpick_RCM。你的系统是 22.5.0，需要使用仍支持该
系统的版本。当前可用的选择：

- 直接下载 [Lockpick_RCM_Pro](https://github.com/sthetix/Lockpick_RCM_Pro) 的
  最新 release（2.2.0 及以上）；
- 或者使用 [HATS](https://github.com/sthetix/HATS/releases) /
  [Kefir](https://github.com/rashevskyv/kefir/releases) 整合包，里面通常已经带有
  `Lockpick_RCM_Pro`。

### 2. 可选但推荐：放置 Minerva

从最新 Hekate 的压缩包里取出 Minerva，放到：

```text
sdmc:/bootloader/sys/libsys_minerva.bso
```

它能让密钥提取更稳定，尤其在与 titlekey 相关的操作中。

## 导出步骤

1. 把 Lockpick_RCM_Pro 的 `.bin` payload 放到 Hekate 可以访问的位置（例如
   `sdmc:/bootloader/payloads/`），或者用你平时注入 payload 的方式启动它。
2. 进入 Hekate 后，从 **Payloads / 载荷** 菜单启动 `Lockpick_RCM_Pro`。
3. 选择从 SD 卡读取（通常会自动进行），等待它完成。完成后屏幕会提示成功。
4. 回到大气层系统，检查 SD 卡：
   - 产物通常是 `sdmc:/switch/prod.keys`；
   - 部分版本可能先把文件写到 SD 卡根目录。如果根目录有 `prod.keys`，把它移动到
     `sdmc:/switch/prod.keys`，后续 forwarder 工具默认读这个路径。
5. 建议把 `prod.keys` 备份到你自己的电脑（用于电脑端 NSP 生成），但不要分享。

## 检查

在 Switch 上可以通过 DBI、Sphaira 或任意文件管理器确认：

```text
sdmc:/switch/prod.keys
```

存在并且不是空文件即可。如果你使用 Switch 端的
[Switch-NSP-Forwarder](https://github.com/TooTallNate/switch-nsp-forwarder/releases)，
它的代码会直接读取这个路径。

## 常见问题

- **Lockpick 启动后报错或黑屏**：确认 payload 是在 Hekate / RCM 环境启动，而不是
  从 hbmenu 的 homebrew 模式启动；另外确认你用的是支持 22.5.0 的最新版本。
- **找不到 `prod.keys`**：确认 SD 卡没有被写保护，并检查根目录和 `switch/`
  两个位置。Lockpick 的输出目录在不同分支里可能不同。
- **为什么不能用旧版 homebrew 直接导出**：系统 7.0.0 以后，用户态已经无法派生
  最新密钥；必须在 boot-time payload 里做。这也是为什么需要 Lockpick_RCM_Pro 而不是
  普通 NRO。
- **密钥能给别人吗**：不要。它能解密你主机的授权内容，属于敏感密钥材料；本项目的
  forwarder 教程也不会要求你把它交出来。
