#include "index.h"

#include "file.h"
#include "path.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static const Token EOF_TOKEN = { TOK_EOF, { NULL, 0 }, 0, 0 };
static const usize NO_INDEX = PERSPECTA_NO_INDEX;

const char *index_entity_kind_name(EntityKind kind) {
    switch (kind) {
        case ENT_FUNCTION: return "function";
        case ENT_PROTOTYPE: return "prototype";
        case ENT_STRUCT: return "struct";
        case ENT_ENUM: return "enum";
        case ENT_VARIABLE: return "variable";
        case ENT_MACRO: return "macro";
        case ENT_INCLUDE: return "include";
    }
    return "unknown";
}

const char *index_storage_name(StorageKind storage) {
    switch (storage) {
        case STORAGE_SCALAR: return "scalar";
        case STORAGE_PTR: return "ptr";
        case STORAGE_ARRAY: return "array";
        case STORAGE_COPY: return "copy";
    }
    return "?";
}

const char *index_step_kind_name(StepKind kind) {
    switch (kind) {
        case STEP_CALL:   return "call";
        case STEP_BRANCH: return "branch";
        case STEP_LOOP:   return "loop";
        case STEP_RETURN: return "return";
    }
    return "?";
}

String index_source_line(const Index *index, usize file_index, int line) {
    if (index == NULL || line < 1 || file_index >= index->files.count) {
        return STRING_EMPTY;
    }
    const FileEntry *fe = VEC_AT_CONST(&index->files, FileEntry, file_index);
    if (fe == NULL || fe->source == NULL) {
        return STRING_EMPTY;
    }
    usize start = 0;
    int current = 1;
    while (start < fe->source_size && current < line) {
        if (fe->source[start] == '\n') ++current;
        ++start;
    }
    if (current != line || start >= fe->source_size) {
        return STRING_EMPTY;
    }
    usize end = start;
    while (end < fe->source_size && fe->source[end] != '\n') ++end;
    if (end > start && fe->source[end - 1] == '\r') --end;
    return string_from_range((const char *)fe->source + start, end - start);
}

Error index_init(Index *self, Arena *arena) {
    if (self == NULL || arena == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid index_init arguments");
    }
    self->arena = arena;
    Error err = vec_init(&self->files, arena, sizeof(FileEntry), 8);
    if (!error_is_ok(&err)) return err;
    err = vec_init(&self->entities, arena, sizeof(Entity), 64);
    if (!error_is_ok(&err)) return err;
    err = vec_init(&self->scopes, arena, sizeof(Scope), 32);
    if (!error_is_ok(&err)) return err;
    err = vec_init(&self->calls, arena, sizeof(CallSite), 64);
    if (!error_is_ok(&err)) return err;
    return vec_init(&self->steps, arena, sizeof(FlowStep), 128);
}

void index_free(Index *self) {
    if (self == NULL) {
        return;
    }
    vec_clear(&self->files);
    vec_clear(&self->entities);
    vec_clear(&self->scopes);
    vec_clear(&self->calls);
    vec_clear(&self->steps);
}

static const Token *tok(const Vec *tokens, usize i) {
    const Token *t = VEC_AT_CONST(tokens, Token, i);
    return t != NULL ? t : &EOF_TOKEN;
}

static usize next_code(const Vec *tokens, usize i) {
    usize n = tokens->count;
    while (i < n) {
        TokenKind k = tok(tokens, i)->kind;
        if (k != TOK_NEWLINE && k != TOK_COMMENT && k != TOK_EOF) {
            return i;
        }
        ++i;
    }
    return NO_INDEX;
}

static usize prev_code(const Vec *tokens, usize i) {
    while (i > 0) {
        --i;
        TokenKind k = tok(tokens, i)->kind;
        if (k != TOK_NEWLINE && k != TOK_COMMENT && k != TOK_EOF) {
            return i;
        }
    }
    return NO_INDEX;
}

static bool is_punct_at(const Vec *tokens, usize i, const char *p) {
    return token_is_punct(tok(tokens, i), p);
}

static usize matching_close(const Vec *tokens, usize open, const char *op, const char *cl) {
    usize depth = 1;
    for (usize i = open + 1; i < tokens->count; ++i) {
        const Token *t = tok(tokens, i);
        if (t->kind == TOK_EOF) break;
        if (token_is_punct(t, op)) {
            ++depth;
        } else if (token_is_punct(t, cl)) {
            --depth;
            if (depth == 0) return i;
        }
    }
    return NO_INDEX;
}

static bool is_id_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_';
}

static bool is_type_keyword(String s) {
    static const char *const TYPES[] = {
        "void", "char", "short", "int", "long", "float", "double",
        "signed", "unsigned", "const", "volatile", "static", "extern",
        "register", "inline", "restrict", "_Bool", "_Atomic", "struct",
        "union", "enum", "typedef"
    };
    for (usize i = 0; i < sizeof(TYPES) / sizeof(TYPES[0]); ++i) {
        if (string_equals_cstr(s, TYPES[i])) return true;
    }
    return false;
}

static bool is_control_keyword(String s) {
    static const char *const CONTROL[] = {
        "if", "else", "for", "while", "do", "switch", "case", "default",
        "return", "sizeof", "_Alignof", "_Generic", "_Static_assert",
        "break", "continue", "goto", "typeof"
    };
    for (usize i = 0; i < sizeof(CONTROL) / sizeof(CONTROL[0]); ++i) {
        if (string_equals_cstr(s, CONTROL[i])) return true;
    }
    return false;
}

static bool is_type_like_ident(String s) {
    if (s.length == 0 || s.data == NULL) return false;
    char first = s.data[0];
    if (first >= 'A' && first <= 'Z') return true;
    if (string_ends_with_cstr(s, "_t")) return true;
    return false;
}

static bool is_word_token(const Token *t) {
    return t->kind == TOK_IDENT || t->kind == TOK_KEYWORD;
}

static bool is_closer(const Token *t) {
    return token_is_punct(t, ")") || token_is_punct(t, "]") ||
           token_is_punct(t, ",") || token_is_punct(t, ";") ||
           token_is_punct(t, ".") || token_is_punct(t, "->");
}

static bool need_space(const Token *prev, const Token *cur) {
    if (prev == NULL || cur == NULL || prev->kind == TOK_EOF || prev->text.length == 0) {
        return false;
    }
    if (is_closer(cur) || token_is_punct(cur, "(") || token_is_punct(cur, "[")) return false;
    if (token_is_punct(prev, "(") || token_is_punct(prev, "[") ||
        token_is_punct(prev, ".") || token_is_punct(prev, "->") ||
        token_is_punct(prev, "&")) return false;
    if (token_is_punct(cur, "*")) {
        return is_word_token(prev);
    }
    if (token_is_punct(prev, "*")) {
        return is_word_token(cur);
    }
    return true;
}

