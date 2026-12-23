#include "rinux.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* su client: ask rinuxd, wait out the prompt if the app is unknown, then exec. */

static int connect_daemon(void)
{
    char path[512];
    rinux_path(path, sizeof path, "rinuxd.sock");

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof sa.sun_path, "%s", path);

    if (connect(fd, (struct sockaddr *)&sa, sizeof sa) != 0) { close(fd); return -1; }
    return fd;
}

static int ask(const char *req, char *out, size_t cap)
{
    int fd = connect_daemon();
    if (fd < 0) return -1;

    if (write(fd, req, strlen(req)) < 0 || write(fd, "\n", 1) < 0) { close(fd); return -1; }
    shutdown(fd, SHUT_WR);

    ssize_t n = read(fd, out, cap - 1);
    close(fd);
    if (n <= 0) return -1;
    out[n] = 0;
    return 0;
}

static void run_cmd(char **argv)
{
    pid_t pid = fork();
    if (pid == 0) {
        setuid(0);
        setgid(0);
        execvp(argv[0], argv);
        fprintf(stderr, "su: %s: %s\n", argv[0], strerror(errno));
        _exit(127);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    exit(WIFEXITED(st) ? WEXITSTATUS(st) : 1);
}

int su_client(int argc, char **argv)
{
    if (argc < 1) { fprintf(stderr, "usage: rinux su <command...>\n"); return 1; }

    int uid = (int)getuid();
    char pkg[128] = "unknown";
    /* the calling package is the app that owns the uid; rinuxd resolves the
     * rest, the client sends uid and a self-reported package name */
    const char *env_pkg = getenv("RINUX_PKG");
    if (env_pkg && *env_pkg) snprintf(pkg, sizeof pkg, "%s", env_pkg);

    char cmd[512] = {0};
    for (int i = 0; i < argc; i++) {
        if (i) strncat(cmd, " ", sizeof cmd - strlen(cmd) - 1);
        strncat(cmd, argv[i], sizeof cmd - strlen(cmd) - 1);
    }

    /* 纯内核级路径：判定权在 rinux.kpm，用户态只负责发起与执行。
     * 内核在线时绝不降级到 rinuxd —— 否则就有两个权威源。 */
    {
        int verdict = kctl_query((unsigned)uid);
        if (verdict == 1) {
            run_cmd(argv);
            return 0;
        }
        if (verdict == 0) {
            fprintf(stderr, "su: denied by kernel (uid %d not in allowlist)\n", uid);
            return 1;
        }
        fprintf(stderr, "su: kernel core offline, falling back to rinuxd\n");
    }

    char req[768], resp[1024];
    snprintf(req, sizeof req, "SU %d %s %s", uid, pkg, cmd);

    if (ask(req, resp, sizeof resp) != 0) {
        fprintf(stderr, "su: rinuxd not running\n");
        return 1;
    }

    if (!strncmp(resp, "ALLOW", 5)) run_cmd(argv);
    if (!strncmp(resp, "DENY", 4)) {
        fprintf(stderr, "su: permission denied\n");
        return 1;
    }
    if (!strncmp(resp, "PROMPT", 6)) {
        int id = 0, timeout = 30;
        sscanf(resp + 6, "%d %d", &id, &timeout);
        fprintf(stderr, "su: waiting for authorization (#%d, %ds)\n", id, timeout);

        char check[256];
        snprintf(check, sizeof check, "POLICY CHECK %d %s", uid, pkg);
        for (int t = 0; t < timeout; t++) {
            sleep(1);
            if (ask(check, resp, sizeof resp) != 0) continue;
            if (!strncmp(resp, "ALLOW", 5)) {
                fprintf(stderr, "su: granted\n");
                run_cmd(argv);
            }
        }
        fprintf(stderr, "su: authorization timed out\n");
        return 1;
    }
    fprintf(stderr, "su: unexpected reply: %s", resp);
    return 1;
}
