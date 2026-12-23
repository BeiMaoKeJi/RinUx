#include "rinux.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int su_client(int argc, char **argv);

static void usage(void)
{
    fprintf(stderr,
        "rinux - kernel permission and module manager\n"
        "\n"
        "  rinuxd                     run the authorization daemon\n"
        "  rinux su <command...>      request root and run a command\n"
        "  rinux policy list\n"
        "  rinux policy grant <uid> <pkg> <once|timed|forever> [ttl]\n"
        "  rinux policy revoke <uid>\n"
        "  rinux module list | enable <id> | disable <id> | mount\n"
        "  rinux km list | load <path> | unload <name>\n"
        "  rinux hook list | add <symbol> <handler> | del <symbol>\n"
        "  rinux audit [lines]\n"
        "  rinux kctl ping|auth|allow|deny|query|list|lock|sync|modset\n"
        "  rinux apps                 list packages with kernel verdict\n"
        "  rinux boot import <boot.img> | boot info\n"
        "  rinux status\n"
        "\n"
        "Set RINUX_ROOT to relocate the data directory (default %s).\n",
        RINUX_DEFAULT_ROOT);
}

static int cmd_status(void)
{
    printf("root      : %s\n", rinux_root());

    int n = policy_load();
    printf("policy    : %d rule(s)\n", n);

    rinux_module *v = NULL;
    size_t m = 0;
    module_scan(&v, &m);
    size_t on = 0;
    for (size_t i = 0; i < m; i++) if (v[i].enabled) on++;
    printf("modules   : %zu installed, %zu enabled (RinM)\n", m, on);
    free(v);

    boot_report();

    char sock[512];
    rinux_path(sock, sizeof sock, "rinuxd.sock");
    printf("daemon    : %s\n", access(sock, F_OK) == 0 ? "running" : "not running");
    rinux_path(sock, sizeof sock, "nexkernux.sock");
    printf("nexkernux : %s\n", access(sock, F_OK) == 0 ? "connected" : "offline (RNM unavailable)");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) { usage(); return 1; }

    const char *cmd = argv[1];
    if (!strcmp(cmd, "-h") || !strcmp(cmd, "--help") || !strcmp(cmd, "help")) { usage(); return 0; }
    const char *dr = getenv("RINUX_DRY_RUN");
    if (dr && *dr && strcmp(dr, "0")) g_dry_run = 1;

    if (!strcmp(cmd, "daemon") || !strcmp(cmd, "rinuxd")) return daemon_run();
    if (!strcmp(cmd, "status")) return cmd_status();
    if (!strcmp(cmd, "boot")) {
        const char *sub = argc > 2 ? argv[2] : "";
        if (!strcmp(sub, "import") && argc > 3) return boot_import(argv[3]);
        if (!strcmp(sub, "info") || !strcmp(sub, "list")) { boot_report(); return 0; }
        fprintf(stderr, "usage: rinux boot import <boot.img> | rinux boot info\n");
        return 1;
    }

    if (!strcmp(cmd, "kctl")) return cmd_kctl(argc, argv);
    if (!strcmp(cmd, "apps")) return cmd_apps(argc - 1, argv + 1);
    if (!strcmp(cmd, "su")) return su_client(argc - 2, argv + 2);

    if (!strcmp(cmd, "policy")) {
        const char *sub = argc > 2 ? argv[2] : "list";
        if (!strcmp(sub, "list")) { policy_list(); return 0; }
        if (!strcmp(sub, "grant")) {
            if (argc < 6) { fprintf(stderr, "usage: policy grant <uid> <pkg> <mode> [ttl]\n"); return 1; }
            su_mode m = SU_FOREVER;
            if (!strcmp(argv[5], "once")) m = SU_ONCE;
            else if (!strcmp(argv[5], "timed")) m = SU_TIMED;
            long ttl = argc > 6 ? strtol(argv[6], NULL, 10) : 3600;
            if (policy_grant(atoi(argv[3]), argv[4], m, ttl) != 0) {
                fprintf(stderr, "error: cannot write policy\n");
                return 1;
            }
            audit_write("cli", atoi(argv[3]), argv[4], "policy", argv[5]);
            printf("granted uid %s (%s) mode %s\n", argv[3], argv[4], argv[5]);
            return 0;
        }
        if (!strcmp(sub, "revoke")) {
            if (argc < 4) { fprintf(stderr, "usage: policy revoke <uid>\n"); return 1; }
            int n = policy_revoke(atoi(argv[3]));
            audit_write("cli", atoi(argv[3]), "-", "policy", "revoke");
            printf("revoked %d rule(s) for uid %s\n", n, argv[3]);
            return 0;
        }
        usage();
        return 1;
    }

    if (!strcmp(cmd, "module")) {
        const char *sub = argc > 2 ? argv[2] : "list";
        if (!strcmp(sub, "list")) { module_list(); return 0; }
        if (!strcmp(sub, "enable") || !strcmp(sub, "disable")) {
            if (argc < 4) { fprintf(stderr, "usage: module %s <id>\n", sub); return 1; }
            int on = !strcmp(sub, "enable");
            if (module_set_enabled(argv[3], on) != 0) {
                fprintf(stderr, "error: module %s not found\n", argv[3]);
                return 1;
            }
            printf("module %s %s\n", argv[3], on ? "enabled" : "disabled");
            return 0;
        }
        if (!strcmp(sub, "mount")) return module_mount_all() == 0 ? 0 : 1;
        usage();
        return 1;
    }

    if (!strcmp(cmd, "km")) {
        const char *sub = argc > 2 ? argv[2] : "list";
        if (!strcmp(sub, "list")) return km_list() == 0 ? 0 : 1;
        if (!strcmp(sub, "load")) {
            if (argc < 4) { fprintf(stderr, "usage: km load <path>\n"); return 1; }
            return km_load(argv[3]) == 0 ? 0 : 1;
        }
        if (!strcmp(sub, "unload")) {
            if (argc < 4) { fprintf(stderr, "usage: km unload <name>\n"); return 1; }
            return km_unload(argv[3]) == 0 ? 0 : 1;
        }
        usage();
        return 1;
    }

    if (!strcmp(cmd, "hook")) {
        const char *sub = argc > 2 ? argv[2] : "list";
        if (!strcmp(sub, "list")) return hook_list() == 0 ? 0 : 1;
        if (!strcmp(sub, "add")) {
            if (argc < 5) { fprintf(stderr, "usage: hook add <symbol> <handler>\n"); return 1; }
            return hook_add(argv[3], strtoull(argv[4], NULL, 0)) == 0 ? 0 : 1;
        }
        if (!strcmp(sub, "del")) {
            if (argc < 4) { fprintf(stderr, "usage: hook del <symbol>\n"); return 1; }
            return hook_del(argv[3]) == 0 ? 0 : 1;
        }
        usage();
        return 1;
    }

    if (!strcmp(cmd, "audit")) {
        audit_tail(argc > 2 ? atoi(argv[2]) : 20);
        return 0;
    }

    usage();
    return 1;
}
