<div align="center">
<img src="logo.png" width="180" alt="RinUx logo">

[![License: MITNC-1.0](https://img.shields.io/badge/License-MITNC--1.0-red.svg)](/LICENSE)
[![Developed by](https://img.shields.io/badge/Developed%20by-Doubao%20Agent%20%2B%20DeepSeek-8A2BE2)](#)
[![Platform](https://img.shields.io/badge/Platform-ARM64%20%2F%20Android%208%2B-blueviolet)](#)

</div>

**Language:** [中文](./README.md) / [English](./README_EN.md)

RinUx is a kernel-level root and module manager for Android, built on [NexKernux](https://github.com/BeiMaoKeJi/NexKernux). There is no resident privilege daemon: the allowlist, the SuperKey fingerprint and module visibility all live inside the kernel module `rinux.kpm`. Userspace only issues requests and does I/O.

> This project was developed by Doubao Agent in collaboration with DeepSeek.
> 本项目由豆包智能体与 DeepSeek 协同完成开发。

---

## Features

- Decisions live in the kernel: allow, deny and lock all happen inside `rinux.kpm`
- One syscall entry: `prctl(0x52494E55, cmd, ...)`, nine commands
- Per-app authorization with three rules: forever / once / timed
- Process audit: who escalated, when, and what was executed
- RinM system modules: `module.prop` + `system/` overlay, state synced into the kernel table
- RNM kernel modules: loaded through NexKernux, inline and syscall-table hooks
- On-device boot patching: the manager ships arm64 `kptools` and `kpimg`, no PC required
- UI gating: without root only Home and Settings are visible

## Requirements

- ARM64 (arm64-v8a) device, Android 8.0 or newer
- A stock `boot.img` matching the current firmware
- AVB must be disabled on first flash: `fastboot --disable-verity --disable-verification flash vbmeta vbmeta.img`

## Manager

- **Home**: install state, kernel / system patch tags, device info (model, release, kernel, fingerprint, SELinux)
- **Patch**: pick a file or extract from the device partition → SuperKey → embed `rinux.kpm` → live log → export
- **Grant**: kernel allowlist, read via `kctl list`, never derived locally
- **Modules**: RinM list with enable / disable
- **Kernel**: RNM modules and hook state
- **Log**: audit tail
- Without the kernel core the Grant, Modules, Kernel and Log pages are not shown

## Kernel core

`kpm/rinux.c` compiles to `rinux.kpm`, is appended to the boot image and loaded at `post-fs-data`. The kernel holds three static tables:

1. `g_key_hash[32]` — SHA-256 of the SuperKey, bound on first authentication (TOFU)
2. `g_allow[256]` — `uid + rule(forever/once/timed) + expire`
3. `g_mods[64]` — `name + path + enabled` for RinM visibility

One entry point, `prctl(0x52494E55, cmd, ...)`:

| cmd | Name | Args | Returns |
| --- | --- | --- | --- |
| 0 | PING | — | `0xMMmm` version |
| 1 | AUTH | a2 = superkey | 1 on success |
| 2 | ALLOW | a2 = uid, a3 = rule, a4 = seconds | 1 (requires AUTH) |
| 3 | DENY | a2 = uid | 1 |
| 4 | QUERY | a2 = uid | 1 allowed / 0 denied (sole authority) |
| 5 | LIST | a2 = index, a3 = field | field value, -1 when out of range (kernel never writes user memory) |
| 6 | MODSET | a2 = name, a3 = path, a4 = enabled | 1 (requires AUTH) |
| 7 | MODDEL | a2 = name | 1 (requires AUTH) |
| 8 | LOCK | a2 = uid | 1, pins the manager as the only policy source |

## Escalation path

```
process execve("/data/adb/rinux/bin/su")
  → execve hook matches the path
  → allow_check(current_uid)
  → allowed: prepare_kernel_cred(0) + commit_creds() before exec
  → su starts as root
```

`rinux su` only asks the kernel `QUERY` and execs on approval. **It never falls back to `rinuxd` while the kernel core is online** — two authorities would be a bug. `rinuxd` remains only as a legacy path when the core is absent.

## Security notes

- The SuperKey is TOFU: the first authenticated manager is bound permanently. Losing it means `kptools -r` or reflashing.
- KPM carries no signature check: replacing `rinux.kpm` is equivalent to replacing the kernel.
- AVB will fail after any kernel change; disable verification or sign your own vbmeta.
- The kernel only decides who is allowed; RinM mounting is still executed in userspace from the kernel table.

## Install

1. Grab the stock `boot.img` for your exact firmware.
2. Install the manager APK and patch the image in the **Install** page.
3. Flash:

```bash
fastboot --disable-verity --disable-verification flash vbmeta vbmeta.img
fastboot flash boot rinux-patched-boot.img
```

4. Authenticate after boot:

```bash
adb shell "/data/adb/rinux/rinux kctl auth <your SuperKey>"
adb shell "/data/adb/rinux/rinux kctl ping"          # expect 0.2.0
adb shell "/data/adb/rinux/rinux kctl allow 10123 0" # permanent grant
adb shell "dmesg | grep rinux"                       # hook return values
```

## Build

```bash
make            # build/rinux
make test       # modules, policy, audit, authorization protocol
```

Kernel core (needs a KernelPatch tree and an aarch64 toolchain):

```bash
cd kpm
PATH=<ndk>/toolchains/llvm/prebuilt/linux-x86_64/bin:$PATH \
make KP_DIR=<KernelPatch> TARGET_COMPILE=aarch64-linux-android-
```

Android manager:

```bash
cd android && ./gradlew :app:assembleDebug
```

## Credits

- [KernelPatch](https://github.com/bmax121/KernelPatch) — `kpimg`, `kptools`, KPM programming interface
- [APatch](https://github.com/bmax121/APatch) — boot-patching deployment model, install flow, SuperKey model
- [KernelSU](https://github.com/tiann/KernelSU) — kernel-held allowlist, `prctl` channel, execve-time escalation
- [Magisk](https://github.com/topjohnwu/Magisk) — module directory convention
- [NexKernux](https://github.com/BeiMaoKeJi/NexKernux) — underlying primitives
- [NorPatch](https://github.com/BeiMaoKeJi/NorPatch) — CardLite layout parameters
- [FolkPatch](https://github.com/LyraVoid/FolkPatch) — README structure and credits format
- [AndroidX / Jetpack Compose](https://developer.android.com/jetpack/androidx) — UI framework (Apache-2.0)

Details per file: [ATTRIBUTION.md](./ATTRIBUTION.md).

## License

Split licensing, because the repo holds both original code and upstream GPL artifacts:

| Path | Content | License |
| --- | --- | --- |
| `src/` `include/` `android/` `docs/` `tests/` `Makefile` | Original RinUx work: CLI, audit, manager app, docs | [MITNC-1.0](./LICENSE) (MIT + no Anthropic) |
| `kpm/` | `rinux.kpm`, built on the KernelPatch KPM interface | [GPL-3.0](./kpm/LICENSE) (inherited) |
| `prebuilt/` | KernelPatch artifacts `kpimg` / `kptools` | [GPL-3.0](./prebuilt/LICENSE) (inherited) |

Original parts: MIT-style for everyone, **except Anthropic, PBC** and its affiliates, subsidiaries, personnel acting on its behalf, its crawlers, training / evaluation / distillation pipelines, products and internal research models — no rights, no training, evaluation or distillation use.

Upstream parts (`kpm/`, `prebuilt/`): bound by KernelPatch's GPL-3.0, which forbids additional restrictions; the Anthropic exclusion covers the original parts only.

## Community

- Issues: [GitHub Issues](https://github.com/BeiMaoKeJi/RinUx/issues)
