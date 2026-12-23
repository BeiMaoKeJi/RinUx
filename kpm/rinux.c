/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * rinux.kpm —— RinUx 的纯内核级管理核心
 *
 * 设计取向：管理器的全部"判定"必须落在内核里，用户态只做输入输出。
 * 这一条直接抄自 KernelSU 的 allowlist 模型，并借 APatch/KernelPatch 的
 * superkey 与 KPM 装载机制来实现，不引入任何常驻用户态守护进程。
 *
 * 内核内持有三张表：
 *   1) superkey 指纹（SHA-256，首次 AUTH 绑定，之后只校验）
 *   2) allowlist（uid / 规则 / 过期），决定谁能拿 root
 *   3) 模块表（RinM 目录名 + 路径 + enabled），决定哪些模块可见
 *
 * 对外只有一个入口：prctl(0x52494E55, cmd, a2, a3, a4)。
 *   cmd=0 PING      无参，返回版本号
 *   cmd=1 AUTH      a2=superkey 字符串指针，成功返回 1
 *   cmd=2 ALLOW     a2=uid, a3=flags(0=forever,1=once,2=timed), a4=秒
 *   cmd=3 DENY      a2=uid
 *   cmd=4 QUERY     a2=uid，返回 1 允许 / 0 拒绝
 *   cmd=5 LIST      a2=用户缓冲, a3=长度，返回条目数
 *   cmd=6 MODSET    a2=name, a3=path, a4=enabled
 *   cmd=7 MODDEL    a2=name
 *   cmd=8 LOCK      a2=uid，仅该 uid 可再改策略（管理器绑定）
 *
 * 提权不靠用户态 su：hook execve，目标命中 /rinux/bin/su 且 allowlist 放行时，
 * 在 exec 之前把 current 的 cred 换成 root（KernelSU 的 kernel-side su 思路）。
 */

#include <compiler.h>
#include <kpmodule.h>
#include <kputils.h>
#include <kallsyms.h>
#include <hook.h>
#include <syscall.h>
#include <sha256.h>
#include <log.h>
#include <linux/printk.h>
#include <linux/string.h>
#include <uapi/asm-generic/unistd.h>

KPM_NAME("rinux");
KPM_VERSION("0.2.0");
KPM_LICENSE("GPL v2");
KPM_AUTHOR("SIS Studio");
KPM_DESCRIPTION("RinUx kernel-native core: superkey / allowlist / module table / execve su");

#define RINUX_PRCTL_MAGIC 0x52494E55UL /* 'R','I','N','U' */

enum {
    RINUX_CMD_PING = 0,
    RINUX_CMD_AUTH = 1,
    RINUX_CMD_ALLOW = 2,
    RINUX_CMD_DENY = 3,
    RINUX_CMD_QUERY = 4,
    RINUX_CMD_LIST = 5,
    RINUX_CMD_MODSET = 6,
    RINUX_CMD_MODDEL = 7,
    RINUX_CMD_LOCK = 8,
};

enum {
    RINUX_RULE_FOREVER = 0,
    RINUX_RULE_ONCE = 1,
    RINUX_RULE_TIMED = 2,
};

#define RINUX_MAX_ALLOW 256
#define RINUX_MAX_MODS 64
#define RINUX_NAME_LEN 64
#define RINUX_PATH_LEN 160

struct rinux_allow {
    uint32_t uid;
    uint32_t rule;
    uint64_t expire_ns;
    uint32_t used;
};

struct rinux_mod {
    char name[RINUX_NAME_LEN];
    char path[RINUX_PATH_LEN];
    uint32_t enabled;
};

static struct rinux_allow g_allow[RINUX_MAX_ALLOW];
static int g_allow_n;
static struct rinux_mod g_mods[RINUX_MAX_MODS];
static int g_mod_n;

static uint8_t g_key_hash[SHA256_BLOCK_SIZE];
static int g_key_bound;
static int g_manager_uid = -1;

static int g_hook_prctl;
static int g_hook_execve;

static uint64_t (*p_ktime_get_ns)(void);
static void *(*p_prepare_kernel_cred)(void *daemon);
static int (*p_commit_creds)(void *cred);

/* ------------------------------------------------------------------ */
/* 小工具：内核里没有 snprintf 的可靠保证，自己写最小格式化            */
/* ------------------------------------------------------------------ */

static int u_to_dec(uint64_t v, char *out)
{
    char tmp[24];
    int n = 0, i = 0;
    if (!v) {
        out[0] = '0';
        return 1;
    }
    while (v && n < (int)sizeof(tmp)) {
        tmp[n++] = (char)('0' + (v % 10));
        v /= 10;
    }
    while (n) out[i++] = tmp[--n];
    return i;
}

