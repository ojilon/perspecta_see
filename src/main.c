#include "arena.h"
#include "demo.h"
#include "error.h"
#include "file.h"
#include "index.h"
#include "path.h"
#include "render.h"
#include "strview.h"
#include "types.h"
#include "vec.h"
#include "walk.h"
#include "version.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#undef ERROR /* windows.h defines ERROR as 0; restore our error.h macro */
#define ERROR(code, message) error_make((code), (message), __FILE__, __LINE__)
#endif

//#define PERSPECTA_VERSION "0.1.0-dev"
#define PERSPECTA_ARENA_BYTES (16u * 1024u * 1024u)

typedef enum {
    CMD_WALK,
    CMD_FLOW,
    CMD_SCAN,
    CMD_SHOW,
    CMD_TOKENIZE,
    CMD_DEMO,
    CMD_HELP,
    CMD_VERSION
} Command;

typedef struct {
    const char *path;
    const char *region;
    const char *entry;
    const char *output;
    usize depth;
    usize limit;
    usize lines;
    bool summary;
    bool json;
    bool source;
    bool show_scopes;
    bool data;
    bool calls;
    bool all;
} Cli;

static void print_usage(FILE *out) {
    fputs("perspecta_see " PERSPECTA_VERSION " - execution-flow reader for C codebases\n\n"
          "Usage:\n"
          "  perspecta walk <path>            step through execution one call at a time\n"
          "  perspecta flow <path>            execution tree starting at main\n"
          "  perspecta show <name> <path>     one function: aligned source, scope, calls\n"
          "  perspecta scan <path>            compact inventory of files and functions\n"
          "  perspecta map <path>             alias for scan\n"
          "  perspecta tokenize <file.c>      print token stream\n"
          "  perspecta demo                   self-test + small example\n"
          "  perspecta --help | --version\n\n"
          "Options:\n"
          "  --entry <name>     start flow/walk at <name> instead of main\n"
          "  --depth <n>        how far flow expands calls (default 2)\n"
          "  --limit <n>        steps shown per function in flow (default 6)\n"
          "  --lines <n>        source lines shown in show (default 24)\n"
          "  --region <name>    function to inspect with show (same as <name>)\n"
          "  --source           include source excerpts in flow\n"
          "  --scope            include params/locals in flow\n"
          "  --no-data          hide argument binding / conversion notes\n"
          "  --no-calls         hide call and control steps\n"
          "  --all              lift display caps\n"
          "  --summary          compact per-file line/byte table\n"
          "  --json             JSON project index (schema 2)\n"
          "  --output <file>    write report to file instead of stdout\n", out);
}

static bool parse_number(const char *text, usize *out) {
    if (text == NULL || text[0] == '\0') return false;
    usize value = 0;
    for (const char *p = text; *p != '\0'; ++p) {
        if (*p < '0' || *p > '9') return false;
        value = value * 10 + (usize)(*p - '0');
        if (value > 100000) return false;
    }
    *out = value;
    return true;
}

