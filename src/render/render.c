#include "render.h"

#include "strview.h"

#include <stdio.h>
#include <string.h>

#define CARD_INNER 74
#define GROUP_INNER (CARD_INNER + 10)
#define NO_INDEX PERSPECTA_NO_INDEX

typedef struct {
    usize caller;
    String callee_name;
    usize callee;
    int count;
    int first_line;
    String first_arg;
    String first_bind;
    bool same_file;
    bool is_external;
} Wire;

RenderOptions render_options_default(void) {
    RenderOptions opts = {
        true,  /* show_calls */
        false, /* show_scopes */
        true,  /* show_defs */
        false, /* show_all */
        48,    /* max_regions */
        NO_INDEX,
        "src"
    };
    return opts;
}

/* Repeats a UTF-8 character (1 display column) `count` times. */
static void repeat(FILE *out, const char *utf8, int count) {
    usize len = strlen(utf8);
    for (int i = 0; i < count; ++i) {
        fwrite(utf8, 1, len, out);
    }
}

static void pad_print(FILE *out, const char *text, usize width) {
    usize len = strlen(text);
    bool truncated = len > width;
    if (truncated) {
        len = width > 3 ? width - 3 : width;
    }
    if (len > 0) {
        fwrite(text, 1, len, out);
    }
    if (truncated) {
        fputs("...", out);
        len += 3;
    }
    for (usize i = len; i < width; ++i) {
        fputs(" ", out);
    }
}

static void card_line(FILE *out, const char *content) {
    fputs("┊  ║ ", out);
    pad_print(out, content, CARD_INNER);
    fputs(" ║  ┊\n", out);
}

static void card_top(FILE *out, const char *marker, const char *title, const char *loc) {
    char head[160];
    int head_len = snprintf(head, sizeof(head), "%s%s", marker, title);
    if (head_len < 0) head_len = 0;
    usize hlen = (usize)head_len;
    usize llen = strlen(loc);
    usize pad = 1;
    if (hlen + 1 + llen < CARD_INNER) {
        pad = CARD_INNER - hlen - 1 - llen;
    } else if (hlen > CARD_INNER - llen - 4) {
        hlen = CARD_INNER > llen + 4 ? CARD_INNER - llen - 4 : 1;
        pad = CARD_INNER - hlen - 1 - llen;
    }
    fputs("┊  ╔═ ", out);
    fwrite(head, 1, hlen, out);
    repeat(out, " ", (int)pad);
    fputs(" ", out);
    fputs(loc, out);
    fputs(" ═╗  ┊\n", out);
}

static void card_bottom(FILE *out) {
    fputs("┊  ╚", out);
    repeat(out, "═", CARD_INNER + 4);
    fputs("╝  ┊\n", out);
}

static void group_top(FILE *out, String group) {
    usize glen = group.length;
    if (glen > 32) glen = 32;
    int left = (int)((GROUP_INNER - glen - 2) / 2);
    int right = (int)GROUP_INNER - left - (int)glen - 2;
    fputs("┌", out);
    repeat(out, "┄", left);
    fputs(" ", out);
    if (group.data != NULL) {
        fwrite(group.data, 1, glen, out);
    }
    fputs(" ", out);
    repeat(out, "┄", right);
    fputs("┐\n", out);
}

static void group_bottom(FILE *out) {
    fputs("└", out);
    repeat(out, "┄", GROUP_INNER);
    fputs("┘\n", out);
}

static bool is_renderable(const Entity *e) {
    return e->kind == ENT_FUNCTION || e->kind == ENT_STRUCT ||
           e->kind == ENT_ENUM || e->kind == ENT_VARIABLE;
}

static bool string_less(String a, String b) {
    usize n = a.length < b.length ? a.length : b.length;
    for (usize i = 0; i < n; ++i) {
        if (a.data[i] != b.data[i]) return a.data[i] < b.data[i];
    }
    return a.length < b.length;
}

