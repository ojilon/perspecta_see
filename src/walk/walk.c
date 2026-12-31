#include "walk.h"

#include "strview.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define NO_INDEX PERSPECTA_NO_INDEX
#define NO_LINE (-1)
#define LINE_BUFFER 256

typedef struct {
    const Index *index;
    FILE *out;
    Arena scratch;
    Vec stack;    /* usize: entity indices, entry first */
    Vec cursors;  /* usize: current step per frame, NO_INDEX = overview */
    RenderOptions opts;
} Walk;

static usize current_entity(const Walk *w) {
    if (w->stack.count == 0) return NO_INDEX;
    return *VEC_AT_CONST(&w->stack, usize, w->stack.count - 1);
}

static usize *current_cursor(Walk *w) {
    if (w->cursors.count == 0) return NULL;
    return VEC_AT(&w->cursors, usize, w->cursors.count - 1);
}

static void print_help(FILE *out) {
    fputs("commands:\n"
          "  next (n)          advance one execution step\n"
          "  prev (p)          go back one step\n"
          "  into <step>       enter the function called at step <step> (default: current)\n"
          "  back (b)          return to the calling function\n"
          "  source [line]     show aligned source (all, or around <line>)\n"
          "  scope             show parameters and locals with storage and reads/writes\n"
          "  data              show argument -> parameter notes for every call here\n"
          "  callers           show who calls this function\n"
          "  list [text]       list functions (optionally filtered)\n"
          "  goto <name>       jump to a function by name\n"
          "  where             show the current call stack\n"
          "  help / quit       this list / leave\n", out);
}

static void print_str(FILE *out, String s) {
    if (s.length > 0 && s.data != NULL) {
        fprintf(out, "%.*s", (int)s.length, s.data);
    }
}

static void print_where(Walk *w) {
    fputs("call stack:\n", w->out);
    for (usize i = 0; i < w->stack.count; ++i) {
        usize ent = *VEC_AT_CONST(&w->stack, usize, i);
        const Entity *e = VEC_AT_CONST(&w->index->entities, Entity, ent);
        fprintf(w->out, "  %zu: %.*s (%.*s:%d)\n", i + 1,
                (int)e->name.length, e->name.data ? e->name.data : "?",
                (int)e->file_name.length, e->file_name.data ? e->file_name.data : "?",
                e->line_start);
    }
}

static Error render_current(Walk *w) {
    return render_frame(w->out, w->index, current_entity(w),
                        current_cursor(w) != NULL ? *current_cursor(w) : NO_INDEX,
                        &w->opts);
}

static Error push_function(Walk *w, usize entity_idx) {
    Error err = vec_push(&w->stack, &entity_idx, NULL);
    if (!error_is_ok(&err)) return err;
    usize start = NO_INDEX;
    return vec_push(&w->cursors, &start, NULL);
}

static Error list_functions(Walk *w, const char *filter) {
    int printed = 0;
    for (usize i = 0; i < w->index->entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&w->index->entities, Entity, i);
        if (e->kind != ENT_FUNCTION) continue;
        if (filter != NULL && filter[0] != '\0') {
            /* Substring match, case-insensitive. */
            bool match = false;
            String name = e->name;
            usize flen = strlen(filter);
            for (usize k = 0; k + flen <= name.length && name.data != NULL; ++k) {
                bool ok = true;
                for (usize j = 0; j < flen; ++j) {
                    if (tolower((unsigned char)name.data[k + j]) !=
                        tolower((unsigned char)filter[j])) { ok = false; break; }
                }
                if (ok) { match = true; break; }
            }
            if (!match) continue;
        }
        fprintf(w->out, "  %-28.*s %.*s:%d\n",
                (int)e->name.length, e->name.data != NULL ? e->name.data : "?",
                (int)e->file_name.length, e->file_name.data ? e->file_name.data : "?",
                e->line_start);
        ++printed;
        if (printed >= 30 && filter == NULL) {
            fputs("  ... use 'list <text>' to filter\n", w->out);
            break;
        }
    }
    if (printed == 0) fputs("  (no matching functions)\n", w->out);
    return ERROR_OK;
}

