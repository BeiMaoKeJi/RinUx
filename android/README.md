# RinUx 管理端（Android UI）

这是 RinUx 的图形前端，**默认首页布局 = NorPatch 的 NorPatch CardLite UI**，参数逐项照抄，不另做设计。

## 布局来源对照

| 项 | 取值 | NorPatch 出处 |
|---|---|---|
| 页面左右内边距 | 24dp | `ui/screen/Home.kt` → `HomeLayoutNorPatch` 的 `padding(horizontal = 24.dp)` |
| 顶部起始留白 | 12dp | 同上 `Spacer(Modifier.height(12.dp))` |
| 卡片间距 | 14dp | `HomePrefs.DEFAULT_BLOCK_SPACING` |
| 结尾留白 | 24dp × 2 | 同上（内容从磨砂悬浮栏下滑过） |
| 卡片数量与顺序 | 状态总览 → 设备信息 → 关于 | `HomeLayoutNorPatch` 的三张固定卡 |
| 卡片内容内边距 | 16dp | `BlockCard(contentPadding = PaddingValues(16.dp))` |
| 卡片圆角 | 28dp | `BackgroundConfig.cardCornerRadius` |
| 玻璃透明度 | 0.35 | `BackgroundConfig.cardGlassAlpha` |
| 边框 / 投影 | 关 / 关 | `cardBorderEnabled=false`、`cardShadowEnabled=false` |
| 入场动画 | fade + 上浮 380ms，逐卡 +90ms | `HomeCard` 的 `tween(380, delayMillis = index * 90)` |
| 退场动画 | fade + 纵向收拢 240ms | 同上 |
| 状态标签 | 高 30dp、圆角 15dp、底色 16% 透明 | `StatusTag` |
| 悬浮栏 | 高 72dp、单项 56dp、间距 4dp、内边距 7dp、指示器 0.8 | `NavigationBars.kt` 的 FloatingBar 分支 |
| 悬浮栏行为 | 向下滚隐藏、向上滚回弹、切页复位 | `navigation/ScrollState.kt` |

配色也沿用 NorPatch 的 `NorPatchTheme.kt`（玫瑰灰粉），Android 12+ 走壁纸取色。

## 与 APatch 版不同的地方

- 状态卡把「内核态 / 系统态」换成 RinUx 自己的两态：**内核（NexKernux 是否连上）** 与 **守护（rinuxd 是否在跑）**。
- 数据全部来自 RinUx CLI，不新增协议：
  - `rinux status` → 首页状态卡、设备卡
  - `rinux policy list` → 授权页
  - `rinux module list` → RinM 页（点行切换 enable/disable）
  - `rinux km list` → RNM 页
  - `rinux audit 120` → 日志页
- 命令通过 `su -c` 执行，拿不到 root 会自动退回 `sh -c`（只读，UI 显示离线）。
- 外观页改的是 `GlassConfig` / `HomePrefs.blockSpacing`，即时生效，等价于 NorPatch 的全局卡片外观。

## 编译

需要 Android SDK（compileSdk 35）与 JDK 17：

    cd android
    gradle wrapper --gradle-version 8.7   # 首次生成 wrapper（本仓库未内置 jar）
    ./gradlew assembleDebug

产物：`android/app/build/outputs/apk/debug/app-debug.apk`

装机后把 `rinux` 放到 PATH（或设 `RINUX_BIN=/data/adb/rinux/rinux`），首屏即可读到状态。

> 说明：本目录只提供 UI 源码，未在本机编译过（当前构建机没有 Android SDK）。
> 所有布局常量都来自上面表格里的 NorPatch 文件，改样式请先改 NorPatch 侧再同步这里。