static usize find_focus(const Index *index, usize requested) {
    if (requested < index->entities.count) return requested;
    for (usize i = 0; i < index->entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&index->entities, Entity, i);
        if (e->kind == ENT_FUNCTION && string_equals_cstr(e->name, "main")) return i;
    }
    for (usize i = 0; i < index->entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&index->entities, Entity, i);
        if (e->kind == ENT_FUNCTION) return i;
    }
    for (usize i = 0; i < index->entities.count; ++i) {
        if (is_renderable(VEC_AT_CONST(&index->entities, Entity, i))) return i;
    }
    return NO_INDEX;
}

static void mark_linked(const Index *index, usize focus, bool *linked) {
    if (focus == NO_INDEX) return;
    for (usize i = 0; i < index->calls.count; ++i) {
        const CallSite *c = VEC_AT_CONST(&index->calls, CallSite, i);
        if (c->caller == focus && c->callee != NO_INDEX) linked[c->callee] = true;
        if (c->callee == focus) linked[c->caller] = true;
    }
}

/* Flow order: focus first, then its callees breadth-first, then remaining
 * entities grouped by directory and source line. */
static Error build_order(Arena *arena, const Index *index, usize focus,
                         bool *linked, bool shallow, Vec *order) {
    Error err = vec_init(order, arena, sizeof(usize), index->entities.count + 1);
    if (!error_is_ok(&err)) return err;
    bool *visited = (bool *)arena_alloc_zeroed(arena, index->entities.count + 1);
    if (visited == NULL) return ERROR(ERR_OUT_OF_MEMORY, "could not allocate visit set");

    usize *queue = (usize *)arena_alloc_zeroed(arena, (index->entities.count + 1) * sizeof(usize));
    if (queue == NULL) return ERROR(ERR_OUT_OF_MEMORY, "could not allocate BFS queue");

    usize head = 0, tail = 0;
    if (focus != NO_INDEX) {
        queue[tail++] = focus;
        visited[focus] = true;
    }
    while (head < tail) {
        usize cur = queue[head++];
        if (cur < index->entities.count &&
            is_renderable(VEC_AT_CONST(&index->entities, Entity, cur))) {
            (void)vec_push(order, &cur, NULL);
        }
        if (shallow && cur != focus) continue; /* focused view: direct callees only */
        for (usize i = 0; i < index->calls.count; ++i) {
            const CallSite *c = VEC_AT_CONST(&index->calls, CallSite, i);
            if (c->caller == cur && c->callee != NO_INDEX && !visited[c->callee]) {
                visited[c->callee] = true;
                queue[tail++] = c->callee;
            }
            if (shallow && c->callee == focus && !visited[c->caller]) {
                visited[c->caller] = true;
                queue[tail++] = c->caller;
            }
        }
    }

    /* Remaining entities sorted by (group, file name, line). */
    if (shallow) {
        return ERROR_OK;
    }
    usize *rest = (usize *)arena_alloc_zeroed(arena, (index->entities.count + 1) * sizeof(usize));
    if (rest == NULL) return ERROR(ERR_OUT_OF_MEMORY, "could not allocate sort buffer");
    usize rest_count = 0;
    for (usize i = 0; i < index->entities.count; ++i) {
        if (!visited[i] && is_renderable(VEC_AT_CONST(&index->entities, Entity, i))) {
            rest[rest_count++] = i;
        }
    }
    for (usize a = 1; a < rest_count; ++a) {
        usize cur = rest[a];
        const Entity *ec = VEC_AT_CONST(&index->entities, Entity, cur);
        usize b = a;
        while (b > 0) {
            const Entity *ep = VEC_AT_CONST(&index->entities, Entity, rest[b - 1]);
            bool greater = string_less(ep->group, ec->group) ||
                           (string_equals(ep->group, ec->group) &&
                            (string_less(ep->file_name, ec->file_name) ||
                             (string_equals(ep->file_name, ec->file_name) &&
                              ep->line_start > ec->line_start)));
            if (!greater) break;
            rest[b] = rest[b - 1];
            --b;
        }
        rest[b] = cur;
    }
    for (usize i = 0; i < rest_count; ++i) {
        (void)vec_push(order, &rest[i], NULL);
    }
    (void)linked;
    return ERROR_OK;
}

