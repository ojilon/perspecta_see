#include "strview.h"

#include <string.h>

String string_from_cstr(const char *cstr) {
    if (cstr == NULL) {
        return STRING_EMPTY;
    }
    return (String){ cstr, strlen(cstr) };
}

String string_from_range(const char *start, usize length) {
    return (String){ start, length };
}

String string_slice(String s, usize start, usize end) {
    if (s.data == NULL || start > s.length) {
        return STRING_EMPTY;
    }
    if (end > s.length) {
        end = s.length;
    }
    if (end < start) {
        end = start;
    }
    return (String){ s.data + start, end - start };
}

bool string_equals(String a, String b) {
    if (a.length != b.length) {
        return false;
    }
    if (a.length == 0) {
        return true;
    }
    if (a.data == NULL || b.data == NULL) {
        return false;
    }
    return memcmp(a.data, b.data, a.length) == 0;
}

bool string_equals_cstr(String a, const char *cstr) {
    return string_equals(a, string_from_cstr(cstr));
}

bool string_starts_with_cstr(String s, const char *prefix) {
    String p = string_from_cstr(prefix);
    return s.length >= p.length && string_equals(string_slice(s, 0, p.length), p);
}

bool string_ends_with_cstr(String s, const char *suffix) {
    String suf = string_from_cstr(suffix);
    if (s.length < suf.length) {
        return false;
    }
    return string_equals(string_slice(s, s.length - suf.length, s.length), suf);
}

bool string_contains_char(String s, char c) {
    for (usize i = 0; i < s.length; ++i) {
        if (s.data[i] == c) {
            return true;
        }
    }
    return false;
}

/* Copies at most dst_size - 1 bytes and NUL-terminates. Returns bytes written (excluding NUL). */
usize string_copy_into(String src, char *dst, usize dst_size) {
    if (dst == NULL || dst_size == 0) {
        return 0;
    }
    usize count = src.length;
    if (count > dst_size - 1) {
        count = dst_size - 1;
    }
    if (count > 0 && src.data != NULL) {
        memcpy(dst, src.data, count);
    }
    dst[count] = '\0';
    return count;
}
