#ifndef PERSPECTA_WALK_H
#define PERSPECTA_WALK_H

#include "error.h"
#include "index.h"
#include "render.h"
#include <stdio.h>

/* Interactive, one-step-at-a-time walkthrough of an indexed codebase.
 * Reads commands from `in`, prints frames and guidance to `out`. */
Error walk_run(FILE *in, FILE *out, const Index *index, const RenderOptions *opts);

#endif