static void print_scope_line(FILE *out, const Index *index, usize entity_idx,
                             bool params, bool detailed) {
    const Entity *e = VEC_AT_CONST(&index->entities, Entity, entity_idx);
    if (e->scope_index != NO_INDEX && detailed) {
        const Scope *sc = VEC_AT_CONST(&index->scopes, Scope, e->scope_index);
        int printed = 0;
        for (usize i = 0; i < sc->vars.count && printed < 12; ++i) {
            const ScopeVar *v = VEC_AT_CONST(&sc->vars, ScopeVar, i);
            bool is_param = v->decl_token < e->body_start;
            if (is_param != params) continue;
            char line[200];
            snprintf(line, sizeof(line), "%s%.*s:%.*s [%s %dr/%dw]",
                     printed == 0 ? (params ? "├─ params: " : "├─ locals: ") : "│          ",
                     (int)v->name.length, v->name.data ? v->name.data : "?",
                     (int)v->decl_type.length, v->decl_type.data ? v->decl_type.data : "",
                     index_storage_name(v->storage), v->reads, v->writes);
            card_line(out, line);
            ++printed;
        }
        if (printed == 0) {
            card_line(out, params ? "├─ params: (none)" : "├─ locals: (none)");
        }
        return;
    }
    char line[400];
    line[0] = '\0';
    usize used = 0;
    if (e->scope_index != NO_INDEX) {
        const Scope *sc = VEC_AT_CONST(&index->scopes, Scope, e->scope_index);
        for (usize i = 0; i < sc->vars.count; ++i) {
            const ScopeVar *v = VEC_AT_CONST(&sc->vars, ScopeVar, i);
            bool is_param = v->decl_token < e->body_start;
            if (is_param != params) continue;
            char piece[100];
            int n;
            if (detailed) {
                n = snprintf(piece, sizeof(piece), "%.*s:%.*s [%s %dr/%dw]",
                             (int)v->name.length, v->name.data ? v->name.data : "?",
                             (int)v->decl_type.length, v->decl_type.data ? v->decl_type.data : "",
                             index_storage_name(v->storage), v->reads, v->writes);
            } else {
                n = snprintf(piece, sizeof(piece), "%.*s [%s]",
                             (int)v->name.length, v->name.data ? v->name.data : "?",
                             index_storage_name(v->storage));
            }
            if (n <= 0) continue;
            if (used > 0 && used + 2 < sizeof(line)) {
                line[used++] = ',';
                line[used++] = ' ';
            }
            usize chunk = (usize)n;
            if (used + chunk >= sizeof(line)) chunk = sizeof(line) - used - 1;
            memcpy(line + used, piece, chunk);
            used += chunk;
            line[used] = '\0';
        }
    }
    char heading[100];
    snprintf(heading, sizeof(heading), "%s: %s", params ? "├─ params" : "├─ locals",
             used == 0 ? "(none)" : "");
    char full[500];
    snprintf(full, sizeof(full), "%s%s", heading, line);
    card_line(out, full);
}

static void print_calls_line(FILE *out, const Index *index, usize entity_idx) {
    char line[400];
    usize used = 0;
    int sys_count = 0;
    line[0] = '\0';
    for (usize i = 0; i < index->calls.count; ++i) {
        const CallSite *c = VEC_AT_CONST(&index->calls, CallSite, i);
        if (c->caller != entity_idx) continue;
        if (c->is_external) { ++sys_count; continue; }
        char piece[96];
        int n = snprintf(piece, sizeof(piece), "%.*s(L%d)",
                         (int)c->name.length, c->name.data ? c->name.data : "?", c->line);
        if (n <= 0) continue;
        if (used > 0 && used + 2 < sizeof(line)) {
            line[used++] = ',';
            line[used++] = ' ';
        }
        usize chunk = (usize)n;
        if (used + chunk >= sizeof(line)) chunk = sizeof(line) - used - 1;
        memcpy(line + used, piece, chunk);
        used += chunk;
        line[used] = '\0';
    }
    char full[460];
    snprintf(full, sizeof(full), "└─ calls: %s%s%s",
             used == 0 && sys_count == 0 ? "(none)" : line,
             used > 0 && sys_count > 0 ? ", " : "",
             sys_count > 0 ? "[+ext]" : "");
    card_line(out, full);
}