/* Compact, single-line rendering of a token range. Stored in `arena`. */
static String join_tokens(Arena *arena, const Vec *tokens, usize from, usize to, usize max_chars) {
    char buf[PERSPECTA_MAX_TEXT + 1];
    usize len = 0;
    bool truncated = false;
    const Token *prev = &EOF_TOKEN;

    for (usize i = from; i < to && i < tokens->count; ++i) {
        const Token *t = tok(tokens, i);
        if (t->kind == TOK_COMMENT || t->kind == TOK_NEWLINE || t->kind == TOK_EOF) continue;
        String text = t->text;
        if (text.length == 0 || text.data == NULL) continue;

        if (len > 0 && need_space(prev, t) && len < max_chars) {
            buf[len++] = ' ';
        }
        for (usize c = 0; c < text.length; ++c) {
            if (len >= max_chars) {
                truncated = true;
                break;
            }
            buf[len++] = text.data[c];
        }
        prev = t;
        if (truncated) break;
    }
    while (len > 0 && buf[len - 1] == ' ') --len;
    if (truncated && len + 3 <= max_chars) {
        buf[len++] = '.'; buf[len++] = '.'; buf[len++] = '.';
    }
    buf[len] = '\0';
    const char *copy = (const char *)arena_copy(arena, buf, len + 1);
    return string_from_range(copy, len);
}

static String truncate_cstr(Arena *arena, const char *text, usize max_chars) {
    usize len = strlen(text);
    bool truncated = len > max_chars;
    if (truncated) len = max_chars - (max_chars >= 3 ? 3 : 0);
    char *copy = (char *)arena_alloc(arena, len + (truncated ? 3 : 0) + 1);
    if (copy == NULL) return STRING_EMPTY;
    memcpy(copy, text, len);
    if (truncated) {
        memcpy(copy + len, "...", 3);
        len += 3;
    }
    copy[len] = '\0';
    return string_from_range(copy, len);
}

static String compute_group(Arena *arena, const char *path) {
    const char *parent = NULL;
    Error err = path_parent(arena, path, &parent);
    if (!error_is_ok(&err) || parent == NULL || parent[0] == '\0') {
        return string_from_cstr(".");
    }
    String s = string_from_cstr(parent);
    if (string_starts_with_cstr(s, "src/") || string_starts_with_cstr(s, "src\\")) {
        s = string_slice(s, 4, s.length);
    }
    if (s.length == 0) {
        return string_from_cstr("src");
    }
    return s;
}

static usize add_entity(Index *self, Entity entity, usize *out_index) {
    if (out_index != NULL) *out_index = NO_INDEX;
    usize idx = self->entities.count;
    Error err = vec_push(&self->entities, &entity, NULL);
    if (!error_is_ok(&err)) return NO_INDEX;
    if (out_index != NULL) *out_index = idx;
    return idx;
}

static usize add_scope(Index *self, usize owner) {
    Scope scope = { owner, {0} };
    Error err = vec_init(&scope.vars, self->arena, sizeof(ScopeVar), 8);
    if (!error_is_ok(&err)) return NO_INDEX;
    usize idx = self->scopes.count;
    err = vec_push(&self->scopes, &scope, NULL);
    if (!error_is_ok(&err)) return NO_INDEX;
    return idx;
}

static void add_scope_var(Scope *scope, ScopeVar var) {
    (void)vec_push(&scope->vars, &var, NULL);
}

static void detect_storage(Index *self, const Vec *tokens, usize seg_start, usize name_idx,
                           usize seg_end, String decl_type, StorageKind *out_storage) {
    StorageKind storage = STORAGE_SCALAR;
    for (usize i = seg_start; i < name_idx; ++i) {
        if (is_punct_at(tokens, i, "*")) {
            storage = STORAGE_PTR;
            break;
        }
    }
    usize after_name = next_code(tokens, name_idx + 1);
    if (after_name != NO_INDEX && after_name < seg_end && is_punct_at(tokens, after_name, "[")) {
        storage = STORAGE_ARRAY;
    }
    if (storage == STORAGE_SCALAR) {
        /* A bare struct/typedef name without '*' is a by-value copy. */
        for (usize e = 0; e < self->entities.count; ++e) {
            const Entity *ent = VEC_AT_CONST(&self->entities, Entity, e);
            if ((ent->kind == ENT_STRUCT || ent->kind == ENT_ENUM) &&
                string_contains_char(decl_type, ' ') == false &&
                string_equals(decl_type, ent->name)) {
                storage = STORAGE_COPY;
                break;
            }
        }
    }
    *out_storage = storage;
}

static void parse_params(Index *self, usize entity_idx, const Vec *tokens,
                         usize open, usize close) {
    if (open == NO_INDEX || close == NO_INDEX || close <= open + 1) return;
    Scope *scope = VEC_AT(&self->scopes, Scope, VEC_AT_CONST(&self->entities, Entity, entity_idx)->scope_index);
    if (scope == NULL) return;

    usize seg_start = open + 1;
    int depth = 0;
    for (usize i = open + 1; i <= close; ++i) {
        if (i < close) {
            if (is_punct_at(tokens, i, "(") || is_punct_at(tokens, i, "[")) ++depth;
            if (is_punct_at(tokens, i, ")") || is_punct_at(tokens, i, "]")) --depth;
        }
        if (i == close || (depth == 0 && is_punct_at(tokens, i, ","))) {
            usize last_ident = NO_INDEX;
            for (usize j = seg_start; j < i; ++j) {
                if (tok(tokens, j)->kind == TOK_IDENT) last_ident = j;
            }
            if (last_ident != NO_INDEX && !string_equals_cstr(tok(tokens, last_ident)->text, "void")) {
                String decl_type = join_tokens(self->arena, tokens, seg_start, last_ident, 48);
                String name = tok(tokens, last_ident)->text;
                StorageKind storage = STORAGE_SCALAR;
                detect_storage(self, tokens, seg_start, last_ident, i, decl_type, &storage);
                ScopeVar var = { name, decl_type, storage, tok(tokens, last_ident)->line,
                                 last_ident, 0, 0 };
                add_scope_var(scope, var);
            }
            seg_start = i + 1;
        }
    }
}

