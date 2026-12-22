cmake_minimum_required(VERSION 3.21)

project("foundation sources" LANGUAGES C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(CONFIG_MATROSKA2 "Build libmatroska2 and tools" ON)
option(DEV_MODE "Developer mode with extra compilation checks" OFF)

if(NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "10.11" CACHE STRING "macOS deployment target")
endif()

include(CheckCCompilerFlag)
include(CMakeParseArguments)
function(add_c_flag_if_supported)
  foreach(flagname ${ARGN})
    string(REPLACE "-" "_" TEST_RESULT ${flagname})
    string(REPLACE "=" "_" TEST_RESULT ${TEST_RESULT})
    check_c_compiler_flag(${flagname} HAVE_FLAG_${TEST_RESULT})
    # message(STATUS "supported ${flagname}: ${HAVE_FLAG_${TEST_RESULT}}")

    if (HAVE_FLAG_${TEST_RESULT})
      add_compile_options(${flagname})
    endif()
  endforeach()
endfunction()

if(DEV_MODE)
  message(STATUS "Using developer mode for ${CMAKE_C_COMPILER_ID} ${CMAKE_C_COMPILER_VERSION}")
  set(CMAKE_C_EXTENSIONS OFF)
  add_c_flag_if_supported(-Wno-error=unused-command-line-argument
                          -Wall -Wextra -Wpedantic -Wfatal-errors -fstack-protector-strong
                          -Wcast-align
                          -Werror=missing-field-initializers
                          -Werror=excess-initializers
                          -Werror=strict-aliasing
                          -Werror=array-bounds
                          -Werror=format
                          -Werror=incompatible-pointer-types
                          -Werror=restrict
                          -Werror=int-conversion
                          -Werror=implicit-int
                          -Werror=return-mismatch
                          -Werror=declaration-missing-parameter-type
                          -Werror=switch
                          -Werror=return-type
                          -Werror=strict-prototypes
                          -Werror=implicit-function-declaration
                          # MSVC
                          -W4
                          -we4013 # undefined; assuming extern returning int
                          -we4005 # macro redefinition
                          -wd4100 # unreferenced formal parameter
                          -wd4200 # nonstandard extension used: zero-sized array in struct/union
                          )
endif()

add_subdirectory("corec")
add_subdirectory("libebml2")
if(CONFIG_MATROSKA2)
    add_subdirectory("libmatroska2")
    add_subdirectory("mkvalidator")
    add_subdirectory("mkclean")
    add_subdirectory("mkparts")
endif(CONFIG_MATROSKA2)

# include(CTest) defines BUILD_TESTING (default ON) and calls enable_testing()
# when that option is ON. The tools exist only when CONFIG_MATROSKA2 is ON.
include(CTest)
if(CONFIG_MATROSKA2 AND BUILD_TESTING)
    enable_testing()
    add_subdirectory("tests")
endif()
