package io.sis.rinux.manager.ui

import android.os.Build
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Tune
import androidx.compose.material3.CenterAlignedTopAppBar
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import io.sis.rinux.manager.core.RinStateHolder

/**
 * 首页布局与原生 NorPatch 同构：
 *   卡片一 —— 大字安装状态 + 「内核补丁 / 系统补丁」两个标签
 *   卡片二 —— 设备信息（型号 / 系统版本 / 内核版本 / 指纹 / SELinux）
 *   卡片三 —— RinUx 自己的「修补 Boot」入口
 * 没有 root（内核核心离线）时，页签里只剩首页和设置，模块与授权页不出现。
 */

private const val CARD_RADIUS = 28

private fun selinuxState(): String {
    /* sysfs 是唯一可靠来源：getenforce 在某些 ROM 上不输出或直接失败，
     * 以前把它 stderr 一起读，界面上就出现了 "getenforce: Couldn't" 这种垃圾。 */
    runCatching {
        val v = java.io.File("/sys/fs/selinux/enforce").readText().trim()
        if (v == "1") return "强制模式"
        if (v == "0") return "宽容模式"
    }
    runCatching {
        val p = ProcessBuilder("getenforce").redirectErrorStream(false).start()
        val out = p.inputStream.bufferedReader().readText().trim()
        p.waitFor()
        if (out.startsWith("Enforcing")) return "强制模式"
        if (out.startsWith("Permissive")) return "宽容模式"
    }
    return "未知"
}

private fun kernelVersion(): String =
    System.getProperty("os.version").orEmpty().ifBlank { "未知" }

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun HomeTopBar(state: RinStateHolder, onRefresh: () -> Unit, onAppearance: () -> Unit) {
    CenterAlignedTopAppBar(
        title = {
            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Text("RinUx", style = MaterialTheme.typography.titleLarge, fontWeight = FontWeight.SemiBold)
                Text(
                    text = if (state.status.kernelVersion != "offline")
                        "内核核心 ${state.status.kernelVersion}"
                    else "内核核心未加载",
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
        },
        navigationIcon = {
            Text(
                "首页",
                modifier = Modifier.padding(start = 20.dp),
                style = MaterialTheme.typography.labelLarge,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        },
        actions = {
            IconButton(onClick = onRefresh) { Icon(Icons.Filled.Refresh, contentDescription = "刷新") }
            IconButton(onClick = onAppearance) { Icon(Icons.Filled.Tune, contentDescription = "外观") }
        },
        colors = TopAppBarDefaults.centerAlignedTopAppBarColors(containerColor = Color.Transparent),
    )
}

@Composable
private fun cardModifier(): Modifier {
    val shape = RoundedCornerShape(CARD_RADIUS.dp)
    val surface = MaterialTheme.colorScheme.surface
    return Modifier
        .fillMaxWidth()
        .clip(shape)
        .background(Brush.verticalGradient(listOf(surface.copy(alpha = 0.78f), surface.copy(alpha = 0.58f))))
        .border(1.dp, Color.White.copy(alpha = 0.55f), shape)
}

@Composable
fun HomeLayoutCardLite(innerPadding: PaddingValues, state: RinStateHolder, onPatch: () -> Unit) {
    val installed = state.status.kernelVersion != "offline"

    LazyColumn(
        modifier = Modifier
            .fillMaxSize()
            .padding(innerPadding),
        contentPadding = PaddingValues(start = 24.dp, end = 24.dp, top = 8.dp, bottom = 190.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp),
    ) {
        item { StatusCard(installed, state.status.kernelVersion, state.status.allowCount) }
        item { DeviceCard(installed) }
        item { PatchEntryCard(onPatch) }
    }
}

@Composable
private fun StatusCard(installed: Boolean, kernelVersion: String, allowCount: Int) {
    Box(modifier = cardModifier().padding(horizontal = 22.dp, vertical = 24.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    text = if (installed) "已安装" else "未安装",
                    fontSize = 34.sp,
                    fontWeight = FontWeight.Bold,
                    color = MaterialTheme.colorScheme.onSurface,
                )
                Spacer(Modifier.height(6.dp))
                Text(
                    text = if (installed) "内核核心 $kernelVersion · 放行 $allowCount 条" else "您可能未刷入 Boot",
                    style = MaterialTheme.typography.bodyMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
            Column(horizontalAlignment = Alignment.End, verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Pill("内核补丁", if (installed) "已安装" else "未安装", installed)
                Pill("系统补丁", "未知", null)
            }
        }
    }
}

@Composable
private fun Pill(label: String, value: String, ok: Boolean?) {
    val bg = when (ok) {
        true -> Color(0xFFD9C8FF)
        false -> Color(0xFFEADFF7)
        null -> Color(0xFFE7DDFF)
    }
    val fg = when (ok) {
        true -> Color(0xFF3A2A62)
        false -> Color(0xFF6B5C85)
        null -> Color(0xFF4A3C6B)
    }
    Row(
        modifier = Modifier
            .clip(RoundedCornerShape(20.dp))
            .background(bg)
            .padding(horizontal = 12.dp, vertical = 7.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(label, fontSize = 12.5.sp, color = fg)
        Spacer(Modifier.width(8.dp))
        Text(value, fontSize = 12.5.sp, fontWeight = FontWeight.Medium, color = fg)
    }
}

@Composable
private fun DeviceCard(installed: Boolean) {
    Column(modifier = cardModifier().padding(horizontal = 22.dp, vertical = 20.dp)) {
        Text(
            text = "${Build.MANUFACTURER.replaceFirstChar { it.uppercase() }} ${Build.MODEL}",
            fontSize = 20.sp,
            fontWeight = FontWeight.SemiBold,
        )
        Spacer(Modifier.height(14.dp))
        InfoRow("系统版本", "${Build.VERSION.RELEASE} (API ${Build.VERSION.SDK_INT})")
        InfoRow("内核版本", kernelVersion())
        InfoRow("指纹", Build.FINGERPRINT)
        InfoRow("SELinux 状态", selinuxState())
        InfoRow("RinUx 核心", if (installed) "已加载" else "未加载")
    }
}

@Composable
private fun InfoRow(label: String, value: String) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(vertical = 9.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            label,
            fontSize = 15.sp,
            color = MaterialTheme.colorScheme.onSurface,
            modifier = Modifier.width(96.dp),
        )
        Text(
            value,
            fontSize = 13.5.sp,
            lineHeight = 18.sp,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
            maxLines = 2,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier.weight(1f),
        )
    }
}

@Composable
private fun PatchEntryCard(onPatch: () -> Unit) {
    /* 与 APatch 首页一致：安装入口是一整块可点的卡片，不是一颗小按钮 */
    val shape = RoundedCornerShape(CARD_RADIUS.dp)
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(shape)
            .background(MaterialTheme.colorScheme.primary)
            .clickable { onPatch() }
            .padding(horizontal = 22.dp, vertical = 20.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(modifier = Modifier.weight(1f)) {
            Text("安装", fontSize = 19.sp, fontWeight = FontWeight.Bold, color = MaterialTheme.colorScheme.onPrimary)
            Spacer(Modifier.height(4.dp))
            Text(
                "修补 Boot 镜像 → 追加 kpimg 与 rinux.kpm",
                fontSize = 12.5.sp,
                color = MaterialTheme.colorScheme.onPrimary.copy(alpha = 0.82f),
            )
        }
        Text("›", fontSize = 26.sp, color = MaterialTheme.colorScheme.onPrimary.copy(alpha = 0.9f))
    }
}
