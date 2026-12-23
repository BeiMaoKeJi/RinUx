# RinUx 纯内核级设计说明

目标：管理器不做常驻用户态守护，**所有授权判定只在内核里发生**，用户态只负责输入输出与执行。

## 1. 各家用什么，我们抄什么

| 来源 | 它的机制 | 我们采用的部分 | 我们不做 / 换掉的部分 |
|---|---|---|---|
| KernelPatch | `kpimg` 裸载荷塞进内核尾部，改 Image 入口；KPM 模块（`.kpm` ELF）由内核加载 | 整个载体：RinUx 的内核核心就是一个 KPM，随 boot 一起刷入，开机 post-fs-data 自动加载 | 不重复实现 kallsyms 解析、inline hook 框架，直接用 KP 提供的 |
| APatch | 修补 boot：追加 kpimg + superkey 写进镜像；管理器用 superkey 认证 | boot 修补流程与 superkey 认证 | APatch 的「AndroidPatch」用户态模块挂载层不要 |
| KernelSU | `allowlist` 在内核，`prctl(0x4B5355…)` 作为内核-用户态通道；kernel-side su | **allowlist 模型 + prctl 通道**：编号换成 `0x52494E55`（'RINU'）；su 提权在 `execve` hook 里做 | KSU 要改内核源码重编，我们无源码，走 KP 的 KPM |
| Magisk | `magiskd` 常驻 + zygote 注入 + bind mount 模块 + magiskpolicy 改 sepolicy | 模块目录约定（`module.prop`、`disable` 标记）与阶段划分（post-fs-data） | **不要 magiskd**、不要 ptrace/zygote 注入；模块可见性由内核表决定 |

一句话：载体学 KP/APatch（无源码、打 boot），判定模型学 KernelSU（内核持有 allowlist、prctl 通道），目录规范学 Magisk，**进程模型一个都不学**。

## 2. 内核里到底有什么

`RinUx/kpm/rinux.c` → `rinux.kpm`，内核内只持有三张表：

1. `g_key_hash[32]`：superkey 的 SHA-256。首次 AUTH 时绑定（TOFU），之后只校验。
2. `g_allow[256]`：`uid + rule(forever/once/timed) + expire`。
3. `g_mods[64]`：`name + path + enabled`，RinM/RNM 的可见性表。

对外只有一个系统调用入口：

    prctl(0x52494E55, cmd, a2, a3, a4)

| cmd | 名称 | 参数 | 返回 |
|---|---|---|---|
| 0 | PING | — | `0xMMmm`（主/次版本） |
| 1 | AUTH | a2=superkey | 1 成功 |
| 2 | ALLOW | a2=uid, a3=rule, a4=秒 | 1 成功（要求已 AUTH） |
| 3 | DENY | a2=uid | 1 |
| 4 | QUERY | a2=uid | 1 允许 / 0 拒绝（**唯一权威判定**） |
| 5 | LIST | a2=序号, a3=字段(0=uid,1=rule,2=秒) | 字段值；序号越界返回 -1（**内核不写用户内存**） |
| 6 | MODSET | a2=name, a3=path, a4=enabled | 1（要求已 AUTH） |
| 7 | MODDEL | a2=name | 1 |
| 8 | LOCK | a2=uid | 1（把管理器自身钉为唯一策略源） |

除 PING/QUERY 外，所有写操作都要求调用者 uid 等于已认证的管理器 uid，否则内核直接返回 -1。

## 3. 提权怎么发生

    进程 execve("/data/adb/rinux/bin/su")
        → 内核 execve hook 命中路径后缀
        → allow_check(current_uid)
        → 命中：prepare_kernel_cred(0) + commit_creds() 在 exec 之前换成 root
        → su 以 root 启动

用户态 `rinux su` 只做两件事：向内核问 `QUERY`，允许就 exec。**内核在线时绝不回退到 rinuxd**（代码里已写死这一条），否则就会出现两个权威源。

`rinuxd` 保留但降级为 legacy：只有内核核心不在时（例如还没刷入 KPM）才会被用到。

## 4. 实测数据（一加 11 / 5.15.197-android13）

用 KP 的 `kptools` 解析我们上一轮卡住的真机内核，它的算法一次就对了：

| 项 | 值 |
|---|---|
| `kallsyms_num_syms` | 0x0002732d = 160557 |
| `kallsyms_names` | 0x020bca98 |
| `kallsyms_token_table` | 0x023052b0 |
| `kallsyms_token_index` | 0x02305658 |
| `kallsyms_markers` | [0x023048e0, 0x023052b4)，628 项 |
| `btf` | 0x027f565c，size 0x5aba04 |
| ikconfig | gzip blob @0x01c84728 |

上一轮我们靠扫 token 表找到了 `0x23052b0/0x2305658`，却解不出名流起点；KP 用的是 `kallsyms_offsets` 相对基址 + `linux_banner` 校验，名流起点直接算出来。这就是为什么"仿 KP 而不是自己造轮子"是对的。

## 5. 部署

1. 刷入修补后的 boot（已含 kpimg + `rinux.kpm`，事件 post-fs-data）：

       fastboot --disable-verity --disable-verification flash vbmeta vbmeta.img
       fastboot flash boot rinux-kp-kpm-boot.img

2. 开机后用 KP 的 superkey 认证管理器：

       rinux kctl auth sis2026
       rinux kctl ping            # 期望：0.2.0

3. 放行与查看：

       rinux kctl allow 10123 0        # 永久
       rinux kctl allow 10200 2 600    # 10 分钟
       rinux kctl query 10123
       rinux kctl list

4. 内核日志确认 hook 成功：

       dmesg | grep rinux
       # rinux: prctl hook -> 0
       # rinux: execve hook -> 0

## 6. 安全边界（不粉饰）

- **superkey 是 TOFU**：第一次 AUTH 的 key 就地绑定，之后写不进也改不了；丢了只能 `kptools -r` 重置或重刷。
- **KPM 无签名校验**：KP 只认装载时给的二进制，`rinux.kpm` 被替换等价于内核被替换，视同刷了别人的 boot。
- **AVB 必然失效**：任何内核改动都会让 vbmeta 校验失败，必须 disable-verity 或自签 vbmeta。
- **模块表只记状态**：内核决定"哪些模块可见"，真正的文件挂载仍由用户态按表执行（内核读文件在无源码内核上风险过高）。要彻底内核化挂载，得走 KSU 的 overlayfs-in-kernel 路线，那需要内核结构体偏移，本工程不承诺。