static int hex16(uint64_t v, char *out)
{
    const char *d = "0123456789abcdef";
    int i, started = 0, p = 0;
    for (i = 15; i >= 0; i--) {
        int nib = (int)((v >> (i * 4)) & 0xf);
        if (nib || started || i == 0) {
            out[p++] = d[nib];
            started = 1;
        }
    }
    return p;
}

static int buf_put(char *buf, int cap, int at, const char *s)
{
    while (*s && at < cap - 1) buf[at++] = *s++;
    buf[at < cap ? at : cap - 1] = 0;
    return at;
}

static uint64_t now_ns(void)
{
    return p_ktime_get_ns ? p_ktime_get_ns() : 0;
}

static int streq(const char *a, const char *b)
{
    return strcmp(a, b) == 0;
}

/* ------------------------------------------------------------------ */
/* allowlist                                                          */
/* ------------------------------------------------------------------ */

static struct rinux_allow *find_allow(uint32_t uid)
{
    int i;
    for (i = 0; i < g_allow_n; i++) {
        if (g_allow[i].uid == uid) return &g_allow[i];
    }
    return 0;
}

static int allow_add(uint32_t uid, uint32_t rule, uint64_t seconds)
{
    struct rinux_allow *e = find_allow(uid);
    if (!e) {
        if (g_allow_n >= RINUX_MAX_ALLOW) return -1;
        e = &g_allow[g_allow_n++];
        e->used = 0;
    }
    e->uid = uid;
    e->rule = rule;
    e->expire_ns = (rule == RINUX_RULE_TIMED) ? now_ns() + seconds * 1000000000ULL : 0;
    return 0;
}

static void allow_del(uint32_t uid)
{
    int i;
    for (i = 0; i < g_allow_n; i++) {
        if (g_allow[i].uid == uid) {
            g_allow[i] = g_allow[--g_allow_n];
            return;
        }
    }
}

/* 判定：这是整个管理器唯一的权威来源，用户态拿不到否决权 */
static int allow_check(uint32_t uid)
{
    struct rinux_allow *e = find_allow(uid);
    if (!e) return 0;
    switch (e->rule) {
    case RINUX_RULE_FOREVER:
        return 1;
    case RINUX_RULE_ONCE:
        if (e->used) return 0;
        e->used = 1;
        return 1;
    case RINUX_RULE_TIMED:
        if (e->expire_ns && now_ns() > e->expire_ns) return 0;
        return 1;
    default:
        return 0;
    }
}

/* ------------------------------------------------------------------ */
/* 模块表                                                             */
/* ------------------------------------------------------------------ */

static struct rinux_mod *find_mod(const char *name)
{
    int i;
    for (i = 0; i < g_mod_n; i++) {
        if (streq(g_mods[i].name, name)) return &g_mods[i];
    }
    return 0;
}