static void print_card(FILE *out, const Index *index, usize entity_idx,
                       bool is_focus, bool is_linked, bool detailed) {
    const Entity *e = VEC_AT_CONST(&index->entities, Entity, entity_idx);
    char marker[32];
    if (is_focus) {
        snprintf(marker, sizeof(marker), "[CURRENT] ");
    } else if (is_linked) {
        snprintf(marker, sizeof(marker), "[LINKED] ");
    } else if (e->kind == ENT_STRUCT) {
        snprintf(marker, sizeof(marker), "[STRUCT] ");
    } else if (e->kind == ENT_ENUM) {
        snprintf(marker, sizeof(marker), "[ENUM] ");
    } else if (e->kind == ENT_VARIABLE) {
        snprintf(marker, sizeof(marker), "[DATA] ");
    } else {
        marker[0] = '\0';
    }
    char loc[128];
    snprintf(loc, sizeof(loc), "%.*s:%d-%d",
             (int)e->file_name.length, e->file_name.data ? e->file_name.data : "?",
             e->line_start, e->line_end);
    char title[160];
    if (e->kind == ENT_STRUCT || e->kind == ENT_ENUM) {
        int fields = 0;
        if (e->scope_index != NO_INDEX) {
            fields = (int)VEC_AT_CONST(&index->scopes, Scope, e->scope_index)->vars.count;
        }
        snprintf(title, sizeof(title), "%.*s %.*s  {%d fields}",
                 (int)e->signature.length, e->signature.data ? e->signature.data : "struct",
                 (int)e->name.length, e->name.data ? e->name.data : "", fields);
    } else if (e->kind == ENT_VARIABLE) {
        snprintf(title, sizeof(title), "%.*s",
                 (int)e->signature.length, e->signature.data ? e->signature.data : e->name.data);
    } else {
        snprintf(title, sizeof(title), "%.*s",
                 (int)e->signature.length, e->signature.data ? e->signature.data : e->name.data);
    }
    card_top(out, marker, title, loc);
    if (e->kind == ENT_FUNCTION) {
        print_scope_line(out, index, entity_idx, true, detailed);
        print_scope_line(out, index, entity_idx, false, detailed);
        print_calls_line(out, index, entity_idx);
    } else if (e->kind == ENT_STRUCT || e->kind == ENT_ENUM) {
        if (e->scope_index != NO_INDEX) {
            const Scope *sc = VEC_AT_CONST(&index->scopes, Scope, e->scope_index);
            char fields[400];
            fields[0] = '\0';
            usize used = 0;
            for (usize i = 0; i < sc->vars.count; ++i) {
                const ScopeVar *v = VEC_AT_CONST(&sc->vars, ScopeVar, i);
                char piece[96];
                int n = snprintf(piece, sizeof(piece), "%.*s:%.*s",
                                 (int)v->name.length, v->name.data ? v->name.data : "?",
                                 (int)v->decl_type.length, v->decl_type.data ? v->decl_type.data : "");
                if (n <= 0) continue;
                if (used > 0 && used + 2 < sizeof(fields)) {
                    fields[used++] = ',';
                    fields[used++] = ' ';
                }
                usize chunk = (usize)n;
                if (used + chunk >= sizeof(fields)) chunk = sizeof(fields) - used - 1;
                memcpy(fields + used, piece, chunk);
                used += chunk;
                fields[used] = '\0';
            }
            char line[440];
            snprintf(line, sizeof(line), "└─ fields: %s", used == 0 ? "(none)" : fields);
            card_line(out, line);
        }
    } else if (e->kind == ENT_VARIABLE) {
        card_line(out, "└─ global storage");
    }
    card_bottom(out);
}

