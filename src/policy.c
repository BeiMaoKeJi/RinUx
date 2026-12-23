#include "rinux.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

int g_dry_run = 0;

const char *rinux_root(void)
{
    const char *r = getenv(RINUX_ROOT_ENV);
    return (r && *r) ? r : RINUX_DEFAULT_ROOT;
}

int rinux_path(char *out, size_t cap, const char *rel)
{
    int n = snprintf(out, cap, "%s/%s", rinux_root(), rel);
    return (n > 0 && (size_t)n < cap) ? 0 : -1;
}

/* create the root tree: root/, modules/, hooks/, logs/ */
static void ensure_tree(void)
{
    char p[512];
    struct stat st;

    if (stat(rinux_root(), &st) != 0) mkdir(rinux_root(), 0700);

    const char *subs[] = { "modules", "hooks", "logs", NULL };
    for (int i = 0; subs[i]; i++) {
        rinux_path(p, sizeof p, subs[i]);
        if (stat(p, &st) != 0) mkdir(p, 0700);
    }
}

static void ensure_dirs(void) { ensure_tree(); }

/* ---- policy store ------------------------------------------------------ */

typedef struct {
    int        uid;
    char       pkg[128];
    su_mode    mode;
    long long  expire;      /* unix time, 0 = never */
    unsigned long long uses; /* 0 = unlimited for ONCE handled separately */
} rule;

static rule  *g_rules;
static size_t g_nrules;

static void policy_db(char *out, size_t cap) { rinux_path(out, cap, "policy.db"); }

int policy_load(void)
{
    ensure_dirs();
    char path[512];
    policy_db(path, sizeof path);

    free(g_rules);
    g_rules = NULL;
    g_nrules = 0;

    FILE *f = fopen(path, "r");
    if (!f) return 0;

    char line[512];
    while (fgets(line, sizeof line, f)) {
        int uid = 0, mode = 0;
        char pkg[128] = {0};
        long long expire = 0;
        unsigned long long uses = 0;
        if (sscanf(line, "%d|%127[^|]|%d|%lld|%llu", &uid, pkg, &mode, &expire, &uses) < 3)
            continue;
        rule *nv = realloc(g_rules, (g_nrules + 1) * sizeof *nv);
        if (!nv) break;
        g_rules = nv;
        rule *r = &g_rules[g_nrules++];
        r->uid = uid;
        snprintf(r->pkg, sizeof r->pkg, "%s", pkg);
        r->mode = (su_mode)mode;
        r->expire = expire;
        r->uses = uses;
    }
    fclose(f);
    return (int)g_nrules;
}

static int policy_flush(void)
{
    char path[512], tmp[600];
    policy_db(path, sizeof path);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);

    FILE *f = fopen(tmp, "w");
    if (!f) return -1;
    for (size_t i = 0; i < g_nrules; i++)
        fprintf(f, "%d|%s|%d|%lld|%llu\n", g_rules[i].uid, g_rules[i].pkg,
                (int)g_rules[i].mode, g_rules[i].expire, g_rules[i].uses);
    fclose(f);
    return rename(tmp, path);
}

static rule *policy_slot(int uid, const char *pkg)
{
    for (size_t i = 0; i < g_nrules; i++)
        if (g_rules[i].uid == uid && (!pkg || !strcmp(g_rules[i].pkg, pkg))) return &g_rules[i];
    return NULL;
}

int policy_grant(int uid, const char *pkg, su_mode mode, long ttl_sec)
{
    if (!g_rules && policy_load() < 0) return -1;
    rule *r = policy_slot(uid, pkg);
    if (!r) {
        rule *nv = realloc(g_rules, (g_nrules + 1) * sizeof *nv);
        if (!nv) return -1;
        g_rules = nv;
        r = &g_rules[g_nrules++];
        memset(r, 0, sizeof *r);
        r->uid = uid;
        snprintf(r->pkg, sizeof r->pkg, "%s", pkg ? pkg : "*");
    }
    r->mode = mode;
    r->expire = (mode == SU_TIMED && ttl_sec > 0) ? (long long)time(NULL) + ttl_sec : 0;
    r->uses = 0;
    return policy_flush();
}

int policy_revoke(int uid)
{
    if (!g_rules && policy_load() < 0) return -1;
    size_t w = 0;
    for (size_t i = 0; i < g_nrules; i++)
        if (g_rules[i].uid != uid) g_rules[w++] = g_rules[i];
    int removed = (int)(g_nrules - w);
    g_nrules = w;
    policy_flush();
    return removed;
}

int policy_check(int uid, const char *pkg, su_mode *out)
{
    if (!g_rules && policy_load() < 0) return SU_DENY;

    rule *r = policy_slot(uid, pkg);
    if (!r) r = policy_slot(uid, "*");
    if (!r) return SU_DENY;

    if (r->mode == SU_TIMED && r->expire && time(NULL) > r->expire) {
        r->mode = SU_DENY;
        policy_flush();
        return SU_DENY;
    }
    if (out) *out = r->mode;
    return r->mode;
}

void policy_consume_once(int uid)
{
    if (!g_rules && policy_load() < 0) return;
    for (size_t i = 0; i < g_nrules; i++) {
        if (g_rules[i].uid != uid) continue;
        if (g_rules[i].mode != SU_ONCE) continue;
        g_rules[i].mode = SU_DENY;
        policy_flush();
        return;
    }
}

static const char *mode_name(su_mode m)
{
    switch (m) {
    case SU_ONCE:    return "once";
    case SU_TIMED:   return "timed";
    case SU_FOREVER: return "forever";
    default:         return "deny";
    }
}

void policy_list(void)
{
    policy_load();
    if (!g_nrules) { printf("no policy entries\n"); return; }
    printf("%-8s %-28s %-8s %-20s\n", "uid", "package", "mode", "expire");
    for (size_t i = 0; i < g_nrules; i++) {
        char exp[32] = "-";
        if (g_rules[i].expire) {
            time_t t = (time_t)g_rules[i].expire;
            struct tm tm;
            localtime_r(&t, &tm);
            strftime(exp, sizeof exp, "%Y-%m-%d %H:%M:%S", &tm);
        }
        printf("%-8d %-28s %-8s %-20s\n", g_rules[i].uid, g_rules[i].pkg,
               mode_name(g_rules[i].mode), exp);
    }
}

/* 内核核心离线时的降级判定：只看本地策略镜像，不做任何提权承诺 */
int policy_query_fallback(unsigned uid)
{
    su_mode m;
    if (policy_load() != 0) return -1;
    if (policy_check((int)uid, "-", &m) == 0) {
        if (m == SU_TIMED) return 1;
        if (m == SU_ONCE) return 1;
        return 1;
    }
    return 0;
}
