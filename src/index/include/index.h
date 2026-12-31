#ifndef PERSPECTA_INDEX_H
#define PERSPECTA_INDEX_H

#include "arena.h"
#include "error.h"
#include "strview.h"
#include "token.h"
#include "types.h"
#include "vec.h"
#include <stdbool.h>

#define PERSPECTA_NO_INDEX ((usize)-1)
#define PERSPECTA_MAX_TEXT 160

typedef enum {
    ENT_FUNCTION,
    ENT_PROTOTYPE,
    ENT_STRUCT,
    ENT_ENUM,
    ENT_VARIABLE,
    ENT_MACRO,
    ENT_INCLUDE
} EntityKind;

typedef enum {
    STORAGE_SCALAR,
    STORAGE_PTR,
    STORAGE_ARRAY,
    STORAGE_COPY /* struct/typedef passed or held by value */
} StorageKind;

typedef struct {
    String name;
    String decl_type; /* e.g. "FileInfo *", "const char *", "int" */
    StorageKind storage;
    int decl_line;
    usize decl_token; /* token index within the owning file */
    int reads;
    int writes;
} ScopeVar;

typedef struct {
    usize owner; /* index into Index::entities */
    Vec vars;    /* ScopeVar; owned by Index::arena */
} Scope;

typedef struct {
    const char *path;       /* arena-owned */
    String name;            /* borrowed from path */
    usize bytes;
    usize lines;
    Vec tokens;             /* Token; text borrows from FileEntry::source */
    const u8 *source;       /* arena-owned, NUL-terminated */
    usize source_size;
    Vec entity_indices;     /* usize; owned by Index::arena */
} FileEntry;

typedef struct {
    EntityKind kind;
    String name;
    String signature;
    const char *path;       /* borrowed from FileEntry::path */
    String file_name;       /* borrowed from path */
    String group;           /* directory label, e.g. "src/error" */
    int line_start;
    int line_end;
    bool is_static;
    bool is_definition;
    bool is_typedef;
    usize file_index;
    usize scope_index;      /* PERSPECTA_NO_INDEX if none */
    usize body_start;       /* token index of '{' for functions */
    usize body_end;         /* token index of matching '}' */
    usize link_file;        /* resolved include target, or PERSPECTA_NO_INDEX */
    int call_count;         /* outgoing calls, filled by index_resolve */
} Entity;

typedef struct {
    usize caller;     /* entity index */
    usize callee;     /* entity index or PERSPECTA_NO_INDEX */
    String name;
    String arg;       /* first argument expression (borrowed from source) */
    String bind;      /* arena-owned binding note: arg -> first parameter */
    String conversion;/* arena-owned note on casts / storage shape */
    int arg_count;
    int line;
    usize token_index;/* token index of the call identifier in its file */
    bool same_file;
    bool is_external;
} CallSite;

/* One notable source event in a function, in source order.
 * Steps are a reading guide, not a full control-flow graph or runtime trace. */
typedef enum {
    STEP_CALL,
    STEP_BRANCH, /* if / else / switch / case */
    STEP_LOOP,   /* for / while / do */
    STEP_RETURN
} StepKind;

typedef struct {
    usize entity;     /* owning function entity index */
    StepKind kind;
    int line;
    usize call_index; /* PERSPECTA_NO_INDEX unless STEP_CALL */
    usize token_index;
    String text;      /* compact source expression, arena-owned */
    String note;      /* short execution/data note, arena-owned */
    String condition; /* innermost active #if/#ifdef directive, or empty */
} FlowStep;

/* All storage (source bytes, strings, paths, Vec backing blocks) is owned by
 * `arena`. index_free clears the Vecs; freeing `arena` releases all memory. */
typedef struct {
    Arena *arena;
    Vec files;    /* FileEntry */
    Vec entities; /* Entity */
    Vec scopes;   /* Scope */
    Vec calls;    /* CallSite */
    Vec steps;    /* FlowStep; execution-order skeleton per function */
} Index;

const char *index_entity_kind_name(EntityKind kind);
const char *index_storage_name(StorageKind storage);
const char *index_step_kind_name(StepKind kind);
/* Borrowed view of the 1-based source line without its trailing newline. */
String index_source_line(const Index *index, usize file_index, int line);
/* Range into Index::steps for one function (steps are stored in source order). */
void index_steps_for(const Index *index, usize entity_idx,
                     usize *out_start, usize *out_count);
/* Finds a function by name (definitions win over prototypes). */
usize index_find_function(const Index *index, const char *name);

Error index_init(Index *self, Arena *arena);
void index_free(Index *self);

/* Reads a .c/.h file using the File API and indexes it. */
Error index_add_file(Index *self, const char *path);
/* Indexes an in-memory source buffer (used by self-test / demo). */
Error index_add_source(Index *self, const char *path, const u8 *bytes, usize size);
/* Second pass: resolve calls, parameter bindings, include targets, read/write counts. */
Error index_resolve(Index *self);

#endif