static Error parse_cli(Command cmd, int argc, char **argv, int start, Cli *cli) {
    cli->path = NULL;
    cli->region = NULL;
    cli->entry = NULL;
    cli->output = NULL;
    cli->depth = 2;
    cli->limit = 6;
    cli->lines = 24;
    cli->summary = false;
    cli->json = false;
    cli->source = false;
    cli->show_scopes = false;
    cli->data = true;
    cli->calls = true;
    cli->all = false;

    const char *pos[2] = { NULL, NULL };
    int pos_count = 0;

    for (int i = start; i < argc; ++i) {
        const char *arg = argv[i];
        if (strcmp(arg, "--summary") == 0) {
            cli->summary = true;
        } else if (strcmp(arg, "--json") == 0) {
            cli->json = true;
        } else if (strcmp(arg, "--calls") == 0) {
            cli->calls = true;
        } else if (strcmp(arg, "--no-calls") == 0) {
            cli->calls = false;
        } else if (strcmp(arg, "--scopes") == 0 || strcmp(arg, "--scope") == 0) {
            cli->show_scopes = true;
        } else if (strcmp(arg, "--no-scopes") == 0) {
            cli->show_scopes = false;
        } else if (strcmp(arg, "--source") == 0) {
            cli->source = true;
        } else if (strcmp(arg, "--data") == 0) {
            cli->data = true;
        } else if (strcmp(arg, "--no-data") == 0) {
            cli->data = false;
        } else if (strcmp(arg, "--defs") == 0 || strcmp(arg, "--no-defs") == 0) {
            /* Kept for compatibility with older scan commands. */
        } else if (strcmp(arg, "--map") == 0) {
            /* Kept for compatibility; inventory is the default scan view. */
        } else if (strcmp(arg, "--all") == 0) {
            cli->all = true;
        } else if (strcmp(arg, "--region") == 0 || strcmp(arg, "--entry") == 0 ||
                   strcmp(arg, "--output") == 0 || strcmp(arg, "--depth") == 0 ||
                   strcmp(arg, "--limit") == 0 || strcmp(arg, "--lines") == 0) {
            if (i + 1 >= argc) {
                return ERROR(ERR_INVALID_ARGUMENT, "missing value after option");
            }
            const char *value = argv[++i];
            if (strcmp(arg, "--region") == 0) cli->region = value;
            else if (strcmp(arg, "--entry") == 0) cli->entry = value;
            else if (strcmp(arg, "--output") == 0) cli->output = value;
            else if (strcmp(arg, "--depth") == 0) {
                if (!parse_number(value, &cli->depth)) {
                    return ERROR(ERR_INVALID_ARGUMENT, "--depth expects a positive number");
                }
                if (cli->depth == 0) cli->depth = 1;
            } else if (strcmp(arg, "--limit") == 0) {
                if (!parse_number(value, &cli->limit)) {
                    return ERROR(ERR_INVALID_ARGUMENT, "--limit expects a positive number");
                }
                if (cli->limit == 0) cli->limit = 1;
            } else {
                if (!parse_number(value, &cli->lines)) {
                    return ERROR(ERR_INVALID_ARGUMENT, "--lines expects a positive number");
                }
                if (cli->lines == 0) cli->lines = 1;
            }
        } else if (arg[0] == '-') {
            return ERROR(ERR_INVALID_ARGUMENT, "unknown option");
        } else if (cmd == CMD_SHOW && pos_count < 2) {
            pos[pos_count++] = arg;
        } else if (cli->path == NULL) {
            cli->path = arg;
        } else {
            return ERROR(ERR_INVALID_ARGUMENT, "unexpected extra argument");
        }
    }

    if (cmd == CMD_SHOW) {
        if (cli->region != NULL) {
            cli->path = pos[0] != NULL ? pos[0] : ".";
        } else if (pos_count == 2) {
            cli->region = pos[0]; /* 'show <name> <path>' */
            cli->path = pos[1];
        } else if (pos_count == 1) {
            cli->path = pos[0];   /* 'show <path>' */
        } else {
            cli->path = ".";
        }
    }
    if ((cmd == CMD_WALK || cmd == CMD_FLOW || cmd == CMD_SCAN ||
         cmd == CMD_TOKENIZE) && cli->path == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "missing path argument");
    }
    return ERROR_OK;
}

static Error build_index(const char *root, Arena *arena, Index *index) {
    Vec paths = {0};
    Error err = vec_init(&paths, arena, sizeof(const char *), 16);
    if (!error_is_ok(&err)) return err;
    err = scan_collect_files(root, arena, &paths);
    if (!error_is_ok(&err)) return err;
    if (paths.count == 0) {
        return ERROR(ERR_NOT_FOUND, "no .c/.h files found at path");
    }
    for (usize i = 0; i < paths.count; ++i) {
        const char *path = *(const char *const *)vec_at(&paths, i);
        err = index_add_file(index, path);
        if (!error_is_ok(&err)) return err;
    }
    return index_resolve(index);
}

static void print_suggestions(const Index *index, const char *name) {
    String target = string_from_cstr(name);
    int printed = 0;
    for (usize i = 0; i < index->entities.count && printed < 8; ++i) {
        const Entity *e = VEC_AT_CONST(&index->entities, Entity, i);
        if (e->kind != ENT_FUNCTION && e->kind != ENT_STRUCT && e->kind != ENT_ENUM) continue;
        if (e->name.length < 3 || target.length < 3) continue;
        bool contains = false;
        for (usize k = 0; k + 3 <= e->name.length && !contains; ++k) {
            if (string_equals(string_from_range(e->name.data + k, 3),
                              string_from_range(target.data, 3))) contains = true;
        }
        if (!contains) continue;
        if (printed == 0) fputs("  did you mean: ", stderr);
        fprintf(stderr, "%s%.*s", printed == 0 ? "" : ", ",
                (int)e->name.length, e->name.data != NULL ? e->name.data : "?");
        ++printed;
    }
    if (printed > 0) fputc('\n', stderr);
    else fputs("try 'perspecta scan <path>' to see available functions\n", stderr);
}

