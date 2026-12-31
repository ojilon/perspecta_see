#include "token.h"

#include <string.h>

static const char *const KEYWORDS[] = {
    "auto", "break", "case", "char", "const", "continue", "default", "do",
    "double", "else", "enum", "extern", "float", "for", "goto", "if",
    "inline", "int", "long", "register", "restrict", "return", "short",
    "signed", "sizeof", "static", "struct", "switch", "typedef", "union",
    "unsigned", "void", "volatile", "while", "_Alignas", "_Alignof",
    "_Atomic", "_Bool", "_Complex", "_Generic", "_Imaginary", "_Noreturn",
    "_Static_assert", "_Thread_local"
};

static const char *const MULTI_PUNCT[] = {
    "...", "<<=", ">>=",
    "->", "++", "--", "==", "!=", "<=", ">=", "&&", "||",
    "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<", ">>", "##"
};

static bool is_id_start(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static bool is_id_char(char c) {
    return is_id_start(c) || (c >= '0' && c <= '9');
}

static bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

static bool is_hex_digit(char c) {
    return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

bool token_is_keyword(String text) {
    for (usize i = 0; i < sizeof(KEYWORDS) / sizeof(KEYWORDS[0]); ++i) {
        if (string_equals_cstr(text, KEYWORDS[i])) {
            return true;
        }
    }
    return false;
}

const char *token_kind_name(TokenKind kind) {
    switch (kind) {
        case TOK_IDENT:         return "ident";
        case TOK_KEYWORD:       return "keyword";
        case TOK_INTEGER:       return "integer";
        case TOK_FLOAT:         return "float";
        case TOK_STRING:        return "string";
        case TOK_CHAR:          return "char";
        case TOK_PUNCT:         return "punct";
        case TOK_COMMENT:       return "comment";
        case TOK_PREPROCESSOR:  return "preproc";
        case TOK_NEWLINE:       return "newline";
        case TOK_EOF:           return "eof";
        case TOK_ERROR:         return "error";
    }
    return "unknown";
}

bool token_is_punct(const Token *t, const char *punct) {
    return t != NULL && t->kind == TOK_PUNCT && string_equals_cstr(t->text, punct);
}

bool token_is_word(const Token *t, const char *word) {
    return t != NULL &&
           (t->kind == TOK_IDENT || t->kind == TOK_KEYWORD) &&
           string_equals_cstr(t->text, word);
}

static Error emit(Vec *out, TokenKind kind, const u8 *start, usize length, int line, int column) {
    Token token = { kind, string_from_range((const char *)start, length), line, column };
    return vec_push(out, &token, NULL);
}

Error tokenize(const u8 *bytes, usize size, Vec *out_tokens) {
    if (out_tokens == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "NULL token vector");
    }
    vec_clear(out_tokens);
    if (bytes == NULL) {
        return ERROR_OK;
    }

    usize i = 0;
    int line = 1;
    int column = 1;
    bool at_line_start = true;
    Error err = ERROR_OK;

    while (i < size) {
        char c = (char)bytes[i];
        int tok_line = line;
        int tok_col = column;

        if (c == '\n') {
            err = emit(out_tokens, TOK_NEWLINE, bytes + i, 1, line, column);
            if (!error_is_ok(&err)) return err;
            ++i;
            ++line;
            column = 1;
            at_line_start = true;
            continue;
        }
        if (c == '\r' || c == ' ' || c == '\t' || c == '\v' || c == '\f') {
            if (c == '\r' && i + 1 < size && bytes[i + 1] == '\n') {
                /* CRLF: let the '\n' branch emit the single newline token. */
                ++i;
                continue;
            }
            ++i;
            ++column;
            if (c != '\r') {
                at_line_start = false;
            }
            continue;
        }
        /* Preprocessor directive: '#' as first non-whitespace char on a line. */
        if (c == '#' && at_line_start) {
            at_line_start = false;
            usize start = i;
            while (i < size && bytes[i] != '\n') {
                if (bytes[i] == '\\' && i + 1 < size && bytes[i + 1] == '\n') {
                    i += 2;
                    ++line;
                    column = 1;
                    continue;
                }
                if (bytes[i] == '\\' && i + 2 < size && bytes[i + 1] == '\r' && bytes[i + 2] == '\n') {
                    i += 3;
                    ++line;
                    column = 1;
                    continue;
                }
                ++i;
                ++column;
            }
            usize length = i - start;
            while (length > 0 && (bytes[start + length - 1] == '\r' || bytes[start + length - 1] == ' ')) {
                --length;
            }
            err = emit(out_tokens, TOK_PREPROCESSOR, bytes + start, length, tok_line, tok_col);
            if (!error_is_ok(&err)) return err;
            continue;
        }
        at_line_start = false;

        /* Comments. */
        if (c == '/' && i + 1 < size && bytes[i + 1] == '/') {
            usize start = i;
            i += 2;
            column += 2;
            while (i < size && bytes[i] != '\n') {
                ++i;
                ++column;
            }
            err = emit(out_tokens, TOK_COMMENT, bytes + start, i - start, tok_line, tok_col);
            if (!error_is_ok(&err)) return err;
            continue;
        }
        if (c == '/' && i + 1 < size && bytes[i + 1] == '*') {
            usize start = i;
            i += 2;
            column += 2;
            bool closed = false;
            while (i + 1 < size) {
                if (bytes[i] == '*' && bytes[i + 1] == '/') {
                    i += 2;
                    column += 2;
                    closed = true;
                    break;
                }
                if (bytes[i] == '\n') {
                    ++line;
                    column = 1;
                } else {
                    ++column;
                }
                ++i;
            }
            if (!closed) {
                i = size;
            }
            err = emit(out_tokens, closed ? TOK_COMMENT : TOK_ERROR,
                       bytes + start, i - start, tok_line, tok_col);
            if (!error_is_ok(&err)) return err;
            continue;
        }

        /* String / char literals. */
        if (c == '"' || c == '\'') {
            char quote = c;
            usize start = i;
            ++i;
            ++column;
            bool closed = false;
            while (i < size) {
                char ch = (char)bytes[i];
                if (ch == '\\' && i + 1 < size) {
                    if (bytes[i + 1] == '\n') {
                        ++line;
                        column = 1;
                    } else {
                        ++column;
                    }
                    i += 2;
                    continue;
                }
                if (ch == quote) {
                    ++i;
                    ++column;
                    closed = true;
                    break;
                }
                if (ch == '\n') {
                    ++line;
                    column = 1;
                } else {
                    ++column;
                }
                ++i;
            }
            err = emit(out_tokens, closed ? (quote == '"' ? TOK_STRING : TOK_CHAR) : TOK_ERROR,
                       bytes + start, i - start, tok_line, tok_col);
            if (!error_is_ok(&err)) return err;
            continue;
        }

        /* Identifiers and keywords. */
        if (is_id_start(c)) {
            usize start = i;
            ++i;
            ++column;
            while (i < size && is_id_char((char)bytes[i])) {
                ++i;
                ++column;
            }
            String text = string_from_range((const char *)bytes + start, i - start);
            err = emit(out_tokens, token_is_keyword(text) ? TOK_KEYWORD : TOK_IDENT,
                       bytes + start, i - start, tok_line, tok_col);
            if (!error_is_ok(&err)) return err;
            continue;
        }

        /* Numbers (integer / float, hex, simple suffixes). */
        if (is_digit(c) || (c == '.' && i + 1 < size && is_digit((char)bytes[i + 1]))) {
            usize start = i;
            bool is_float = false;
            if (c == '0' && i + 1 < size && (bytes[i + 1] == 'x' || bytes[i + 1] == 'X')) {
                i += 2;
                column += 2;
                while (i < size && is_hex_digit((char)bytes[i])) { ++i; ++column; }
            } else {
                while (i < size && is_digit((char)bytes[i])) { ++i; ++column; }
                if (i < size && bytes[i] == '.' && !(i + 1 < size && bytes[i + 1] == '.')) {
                    is_float = true;
                    ++i;
                    ++column;
                    while (i < size && is_digit((char)bytes[i])) { ++i; ++column; }
                }
                if (i < size && (bytes[i] == 'e' || bytes[i] == 'E')) {
                    is_float = true;
                    ++i;
                    ++column;
                    if (i < size && (bytes[i] == '+' || bytes[i] == '-')) { ++i; ++column; }
                    while (i < size && is_digit((char)bytes[i])) { ++i; ++column; }
                }
            }
            while (i < size) {
                char s = (char)bytes[i];
                if (s == 'u' || s == 'U' || s == 'l' || s == 'L' || s == 'f' || s == 'F') {
                    if (s == 'f' || s == 'F') is_float = true;
                    ++i;
                    ++column;
                } else {
                    break;
                }
            }
            err = emit(out_tokens, is_float ? TOK_FLOAT : TOK_INTEGER,
                       bytes + start, i - start, tok_line, tok_col);
            if (!error_is_ok(&err)) return err;
            continue;
        }

        /* Multi-character punctuation first, then single characters. */
        bool matched = false;
        for (usize p = 0; p < sizeof(MULTI_PUNCT) / sizeof(MULTI_PUNCT[0]); ++p) {
            usize plen = strlen(MULTI_PUNCT[p]);
            if (i + plen <= size && memcmp(bytes + i, MULTI_PUNCT[p], plen) == 0) {
                err = emit(out_tokens, TOK_PUNCT, bytes + i, plen, tok_line, tok_col);
                if (!error_is_ok(&err)) return err;
                i += plen;
                column += (int)plen;
                matched = true;
                break;
            }
        }
        if (!matched) {
            err = emit(out_tokens, TOK_PUNCT, bytes + i, 1, tok_line, tok_col);
            if (!error_is_ok(&err)) return err;
            ++i;
            ++column;
        }
    }

    return emit(out_tokens, TOK_EOF, bytes + size, 0, line, column);
}
