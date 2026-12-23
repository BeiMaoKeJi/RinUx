#include "rinux.h"

#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

/* Authorization endpoint: apps talk to rinuxd, rinuxd answers from policy. */

#define PROMPT_TIMEOUT 30
#define MAX_PENDING 64

typedef struct {
    int    id;
    int    uid;
    char   pkg[128];
    char   cmd[512];
    time_t at;
} pending_req;

static pending_req g_pending[MAX_PENDING];
static int g_pending_n;
static int g_next_id = 1;

static void pending_db(char *out, size_t cap) { rinux_path(out, cap, "pending.db"); }

static void pending_save(void)
{
    char path[512];
    pending_db(path, sizeof path);
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < g_pending_n; i++)
        fprintf(f, "%d|%d|%s|%s|%ld\n", g_pending[i].id, g_pending[i].uid,
                g_pending[i].pkg, g_pending[i].cmd, (long)g_pending[i].at);
    fclose(f);
}

static pending_req *pending_find(int id)
{
    for (int i = 0; i < g_pending_n; i++)
        if (g_pending[i].id == id) return &g_pending[i];
    return NULL;
}

static int pending_push(int uid, const char *pkg, const char *cmd)
{
    if (g_pending_n >= MAX_PENDING) {
        memmove(&g_pending[0], &g_pending[1], sizeof(pending_req) * (MAX_PENDING - 1));
        g_pending_n = MAX_PENDING - 1;
    }
    pending_req *r = &g_pending[g_pending_n++];
    r->id = g_next_id++;
    r->uid = uid;
    snprintf(r->pkg, sizeof r->pkg, "%s", pkg);
    snprintf(r->cmd, sizeof r->cmd, "%s", cmd);
    r->at = time(NULL);
    pending_save();
    return r->id;
}

static void pending_drop(int id)
{
    for (int i = 0; i < g_pending_n; i++) {
        if (g_pending[i].id != id) continue;
        g_pending[i] = g_pending[--g_pending_n];
        pending_save();
        return;
    }
}

static void reply(int fd, const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    size_t n = strlen(buf);
    if (write(fd, buf, n) != (ssize_t)n) { /* peer gone */ }
}

static void handle(int fd, char *line)
{
    line[strcspn(line, "\r\n")] = 0;

    if (!strncmp(line, "SU ", 3)) {
        int uid = 0;
        char pkg[128] = {0}, cmd[512] = {0};
        if (sscanf(line + 3, "%d %127s %511[^\n]", &uid, pkg, cmd) < 1) {
            reply(fd, "DENY bad-request\n");
            return;
        }
        su_mode m = SU_DENY;
        int r = policy_check(uid, pkg, &m);
        if (r != SU_DENY) {
            if (m == SU_ONCE) policy_consume_once(uid);
            char res[64];
            snprintf(res, sizeof res, "allow:%d", (int)m);
            audit_write("rinuxd", uid, pkg, cmd, res);
            reply(fd, "ALLOW %d\n", (int)m);
            return;
        }
        int id = pending_push(uid, pkg, cmd);
        audit_write("rinuxd", uid, pkg, cmd, "prompt");
        reply(fd, "PROMPT %d %d\n", id, PROMPT_TIMEOUT);
        return;
    }

    if (!strncmp(line, "POLICY CHECK ", 13)) {
        int uid = 0;
        char pkg[128] = {0};
        sscanf(line + 13, "%d %127s", &uid, pkg);
        su_mode m = SU_DENY;
        int r = policy_check(uid, pkg, &m);
        reply(fd, "%s %d\n", r == SU_DENY ? "DENY" : "ALLOW", (int)m);
        return;
    }

    if (!strncmp(line, "ANSWER ", 7)) {
        int id = 0;
        char verdict[16] = {0};
        sscanf(line + 7, "%d %15s", &id, verdict);
        pending_req *r = pending_find(id);
        if (!r) { reply(fd, "ERR no-such-request\n"); return; }

        if (!strcmp(verdict, "allow") || !strcmp(verdict, "forever")) {
            policy_grant(r->uid, r->pkg, SU_FOREVER, 0);
            audit_write("rinuxd", r->uid, r->pkg, r->cmd, "granted");
            reply(fd, "OK granted\n");
        } else if (!strcmp(verdict, "once")) {
            policy_grant(r->uid, r->pkg, SU_ONCE, 0);
            audit_write("rinuxd", r->uid, r->pkg, r->cmd, "granted-once");
            reply(fd, "OK granted-once\n");
        } else {
            policy_grant(r->uid, r->pkg, SU_DENY, 0);
            audit_write("rinuxd", r->uid, r->pkg, r->cmd, "denied");
            reply(fd, "OK denied\n");
        }
        pending_drop(id);
        return;
    }

    if (!strncmp(line, "PENDING", 7)) {
        reply(fd, "%d pending request(s)\n", g_pending_n);
        for (int i = 0; i < g_pending_n; i++)
            reply(fd, "  #%d uid=%d pkg=%s cmd=%s\n", g_pending[i].id, g_pending[i].uid,
                  g_pending[i].pkg, g_pending[i].cmd);
        return;
    }

    if (!strncmp(line, "STATUS", 6)) {
        reply(fd, "rinuxd running, %d pending, root %s\n", g_pending_n, rinux_root());
        return;
    }

    reply(fd, "ERR unknown-command\n");
}

int daemon_run(void)
{
    char sock[512];
    rinux_path(sock, sizeof sock, "rinuxd.sock");
    unlink(sock);

    int srv = socket(AF_UNIX, SOCK_STREAM, 0);
    if (srv < 0) { perror("socket"); return 1; }

    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof sa.sun_path, "%s", sock);

    if (bind(srv, (struct sockaddr *)&sa, sizeof sa) != 0) { perror("bind"); return 1; }
    chmod(sock, 0660);
    if (listen(srv, 16) != 0) { perror("listen"); return 1; }

    signal(SIGPIPE, SIG_IGN);
    policy_load();

    fprintf(stderr, "rinuxd: listening on %s\n", sock);

    for (;;) {
        int fd = accept(srv, NULL, NULL);
        if (fd < 0) {
            if (errno == EINTR) continue;
            perror("accept");
            break;
        }
        char line[1024];
        ssize_t n = read(fd, line, sizeof line - 1);
        if (n > 0) {
            line[n] = 0;
            handle(fd, line);
        }
        close(fd);
    }
    close(srv);
    return 0;
}
