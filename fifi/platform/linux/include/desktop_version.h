#ifndef FIFI_DESKTOP_VERSION_H
#define FIFI_DESKTOP_VERSION_H

#include <stdio.h>
#include <string.h>

/* Read the same boot image as 'fifi version'. A pending update has its own
 * manifest on persistent storage and must never relabel the running image. */
static inline int desktop_version_read(const char *file, char *out, size_t capacity) {
    FILE *fp = fopen(file, "r");
    if (!fp) return 0;
    char line[256], version[48], delimiter;
    int ok = fgets(line, sizeof line, fp) &&
        sscanf(line, "FiFi OS linux-desktop V%47[0-9.]%c", version, &delimiter) == 2 &&
        (delimiter == ' ' || delimiter == '\n');
    fclose(fp);
    if (!ok || !version[0] || version[0] == '.') return 0;
    for (size_t i = 0; version[i]; ++i)
        if (version[i] == '.' && (!version[i+1] || version[i+1] == '.')) return 0;
    int n = snprintf(out, capacity, "FiFi OS V%s", version);
    return n > 0 && (size_t)n < capacity;
}
#endif
