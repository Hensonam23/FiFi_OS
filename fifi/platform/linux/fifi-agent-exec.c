#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* Runs as the desktop user. Limit captured output, never the application's
 * files or GPU/shared-memory allocations. Each command gets its own session. */
#define OUTPUT_LIMIT 3000
static volatile sig_atomic_t interrupted;
static void on_signal(int sig) { interrupted = sig; }
static long long now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void print_text(const unsigned char *s, size_t n) {
    /* Tool output cannot inject terminal controls or malformed UTF-8 into the
     * display/model request. Preserve valid Unicode, tabs and newlines. */
    for (size_t i = 0; i < n;) {
        unsigned char c = s[i];
        if (c == '\n' || c == '\t' || (c >= 32 && c < 127)) {
            putchar(c); i++; continue;
        }
        size_t width = c >= 0xc2 && c <= 0xdf ? 2 :
                       c >= 0xe0 && c <= 0xef ? 3 :
                       c >= 0xf0 && c <= 0xf4 ? 4 : 0;
        bool valid = width && i + width <= n;
        for (size_t j = 1; valid && j < width; j++)
            valid = (s[i+j] & 0xc0) == 0x80;
        if (valid && width >= 3)
            valid = !((c == 0xe0 && s[i+1] < 0xa0) ||
                      (c == 0xed && s[i+1] >= 0xa0) ||
                      (c == 0xf0 && s[i+1] < 0x90) ||
                      (c == 0xf4 && s[i+1] >= 0x90));
        if (valid) { fwrite(s+i, 1, width, stdout); i += width; }
        else { printf("\\x%02x", c); i++; }
    }
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: fifi-agent-exec TIMEOUT_SECONDS COMMAND\n");
        return 2;
    }
    char *end;
    errno = 0;
    long seconds = strtol(argv[1], &end, 10);
    if (errno || !*argv[1] || *end || seconds < 1 || seconds > 300) return 2;
    /* GUI launchers may ignore SIGCHLD. Own and reap this command ourselves. */
    struct sigaction defaults = {.sa_handler = SIG_DFL};
    sigemptyset(&defaults.sa_mask);
    sigaction(SIGCHLD, &defaults, NULL);
    int fds[2];
    if (pipe2(fds, O_CLOEXEC) < 0) { perror("agent pipe"); return 1; }
    pid_t child = fork();
    if (child < 0) { perror("agent fork"); return 1; }
    if (!child) {
        close(fds[0]);
        sigaction(SIGINT, &defaults, NULL);
        sigaction(SIGTERM, &defaults, NULL);
        sigaction(SIGPIPE, &defaults, NULL);
        if (setsid() < 0) _exit(126);
        int nullfd = open("/dev/null", O_RDONLY);
        if (nullfd < 0 || dup2(nullfd, STDIN_FILENO) < 0 ||
            dup2(fds[1], STDOUT_FILENO) < 0 ||
            dup2(fds[1], STDERR_FILENO) < 0) _exit(126);
        if (nullfd > STDERR_FILENO) close(nullfd);
        if (fds[1] > STDERR_FILENO) close(fds[1]);
        execl("/bin/sh", "sh", "-c", argv[2], (char *)NULL);
        perror("agent shell");
        _exit(127);
    }
    close(fds[1]);
    if (fcntl(fds[0], F_SETFL, O_NONBLOCK) < 0) {
        kill(child, SIGKILL); waitpid(child, NULL, 0); return 1;
    }
    struct sigaction action = {.sa_handler = on_signal};
    sigemptyset(&action.sa_mask);
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);
    unsigned char output[OUTPUT_LIMIT];
    size_t kept = 0, total = 0;
    bool eof = false, reaped = false, stopping = false, timed_out = false;
    int status = 0;
    long long deadline = now_ms() + seconds * 1000;
    long long stop_deadline = 0;
    /* Complete group cancellation even if the shell exits and a surviving
     * descendant has already closed its copy of the output pipe. */
    while (!eof || !reaped || stopping) {
        unsigned char buffer[4096];
        for (;;) {
            ssize_t got = read(fds[0], buffer, sizeof buffer);
            if (got > 0) {
                size_t copy = (size_t)got;
                if (copy > OUTPUT_LIMIT - kept) copy = OUTPUT_LIMIT - kept;
                memcpy(output + kept, buffer, copy);
                kept += copy;
                if (total <= (size_t)-1 - (size_t)got) total += (size_t)got;
            } else {
                if (!got) eof = true;
                if (got < 0 && errno == EINTR) continue;
                break;
            }
            /* An endless writer must not starve timeout/cancel checks. */
            if (now_ms() >= deadline || interrupted) break;
        }
        if (!reaped && waitpid(child, &status, WNOHANG) == child) reaped = true;
        long long now = now_ms();
        if (!stopping && (interrupted || now >= deadline) && (!eof || !reaped)) {
            timed_out = !interrupted;
            kill(-child, SIGTERM);
            stopping = true;
            stop_deadline = now + 500;
        }
        if (stopping && now >= stop_deadline) {
            kill(-child, SIGKILL);
            if (!reaped) {
                while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}
                reaped = true;
            }
            break;
        }
        if (!eof || !reaped) {
            struct pollfd pfd = {.fd = fds[0], .events = POLLIN};
            poll(&pfd, 1, 20);
        }
    }
    close(fds[0]);
    int result = interrupted ? 128 + interrupted : timed_out ? 124 :
                 WIFEXITED(status) ? WEXITSTATUS(status) :
                 WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 1;
    printf("OUTPUT: [exit_status=%d]\n", result);
    print_text(output, kept);
    if (total > kept)
        printf("\n[Output truncated: %zu bytes; inspect a narrower range.]", total);
    if (timed_out) printf("\n[Command timed out after %ld seconds.]", seconds);
    if (interrupted) printf("\n[Command cancelled.]");
    putchar('\n');
    /* Execution status belongs to the observation, not transport failure. */
    return 0;
}
