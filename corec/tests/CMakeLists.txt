add_executable("string_test" string_test.c)
target_link_libraries("string_test" PUBLIC "corec")
if(UNIX)
  # string_test.c calls POSIX strcasecmp without including <strings.h>.
  # DEV_MODE uses -std=c17 and -Werror=implicit-function-declaration.
  target_compile_options("string_test" PRIVATE -include strings.h)
endif()
if (CYGWIN)
# if CMake wasn't this piece of shit this would simply work
  target_link_libraries("string_test" PRIVATE iconv)
endif (CYGWIN)

add_executable("file_test" file_test.c)
target_link_libraries("file_test" PUBLIC "corec")

add_executable("node_test" node_test.c)
target_link_libraries("node_test" PUBLIC "corec")

# Issue #12: huge sizes must fail without wrapping the allocation.
# CTest registration is in tests/CMakeLists.txt, after enable_testing().
add_executable("array_overflow_test" array_overflow_test.c)
target_link_libraries("array_overflow_test" PUBLIC "corec")

# Issue #5: removing a notify item from its own callback must not crash.
# CTest registration is in tests/CMakeLists.txt, after enable_testing().
add_executable("node_notify_test" node_notify_test.c)
target_link_libraries("node_notify_test" PUBLIC "corec")

# Issue #15: unaligned void* loads must match aligned results under UBSan.
# CTest registration is in tests/CMakeLists.txt, after enable_testing().
add_executable("unaligned_pun_test" unaligned_pun_test.c)
target_link_libraries("unaligned_pun_test" PUBLIC "corec")

# Issue #76: iconv success must not write a NUL past an exact-fit buffer.
# CTest registration is in tests/CMakeLists.txt, after enable_testing().
add_executable("charconvert_nul_test" charconvert_nul_test.c)
target_link_libraries("charconvert_nul_test" PUBLIC "corec")

# add_executable("parser_test" parser_test.c)
# target_link_libraries("parser_test" PUBLIC "corec_parser")