static void print_focus_wires(FILE *out, const Index *index, usize focus) {
    int printed = 0;
    for (usize i = 0; i < index->calls.count && printed < 8; ++i) {
        const CallSite *c = VEC_AT_CONST(&index->calls, CallSite, i);
        if (c->caller != focus) continue;
        const char *arrow = c->is_external ? "····>" : (c->same_file ? "──>" : "══>");
        char line[300];
        snprintf(line, sizeof(line), "    %s L%-4d %s %.*s   %.*s",
                 printed == 0 ? "├" : "│",
                 c->line, arrow,
                 (int)c->name.length, c->name.data ? c->name.data : "?",
                 (int)c->bind.length, c->bind.data ? c->bind.data : "");
        fputs("┊  ", out);
        pad_print(out, line, CARD_INNER + 4);
        fputs("  ┊\n", out);
        ++printed;
    }
}

static Error build_wires(Arena *arena, const Index *index, Vec *wires) {
    Error err = vec_init(wires, arena, sizeof(Wire), 32);
    if (!error_is_ok(&err)) return err;
    for (usize i = 0; i < index->calls.count; ++i) {
        const CallSite *c = VEC_AT_CONST(&index->calls, CallSite, i);
        String callee_name = c->name;
        if (c->callee != NO_INDEX) {
            const Entity *e = VEC_AT_CONST(&index->entities, Entity, c->callee);
            callee_name = e->name;
        }
        Wire *found = NULL;
        for (usize w = 0; w < wires->count; ++w) {
            Wire *cand = VEC_AT(wires, Wire, w);
            if (cand->caller == c->caller && string_equals(cand->callee_name, callee_name)) {
                found = cand;
                break;
            }
        }
        if (found != NULL) {
            found->count++;
        } else {
            Wire w = { c->caller, callee_name, c->callee, 1, c->line,
                       c->arg, c->bind, c->same_file, c->is_external };
            err = vec_push(wires, &w, NULL);
            if (!error_is_ok(&err)) return err;
        }
    }
    return ERROR_OK;
}

static Error print_wires(FILE *out, const Index *index, bool only_focus,
                         usize focus, bool show_all) {
    Arena local = {0};
    Error err = arena_create(&local, 512 * 1024);
    if (!error_is_ok(&err)) return err;
    Vec wires = {0};
    err = build_wires(&local, index, &wires);
    if (!error_is_ok(&err)) {
        arena_free(&local);
        return err;
    }

    int printed = 0;
    int limit = show_all ? (int)wires.count : 40;
    int passes = only_focus ? 1 : 2;
    for (int pass = 0; pass < passes && printed < limit; ++pass) {
      for (usize i = 0; i < wires.count && printed < limit; ++i) {
        const Wire *w = VEC_AT_CONST(&wires, Wire, i);
        if (only_focus) {
            if (w->caller != focus && w->callee != focus) continue;
        } else if ((pass == 0) != (w->caller == focus)) {
            continue;
        }
        const Entity *caller_e = VEC_AT_CONST(&index->entities, Entity, w->caller);
        const char *arrow = w->is_external ? "····>" : (w->same_file ? "──>" : "══>");
        char name_a[80], name_b[80];
        (void)string_copy_into(caller_e->name, name_a, sizeof(name_a));
        (void)string_copy_into(w->callee_name, name_b, sizeof(name_b));
        char note[160];
        if (w->first_arg.length > 0) {
            snprintf(note, sizeof(note), "L%d  %.*s", w->first_line,
                     (int)w->first_bind.length, w->first_bind.data ? w->first_bind.data : "");
        } else {
            snprintf(note, sizeof(note), "L%d", w->first_line);
        }
        fprintf(out, "  │ [%s] %s [%s]  x%-2d  %s\n", name_a, arrow, name_b, w->count, note);
        ++printed;
      }
    }
    if (printed == 0) {
        fputs("  │ (no call sites)\n", out);
    } else if (!only_focus && (int)wires.count > limit) {
        fprintf(out, "  │ ... %zu more wires (use --all)\n", wires.count - (usize)limit);
    }
    arena_free(&local);
    return ERROR_OK;
}

