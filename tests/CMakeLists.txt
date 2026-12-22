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
function(add_mkv_test name)
    file(MAKE_DIRECTORY "${mkv_work_root}/${name}")
    set(guard_args)
    if(APPLE AND name MATCHES "_unicode_")
        # WILL_FAIL inverts a normal non-zero exit. A crash must not look like
        # that expected failure, so the driver is told to surface crashes.
        list(APPEND guard_args "-DWILL_FAIL_GUARD=1")
    endif()
    add_test(
        NAME "${name}"
        COMMAND
            "${CMAKE_COMMAND}"
            "-DCASE=${name}"
            "-DGEN=$<TARGET_FILE:gen_minimal_mkv>"
            "-DMKVALIDATOR=$<TARGET_FILE:mkvalidator>"
            "-DMKCLEAN=$<TARGET_FILE:mkclean>"
            "-DMKPARTS=$<TARGET_FILE:mkparts>"
            "-DFIXTURES=${mkv_fixtures}"
            "-DWORK=${mkv_work_root}/${name}"
            ${guard_args}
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

if(APPLE)
    # Issue #22: these names make the tools exit -2/254 on Apple. Remove
    # WILL_FAIL when #22 is fixed.
    set_tests_properties(
        mkvalidator_unicode_nfc
        mkvalidator_unicode_nfd
        mkvalidator_unicode_endash
        mkvalidator_unicode_jp
        mkclean_unicode_nfc
        mkclean_unicode_nfd
        mkclean_unicode_endash
        mkclean_unicode_jp
        PROPERTIES WILL_FAIL TRUE
    )
endif()
