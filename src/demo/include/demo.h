#ifndef PERSPECTA_DEMO_H
#define PERSPECTA_DEMO_H

#include "error.h"
#include <stdio.h>

/* Runs small self-tests on the base utilities and prints a structural map of
 * the built-in Array / expose / main example (see concept screenshots). */
Error demo_run(FILE *out);

#endif
