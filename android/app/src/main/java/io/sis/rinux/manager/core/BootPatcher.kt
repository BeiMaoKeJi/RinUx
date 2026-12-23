package io.sis.rinux.manager.core

import android.content.Context
import android.net.Uri
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File

/**
 * 设备内 Boot 修补：完全照 APatch / KernelPatch 的流程走一遍。
 *
 *  1. 首次把 assets 里的 kptools(arm64) / kpimg / rinux.kpm 落到 filesDir/bin，chmod 700
 *  2. 把用户选的 boot.img 拷进 filesDir/work
 *  3. kptools -p -i in -k kpimg -s <superkey> -M rinux.kpm -T kpm -V post-fs-data -o out
 *  4. 产物留在 filesDir/out，由调用方导出
 *
 * 全过程不依赖 PC，也不依赖已 root —— kptools 只是纯文件运算。
 */
object BootPatcher {

    data class Result(val ok: Boolean, val output: File?, val log: String)

    fun binDir(ctx: Context): File = File(ctx.filesDir, "bin").apply { mkdirs() }
    fun workDir(ctx: Context): File = File(ctx.filesDir, "work").apply { mkdirs() }
    fun outDir(ctx: Context): File = File(ctx.filesDir, "out").apply { mkdirs() }

    private fun unpack(ctx: Context, asset: String, target: File) {
        if (target.exists() && target.length() > 0) return
        ctx.assets.open(asset).use { input ->
            target.outputStream().use { output -> input.copyTo(output) }
        }
        target.setExecutable(true, false)
        target.setReadable(true, true)
    }

    /** 把 assets 铺到 filesDir/bin，返回 (kptools, kpimg, kpm) */
    fun ensureTools(ctx: Context): Triple<File, File, File> {
        val dir = binDir(ctx)
        val kptools = File(dir, "kptools")
        val kpimg = File(dir, "kpimg")
        val kpm = File(dir, "rinux.kpm")
        unpack(ctx, "kptools-arm64", kptools)
        unpack(ctx, "kpimg", kpimg)
        unpack(ctx, "rinux.kpm", kpm)
        return Triple(kptools, kpimg, kpm)
    }

    /** 把 content:// 的 boot 镜像拷进私有目录，避免权限和路径问题 */
    fun importBoot(ctx: Context, uri: Uri): File {
        val dst = File(workDir(ctx), "boot.img")
        ctx.contentResolver.openInputStream(uri).use { input ->
            requireNotNull(input) { "无法读取所选文件" }
            dst.outputStream().use { out -> input.copyTo(out) }
        }
        return dst
    }

    /** 从设备分区直接读 boot（需要 root）；失败返回 null */
    fun extractFromDevice(ctx: Context, sink: String = ""): File? {
        return try {
            val dst = File(workDir(ctx), "boot-device.img")
            if (dst.exists()) dst.delete()
            val p = ProcessBuilder("su", "-c", "dd if=/dev/block/by-name/boot of=${dst.absolutePath}")
                .redirectErrorStream(true).start()
            p.inputStream.bufferedReader().readText()
            val rc = p.waitFor()
            if (rc == 0 && dst.exists() && dst.length() > 0) dst else null
        } catch (_: Throwable) {
            null
        }
    }

    /** 已落到本地的镜像直接修补（设备提取路径用） */
    fun patchFile(ctx: Context, input: File, superkey: String, withKpm: Boolean): Result =
        runPatch(ctx, input, superkey, withKpm)

    fun patch(ctx: Context, uri: Uri, superkey: String, withKpm: Boolean): Result {
        val sb = StringBuilder()
        return try {
            val (kptools, kpimg, kpm) = ensureTools(ctx)
            sb.appendLine("[1/3] 工具就绪: ${kptools.absolutePath}")
            val input = importBoot(ctx, uri)
            sb.appendLine("[2/3] 已导入 ${input.length() / 1024 / 1024} MB boot 镜像")

            val out = File(outDir(ctx), "rinux-patched-boot.img")
            if (out.exists()) out.delete()

            val cmd = mutableListOf(
                kptools.absolutePath, "-p",
                "-i", input.absolutePath,
                "-k", kpimg.absolutePath,
                "-s", superkey,
            )
            if (withKpm) {
                cmd += listOf("-M", kpm.absolutePath, "-T", "kpm", "-V", "post-fs-data")
            }
            cmd += listOf("-o", out.absolutePath)

            sb.appendLine("[3/3] ${cmd.joinToString(" ")}")
            val proc = ProcessBuilder(cmd).redirectErrorStream(true).start()
            proc.inputStream.bufferedReader().forEachLine { sb.appendLine(it) }
            val rc = proc.waitFor()
            sb.appendLine("exit=$rc")

            if (rc == 0 && out.exists() && out.length() > 0) {
                Result(true, out, sb.toString())
            } else {
                Result(false, null, sb.toString())
            }
        } catch (t: Throwable) {
            sb.appendLine("error: ${t.message}")
            Result(false, null, sb.toString())
        }
    }

    private fun runPatch(ctx: Context, input: File, superkey: String, withKpm: Boolean): Result {
        val sb = StringBuilder()
        return try {
            val (kptools, kpimg, kpm) = ensureTools(ctx)
            sb.appendLine("[1/3] 工具就绪")
            sb.appendLine("[2/3] 输入 ${input.absolutePath} (${input.length() / 1024 / 1024} MB)")
            val out = File(outDir(ctx), "rinux-patched-boot.img")
            if (out.exists()) out.delete()
            val cmd = mutableListOf(kptools.absolutePath, "-p", "-i", input.absolutePath,
                "-k", kpimg.absolutePath, "-s", superkey)
            if (withKpm) cmd += listOf("-M", kpm.absolutePath, "-T", "kpm", "-V", "post-fs-data")
            cmd += listOf("-o", out.absolutePath)
            sb.appendLine("[3/3] 开始修补")
            val proc = ProcessBuilder(cmd).redirectErrorStream(true).start()
            proc.inputStream.bufferedReader().forEachLine { sb.appendLine(it) }
            val rc = proc.waitFor()
            sb.appendLine("exit=$rc")
            if (rc == 0 && out.exists() && out.length() > 0) Result(true, out, sb.toString())
            else Result(false, null, sb.toString())
        } catch (t: Throwable) {
            sb.appendLine("error: ${t.message}")
            Result(false, null, sb.toString())
        }
    }

    suspend fun patchAsync(ctx: Context, uri: Uri, superkey: String, withKpm: Boolean): Result =
        withContext(Dispatchers.IO) { patch(ctx, uri, superkey, withKpm) }
}
