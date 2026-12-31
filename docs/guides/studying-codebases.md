# Studying a C codebase with perspecta_see

The goal is to follow execution-oriented reading, not to open every file in a
file tree. Start with one entry point and keep each view small.

## 1. Make a compact inventory

```sh
perspecta scan path/to/project
```

Note the file count, function count, entry point, and a few reachable functions.
Do not treat the reachable list as runtime order; it is a breadth-first static
call-graph view.

## 2. Start at `main` or another entry point

```sh
perspecta flow path/to/project --entry main --depth 2
```

Read the first few source-order steps, then follow one resolved `->` edge. Use
`--depth 1` for a smaller view or `--source` when you need source excerpts in
the flow. The output is a static reading guide: branches are possible paths,
not proof of execution.

## 3. Focus on one function

```sh
perspecta show main path/to/project --lines 24
```

Use the aligned source and line numbers to connect each step to the original
code. Read the scope and caller information, then inspect the calls that matter
to your current question. Increase `--lines` only when the current view is not
enough.

## 4. Walk one call at a time

```sh
perspecta walk path/to/project
```

Useful commands:

- `next` / `prev`: move through source-order steps.
- `into <step>`: enter a resolved call; `back` returns to the caller.
- `source [line]`: inspect aligned source around a line.
- `scope`: inspect parameters and locals with heuristic read/write counts.
- `data`: inspect argument/parameter notes.
- `callers`, `list [text]`, `goto <name>`, and `where`: change or check context.

The call stack is the context you would otherwise have to hold in your head.

## 5. Check uncertainty explicitly

The index is heuristic. Look for:

- unresolved or external calls;
- `[conditional: ...]` annotations around preprocessor-dependent code;
- first-argument/data notes that are only hints;
- scope read/write counts that need manual verification.

Do not claim that a static view predicts exact runtime behavior. If you need a
runtime answer, use a debugger or another runtime tool alongside this reader.

## 6. Record a small reading note

After one focused session, write down:

- the entry point and command used;
- the call chain you followed;
- one scope or data conversion you verified in source;
- one uncertainty or incorrect heuristic;
- the next small command to run.

Dogfood on this repository first as a proof of concept, then try another small
C project. The representation should remain useful outside this repository;
self-understanding is a test, not a special case.

## Optional external reading

Use official C11, compiler, and static-analysis documentation when a specific
question comes up. Verify titles and links before relying on them. Full C
preprocessing, a complete type system, a language server, GUI, and text editing
are later topics, not prerequisites for this CLI workflow.
