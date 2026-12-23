package io.sis.rinux.manager.core

import java.io.BufferedReader
import java.io.InputStreamReader
import java.util.concurrent.TimeUnit

/**
 * RinUx 管理端的唯一数据入口：把 root shell 里 `rinux` 的输出抓回来。
 *
 * 约定：
 *  - 二进制名字可用环境变量 RINUX_BIN 覆盖，默认 rinux（通常软链到 /data/adb/rinux/rinux）。
 *  - 拿不到 root 时优先降级到 `sh -c`，只读取不需要特权的路径，UI 上会显示离线。
 */
object RinuxCli {

    private const val TIMEOUT_SEC = 8L

    val bin: String
        get() = System.getenv("RINUX_BIN")?.takeIf { it.isNotBlank() } ?: "rinux"

    data class ExecResult(val ok: Boolean, val out: String, val viaRoot: Boolean)

    fun exec(cmd: String): ExecResult {
        runCatching { run(listOf("su", "-c", cmd)) }.getOrNull()?.let { r ->
            if (r.second.isNotBlank() || r.first == 0) return ExecResult(true, r.second, true)
        }
        val r = runCatching { run(listOf("sh", "-c", cmd)) }.getOrNull()
            ?: return ExecResult(false, "无法执行 shell", false)
        return ExecResult(r.first == 0, r.second, false)
    }

    /** 返回 (exitCode, stdout+stderr) */
    private fun run(argv: List<String>): Pair<Int, String> {
        val pb = ProcessBuilder(argv).redirectErrorStream(true)
        val p = pb.start()
        val sb = StringBuilder()
        BufferedReader(InputStreamReader(p.inputStream)).useLines { lines ->
            lines.forEach { sb.append(it).append('\n') }
        }
        if (!p.waitFor(TIMEOUT_SEC, TimeUnit.SECONDS)) {
            p.destroyForcibly()
            return Pair(-1, sb.toString() + "\n[timeout]")
        }
        return Pair(p.exitValue(), sb.toString().trimEnd())
    }

    fun rinux(vararg args: String): ExecResult = exec((listOf(bin) + args).joinToString(" "))

    // ------------------------------------------------------------------
    // 结构化读取
    // ------------------------------------------------------------------

    data class RinStatus(
        val root: String = "",
        val policyCount: Int = 0,
        val modulesInstalled: Int = 0,
        val modulesEnabled: Int = 0,
        val boot: String = "",
        val daemonRunning: Boolean = false,
        val nexkernuxOnline: Boolean = false,
        val kernelVersion: String = "offline",
        val allowCount: Int = 0,
        val reachable: Boolean = false,
        val raw: String = "",
    )

    /** 内核核心是否在位：读 `rinux kctl ping` 的版本行。 */
    fun kernelVersion(): String {
        val r = rinux("kctl", "ping")
        val v = r.out.lineSequence()
            .firstOrNull { it.contains("kernel core") }
            ?.substringAfter(':')?.trim().orEmpty()
        return if (v.isEmpty() || !v[0].isDigit()) "offline" else v
    }

    /** 内核 allowlist 条数，判定权威在 kpm，不读本地文件。 */
    fun allowCount(): Int {
        val r = rinux("kctl", "list")
        if (!r.ok) return 0
        return r.out.lineSequence().count { it.isNotBlank() }
    }

    fun status(): RinStatus {
        val r = rinux("status")
        if (!r.ok && r.out.isBlank()) return RinStatus(reachable = false, raw = r.out)
        var st = RinStatus(reachable = true, raw = r.out)
        r.out.lineSequence().forEach { line ->
            val key = line.substringBefore(':', "").trim()
            val value = line.substringAfter(':', "").trim()
            when (key) {
                "root" -> st = st.copy(root = value)
                "policy" -> st = st.copy(policyCount = value.substringBefore(' ').toIntOrNull() ?: 0)
                "modules" -> {
                    val installed = Regex("(\\d+)\\s+installed").find(value)?.groupValues?.get(1)?.toIntOrNull() ?: 0
                    val enabled = Regex("(\\d+)\\s+enabled").find(value)?.groupValues?.get(1)?.toIntOrNull() ?: 0
                    st = st.copy(modulesInstalled = installed, modulesEnabled = enabled)
                }
                "boot" -> st = st.copy(boot = value)
                "daemon" -> st = st.copy(daemonRunning = value == "running")
                "nexkernux" -> st = st.copy(nexkernuxOnline = value.startsWith("connected"))
            }
        }
        val kv = kernelVersion()
        return st.copy(kernelVersion = kv, allowCount = allowCount())
    }

    /** `rinux policy list` 的表格行（跳过表头）。 */
    fun policyList(): List<String> {
        val r = rinux("policy", "list")
        return r.out.lineSequence()
            .drop(1)
            .filter { it.isNotBlank() }
            .toList()
    }

    fun moduleList(): List<String> {
        val r = rinux("module", "list")
        return r.out.lineSequence().filter { it.isNotBlank() && it != "no modules" }.toList()
    }

    fun kmList(): List<String> {
        val r = rinux("km", "list")
        return r.out.lineSequence()
            .filter { it.isNotBlank() && !it.startsWith("NexKernux agent offline") }
            .toList()
    }

    fun audit(lines: Int = 100): List<String> {
        val r = rinux("audit", lines.toString())
        return r.out.lineSequence().filter { it.isNotBlank() }.toList()
    }
}
