#include "rinux.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

/*
 * RNM - kernel modules and hooks.
 *
 * RinUx does no kernel work of its own: every request is forwarded to the
 * NexKernux agent over a unix socket. Without the agent, RNM is unavailable
 * while RinM and the permission layer keep working.
 */

static int agent_connect(void)
{
    char path[512];
    rinux_path(path, sizeof path, "nexkernux.sock");

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof sa.sun_path, "%s", path);

    if (connect(fd, (struct sockaddr *)&sa, sizeof sa) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

/* send one request line, print every reply line until EOF */
static int agent_call(const char *req, int echo)
{
    int fd = agent_connect();
    if (fd < 0) return -1;

    size_t len = strlen(req);
    if (write(fd, req, len) != (ssize_t)len || write(fd, "\n", 1) != 1) {
        close(fd);
        return -1;
    }
    shutdown(fd, SHUT_WR);

    char buf[1024];
    ssize_t n;
    int got = 0;
    while ((n = read(fd, buf, sizeof buf - 1)) > 0) {
        buf[n] = 0;
        if (echo) fputs(buf, stdout);
        got++;
    }
    close(fd);
    return got ? 0 : -1;
}

/* state mirror used when no agent is running (dry-run / offline tests) */
static void state_path(char *out, size_t cap) { rinux_path(out, cap, "km.state"); }

static int state_append(const char *line)
{
    char path[512];
    state_path(path, sizeof path);
    FILE *f = fopen(path, "a");
    if (!f) return -1;
    fprintf(f, "%s\n", line);
    fclose(f);
    return 0;
}

int km_load(const char *path)
{
    char req[1024];
    snprintf(req, sizeof req, "KM_LOAD %s", path);

    if (agent_call(req, 1) == 0) {
        char res[256];
        snprintf(res, sizeof res, "load %s", path);
        audit_write("rinux", getuid(), "-", "km-load", res);
        return 0;
    }

    if (!g_dry_run) {
        fprintf(stderr, "error: NexKernux agent not reachable (RNM unavailable)\n");
        return -1;
    }
    char line[1200];
    snprintf(line, sizeof line, "ko|%s", path);
    state_append(line);
    printf("dry-run: kernel module %s queued for NexKernux\n", path);
    audit_write("rinux", getuid(), "-", "km-load", path);
    return 0;
}

int km_unload(const char *name)
{
    char req[512];
    snprintf(req, sizeof req, "KM_UNLOAD %s", name);
    if (agent_call(req, 1) == 0) return 0;
    if (!g_dry_run) return -1;
    printf("dry-run: kernel module %s unload requested\n", name);
    return 0;
}

int km_list(void)
{
    if (agent_call("KM_LIST", 1) == 0) return 0;

    char path[512];
    state_path(path, sizeof path);
    FILE *f = fopen(path, "r");
    if (!f) { printf("NexKernux agent offline, no kernel modules loaded\n"); return -1; }

    char line[1024];
    int n = 0;
    printf("%-10s %s\n", "type", "target");
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *bar = strchr(line, '|');
        if (!bar) continue;
        *bar = 0;
        printf("%-10s %s\n", line, bar + 1);
        n++;
    }
    fclose(f);
    if (!n) printf("(empty)\n");
    return 0;
}

int hook_add(const char *sym, unsigned long long handler)
{
    char req[512];
    snprintf(req, sizeof req, "HOOK_ADD %s 0x%llx", sym, handler);
    if (agent_call(req, 1) == 0) {
        audit_write("rinux", getuid(), "-", "hook-add", sym);
        return 0;
    }
    if (!g_dry_run) {
        fprintf(stderr, "error: NexKernux agent not reachable (RNM unavailable)\n");
        return -1;
    }
    char line[256];
    snprintf(line, sizeof line, "hook|%s -> 0x%llx", sym, handler);
    state_append(line);
    printf("dry-run: hook %s -> 0x%llx queued for NexKernux\n", sym, handler);
    audit_write("rinux", getuid(), "-", "hook-add", sym);
    return 0;
}

int hook_del(const char *sym)
{
    char req[512];
    snprintf(req, sizeof req, "HOOK_DEL %s", sym);
    if (agent_call(req, 1) == 0) return 0;
    if (!g_dry_run) return -1;
    printf("dry-run: hook %s removed\n", sym);
    audit_write("rinux", getuid(), "-", "hook-del", sym);
    return 0;
}

int hook_list(void)
{
    if (agent_call("HOOK_LIST", 1) == 0) return 0;

    char path[512];
    state_path(path, sizeof path);
    FILE *f = fopen(path, "r");
    if (!f) { printf("NexKernux agent offline, no hooks installed\n"); return -1; }

    char line[1024];
    int n = 0;
    while (fgets(line, sizeof line, f)) {
        if (strncmp(line, "hook|", 5)) continue;
        printf("%s", line + 5);
        n++;
    }
    fclose(f);
    if (!n) printf("(none)\n");
    return 0;
}
