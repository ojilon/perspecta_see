#include "render.h"

#include "index.h"
#include "strview.h"
#include "types.h"
#include "vec.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define NO_INDEX PERSPECTA_NO_INDEX
#define NO_LINE (-1)

RenderOptions render_options_default(void) {
    RenderOptions opts = {
        "src",      /* root_label */
        "main",     /* entry */
        2,          /* depth */
        6,          /* max_steps */
        24,         /* max_lines */
        4,          /* max_children */
        NO_INDEX,   /* focus_entity */
        false,      /* show_source */
        false,      /* show_scopes */
        true,       /* show_data */
        true,       /* show_calls */
        false       /* show_all */
    };
    return opts;
}

static void print_str(FILE *out, String s) {
    if (s.length > 0 && s.data != NULL) {
        fprintf(out, "%.*s", (int)s.length, s.data);
    }
}

static void indent_to(FILE *out, usize depth) {
    for (usize i = 0; i < depth * 2; ++i) fputc(' ', out);
}

/* Prints a function header: name, location, and signature. */
static void print_entity_head(FILE *out, const Entity *e) {
    fprintf(out, "%.*s  %.*s:%d-%d\n",
            (int)e->name.length, e->name.data ? e->name.data : "?",
            (int)e->file_name.length, e->file_name.data ? e->file_name.data : "?",
            e->line_start, e->line_end);
    if (e->signature.length > 0) {
        fprintf(out, "  %.*s\n", (int)e->signature.length, e->signature.data);
    }
}

/* Prints real source lines with their original indentation and line numbers.
 * Keeping the source aligned is the point: annotations point at real code. */
static Error print_source_lines(FILE *out, const Index *index, usize entity_idx,
                                int from_line, int to_line, int marker_line) {
    if (index == NULL || entity_idx >= index->entities.count) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid entity for source view");
    }
    const Entity *e = VEC_AT_CONST(&index->entities, Entity, entity_idx);
    if (from_line < e->line_start) from_line = e->line_start;
    if (to_line > e->line_end) to_line = e->line_end;
    if (from_line > to_line) return ERROR_OK;

    for (int line = from_line; line <= to_line; ++line) {
        String src = index_source_line(index, e->file_index, line);
        fprintf(out, "%s%4d | ", line == marker_line ? ">" : " ", line);
        print_str(out, src);
        fputc('\n', out);
    }
    return ERROR_OK;
}

/* One execution step: source order, line number, kind, expression, data note. */
static void print_step_line(FILE *out, const FlowStep *step, usize number,
                            const char *marker, bool show_data, usize depth) {
    indent_to(out, depth);
    fprintf(out, "%s%2zu  L%-4d %-7s ", marker, number, step->line,
            index_step_kind_name(step->kind));
    print_str(out, step->text);
    if (step->condition.length > 0) {
        fputs("   [conditional: ", out);
        print_str(out, step->condition);
        fputc(']', out);
    }
    if (show_data && step->note.length > 0) {
        if (step->note.data != NULL && step->note.data[0] == '[') {
            fputs("   ", out);
            print_str(out, step->note);
        } else {
            fputs("   [", out);
            print_str(out, step->note);
            fputc(']', out);
        }
    }
    fputc('\n', out);
}

/* Reachable functions from an entry point, breadth-first over resolved calls. */
static Error reachable_order(Arena *arena, const Index *index, usize entry, Vec *order) {
    Error err = vec_init(order, arena, sizeof(usize), index->entities.count + 1);
    if (!error_is_ok(&err)) return err;
    bool *seen = (bool *)arena_alloc_zeroed(arena, index->entities.count + 1);
    usize *queue = (usize *)arena_alloc_zeroed(arena, (index->entities.count + 1) * sizeof(usize));
    if (seen == NULL || queue == NULL) return ERROR(ERR_OUT_OF_MEMORY, "could not allocate walk set");

    usize head = 0, tail = 0;
    if (entry != NO_INDEX) {
        queue[tail++] = entry;
        seen[entry] = true;
    }
    while (head < tail) {
        usize cur = queue[head++];
        err = vec_push(order, &cur, NULL);
        if (!error_is_ok(&err)) return err;
        for (usize i = 0; i < index->calls.count; ++i) {
            const CallSite *c = VEC_AT_CONST(&index->calls, CallSite, i);
            if (c->caller == cur && c->callee != NO_INDEX && !seen[c->callee]) {
                seen[c->callee] = true;
                queue[tail++] = c->callee;
            }
        }
    }
    return ERROR_OK;
}

