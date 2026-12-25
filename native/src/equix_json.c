#include "equix.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void equix_sb_init(EquixStrBuf *sb) {
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
}

void equix_sb_free(EquixStrBuf *sb) {
    free(sb->data);
    sb->data = NULL;
    sb->len = 0;
    sb->cap = 0;
}

static bool sb_reserve(EquixStrBuf *sb, size_t extra) {
    size_t need = sb->len + extra + 1;
    if (need <= sb->cap) return true;
    size_t newCap = sb->cap ? sb->cap : 256;
    while (newCap < need) newCap *= 2;
    char *p = (char *)realloc(sb->data, newCap);
    if (!p) return false;
    sb->data = p;
    sb->cap = newCap;
    return true;
}

bool equix_sb_append_n(EquixStrBuf *sb, const char *s, size_t n) {
    if (!sb_reserve(sb, n)) return false;
    if (n > 0) memcpy(sb->data + sb->len, s, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
    return true;
}

bool equix_sb_append(EquixStrBuf *sb, const char *s) {
    if (!s) return true;
    return equix_sb_append_n(sb, s, strlen(s));
}

bool equix_sb_append_char(EquixStrBuf *sb, char c) {
    return equix_sb_append_n(sb, &c, 1);
}

bool equix_sb_append_printf(EquixStrBuf *sb, const char *fmt, ...) {
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0 || !sb_reserve(sb, (size_t)n)) {
        va_end(ap2);
        return false;
    }
    vsnprintf(sb->data + sb->len, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    sb->len += (size_t)n;
    return true;
}

bool equix_sb_append_json_str(EquixStrBuf *sb, const char *s) {
    if (!equix_sb_append_char(sb, '"')) return false;
    if (s) {
        for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
            switch (*p) {
                case '"':  if (!equix_sb_append(sb, "\\\"")) return false; break;
                case '\\': if (!equix_sb_append(sb, "\\\\")) return false; break;
                case '\b': if (!equix_sb_append(sb, "\\b")) return false; break;
                case '\f': if (!equix_sb_append(sb, "\\f")) return false; break;
                case '\n': if (!equix_sb_append(sb, "\\n")) return false; break;
                case '\r': if (!equix_sb_append(sb, "\\r")) return false; break;
                case '\t': if (!equix_sb_append(sb, "\\t")) return false; break;
                default:
                    if (*p < 0x20) {
                        if (!equix_sb_append_printf(sb, "\\u%04x", *p)) return false;
                    } else {
                        if (!equix_sb_append_char(sb, (char)*p)) return false;
                    }
                    break;
            }
        }
    }
    return equix_sb_append_char(sb, '"');
}

/* --- Minimal JSON parser helpers --- */