static void emit_declarator(Index *self, Scope *scope, const Vec *tokens,
                            usize seg_start, usize seg_end) {
    usize name_idx = NO_INDEX;
    for (usize k = seg_start; k < seg_end; ++k) {
        const Token *kt = tok(tokens, k);
        if (is_punct_at(tokens, k, "{")) break;
        if (kt->kind == TOK_IDENT) {
            usize nxt = next_code(tokens, k + 1);
            if (nxt < seg_end && is_punct_at(tokens, nxt, "(")) break; /* function pointer */
            name_idx = k;
        }
        if (is_punct_at(tokens, k, "=")) break;
    }
    if (name_idx == NO_INDEX) return;
    String name = tok(tokens, name_idx)->text;
    String decl_type = join_tokens(self->arena, tokens, seg_start, name_idx, 48);
    StorageKind storage = STORAGE_SCALAR;
    detect_storage(self, tokens, seg_start, name_idx, seg_end, decl_type, &storage);
    ScopeVar var = { name, decl_type, storage, tok(tokens, name_idx)->line,
                     name_idx, 0, 0 };
    add_scope_var(scope, var);
}

/* Recognizes simple declarations at brace depth 1 inside a function or struct. */
static void parse_declarations(Index *self, usize entity_idx, const Vec *tokens,
                               usize open, usize close) {
    Scope *scope = VEC_AT(&self->scopes, Scope, VEC_AT_CONST(&self->entities, Entity, entity_idx)->scope_index);
    if (scope == NULL) return;

    int depth = 1;
    for (usize i = open + 1; i < close; ) {
        const Token *t = tok(tokens, i);
        if (is_punct_at(tokens, i, "{")) { ++depth; ++i; continue; }
        if (is_punct_at(tokens, i, "}")) { --depth; ++i; continue; }
        if (depth != 1) { ++i; continue; }

        usize before = prev_code(tokens, i);
        bool at_stmt_start = before == NO_INDEX ||
                             is_punct_at(tokens, before, "{") ||
                             is_punct_at(tokens, before, ";") ||
                             is_punct_at(tokens, before, "}");
        if (!at_stmt_start || (t->kind != TOK_IDENT && t->kind != TOK_KEYWORD)) {
            ++i;
            continue;
        }
        bool type_start = t->kind == TOK_KEYWORD && is_type_keyword(t->text) &&
                          !string_equals_cstr(t->text, "return") &&
                          !string_equals_cstr(t->text, "typedef");
        if (!type_start && t->kind == TOK_IDENT && is_type_like_ident(t->text)) {
            type_start = true;
        }
        if (!type_start) { ++i; continue; }

        /* Find end of declaration (';' at depth 1, or '}' for struct fields),
         * skipping brace initializers which contain commas. */
        usize end = close;
        int inner = 0;
        bool seen_eq = false;
        for (usize j = i; j < close; ++j) {
            if (is_punct_at(tokens, j, "=") && inner == 0) seen_eq = true;
            if (is_punct_at(tokens, j, "{") && seen_eq && inner == 0) {
                usize blk = matching_close(tokens, j, "{", "}");
                usize after = blk == NO_INDEX ? close : next_code(tokens, blk + 1);
                end = after < close ? after : close;
                break;
            }
            if (is_punct_at(tokens, j, "(") || is_punct_at(tokens, j, "[")) ++inner;
            if (is_punct_at(tokens, j, ")") || is_punct_at(tokens, j, "]")) --inner;
            if (inner == 0 && (is_punct_at(tokens, j, ";") || is_punct_at(tokens, j, "}"))) {
                end = j;
                break;
            }
        }
        /* Split on top-level commas (multiple declarators: int a, b;). */
        usize seg_start = i;
        int seg_depth = 0;
        for (usize j = i; j <= end; ) {
            if (j < end && is_punct_at(tokens, j, "{")) {
                usize blk = matching_close(tokens, j, "{", "}");
                emit_declarator(self, scope, tokens, seg_start,
                                blk == NO_INDEX || blk > end ? end : blk);
                break; /* initializer consumed the declaration */
            }
            if (j < end) {
                if (is_punct_at(tokens, j, "(") || is_punct_at(tokens, j, "[")) ++seg_depth;
                if (is_punct_at(tokens, j, ")") || is_punct_at(tokens, j, "]")) --seg_depth;
            }
            if (j == end || (seg_depth == 0 && is_punct_at(tokens, j, ","))) {
                emit_declarator(self, scope, tokens, seg_start, j);
                seg_start = j + 1;
            }
            ++j;
        }
        i = end < close ? end + 1 : close;
    }
}

static void collect_calls(Index *self, usize caller_idx, const Vec *tokens,
                          usize body_open, usize body_close) {
    for (usize i = body_open + 1; i < body_close; ++i) {
        const Token *t = tok(tokens, i);
        if (t->kind != TOK_IDENT) continue;
        usize open = next_code(tokens, i + 1);
        if (open == NO_INDEX || open >= body_close || !is_punct_at(tokens, open, "(")) continue;
        usize prev = prev_code(tokens, i);
        if (prev != NO_INDEX &&
            (is_punct_at(tokens, prev, ".") || is_punct_at(tokens, prev, "->"))) continue;
        if (is_control_keyword(t->text)) continue;

        usize close = matching_close(tokens, open, "(", ")");
        if (close == NO_INDEX || close > body_close) continue;

        /* First argument expression, for parameter-binding notes. */
        String arg = STRING_EMPTY;
        int arg_count = 0;
        usize start = next_code(tokens, open + 1);
        if (start != NO_INDEX && start < close && !is_punct_at(tokens, start, ")")) {
            arg_count = 1;
            int depth = 0;
            usize end = start;
            for (usize j = start; j < close; ++j) {
                if (is_punct_at(tokens, j, "(") || is_punct_at(tokens, j, "[")) ++depth;
                if (is_punct_at(tokens, j, ")") || is_punct_at(tokens, j, "]")) --depth;
                if (depth == 0 && is_punct_at(tokens, j, ",")) {
                    arg_count++;
                    break;
                }
                end = j + 1;
            }
            arg = join_tokens(self->arena, tokens, start, end, 44);
        }

        CallSite call = { caller_idx, NO_INDEX, t->text, arg, STRING_EMPTY,
                          STRING_EMPTY, arg_count, t->line, i, false, false };
        (void)vec_push(&self->calls, &call, NULL);
    }
}

