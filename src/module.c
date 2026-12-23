#include "rinux.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

/*
 * RinM - system modules.
 *
 * A module is a directory holding module.prop plus an optional
 * system/ tree. Enabling a module bind-mounts every file under
 * system/ onto the matching path, so the partition itself is never
 * modified and disabling the module restores the original files.
 */

static int parse_prop(const char *path, rinux_module *m)
{
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = line, *v = eq + 1;
        v[strcspn(v, "\r\n")] = 0;
        if (!strcmp(k, "id")) snprintf(m->id, sizeof m->id, "%s", v);
        else if (!strcmp(k, "name")) snprintf(m->name, sizeof m->name, "%s", v);
        else if (!strcmp(k, "version")) snprintf(m->version, sizeof m->version, "%s", v);
        else if (!strcmp(k, "author")) snprintf(m->author, sizeof m->author, "%s", v);
        else if (!strcmp(k, "description")) snprintf(m->description, sizeof m->description, "%s", v);
    }
    fclose(f);
    return m->id[0] ? 0 : -1;
}

int module_scan(rinux_module **out, size_t *out_n)
{
    char dir[512];
    rinux_path(dir, sizeof dir, "modules");

    *out = NULL;
    *out_n = 0;

    DIR *d = opendir(dir);
    if (!d) return 0;

    struct dirent *de;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        char mdir[768], prop[1024], flag[1024];
        snprintf(mdir, sizeof mdir, "%s/%s", dir, de->d_name);
        snprintf(prop, sizeof prop, "%s/module.prop", mdir);

        rinux_module m;
        memset(&m, 0, sizeof m);
        if (parse_prop(prop, &m) != 0) continue;
        snprintf(m.dir, sizeof m.dir, "%s", mdir);
        snprintf(flag, sizeof flag, "%s/disable", mdir);
        m.enabled = access(flag, F_OK) != 0;

        rinux_module *nv = realloc(*out, (*out_n + 1) * sizeof *nv);
        if (!nv) break;
        *out = nv;
        (*out)[(*out_n)++] = m;
    }
    closedir(d);
    return (int)*out_n;
}

int module_set_enabled(const char *id, int enabled)
{
    rinux_module *v = NULL;
    size_t n = 0;
    module_scan(&v, &n);

    int rc = -1;
    for (size_t i = 0; i < n; i++) {
        if (strcmp(v[i].id, id)) continue;
        char flag[1024];
        snprintf(flag, sizeof flag, "%s/disable", v[i].dir);
        if (enabled) {
            rc = unlink(flag) == 0 || errno == ENOENT ? 0 : -1;
        } else {
            FILE *f = fopen(flag, "w");
            if (f) { fclose(f); rc = 0; }
        }
        /* 内核在线时以内核表为准：kpm 里的 g_mods 决定 RinM 模块可见性，
         * 文件只是备份（重刷后由 rinux module mount 重新同步）。 */
        if (kctl_ping(NULL, NULL) == 0) {
            if (kctl_mod_set(v[i].id, v[i].dir, enabled) != 0) {
                free(v);
                errno = EPERM;
                return -1;
            }
        }
        char result[64];
        snprintf(result, sizeof result, "%s %s", enabled ? "enabled" : "disabled", id);
        audit_write("rinux", getuid(), "-", "module", result);
        break;
    }
    free(v);
    return rc;
}

static int bind_one(const char *src, const char *rel)
{
    char target[1024];
    snprintf(target, sizeof target, "/%s", rel);

    if (g_dry_run) {
        printf("  bind  %s -> %s\n", src, target);
        return 0;
    }
    struct stat st;
    if (stat(target, &st) != 0) return -1;
    if (mount(src, target, NULL, MS_BIND, NULL) != 0) return -1;
    return 0;
}

static int walk(const char *base, const char *rel, int *count)
{
    char dir[1024];
    snprintf(dir, sizeof dir, "%s/%s", base, rel);

    DIR *d = opendir(dir);
    if (!d) return 0;

    struct dirent *de;
    int rc = 0;
    while ((de = readdir(d))) {
        if (de->d_name[0] == '.') continue;
        char crel[768], cpath[1200];
        if (rel[0]) snprintf(crel, sizeof crel, "%s/%s", rel, de->d_name);
        else        snprintf(crel, sizeof crel, "%s", de->d_name);
        snprintf(cpath, sizeof cpath, "%s/%s", base, crel);

        struct stat st;
        if (stat(cpath, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (walk(base, crel, count) != 0) rc = -1;
        } else {
            if (bind_one(cpath, crel) == 0) (*count)++;
            else rc = -1;
        }
    }
    closedir(d);
    return rc;
}

int module_mount_all(void)
{
    rinux_module *v = NULL;
    size_t n = 0;
    module_scan(&v, &n);

    int total = 0, failed = 0;
    for (size_t i = 0; i < n; i++) {
        if (!v[i].enabled) continue;
        char sysdir[1200];
        snprintf(sysdir, sizeof sysdir, "%s/system", v[i].dir);

        struct stat st;
        if (stat(sysdir, &st) != 0) continue;

        printf("[%s] %s\n", v[i].id, v[i].name);
        int c = 0;
        if (walk(sysdir, "", &c) != 0) failed++;
        total += c;
    }
    free(v);

    char result[128];
    snprintf(result, sizeof result, "mount %d file(s), %d module(s) failed", total, failed);
    audit_write("rinux", getuid(), "-", "module-mount", result);
    printf("%s\n", result);
    return failed ? -1 : 0;
}

void module_list(void)
{
    rinux_module *v = NULL;
    size_t n = 0;
    module_scan(&v, &n);
    if (!n) { printf("no modules\n"); return; }

    printf("%-20s %-10s %-8s %s\n", "id", "version", "state", "name");
    for (size_t i = 0; i < n; i++)
        printf("%-20s %-10s %-8s %s\n", v[i].id, v[i].version,
               v[i].enabled ? "enabled" : "disabled", v[i].name);
    free(v);
}