Error render_inventory(FILE *out, const Index *index, const RenderOptions *opts_in) {
    if (out == NULL || index == NULL) return ERROR(ERR_INVALID_ARGUMENT, "invalid render_inventory arguments");
    RenderOptions opts = opts_in != NULL ? *opts_in : render_options_default();
    const char *entry_name = opts.entry != NULL ? opts.entry : "main";
    usize entry = index_find_function(index, entry_name);

    usize n_funcs = 0, n_calls = 0;
    for (usize i = 0; i < index->entities.count; ++i) {
        if (VEC_AT_CONST(&index->entities, Entity, i)->kind == ENT_FUNCTION) ++n_funcs;
    }
    n_calls = index->calls.count;

    fprintf(out, "perspecta inventory · %s\n", opts.root_label != NULL ? opts.root_label : "src");
    fprintf(out, "%zu files · %zu functions · %zu call sites\n\n",
            index->files.count, n_funcs, n_calls);

    Arena local = {0};
    Error err = arena_create(&local, 256 * 1024);
    if (!error_is_ok(&err)) return err;
    Vec order = {0};
    err = reachable_order(&local, index, entry, &order);
    if (!error_is_ok(&err)) { arena_free(&local); return err; }

    if (order.count > 0) {
        const Entity *e = VEC_AT_CONST(&index->entities, Entity, *VEC_AT(&order, usize, 0));
        fprintf(out, "Entry point: %.*s (%.*s:%d)\n\n",
                (int)e->name.length, e->name.data ? e->name.data : "?",
                (int)e->file_name.length, e->file_name.data ? e->file_name.data : "?",
                e->line_start);
        fputs("Reachable from entry (static call graph):\n", out);
        usize limit = opts.show_all ? order.count : (order.count < 24 ? order.count : 24);
        for (usize i = 0; i < limit; ++i) {
            usize idx = *VEC_AT(&order, usize, i);
            const Entity *ent = VEC_AT_CONST(&index->entities, Entity, idx);
            char loc[96], name[40];
            snprintf(loc, sizeof(loc), "%.*s:%d-%d",
                     (int)ent->file_name.length, ent->file_name.data ? ent->file_name.data : "?",
                     ent->line_start, ent->line_end);
            (void)string_copy_into(ent->name, name, sizeof(name));
            fprintf(out, "  %3zu  %-28s %-30s %3d calls\n",
                    i + 1, name, loc, ent->call_count);
        }

        /*Unreachable functions */
        usize unreachable = 0;
        for (usize i = 0; i < index -> entities.count; ++i) {
            const Entity *e = VEC_AT_CONST(&index->entities, Entity, i);

            if (e -> kind != ENT_FUNCTION) continue;
            bool reached = false;
            
            for ( usize k = 0; k < order.count; ++k){
                if (*VEC_AT(&order, usize, k) == i) {
                    reached = true;
                    break;
                }

                if (!reached) ++unreachable;
            }
        }

        if (unreachable > 0) {
            fprintf(out, "\nUnreachable from %s (%zu)\n", entry_name, unreachable);
            usize shown = 0;
            usize limit = opts.show_all ? unreachable : 12;

            for (usize i = 0; i < index->entities.count && shown < limit; ++i) {
                const Entity *e = VEC_AT_CONST(&index->entities, Entity, i);

                if (e ->kind != ENT_FUNCTION) continue;

                bool reached = false;
                for (usize k = 0; k< order.count; ++k) {
                    if (*VEC_AT(&order, usize, k) == i) {
                        reached = true;
                        break;
                    }

                    if (reached) continue;
                    fprintf(out, "  %.*s\n", (int)e->name.length, e->name.data ? e->name.data : "?");
                    ++shown;
                }

                if (shown < unreachable) {
                    fprintf(out, "   ... %zu more (--all to list)\n", unreachable - shown);
                }
            }
        }
        if (limit < order.count) {
            fprintf(out, "  ... %zu more reachable (--all to list)\n", order.count - limit);
        }
    } else {
        fputs("No entry function found. Use --entry <name> or browse with show/list.\n", out);
    }

    fprintf(out, "\nNext: perspecta flow %s  (execution tree)\n",
            opts.root_label != NULL ? opts.root_label : "<path>");
    fprintf(out, "      perspecta walk %s  (step through calls and data)\n",
            opts.root_label != NULL ? opts.root_label : "<path>");
    arena_free(&local);
    return ERROR_OK;
}

