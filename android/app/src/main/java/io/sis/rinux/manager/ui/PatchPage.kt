package io.sis.rinux.manager.ui

import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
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
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import io.sis.rinux.manager.core.BootPatcher
import kotlinx.coroutines.launch
import java.io.File

/**
 * 修补流程照 APatch 的 Install 页走：
 *   来源二选一（选文件 / 从设备分区提取）→ SuperKey + KPM 选项 → 开始修补
 *   → 进度条 + 实时日志 → 完成 → 导出产物
 */
@Composable
fun PatchPage(inner: PaddingValues) {
    val ctx = LocalContext.current
    val scope = rememberCoroutineScope()

    var source by remember { mutableStateOf(Source.Pick) }
    var pickedName by remember { mutableStateOf<String?>(null) }
    var pickedUri by remember { mutableStateOf<Uri?>(null) }
    var superkey by remember { mutableStateOf("sis2026") }
    var withKpm by remember { mutableStateOf(true) }
    var running by remember { mutableStateOf(false) }
    var log by remember { mutableStateOf("") }
    var done by remember { mutableStateOf<File?>(null) }
    var exporting by remember { mutableStateOf<File?>(null) }

    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) {
            pickedUri = uri
            pickedName = uri.lastPathSegment?.substringAfterLast('/') ?: "boot.img"
            done = null
            log = "已选择：$pickedName"
        }
    }

    val exporter = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/octet-stream")) { uri ->
        val src = exporting
        if (uri != null && src != null) {
            runCatching {
                ctx.contentResolver.openOutputStream(uri)?.use { out -> src.inputStream().use { it.copyTo(out) } }
            }.onSuccess { log += "\n已导出到所选位置" }.onFailure { log += "\n导出失败：${it.message}" }
        }
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(inner)
            .verticalScroll(rememberScrollState())
            .padding(start = 24.dp, end = 24.dp, top = 8.dp, bottom = 190.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp),
    ) {
        Column(modifier = glassCard().padding(20.dp)) {
            Text("镜像来源", fontSize = 17.sp, fontWeight = FontWeight.SemiBold)
            Spacer(Modifier.height(12.dp))
            Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                Segment("选择文件", source == Source.Pick) { source = Source.Pick }
                Segment("从设备提取", source == Source.Device) { source = Source.Device }
            }
            Spacer(Modifier.height(14.dp))
            when (source) {
                Source.Pick -> {
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .height(46.dp)
                            .clip(RoundedCornerShape(14.dp))
                            .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.7f))
                            .clickable(enabled = !running) { picker.launch(arrayOf("application/octet-stream", "*/*")) },
                        contentAlignment = Alignment.Center,
                    ) {
                        Text(pickedName ?: "点此选择 boot.img", fontSize = 14.sp)
                    }
                }
                Source.Device -> {
                    Text(
                        "从 /dev/block/by-name/boot 直接读当前内核（需要已 root，未 root 会失败）",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
            }
        }

        Column(modifier = glassCard().padding(20.dp)) {
            Text("修补参数", fontSize = 17.sp, fontWeight = FontWeight.SemiBold)
            Spacer(Modifier.height(12.dp))
            OutlinedTextField(
                value = superkey,
                onValueChange = { superkey = it },
                label = { Text("SuperKey") },
                singleLine = true,
                enabled = !running,
                modifier = Modifier.fillMaxWidth(),
            )
            Spacer(Modifier.height(10.dp))
            Row(verticalAlignment = Alignment.CenterVertically) {
                Column(modifier = Modifier.weight(1f)) {
                    Text("嵌入 rinux.kpm", fontSize = 15.sp)
                    Text(
                        "内核核心随 boot 刷入，事件 post-fs-data",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
                Switch(checked = withKpm, onCheckedChange = { withKpm = it }, enabled = !running)
            }
            Spacer(Modifier.height(16.dp))
            val enabled = !running && (source == Source.Device || pickedUri != null)
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .height(50.dp)
                    .clip(RoundedCornerShape(16.dp))
                    .background(
                        if (enabled) MaterialTheme.colorScheme.primary
                        else MaterialTheme.colorScheme.primary.copy(alpha = 0.32f)
                    )
                    .clickable(enabled = enabled) {
                        running = true
                        done = null
                        log = "开始修补…"
                        scope.launch {
                            val r = if (source == Source.Device) {
                                val f = BootPatcher.extractFromDevice(ctx, log)
                                if (f == null) {
                                    running = false
                                    log += "\n提取失败：需要 root，或分区名不是 boot"
                                    return@launch
                                }
                                BootPatcher.patchFile(ctx, f, superkey, withKpm)
                            } else {
                                BootPatcher.patchAsync(ctx, pickedUri!!, superkey, withKpm)
                            }
                            log = r.log
                            done = if (r.ok) r.output else null
                            running = false
                        }
                    },
                contentAlignment = Alignment.Center,
            ) {
                Text(
                    if (running) "修补中…" else "开始修补",
                    color = MaterialTheme.colorScheme.onPrimary,
                    fontSize = 15.sp,
                    fontWeight = FontWeight.Medium,
                )
            }
        }

        if (running) {
            LinearProgressIndicator(modifier = Modifier.fillMaxWidth().height(4.dp).clip(RoundedCornerShape(2.dp)))
        }

        if (log.isNotBlank()) {
            Column(modifier = glassCard().padding(20.dp)) {
                Text(
                    if (done != null) "修补完成" else "输出",
                    fontSize = 16.sp,
                    fontWeight = FontWeight.SemiBold,
                    color = if (done != null) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurface,
                )
                Spacer(Modifier.height(8.dp))
                Text(
                    log,
                    fontFamily = FontFamily.Monospace,
                    fontSize = 11.5.sp,
                    lineHeight = 16.sp,
                    modifier = Modifier.heightIn(max = 240.dp).verticalScroll(rememberScrollState()),
                )
                val out = done
                if (out != null) {
                    Spacer(Modifier.height(12.dp))
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .height(46.dp)
                            .clip(RoundedCornerShape(14.dp))
                            .background(MaterialTheme.colorScheme.primary)
                            .clickable {
                                exporting = out
                                exporter.launch("rinux-patched-boot.img")
                            },
                        contentAlignment = Alignment.Center,
                    ) {
                        Text("导出修补后的 boot", color = MaterialTheme.colorScheme.onPrimary, fontSize = 14.sp)
                    }
                }
            }
        }
    }
}

private enum class Source { Pick, Device }

@Composable
private fun Segment(text: String, selected: Boolean, onClick: () -> Unit) {
    Box(
        modifier = Modifier
            .clip(RoundedCornerShape(14.dp))
            .background(
                if (selected) MaterialTheme.colorScheme.primary
                else MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.65f)
            )
            .clickable { onClick() }
            .padding(horizontal = 16.dp, vertical = 10.dp),
    ) {
        Text(
            text,
            fontSize = 13.5.sp,
            fontWeight = if (selected) FontWeight.Medium else FontWeight.Normal,
            color = if (selected) MaterialTheme.colorScheme.onPrimary else MaterialTheme.colorScheme.onSurface,
        )
    }
}

@Composable
private fun glassCard(): Modifier {
    val shape = RoundedCornerShape(28.dp)
    val surface = MaterialTheme.colorScheme.surface
    return Modifier
        .fillMaxWidth()
        .clip(shape)
        .background(Brush.verticalGradient(listOf(surface.copy(alpha = 0.78f), surface.copy(alpha = 0.58f))))
        .border(1.dp, Color.White.copy(alpha = 0.5f), shape)
}