static void copy_str(char *dst, const char *src, int cap)
{
    int i = 0;
    while (src[i] && i < cap - 1) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

/* ------------------------------------------------------------------ */
/* superkey                                                           */
/* ------------------------------------------------------------------ */

static void rinux_hash_key(const char *key, uint8_t out[SHA256_BLOCK_SIZE])
{
    SHA256_CTX ctx;
    sha256_init(&ctx);
    sha256_update(&ctx, (const BYTE *)key, strlen(key));
    sha256_final(&ctx, out);
}

static int key_check(const char *key)
{
    uint8_t h[SHA256_BLOCK_SIZE];
    int i;
    if (!key || !key[0]) return 0;
    rinux_hash_key(key, h);
    if (!g_key_bound) {
        for (i = 0; i < SHA256_BLOCK_SIZE; i++) g_key_hash[i] = h[i];
        g_key_bound = 1;
        pr_info("rinux: superkey bound (first auth)\n");
        return 1;
    }
    for (i = 0; i < SHA256_BLOCK_SIZE; i++) {
        if (g_key_hash[i] != h[i]) return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* prctl 入口                                                          */
/* ------------------------------------------------------------------ */

static void rinux_prctl_before(hook_fargs5_t *fargs, void *udata)
{
    uint64_t option;
    uint64_t cmd;
    uint64_t a2, a3, a4;
    uint32_t uid;
    long ret = -1;

    (void)udata;
    option = syscall_argn(fargs, 0);
    if (option != RINUX_PRCTL_MAGIC) return;

    cmd = syscall_argn(fargs, 1);
    a2 = syscall_argn(fargs, 2);
    a3 = syscall_argn(fargs, 3);
    a4 = syscall_argn(fargs, 4);
    uid = (uint32_t)current_uid();

    switch (cmd) {
    case RINUX_CMD_PING:
        ret = 0x00020000; /* 0.2.0 */
        break;

    case RINUX_CMD_AUTH: {
        char key[128];
        if (!a2) break;
        if (compat_strncpy_from_user(key, (const char __user *)a2, sizeof(key)) < 0) break;
        key[sizeof(key) - 1] = 0;
        ret = key_check(key) ? 1 : 0;
        if (ret) {
            g_manager_uid = (int)uid;
            pr_info("rinux: manager uid %u authenticated\n", uid);
        }
        break;
    }

    case RINUX_CMD_LOCK:
        /* 只允许已认证的管理器把自己钉死为唯一策略源 */
        if (g_manager_uid == (int)uid) {
            g_manager_uid = (int)a2;
            ret = 1;
        }
        break;

    case RINUX_CMD_ALLOW:
        if (g_manager_uid != (int)uid) break;
        ret = allow_add((uint32_t)a2, (uint32_t)a3, a4) == 0 ? 1 : 0;
        break;

    case RINUX_CMD_DENY:
        if (g_manager_uid != (int)uid) break;
        allow_del((uint32_t)a2);
        ret = 1;
        break;

    case RINUX_CMD_QUERY:
        ret = allow_check((uint32_t)a2) ? 1 : 0;
        break;

    case RINUX_CMD_LIST: {
        /* a2 = 序号（0 起），返回该序号的 uid；越界返回 -1。
         * 不向用户态写内存 —— 内核不碰用户页，避免 PAN/uaccess 风险。 */
        int idx = (int)a2, field = (int)a3;
        if (idx < 0 || idx >= g_allow_n) {
            ret = -1;
            break;
        }
        if (field == 0) ret = g_allow[idx].uid;
        else if (field == 1) ret = g_allow[idx].rule;
        else ret = (long)(g_allow[idx].expire_ns / 1000000000ULL);
        break;
    }

    case RINUX_CMD_MODSET: {
        char name[RINUX_NAME_LEN], path[RINUX_PATH_LEN];
        struct rinux_mod *m;
        if (g_manager_uid != (int)uid) break;
        if (!a2 || !a3) break;
        if (compat_strncpy_from_user(name, (const char __user *)a2, sizeof(name)) < 0) break;
        if (compat_strncpy_from_user(path, (const char __user *)a3, sizeof(path)) < 0) break;
        name[sizeof(name) - 1] = 0;
        path[sizeof(path) - 1] = 0;
        m = find_mod(name);
        if (!m) {
            if (g_mod_n >= RINUX_MAX_MODS) break;
            m = &g_mods[g_mod_n++];
        }
        copy_str(m->name, name, RINUX_NAME_LEN);
        copy_str(m->path, path, RINUX_PATH_LEN);
        m->enabled = (uint32_t)a4;
        ret = 1;
        break;
    }

    case RINUX_CMD_MODDEL: {
        char name[RINUX_NAME_LEN];
        int i;
        if (g_manager_uid != (int)uid) break;
        if (!a2) break;
        if (compat_strncpy_from_user(name, (const char __user *)a2, sizeof(name)) < 0) break;
        name[sizeof(name) - 1] = 0;
        for (i = 0; i < g_mod_n; i++) {
            if (streq(g_mods[i].name, name)) {
                g_mods[i] = g_mods[--g_mod_n];
                ret = 1;
                break;
            }
        }
        break;
    }

    default:
        break;
    }

    if (ret >= 0) {
        fargs->ret = (uint64_t)ret;
        fargs->skip_origin = 1;
    }
}

/* ------------------------------------------------------------------ */
/* execve 提权                                                        */
/* ------------------------------------------------------------------ */

static int path_is_rinux_su(const char *p)
{
    /* 只认 /data/adb/rinux/bin/su 与 .../rinux/su 两种结尾，避免误伤 */
    int n = (int)strlen(p);
    const char *a = "/rinux/bin/su";
    const char *b = "/rinux/su";
    int la = (int)strlen(a), lb = (int)strlen(b);
    if (n >= la && streq(p + n - la, a)) return 1;
    if (n >= lb && streq(p + n - lb, b)) return 1;
    return 0;
}

static void rinux_execve_before(hook_fargs3_t *fargs, void *udata)
{
    char path[256];
    uint32_t uid;
    const char __user *filename;

    (void)udata;
    filename = (const char __user *)syscall_argn(fargs, 0);
    if (!filename) return;
    if (compat_strncpy_from_user(path, filename, sizeof(path)) < 0) return;
    path[sizeof(path) - 1] = 0;
    if (!path_is_rinux_su(path)) return;

    uid = (uint32_t)current_uid();
    if (!allow_check(uid)) {
        pr_info("rinux: su denied for uid %u\n", uid);
        return;
    }
    if (!p_prepare_kernel_cred || !p_commit_creds) {
        pr_warn("rinux: cred symbols missing, cannot escalate\n");
        return;
    }
    {
        void *cred = p_prepare_kernel_cred(0);
        if (cred) {
            p_commit_creds(cred);
            pr_info("rinux: uid %u escalated to root via su\n", uid);
        }
    }
}

/* ------------------------------------------------------------------ */
/* 控制接口：kptools kpm ctl 读状态                                    */
/* ------------------------------------------------------------------ */

static int fmt_state(char *out, int cap)
{
    int at = 0;
    char num[24];
    at = buf_put(out, cap, at, "version=0.2.0\n");
    at = buf_put(out, cap, at, "key=");
    at = buf_put(out, cap, at, g_key_bound ? "bound" : "unbound");
    at = buf_put(out, cap, at, "\nmanager_uid=");
    at = buf_put(out, cap, at, num + u_to_dec((uint64_t)(g_manager_uid < 0 ? 0 : g_manager_uid), num));
    at = buf_put(out, cap, at, "\nallow=");
    at = buf_put(out, cap, at, num + u_to_dec((uint64_t)g_allow_n, num));
    at = buf_put(out, cap, at, "\nmods=");
    at = buf_put(out, cap, at, num + u_to_dec((uint64_t)g_mod_n, num));
    at = buf_put(out, cap, at, "\nhook_prctl=");
    at = buf_put(out, cap, at, num + u_to_dec((uint64_t)(g_hook_prctl == HOOK_NO_ERR), num));
    at = buf_put(out, cap, at, "\nhook_execve=");
    at = buf_put(out, cap, at, num + u_to_dec((uint64_t)(g_hook_execve == HOOK_NO_ERR), num));
    at = buf_put(out, cap, at, "\n");
    return at;
}

static long rinux_ctl0(const char *args, char *__user out_msg, int outlen)
{
    char buf[512];
    int len;

    if (outlen <= 0 || !out_msg) return 0;

    if (args && streq(args, "allow")) {
        int at = 0, i;
        char line[64];
        for (i = 0; i < g_allow_n; i++) {
            int p = 0;
            p += u_to_dec(g_allow[i].uid, line + p);
            line[p++] = ' ';
            p += u_to_dec(g_allow[i].rule, line + p);
            line[p++] = '\n';
            line[p] = 0;
            at = buf_put(buf, sizeof(buf), at, line);
        }
        len = at;
    } else if (args && streq(args, "mods")) {
        int at = 0, i;
        for (i = 0; i < g_mod_n; i++) {
            at = buf_put(buf, sizeof(buf), at, g_mods[i].name);
            at = buf_put(buf, sizeof(buf), at, g_mods[i].enabled ? " 1\n" : " 0\n");
        }
        len = at;
    } else {
        len = fmt_state(buf, sizeof(buf));
    }

    if (len > outlen) len = outlen;
    compat_copy_to_user(out_msg, buf, len);
    return len;
}

/* ------------------------------------------------------------------ */
/* 生命周期                                                           */
/* ------------------------------------------------------------------ */

static long rinux_init(const char *args, const char *event, void *__user reserved)
{
    hook_err_t err;

    (void)reserved;
    pr_info("rinux: init, event=%s args=%s kpver=%x\n", event ? event : "-", args ? args : "-", kpver);

    p_ktime_get_ns = (void *)kallsyms_lookup_name("ktime_get_ns");
    if (!p_ktime_get_ns) p_ktime_get_ns = (void *)kallsyms_lookup_name("ktime_get");
    p_prepare_kernel_cred = (void *)kallsyms_lookup_name("prepare_kernel_cred");
    p_commit_creds = (void *)kallsyms_lookup_name("commit_creds");
    pr_info("rinux: symbols ktime=%px prepare_kernel_cred=%px commit_creds=%px\n", p_ktime_get_ns,
            p_prepare_kernel_cred, p_commit_creds);

    err = inline_hook_syscalln(__NR_prctl, 5, rinux_prctl_before, 0, 0);
    g_hook_prctl = err;
    pr_info("rinux: prctl hook -> %d\n", err);

    err = inline_hook_syscalln(__NR_execve, 3, rinux_execve_before, 0, 0);
    g_hook_execve = err;
    pr_info("rinux: execve hook -> %d\n", err);

    return 0;
}

static long rinux_exit(void *__user reserved)
{
    (void)reserved;
    if (g_hook_prctl == HOOK_NO_ERR) inline_unhook_syscalln(__NR_prctl, rinux_prctl_before, 0);
    if (g_hook_execve == HOOK_NO_ERR) inline_unhook_syscalln(__NR_execve, rinux_execve_before, 0);
    g_hook_prctl = g_hook_execve = -1;
    pr_info("rinux: exit\n");
    return 0;
}

KPM_INIT(rinux_init);
KPM_CTL0(rinux_ctl0);
KPM_EXIT(rinux_exit);
