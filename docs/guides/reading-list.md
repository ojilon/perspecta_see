# Reading list for the current CLI

Read beside the code you are changing. The project is C11 first and the current
goal is an execution-flow reader, not a complete compiler.

## Foundations

- The C11 standard sections on pointers, arrays, storage duration, and the
  preprocessor.
- `docs/guides/code-style.md` for module, naming, ownership, and string rules.
- `docs/guides/error-handling.md` and `docs/guides/file-lifecycle.md` for the
  current APIs.
- The source of `src/token/`, `src/index/`, `src/render/`, and `src/walk/` when
  changing the reading workflow.

## Tokenizer and indexing

- Official compiler documentation for preprocessing directives and C lexical
  rules. Verify the exact manual page for your compiler.
- A small C tokenizer or parser description for comparison, while remembering
  that perspecta_see intentionally uses heuristics rather than a full frontend.
- The project's own `demo` example as a small, inspectable fixture.

## Execution-flow reading

- Basic control-flow and call-stack concepts: what a source-order listing can
  and cannot tell you about runtime behavior.
- Basic data-flow and parameter-passing concepts: values, pointers, arrays, and
  copies. Use this to evaluate the current first-argument notes critically.
- Official debugger documentation when you need an actual runtime trace.

## Optional comparisons

Universal ctags or a compiler frontend can provide an independent view of
symbols and calls. Treat their output as another heuristic/source of evidence,
not automatic ground truth. Verify command names and options for the version
you have installed.

## How to read

Spend about 30 minutes reading and write five notes: what the code does, one
ownership or naming idea, one failure case, one surprise, and one question.
When a title or path is uncertain, mark it **verify** instead of guessing.

Full preprocessing, complete type resolution, language-server integration, GUI,
and text editing remain later topics. The current CLI should stay small enough
to understand and test in one sitting.