static void parse_directive(Index *self, usize file_idx, const Token *t) {
    String text = t->text;
    if (text.length == 0 || text.data == NULL || text.data[0] != '#') return;
    usize i = 1;
    while (i < text.length && (text.data[i] == ' ' || text.data[i] == '\t')) ++i;
    usize word_start = i;
    while (i < text.length && is_id_char(text.data[i])) ++i;
    String directive = string_from_range(text.data + word_start, i - word_start);

    if (string_equals_cstr(directive, "define")) {
        while (i < text.length && (text.data[i] == ' ' || text.data[i] == '\t')) ++i;
        usize name_start = i;
        while (i < text.length && is_id_char(text.data[i])) ++i;
        if (i == name_start) return;
        String name = string_from_range(text.data + name_start, i - name_start);
        if (i < text.length && text.data[i] == '(') {
            while (i < text.length && text.data[i] != ')') ++i;
            if (i < text.length) ++i;
        }
        while (i < text.length && (text.data[i] == ' ' || text.data[i] == '\t')) ++i;
        usize body_start = i;
        while (i < text.length && text.data[i] != '\r') ++i;
        char preview[PERSPECTA_MAX_TEXT + 1];
        usize n = string_copy_into(string_from_range(text.data + body_start, i - body_start),
                                   preview, sizeof(preview) - 3);
        if (i - body_start > n) {
            memcpy(preview + n, "...", 3);
            n += 3;
        }
        String body_copy = string_from_cstr((const char *)arena_copy(self->arena, preview, n + 1));

        const FileEntry *fe = VEC_AT_CONST(&self->files, FileEntry, file_idx);
        Entity ent = {
            ENT_MACRO, name, body_copy,
            fe->path, string_from_cstr(path_base_name(fe->path)),
            compute_group(self->arena, fe->path),
            t->line, t->line, false, true, false, file_idx,
            NO_INDEX, NO_INDEX, NO_INDEX, NO_INDEX, 0
        };
        (void)add_entity(self, ent, NULL);
        return;
    }

    if (string_equals_cstr(directive, "include")) {
        while (i < text.length && (text.data[i] == ' ' || text.data[i] == '\t')) ++i;
        char open = i < text.length ? text.data[i] : '\0';
        char close_ch = open == '<' ? '>' : (open == '"' ? '"' : '\0');
        if (close_ch == '\0') return;
        ++i;
        usize name_start = i;
        while (i < text.length && text.data[i] != close_ch) ++i;
        String target = string_from_range(text.data + name_start, i - name_start);
        const FileEntry *fe = VEC_AT_CONST(&self->files, FileEntry, file_idx);
        Entity ent = {
            ENT_INCLUDE, target, truncate_cstr(self->arena, (const char *)text.data, 100),
            fe->path, string_from_cstr(path_base_name(fe->path)),
            compute_group(self->arena, fe->path),
            t->line, t->line, false, true, false, file_idx,
            NO_INDEX, NO_INDEX, NO_INDEX, NO_INDEX, 0
        };
        (void)add_entity(self, ent, NULL);
    }
}

