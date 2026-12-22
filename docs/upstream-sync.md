# Upstream sync

Upstream is [Matroska-Org/foundation-source](https://github.com/Matroska-Org/foundation-source), branch `master`. Keep fork patches small so a later rebase or cherry-pick still applies.

Module layout, memory rules, and the lint commands are in [fork-conventions.md](fork-conventions.md). Short version for a sync:

- New behavior goes in a new `.c` / `.h` pair, registered in the existing `CMakeLists.txt`.
- An edit under `corec/`, `libebml2/`, `libmatroska2/`, `mkclean/`, `mkvalidator/`, or `mkparts/` is only the lines that must change.
- Do not reformat or split an upstream file while resolving a sync.
- `libmatroska2/tremor/` and `libmatroska2/lzokay/` stay untouched.

## Add the upstream remote

Do this once. Skip `remote add` when `upstream` is already defined.

```sh
git remote add upstream https://github.com/Matroska-Org/foundation-source.git
git fetch upstream
```

Later syncs start with:

```sh
git fetch upstream
```

## Rebase onto upstream/master

Rebase when this branch should sit on current upstream and rewriting the local commits is acceptable (the branch is still private, or everyone using it agrees).

```sh
git fetch upstream
git rebase upstream/master
```

## Cherry-pick one upstream fix

Cherry-pick takes a single upstream commit and leaves the rest of the branch where it is.

```sh
git fetch upstream
git log --oneline upstream/master
git cherry-pick <commit>
```

`<commit>` is the SHA from `upstream/master` (full hash or a unique prefix).

## Resolve conflicts and stay small

The labels swap between the two commands. Check `git status` before you take a side.

- During `git rebase upstream/master`, `--ours` is the upstream side (the branch you are rebasing onto) and `--theirs` is the fork commit being replayed.
- During `git cherry-pick` of an upstream commit, `--ours` is the fork branch (current HEAD) and `--theirs` is the upstream commit.

When the fork has no intentional change in that file, take upstream and stage it:

```sh
# rebase onto upstream/master
git checkout --ours -- path/to/file
git add path/to/file

# cherry-pick of an upstream commit
git checkout --theirs -- path/to/file
git add path/to/file
```

- When both sides changed the same lines, keep upstream's structure and re-apply only the fork's behavior change.
- When the fork change can move into a new `.c` / `.h` beside the tool, move it there while resolving, and leave the upstream file matching upstream.
- Do not reindent the file, and do not run `clang-format -i` on it, to get the conflict to close.
- Continue with `git rebase --continue` or `git cherry-pick --continue`.
- If the resolution is growing past the original fork change, stop with `git rebase --abort` or `git cherry-pick --abort` and retry with a smaller patch.

After the sync, the fork delta should still be a short, intentional list:

```sh
git diff --stat upstream/master
```

## Build preset dev and run tests

From the repo root, once the rebase or cherry-pick has finished:

```sh
cmake --preset dev
cmake --build --preset dev
```

The `dev` preset configures and builds into `build/dev` with C17 and `DEV_MODE`. Then run the corec test programs that preset builds:

```sh
./build/dev/corec/tests/string_test
./build/dev/corec/tests/file_test
./build/dev/corec/tests/node_test
```

On Windows the file names end in `.exe`. A multi-config generator (Visual Studio) places them under a configuration directory inside `build/dev`. A non-zero exit status is a failure. `string_test` can print `failed` for format cases the current program already marks that way and still exit 0. This tree has no CTest registration; run the three binaries directly.

Fix compile errors and new test failures from the sync before treating the branch as updated. Do that with a small source change. Do not restyle upstream files to get the build green.
