/*
 * kctl.c —— 内核侧唯一入口的客户端封装
 *
 * rinux.kpm 把全部判定放进内核，只开一个 prctl 入口。用户态这边不许自己拍板：
 * 要放行谁、谁已被放行、模块表里有什么，全部问内核。
 * prctl 走 5 个参数，与 KSU 的 prctl(0x4B5355…) 同一套路，编号换成 'RINU'。
 */
#define _GNU_SOURCE
#include "kctl.h"

#include <sys/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define RINUX_PRCTL_MAGIC 0x52494E55UL /* 'R','I','N','U' */

static long nk_sys_prctl(unsigned long a, unsigned long b, unsigned long c, unsigned long d,
                         unsigned long e)
{
    return syscall(SYS_prctl, (int)a, b, c, d, e);
}

int kctl_ping(unsigned *major, unsigned *minor)
{
    long r = nk_sys_prctl(RINUX_PRCTL_MAGIC, RINUX_CMD_PING, 0, 0, 0);
    if (r <= 0) return -1;
    if (major) *major = (unsigned)((r >> 16) & 0xffff);
    if (minor) *minor = (unsigned)(r & 0xffff);
    return 0;
}

int kctl_auth(const char *superkey)
{
    if (!superkey) return -1;
    long r = nk_sys_prctl(RINUX_PRCTL_MAGIC, RINUX_CMD_AUTH, (unsigned long)superkey, 0, 0);
    return r == 1 ? 0 : -1;
}

int kctl_allow(unsigned uid, unsigned rule, unsigned long seconds)
{
    long r = nk_sys_prctl(RINUX_PRCTL_MAGIC, RINUX_CMD_ALLOW, uid, rule, seconds);
    return r == 1 ? 0 : -1;
}

int kctl_deny(unsigned uid)
{
    long r = nk_sys_prctl(RINUX_PRCTL_MAGIC, RINUX_CMD_DENY, uid, 0, 0);
    return r == 1 ? 0 : -1;
}

int kctl_query(unsigned uid)
{
    long r = nk_sys_prctl(RINUX_PRCTL_MAGIC, RINUX_CMD_QUERY, uid, 0, 0);
    if (r < 0) return -1; /* 内核没装 KPM：区别于"拒绝" */
    return r == 1 ? 1 : 0;
}

static long kctl_field(unsigned idx, unsigned field)
{
    return nk_sys_prctl(RINUX_PRCTL_MAGIC, RINUX_CMD_LIST, idx, field, 0);
}

int kctl_list(char *buf, int cap)
{
    int n = 0, at = 0;
    for (unsigned i = 0; i < 256; i++) {
        long uid = kctl_field(i, 0);
        if (uid < 0) break;
        long rule = kctl_field(i, 1);
        long secs = kctl_field(i, 2);
        int w = snprintf(buf + at, (size_t)(cap - at), "%ld %ld %ld\n", uid, rule < 0 ? 0 : rule,
                         secs < 0 ? 0 : secs);
        if (w <= 0 || at + w >= cap) break;
        at += w;
        n++;
    }
    return n;
}

int kctl_lock(unsigned uid)
{
    long r = nk_sys_prctl(RINUX_PRCTL_MAGIC, RINUX_CMD_LOCK, uid, 0, 0);
    return r == 1 ? 0 : -1;
}

int kctl_mod_set(const char *name, const char *path, int enabled)
{
    long r = nk_sys_prctl(RINUX_PRCTL_MAGIC, RINUX_CMD_MODSET, (unsigned long)name,
                          (unsigned long)path, (unsigned long)(enabled ? 1 : 0));
    return r == 1 ? 0 : -1;
}

int kctl_mod_del(const char *name)
{
    long r = nk_sys_prctl(RINUX_PRCTL_MAGIC, RINUX_CMD_MODDEL, (unsigned long)name, 0, 0);
    return r == 1 ? 0 : -1;
}

