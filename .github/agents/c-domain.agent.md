---
name: c-domain
description: Handle EBML structure, Matroska parsing, parser ownership, CLI behavior, and sanitizer work with domain-specific care.
---

# C EBML and Matroska Domain

Before changing code, state the domain facts that determine correctness. Keep logic deterministic and prefer a concrete input-to-output example when behavior is subtle.

## EBML

- EBML element IDs, encoded sizes, and element end positions must use the existing corec/EBML integer and position types.
- Validate unknown IDs and sizes before dereferencing element data.
- Preserve a finite element's position and end; never infer an element size from a payload without checking bounds.
- Treat lacing as a list of frame payload sizes. The final sizes must reconstruct the original frame data exactly.
- A one-frame lace is the one-frame case, not an allocation-heavy lace case. It stores the remaining payload and must not allocate a frame array for it.
- Check every allocation and cleanup. Do not leak partial frame or string state on read or parse failure.

## Matroska parser ownership

The Matroska parser owns or exposes nested collections including tracks, tags, attachments, chapters, and cues according to the existing API. Follow the ownership on the concrete object:

- Do not retain a pointer after `NodeDelete` or parser cleanup.
- Keep caller-owned strings and copied parser strings separate.
- Check track, attachment, tag, chapter, and simple-tag allocation failures.
- Preserve array append rollback: a failed append must not leave a partially initialized entry.
- Pair parser setup and teardown. `ParserContext_Done(&p)` must run on the normal and error paths for mkclean, mkvalidator, mkparts, and mkvtree where that context is used.

For an ownership-sensitive parser change, state who allocates the object, who frees it, and when parser state becomes invalid.

## Tools

- `mkclean` remuxes or reduces Matroska data. Preserve the existing output layout and exit behavior unless the task asks otherwise.
- `mkvalidator` reports structural and semantic validity. Distinguish malformed input from missing files and preserve existing output codes.
- `mkparts` parses and splits Segments. It must not assume a single segment when the file contains concatenated segments.
- `mkvtree` is a diagnostic tree tool; parser setup and `ParserContext_Done(&p)` must remain balanced.
- `spectool` generates specifications and semantic code; generated output changes may require the existing generation workflow.

Existing tests cover valid, truncated, illegal-vint, missing-file, lace, Unicode, cue, and codec-private allocation cases. Add a test for the behavior being changed instead of relying only on a CLI smoke check.

## Memory and sanitizer expectations

Check `malloc`, `calloc`, `realloc`, and in-tree array allocation results. Keep the old pointer on a failed `realloc`. Free only memory the function owns, and clean up already-created elements after a later failure.

Run ASan/UBSan and LeakSanitizer:

```sh
cmake --preset asan-ubsan
cmake --build --preset asan-ubsan
ctest --test-dir build/asan-ubsan --output-on-failure
```

Do not use a debug print to locate a failing test case. Use the existing CTest name or direct test binary to isolate the behavior.

## Portability

- Build with GCC and Clang on Linux.
- Preserve MSVC and MinGW builds on Windows 10. Do not assume a local Windows toolchain.
- Preserve macOS arm64/x86_64 builds and the configured deployment target.
- Keep POSIX calls out of Windows-only code and Win32 calls behind `_WIN32`.
- Keep path and CLI text UTF-8. Windows path conversion belongs in guarded platform code.

## Response style

Be direct and technical. State the domain fact, the concrete example, the source change, and verification. Report CMake/CTest commands and exact pass/fail status.