typedef struct {
    FILE *out;
    const Index *index;
    const RenderOptions *opts;
    bool *visited;
    usize nodes;
    usize node_cap;
} FlowCtx;

static Error flow_node(FlowCtx *ctx, usize entity_idx, usize depth);

static Error flow_children(FlowCtx *ctx, usize entity_idx, usize depth) {
    const Index *index = ctx->index;
    Vec children = {0};
    Error err = vec_init(&children, index->arena, sizeof(usize), 8);
    if (!error_is_ok(&err)) return err;

    for (usize i = 0; i < index->calls.count; ++i) {
        const CallSite *c = VEC_AT_CONST(&index->calls, CallSite, i);
        if (c->caller != entity_idx || c->callee == NO_INDEX) continue;
        bool found = false;
        for (usize k = 0; k < children.count; ++k) {
            if (*VEC_AT(&children, usize, k) == c->callee) { found = true; break; }
        }
        if (!found) {
            err = vec_push(&children, &c->callee, NULL);
            if (!error_is_ok(&err)) return err;
        }
    }

    if (children.count == 0) {
        indent_to(ctx->out, depth + 1);
        fputs("(no resolved calls)\n", ctx->out);
        return ERROR_OK;
    }

    usize max_depth = ctx->opts->show_all ? 16 : ctx->opts->depth;
    if (depth >= max_depth) {
        indent_to(ctx->out, depth + 1);
        fprintf(ctx->out, "... call depth %zu reached; use walk to continue\n", max_depth);
        return ERROR_OK;
    }

    usize child_limit = ctx->opts->show_all ? children.count :
                        (children.count < ctx->opts->max_children ? children.count : ctx->opts->max_children);
    for (usize k = 0; k < child_limit; ++k) {
        usize child = *VEC_AT(&children, usize, k);
        if (ctx->visited[child] || ctx->nodes >= ctx->node_cap) continue;
        indent_to(ctx->out, depth + 1);
        fputs("-> ", ctx->out);
        err = flow_node(ctx, child, depth + 1);
        if (!error_is_ok(&err)) return err;
    }
    if (child_limit < children.count) {
        indent_to(ctx->out, depth + 1);
        fprintf(ctx->out, "... %zu more callees (--all or walk)\n", children.count - child_limit);
    }
    return ERROR_OK;
}

static Error flow_node(FlowCtx *ctx, usize entity_idx, usize depth) {
    const Index *index = ctx->index;
    const RenderOptions *opts = ctx->opts;
    const Entity *e = VEC_AT_CONST(&index->entities, Entity, entity_idx);
    usize step_start = 0, step_count = 0;
    index_steps_for(index, entity_idx, &step_start, &step_count);

    ctx->nodes++;
    ctx->visited[entity_idx] = true;

    fprintf(ctx->out, "%.*s  %.*s:%d-%d  (%zu steps)\n",
            (int)e->name.length, e->name.data ? e->name.data : "?",
            (int)e->file_name.length, e->file_name.data ? e->file_name.data : "?",
            e->line_start, e->line_end, step_count);
    if (e->signature.length > 0) {
        indent_to(ctx->out, depth);
        fprintf(ctx->out, "  %.*s\n", (int)e->signature.length, e->signature.data);
    }

    if (opts->show_calls) {
        usize limit = opts->show_all ? step_count :
                      (step_count < opts->max_steps ? step_count : opts->max_steps);
        for (usize k = 0; k < limit; ++k) {
            const FlowStep *step = VEC_AT_CONST(&index->steps, FlowStep, step_start + k);
            print_step_line(ctx->out, step, k + 1, "  ", opts->show_data, depth);
        }
        if (limit < step_count) {
            indent_to(ctx->out, depth);
            fprintf(ctx->out, "  ... %zu more steps (walk to step through)\n", step_count - limit);
        }
    }

    if (opts->show_source) {
        indent_to(ctx->out, depth);
        fputs("  source:\n", ctx->out);
        int from = e->line_start;
        int to = from + 7 < e->line_end ? from + 7 : e->line_end;
        for (int line = from; line <= to; ++line) {
            indent_to(ctx->out, depth);
            String src = index_source_line(index, e->file_index, line);
            fprintf(ctx->out, "  %4d | ", line);
            print_str(ctx->out, src);
            fputc('\n', ctx->out);
        }
    }
    if (opts->show_scopes) {
        Error err = render_scope(ctx->out, index, entity_idx);
        if (!error_is_ok(&err)) return err;
    }
    return flow_children(ctx, entity_idx, depth);
}

