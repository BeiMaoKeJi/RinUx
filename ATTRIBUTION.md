# 来源与借鉴声明

本仓库不是从零发明。内核载荷、修补工具、部分内核 API 和授权模型都有明确来源，这里把「直接搬用」「参考后重写」「原创」分开写清楚，不混在一起含糊过去。

上游版权归各自作者所有，本仓库未移除任何上游版权声明。因为分发 KernelPatch 的编译产物，RinUx 整体以 **GPL-3.0** 发布。

## 一、直接使用（源码级搬用 / 直接编译产物）

以下内容不是我们写的，是上游源码编出来的，或直接按上游接口调用。

| 上游 | 地址 | 在本仓库的形态 | 搬用方式 | 涉及路径 |
| --- | --- | --- | --- | --- |
| KernelPatch | https://github.com/bmax121/KernelPatch | `kpimg` | **直接编译其 `kernel/` 源码**。逻辑未改，只在 `kernel/Makefile` 的 `CFLAGS` 追加 `-fno-stack-protector`，因为用 GCC 11 交叉编译时缺 `__stack_chk_guard` | `prebuilt/kpimg`、`android/app/src/main/assets/kpimg` |
| KernelPatch | 同上 | `kptools` | **直接编译其 `tools/` 源码**，两份：宿主 `linux-x86_64`、设备 `arm64`（NDK 28 编）。CLI 参数规范沿用上游 | `prebuilt/kptools-linux-x86_64`、`android/app/src/main/assets/kptools-arm64` |
| KernelPatch | 同上 | KPM 编程接口 | `rinux.c` 直接 `include` 其 `kernel/include/*.h`，调用 `kpatch`、`hook`、`kallsyms`、`sha256` 等接口；`inline_hook_syscalln` 为上游提供 | `kpm/rinux.c`、`kpm/Makefile` |
| KernelPatch | 同上 | boot 修补格式 | 追加 `kpimg` 到内核尾部、写 superkey、`extras` 里登记 KPM 与加载事件，全部由上游 `kptools -p` 完成，我们不重写 | 刷机流程见 `docs/kernel-native.md` |
| KernelPatch | 同上 | kallsyms 解析路线 | 「`kallsyms_offsets` 相对基址 + `linux_banner` 校验」这条路线来自上游实现；我们自己的解析器按同一路线重写 | `NexKernux/src/`（另见 NexKernux 仓库的 ATTRIBUTION.md） |

## 二、参考后重写（思路借鉴，代码自写）

| 上游 | 地址 | 借鉴了什么 | 我们改成了什么 | 涉及路径 |
| --- | --- | --- | --- | --- |
| KernelSU | https://github.com/tiann/KernelSU | 用 `prctl` 做内核↔用户态唯一通道；allowlist 存内核；`execve` hook 里 `prepare_kernel_cred` + `commit_creds` 提权 | prctl 编号换成 `0x52494E55`（'RINU'），命令集自定 9 条；表结构、TOFU superkey、`LIST` 读取方式全部重写 | `kpm/rinux.c`、`src/kctl.c`、`src/su.c` |
| KernelSU | 同上 | `apps` 列表交互：包名 + uid + 授权态 | 自写，判定问内核而不是读文件 | `src/apps.c` |
| APatch | https://github.com/bmax121/APatch | 安装/修补页的交互顺序：安装入口 → 选择镜像（文件 or 设备分区）→ SuperKey → 是否嵌模块 → 进度与日志 → 导出 | 自写 Compose 实现，设备内跑 `kptools`，不依赖 PC | `ui/PatchPage.kt`、`core/BootPatcher.kt` |
| APatch | 同上 | superkey 认证模型（管理员凭 key 认证后获得写权限） | 内核内 SHA-256 指纹 + 首次绑定（TOFU） | `kpm/rinux.c` |
| Magisk | https://github.com/topjohnwu/Magisk | 模块目录规范：`module.prop`、`system/` 覆盖、`disable` 标记 | 自写解析、启停与 bind mount 计划；启用状态同步进内核表 | `src/module.c` |
| Magisk / KernelPatch | 同上 | 阶段命名 `post-fs-data` | 沿用（KP 事件名），不另造名词 | `kpm` 加载事件、`PatchPage` |
| NorPatch（本项目组织自有） | https://github.com/BeiMaoKeJi/NorPatch | CardLite 首页布局参数：24dp 页边距、28dp 圆角、14dp 卡间距、玻璃卡透明度、悬浮 dock 的 72/56/4/7dp | 自写 Compose 组件 | `ui/Home.kt`、`ui/Dock.kt`、`ui/Theme.kt` |

## 三、原创部分

- prctl 9 条命令集（PING / AUTH / ALLOW / DENY / QUERY / LIST / MODSET / MODDEL / LOCK）及返回约定。
- 内核侧三张静态表：superkey SHA-256 指纹（TOFU 首绑）、`allow[256]`（forever / once / timed）、`mods[64]`。
- `LIST` 改「序号 + 字段」单条读取：内核完全不写用户内存，规避 KPM 上下文里的 PAN/uaccess 风险。
- `rinuxd` 降级为 legacy：内核在线时 `su` 绝不回退到守护进程，避免出现两个权威源。
- 设备内自足修补：APK 的 `assets/` 携带 arm64 `kptools`、`kpimg`、`rinux.kpm`，首次运行释放，无 PC 也能出可刷镜像。
- 管理器 UI 的 root 门控（未 root 只给首页与设置）、对比度与遮挡处理。
- NexKernux 的 CLI 形态（`info` / `unpack` / `repack` / `sym` / `scan` / `patch`）与回环字节一致性校验方法。

## 四、许可

- 本仓库：GPL-3.0（见 `LICENSE`）。
- KernelPatch、APatch、KernelSU、Magisk 各自按其许可证分发，版权归原作者。
- 本项目使用的 AndroidX / Jetpack Compose 依赖为 Apache-2.0。

## 五、AI 协作

本项目的代码、文档与界面由 **豆包智能体（Doubao Agent）与 DeepSeek 协同完成开发**，由 SIS 工作室负责需求、验收与真机验证。

This project was developed by Doubao Agent in collaboration with DeepSeek.