static Error parse_file_tokens(Index *self, usize file_idx) {
    const FileEntry *fe = VEC_AT_CONST(&self->files, FileEntry, file_idx);
    const Vec *tokens = &fe->tokens;

    usize i = 0;
    while (i < tokens->count) {
        const Token *t = tok(tokens, i);
        if (t->kind == TOK_EOF) break;
        if (t->kind == TOK_PREPROCESSOR) {
            parse_directive(self, file_idx, t);
            ++i;
            continue;
        }
        if (t->kind == TOK_NEWLINE || t->kind == TOK_COMMENT || is_punct_at(tokens, i, ";")) {
            ++i;
            continue;
        }

        /* Collect one top-level statement up to ';' or '{' (ignoring initializer braces). */
        usize stmt_start = i;
        usize stmt_end = NO_INDEX;
        usize body_open = NO_INDEX;
        int paren = 0;
        int bracket = 0;
        bool seen_assign = false;
        for (usize j = i; j < tokens->count; ++j) {
            const Token *ct = tok(tokens, j);
            if (ct->kind == TOK_EOF) break;
            if (ct->kind == TOK_PREPROCESSOR || ct->kind == TOK_NEWLINE || ct->kind == TOK_COMMENT) continue;
            if (is_punct_at(tokens, j, "=") && paren == 0 && bracket == 0) seen_assign = true;
            if (is_punct_at(tokens, j, "(")) ++paren;
            else if (is_punct_at(tokens, j, ")") && paren > 0) --paren;
            else if (is_punct_at(tokens, j, "[")) ++bracket;
            else if (is_punct_at(tokens, j, "]") && bracket > 0) --bracket;
            else if (paren == 0 && bracket == 0) {
                if (is_punct_at(tokens, j, ";")) { stmt_end = j; break; }
                if (is_punct_at(tokens, j, "{")) {
                    if (seen_assign) {
                        usize skip = matching_close(tokens, j, "{", "}");
                        j = skip == NO_INDEX ? tokens->count : skip;
                        continue;
                    }
                    body_open = j;
                    break;
                }
            }
        }
        if (stmt_end == NO_INDEX && body_open == NO_INDEX) break;

        const FileEntry *cur = VEC_AT_CONST(&self->files, FileEntry, file_idx);
        String base_name = string_from_cstr(path_base_name(cur->path));
        String group = compute_group(self->arena, cur->path);
        bool is_static = false;
        for (usize j = stmt_start; j < (body_open != NO_INDEX ? body_open : stmt_end); ++j) {
            if (token_is_word(tok(tokens, j), "static")) is_static = true;
        }

        if (body_open != NO_INDEX) {
            usize body_close = matching_close(tokens, body_open, "{", "}");
            if (body_close == NO_INDEX) break;

            bool is_aggregate = false;
            bool is_typedef = false;
            usize aggregate_kw = NO_INDEX;
            for (usize j = stmt_start; j < body_open; ++j) {
                if (token_is_word(tok(tokens, j), "typedef")) is_typedef = true;
                if (token_is_word(tok(tokens, j), "struct") ||
                    token_is_word(tok(tokens, j), "union") ||
                    token_is_word(tok(tokens, j), "enum")) {
                    aggregate_kw = j;
                    is_aggregate = true;
                }
            }

            if (is_aggregate) {
                /* struct/enum/union body (possibly followed by a typedef alias). */
                String name = STRING_EMPTY;
                usize tag_idx = next_code(tokens, aggregate_kw + 1);
                if (tag_idx != NO_INDEX && tag_idx < body_open && tok(tokens, tag_idx)->kind == TOK_IDENT) {
                    name = tok(tokens, tag_idx)->text;
                }
                usize after = next_code(tokens, body_close + 1);
                usize semi = NO_INDEX;
                for (usize j = body_close + 1; j < tokens->count; ++j) {
                    if (is_punct_at(tokens, j, ";")) { semi = j; break; }
                    if (tok(tokens, j)->kind == TOK_PREPROCESSOR) break;
                }
                if (name.length == 0 && after != NO_INDEX && semi != NO_INDEX) {
                    for (usize j = after; j < semi; ++j) {
                        if (tok(tokens, j)->kind == TOK_IDENT) name = tok(tokens, j)->text;
                    }
                }
                if (name.length == 0) name = string_from_cstr("<anonymous>");

                EntityKind kind = token_is_word(tok(tokens, aggregate_kw), "enum") ? ENT_ENUM : ENT_STRUCT;
                usize ent_idx = NO_INDEX;
                Entity ent = {
                    kind, name, STRING_EMPTY, cur->path, base_name, group,
                    tok(tokens, aggregate_kw)->line, tok(tokens, body_close)->line,
                    is_static, true, is_typedef, file_idx,
                    NO_INDEX, body_open, body_close, NO_INDEX, 0
                };
                add_entity(self, ent, &ent_idx);
                usize scope_idx = add_scope(self, ent_idx);
                VEC_AT(&self->entities, Entity, ent_idx)->scope_index = scope_idx;
                parse_declarations(self, ent_idx, tokens, body_open, body_close);
                VEC_AT(&self->entities, Entity, ent_idx)->signature =
                    join_tokens(self->arena, tokens, stmt_start, body_open + 1, 90);
                i = (semi != NO_INDEX ? semi : body_close) + 1;
                continue;
            }

            /* Function definition: find '(' and the identifier right before it. */
            usize paren_open = NO_INDEX;
            int pdepth = 0;
            for (usize j = stmt_start; j < body_open; ++j) {
                if (is_punct_at(tokens, j, "(")) {
                    if (pdepth == 0 && paren_open == NO_INDEX) paren_open = j;
                    ++pdepth;
                } else if (is_punct_at(tokens, j, ")") && pdepth > 0) {
                    --pdepth;
                }
            }
            usize name_idx = paren_open != NO_INDEX ? prev_code(tokens, paren_open) : NO_INDEX;
            if (paren_open == NO_INDEX || name_idx == NO_INDEX ||
                name_idx < stmt_start || tok(tokens, name_idx)->kind != TOK_IDENT) {
                i = body_close + 1;
                continue;
            }
            usize paren_close = matching_close(tokens, paren_open, "(", ")");
            if (paren_close == NO_INDEX || paren_close >= body_open) {
                i = body_close + 1;
                continue;
            }

            Entity ent = {
                ENT_FUNCTION, tok(tokens, name_idx)->text,
                join_tokens(self->arena, tokens, stmt_start, paren_close + 1, PERSPECTA_MAX_TEXT),
                cur->path, base_name, group,
                tok(tokens, name_idx)->line, tok(tokens, body_close)->line,
                is_static, true, false, file_idx,
                NO_INDEX, body_open, body_close, NO_INDEX, 0
            };
            usize ent_idx = NO_INDEX;
            add_entity(self, ent, &ent_idx);
            usize scope_idx = add_scope(self, ent_idx);
            VEC_AT(&self->entities, Entity, ent_idx)->scope_index = scope_idx;
            parse_params(self, ent_idx, tokens, paren_open, paren_close);
            parse_declarations(self, ent_idx, tokens, body_open, body_close);
            collect_calls(self, ent_idx, tokens, body_open, body_close);
            i = body_close + 1;
            continue;
        }

        /* Statement ending in ';': prototype or global variable. */
        usize paren_open = NO_INDEX;
        int pdepth = 0;
        for (usize j = stmt_start; j < stmt_end; ++j) {
            if (is_punct_at(tokens, j, "(")) {
                if (pdepth == 0 && paren_open == NO_INDEX) paren_open = j;
                ++pdepth;
            } else if (is_punct_at(tokens, j, ")") && pdepth > 0) {
                --pdepth;
            }
        }
        usize name_idx = paren_open != NO_INDEX ? prev_code(tokens, paren_open) : NO_INDEX;
        bool is_proto = paren_open != NO_INDEX && name_idx != NO_INDEX &&
                        name_idx >= stmt_start && tok(tokens, name_idx)->kind == TOK_IDENT;
        if (is_proto) {
            Entity ent = {
                ENT_PROTOTYPE, tok(tokens, name_idx)->text,
                join_tokens(self->arena, tokens, stmt_start, paren_open + 1, PERSPECTA_MAX_TEXT),
                cur->path, base_name, group,
                tok(tokens, name_idx)->line, tok(tokens, stmt_end)->line,
                is_static, false, false, file_idx,
                NO_INDEX, NO_INDEX, NO_INDEX, NO_INDEX, 0
            };
            (void)add_entity(self, ent, NULL);
        } else {
            /* Global variable: last identifier before '=' / '[' / ';' at depth 0. */
            usize var_name = NO_INDEX;
            int bdepth = 0;
            for (usize j = stmt_start; j < stmt_end; ++j) {
                if (is_punct_at(tokens, j, "[")) ++bdepth;
                if (is_punct_at(tokens, j, "]") && bdepth > 0) --bdepth;
                if (bdepth > 0) continue;
                if (tok(tokens, j)->kind == TOK_IDENT) var_name = j;
                if (is_punct_at(tokens, j, "=")) break;
            }
            if (var_name != NO_INDEX) {
                Entity ent = {
                    ENT_VARIABLE, tok(tokens, var_name)->text,
                    join_tokens(self->arena, tokens, stmt_start, stmt_end, 90),
                    cur->path, base_name, group,
                    tok(tokens, var_name)->line, tok(tokens, stmt_end)->line,
                    is_static, true, false, file_idx,
                    NO_INDEX, NO_INDEX, NO_INDEX, NO_INDEX, 0
                };
                (void)add_entity(self, ent, NULL);
            }
        }
        i = stmt_end + 1;
    }
    return ERROR_OK;
}

static Error index_add_bytes(Index *self, const char *path, const u8 *bytes, usize size) {
    if (path == NULL || bytes == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid index_add_bytes arguments");
    }
    usize line_count = 0;
    int last = '\n';
    for (usize i = 0; i < size; ++i) {
        if (bytes[i] == '\n') ++line_count;
        last = bytes[i];
    }
    if (size > 0 && last != '\n') ++line_count;

    const char *path_copy = (const char *)arena_copy(self->arena, path, strlen(path) + 1);
    if (path_copy == NULL) {
        return ERROR(ERR_OUT_OF_MEMORY, "could not copy source path");
    }
    FileEntry fe = { path_copy, string_from_cstr(path_base_name(path_copy)),
                     size, line_count, {0}, bytes, size, {0} };
    Error err = vec_init(&fe.tokens, self->arena, sizeof(Token), 128);
    if (!error_is_ok(&err)) return err;
    err = vec_init(&fe.entity_indices, self->arena, sizeof(usize), 16);
    if (!error_is_ok(&err)) return err;
    err = tokenize(fe.source, fe.source_size, &fe.tokens);
    if (!error_is_ok(&err)) return err;

    usize file_idx = self->files.count;
    err = vec_push(&self->files, &fe, NULL);
    if (!error_is_ok(&err)) return err;
    return parse_file_tokens(self, file_idx);
}

