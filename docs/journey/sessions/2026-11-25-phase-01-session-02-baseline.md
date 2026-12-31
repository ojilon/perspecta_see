## Session metadata
- Date: 2026-11-25
- Phase: 1
- Session: 2 (baseline record)
- Time spent: 20 min

## What I did
- Ran `.\perspecta_test.exe src/main.c` — printed Path, Size, line count (happy path).
- Ran `.\perspecta_test.exe does-not-exist.c` — recorded failure output.
- Ran `.\perspecta_test.exe` with no args — recorded usage message.
- Wrote down both commands and observed outputs as the baseline ground truth.

## What I learned
- Happy path works through the File API; missing-file and no-arg cases still need their output captured in the log.

## What is next
- Write the lifecycle contract (doc only): `File f = {0}` means closed, who closes, path is borrowed.

## State
- [x] Compiles clean with build.bat / build.sh
- [x] Visible result confirmed on screen
- [ ] Session log committed