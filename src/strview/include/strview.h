#ifndef PERSPECTA_STRVIEW_H
#define PERSPECTA_STRVIEW_H

#include "types.h"
#include <stdbool.h>

/*
 * String is a non-owning view into caller-managed memory (source buffers,
 * file paths, string literals). It is NOT necessarily NUL-terminated.
 */
typedef struct {
    const char *data;
    usize length;
} String;

#define STRING_LITERAL(s) ((String){ (s), sizeof(s) - 1 })
#define STRING_EMPTY ((String){ NULL, 0 })

String string_from_cstr(const char *cstr);
String string_from_range(const char *start, usize length);
String string_slice(String s, usize start, usize end);
bool string_equals(String a, String b);
bool string_equals_cstr(String a, const char *cstr);
bool string_starts_with_cstr(String s, const char *prefix);
bool string_ends_with_cstr(String s, const char *suffix);
bool string_contains_char(String s, char c);
usize string_copy_into(String src, char *dst, usize dst_size);

#endif