static Error show_data(Walk *w) {
    usize ent = current_entity(w);
    usize start = 0, count = 0;
    index_steps_for(w->index, ent, &start, &count);
    int printed = 0;
    for (usize k = 0; k < count && printed < 24; ++k) {
        const FlowStep *s = VEC_AT_CONST(&w->index->steps, FlowStep, start + k);
        if (s->kind != STEP_CALL) continue;
        fprintf(w->out, "  L%-4d ", s->line);
        print_str(w->out, s->text);
        if (s->condition.length > 0) {
            fputs("   [conditional: ", w->out);
            print_str(w->out, s->condition);
            fputc(']', w->out);
        }
        if (s->note.length > 0) {
            if (s->note.data != NULL && s->note.data[0] == '[') {
                fputs("   ", w->out);
                print_str(w->out, s->note);
            } else {
                fputs("   [", w->out);
                print_str(w->out, s->note);
                fputc(']', w->out);
            }
        }
        fputc('\n', w->out);
        ++printed;
    }
    if (printed == 0) fputs("  (no call sites in this function)\n", w->out);
    return ERROR_OK;
}

static Error handle_command(Walk *w, const char *line) {
    const char *p = line;
    while (*p == ' ' || *p == '\t') ++p;
    char cmd[32] = {0};
    usize n = 0;
    while (*p != '\0' && *p != ' ' && *p != '\t' && n < sizeof(cmd) - 1) {
        cmd[n++] = *p++;
    }
    cmd[n] = '\0';
    while (*p == ' ' || *p == '\t') ++p;
    /* Argument: rest of the line, trimmed at the right. */
    char arg[LINE_BUFFER] = {0};
    usize arg_len = strlen(p);
    while (arg_len > 0 && (p[arg_len - 1] == ' ' || p[arg_len - 1] == '\t')) --arg_len;
    if (arg_len >= sizeof(arg)) arg_len = sizeof(arg) - 1;
    memcpy(arg, p, arg_len);
    arg[arg_len] = '\0';

    usize ent = current_entity(w);
    usize step_start = 0, step_count = 0;
    index_steps_for(w->index, ent, &step_start, &step_count);
    usize *cursor = current_cursor(w);

    if (strcmp(cmd, "help") == 0 || strcmp(cmd, "?") == 0) {
        print_help(w->out);
        return ERROR_OK;
    }
    if (strcmp(cmd, "where") == 0) {
        print_where(w);
        return ERROR_OK;
    }
    if (strcmp(cmd, "list") == 0) {
        return list_functions(w, arg[0] != '\0' ? arg : NULL);
    }
    if (strcmp(cmd, "goto") == 0) {
        if (arg[0] == '\0') {
            fputs("usage: goto <function name>\n", w->out);
            return ERROR_OK;
        }
        usize target = index_find_function(w->index, arg);
        if (target == NO_INDEX) {
            fprintf(w->out, "no function named '%s' (try 'list %s')\n", arg, arg);
            return ERROR_OK;
        }
        Error err = push_function(w, target);
        if (!error_is_ok(&err)) return err;
        return render_current(w);
    }
    if (strcmp(cmd, "next") == 0 || strcmp(cmd, "n") == 0) {
        if (step_count == 0) {
            fputs("no execution steps in this function\n", w->out);
            return ERROR_OK;
        }
        if (*cursor == NO_INDEX) *cursor = 0;
        else if (*cursor + 1 < step_count) ++(*cursor);
        else fputs("at last step; use 'into', 'back' or 'goto'\n", w->out);
        return render_current(w);
    }
    if (strcmp(cmd, "prev") == 0 || strcmp(cmd, "p") == 0) {
        if (step_count == 0) {
            fputs("no execution steps in this function\n", w->out);
            return ERROR_OK;
        }
        if (*cursor == NO_INDEX) *cursor = 0;
        else if (*cursor > 0) --(*cursor);
        return render_current(w);
    }
    if (strcmp(cmd, "into") == 0) {
        usize wanted = 1;
        if (arg[0] != '\0') {
            if (sscanf(arg, "%zu", &wanted) != 1 || wanted == 0) {
                fputs("usage: into <step number> (see steps around here)\n", w->out);
                return ERROR_OK;
            }
        } else if (*cursor != NO_INDEX) {
            wanted = *cursor + 1;
        }
        if (wanted > step_count) {
            fprintf(w->out, "no step %zu here (this function has %zu steps)\n", wanted, step_count);
            return ERROR_OK;
        }
        const FlowStep *s = VEC_AT_CONST(&w->index->steps, FlowStep, step_start + wanted - 1);
        *cursor = wanted - 1;
        if (s->kind != STEP_CALL || s->call_index == NO_INDEX) {
            fprintf(w->out, "step %zu is a %s, not a call\n", wanted, index_step_kind_name(s->kind));
            return render_current(w);
        }
        const CallSite *c = VEC_AT_CONST(&w->index->calls, CallSite, s->call_index);
        if (c->callee == NO_INDEX) {
            fprintf(w->out, "cannot enter: ");
            print_str(w->out, c->name);
            fputs(" is external, a macro, or a type cast in this index\n", w->out);
            return render_current(w);
        }
        Error err = push_function(w, c->callee);
        if (!error_is_ok(&err)) return err;
        return render_current(w);
    }
    if (strcmp(cmd, "back") == 0 || strcmp(cmd, "b") == 0) {
        if (w->stack.count <= 1) {
            fputs("already at the entry function\n", w->out);
            return ERROR_OK;
        }
        w->stack.count--;
        w->cursors.count--;
        return render_current(w);
    }
    if (strcmp(cmd, "source") == 0 || strcmp(cmd, "src") == 0) {
        int center = NO_LINE;
        if (arg[0] != '\0') {
            if (sscanf(arg, "%d", &center) != 1) {
                fputs("usage: source [line number]\n", w->out);
                return ERROR_OK;
            }
        }
        return render_source(w->out, w->index, ent, center, 12, center == NO_LINE);
    }
    if (strcmp(cmd, "scope") == 0) {
        return render_scope(w->out, w->index, ent);
    }
    if (strcmp(cmd, "data") == 0) {
        fputs("data flow at calls:\n", w->out);
        return show_data(w);
    }
    if (strcmp(cmd, "callers") == 0) {
        return render_callers(w->out, w->index, ent);
    }
    if (cmd[0] == '\0') {
        return render_current(w);
    }
    fprintf(w->out, "unknown command '%s' (type 'help')\n", cmd);
    return ERROR_OK;
}

