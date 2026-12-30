#ifndef FIFI_AI_CONTEXT_H
#define FIFI_AI_CONTEXT_H
#include <string.h>

/* Keep the beginning and end of long messages in the model's context.
 * The full message stays available to the user. Leave UTF-8 intact. */
static inline const char *fifi_context_excerpt(const char *text, char *out, size_t cap) {
    static const char mark[] = "\n[excerpt]\n";
    size_t n = strlen(text);
    if (n < cap) return text;
    if (cap <= sizeof mark) return "";
    size_t room = cap - sizeof mark;
    size_t left = room/2, right = n - (room-left);
    while (left && ((unsigned char)text[left] & 0xc0) == 0x80) --left;
    while (right < n && ((unsigned char)text[right] & 0xc0) == 0x80) ++right;
    memcpy(out, text, left);
    memcpy(out+left, mark, sizeof mark-1);
    memcpy(out+left+sizeof mark-1, text+right, n-right+1);
    return out;
}
#endif