static usize find_region(const Index *index, const char *name) {
    usize fn = index_find_function(index, name);
    if (fn != PERSPECTA_NO_INDEX) return fn;
    String target = string_from_cstr(name);
    for (usize i = 0; i < index->entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&index->entities, Entity, i);
        if (string_equals(e->name, target)) return i;
    }
    return PERSPECTA_NO_INDEX;
}

static RenderOptions make_options(const Cli *cli) {
    RenderOptions opts = render_options_default();
    opts.root_label = cli->path;
    opts.entry = cli->entry != NULL ? cli->entry : "main";
    opts.depth = cli->depth;
    opts.max_steps = cli->limit;
    opts.max_lines = cli->lines;
    opts.show_source = cli->source;
    opts.show_scopes = cli->show_scopes;
    opts.show_data = cli->data;
    opts.show_calls = cli->calls;
    opts.show_all = cli->all;
    return opts;
}

static Error write_report(const Cli *cli, const Index *index, const RenderOptions *opts) {
    File out_file = {0};
    FILE *out = stdout;
    Error err = ERROR_OK;

    if (cli->output != NULL) {
        err = File_open(&out_file, cli->output, "wb");
        if (!error_is_ok(&err)) return err;
        out = out_file.handle;
    }

    if (cli->json) {
        err = render_json(out, index, cli->path);
    } else if (cli->summary) {
        err = render_summary(out, index, cli->path);
    } else if (opts->focus_entity != PERSPECTA_NO_INDEX) {
        err = render_focus(out, index, opts->focus_entity, opts);
    } else {
        err = render_inventory(out, index, opts);
    }

    if (cli->output != NULL) {
        Error close_err = File_close(&out_file);
        if (error_is_ok(&err)) err = close_err;
    }
    return err;
}

static Error run_walk(const Cli *cli, const RenderOptions *opts) {
    Arena arena = {0};
    Error err = arena_create(&arena, PERSPECTA_ARENA_BYTES);
    if (!error_is_ok(&err)) return err;

    Index index = {0};
    err = index_init(&index, &arena);
    if (!error_is_ok(&err)) { arena_free(&arena); return err; }
    err = build_index(cli->path, &arena, &index);
    if (!error_is_ok(&err)) { arena_free(&arena); return err; }

    File out_file = {0};
    FILE *out = stdout;
    if (cli->output != NULL) {
        err = File_open(&out_file, cli->output, "wb");
        if (!error_is_ok(&err)) { arena_free(&arena); return err; }
        out = out_file.handle;
    }
    err = walk_run(stdin, out, &index, opts);
    if (cli->output != NULL) {
        Error close_err = File_close(&out_file);
        if (error_is_ok(&err)) err = close_err;
    }
    arena_free(&arena);
    return err;
}

static Error run_flow(const Cli *cli, const RenderOptions *opts) {
    Arena arena = {0};
    Error err = arena_create(&arena, PERSPECTA_ARENA_BYTES);
    if (!error_is_ok(&err)) return err;

    Index index = {0};
    err = index_init(&index, &arena);
    if (!error_is_ok(&err)) { arena_free(&arena); return err; }
    err = build_index(cli->path, &arena, &index);
    if (!error_is_ok(&err)) { arena_free(&arena); return err; }

    File out_file = {0};
    FILE *out = stdout;
    if (cli->output != NULL) {
        err = File_open(&out_file, cli->output, "wb");
        if (!error_is_ok(&err)) { arena_free(&arena); return err; }
        out = out_file.handle;
    }
    err = render_flow(out, &index, opts);
    if (cli->output != NULL) {
        Error close_err = File_close(&out_file);
        if (error_is_ok(&err)) err = close_err;
    }
    arena_free(&arena);
    return err;
}

