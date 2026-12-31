#ifndef PERSPECTA_RENDER_H
#define PERSPECTA_RENDER_H

#include "error.h"
#include "index.h"
#include <stdbool.h>
#include <stdio.h>

typedef struct {
    bool show_calls;      /* print CALL WIRING section */
    bool show_scopes;     /* print every param/local with type and reads/writes */
    bool show_defs;       /* print INCLUDES / MACROS section */
    bool show_all;        /* do not cap the number of region cards */
    usize max_regions;    /* default 48 when show_all is false */
    usize focus_entity;   /* PERSPECTA_NO_INDEX for whole-project flow order */
    const char *root_label;
} RenderOptions;

RenderOptions render_options_default(void);

/* Prints the header, folder-grouped region cards, call wiring, and defs. */
Error render_map(FILE *out, const Index *index, const RenderOptions *opts);
/* Prints a compact project summary (files, lines, entities, calls). */
Error render_summary(FILE *out, const Index *index, const char *root_label);
/* Prints a detailed single-region view with all scopes and linked wires. */
Error render_region(FILE *out, const Index *index, usize entity_idx,
                    const RenderOptions *opts);
/* Prints tokens for one file (line, kind, text). */
Error render_tokens(FILE *out, const Index *index, usize file_index, bool include_comments);
/* Prints a heuristic project index as JSON (files, entities, calls). */
Error render_json(FILE *out, const Index *index, const char *root_label);

#endif
