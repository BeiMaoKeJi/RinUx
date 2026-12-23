package io.sis.rinux.manager.core

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/**
 * 页面共享状态：一次刷新把 status / 授权 / 模块 / 内核模块 / 日志全抓一遍。
 * 所有命令都走 RinUx 自己的 CLI，不额外定义协议。
 */
class RinStateHolder {

    var status by mutableStateOf(RinuxCli.RinStatus())
        private set
    var policies by mutableStateOf<List<String>>(emptyList())
        private set
    var modules by mutableStateOf<List<String>>(emptyList())
        private set
    var kernelModules by mutableStateOf<List<String>>(emptyList())
        private set
    var auditLines by mutableStateOf<List<String>>(emptyList())
        private set
    var refreshing by mutableStateOf(false)
        private set
    var lastError by mutableStateOf<String?>(null)
        private set

    /** 权限类命令是否至少有一次跑在 root 下。 */
    var rootGranted by mutableStateOf(false)
        private set

    suspend fun refresh() {
        refreshing = true
        withContext(Dispatchers.IO) {
            val st = RinuxCli.status()
            status = st
            if (st.reachable) {
                policies = RinuxCli.policyList()
                modules = RinuxCli.moduleList()
                kernelModules = RinuxCli.kmList()
                auditLines = RinuxCli.audit(120)
                lastError = null
            } else {
                policies = emptyList()
                modules = emptyList()
                kernelModules = emptyList()
                auditLines = emptyList()
                lastError = st.raw.ifBlank { "rinux 未响应" }
            }
            rootGranted = RinuxCli.exec("id -u").out.trim() == "0"
        }
        refreshing = false
    }

    suspend fun runCommand(vararg args: String): String {
        val r = withContext(Dispatchers.IO) { RinuxCli.rinux(*args) }
        refresh()
        return r.out
    }
}

/** 设备与系统信息（不需要 root 的部分直接用 Build / System）。 */
object DeviceInfo {
    fun name(): String = listOf(android.os.Build.MANUFACTURER, android.os.Build.MODEL)
        .filter { it.isNotBlank() }
        .joinToString(" ")

    fun systemVersion(): String = "Android ${android.os.Build.VERSION.RELEASE} (API ${android.os.Build.VERSION.SDK_INT})"

    fun kernel(): String = System.getProperty("os.version") ?: "unknown"

    fun selinux(): String {
        val r = RinuxCli.exec("getenforce")
        return r.out.trim().ifBlank { "N/A" }
    }
}