static void print_defs(FILE *out, const Index *index, bool show_all) {
    int printed = 0;
    fputs("  │ INCLUDES:\n", out);
    for (usize i = 0; i < index->entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&index->entities, Entity, i);
        if (e->kind != ENT_INCLUDE) continue;
        if (!show_all && printed >= 12) { fputs("  │   ... (use --all for more)\n", out); break; }
        char name[96], target[96];
        (void)string_copy_into(e->file_name, name, sizeof(name));
        (void)string_copy_into(e->name, target, sizeof(target));
        const char *status = e->link_file != NO_INDEX ? "local" : "external";
        fprintf(out, "  │   %.*s:%d  ──>  %s  [%s]\n",
                (int)e->file_name.length, e->file_name.data ? e->file_name.data : "",
                e->line_start, target, status);
        (void)name;
        ++printed;
    }
    fputs("  │ MACROS:\n", out);
    printed = 0;
    for (usize i = 0; i < index->entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&index->entities, Entity, i);
        if (e->kind != ENT_MACRO) continue;
        if (!show_all && printed >= 12) { fputs("  │   ... (use --all for more)\n", out); break; }
        fprintf(out, "  │   #define %.*s %.*s   (%.*s:%d)\n",
                (int)e->name.length, e->name.data ? e->name.data : "?",
                (int)e->signature.length, e->signature.data ? e->signature.data : "",
                (int)e->file_name.length, e->file_name.data ? e->file_name.data : "",
                e->line_start);
        ++printed;
    }
}

Error render_map(FILE *out, const Index *index, const RenderOptions *opts_in) {
    if (out == NULL || index == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid render_map arguments");
    }
    RenderOptions opts = opts_in != NULL ? *opts_in : render_options_default();
    Arena local = {0};
    (void)arena_create(&local, 256 * 1024);

    usize n_func = 0, n_struct = 0, n_macro = 0, n_include = 0, n_proto = 0;
    for (usize i = 0; i < index->entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&index->entities, Entity, i);
        if (e->kind == ENT_FUNCTION) ++n_func;
        else if (e->kind == ENT_STRUCT || e->kind == ENT_ENUM) ++n_struct;
        else if (e->kind == ENT_MACRO) ++n_macro;
        else if (e->kind == ENT_INCLUDE) ++n_include;
        else if (e->kind == ENT_PROTOTYPE) ++n_proto;
    }

    repeat(out, "╔", GROUP_INNER + 2);
    fputc('\n', out);
    char banner[300];
    snprintf(banner, sizeof(banner), "perspecta_see  ·  STRUCTURAL MAP  ·  root: %s",
             opts.root_label != NULL ? opts.root_label : "src");
    fputs("║  ", out);
    pad_print(out, banner, GROUP_INNER - 2);
    fputs("║\n", out);
    snprintf(banner, sizeof(banner),
             "%zu files · %zu fn · %zu struct · %zu proto · %zu macro · %zu incl · %zu calls",
             index->files.count, n_func, n_struct, n_proto, n_macro, n_include, index->calls.count);
    fputs("║  ", out);
    pad_print(out, banner, GROUP_INNER - 2);
    fputs("║\n", out);
    repeat(out, "╚", GROUP_INNER + 2);
    fputc('\n', out);
    fputs("  LEGEND  [CURRENT] focused region   [LINKED] connected   ──> same file   ══> cross file   ··> external\n", out);
    fputs("          storage: [ptr] pointer   [copy] by-value struct   [array]   [scalar]   xN bundled calls\n", out);
    fputs("\n", out);

    bool explicit_focus = (opts.focus_entity != NO_INDEX);
    usize focus = find_focus(index, opts.focus_entity);
    bool *linked = (bool *)arena_alloc_zeroed(&local, index->entities.count + 1);
    if (focus != NO_INDEX && linked != NULL) {
        mark_linked(index, focus, linked);
    }
    Vec order = {0};
    Error err = build_order(&local, index, focus, linked, explicit_focus, &order);
    if (!error_is_ok(&err)) {
        arena_free(&local);
        return err;
    }

    usize limit = opts.show_all ? order.count :
                  (order.count < opts.max_regions ? order.count : opts.max_regions);
    bool detailed = opts.show_scopes || focus != NO_INDEX;

    /* Emit one dashed folder frame per distinct group, in flow order. */
    for (usize gi = 0; gi < limit; ++gi) {
        usize idx = *VEC_AT(&order, usize, gi);
        const Entity *e = VEC_AT_CONST(&index->entities, Entity, idx);
        bool emitted = false;
        for (usize gj = 0; gj < gi; ++gj) {
            usize prev = *VEC_AT(&order, usize, gj);
            const Entity *pe = VEC_AT_CONST(&index->entities, Entity, prev);
            if (string_equals(pe->group, e->group)) { emitted = true; break; }
        }
        if (emitted) continue;
        group_top(out, e->group);
        for (usize k = 0; k < limit; ++k) {
            usize item = *VEC_AT(&order, usize, k);
            const Entity *ke = VEC_AT_CONST(&index->entities, Entity, item);
            if (!string_equals(ke->group, e->group)) continue;
            bool is_focus = (item == focus);
            bool is_linked = linked != NULL && linked[item];
            print_card(out, index, item, is_focus, is_linked, detailed);
            if (is_focus && opts.show_calls) {
                print_focus_wires(out, index, focus);
            }
        }
        group_bottom(out);
    }
    if (limit < order.count) {
        fprintf(out, "  ... %zu more regions (use --all or show --region <name>)\n",
                order.count - limit);
    }
    fputs("\n", out);

    if (opts.show_calls) {
        fputs("┌─ CALL WIRING  (xN = bundled call sites; first argument -> first parameter)\n", out);
        err = print_wires(out, index, explicit_focus, focus, opts.show_all);
        if (!error_is_ok(&err)) {
            arena_free(&local);
            return err;
        }
        fputs("└\n\n", out);
    }
    if (opts.show_defs && (!explicit_focus || opts.show_all)) {
        fputs("┌─ INCLUDES / MACROS\n", out);
        print_defs(out, index, opts.show_all);
        fputs("└\n", out);
    }

    arena_free(&local);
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