/* CLI: rinux kctl <cmd> ... */
int cmd_kctl(int argc, char **argv)
{
    const char *sub = argc > 2 ? argv[2] : "ping";
    unsigned major = 0, minor = 0;

    if (!strcmp(sub, "ping")) {
        if (kctl_ping(&major, &minor) != 0) {
            printf("rinux kernel core   : not loaded (prctl 0x%lx -> %s)\n", (unsigned long)RINUX_PRCTL_MAGIC,
                   strerror(errno));
            return 1;
        }
        printf("rinux kernel core   : %u.%u\n", major, minor);
        return 0;
    }
    if (!strcmp(sub, "auth")) {
        if (argc < 4) { fprintf(stderr, "usage: rinux kctl auth <superkey>\n"); return 1; }
        if (kctl_auth(argv[3]) != 0) { fprintf(stderr, "error: auth rejected by kernel\n"); return 1; }
        printf("auth ok\n");
        return 0;
    }
    if (!strcmp(sub, "allow")) {
        if (argc < 4) { fprintf(stderr, "usage: rinux kctl allow <uid> [rule] [secs]\n"); return 1; }
        unsigned uid = (unsigned)strtoul(argv[3], NULL, 10);
        unsigned rule = argc > 4 ? (unsigned)strtoul(argv[4], NULL, 10) : 0;
        unsigned long secs = argc > 5 ? strtoul(argv[5], NULL, 10) : 0;
        if (kctl_allow(uid, rule, secs) != 0) { fprintf(stderr, "error: kernel refused\n"); return 1; }
        printf("allow %u (rule %u)\n", uid, rule);
        return 0;
    }
    if (!strcmp(sub, "deny")) {
        if (argc < 4) { fprintf(stderr, "usage: rinux kctl deny <uid>\n"); return 1; }
        if (kctl_deny((unsigned)strtoul(argv[3], NULL, 10)) != 0) { fprintf(stderr, "error: kernel refused\n"); return 1; }
        printf("denied\n");
        return 0;
    }
    if (!strcmp(sub, "query")) {
        if (argc < 4) { fprintf(stderr, "usage: rinux kctl query <uid>\n"); return 1; }
        int q = kctl_query((unsigned)strtoul(argv[3], NULL, 10));
        if (q < 0) { printf("kernel core offline\n"); return 1; }
        printf("%s\n", q ? "allowed" : "denied");
        return q ? 0 : 2;
    }
    if (!strcmp(sub, "list")) {
        char buf[4096];
        memset(buf, 0, sizeof buf);
        int n = kctl_list(buf, sizeof buf);
        if (n < 0) { printf("kernel core offline\n"); return 1; }
        printf("%s", buf);
        return 0;
    }
    if (!strcmp(sub, "lock")) {
        if (argc < 4) { fprintf(stderr, "usage: rinux kctl lock <uid>  (把自己钉为唯一策略源)\n"); return 1; }
        if (kctl_lock((unsigned)strtoul(argv[3], NULL, 10)) != 0) { fprintf(stderr, "error: kernel refused\n"); return 1; }
        printf("locked\n");
        return 0;
    }
    if (!strcmp(sub, "sync")) {
        /* 把内核里的 allowlist 抄成本地 policy 镜像，用于重刷后快速恢复 */
        char buf[8192];
        unsigned M = 0, m = 0;
        int n;
        if (kctl_ping(&M, &m) != 0) { printf("kernel core offline\n"); return 1; }
        n = kctl_list(buf, sizeof buf);
        const char *root = getenv("RINUX_ROOT");
        if (!root || !*root) root = "/data/adb/rinux";
        char path[256];
        snprintf(path, sizeof path, "%s/policy.kernel", root);
        FILE *f = fopen(path, "w");
        if (!f) { fprintf(stderr, "error: cannot write %s\n", path); return 1; }
        fprintf(f, "%s", buf);
        fclose(f);
        printf("synced %d rule(s) -> %s\n", n, path);
        return 0;
    }
    if (!strcmp(sub, "modset")) {
        if (argc < 6) { fprintf(stderr, "usage: rinux kctl modset <name> <path> <0|1>\n"); return 1; }
        if (kctl_mod_set(argv[3], argv[4], atoi(argv[5])) != 0) { fprintf(stderr, "error: kernel refused\n"); return 1; }
        printf("mod registered\n");
        return 0;
    }
    fprintf(stderr, "usage: rinux kctl ping|auth|allow|deny|query|list|modset\n");
    return 1;
}
