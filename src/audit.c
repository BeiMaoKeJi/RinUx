#include "rinux.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/file.h>
#include <time.h>
#include <unistd.h>

/* Process audit: every authorization decision and module action lands here as
 * one line, append-only, flock-protected so concurrent writers do not interleave. */

static void audit_path(char *out, size_t cap)
{
    rinux_path(out, cap, "logs/audit.log");
}

int audit_write(const char *actor, int uid, const char *pkg, const char *cmd, const char *result)
{
    char path[512];
    audit_path(path, sizeof path);

    FILE *f = fopen(path, "a");
    if (!f) return -1;
    flock(fileno(f), LOCK_EX);

    char ts[32];
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", &tm);

    fprintf(f, "%s|%s|%d|%s|%s|%s\n", ts, actor ? actor : "-", uid,
            pkg ? pkg : "-", cmd ? cmd : "-", result ? result : "-");

    flock(fileno(f), LOCK_UN);
    fclose(f);
    return 0;
}

void audit_tail(int lines)
{
    char path[512];
    audit_path(path, sizeof path);
    FILE *f = fopen(path, "r");
    if (!f) { printf("no audit log\n"); return; }

    /* keep the last N lines in a ring */
    char *ring[512];
    int cap = lines > 512 ? 512 : (lines > 0 ? lines : 20);
    for (int i = 0; i < cap; i++) ring[i] = NULL;

    char buf[1024];
    int i = 0;
    while (fgets(buf, sizeof buf, f)) {
        free(ring[i % cap]);
        ring[i % cap] = strdup(buf);
        i++;
    }
    fclose(f);

    int start = i > cap ? i % cap : 0;
    int shown = i < cap ? i : cap;
    for (int k = 0; k < shown; k++) {
        char *line = ring[(start + k) % cap];
        if (line) fputs(line, stdout);
    }
    for (int k = 0; k < cap; k++) free(ring[k]);
}