Error render_flow(FILE *out, const Index *index, const RenderOptions *opts_in) {
    if (out == NULL || index == NULL) return ERROR(ERR_INVALID_ARGUMENT, "invalid render_flow arguments");
    RenderOptions opts = opts_in != NULL ? *opts_in : render_options_default();
    const char *entry_name = opts.entry != NULL ? opts.entry : "main";
    usize entry = index_find_function(index, entry_name);
    if (entry == NO_INDEX) {
        fprintf(out, "entry function not found: %s\n", entry_name);
        return ERROR(ERR_NOT_FOUND, "entry function not found");
    }

    fprintf(out, "perspecta flow · %s · entry: %.*s · depth %zu · up to %zu steps/function\n\n",
            opts.root_label != NULL ? opts.root_label : "src",
            (int)VEC_AT_CONST(&index->entities, Entity, entry)->name.length,
            VEC_AT_CONST(&index->entities, Entity, entry)->name.data,
            opts.show_all ? (usize)16 : opts.depth,
            opts.show_all ? (usize)64 : opts.max_steps);

    Arena local = {0};
    Error err = arena_create(&local, 256 * 1024);
    if (!error_is_ok(&err)) return err;
    bool *visited = (bool *)arena_alloc_zeroed(&local, index->entities.count + 1);
    if (visited == NULL) { arena_free(&local); return ERROR(ERR_OUT_OF_MEMORY, "could not allocate visit set"); }

    FlowCtx ctx = { out, index, &opts, visited, 0, opts.show_all ? 200 : 24 };
    err = flow_node(&ctx, entry, 0);
    if (!error_is_ok(&err)) { arena_free(&local); return err; }

    usize total_steps = 0, total_calls = 0;
    for (usize i = 0; i < index->entities.count; ++i) {
        if (VEC_AT_CONST(&index->entities, Entity, i)->kind == ENT_FUNCTION) {
            usize s, c;
            index_steps_for(index, i, &s, &c);
            total_steps += c;
        }
    }
    total_calls = index->calls.count;
    usize total_functions = 0;
    for (usize i = 0; i < index->entities.count; ++i) {
        if (VEC_AT_CONST(&index->entities, Entity, i)->kind == ENT_FUNCTION) ++total_functions;
    }
    fprintf(out, "\nShown %zu of %zu functions · %zu indexed steps · %zu call sites\n",
            ctx.nodes, total_functions, total_steps, total_calls);
    fputs("Static view: branches are possible paths, not an executed runtime trace.\n", out);
    fputs("Tip: perspecta walk <path> steps through this one call at a time.\n", out);
    arena_free(&local);
    return ERROR_OK;
}

Error render_source(FILE *out, const Index *index, usize entity_idx,
                    int center_line, int radius, bool whole) {
    if (out == NULL || index == NULL || entity_idx >= index->entities.count) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid render_source arguments");
    }
    const Entity *e = VEC_AT_CONST(&index->entities, Entity, entity_idx);
    if (whole) {
        return print_source_lines(out, index, entity_idx, e->line_start, e->line_end, NO_LINE);
    }
    if (center_line > 0 && (center_line < e->line_start || center_line > e->line_end)) {
        fprintf(out, "line %d is outside this entity (%d-%d)\n",
                center_line, e->line_start, e->line_end);
        return ERROR_OK;
    }
    int from = center_line > 0 ? center_line - radius : e->line_start;
    int to = center_line > 0 ? center_line + radius : e->line_start + radius * 2;
    return print_source_lines(out, index, entity_idx, from, to, center_line > 0 ? center_line : NO_LINE);
}

