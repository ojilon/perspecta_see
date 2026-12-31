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

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#undef ERROR /* windows.h defines ERROR as 0; restore our error.h macro */
#define ERROR(code, message) error_make((code), (message), __FILE__, __LINE__)
#endif

#define PERSPECTA_VERSION "0.1.0-dev"
#define PERSPECTA_ARENA_BYTES (16u * 1024u * 1024u)

typedef enum {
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
    const char *output;
    bool summary;
    bool json;
    bool calls;
    bool scopes;
    bool defs;
    bool all;
} Cli;

static void print_usage(FILE *out) {
    fputs("perspecta_see " PERSPECTA_VERSION " - ASCII structural maps for C codebases\n\n"
          "Usage:\n"
          "  perspecta scan <path>            scan .c/.h path and print ASCII region map\n"
          "  perspecta show [path]            focused structural view\n"
          "  perspecta map <path>             alias for scan <path>\n"
          "  perspecta tokenize <file.c>      print token stream\n"
          "  perspecta demo                   self-test + Array/expose/main example\n"
          "  perspecta --help | --version\n\n"
          "Options:\n"
          "  --region <name>   focus on one function/struct and its linked neighbors\n"
          "  --calls           show call wiring with parameter binding notes\n"
          "  --no-calls        suppress call wiring\n"
          "  --scopes          show full parameter/local types and read/write counts\n"
          "  --defs / --no-defs  show or hide includes and macros\n"
          "  --summary         compact file/line/byte table\n"
          "  --json            JSON project index (heuristic)\n"
          "  --all             do not cap region/definition lists\n"
          "  --output <file>   write report to file instead of stdout\n", out);
}

static Error parse_cli(Command cmd, int argc, char **argv, int start, Cli *cli) {
    cli->path = NULL;
    cli->region = NULL;
    cli->output = NULL;
    cli->summary = false;
    cli->json = false;
    cli->calls = true;
    cli->scopes = (cmd == CMD_SHOW);
    cli->defs = true;
    cli->all = false;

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
        } else if (strcmp(arg, "--scopes") == 0) {
            cli->scopes = true;
        } else if (strcmp(arg, "--no-scopes") == 0) {
            cli->scopes = false;
        } else if (strcmp(arg, "--defs") == 0) {
            cli->defs = true;
        } else if (strcmp(arg, "--no-defs") == 0) {
            cli->defs = false;
        } else if (strcmp(arg, "--all") == 0) {
            cli->all = true;
        } else if (strcmp(arg, "--map") == 0) {
            cli->summary = false;
        } else if (strcmp(arg, "--region") == 0 || strcmp(arg, "--output") == 0) {
            if (i + 1 >= argc) {
                return ERROR(ERR_INVALID_ARGUMENT, "missing value after option");
            }
            if (arg[2] == 'r') cli->region = argv[++i];
            else cli->output = argv[++i];
        } else if (arg[0] == '-') {
            return ERROR(ERR_INVALID_ARGUMENT, "unknown option");
        } else if (cli->path == NULL) {
            cli->path = arg;
        } else {
            return ERROR(ERR_INVALID_ARGUMENT, "unexpected extra argument");
        }
    }

    if (cmd == CMD_SHOW && cli->path == NULL) {
        cli->path = ".";
    }
    if ((cmd == CMD_SCAN || cmd == CMD_TOKENIZE) && cli->path == NULL) {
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

static usize find_region(const Index *index, const char *name) {
    String target = string_from_cstr(name);
    usize fallback = PERSPECTA_NO_INDEX;
    for (usize i = 0; i < index->entities.count; ++i) {
        const Entity *e = VEC_AT_CONST(&index->entities, Entity, i);
        if (!string_equals(e->name, target)) continue;
        if (e->kind == ENT_FUNCTION && e->is_definition) return i;
        if (fallback == PERSPECTA_NO_INDEX) fallback = i;
    }
    return fallback;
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
    } else {
        err = render_map(out, index, opts);
    }

    if (cli->output != NULL) {
        Error close_err = File_close(&out_file);
        if (error_is_ok(&err)) err = close_err;
    }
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
    if (!error_is_ok(&err)) {
        arena_free(&arena);
        return err;
    }
    err = build_index(cli.path, &arena, &index);
    if (!error_is_ok(&err)) {
        arena_free(&arena);
        return err;
    }

    RenderOptions opts = render_options_default();
    opts.root_label = cli.path;
    opts.show_calls = cli.calls;
    opts.show_scopes = cli.scopes;
    opts.show_defs = cli.defs;
    opts.show_all = cli.all;
    if (cli.region != NULL) {
        usize idx = find_region(&index, cli.region);
        if (idx == PERSPECTA_NO_INDEX) {
            arena_free(&arena);
            return ERROR(ERR_NOT_FOUND, "region not found");
        }
        opts.focus_entity = idx;
        opts.show_scopes = true;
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
    if (!error_is_ok(&err)) {
        arena_free(&arena);
        return err;
    }
    err = index_add_file(&index, cli.path);
    if (!error_is_ok(&err)) {
        arena_free(&arena);
        return err;
    }

    File out_file = {0};
    FILE *out = stdout;
    if (cli.output != NULL) {
        err = File_open(&out_file, cli.output, "wb");
        if (!error_is_ok(&err)) {
            arena_free(&arena);
            return err;
        }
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
    if (strcmp(cmd_arg, "scan") == 0) cmd = CMD_SCAN;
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

    Error err = ERROR_OK;
    switch (cmd) {
        case CMD_SCAN:
        case CMD_SHOW:
            err = run_scan_or_show(cmd, argc, argv, 2);
            break;
        case CMD_TOKENIZE:
            err = run_tokenize(argc, argv, 2);
            break;
        case CMD_DEMO:
            err = demo_run(stdout);
            break;
        case CMD_HELP:
            print_usage(stdout);
            break;
        case CMD_VERSION:
            printf("perspecta_see %s\n", PERSPECTA_VERSION);
            break;
    }

    if (!error_is_ok(&err)) {
        error_print(&err);
        return 1;
    }
    return 0;
}