Error index_add_file(Index *self, const char *path) {
    if (self == NULL || path == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid index_add_file arguments");
    }
    File file = {0};
    Error err = File_open(&file, path, "rb");
    if (!error_is_ok(&err)) return err;

    const u8 *bytes = NULL;
    usize size = 0;
    err = File_read_whole(&file, self->arena, &bytes, &size);
    Error close_err = File_close(&file);
    if (!error_is_ok(&err)) return err;
    if (!error_is_ok(&close_err)) return close_err;
    return index_add_bytes(self, path, bytes, size);
}

Error index_add_source(Index *self, const char *path, const u8 *bytes, usize size) {
    if (self == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "NULL Index");
    }
    return index_add_bytes(self, path != NULL ? path : "<memory>", bytes, size);
}

static bool is_macro_name(const Index *self, String name) {
    for (usize i = 0; i < self->entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&self->entities, Entity, i);
        if (e->kind == ENT_MACRO && string_equals(e->name, name)) return true;
    }
    return false;
}

static usize find_definition(const Index *self, String name, usize caller_idx) {
    const Entity *caller = VEC_AT_CONST(&self->entities, Entity, caller_idx);
    usize proto_fallback = NO_INDEX;
    for (usize i = 0; i < self->entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&self->entities, Entity, i);
        if (e->kind != ENT_FUNCTION && e->kind != ENT_PROTOTYPE) continue;
        if (!string_equals(e->name, name)) continue;
        if (e->kind == ENT_FUNCTION && e->file_index == caller->file_index) return i;
        if (e->kind == ENT_FUNCTION) return i;
        if (proto_fallback == NO_INDEX) proto_fallback = i;
    }
    return proto_fallback;
}

static void compute_reads_writes(Index *self, usize func_idx) {
    const Entity *ent = VEC_AT_CONST(&self->entities, Entity, func_idx);
    if (ent->scope_index == NO_INDEX || ent->body_start == NO_INDEX) return;
    const FileEntry *fe = VEC_AT_CONST(&self->files, FileEntry, ent->file_index);
    const Vec *tokens = &fe->tokens;
    Scope *scope = VEC_AT(&self->scopes, Scope, ent->scope_index);

    for (usize v = 0; v < scope->vars.count; ++v) {
        ScopeVar *var = VEC_AT(&scope->vars, ScopeVar, v);
        var->reads = 0;
        var->writes = 0;
        for (usize i = ent->body_start + 1; i < ent->body_end; ++i) {
            const Token *t = tok(tokens, i);
            if (t->kind != TOK_IDENT || !string_equals(t->text, var->name)) continue;
            if (i < var->decl_token) continue;
            if (i == var->decl_token) {
                usize init = next_code(tokens, i + 1);
                if (init != NO_INDEX && is_punct_at(tokens, init, "=")) ++var->writes;
                continue;
            }
            usize prev = prev_code(tokens, i);
            if (prev != NO_INDEX &&
                (is_punct_at(tokens, prev, ".") || is_punct_at(tokens, prev, "->") ||
                 (tok(tokens, prev)->kind == TOK_KEYWORD &&
                  is_type_keyword(tok(tokens, prev)->text)))) continue;
            usize nxt = next_code(tokens, i + 1);
            bool write = nxt != NO_INDEX &&
                         (is_punct_at(tokens, nxt, "=") || is_punct_at(tokens, nxt, "+=") ||
                          is_punct_at(tokens, nxt, "-=") || is_punct_at(tokens, nxt, "++") ||
                          is_punct_at(tokens, nxt, "--"));
            if (write) ++var->writes;
            else ++var->reads;
        }
    }
}

static String make_binding_note(Index *self, const CallSite *call, const Entity *callee) {
    char buf[128];
    usize used = 0;
    if (call->arg.length > 0) {
        usize n = string_copy_into(call->arg, buf, sizeof(buf));
        used = n;
    }
    if (callee != NULL && callee->scope_index != NO_INDEX) {
        const Scope *scope = VEC_AT_CONST(&self->scopes, Scope, callee->scope_index);
        if (scope->vars.count > 0) {
            const ScopeVar *param = VEC_AT_CONST(&scope->vars, ScopeVar, 0);
            usize left = sizeof(buf) - used - 1;
            if (left > 6) {
                int written = snprintf(buf + used, left, " -> %.*s %.*s",
                                       (int)param->decl_type.length,
                                       param->decl_type.data != NULL ? param->decl_type.data : "",
                                       (int)param->name.length,
                                       param->name.data != NULL ? param->name.data : "");
                if (written > 0) used += (usize)written < left ? (usize)written : left - 1;
            }
        }
    }
    buf[used < sizeof(buf) ? used : sizeof(buf) - 1] = '\0';
    const char *copy = (const char *)arena_copy(self->arena, buf, strlen(buf) + 1);
    return string_from_cstr(copy);
}

static void append_text(char *buf, usize *used, usize cap, const char *add) {
    if (*used >= cap) return;
    usize avail = cap - *used;
    int n = snprintf(buf + *used, avail, "%s", add);
    if (n > 0) *used += (usize)n < avail ? (usize)n : avail - 1;
}

/* Detects a cast on the first argument and notes the expected parameter shape.
 * Heuristic: no type system, but enough to make data movement visible. */
