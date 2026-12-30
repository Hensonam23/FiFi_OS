#ifndef FIFI_AI_CALCULATION_H
#define FIFI_AI_CALCULATION_H

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Small, bounded arithmetic grammar. No shell, identifiers or function calls.
 * Both the desktop chat and the terminal calculator use this implementation. */
typedef struct {
    const char *p;
    const char *error;
} fifi_expression;

static inline char calc_peek(fifi_expression *e) {
    e->p += strspn(e->p, " \t");
    return *e->p;
}

static inline long double calc_sum(fifi_expression *e, unsigned depth);

static inline long double calc_value(fifi_expression *e, unsigned depth) {
    char sign = calc_peek(e);
    if (sign == '-' || sign == '+') e->p++;
    long double v = 0;
    if (calc_peek(e) == '(') {
        if (depth >= 24) { e->error = "Too many nested parentheses."; return 0; }
        e->p++;
        v = calc_sum(e, depth + 1);
        if (e->error) return 0;
        if (calc_peek(e) != ')') { e->error = "Missing closing parenthesis."; return 0; }
        e->p++;
    } else {
        const char *start = e->p;
        e->p += strspn(e->p, "0123456789");
        if (*e->p == '.') {
            e->p++;
            e->p += strspn(e->p, "0123456789");
        }
        char *end;
        errno = 0;
        v = strtold(start, &end);
        if (end == start || end != e->p) e->error = "Expected a decimal number.";
        else if (errno || !isfinite(v)) e->error = "Number out of range.";
    }
    return sign == '-' ? -v : v;
}

static inline long double calc_product(fifi_expression *e, unsigned depth) {
    long double v = calc_value(e, depth);
    while (!e->error) {
        char op = calc_peek(e);
        if (op != '*' && op != '/') break;
        e->p++;
        long double rhs = calc_value(e, depth);
        if (e->error) break;
        if (op == '/' && rhs == 0) { e->error = "Cannot divide by zero."; break; }
        v = op == '*' ? v * rhs : v / rhs;
        if (!isfinite(v)) e->error = "Result out of range.";
    }
    return v;
}

static inline long double calc_sum(fifi_expression *e, unsigned depth) {
    long double v = calc_product(e, depth);
    while (!e->error) {
        char op = calc_peek(e);
        if (op != '+' && op != '-') break;
        e->p++;
        long double rhs = calc_product(e, depth);
        v = op == '+' ? v + rhs : v - rhs;
        if (!isfinite(v)) e->error = "Result out of range.";
    }
    return v;
}

/* Optional -p D rounds the final result to D decimal places. */
static inline void fifi_calculate(const char *text, char *out, size_t cap) {
    fifi_expression e = {text, NULL};
    int places = -1;
    if (strlen(text) > 512) e.error = "Use at most 512 characters.";
    else if (calc_peek(&e) == '-' && !strncmp(e.p, "-p ", 3)) {
        e.p += 3;
        char c = calc_peek(&e);
        if (c < '0' || c > '9' || e.p[1] != ' ') e.error = "Use /calc -p 1 10793 / 360";
        else { places = c - '0'; e.p += 2; }
    }
    long double value = e.error ? 0 : calc_sum(&e, 0);
    if (!e.error && calc_peek(&e)) e.error = "Use decimal numbers, + - * / and parentheses.";
    if (e.error) snprintf(out, cap, "%s", e.error);
    else {
        int n = places < 0 ? snprintf(out, cap, "%.15Lg", value)
                           : snprintf(out, cap, "%.*Lf", places, value);
        if (n < 0 || (size_t)n >= cap) snprintf(out, cap, "Result too long. Omit -p.");
    }
}
#endif
