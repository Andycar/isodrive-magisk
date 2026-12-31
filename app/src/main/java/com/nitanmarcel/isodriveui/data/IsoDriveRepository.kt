package com.nitanmarcel.isodriveui.data

import com.topjohnwu.superuser.Shell

private const val BINARY = "/system/bin/isodrive"

enum class Session { IDLE, WATCHING, MANUAL }

data class MountOptions(
    val uefi: Boolean = true,
    val readWrite: Boolean = false,
    val cdrom: Boolean = false,
    val forceConfigfs: Boolean = false,
    val forceUsbGadget: Boolean = false,
)

data class ShellResult(val success: Boolean, val output: List<String>)

/**
 * Talks to the `isodrive` binary installed by the isodrive Magisk module
 * (/system/bin/isodrive) over a root shell via libsu.
 */
class IsoDriveRepository {

    fun isRootAvailable(): Boolean = Shell.getShell().isRoot

    // Older versions interpret unknown options as image paths. Never probe
    // them with --session or --status before checking the installed module.
    fun isBinaryInstalled(): Boolean = Shell.cmd(
        "test -x $BINARY && test -f /system/etc/isodrive/uefi-v1"
    ).exec().isSuccess

    fun session(): Session? {
        val result = Shell.cmd("$BINARY --session").exec()
        if (!result.isSuccess) return null
        return when (result.out.firstOrNull()) {
            "session=idle" -> Session.IDLE
            "session=watching" -> Session.WATCHING
            "session=manual" -> Session.MANUAL
            else -> null
        }
    }

    fun listDirectory(path: String): ShellResult {
        val result = Shell.cmd("ls -1Ap -- ${shellQuote(path)}").exec()
        return ShellResult(result.isSuccess, result.out)
    }

    fun mount(filePath: String, options: MountOptions): ShellResult {
        if (options.uefi) {
            val result = Shell.cmd("$BINARY --uefi ${shellQuote(filePath)}").exec()
            return ShellResult(result.isSuccess, result.out)
        }
        val args = mutableListOf(BINARY, shellQuote(filePath))
        if (options.readWrite) args += "-rw"
        if (options.cdrom) args += "-cdrom"
        if (options.forceConfigfs) args += "-configfs"
        if (options.forceUsbGadget) args += "-usbgadget"
        val result = Shell.cmd(args.joinToString(" ")).exec()
        return ShellResult(result.isSuccess, result.out)
    }

    fun unmount(restore: Boolean): ShellResult {
        val result = Shell.cmd(if (restore) "$BINARY --restore" else BINARY).exec()
        return ShellResult(result.isSuccess, result.out)
    }

    private fun shellQuote(value: String) = "'" + value.replace("'", "'\\''") + "'"
}
