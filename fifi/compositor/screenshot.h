#ifndef FIFI_SCREENSHOT_H
#define FIFI_SCREENSHOT_H

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdbool.h>
#include <unistd.h>

/* Names survive reboots. Reserve one atomically so neither a second writer
 * nor a pre-existing file or symlink can redirect the capture. */
static inline bool screenshot_store(const char *dir, unsigned *index, const void *data,
                                    size_t size, char *name, size_t capacity) {
    int base = open(dir, O_DIRECTORY | O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (base < 0) return false;
    int fd = -1;
    for (unsigned attempt = 0; attempt < 100000; ++attempt) {
        int written = snprintf(name, capacity, "shot%03u.png", ++*index);
        if (written < 0 || (size_t)written >= capacity) { errno = EINVAL; break; }
        fd = openat(base, name, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd >= 0 || errno != EEXIST) break;
    }
    if (fd < 0) { close(base); return false; }
    /* The compositor runs as root. Keep the directory root-controlled
     * and give only the normal desktop account access to the new file. */
    if (geteuid() == 0 && fchown(fd, 1000, 1000) < 0) {
        close(fd);
        unlinkat(base, name, 0);
        close(base);
        return false;
    }
    const unsigned char *bytes = data;
    while (size) {
        ssize_t n = write(fd, bytes, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        bytes += n;
        size -= (size_t)n;
    }
    bool ok = close(fd) == 0 && !size;
    if (!ok) unlinkat(base, name, 0);
    close(base);
    return ok;
}

#endif
