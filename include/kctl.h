#ifndef RINUX_KCTL_H
#define RINUX_KCTL_H

/* rinux.kpm 的唯一入口：prctl(0x52494E55, cmd, ...) */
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

int kctl_ping(unsigned *major, unsigned *minor);
int kctl_auth(const char *superkey);
int kctl_allow(unsigned uid, unsigned rule, unsigned long seconds);
int kctl_deny(unsigned uid);
int kctl_query(unsigned uid);
int kctl_list(char *buf, int cap);   /* 拼成 "uid rule secs" 多行 */
int kctl_lock(unsigned uid);
int kctl_mod_set(const char *name, const char *path, int enabled);
int kctl_mod_del(const char *name);

int cmd_kctl(int argc, char **argv);

#endif
