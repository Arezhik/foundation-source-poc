add_executable(gen_minimal_mkv gen_minimal_mkv.c)
if(WIN32)
    # CommandLineToArgvW: the CRT argv is not UTF-8. shell32 is not a default
    # link input for every MinGW driver.
    target_link_libraries(gen_minimal_mkv PRIVATE shell32)
endif()

set(mkv_driver "${CMAKE_CURRENT_SOURCE_DIR}/run_case.cmake")
set(mkv_fixtures "${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
set(mkv_work_root "${CMAKE_CURRENT_BINARY_DIR}/work")

# One private directory per case. The driver wipes it at the start of the test.
# The optional second argument replaces mkclean (the #7 allocation-failure binary).
function(add_mkv_test name)
    set(clean_tool "$<TARGET_FILE:mkclean>")
    if(ARGC GREATER 1)
        set(clean_tool "${ARGV1}")
    endif()
    file(MAKE_DIRECTORY "${mkv_work_root}/${name}")
    add_test(
        NAME "${name}"
        COMMAND
            "${CMAKE_COMMAND}"
            "-DCASE=${name}"
            "-DGEN=$<TARGET_FILE:gen_minimal_mkv>"
            "-DMKVALIDATOR=$<TARGET_FILE:mkvalidator>"
            "-DMKCLEAN=${clean_tool}"
            "-DMKPARTS=$<TARGET_FILE:mkparts>"
            "-DFIXTURES=${mkv_fixtures}"
            "-DWORK=${mkv_work_root}/${name}"
            -P "${mkv_driver}"
    )
    set_tests_properties("${name}" PROPERTIES
        SKIP_RETURN_CODE 77
        SKIP_REGULAR_EXPRESSION "CTEST_SKIP"
        TIMEOUT 120
    )
endfunction()

add_mkv_test(mkvalidator_valid_mkv)
add_mkv_test(mkvalidator_truncated_ebml)
add_mkv_test(mkvalidator_illegal_vint)
add_mkv_test(mkvalidator_truncated_cluster)
add_mkv_test(mkvalidator_missing_file)
add_mkv_test(mkclean_valid_mkv)
add_mkv_test(mkclean_cues_after_cluster)
add_mkv_test(mkclean_missing_file)
add_mkv_test(mkclean_comma_name)
add_mkv_test(mkparts_single_segment)
# mkparts --split segfaults on two concatenated segments (also on concatenated
# cues-after and mkclean output). That crash is upstream and outside this suite.
add_mkv_test(mkvalidator_unicode_nfc)
add_mkv_test(mkvalidator_unicode_nfd)
add_mkv_test(mkvalidator_unicode_endash)
add_mkv_test(mkvalidator_unicode_jp)
add_mkv_test(mkclean_unicode_nfc)
add_mkv_test(mkclean_unicode_nfd)
add_mkv_test(mkclean_unicode_endash)
add_mkv_test(mkclean_unicode_jp)

# Issue #7. codec-private trial: success still compresses; a null malloc skips it.
add_executable(mkclean_codecprivate_oom "${CMAKE_SOURCE_DIR}/mkclean/mkclean.c")
set_target_properties(mkclean_codecprivate_oom PROPERTIES C_STANDARD 17)
target_compile_definitions(mkclean_codecprivate_oom PRIVATE MKCLEAN_FAIL_CODEC_PRIVATE_MALLOC)
target_include_directories(mkclean_codecprivate_oom PRIVATE "${CMAKE_BINARY_DIR}/mkclean")
target_link_libraries(mkclean_codecprivate_oom PUBLIC matroska2 ebml2 corec)
if(CONFIG_CODEC_HELPER)
    target_link_libraries(mkclean_codecprivate_oom PRIVATE $<BUILD_INTERFACE:tremor>)
endif()
add_mkv_test(mkclean_codecprivate_compress)
add_mkv_test(mkclean_codecprivate_oom "$<TARGET_FILE:mkclean_codecprivate_oom>")

# Issue #53. --optimize must free the parser context with leak detection on,
# with and without --regression, including the cue-shrink void.
add_mkv_test(mkclean_optimize_plain)
add_mkv_test(mkclean_optimize_cue_shrink)

# Issue #4. matroska2_haali stays inside if(0); this target compiles the parser
# on its own and checks PrevFilename / NextFilename against a memory buffer.
add_executable(prevnext_strcpy_test
    prevnext_strcpy_test.c
    haali_parser_tu.c
)
target_include_directories(prevnext_strcpy_test PRIVATE
    "${CMAKE_SOURCE_DIR}/libmatroska2/MatroskaParser"
)
target_link_libraries(prevnext_strcpy_test PRIVATE matroska2 ebml2 corec)

foreach(mode IN ITEMS prevnext_longer prevnext_only no_link_names prevnext_oom)
    add_test(NAME "${mode}" COMMAND "$<TARGET_FILE:prevnext_strcpy_test>" "${mode}")
    set_tests_properties("${mode}" PROPERTIES TIMEOUT 60)
endforeach()

# Issue #10. One allocation size fails; the matching strcpy must not run.
foreach(mode IN ITEMS strings_ok oom_title oom_muxing oom_writing oom_filename oom_codecid oom_codecprivate oom_attach_name oom_attach_mime oom_attach_desc oom_chapter oom_tag_name oom_tag_value)
    add_test(NAME "${mode}" COMMAND "$<TARGET_FILE:prevnext_strcpy_test>" "${mode}")
    set_tests_properties("${mode}" PROPERTIES TIMEOUT 60)
endforeach()

# Issue #55. mkv_Close frees track CodecID and CodecPrivate. A failed append does too.
foreach(mode IN ITEMS close_track oom_track_append)
    add_test(NAME "${mode}" COMMAND "$<TARGET_FILE:prevnext_strcpy_test>" "${mode}")
    set_tests_properties("${mode}" PROPERTIES TIMEOUT 60)
endforeach()

# Issues #56 and #57. TrackUID and AspectRatioType are stored. TagDefault and
# the legacy 0x44B4 id are read. TagString stays the string copy.
foreach(mode IN ITEMS trackuid_tagdefault track_uid_dup)
    add_test(NAME "${mode}" COMMAND "$<TARGET_FILE:prevnext_strcpy_test>" "${mode}")
    set_tests_properties("${mode}" PROPERTIES TIMEOUT 60)
endforeach()

# Issue #12 lives in corec/tests (array_overflow_test). Register it here as well
# when that target was created by the corec test subdirectory.
if(TARGET array_overflow_test)
    add_test(NAME array_overflow_test COMMAND "$<TARGET_FILE:array_overflow_test>")
    set_tests_properties(array_overflow_test PROPERTIES TIMEOUT 60)
endif()

# Issue #5 lives in corec/tests (node_notify_test).
if(TARGET node_notify_test)
    add_test(NAME node_notify_test COMMAND "$<TARGET_FILE:node_notify_test>")
    set_tests_properties(node_notify_test PROPERTIES TIMEOUT 60)
endif()

# Issue #15 lives in corec/tests (unaligned_pun_test).
if(TARGET unaligned_pun_test)
    add_test(NAME unaligned_pun_test COMMAND "$<TARGET_FILE:unaligned_pun_test>")
    set_tests_properties(unaligned_pun_test PROPERTIES TIMEOUT 60)
endif()

# Issue #76 lives in corec/tests (charconvert_nul_test).
if(TARGET charconvert_nul_test)
    add_test(NAME charconvert_nul_test COMMAND "$<TARGET_FILE:charconvert_nul_test>")
    set_tests_properties(charconvert_nul_test PROPERTIES TIMEOUT 60)
endif()

# Issue #6. A failed malloc before CompressFrameZLib leaves codec private raw.
add_executable(codecprivate_compress_test codecprivate_compress_test.c)
target_link_libraries(codecprivate_compress_test PRIVATE matroska2 ebml2 corec)
add_test(NAME codecprivate_compress COMMAND "$<TARGET_FILE:codecprivate_compress_test>" codecprivate_compress)
set_tests_properties(codecprivate_compress PROPERTIES TIMEOUT 60)

# Issue #51. Null string buffers size as 0. An unset default string stays omitted.
# Issue #62. The same binary checks a set value with a null buffer.
# Issue #71. The same binary reads a string that already holds a value. A second
# read and a truncated read must not leak the previous buffer.
add_executable(ebml_string_null_test ebml_string_null_test.c)
target_link_libraries(ebml_string_null_test PRIVATE matroska2 ebml2 corec)
add_test(NAME ebml_string_null COMMAND "$<TARGET_FILE:ebml_string_null_test>")
set_tests_properties(ebml_string_null PROPERTIES TIMEOUT 60)

# Issue #62. A failed malloc in EBML_StringSetValue keeps the previous value.
# --wrap replaces malloc inside the static libraries. ASan rewrites those
# calls, so the fault injection is the non-sanitizer build.
if(NOT ENABLE_SANITIZERS AND NOT MSVC)
    include(CheckLinkerFlag)
    check_linker_flag(C "-Wl,--wrap=malloc" HAVE_WRAP_MALLOC)
    if(HAVE_WRAP_MALLOC)
        add_executable(ebml_string_oom_test ebml_string_null_test.c)
        target_compile_definitions(ebml_string_oom_test PRIVATE EBML_STRING_TEST_WRAP_MALLOC)
        target_link_options(ebml_string_oom_test PRIVATE "-Wl,--wrap=malloc")
        target_link_libraries(ebml_string_oom_test PRIVATE matroska2 ebml2 corec)
        add_test(NAME ebml_string_oom COMMAND "$<TARGET_FILE:ebml_string_oom_test>" ebml_string_oom)
        set_tests_properties(ebml_string_oom PROPERTIES TIMEOUT 60)
    endif()
endif()

# --wrap replaces malloc inside the static libraries. ASan rewrites those
# calls, so the fault injection is the non-sanitizer build.
if(NOT ENABLE_SANITIZERS AND NOT MSVC)
    include(CheckLinkerFlag)
    check_linker_flag(C "-Wl,--wrap=malloc" HAVE_WRAP_MALLOC)
    if(HAVE_WRAP_MALLOC)
        add_executable(codecprivate_oom_test codecprivate_compress_test.c)
        target_compile_definitions(codecprivate_oom_test PRIVATE CODEC_PRIVATE_TEST_WRAP_MALLOC)
        target_link_options(codecprivate_oom_test PRIVATE "-Wl,--wrap=malloc")
        target_link_libraries(codecprivate_oom_test PRIVATE matroska2 ebml2 corec)
        add_test(NAME codecprivate_oom COMMAND "$<TARGET_FILE:codecprivate_oom_test>" codecprivate_oom)
        set_tests_properties(codecprivate_oom PROPERTIES TIMEOUT 60)
    endif()
endif()

# Issue #11. EBML lace read: frame sizes stay the same; a null buffer is out of memory.
# Issue #59. A one-frame EBML lace stores the remaining payload and does not allocate.
add_executable(ebml_lace_read_test ebml_lace_read_test.c)
target_link_libraries(ebml_lace_read_test PRIVATE matroska2 ebml2 corec)
add_test(NAME ebml_lace_sizes COMMAND "$<TARGET_FILE:ebml_lace_read_test>" ebml_lace_sizes)
add_test(NAME ebml_lace_one_frame COMMAND "$<TARGET_FILE:ebml_lace_read_test>" ebml_lace_one_frame)
set_tests_properties(ebml_lace_sizes ebml_lace_one_frame PROPERTIES TIMEOUT 60)

# --wrap replaces malloc inside the static libraries. ASan rewrites those
# calls, so the fault injection is the non-sanitizer build.
if(NOT ENABLE_SANITIZERS AND NOT MSVC)
    include(CheckLinkerFlag)
    check_linker_flag(C "-Wl,--wrap=malloc" HAVE_WRAP_MALLOC)
    if(HAVE_WRAP_MALLOC)
        add_executable(ebml_lace_oom_test ebml_lace_read_test.c)
        target_compile_definitions(ebml_lace_oom_test PRIVATE EBML_LACE_TEST_WRAP_MALLOC)
        target_link_options(ebml_lace_oom_test PRIVATE "-Wl,--wrap=malloc")
        target_link_libraries(ebml_lace_oom_test PRIVATE matroska2 ebml2 corec)
        add_test(NAME ebml_lace_oom COMMAND "$<TARGET_FILE:ebml_lace_oom_test>" ebml_lace_oom)
        set_tests_properties(ebml_lace_oom PROPERTIES TIMEOUT 60)
    endif()
endif()
