# Git workflow and pull requests

## Small, buildable chunks

Work on one branch at a time and land one reviewed concept per commit or small
set of commits. The current project history includes a structural-mapper rewrite;
use the current source and README as ground truth, not old branch names or old
command lists.

A useful feature workflow is:

1. Start from the current base branch and create a short feature branch.
2. Make the smallest change that can be built and tested.
3. Run the relevant CLI smoke test and `perspecta demo`.
4. Commit with an imperative subject, push only that branch, and open a PR when
   the chunk is ready.
5. Repeat for the next chunk instead of saving one large final push.

## Commit messages

Use a short imperative subject and explain why when the change is not obvious:

```text
Add execution-flow walk command

Keep the current call stack visible so a reader can follow one call at a time.
```

## Before opening a PR

- The branch builds cleanly with the documented C11 flags.
- `perspecta demo` passes.
- Relevant commands were run on a real path, preferably `src` itself.
- README and other current docs match any changed CLI behavior.
- Generated binaries, reports, and large datasets are not committed.
- The change is small enough to review as one concept.

## Experiments

Use a separate experiment branch for incomplete ideas. An experiment does not
need to become the project; port only the parts that survive review. Do not
leave half-finished experiments on the main line.

## Reviews and releases

Keep PRs focused, respond to review with small follow-up commits, and merge only
after the build and smoke tests pass. Create a release tag only after the
release checklist in [releases-versioning.md](releases-versioning.md) is complete.
