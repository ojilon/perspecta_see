#ifndef PERSPECTA_TOKEN_H
#define PERSPECTA_TOKEN_H

#include "error.h"
#include "strview.h"
#include "types.h"
#include "vec.h"
#include <stdbool.h>

typedef enum {
    TOK_IDENT,
    TOK_KEYWORD,
    TOK_INTEGER,
    TOK_FLOAT,
    TOK_STRING,
    TOK_CHAR,
    TOK_PUNCT,
    TOK_COMMENT,
    TOK_PREPROCESSOR,
    TOK_NEWLINE,
    TOK_EOF,
    TOK_ERROR
} TokenKind;

typedef struct {
    TokenKind kind;
    String text; /* borrowed from the source buffer; not NUL-terminated */
    int line;
    int column;
} Token;

const char *token_kind_name(TokenKind kind);
bool token_is_keyword(String text);
bool token_is_punct(const Token *t, const char *punct);
bool token_is_word(const Token *t, const char *word);

/* Tokenizes `bytes` (size bytes, optionally NUL-terminated) into `out_tokens`
 * (a Vec of Token). Token text borrows from `bytes`, which must outlive the Vec. */
Error tokenize(const u8 *bytes, usize size, Vec *out_tokens);

#endif
