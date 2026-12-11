# Notes for working on BA-55 (the plugin)

## Working rules (several chats work on these repos at the same time)

- Before you start: list the open PRs (`gh api repos/swtdr34mz-afk/BA-55-VST/pulls?state=open --jq '.[]|[.number,.title]'`).
  If one already covers the same topic, build on its branch instead of opening a second PR.
- Notes go only under `## Unreleased` in CHANGES.md, one point per line (`[minor]` / `[major]` for a bigger step,
  `<!-- no-announce -->` for no Discord post). Never touch VERSION: the release sets it after the merge.
- Shared code (`src/SwtdHelp.h`) belongs in swtdr34mz-afk/swtd-common; don't change one plugin's copy on its own.
- Open the PR when the work is done (a draft while you are still pushing) and stop there: `automerge` merges it once
  the build is green, and the release follows by itself. The label `hold` keeps a PR from merging.
- Save tokens: short outputs (`--jq`, `tail`), no long logs, nothing checked twice.

## This repo
- Start with HANDOFF.md.
- `dsp/` is the FM-1 mod's sound core (swtdr34mz-afk/BA-55, `dsp/`), copied unchanged: fix sound bugs there and copy
  them over, so the firmware and the plugin stay the same instrument.
- `tools/ba_ui_test.cpp` (tests) and `tools/ba_render.cpp` (the panel as a PNG): `cmake -B build-tools -DBA_TOOLS=ON`.
- While the repo is private only Linux builds (the Actions minutes); Windows and the Mac come with it being public.
