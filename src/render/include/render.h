#ifndef PERSPECTA_RENDER_H
#define PERSPECTA_RENDER_H

#include "error.h"
#include "index.h"
#include <stdbool.h>
#include <stdio.h>

typedef struct {
    const char *root_label;
    const char *entry;      /* starting function for flow/walk, default "main" */
    usize depth;            /* flow recursion depth, default 2 */
    usize max_steps;        /* steps shown per function in flow, default 6 */
    usize max_lines;        /* source lines shown in focus view, default 24 */
    usize max_children;     /* resolved callees shown per function, default 4 */
    usize focus_entity;     /* entity shown by render_focus */
    bool show_source;       /* include source excerpts in flow */
    bool show_scopes;       /* include params/locals */
    bool show_data;         /* include argument binding + conversion notes */
    bool show_calls;        /* include call/control steps */
    bool show_all;          /* lift display caps */
} RenderOptions;

RenderOptions render_options_default(void);

/* Compact table of contents with execution reachability from the entry point. */
Error render_inventory(FILE *out, const Index *index, const RenderOptions *opts);
/* Source-order execution tree starting at the entry point, depth-limited. */
Error render_flow(FILE *out, const Index *index, const RenderOptions *opts);
/* Detailed view of one function: aligned source, scope, steps, callers. */
Error render_focus(FILE *out, const Index *index, usize entity_idx,
                   const RenderOptions *opts);
/* One frame of an interactive walk (step_cursor = 0-based step, or NO_INDEX). */
Error render_frame(FILE *out, const Index *index, usize entity_idx,
                   usize step_cursor, const RenderOptions *opts);

/* Smaller printers reused by the interactive walk. */
Error render_source(FILE *out, const Index *index, usize entity_idx,
                    int center_line, int radius, bool whole);
Error render_scope(FILE *out, const Index *index, usize entity_idx);
Error render_callers(FILE *out, const Index *index, usize entity_idx);

/* Utility views. */
Error render_summary(FILE *out, const Index *index, const char *root_label);
Error render_tokens(FILE *out, const Index *index, usize file_index, bool include_comments);
Error render_json(FILE *out, const Index *index, const char *root_label);

#endif
