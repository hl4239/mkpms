/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * anti-detect-supercall: Hide KPatch-Next supercalls from regular applications
 *
 * KPatch-Next's supercall handler (syscall 45) allows HELLO/VER/KLOG probes.
 *
 * This module adds a guard in the hook chain (runs after KP's handler).
 * If KPatch-Next processed a call from a regular app, override the result
 * with -ENOENT to mimic truncate(2) failure.
 */

#include <compiler.h>
#include <kpmodule.h>
#include <linux/printk.h>
#include <linux/uaccess.h>
#include <linux/string.h>
#include <syscall.h>
#include <kputils.h>
#include <uapi/asm-generic/errno.h>
#include <uapi/scdefs.h>

#define AID_APP_START 10000

static int hook_installed;

/*
 * Before handler — runs AFTER KP's before() in the chain.
 * If KPatch-Next handled a supercall from a regular app, override result.
 */
static void supercall_guard_before(hook_fargs8_t *args, void *udata)
{
    long ver_xx_cmd = (long)syscall_argn(args, 1);
    long cmd = ver_xx_cmd & 0xFFFF;

    if (cmd < SUPERCALL_HELLO || cmd > SUPERCALL_MAX)
        return;

    /* Only intercept calls that KP already processed */
    if (!args->skip_origin)
        return;

    if (current_uid() >= AID_APP_START)
        args->ret = -ENOENT;
}

int supercall_guard_init(void)
{
    hook_err_t err = hook_syscalln(__NR_supercall, 6, supercall_guard_before, 0, 0);
    if (err) {
        pr_err("anti-detect: hook supercall failed: %d\n", err);
        return -1;
    }

    hook_installed = 1;
    pr_info("anti-detect: supercall guard installed\n");
    return 0;
}

void supercall_guard_exit(void)
{
    if (hook_installed) {
        unhook_syscalln(__NR_supercall, supercall_guard_before, 0);
        hook_installed = 0;
        pr_info("anti-detect: supercall guard removed\n");
    }
}