Error render_scope(FILE *out, const Index *index, usize entity_idx) {
    if (out == NULL || index == NULL || entity_idx >= index->entities.count) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid render_scope arguments");
    }
    const Entity *e = VEC_AT_CONST(&index->entities, Entity, entity_idx);
    if (e->scope_index == NO_INDEX || e->scope_index >= index->scopes.count) {
        fputs("  scope: (none)\n", out);
        return ERROR_OK;
    }
    const Scope *sc = VEC_AT_CONST(&index->scopes, Scope, e->scope_index);
    fputs("  scope:\n", out);
    int printed = 0;
    for (usize i = 0; i < sc->vars.count && printed < 40; ++i) {
        const ScopeVar *v = VEC_AT_CONST(&sc->vars, ScopeVar, i);
        char name[64], decl[64];
        (void)string_copy_into(v->name, name, sizeof(name));
        (void)string_copy_into(v->decl_type, decl, sizeof(decl));
        const char *where = (e->body_start != NO_INDEX && v->decl_token < e->body_start) ?
                            "param" : "local";
        fprintf(out, "    %-5s %-18s : %-20s [%-6s %2dr/%2dw]\n",
                where, name, decl, index_storage_name(v->storage), v->reads, v->writes);
        ++printed;
    }
    if (printed == 0) fputs("    (none)\n", out);
    if (printed < (int)sc->vars.count) {
        fprintf(out, "    ... %zu more variables\n", sc->vars.count - (usize)printed);
    }
    return ERROR_OK;
}

Error render_callers(FILE *out, const Index *index, usize entity_idx) {
    if (out == NULL || index == NULL || entity_idx >= index->entities.count) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid render_callers arguments");
    }
    fputs("  called by:\n", out);
    int printed = 0;
    for (usize i = 0; i < index->calls.count && printed < 12; ++i) {
        const CallSite *c = VEC_AT_CONST(&index->calls, CallSite, i);
        if (c->callee != entity_idx) continue;
        const Entity *caller = VEC_AT_CONST(&index->entities, Entity, c->caller);
        int count = 0;
        for (usize k = i; k < index->calls.count; ++k) {
            const CallSite *other = VEC_AT_CONST(&index->calls, CallSite, k);
            if (other->caller == c->caller && other->callee == entity_idx) ++count;
        }
        fprintf(out, "    %.*s  (%.*s:%d) x%d\n",
                (int)caller->name.length, caller->name.data ? caller->name.data : "?",
                (int)caller->file_name.length, caller->file_name.data ? caller->file_name.data : "?",
                c->line, count);
        ++printed;
        i += (usize)count > 0 ? (usize)count - 1 : 0;
    }
    if (printed == 0) fputs("    (entry point or unreachable in this index)\n", out);
    return ERROR_OK;
}

Error render_focus(FILE *out, const Index *index, usize entity_idx,
                   const RenderOptions *opts_in) {
    if (out == NULL || index == NULL || entity_idx >= index->entities.count) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid render_focus arguments");
    }
    RenderOptions opts = opts_in != NULL ? *opts_in : render_options_default();
    const Entity *e = VEC_AT_CONST(&index->entities, Entity, entity_idx);
    usize step_start = 0, step_count = 0;
    index_steps_for(index, entity_idx, &step_start, &step_count);

    fputs("function: ", out);
    print_entity_head(out, e);

    usize src_limit = opts.show_all ? (usize)(e->line_end - e->line_start + 1) : opts.max_lines;
    int src_end = e->line_start + (int)src_limit - 1;
    if (src_end > e->line_end) src_end = e->line_end;
    fprintf(out, "source (%d-%d of %d-%d):\n", e->line_start, src_end, e->line_start, e->line_end);
    Error err = print_source_lines(out, index, entity_idx, e->line_start, src_end, NO_LINE);
    if (!error_is_ok(&err)) return err;
    if (src_end < e->line_end) {
        fprintf(out, "  ... %d more lines (--all or `source` in walk)\n", e->line_end - src_end);
    }

    fputc('\n', out);
    err = render_scope(out, index, entity_idx);
    if (!error_is_ok(&err)) return err;

    fputc('\n', out);
    err = render_callers(out, index, entity_idx);
    if (!error_is_ok(&err)) return err;

    if (opts.show_calls) {
        fprintf(out, "\nexecution steps (%zu total, source order):\n", step_count);
        usize limit = opts.show_all ? step_count : (step_count < 32 ? step_count : 32);
        for (usize k = 0; k < limit; ++k) {
            const FlowStep *step = VEC_AT_CONST(&index->steps, FlowStep, step_start + k);
            print_step_line(out, step, k + 1, "  ", opts.show_data, 0);
        }
        if (limit < step_count) {
            fprintf(out, "  ... %zu more steps (--all or `perspecta walk`)\n", step_count - limit);
        }
    }
    return ERROR_OK;
}