static String make_conversion_note(Index *self, const CallSite *call, const Entity *callee) {
    char buf[128];
    usize used = 0;
    buf[0] = '\0';

    if (call->arg.length > 2 && call->arg.data != NULL && call->arg.data[0] == '(') {
        usize close = 1;
        while (close < call->arg.length && call->arg.data[close] != ')') {
            char c = call->arg.data[close];
            if (c == '=' || c == '!' || c == '&' || c == '|') {
                close = 0;
                break;
            }
            ++close;
        }
        if (close > 1 && close < call->arg.length) {
            String inner = string_from_range(call->arg.data + 1, close - 1);
            bool looks_like_type = string_contains_char(inner, '*') ||
                                   string_ends_with_cstr(inner, "_t");
            for (usize k = 0; k < inner.length && !looks_like_type; ++k) {
                char c = inner.data[k];
                if ((c >= 'A' && c <= 'Z') || c == ' ') looks_like_type = true;
            }
            if (looks_like_type) {
                char cast[48];
                usize n = string_copy_into(string_from_range(call->arg.data, close + 1),
                                           cast, sizeof(cast));
                if (n > 0) {
                    append_text(buf, &used, sizeof(buf), "cast ");
                    append_text(buf, &used, sizeof(buf), cast);
                }
            }
        }
    }

    if (callee != NULL && callee->scope_index != NO_INDEX) {
        const Scope *scope = VEC_AT_CONST(&self->scopes, Scope, callee->scope_index);
        if (scope != NULL && scope->vars.count > 0) {
            const ScopeVar *param = VEC_AT_CONST(&scope->vars, ScopeVar, 0);
            const char *shape = NULL;
            if (param->storage == STORAGE_COPY) shape = "by-value copy";
            else if (param->storage == STORAGE_PTR) shape = "pointer param";
            else if (param->storage == STORAGE_ARRAY) shape = "array param";
            if (shape != NULL) {
                if (used > 0) append_text(buf, &used, sizeof(buf), "; ");
                append_text(buf, &used, sizeof(buf), shape);
            }
        }
    }

    buf[used < sizeof(buf) ? used : sizeof(buf) - 1] = '\0';
    const char *copy = (const char *)arena_copy(self->arena, buf, strlen(buf) + 1);
    return copy != NULL ? string_from_cstr(copy) : STRING_EMPTY;
}

/* Returns the innermost preprocessor conditional containing token_index.
 * The index does not evaluate conditions: it only makes platform- or
 * configuration-dependent source visible instead of presenting it as
 * unconditional runtime behavior. */
static String conditional_at(const Vec *tokens, usize token_index) {
    usize stack[64];
    usize depth = 0;
    usize limit = token_index < tokens->count ? token_index : tokens->count;

    for (usize i = 0; i < limit; ++i) {
        const Token *t = tok(tokens, i);
        if (t->kind != TOK_PREPROCESSOR || t->text.length < 2 ||
            t->text.data == NULL || t->text.data[0] != '#') {
            continue;
        }
        usize p = 1;
        while (p < t->text.length && isspace((unsigned char)t->text.data[p])) ++p;
        usize start = p;
        while (p < t->text.length && isalpha((unsigned char)t->text.data[p])) ++p;
        String word = string_from_range(t->text.data + start, p - start);
        if (string_equals_cstr(word, "if") || string_equals_cstr(word, "ifdef") ||
            string_equals_cstr(word, "ifndef")) {
            if (depth < sizeof(stack) / sizeof(stack[0])) stack[depth++] = i;
        } else if (string_equals_cstr(word, "endif") && depth > 0) {
            --depth;
        }
    }
    return depth > 0 ? tok(tokens, stack[depth - 1])->text : STRING_EMPTY;
}

/* Collects calls, branches, loops and returns in source order for each
 * function. This is the reading guide used by `flow` and `walk`. */
static Error build_steps(Index *self) {
    static const char *const BRANCH_WORDS[] = { "if", "else", "switch", "case", "default" };
    static const char *const LOOP_WORDS[] = { "for", "while", "do" };

    for (usize e = 0; e < self->entities.count; ++e) {
        const Entity *ent = VEC_AT_CONST(&self->entities, Entity, e);
        if (ent->kind != ENT_FUNCTION || ent->body_start == NO_INDEX ||
            ent->body_end == NO_INDEX) {
            continue;
        }
        const FileEntry *fe = VEC_AT_CONST(&self->files, FileEntry, ent->file_index);
        const Vec *tokens = &fe->tokens;

        typedef struct {
            usize token;
            StepKind kind;
            usize call_index;
        } Event;
        Vec events = {0};
        Error err = vec_init(&events, self->arena, sizeof(Event), 32);
        if (!error_is_ok(&err)) return err;

        for (usize c = 0; c < self->calls.count; ++c) {
            const CallSite *call = VEC_AT_CONST(&self->calls, CallSite, c);
            if (call->caller != e) continue;
            Event ev = { call->token_index, STEP_CALL, c };
            err = vec_push(&events, &ev, NULL);
            if (!error_is_ok(&err)) return err;
        }
        for (usize t = ent->body_start + 1; t < ent->body_end; ++t) {
            const Token *tok_t = tok(tokens, t);
            if (tok_t->kind != TOK_KEYWORD) continue;
            /* Treat `else if` as one branch, keeping the full condition. */
            if (string_equals_cstr(tok_t->text, "else")) {
                usize after_else = next_code(tokens, t + 1);
                if (after_else != NO_INDEX && after_else < ent->body_end &&
                    token_is_word(tok(tokens, after_else), "if")) {
                    continue;
                }
            }
            StepKind kind = STEP_RETURN;
            bool notable = string_equals_cstr(tok_t->text, "return");
            if (!notable) {
                for (usize k = 0; k < sizeof(BRANCH_WORDS) / sizeof(BRANCH_WORDS[0]); ++k) {
                    if (string_equals_cstr(tok_t->text, BRANCH_WORDS[k])) {
                        kind = STEP_BRANCH;
                        notable = true;
                        break;
                    }
                }
            }
            if (!notable) {
                for (usize k = 0; k < sizeof(LOOP_WORDS) / sizeof(LOOP_WORDS[0]); ++k) {
                    if (string_equals_cstr(tok_t->text, LOOP_WORDS[k])) {
                        kind = STEP_LOOP;
                        notable = true;
                        break;
                    }
                }
            }
            if (notable) {
                Event ev = { t, kind, NO_INDEX };
                err = vec_push(&events, &ev, NULL);
                if (!error_is_ok(&err)) return err;
            }
        }

        /* Insertion sort keeps events in source order (small lists per function). */
        for (usize a = 1; a < events.count; ++a) {
            Event cur = *VEC_AT(&events, Event, a);
            usize b = a;
            while (b > 0 && VEC_AT(&events, Event, b - 1)->token > cur.token) {
                *VEC_AT(&events, Event, b) = *VEC_AT(&events, Event, b - 1);
                --b;
            }
            *VEC_AT(&events, Event, b) = cur;
        }

        usize limit = events.count < 128 ? events.count : 128;
        for (usize s = 0; s < limit; ++s) {
            Event ev = *VEC_AT(&events, Event, s);
            String text = STRING_EMPTY;
            String note = STRING_EMPTY;
            int line = tok(tokens, ev.token)->line;

            if (ev.kind == STEP_CALL) {
                const CallSite *call = VEC_AT_CONST(&self->calls, CallSite, ev.call_index);
                usize open_paren = next_code(tokens, ev.token + 1);
                usize close = open_paren == NO_INDEX ? NO_INDEX :
                              matching_close(tokens, open_paren, "(", ")");
                text = join_tokens(self->arena, tokens, ev.token,
                                   close == NO_INDEX ? ev.token + 1 : close + 1, 100);
                note = call->bind;
                if (call->conversion.length > 0) {
                    char combined[220];
                    usize n = string_copy_into(call->bind, combined, sizeof(combined) - 1);
                    if (n > 0 && n + 2 < sizeof(combined)) {
                        memcpy(combined + n, "; ", 2);
                        n += 2;
                    }
                    usize m = string_copy_into(call->conversion, combined + n,
                                               sizeof(combined) - n - 1);
                    combined[n + m] = '\0';
                    const char *copy = (const char *)arena_copy(self->arena, combined,
                                                                n + m + 1);
                    if (copy != NULL) note = string_from_cstr(copy);
                }
            } else {
                /* Header of the control statement, up to ')' or ';' or '{'. */
                usize end = ev.token + 1;
                int depth = 0;
                while (end < ent->body_end) {
                    const Token *ct = tok(tokens, end);
                    if (token_is_punct(ct, "(") || token_is_punct(ct, "[")) ++depth;
                    else if (token_is_punct(ct, ")") || token_is_punct(ct, "]")) {
                        if (depth > 0) --depth;
                        if (depth == 0) { ++end; break; }
                    } else if (depth == 0 && (token_is_punct(ct, "{") ||
                                              token_is_punct(ct, ";") ||
                                              token_is_punct(ct, ":"))) {
                        break;
                    }
                    ++end;
                }
                text = join_tokens(self->arena, tokens, ev.token, end, 90);
            }

            String condition = conditional_at(tokens, ev.token);
            FlowStep step = { e, ev.kind, line, ev.call_index, ev.token, text, note, condition };
            err = vec_push(&self->steps, &step, NULL);
            if (!error_is_ok(&err)) return err;
        }
    }
    return ERROR_OK;
}

