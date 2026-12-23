<div align="center">

# RinUx

**一套基于内核的 Android Root 解决方案**

[![Org](https://img.shields.io/badge/SIS%E5%B7%A5%E4%BD%9C%E5%AE%A4-BeiMaoKeJi-blue.svg)](https://github.com/BeiMaoKeJi)
[![Platform](https://img.shields.io/badge/Platform-Android-green.svg)](#)
[![Depends](https://img.shields.io/badge/Depends-NexKernux-blueviolet.svg)](https://github.com/BeiMaoKeJi/NexKernux)
[![License](https://img.shields.io/badge/License-GPL--3.0-orange.svg?logo=gnu)](LICENSE)

</div>

---

## 简介

RinUx 提供 Root 的**上层部分**：模块系统、SU 授权与权限管控。内核层的解析、修补与挂钩交给 [NexKernux](https://github.com/BeiMaoKeJi/NexKernux)，两者分工明确。

整体设计参考 Magisk、KernelSU、APatch 的成熟思路，但代码为独立重写实现，不直接复用其源码。

> 本项目由 **豆包智能体 + DeepSeek** 协同完成开发。

## 组成

| 组件 | 定位 | 能力 |
|---|---|---|
| **RinM** | 用户态模块系统 | 支持类 Magisk 的系统模块：挂载式文件替换、模块启停、开机脚本、模块仓库装装卸卸 |
| **RNM** | 内核模块层 | 支持加载内核模块，向内核注入任意代码，提供 `inline-hook` 与 `syscall-table-hook` 能力 |

- **RinM** 面向普通改装需求：改系统文件、装模块、跑脚本，不需要动内核符号。
- **RNM** 面向深度需求：挂钩内核函数、拦截系统调用、注入自定义逻辑。

## 依赖

**RinUx relies on NexKernux.**

内核符号解析、静态镜像修补、运行时代码注入、hook 原语均由 [NexKernux](https://github.com/BeiMaoKeJi/NexKernux) 提供。没有 NexKernux，RNM 无法工作。

```
RinUx (Root 框架 / SU / 模块)
   └── NexKernux (内核补丁与挂钩原语)
```

## 与常见方案的关系

| | Magisk | KernelSU | APatch | RinUx |
|---|---|---|---|---|
| 实现层级 | 用户态 + 挂载 | 内核（GKI 模块） | 内核补丁 | 内核 + 用户态双栈 |
| 模块系统 | Magisk 模块 | 兼容 Magisk 模块 | 兼容 Magisk 模块 | RinM（类 Magisk） |
| 内核代码注入 | — | 有限 | KernelPatch | RNM（任意注入） |
| hook 能力 | — | kprobe | KernelPatch | inline-hook / syscall-table-hook |

## 状态

早期阶段，设计文档与实现持续补充中。

## 许可

GPL-3.0 © SIS 工作室 · [BeiMaoKeJi](https://github.com/BeiMaoKeJi)
