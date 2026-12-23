<div align="center">

# RinUx

**Kernel-based root and module management for Android. Powered by NexKernux.**

[![Platform](https://img.shields.io/badge/Arch-ARM64-green.svg)](#)
[![Core](https://img.shields.io/badge/Core-NexKernux-blueviolet.svg)](https://github.com/BeiMaoKeJi/NexKernux)
[![License](https://img.shields.io/badge/License-GPL--3.0-orange.svg?logo=gnu)](LICENSE)
[![Org](https://img.shields.io/badge/SIS%E5%B7%A5%E4%BD%9C%E5%AE%A4-BeiMaoKeJi-blue.svg)](https://github.com/BeiMaoKeJi)

**[中文](#zh) | [English](#en)**

</div>

---

<a id="zh"></a>

## 中文

[↑ English](#en)

RinUx 是基于内核的 Android 权限与模块管理方案，底座为 [NexKernux](https://github.com/BeiMaoKeJi/NexKernux)。

设计参考 Magisk、KernelSU、APatch 的成熟逻辑，实现全部独立重写。

### 功能

- SU 权限校验与授权弹窗
- 进程审计
- 系统模块挂载（RinM）
- 内核模块加载（RNM）
- 日志管理

### 组件

| 缩写 | 定位 |
|---|---|
| **RinM** | 系统模块，装载方式参考 Magisk |
| **RNM** | 内核模块，可向内核注入任意代码，提供 inline hook 与 syscall hook |

RinUx 负责上层：授权、模块、审计、界面。内核符号解析、镜像修补与挂钩原语由 NexKernux 提供。

### 许可

GPL-3.0 · ARM64

---

<a id="en"></a>

## English

[↑ 中文](#zh)

RinUx is a kernel-based permission and module manager for Android, running on [NexKernux](https://github.com/BeiMaoKeJi/NexKernux).

The design follows the proven model of Magisk, KernelSU and APatch; the implementation is rewritten from scratch.

### Features

- SU verification and grant prompts
- Process auditing
- System module mounting (RinM)
- Kernel module loading (RNM)
- Log management

### Components

| Name | Role |
|---|---|
| **RinM** | System modules, mounted in a Magisk-style way |
| **RNM** | Kernel modules; injects arbitrary code into the kernel and exposes inline hook and syscall hook |

RinUx owns the upper layer: authorization, modules, auditing, UI. NexKernux supplies symbol resolution, image patching and hook primitives.

### License

GPL-3.0 · ARM64
