/*
 * RinUx - kernel-based permission and module manager for Android.
 * Upper layer: SU authorization, process audit, system modules (RinM),
 * kernel modules (RNM), logs. Kernel primitives come from NexKernux.
 */
#ifndef RINUX_H
#define RINUX_H

#include <stddef.h>
#include <time.h>

#define RINUX_ROOT_ENV     "RINUX_ROOT"
#define RINUX_DEFAULT_ROOT "/data/adb/rinux"

typedef enum {
    SU_DENY = 0,
    SU_ONCE,
    SU_TIMED,
    SU_FOREVER
} su_mode;

extern int g_dry_run;

const char *rinux_root(void);
int  rinux_path(char *out, size_t cap, const char *rel);

/* policy.c */
int  policy_load(void);
int  policy_grant(int uid, const char *pkg, su_mode mode, long ttl_sec);
int  policy_revoke(int uid);
int  policy_check(int uid, const char *pkg, su_mode *out_mode);
void policy_list(void);
void policy_consume_once(int uid);

/* boot_import.c */
int  boot_import(const char *src);
void boot_report(void);

/* audit.c */
int  audit_write(const char *actor, int uid, const char *pkg, const char *cmd, const char *result);
void audit_tail(int lines);

/* module.c - RinM: system modules mounted over the system tree */
typedef struct {
    char id[64];
    char name[128];
    char version[32];
    char author[128];
    char description[256];
    char dir[768];
    int  enabled;
} rinux_module;

int  module_scan(rinux_module **v, size_t *n);
int  module_set_enabled(const char *id, int enabled);
int  module_mount_all(void);
void module_list(void);

/* apps.c - KSU style package/uid listing */
int  cmd_apps(int argc, char **argv);
int  policy_query_fallback(unsigned uid);

/* km.c - RNM: kernel modules and hooks, served by NexKernux */
int  km_load(const char *path);
int  km_unload(const char *name);
int  km_list(void);
int  hook_add(const char *sym, unsigned long long handler);
int  hook_del(const char *sym);
int  hook_list(void);

/* daemon.c */
int  daemon_run(void);

#include "kctl.h"

#endif
