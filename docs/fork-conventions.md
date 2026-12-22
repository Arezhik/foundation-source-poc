# Fork conventions

This tree is a fork of [Matroska-Org/foundation-source](https://github.com/Matroska-Org/foundation-source). The rules here cover new fork work. Upstream files keep the layout they already have.

How to pull upstream fixes is in [upstream-sync.md](upstream-sync.md).

## Where notes live

`docs/` holds fork decisions and other prose:

- design and convention notes live in `docs/`
- benchmarks (buffer sizes, timings, and similar results) live in `docs/benchmarks/`
- upstream pull, rebase, and cherry-pick notes live in [upstream-sync.md](upstream-sync.md)

Keep the repo root free of notes. Do not add `NOTES`, `TODO`, or design write-ups next to `CMakeLists.txt`. The root keeps the build files, the upstream `README.md`, and the lint config (`.clang-format`, `.clang-tidy`).

## Leave upstream files whole

Do not split an existing upstream `.c` or `.h`, and do not reformat one. Moving functions into a new file breaks blame and makes a rebase onto `upstream/master` harder. A behavior change inside an upstream file is limited to the lines that must change.

That includes the upstream trees:

- `corec/`
- `libebml2/`
- `libmatroska2/`
- `mkclean/`
- `mkvalidator/`
- `mkparts/`

Vendored code stays untouched. Do not edit, reformat, or tidy:

- `libmatroska2/tremor/`
- `libmatroska2/lzokay/`

`.clang-format` describes new and changed fork files. It is not a request to restyle upstream history. Upstream sources often use tabs and their own brace layout. Leave that layout in place.

## Modules: one `.c` and one `.h`

A module is a `.c` file plus its `.h`. There are no classes. `static` functions and `static` file-scope variables are private to that `.c`. Names declared in the header are the public surface.

Put new fork logic in a small, focused pair of files, and register the `.c` in the existing `CMakeLists.txt` for that directory. Do this for:

- CLI shims
- platform and UTF-8 helpers
- buffering
- tests

Place the files beside the tool that uses them (`mkclean/`, `mkvalidator/`, `mkparts/`) or under `corec/tests/` when they are tests. Do not grow an upstream `.c` to hold that logic, and do not add a second build system.

Register a helper by adding its `.c` to the existing executable in that tool's `CMakeLists.txt`:

```cmake
add_executable("mkclean" mkclean.c utf8_path.c)
```

Register a test in `corec/tests/CMakeLists.txt` the same way the current tests are registered:

```cmake
add_executable("buf_test" buf_test.c)
target_link_libraries("buf_test" PUBLIC "corec")
```

Name the pair together (`utf8_path.c`, `utf8_path.h`). The `.c` includes its own header first.

### Prefixes and header guards

Public functions, types, and macros use a short module prefix (`utf8_`, `cli_`, `buf_`) so they do not collide with corec, libebml2, or libmatroska2.

Each public header has one include guard, `FORK_<MODULE>_H`:

```c
#ifndef FORK_UTF8_PATH_H
#define FORK_UTF8_PATH_H
/* declarations */
#endif
```

Do not start a guard with an underscore. Identifiers like `__UTF8_PATH_H` are reserved. Upstream headers use an older guard style; new fork headers use `FORK_<MODULE>_H`.

### Ownership and memory

The header comment on every allocating function says who allocates and who frees.

- Pair a create function with a free function, or state that the caller owns the pointer and must `free` it.
- Check every `malloc`, `calloc`, and `realloc` result before use.
- On `realloc` failure the original block is still valid. Keep the old pointer until the returned pointer is non-NULL. Assigning `p = realloc(p, n)` drops the only copy of `p` when allocation fails.
- If a later step in the same function fails, free every block that function already allocated, then return an error.
- Free only memory this call owns. Do not free stack memory or string literals.

### C17, macOS, and Windows 10

New code is C17. The root `CMakeLists.txt` sets `CMAKE_C_STANDARD` to 17 and `CMAKE_C_STANDARD_REQUIRED` to `ON`. The `dev` preset sets the same values. `DEV_MODE` turns compiler extensions off. Fork code compiles as ISO C17.

Ship both macOS and Windows 10.

- Prefer the C standard library.
- A platform-only call sits behind `#if defined(_WIN32)` or `#if defined(__APPLE__)`, and the other OS has a real branch in that module or a sibling file.
- POSIX-only calls (`unistd.h`, `open`, `mmap`) stay in the non-Windows branch. Win32-only calls (`CreateFileW`, `MultiByteToWideChar`) stay in the `_WIN32` branch.
- Stay within the macOS deployment floor in `CMAKE_OSX_DEPLOYMENT_TARGET` (10.11 unless the cache sets another value). A newer OS API needs a guard and a fallback.
- Treat UTF-8 as the encoding for paths and CLI text. Keep Windows wide-character APIs inside the guarded helper.

## clang-format and clang-tidy on changed files only

Both tools read the config at the repo root. Run them on files added or changed relative to `origin/master`. The diff filter `ACMRT` is added, copied, modified, renamed, and type changed. Deleted paths are left out.

`.clang-format` sets:

- `BasedOnStyle: LLVM`
- `IndentWidth: 4`
- `UseTab: Never`
- `BreakBeforeBraces: Allman`
- `ColumnLimit: 100`
- `AllowShortFunctionsOnASingleLine: Empty` (a function shares one line only when its body is empty)

`.clang-tidy` enables `clang-analyzer-*`, `bugprone-sizeof-expression`, `bugprone-macro-parentheses`, and `bugprone-suspicious-realloc-usage`. It does not enable `readability-*` or `modernize-*`. `WarningsAsErrors` is unset, so tidy reports findings and does not fail the process for them.

### clang-format

From the repo root, with a POSIX shell:

```sh
git diff --name-only --diff-filter=ACMRT origin/master -- '*.c' '*.h' |
while IFS= read -r f; do
  [ -n "$f" ] || continue
  case "$f" in
    libmatroska2/tremor/*|libmatroska2/lzokay/*) continue ;;
  esac
  [ -f "$f" ] || continue
  clang-format -i -- "$f"
done
```

To see diffs for a single file and write nothing:

```sh
clang-format --dry-run --Werror -- path/to/file.c
```

### clang-tidy

`clang-tidy` needs the compilation database from the `dev` preset. Configure once:

```sh
cmake --preset dev -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
```

That writes `build/dev/compile_commands.json`. Then check changed `.c` files. Headers are analyzed when a changed `.c` includes them. Running tidy on a header alone has no compile command and is the wrong target.

```sh
git diff --name-only --diff-filter=ACMRT origin/master -- '*.c' '*.h' |
while IFS= read -r f; do
  [ -n "$f" ] || continue
  case "$f" in
    *.h) continue ;;
    libmatroska2/tremor/*|libmatroska2/lzokay/*) continue ;;
  esac
  [ -f "$f" ] || continue
  clang-tidy -p build/dev -- "$f"
done
```

Findings are for that file (and the headers it includes), not for the rest of the tree.

### PowerShell on Windows 10

Format:

```powershell
git diff --name-only --diff-filter=ACMRT origin/master -- '*.c' '*.h' | ForEach-Object {
  if (-not $_) { return }
  if ($_ -like 'libmatroska2/tremor/*' -or $_ -like 'libmatroska2/lzokay/*') { return }
  if (-not (Test-Path -LiteralPath $_)) { return }
  clang-format -i -- $_
}
```

Tidy, after the same `cmake --preset dev -DCMAKE_EXPORT_COMPILE_COMMANDS=ON`:

```powershell
git diff --name-only --diff-filter=ACMRT origin/master -- '*.c' '*.h' | ForEach-Object {
  if (-not $_ -or $_ -notlike '*.c') { return }
  if ($_ -like 'libmatroska2/tremor/*' -or $_ -like 'libmatroska2/lzokay/*') { return }
  if (-not (Test-Path -LiteralPath $_)) { return }
  clang-tidy -p build/dev -- $_
}
```

### Do not format the tree

Never run `clang-format -i` across the whole tree. Do not use any of these:

```sh
clang-format -i .
find . \( -name '*.c' -o -name '*.h' \) -exec clang-format -i {} +
git ls-files '*.c' '*.h' | xargs clang-format -i
```

In-place format and tidy stay on the `git diff --name-only --diff-filter=ACMRT origin/master` list, with vendored `tremor/` and `lzokay/` skipped.