Error render_frame(FILE *out, const Index *index, usize entity_idx,
                   usize step_cursor, const RenderOptions *opts) {
    if (out == NULL || index == NULL || entity_idx >= index->entities.count) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid render_frame arguments");
    }
    const Entity *e = VEC_AT_CONST(&index->entities, Entity, entity_idx);
    usize step_start = 0, step_count = 0;
    index_steps_for(index, entity_idx, &step_start, &step_count);
    bool has_cursor = (step_cursor != NO_INDEX && step_count > 0);
    if (has_cursor && step_cursor >= step_count) step_cursor = step_count - 1;

    const FlowStep *current = has_cursor ?
        VEC_AT_CONST(&index->steps, FlowStep, step_start + step_cursor) : NULL;
    int marker_line = current != NULL ? current->line : NO_LINE;

    if (current != NULL) {
        fprintf(out, "[step %zu/%zu] ", step_cursor + 1, step_count);
    } else {
        fputs("[overview] ", out);
    }
    print_entity_head(out, e);

    fputs("source:\n", out);
    Error err = render_source(out, index, entity_idx, marker_line, 5, false);
    if (!error_is_ok(&err)) return err;

    if (opts != NULL && opts->show_calls) {
        fputs("\nsteps around here:\n", out);
        usize from = has_cursor ? (step_cursor > 1 ? step_cursor - 2 : 0) : 0;
        usize to = step_start + from + 6 <= step_start + step_count ? from + 6 : step_count;
        for (usize k = from; k < to; ++k) {
            const FlowStep *step = VEC_AT_CONST(&index->steps, FlowStep, step_start + k);
            print_step_line(out, step, k + 1, has_cursor && k == step_cursor ? ">" : " ",
                            opts->show_data, 0);
        }
        if (to < step_count) {
            fprintf(out, "  ... %zu more steps\n", step_count - to);
        }
        if (current != NULL && current->condition.length > 0) {
            fputs("conditional here: ", out);
            print_str(out, current->condition);
            fputc('\n', out);
        }
        if (current != NULL && current->note.length > 0) {
            fputs("data here: ", out);
            print_str(out, current->note);
            fputc('\n', out);
        }
    }
    fputs("commands: next, into <step>, back, source, scope, data, callers, list, goto <name>, help, quit\n", out);
    return ERROR_OK;
}

Error render_summary(FILE *out, const Index *index, const char *root_label) {
    if (out == NULL || index == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid render_summary arguments");
    }
    usize lines = 0, bytes = 0, n_func = 0, n_struct = 0, n_macro = 0;
    for (usize i = 0; i < index->files.count; ++i) {
        const FileEntry *f = VEC_AT_CONST(&index->files, FileEntry, i);
        lines += f->lines;
        bytes += f->bytes;
        fprintf(out, "  %-42s %6zu lines %8zu bytes\n", f->path, f->lines, f->bytes);
    }
    for (usize i = 0; i < index->entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&index->entities, Entity, i);
        if (e->kind == ENT_FUNCTION) ++n_func;
        else if (e->kind == ENT_STRUCT || e->kind == ENT_ENUM) ++n_struct;
        else if (e->kind == ENT_MACRO) ++n_macro;
    }
    fprintf(out, "\n  root: %s | %zu files | %zu lines | %zu bytes | %zu functions | %zu structs | %zu macros | %zu calls\n",
            root_label != NULL ? root_label : "?", index->files.count, lines, bytes,
            n_func, n_struct, n_macro, index->calls.count);
    return ERROR_OK;
}

