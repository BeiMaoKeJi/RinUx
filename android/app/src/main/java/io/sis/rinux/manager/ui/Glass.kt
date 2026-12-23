package io.sis.rinux.manager.ui

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.spring
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.scaleIn
import androidx.compose.animation.scaleOut
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.calculateEndPadding
import androidx.compose.foundation.layout.calculateStartPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import androidx.compose.animation.core.Spring

/*
 * NorPatch「磨砂玻璃」原语移植版。
 * 参数与 NorPatch 的 BackgroundConfig / HomePrefs 默认值逐项对齐：
 *   cardGlassAlpha 0.35 / corner 28dp / border off / shadow off / paddingScale 1.0
 *   BlockCard 内容内边距 16dp，首页卡片间距 14dp
 * 差别只有一处：这里没有「按块换背景图」，默认全部走纯玻璃底。
 */

/** 全局卡片外观（对应 NorPatch BackgroundConfig 的卡片部分）。 */
object GlassConfig {
    var cardOpacity by mutableFloatStateOf(1f)
    var cardGlassAlpha by mutableFloatStateOf(0.35f)
    var cardCornerRadius by mutableFloatStateOf(28f)
    var cardBorderEnabled by mutableStateOf(false)
    var cardShadowEnabled by mutableStateOf(false)
    var cardShadowElevation by mutableFloatStateOf(0f)
    var cardPaddingScale by mutableFloatStateOf(1f)

    val shape: RoundedCornerShape get() = RoundedCornerShape(cardCornerRadius.dp)
}

/** 首页卡片槽位（与 NorPatch HomeBlock 同名同序）。 */
enum class HomeBlock(val key: String) {
    TITLE("title"),
    STATUS("status"),
    CUSTOM("custom"),
    DEVICE("device"),
}

/** 首页外观偏好：只保留 CardLite 用得到的项。 */
object HomePrefs {
    const val DEFAULT_BLOCK_SPACING = 14

    val blockEnabled = mutableMapOf(
        HomeBlock.TITLE to true,
        HomeBlock.STATUS to true,
        HomeBlock.DEVICE to true,
    )
    var blockSpacing by mutableIntStateOf(DEFAULT_BLOCK_SPACING)
}

@Composable
fun glassBorderColor(): Color = MaterialTheme.colorScheme.outline.copy(alpha = 0.7f)

fun glassBorder(): BorderStroke? =
    if (GlassConfig.cardBorderEnabled) BorderStroke(1.dp, Color(0x33847479)) else null

fun glassElevation(): Dp =
    if (GlassConfig.cardShadowEnabled) GlassConfig.cardShadowElevation.dp else 0.dp

/** 通用玻璃卡片（设置页、列表容器用）。 */
@Composable
fun GlassCard(
    modifier: Modifier = Modifier,
    shape: Shape? = null,
    contentPadding: PaddingValues = PaddingValues(20.dp),
    onClick: (() -> Unit)? = null,
    content: @Composable ColumnScope.() -> Unit,
) {
    val effectiveShape = shape ?: GlassConfig.shape
    val interaction = remember { MutableInteractionSource() }
    val pressed by interaction.collectIsPressedAsState()
    val scale by animateFloatAsState(
        targetValue = if (pressed) 0.96f else 1f,
        animationSpec = spring(dampingRatio = Spring.DampingRatioMediumBouncy),
        label = "glassPressScale",
    )

    val cardModifier = modifier
        .graphicsLayer { scaleX = scale; scaleY = scale }
        .then(
            if (GlassConfig.cardShadowEnabled) {
                Modifier.shadow(GlassConfig.cardShadowElevation.dp, effectiveShape)
            } else Modifier
        )
        .clip(effectiveShape)
        .background(
            Brush.verticalGradient(
                listOf(
                    MaterialTheme.colorScheme.surfaceContainer
                        .copy(alpha = (GlassConfig.cardGlassAlpha + 0.08f).coerceIn(0f, 1f)),
                    MaterialTheme.colorScheme.surfaceContainer
                        .copy(alpha = GlassConfig.cardGlassAlpha),
                )
            )
        )
        .then(
            if (GlassConfig.cardBorderEnabled) {
                Modifier.border(1.dp, glassBorderColor(), effectiveShape)
            } else Modifier
        )
        .then(
            if (onClick != null) {
                Modifier.clickable(interaction, indication = null, onClick = onClick)
            } else Modifier
        )

    val density = GlassConfig.cardPaddingScale
    val scaledPadding = Modifier.padding(
        start = contentPadding.calculateStartPadding(LayoutDirection.Ltr) * density,
        top = contentPadding.calculateTopPadding() * density,
        end = contentPadding.calculateEndPadding(LayoutDirection.Ltr) * density,
        bottom = contentPadding.calculateBottomPadding() * density,
    )

    Box(modifier = cardModifier.graphicsLayer { alpha = GlassConfig.cardOpacity }) {
        var visible by remember { mutableStateOf(false) }
        androidx.compose.runtime.LaunchedEffect(Unit) { visible = true }
        CompositionLocalProvider(LocalContentColor provides MaterialTheme.colorScheme.onSurface) {
            AnimatedVisibility(
                visible = visible,
                enter = fadeIn(tween(220)) + scaleIn(tween(220), initialScale = 0.98f),
                exit = fadeOut(tween(160)) + scaleOut(tween(160)),
            ) {
                Column(modifier = scaledPadding) { content() }
            }
        }
    }
}

/** 首页区块卡片：整块磨砂底 + 统一圆角，不吃边框/阴影除非全局打开。 */
@Composable
fun BlockCard(
    block: HomeBlock? = null,
    modifier: Modifier = Modifier,
    contentPadding: PaddingValues = PaddingValues(16.dp),
    content: @Composable ColumnScope.() -> Unit,
) {
    val shape = GlassConfig.shape
    val cardModifier = modifier
        .then(
            if (GlassConfig.cardShadowEnabled) {
                Modifier.shadow(GlassConfig.cardShadowElevation.dp, shape, clip = false)
            } else Modifier
        )
        .then(
            if (GlassConfig.cardBorderEnabled) {
                Modifier.border(1.dp, glassBorderColor(), shape)
            } else Modifier
        )
        .clip(shape)

    Box(modifier = cardModifier.graphicsLayer { alpha = GlassConfig.cardOpacity }) {
        BlockBackground(Modifier.matchParentSize())
        val density = GlassConfig.cardPaddingScale
        Column(
            Modifier.padding(
                start = contentPadding.calculateStartPadding(LayoutDirection.Ltr) * density,
                top = contentPadding.calculateTopPadding() * density,
                end = contentPadding.calculateEndPadding(LayoutDirection.Ltr) * density,
                bottom = contentPadding.calculateBottomPadding() * density,
            )
        ) {
            CompositionLocalProvider(LocalContentColor provides MaterialTheme.colorScheme.onSurface) {
                content()
            }
        }
    }
}

/** 磨砂底：半透明 surfaceContainer，让底层背景透出来。 */
@Composable
fun BlockBackground(modifier: Modifier = Modifier) {
    Box(
        modifier = modifier.background(
            MaterialTheme.colorScheme.surfaceContainer.copy(alpha = GlassConfig.cardGlassAlpha)
        )
    )
}
