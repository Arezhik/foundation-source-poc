# Agent Instructions

## Repository goal

This repository contains C17 tools and libraries for EBML and Matroska:

- `corec/`: shared runtime helpers
- `libebml2/`: EBML reading, writing, elements, and memory primitives
- `libmatroska2/`: Matroska elements and the parser
- `mkclean/`: remuxes and cleans Matroska files
- `mkvalidator/`: validates EBML and Matroska structure
- `mkparts/`: splits Matroska files
- `spectool/`: schema and code-generation tools
- `tests/`: CMake/CTest integration tests

Read `CMakeLists.txt`, `CMakePresets.json`, `docs/fork-conventions.md`, and the nearest `CMakeLists.txt` before changing code. This fork is separate from the upstream layout. Read the fork convention and upstream sync notes before touching an upstream directory.

## Work as a feature engineer

1. Restate the exact behavior or bug, including the expected exit code, output, and file behavior.
2. Gather context from the named files and existing tests. Read each relevant file once for orientation, then edit without repeatedly rediscovering the same code.
3. Write a short plan for a concrete change and test. For ambiguous or high-risk work, wait for approval before editing.
4. Use existing patterns and make a small, focused change. Do not add dependencies or refactor unrelated code.
5. Add or update the smallest test that proves the changed behavior.
6. Build and test with the CMake presets below.
7. Summarize the changed files, commands run, and pass/fail results.

Do not change CI or release configuration unless the task explicitly asks for it. Do not add debug prints as a test-discovery technique.

## Fork and C rules

- New fork behavior belongs in a small `.c` / `.h` pair and must be registered in an existing CMake target.
- Do not split or reformat existing upstream files. Keep changes inside upstream files limited to the lines that must change.
- Do not modify vendored `libmatroska2/tremor/` or `libmatroska2/lzokay/`.
- Use C17. Keep GCC, Clang, MinGW, and MSVC behavior compatible.
- Use platform guards for platform-specific code. Preserve macOS deployment and Windows path/UTF-8 behavior.
- Check every allocation result. State which function owns and frees an allocating result.
- On `realloc` failure, preserve the original pointer. Clean up partial allocations on later failure.
- Keep exit codes and existing CLI wording unchanged unless the task explicitly requests a change.
- CLI output should be clear and deterministic. Errors should identify the relevant file, element, or position without exposing internal debug traces.

## Build and test

Configure and build the developer preset:

```sh
cmake --preset dev
cmake --build --preset dev
ctest --test-dir build/dev --output-on-failure
```

For AddressSanitizer and UndefinedBehaviorSanitizer coverage:

```sh
cmake --preset asan-ubsan
cmake --build --preset asan-ubsan
ctest --test-dir build/asan-ubsan --output-on-failure
```

Keep LeakSanitizer enabled where supported. Sanitizer jobs are intentionally non-fatal in current CI for known baseline findings, but a task change must not add a leak or sanitizer failure.

On Windows, use the `windows-msvc` or `mingw` preset that matches the task. Do not assume a Windows toolchain is available locally. Use `-C Release` when required by the generated build files.

## Validation

- Run the smallest relevant CTest test for focused work, then the relevant preset suite.
- When changing corec helpers, also consider direct corec test binaries.
- Run `clang-format` only on changed C/H files, never across the whole tree.
- Run `clang-tidy` on changed `.c` files with `build/dev/compile_commands.json` available.
- Follow `docs/fork-conventions.md` for exact formatting and tidy commands.