Error render_tokens(FILE *out, const Index *index, usize file_index, bool include_comments) {
    if (out == NULL || index == NULL || file_index >= index->files.count) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid render_tokens arguments");
    }
    const FileEntry *fe = VEC_AT_CONST(&index->files, FileEntry, file_index);
    fprintf(out, "tokens: %s (%zu tokens)\n", fe->path, fe->tokens.count);
    for (usize i = 0; i < fe->tokens.count; ++i) {
        const Token *t = VEC_AT_CONST(&fe->tokens, Token, i);
        if (t->kind == TOK_EOF) break;
        if (!include_comments && t->kind == TOK_COMMENT) continue;
        fprintf(out, "  %4d:%-3d  %-10s  %.*s\n", t->line, t->column,
                token_kind_name(t->kind),
                (int)t->text.length, t->text.data ? t->text.data : "");
    }
    return ERROR_OK;
}

static void json_string(FILE *out, String s) {
    fputc('"', out);
    for (usize i = 0; i < s.length && s.data != NULL; ++i) {
        unsigned char c = (unsigned char)s.data[i];
        switch (c) {
            case '\"':  fputs("\\\"", out); break;
            case '\\':  fputs("\\\\", out); break;
            case '\n':  fputs("\\n", out); break;
            case '\r':  fputs("\\r", out); break;
            case '\t':  fputs("\\t", out); break;
            default:
                if (c < 0x20) fprintf(out, "\\u%04x", c);
                else fputc(c, out);
        }
    }
    fputc('"', out);
}

Error render_json(FILE *out, const Index *index, const char *root_label) {
    if (out == NULL || index == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid render_json arguments");
    }
    fputs("{\n  \"tool\": \"perspecta_see\",\n  \"schema\": 2,\n  \"heuristic\": true,\n  \"root\": ", out);
    json_string(out, string_from_cstr(root_label != NULL ? root_label : ""));
    fputs(",\n  \"files\": [\n", out);
    for (usize i = 0; i < index->files.count; ++i) {
        const FileEntry *f = VEC_AT_CONST(&index->files, FileEntry, i);
        fputs("    { \"path\": ", out);
        json_string(out, string_from_cstr(f->path));
        fprintf(out, ", \"lines\": %zu, \"bytes\": %zu, \"tokens\": %zu }%s\n",
                f->lines, f->bytes, f->tokens.count,
                i + 1 < index->files.count ? "," : "");
    }
    fputs("  ],\n  \"entities\": [\n", out);
    for (usize i = 0; i < index->entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&index->entities, Entity, i);
        usize s = 0, steps = 0;
        index_steps_for(index, i, &s, &steps);
        fputs("    { \"kind\": ", out);
        json_string(out, string_from_cstr(index_entity_kind_name(e->kind)));
        fputs(", \"name\": ", out);
        json_string(out, e->name);
        fputs(", \"file\": ", out);
        json_string(out, string_from_cstr(e->path));
        fprintf(out, ", \"line\": %d, \"end_line\": %d, \"steps\": %zu }%s\n",
                e->line_start, e->line_end, steps,
                i + 1 < index->entities.count ? "," : "");
    }
    fputs("  ],\n  \"calls\": [\n", out);
    for (usize i = 0; i < index->calls.count; ++i) {
        const CallSite *c = VEC_AT_CONST(&index->calls, CallSite, i);
        const Entity *caller = VEC_AT_CONST(&index->entities, Entity, c->caller);
        fputs("    { \"caller\": ", out);
        json_string(out, caller->name);
        fputs(", \"callee\": ", out);
        json_string(out, c->name);
        fputs(", \"conversion\": ", out);
        json_string(out, c->conversion);
        fprintf(out, ", \"line\": %d, \"resolved\": %s, \"same_file\": %s }%s\n",
                c->line,
                c->callee != NO_INDEX ? "true" : "false",
                c->same_file ? "true" : "false",
                i + 1 < index->calls.count ? "," : "");
    }
    fputs("  ]\n}\n", out);
    return ERROR_OK;
}