static const char *skip_ws(const char *p) {
    while (p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    return p;
}

static int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static void append_utf8_cp(EquixStrBuf *sb, uint32_t cp) {
    char tmp[4];
    if (cp <= 0x7F) {
        tmp[0] = (char)cp;
        equix_sb_append_n(sb, tmp, 1);
    } else if (cp <= 0x7FF) {
        tmp[0] = (char)(0xC0 | (cp >> 6));
        tmp[1] = (char)(0x80 | (cp & 0x3F));
        equix_sb_append_n(sb, tmp, 2);
    } else if (cp <= 0xFFFF) {
        tmp[0] = (char)(0xE0 | (cp >> 12));
        tmp[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[2] = (char)(0x80 | (cp & 0x3F));
        equix_sb_append_n(sb, tmp, 3);
    } else {
        tmp[0] = (char)(0xF0 | (cp >> 18));
        tmp[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        tmp[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        tmp[3] = (char)(0x80 | (cp & 0x3F));
        equix_sb_append_n(sb, tmp, 4);
    }
}

static const char *parse_json_string(const char *p, char **out) {
    if (!p || *p != '"') return NULL;
    p++;
    EquixStrBuf sb;
    equix_sb_init(&sb);
    while (*p && *p != '"') {
        if (*p == '\\') {
            p++;
            switch (*p) {
                case '"':  equix_sb_append_char(&sb, '"'); break;
                case '\\': equix_sb_append_char(&sb, '\\'); break;
                case '/':  equix_sb_append_char(&sb, '/'); break;
                case 'b':  equix_sb_append_char(&sb, '\b'); break;
                case 'f':  equix_sb_append_char(&sb, '\f'); break;
                case 'n':  equix_sb_append_char(&sb, '\n'); break;
                case 'r':  equix_sb_append_char(&sb, '\r'); break;
                case 't':  equix_sb_append_char(&sb, '\t'); break;
                case 'u': {
                    int h0 = hex_digit(p[1]), h1 = hex_digit(p[2]);
                    int h2 = hex_digit(p[3]), h3 = hex_digit(p[4]);
                    if (h0 >= 0 && h1 >= 0 && h2 >= 0 && h3 >= 0) {
                        uint32_t cp = (uint32_t)((h0 << 12) | (h1 << 8) | (h2 << 4) | h3);
                        p += 4;
                        /* Handle UTF-16 surrogate pair */
                        if (cp >= 0xD800 && cp <= 0xDBFF && p[1] == '\\' && p[2] == 'u') {
                            int l0 = hex_digit(p[3]), l1 = hex_digit(p[4]);
                            int l2 = hex_digit(p[5]), l3 = hex_digit(p[6]);
                            if (l0 >= 0 && l1 >= 0 && l2 >= 0 && l3 >= 0) {
                                uint32_t low = (uint32_t)((l0 << 12) | (l1 << 8) | (l2 << 4) | l3);
                                if (low >= 0xDC00 && low <= 0xDFFF) {
                                    cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                                    p += 6;
                                }
                            }
                        }
                        append_utf8_cp(&sb, cp);
                    }
                    break;
                }
                default:
                    equix_sb_append_char(&sb, *p);
                    break;
            }
        } else {
            equix_sb_append_char(&sb, *p);
        }
        p++;
    }
    if (*p != '"') {
        equix_sb_free(&sb);
        return NULL;
    }
    if (out) {
        *out = sb.data ? sb.data : equix_strdup("");
    } else {
        equix_sb_free(&sb);
    }
    return p + 1;
}

static const char *skip_json_value(const char *p) {
    p = skip_ws(p);
    if (!p || !*p) return NULL;
    if (*p == '"') return parse_json_string(p, NULL);
    if (*p == '{' || *p == '[') {
        char open = *p, close = (open == '{') ? '}' : ']';
        int depth = 1;
        p++;
        while (*p && depth > 0) {
            if (*p == '"') {
                p = parse_json_string(p, NULL);
                if (!p) return NULL;
                continue;
            }
            if (*p == open) depth++;
            else if (*p == close) depth--;
            p++;
        }
        return depth == 0 ? p : NULL;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') {
        p++;
    }
    return p;
}

static const char *find_top_level_value(const char *json, const char *key) {
    const char *p = skip_ws(json);
    if (!p || *p != '{') return NULL;
    p++;
    while (*p) {
        p = skip_ws(p);
        if (*p == '}') return NULL;
        if (*p == ',') { p++; continue; }
        char *k = NULL;
        p = parse_json_string(p, &k);
        if (!p || !k) { free(k); return NULL; }
        p = skip_ws(p);
        if (*p != ':') { free(k); return NULL; }
        p = skip_ws(p + 1);
        if (strcmp(k, key) == 0) {
            free(k);
            return p;
        }
        free(k);
        p = skip_json_value(p);
        if (!p) return NULL;
    }
    return NULL;
}

char *equix_json_get_string(const char *json, const char *key) {
    const char *v = find_top_level_value(json, key);
    if (!v || *v != '"') return NULL;
    char *out = NULL;
    parse_json_string(v, &out);
    return out;
}

char *equix_json_get_raw(const char *json, const char *key) {
    const char *v = find_top_level_value(json, key);
    if (!v) return NULL;
    const char *end = skip_json_value(v);
    if (!end || end <= v) return NULL;
    return equix_strndup(v, (size_t)(end - v));
}

bool equix_json_get_bool(const char *json, const char *key, bool fallback) {
    const char *v = find_top_level_value(json, key);
    if (!v) return fallback;
    if (strncmp(v, "true", 4) == 0) return true;
    if (strncmp(v, "false", 5) == 0) return false;
    return fallback;
}

double equix_json_get_number(const char *json, const char *key, double fallback) {
    const char *v = find_top_level_value(json, key);
    if (!v) return fallback;
    char *end = NULL;
    double d = strtod(v, &end);
    return (end && end > v) ? d : fallback;
}
