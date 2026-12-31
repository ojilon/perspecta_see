#include "demo.h"

#include "arena.h"
#include "index.h"
#include "render.h"
#include "strview.h"
#include "token.h"
#include "vec.h"

#include <string.h>

static const char EXAMPLE_SOURCE[] =
    "#include <stdio.h>\n"
    "\n"
    "typedef struct {\n"
    "    char **items;\n"
    "    int count;\n"
    "} Array;\n"
    "\n"
    "const char* expose(const char* s) {\n"
    "    const char* view = s;\n"
    "    return view;\n"
    "}\n"
    "\n"
    "int main(int argc, char *argv[]) {\n"
    "    Array a;\n"
    "    const char* msg = expose(argv[0]);\n"
    "    #ifdef _WIN32\n"
    "    puts(\"windows\");\n"
    "    #endif\n"
    "    printf(\"%s\\n\", msg);\n"
    "    return 0;\n"
    "}\n";

static Error check_base(FILE *out) {
    Arena arena = {0};
    Error err = arena_create(&arena, 64 * 1024);
    if (!error_is_ok(&err)) return err;

    if (string_equals_cstr(string_slice(string_from_cstr("src/main.c"), 4, 8), "main")) {
        fputs("  [ok] strview slice + equals\n", out);
    } else {
        return ERROR(ERR_INTERNAL, "self-test failed: strview slice");
    }

    Vec v = {0};
    err = vec_init(&v, &arena, sizeof(int), 2);
    if (!error_is_ok(&err)) return err;
    for (int i = 0; i < 12; ++i) {
        err = vec_push(&v, &i, NULL);
        if (!error_is_ok(&err)) return err;
    }
    if (v.count == 12 && *(int *)vec_at(&v, 11) == 11) {
        fputs("  [ok] arena-backed Vec growth (12 items)\n", out);
    } else {
        return ERROR(ERR_INTERNAL, "self-test failed: Vec growth");
    }

    Vec tokens = {0};
    err = vec_init(&tokens, &arena, sizeof(Token), 32);
    if (!error_is_ok(&err)) return err;
    err = tokenize((const u8 *)EXAMPLE_SOURCE, sizeof(EXAMPLE_SOURCE) - 1, &tokens);
    if (!error_is_ok(&err)) return err;
    if (tokens.count > 60) {
        fprintf(out, "  [ok] tokenizer produced %zu tokens for example source\n", tokens.count);
    } else {
        return ERROR(ERR_INTERNAL, "self-test failed: token count");
    }

    arena_free(&arena);
    return ERROR_OK;
}

Error demo_run(FILE *out) {
    if (out == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "NULL output stream");
    }
    fputs("perspecta self-test / example: Array + expose + main\n", out);
    Error err = check_base(out);
    if (!error_is_ok(&err)) return err;

    Arena arena = {0};
    err = arena_create(&arena, 1024 * 1024);
    if (!error_is_ok(&err)) return err;

    Index index = {0};
    err = index_init(&index, &arena);
    if (!error_is_ok(&err)) {
        arena_free(&arena);
        return err;
    }
    err = index_add_source(&index, "demo/array_expose.c",
                           (const u8 *)EXAMPLE_SOURCE, sizeof(EXAMPLE_SOURCE) - 1);
    if (!error_is_ok(&err)) {
        arena_free(&arena);
        return err;
    }
    err = index_resolve(&index);
    if (!error_is_ok(&err)) {
        arena_free(&arena);
        return err;
    }

    bool found_main = false, found_expose = false, found_array = false, found_call = false;
    for (usize i = 0; i < index.entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&index.entities, Entity, i);
        if (e->kind == ENT_FUNCTION && string_equals_cstr(e->name, "main")) found_main = true;
        if (e->kind == ENT_FUNCTION && string_equals_cstr(e->name, "expose")) found_expose = true;
        if (e->kind == ENT_STRUCT && string_equals_cstr(e->name, "Array")) found_array = true;
    }
    for (usize i = 0; i < index.calls.count; ++i) {
        const CallSite *c = VEC_AT_CONST(&index.calls, CallSite, i);
        if (string_equals_cstr(c->name, "expose") && c->callee != PERSPECTA_NO_INDEX) {
            found_call = true;
        }
    }
    if (!found_main || !found_expose || !found_array || !found_call) {
        arena_free(&arena);
        return ERROR(ERR_INTERNAL, "self-test failed: example index/linking");
    }
    fputs("  [ok] index: main, expose, Array, and call link expose -> definition\n", out);

    bool found_step = false, found_line = false, found_conditional = false;
    for (usize i = 0; i < index.steps.count; ++i) {
        const FlowStep *s = VEC_AT_CONST(&index.steps, FlowStep, i);
        if (s->kind == STEP_CALL && s->call_index != PERSPECTA_NO_INDEX) {
            const CallSite *c = VEC_AT_CONST(&index.calls, CallSite, s->call_index);
            if (string_equals_cstr(c->name, "expose")) found_step = true;
        }
        if (string_equals_cstr(s->condition, "#ifdef _WIN32")) found_conditional = true;
    }
    for (usize i = 0; i < index.entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&index.entities, Entity, i);
        if (e->kind == ENT_FUNCTION && string_equals_cstr(e->name, "main")) {
            String first = index_source_line(&index, e->file_index, e->line_start);
            if (string_starts_with_cstr(first, "int main(")) found_line = true;
        }
    }
    if (!found_step || !found_line || !found_conditional) {
        arena_free(&arena);
        return ERROR(ERR_INTERNAL, "self-test failed: execution steps / source lines / conditions");
    }
    fputs("  [ok] steps: source order, aligned lines, and conditional compilation\n\n", out);

    RenderOptions opts = render_options_default();
    opts.root_label = "demo/array_expose.c";
    opts.show_source = true;
    opts.show_scopes = true;
    err = render_flow(out, &index, &opts);
    arena_free(&arena);
    return err;
}
