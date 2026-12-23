/*
 * apps.c —— KSU 式应用清单：把「装了什么、谁被授权」一次列清。
 * 内核在线时授权状态问内核，不在线时用 policy 文件镜像。
 */
#define _GNU_SOURCE
#include "rinux.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int cmd_apps(int argc, char **argv)
{
    (void)argc; (void)argv;
    int kernel = kctl_ping(NULL, NULL) == 0;

    FILE *f = popen("pm list packages -U 2>/dev/null", "r");
    if (!f) { fprintf(stderr, "apps: pm not available\n"); return 1; }

    printf("%-8s %-6s %s\n", "UID", "STATE", "PACKAGE");
    char line[512];
    int total = 0, allowed = 0;
    while (fgets(line, sizeof line, f)) {
        char *pkg = strstr(line, "package:");
        if (!pkg) continue;
        pkg += 8;
        char *nl = strchr(pkg, '\n');
        if (nl) *nl = 0;
        unsigned uid = 0;
        char *u = strstr(line, " uid:");
        if (u) uid = (unsigned)strtoul(u + 5, NULL, 10);
        int st = kernel ? kctl_query(uid) : policy_query_fallback(uid);
        const char *s = st == 1 ? "allow" : st == 0 ? "deny" : "?";
        if (st == 1) allowed++;
        printf("%-8u %-6s %s\n", uid, s, pkg);
        total++;
    }
    pclose(f);
    printf("\n%d package(s), %d allowed (source: %s)\n", total, allowed,
           kernel ? "kernel" : "policy file");
    return 0;
}
