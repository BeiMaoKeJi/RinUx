package io.sis.rinux.manager.ui

import androidx.compose.animation.core.Spring
import androidx.compose.animation.core.animateDpAsState
import androidx.compose.animation.core.spring
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Article
import androidx.compose.material.icons.filled.Apps
import androidx.compose.material.icons.filled.Build
import androidx.compose.material.icons.filled.Download
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.filled.Home
import androidx.compose.material.icons.filled.Security
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.input.nestedscroll.NestedScrollConnection
import androidx.compose.ui.input.nestedscroll.NestedScrollSource
import androidx.compose.ui.unit.dp
import kotlin.math.abs

/**
 * 悬浮玻璃导航栏 —— 尺寸与 NorPatch 的 FloatingBar 完全一致：
 *   栏高 72dp / 单项 56dp / 间距 4dp / 容器内边距 7dp / 指示器 secondaryContainer 0.8
 *   底部外边距 14dp，向下滚动自动隐藏，向上滚动或切页回弹。
 */

enum class Page(val label: String, val icon: ImageVector) {
    Home("主页", Icons.Filled.Home),
    Patch("修补", Icons.Filled.Download),
    SuperUser("授权", Icons.Filled.Security),
    RinM("模块", Icons.Filled.Apps),
    RNM("内核", Icons.Filled.Build),
    Log("日志", Icons.Filled.Article),
    Settings("设置", Icons.Filled.Settings);

    companion object {
        /** 没有 root 时只给首页和设置，其余页签一律不出现。 */
        fun visible(root: Boolean): List<Page> =
            if (root) entries else listOf(Home, Settings)
    }
}

private val ItemSize = 56.dp
private val ItemSpacing = 4.dp
private val ContainerPadding = 7.dp
private val BarHeight = 72.dp

val DockClearance = 104.dp

@Composable
fun FloatingDock(
    pages: List<Page>,
    selected: Int,
    onSelect: (Int) -> Unit,
    visible: Boolean,
    modifier: Modifier = Modifier,
) {
    val barWidth = ItemSize * pages.size + ItemSpacing * (pages.size - 1) + ContainerPadding * 2
    val hideOffset by animateDpAsState(
        targetValue = if (visible) 0.dp else BarHeight + 40.dp,
        animationSpec = spring(dampingRatio = Spring.DampingRatioNoBouncy, stiffness = Spring.StiffnessMediumLow),
        label = "dockHide",
    )
    val indicatorX by animateDpAsState(
        targetValue = (ItemSize + ItemSpacing) * selected,
        animationSpec = spring(dampingRatio = Spring.DampingRatioLowBouncy, stiffness = Spring.StiffnessLow),
        label = "dockIndicator",
    )
    val shape = RoundedCornerShape(BarHeight / 2)

    Box(
        modifier = modifier
            .offset(y = hideOffset)
            .graphicsLayer { alpha = if (visible) 1f else 0f }
            .width(barWidth)
            .height(BarHeight)
            .background(
                Brush.verticalGradient(
                    listOf(
                        MaterialTheme.colorScheme.surfaceContainer.copy(alpha = 0.92f),
                        MaterialTheme.colorScheme.surfaceContainer.copy(alpha = 0.76f),
                    )
                ),
                shape,
            )
            .border(1.dp, MaterialTheme.colorScheme.outline.copy(alpha = 0.22f), shape)
    ) {
        // 滑动指示器
        Box(
            modifier = Modifier
                .padding(start = ContainerPadding, top = 8.dp, bottom = 8.dp)
                .offset(x = indicatorX)
                .width(ItemSize)
                .fillMaxHeight()
                .background(MaterialTheme.colorScheme.secondaryContainer.copy(alpha = 0.8f), CircleShape)
        )

        Row(
            modifier = Modifier
                .fillMaxSize()
                .padding(horizontal = ContainerPadding),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.Start,
        ) {
            pages.forEachIndexed { index, page ->
                val interaction = remember { MutableInteractionSource() }
                Box(
                    modifier = Modifier
                        .size(ItemSize)
                        .padding(horizontal = ItemSpacing / 2)
                        .clickable(interaction, indication = null) { onSelect(index) },
                    contentAlignment = Alignment.Center,
                ) {
                    Icon(
                        imageVector = page.icon,
                        contentDescription = page.label,
                        tint = if (index == selected) {
                            MaterialTheme.colorScheme.onSecondaryContainer
                        } else {
                            MaterialTheme.colorScheme.onSurfaceVariant
                        },
                    )
                }
            }
        }
    }
}

/** 滚动方向驱动的显示/隐藏。 */
class ScrollHideState {
    var visible by mutableStateOf(true)
    var accumulated by mutableFloatStateOf(0f)
}

@Composable
fun rememberScrollHide(threshold: Float = 50f): Pair<ScrollHideState, NestedScrollConnection> {
    val state = remember { ScrollHideState() }
    val connection = remember {
        object : NestedScrollConnection {
            override fun onPreScroll(available: Offset, source: NestedScrollSource): Offset {
                val dy = available.y
                if (dy != 0f) {
                    state.accumulated += dy
                    if (abs(state.accumulated) > threshold) {
                        // 内容上移（dy < 0）= 向下滚 → 收起；反之弹出
                        state.visible = state.accumulated > 0f
                        state.accumulated = 0f
                    }
                }
                return Offset.Zero
            }
        }
    }
    return state to connection
}
