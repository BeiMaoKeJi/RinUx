package io.sis.rinux.manager.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import io.sis.rinux.manager.core.RinStateHolder
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.launch

/** 通用列表页：一个玻璃卡里若干定高行，行与行之间细分隔线。 */
@Composable
private fun ListPage(
    innerPadding: PaddingValues,
    emptyText: String,
    rows: List<String>,
    onClickRow: ((String) -> Unit)? = null,
) {
    Column(
        modifier = Modifier
            .padding(innerPadding)
            .fillMaxWidth()
            .padding(horizontal = 24.dp),
    ) {
        Spacer(Modifier.height(12.dp))
        GlassCard(
            contentPadding = PaddingValues(vertical = 6.dp, horizontal = 16.dp),
        ) {
            if (rows.isEmpty()) {
                Text(
                    text = emptyText,
                    style = MaterialTheme.typography.bodyMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    modifier = Modifier.padding(vertical = 18.dp),
                )
            } else {
                rows.forEachIndexed { index, row ->
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .height(52.dp)
                            .then(
                                if (onClickRow != null) {
                                    Modifier.clickable { onClickRow(row) }
                                } else Modifier
                            ),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Text(
                            text = row,
                            style = MaterialTheme.typography.bodyMedium,
                            maxLines = 1,
                        )
                    }
                    if (index != rows.lastIndex) {
                        HorizontalDivider(color = MaterialTheme.colorScheme.outlineVariant.copy(alpha = 0.4f))
                    }
                }
            }
        }
        Spacer(Modifier.height(DockClearance))
    }
}

@Composable
fun SuperUserPage(innerPadding: PaddingValues, state: RinStateHolder) {
    ListPage(
        innerPadding = innerPadding,
        emptyText = "暂无授权规则。su 请求会在 rinuxd 里排队等你点允许。",
        rows = state.policies,
    )
}

@Composable
fun RinMPage(innerPadding: PaddingValues, state: RinStateHolder) {
    val scope = androidx.compose.runtime.rememberCoroutineScope()
    ListPage(
        innerPadding = innerPadding,
        emptyText = if (state.status.reachable) "RinM 没有已安装的系统模块。" else "rinux 未响应：${state.lastError ?: "未知错误"}",
        rows = state.modules,
        onClickRow = { row ->
            val id = row.trim().substringBefore(' ')
            scope.toggleModule(state, id, row.contains("enabled"))
        },
    )
}

private fun CoroutineScope.toggleModule(state: RinStateHolder, id: String, enabled: Boolean) {
    launch { state.runCommand("module", if (enabled) "disable" else "enable", id) }
}

@Composable
fun RNMPage(innerPadding: PaddingValues, state: RinStateHolder) {
    ListPage(
        innerPadding = innerPadding,
        emptyText = if (state.status.nexkernuxOnline) {
            "RNM 没有已加载的内核模块。"
        } else {
            "NexKernux agent 离线，内核模块不可用。"
        },
        rows = state.kernelModules,
    )
}

@Composable
fun LogPage(innerPadding: PaddingValues, state: RinStateHolder) {
    Column(
        modifier = Modifier
            .padding(innerPadding)
            .fillMaxWidth()
            .padding(horizontal = 24.dp),
    ) {
        Spacer(Modifier.height(12.dp))
        GlassCard(contentPadding = PaddingValues(16.dp)) {
            Text(
                text = "审计日志",
                style = MaterialTheme.typography.titleSmall,
                fontWeight = FontWeight.SemiBold,
            )
            Spacer(Modifier.height(8.dp))
            if (state.auditLines.isEmpty()) {
                Text(
                    text = "没有记录。",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            } else {
                Column(
                    modifier = Modifier
                        .fillMaxWidth()
                        .height(420.dp)
                        .verticalScroll(rememberScrollState()),
                ) {
                    state.auditLines.asReversed().forEach { line ->
                        Text(
                            text = line,
                            style = MaterialTheme.typography.bodySmall,
                            fontFamily = FontFamily.Monospace,
                            modifier = Modifier.padding(vertical = 2.dp),
                        )
                    }
                }
            }
        }
        Spacer(Modifier.height(DockClearance))
    }
}

/** 外观页：直接改 GlassConfig，等同 NorPatch 的「卡片外观」全局设置。 */
@Composable
fun AppearancePage(innerPadding: PaddingValues) {
    var glassAlpha by remember { mutableFloatStateOf(GlassConfig.cardGlassAlpha) }
    var corner by remember { mutableFloatStateOf(GlassConfig.cardCornerRadius) }
    var spacing by remember { mutableIntStateOf(HomePrefs.blockSpacing) }
    var border by remember { mutableStateOf(GlassConfig.cardBorderEnabled) }
    var shadow by remember { mutableStateOf(GlassConfig.cardShadowEnabled) }

    Column(
        modifier = Modifier
            .padding(innerPadding)
            .fillMaxWidth()
            .padding(horizontal = 24.dp)
            .verticalScroll(rememberScrollState()),
    ) {
        Spacer(Modifier.height(12.dp))
        GlassCard(contentPadding = PaddingValues(18.dp)) {
            Text(
                text = "卡片外观",
                style = MaterialTheme.typography.titleMedium,
                fontWeight = FontWeight.SemiBold,
            )
            Spacer(Modifier.height(12.dp))

            SliderRow("玻璃强度 ${(glassAlpha * 100).toInt()}%", glassAlpha, 0.15f, 0.95f) {
                glassAlpha = it
                GlassConfig.cardGlassAlpha = it
            }
            SliderRow("圆角 ${corner.toInt()}dp", corner, 0f, 40f) {
                corner = it
                GlassConfig.cardCornerRadius = it
            }
            SliderRow("卡片间距 ${spacing}dp", spacing.toFloat(), 0f, 32f) {
                spacing = it.toInt()
                HomePrefs.blockSpacing = it.toInt()
            }
            RowSwitch("描边", border) {
                border = it
                GlassConfig.cardBorderEnabled = it
            }
            RowSwitch("投影", shadow) {
                shadow = it
                GlassConfig.cardShadowEnabled = it
                GlassConfig.cardShadowElevation = if (it) 12f else 0f
            }
        }
        Spacer(Modifier.height(DockClearance))
    }
}

@Composable
private fun SliderRow(
    label: String,
    value: Float,
    from: Float,
    to: Float,
    onChange: (Float) -> Unit,
) {
    Column(Modifier.fillMaxWidth()) {
        Text(text = label, style = MaterialTheme.typography.bodyMedium)
        Slider(value = value, onValueChange = onChange, valueRange = from..to)
    }
}

@Composable
private fun RowSwitch(label: String, checked: Boolean, onChange: (Boolean) -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(vertical = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.SpaceBetween,
    ) {
        Text(text = label, style = MaterialTheme.typography.bodyMedium)
        Switch(checked = checked, onCheckedChange = onChange)
    }
}