Error walk_run(FILE *in, FILE *out, const Index *index, const RenderOptions *opts_in) {
    if (in == NULL || out == NULL || index == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid walk_run arguments");
    }
    RenderOptions opts = opts_in != NULL ? *opts_in : render_options_default();
    usize entry = index_find_function(index, opts.entry != NULL ? opts.entry : "main");
    if (entry == NO_INDEX) {
        fprintf(out, "entry function not found: %s (use --entry <name>)\n",
                opts.entry != NULL ? opts.entry : "main");
        return ERROR(ERR_NOT_FOUND, "entry function not found");
    }

    Walk w = { index, out, {0}, {0}, {0}, opts };
    Error err = arena_create(&w.scratch, 64 * 1024);
    if (!error_is_ok(&err)) return err;
    err = vec_init(&w.stack, &w.scratch, sizeof(usize), 16);
    if (!error_is_ok(&err)) { arena_free(&w.scratch); return err; }
    err = vec_init(&w.cursors, &w.scratch, sizeof(usize), 16);
    if (!error_is_ok(&err)) { arena_free(&w.scratch); return err; }
    err = push_function(&w, entry);
    if (!error_is_ok(&err)) { arena_free(&w.scratch); return err; }

    usize n_funcs = 0;
    for (usize i = 0; i < index->entities.count; ++i) {
        if (VEC_AT_CONST(&index->entities, Entity, i)->kind == ENT_FUNCTION) ++n_funcs;
    }
    fprintf(out, "perspecta walk · %s · %zu files · %zu functions · %zu call sites\n",
            opts.root_label != NULL ? opts.root_label : "src",
            index->files.count, n_funcs, index->calls.count);
    fputs("Starting at the entry point. Type 'help' for commands, 'quit' to leave.\n\n", out);
    err = render_current(&w);
    if (!error_is_ok(&err)) { arena_free(&w.scratch); return err; }

    char line[LINE_BUFFER];
    bool quit = false;
    while (!quit) {
        fputs("\n> ", out);
        fflush(out);
        if (fgets(line, sizeof(line), in) == NULL) break;
        size_t len = strlen(line);
        if (len > 0 && line[len - 1] == '\n') line[len - 1] = '\0';
        const char *command_line = line;
        while (*command_line == ' ' || *command_line == '\t') ++command_line;
        if (strncmp(command_line, "quit", 4) == 0 || strncmp(command_line, "q", 1) == 0) {
            /* Check the whole command, not a prefix of another word. */
            char cmd[32] = {0};
            usize n = 0;
            while (command_line[n] != '\0' && command_line[n] != ' ' &&
                   command_line[n] != '\t' && n < sizeof(cmd) - 1) {
                cmd[n] = command_line[n];
                ++n;
            }
            if (strcmp(cmd, "quit") == 0 || strcmp(cmd, "q") == 0) break;
        }
        err = handle_command(&w, line);
        if (!error_is_ok(&err)) break;
    }
    fputs("\nBye.\n", out);
    arena_free(&w.scratch);
    return err;
}