static Error run_scan_or_show(Command cmd, int argc, char **argv, int start) {
    Cli cli;
    Error err = parse_cli(cmd, argc, argv, start, &cli);
    if (!error_is_ok(&err)) return err;

    Arena arena = {0};
    err = arena_create(&arena, PERSPECTA_ARENA_BYTES);
    if (!error_is_ok(&err)) return err;

    Index index = {0};
    err = index_init(&index, &arena);
    if (!error_is_ok(&err)) { arena_free(&arena); return err; }
    err = build_index(cli.path, &arena, &index);
    if (!error_is_ok(&err)) { arena_free(&arena); return err; }

    RenderOptions opts = make_options(&cli);
    if (cmd == CMD_SHOW && cli.region != NULL) {
        usize idx = find_region(&index, cli.region);
        if (idx == PERSPECTA_NO_INDEX) {
            print_suggestions(&index, cli.region);
            arena_free(&arena);
            return ERROR(ERR_NOT_FOUND, "function or region not found");
        }
        opts.focus_entity = idx;
    }

    err = write_report(&cli, &index, &opts);
    arena_free(&arena);
    return err;
}

static Error run_tokenize(int argc, char **argv, int start) {
    Cli cli;
    Error err = parse_cli(CMD_TOKENIZE, argc, argv, start, &cli);
    if (!error_is_ok(&err)) return err;

    Arena arena = {0};
    err = arena_create(&arena, PERSPECTA_ARENA_BYTES);
    if (!error_is_ok(&err)) return err;

    Index index = {0};
    err = index_init(&index, &arena);
    if (!error_is_ok(&err)) { arena_free(&arena); return err; }
    err = index_add_file(&index, cli.path);
    if (!error_is_ok(&err)) { arena_free(&arena); return err; }

    File out_file = {0};
    FILE *out = stdout;
    if (cli.output != NULL) {
        err = File_open(&out_file, cli.output, "wb");
        if (!error_is_ok(&err)) { arena_free(&arena); return err; }
        out = out_file.handle;
    }
    err = render_tokens(out, &index, 0, true);
    if (cli.output != NULL) {
        Error close_err = File_close(&out_file);
        if (error_is_ok(&err)) err = close_err;
    }
    arena_free(&arena);
    return err;
}

static Error run_parsed_command(Command cmd, int argc, char **argv) {
    if (cmd == CMD_WALK || cmd == CMD_FLOW) {
        Cli cli;
        Error err = parse_cli(cmd, argc, argv, 2, &cli);
        if (!error_is_ok(&err)) return err;
        RenderOptions opts = make_options(&cli);
        return cmd == CMD_WALK ? run_walk(&cli, &opts) : run_flow(&cli, &opts);
    }
    if (cmd == CMD_SCAN || cmd == CMD_SHOW) {
        return run_scan_or_show(cmd, argc, argv, 2);
    }
    if (cmd == CMD_TOKENIZE) return run_tokenize(argc, argv, 2);
    if (cmd == CMD_DEMO) return demo_run(stdout);
    if (cmd == CMD_HELP) { print_usage(stdout); return ERROR_OK; }
    printf("perspecta_see %s\n", PERSPECTA_VERSION);
    return ERROR_OK;
}

int main(int argc, char **argv) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    if (argc < 2) {
        print_usage(stderr);
        return 1;
    }

    const char *cmd_arg = argv[1];
    Command cmd;
    if (strcmp(cmd_arg, "walk") == 0) cmd = CMD_WALK;
    else if (strcmp(cmd_arg, "flow") == 0) cmd = CMD_FLOW;
    else if (strcmp(cmd_arg, "scan") == 0) cmd = CMD_SCAN;
    else if (strcmp(cmd_arg, "show") == 0) cmd = CMD_SHOW;
    else if (strcmp(cmd_arg, "map") == 0) cmd = CMD_SCAN;
    else if (strcmp(cmd_arg, "tokenize") == 0) cmd = CMD_TOKENIZE;
    else if (strcmp(cmd_arg, "demo") == 0) cmd = CMD_DEMO;
    else if (strcmp(cmd_arg, "--help") == 0 || strcmp(cmd_arg, "-h") == 0) cmd = CMD_HELP;
    else if (strcmp(cmd_arg, "--version") == 0) cmd = CMD_VERSION;
    else {
        Error err = ERROR(ERR_INVALID_ARGUMENT, "unknown command");
        error_print(&err);
        print_usage(stderr);
        return 1;
    }

    Error err = run_parsed_command(cmd, argc, argv);
    if (!error_is_ok(&err)) {
        error_print(&err);
        return 1;
    }
    return 0;
}