usize index_find_function(const Index *index, const char *name) {
    if (index == NULL || name == NULL) return NO_INDEX;
    String target = string_from_cstr(name);
    usize fallback = NO_INDEX;
    for (usize i = 0; i < index->entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&index->entities, Entity, i);
        if (e->kind != ENT_FUNCTION && e->kind != ENT_PROTOTYPE) continue;
        if (!string_equals(e->name, target)) continue;
        if (e->kind == ENT_FUNCTION && e->is_definition) return i;
        if (fallback == NO_INDEX) fallback = i;
    }
    return fallback;
}

void index_steps_for(const Index *index, usize entity_idx,
                     usize *out_start, usize *out_count) {
    if (out_start != NULL) *out_start = 0;
    if (out_count != NULL) *out_count = 0;
    if (index == NULL) return;
    usize start = 0;
    while (start < index->steps.count &&
           VEC_AT_CONST(&index->steps, FlowStep, start)->entity != entity_idx) {
        ++start;
    }
    if (start >= index->steps.count) return;
    usize count = 0;
    while (start + count < index->steps.count &&
           VEC_AT_CONST(&index->steps, FlowStep, start + count)->entity == entity_idx) {
        ++count;
    }
    if (out_start != NULL) *out_start = start;
    if (out_count != NULL) *out_count = count;
}

Error index_resolve(Index *self) {
    if (self == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "NULL Index");
    }

    /* Link include targets to indexed files by basename. */
    for (usize i = 0; i < self->entities.count; ++i) {
        Entity *e = VEC_AT(&self->entities, Entity, i);
        if (e->kind == ENT_INCLUDE && string_ends_with_cstr(e->name, ".h")) {
            for (usize f = 0; f < self->files.count; ++f) {
                const FileEntry *fe = VEC_AT_CONST(&self->files, FileEntry, f);
                if (string_equals(fe->name, e->name)) {
                    e->link_file = f;
                    break;
                }
            }
        }
        e->call_count = 0;
    }

    /* Upgrade bare struct/typedef storage to STORAGE_COPY now that all types are known. */
    for (usize s = 0; s < self->scopes.count; ++s) {
        Scope *scope = VEC_AT(&self->scopes, Scope, s);
        for (usize v = 0; v < scope->vars.count; ++v) {
            ScopeVar *var = VEC_AT(&scope->vars, ScopeVar, v);
            if (var->storage != STORAGE_SCALAR) continue;
            for (usize e = 0; e < self->entities.count; ++e) {
                const Entity *ent = VEC_AT_CONST(&self->entities, Entity, e);
                if ((ent->kind == ENT_STRUCT || ent->kind == ENT_ENUM) &&
                    string_equals(var->decl_type, ent->name)) {
                    var->storage = STORAGE_COPY;
                    break;
                }
            }
        }
    }

    /* Resolve call sites, skipping macros and known type names. */
    for (usize i = 0; i < self->calls.count; ++i) {
        CallSite *call = VEC_AT(&self->calls, CallSite, i);
        const Entity *caller = VEC_AT_CONST(&self->entities, Entity, call->caller);
        bool known_type = false;
        for (usize e = 0; e < self->entities.count; ++e) {
            const Entity *ent = VEC_AT_CONST(&self->entities, Entity, e);
            if ((ent->kind == ENT_STRUCT || ent->kind == ENT_ENUM) &&
                string_equals(ent->name, call->name)) {
                known_type = true;
                break;
            }
        }
        if (is_macro_name(self, call->name) || known_type) {
            call->is_external = true;
            call->bind = string_from_cstr(is_macro_name(self, call->name) ? "[macro]" : "[type cast]");
            continue;
        }
        usize callee_idx = find_definition(self, call->name, call->caller);
        if (callee_idx != NO_INDEX) {
            const Entity *callee = VEC_AT_CONST(&self->entities, Entity, callee_idx);
            call->callee = callee_idx;
            call->same_file = (caller->file_index == callee->file_index);
            call->bind = make_binding_note(self, call, callee);
            call->conversion = make_conversion_note(self, call, callee);
        } else {
            call->is_external = true;
            call->bind = string_from_cstr("[external / stdlib]");
        }
        VEC_AT(&self->entities, Entity, call->caller)->call_count++;
    }

    /* Fill parameter/local read & write counts. */
    for (usize i = 0; i < self->entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&self->entities, Entity, i);
        if (e->kind == ENT_FUNCTION) {
            compute_reads_writes(self, i);
        }
    }
    return build_steps(self);
}