Error render_region(FILE *out, const Index *index, usize entity_idx,
                    const RenderOptions *opts_in) {
    if (out == NULL || index == NULL || entity_idx >= index->entities.count) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid render_region arguments");
    }
    RenderOptions opts = opts_in != NULL ? *opts_in : render_options_default();
    opts.focus_entity = entity_idx;
    opts.show_scopes = true;
    return render_map(out, index, &opts);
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
            case '"':  fputs("\\\"", out); break;
            case '\\': fputs("\\\\", out); break;
            case '\n': fputs("\\n", out); break;
            case '\r': fputs("\\r", out); break;
            case '\t': fputs("\\t", out); break;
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
    fputs("{\n  \"tool\": \"perspecta_see\",\n  \"heuristic\": true,\n  \"root\": ", out);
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
        fputs("    { \"kind\": ", out);
        json_string(out, string_from_cstr(index_entity_kind_name(e->kind)));
        fputs(", \"name\": ", out);
        json_string(out, e->name);
        fputs(", \"file\": ", out);
        json_string(out, string_from_cstr(e->path));
        fprintf(out, ", \"line\": %d, \"end_line\": %d }%s\n",
                e->line_start, e->line_end, i + 1 < index->entities.count ? "," : "");
    }
    fputs("  ],\n  \"calls\": [\n", out);
    for (usize i = 0; i < index->calls.count; ++i) {
        const CallSite *c = VEC_AT_CONST(&index->calls, CallSite, i);
        const Entity *caller = VEC_AT_CONST(&index->entities, Entity, c->caller);
        fputs("    { \"caller\": ", out);
        json_string(out, caller->name);
        fputs(", \"callee\": ", out);
        json_string(out, c->name);
        fprintf(out, ", \"line\": %d, \"resolved\": %s, \"same_file\": %s }%s\n",
                c->line,
                c->callee != NO_INDEX ? "true" : "false",
                c->same_file ? "true" : "false",
                i + 1 < index->calls.count ? "," : "");
    }
    fputs("  ]\n}\n", out);
    return ERROR_OK;
}
