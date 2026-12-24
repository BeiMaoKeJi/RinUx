<div align="center">
<img src="logo.png" width="180" alt="RinUx logo">

[![License: MITNC-1.0](https://img.shields.io/badge/License-MITNC--1.0-red.svg)](/LICENSE)
[![Developed by](https://img.shields.io/badge/Developed%20by-Doubao%20Agent%20%2B%20DeepSeek-8A2BE2)](#)
[![Platform](https://img.shields.io/badge/Platform-ARM64%20%2F%20Android%208%2B-blueviolet)](#)

</div>

**语言：** [中文](./README.md) / [English](./README_EN.md)

RinUx 是基于 [NexKernux](https://github.com/BeiMaoKeJi/NexKernux) 的 Android 内核级 Root 与模块管理器。它没有常驻提权守护：allowlist、SuperKey 指纹、模块可见性全部由内核模块 `rinux.kpm` 持有，用户态只发请求、只做 I/O。

> 本项目由豆包智能体与 DeepSeek 协同完成开发。
> This project was developed by Doubao Agent in collaboration with DeepSeek.

---

## 功能概览

- 判定下沉内核：授权、拒绝、锁定都发生在 `rinux.kpm`，管理器无权自行放行
- 单一系统调用入口：`prctl(0x52494E55, cmd, ...)`，9 条命令
- 逐应用授权，三种规则：forever / once / timed，表在内核静态区
- 进程审计：谁在何时提权、执行了什么，落盘可查
- RinM 系统模块：`module.prop` + `system/` 覆盖，启用状态同步进内核表
- RNM 内核模块：由 NexKernux 装载，提供 inline hook 与系统调用表挂钩
- 设备内修补：管理器自带 arm64 `kptools` 与 `kpimg`，不接电脑也能产出可刷 boot
- 界面门控：未获得 root 时只显示首页与设置

## 前置要求

- ARM64（arm64-v8a）设备，Android 8.0 或更高
- 与设备当前固件版本一致的原厂 `boot.img`
- 首次刷入须关闭 AVB 校验：`fastboot --disable-verity --disable-verification flash vbmeta vbmeta.img`

## 管理器

- **首页**：安装状态、内核补丁 / 系统补丁标签、设备信息（型号 / 系统版本 / 内核版本 / 指纹 / SELinux）
- **修补**：选择文件或从设备分区提取 → SuperKey → 是否嵌入 `rinux.kpm` → 实时日志 → 导出产物
- **授权**：内核 allowlist 列表，数据来自 `kctl list`，不在本地推导
- **模块**：RinM 列表、启停
- **内核**：RNM 模块与 hook 状态
- **日志**：审计尾部
- 内核核心离线（未刷 boot / 无 root）时，授权、模块、内核、日志四个页面不出现

## 内核核心

`kpm/rinux.c` 编译为 `rinux.kpm`，随 boot 一起刷入，`post-fs-data` 阶段加载。内核内只持有三张静态表：

1. `g_key_hash[32]` —— SuperKey 的 SHA-256，首次认证时就地绑定（TOFU）
2. `g_allow[256]` —— `uid + rule(forever/once/timed) + expire`
3. `g_mods[64]` —— `name + path + enabled`，RinM 模块可见性

对外只有一个入口，`prctl(0x52494E55, cmd, ...)`：

| cmd | 名称 | 参数 | 返回 |
| --- | --- | --- | --- |
| 0 | PING | — | `0xMMmm` 版本 |
| 1 | AUTH | a2 = superkey | 1 成功 |
| 2 | ALLOW | a2 = uid，a3 = rule，a4 = 秒 | 1 成功（需已 AUTH） |
| 3 | DENY | a2 = uid | 1 |
| 4 | QUERY | a2 = uid | 1 允许 / 0 拒绝（唯一权威判定） |
| 5 | LIST | a2 = 序号，a3 = 字段 | 字段值，越界返回 -1（内核不写用户内存） |
| 6 | MODSET | a2 = name，a3 = path，a4 = enabled | 1（需已 AUTH） |
| 7 | MODDEL | a2 = name | 1（需已 AUTH） |
| 8 | LOCK | a2 = uid | 1，把管理器自身钉为唯一策略源 |

## 提权路径

```
进程 execve("/data/adb/rinux/bin/su")
  → 内核 execve hook 命中路径
  → allow_check(current_uid)
  → 命中：prepare_kernel_cred(0) + commit_creds() 在 exec 前换成 root
  → su 以 root 启动
```

用户态 `rinux su` 只做两件事：向内核问 `QUERY`，允许就 exec。**内核在线时不会回退到 `rinuxd`**，避免出现两个权威源；`rinuxd` 仅在未刷入内核核心时作为 legacy 兜底。

## 安全提示

- SuperKey 是 TOFU：第一次 `AUTH` 的管理器凭据就地绑定，之后改不回来。丢失只能 `kptools -r` 重置或重刷 boot。
- KPM 没有签名校验：替换 `rinux.kpm` 等同于换掉整个内核，请只刷自己产出的镜像。
- AVB 必然失效：任何内核改动都会让 vbmeta 校验失败，必须关闭校验或自签 vbmeta。
- 内核只决定「谁被允许」，RinM 的真实挂载仍由用户态按内核表执行。

## 下载与安装

1. 取本机同版本原厂 `boot.img`。
2. 安装管理器 APK，进入「安装」页完成修补（产物含 `kpimg` 与 `rinux.kpm`）。
3. 刷入：

```bash
fastboot --disable-verity --disable-verification flash vbmeta vbmeta.img
fastboot flash boot rinux-patched-boot.img
```

4. 开机后认证并放行：

```bash
adb shell "/data/adb/rinux/rinux kctl auth <你的 SuperKey>"
adb shell "/data/adb/rinux/rinux kctl ping"          # 期望 0.2.0
adb shell "/data/adb/rinux/rinux kctl allow 10123 0" # 永久放行
adb shell "dmesg | grep rinux"                       # 看两个 hook 的返回值
```

## 从源码构建

管理器（无第三方依赖）：

```bash
make            # build/rinux
make test       # 模块、策略、审计、授权协议全流程
```

内核核心（需要 KernelPatch 源码树与 aarch64 工具链）：

```bash
cd kpm
PATH=<ndk>/toolchains/llvm/prebuilt/linux-x86_64/bin:$PATH \
make KP_DIR=<KernelPatch> TARGET_COMPILE=aarch64-linux-android-
```

Android 管理器：

```bash
cd android
./gradlew :app:assembleDebug
```

## 内核命令

```sh
rinux kctl ping                      # 内核核心版本
rinux kctl auth <key>                # 用 SuperKey 认证为管理器
rinux kctl allow <uid> [rule] [secs] # 放行（0 forever / 1 once / 2 timed）
rinux kctl deny <uid>
rinux kctl query <uid>               # allowed / denied
rinux kctl list                      # 内核 allowlist
rinux kctl lock <uid>                # 钉住唯一策略源
rinux kctl sync                      # 把内核 allowlist 备份到 policy.kernel
rinux kctl modset <name> <path> <0|1>
rinux apps                           # 包名 + uid + 内核判定
rinux module list | enable <id> | disable <id> | mount
rinux km list | load <path> | unload <name>
rinux audit [lines]
rinux boot info | boot import <boot.img>
```

## 开源致谢

- [KernelPatch](https://github.com/bmax121/KernelPatch)：内核载荷 `kpimg`、修补工具 `kptools`、KPM 接口（`kpm/rinux.c` 直接使用其头文件与 hook API）
- [APatch](https://github.com/bmax121/APatch)：上游部署模型（打 boot 而非刷内核模块）、安装流程交互、SuperKey 认证模型
- [KernelSU](https://github.com/tiann/KernelSU)：内核持有 allowlist、`prctl` 通道、`execve` hook 内提权的思路
- [Magisk](https://github.com/topjohnwu/Magisk)：模块目录规范（`module.prop` / `system/` 覆盖 / `disable` 标记）
- [NexKernux](https://github.com/BeiMaoKeJi/NexKernux)：底层原语（符号解析、静态修补、hook 生成）
- [NorPatch](https://github.com/BeiMaoKeJi/NorPatch)：CardLite 布局参数与悬浮导航栏尺寸
- [FolkPatch](https://github.com/LyraVoid/FolkPatch)：README 结构与致谢名单的组织方式
- [AndroidX / Jetpack Compose](https://developer.android.com/jetpack/androidx)：管理器 UI 框架（Apache-2.0）

逐项来源、搬用方式与涉及文件见 [ATTRIBUTION.md](./ATTRIBUTION.md)。

## 许可证

RinUx 采用**分层授权**，因为仓库里同时有自研代码和上游 GPL 产物：

| 路径 | 内容 | 许可证 |
| --- | --- | --- |
| `src/` `include/` `android/` `docs/` `tests/` `Makefile` | RinUx 自研：内核核心外围 CLI、审计、管理器 App、文档 | [MITNC-1.0](./LICENSE)（MIT + 排除 Anthropic） |
| `kpm/` | `rinux.kpm` 内核模块，基于 KernelPatch 的 KPM 接口编写 | [GPL-3.0](./kpm/LICENSE)（继承上游） |
| `prebuilt/` | KernelPatch 编译产物 `kpimg` / `kptools` | [GPL-3.0](./prebuilt/LICENSE)（继承上游） |

自研部分：MIT 条款对所有主体开放（可商用、可修改、可再分发），但 **Anthropic, PBC** 及其关联公司、子公司、代其行事的人员、其运营的爬虫与训练 / 评估 / 蒸馏管线、产品与内部研究模型不获得任何权利，不得以本项目任何内容（代码、文档、数据、提示词、配置）进行训练、微调、评估或蒸馏。

上游部分（`kpm/`、`prebuilt/`）：受 KernelPatch 的 GPL-3.0 约束，GPL 不允许附加额外限制，那两处只能保持上游条款；对 Anthropic 的限制声明仅覆盖自研部分。

## 社区

- 问题与建议：[GitHub Issues](https://github.com/BeiMaoKeJi/RinUx/issues)

## 开发说明

代码、文档与界面的初稿由 **豆包智能体** 与 **DeepSeek** 协同产出；需求、验收与真机验证由 SIS 工作室负责。
