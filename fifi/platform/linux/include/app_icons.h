#ifndef FIFI_APP_ICONS_H
#define FIFI_APP_ICONS_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
const uint32_t *fifi_app_icon(const char *app_id, const char *title,
                              uint32_t *width, uint32_t *height);
bool fifi_app_launch_path(const char *app_id, const char *title,
                          char *path, size_t size);
#endif
