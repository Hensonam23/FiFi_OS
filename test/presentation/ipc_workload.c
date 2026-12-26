/* Repeatable native-app benchmark. Usage: ipc-workload compositor-pid [active]
 * One 1920x1080 frame, then idle or 32x32 updates at 60 Hz. No user files. */
#define _GNU_SOURCE
#include "../../fifi/shared/app_ipc.h"
#include <assert.h>
#include <stdio.h>
#include <time.h>

static long long ticks(int pid) {
    char path[64], line[4096];
    snprintf(path, sizeof path, "/proc/%d/stat", pid);
    FILE *f = fopen(path, "r"); assert(f);
    assert(fgets(line, sizeof line, f)); fclose(f);
    char *p = strrchr(line, ')'); assert(p); p += 2;
    long long total = 0;
    for (int field = 3; field <= 15; field++) {
        char *end = strchr(p, ' '); assert(end); *end = 0;
        if (field == 14 || field == 15) total += atoll(p);
        p = end + 1;
    }
    return total;
}
static double seconds(struct timespec a, struct timespec b) {
    return b.tv_sec - a.tv_sec + (b.tv_nsec - a.tv_nsec) / 1e9;
}
int main(int argc, char **argv) {
    assert(argc >= 2);
    int pid = atoi(argv[1]), active = argc > 2 && !strcmp(argv[2], "active");
    int fd = fifi_app_ipc_connect(1920, 1080, "FiFi native performance test");
    assert(fd >= 0);
    uint32_t *pixels = malloc(1920u * 1080u * 4u); assert(pixels);
    for (int i = 0; i < 1920 * 1080; i++) pixels[i] = 0x00204060;
    assert(fifi_app_ipc_send_frame(fd, 1920, 1080, pixels));
    struct timespec begin, now, sample = {0};
    clock_gettime(CLOCK_MONOTONIC, &begin);
    struct timespec deadline = begin;
    long long first = 0; int frame = 0;
    for (;;) {
        clock_gettime(CLOCK_MONOTONIC, &now);
        double elapsed = seconds(begin, now);
        if (!sample.tv_sec && elapsed >= 3) { sample = now; first = ticks(pid); }
        if (sample.tv_sec && seconds(sample, now) >= 10) break;
        if (active) {
            for (int y = 60; y < 92; y++)
                for (int x = 20; x < 52; x++)
                    pixels[y * 1920 + x] = 0x00304000 | (frame % 256);
            assert(fifi_app_ipc_send_region(fd, 1920, 1080, pixels, 20, 60, 32, 32));
        }
        char events[4096];
        while (recv(fd, events, sizeof events, MSG_DONTWAIT) > 0) {}
        deadline.tv_nsec += 16666667;
        if (deadline.tv_nsec >= 1000000000) { deadline.tv_sec++; deadline.tv_nsec -= 1000000000; }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, NULL);
        frame++;
    }
    long long used = ticks(pid) - first;
    double duration = seconds(sample, now);
    printf("[ipc-workload] %s ticks=%lld seconds=%.3f core_percent=%.2f\n",
           active ? "active" : "idle", used, duration,
           100.0 * used / sysconf(_SC_CLK_TCK) / duration);
    close(fd); free(pixels);
}
