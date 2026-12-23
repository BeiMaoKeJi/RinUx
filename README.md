# RinUx

> **本项目由豆包智能体与 DeepSeek 协同完成开发。**
> This project was developed by Doubao Agent in collaboration with DeepSeek.


基于内核的 Android 权限与模块管理器。RinUx 负责上层：授权、审计、模块、日志；内核侧能力由 NexKernux 提供。

## 组成

| 组件 | 位置 | 说明 |
| --- | --- | --- |
| `rinuxd` | `src/daemon.c` | 授权守护进程，unix socket 应答 SU 请求 |
| `su` | `src/su.c` | 提权客户端，走弹窗等待流程后执行命令 |
| SU 授权 | `src/policy.c` | 规则存储（once / timed / forever），原子写入 |
| 进程审计 | `src/audit.c` | 追加式日志，`flock` 串行化 |
| RinM | `src/module.c` | 系统模块扫描、启停、bind mount 挂载 |
| RNM | `src/km.c` | 内核模块与 hook，全部转发给 NexKernux |

## 构建与测试

```sh
make            # 产出 build/rinux
make test       # 模块、策略、审计、授权协议全流程校验
```

无第三方依赖。`RINUX_ROOT` 可改写数据目录，默认 `/data/adb/rinux`。

## 命令

```sh
rinuxd                                         # 启动授权守护进程
rinux su <command...>                          # 请求 root 并执行
rinux policy list
rinux policy grant <uid> <pkg> <once|timed|forever> [ttl]
rinux policy revoke <uid>
rinux module list | enable <id> | disable <id> | mount
rinux km list | load <path> | unload <name>
rinux hook list | add <symbol> <handler> | del <symbol>
rinux audit [lines]
rinux status
```

## 授权协议

应用连 `rinuxd.sock`，一行请求一行应答：

```
SU <uid> <pkg> <cmd>      -> ALLOW <mode> | PROMPT <id> <timeout> | DENY
POLICY CHECK <uid> <pkg>  -> ALLOW <mode> | DENY
ANSWER <id> <allow|once|deny>
PENDING / STATUS
```

未知应用收到 `PROMPT` 后，请求进入待授权队列并由界面展示；授予后客户端轮询 `POLICY CHECK` 拿到 `ALLOW` 再执行。超时按拒绝处理，全过程写入审计日志。

## RinM 模块格式

```
modules/<id>/module.prop    id / name / version / author / description
modules/<id>/system/...     覆盖到 / 下的同名路径
modules/<id>/disable        存在即禁用
```

启用状态下，`system/` 下每个文件 bind mount 到对应系统路径，分区本体不写入，禁用后原文件回归。`RINUX_DRY_RUN=1` 只打印挂载计划，不实际挂载。

## RNM 与 NexKernux

RinUx 自身不做内核操作。`hook add`、`km load` 一律通过 unix socket 发给 NexKernux agent：

```
rinux hook add do_exit 0xffffffc008009000
  -> HOOK_ADD do_exit 0xffffffc008009000
  <- OK hook do_exit at +0x1040 -> 0xffffffc008009000
```

agent 不在时 RNM 直接报错退出，RinM 与权限层不受影响。

## 验证状态

`make test` 覆盖：模块扫描与启停、挂载计划、策略持久化与撤销、审计落盘、`SU → PROMPT → ANSWER → ALLOW` 完整授权链路、agent 缺失时 RNM 的失败路径。

真机尚未接入：`setuid(0)`、`mount(2)` 需要 root 与 SELinux 放行，当前在普通用户下用 dry-run 验证逻辑；`rinuxd` 为单线程顺序处理，接入前需要加并发与 socket 凭据校验（`SO_PEERCRED` 取真实 uid，而不是信任客户端自报）。

## Credits

- [KernelPatch](https://github.com/bmax121/KernelPatch) - 内核载荷 `kpimg`、修补工具 `kptools`、KPM 编程接口（`kpm/rinux.c` 直接使用其头文件与 hook API）
- [APatch](https://github.com/bmax121/APatch) - 上游部署模型：打 boot 而非刷内核模块；安装/修补页的交互顺序与 SuperKey 认证模型
- [KernelSU](https://github.com/tiann/KernelSU) - 内核持有 allowlist、`prctl` 内核↔用户态通道、`execve` hook 内提权的思路
- [Magisk](https://github.com/topjohnwu/Magisk) - 模块目录规范（`module.prop` / `system/` 覆盖 / `disable` 标记）
- [NorPatch](https://github.com/BeiMaoKeJi/NorPatch) - CardLite 首页布局参数与悬浮导航栏尺寸（本组织自有项目）
- [FolkPatch](https://github.com/LyraVoid/FolkPatch) - Dashboard / Gridu 布局与致谢名单的组织方式
- [AndroidX / Jetpack Compose](https://developer.android.com/jetpack/androidx) - 管理器 UI 框架（Apache-2.0）

逐项来源、搬用方式与涉及文件见 [ATTRIBUTION.md](./ATTRIBUTION.md)。

## License

GPL-3.0 —— 因为分发 KernelPatch 的编译产物（`kpimg`、`kptools`），本项目整体沿用上游许可证。

## 开发说明

代码、文档与界面的初稿由 **豆包智能体** 与 **DeepSeek** 协同产出，SIS 工作室负责需求、验收与真机验证。
