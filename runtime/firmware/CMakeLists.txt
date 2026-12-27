# Source-built FlightWall firmware, skeleton stage.
# ESP-IDF v4.4.7 deliberately: it is the SDK the installed stock bootloader was
# built from (byte-identical match recorded in OTA-TEST-REPORT.md), so app
# images from this project are loaded by that bootloader without replacing it.
cmake_minimum_required(VERSION 3.16)

# HUB75 panel library, pinned to the commit the vendor firmware used (PANEL.md).
set(FW_HUB75_DIR "${CMAKE_CURRENT_LIST_DIR}/../build/deps/hub75")
set(FW_HUB75_COMMIT "4de6007534d9f7585b8518346f86d81573ce232c")
if(NOT EXISTS "${FW_HUB75_DIR}/.git/HEAD")
    message(FATAL_ERROR "HUB75 library missing. Run: py runtime/firmware/tools/fetch_deps.py")
endif()
file(READ "${FW_HUB75_DIR}/.git/HEAD" fw_hub75_head)
string(STRIP "${fw_hub75_head}" fw_hub75_head)
if(NOT fw_hub75_head STREQUAL FW_HUB75_COMMIT)
    message(FATAL_ERROR "HUB75 library is at ${fw_hub75_head}, expected ${FW_HUB75_COMMIT}. Run tools/fetch_deps.py")
endif()
set(EXTRA_COMPONENT_DIRS "${FW_HUB75_DIR}")

# Build id: the app version is "<build date>-<HHMM>·<short commit>",
# e.g. 2026.12.27-1035·c28e2f0 (main/build_id.h). PROJECT_VER lands in
# the app description inside the image, so the dashboard reads it from the
# running image and installer/tools/release_update.py copies the same string
# into latest.json's signed "version" -- image and manifest cannot disagree.
# OTA newer/rollback still compare the description's build time ("built"),
# never this string. Derived here, at configure time, so CI and the release
# workflow need no version plumbing; a fresh checkout (both workflows) stamps
# the build's own minute and the commit being compiled. FW_BUILD_ID in the
# environment pins it instead (reproducible rebuilds). Without git (a source
# tarball) PROJECT_VER stays unset and the version falls back to "1".
if(DEFINED ENV{FW_BUILD_ID} AND NOT "$ENV{FW_BUILD_ID}" STREQUAL "")
    if(NOT "$ENV{FW_BUILD_ID}" MATCHES "^[0-9][0-9][0-9][0-9]\\.[0-9][0-9]\\.[0-9][0-9]-[0-9][0-9][0-9][0-9]·[0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]$")
        message(FATAL_ERROR "FW_BUILD_ID '$ENV{FW_BUILD_ID}' is not YYYY.MM.DD-HHMM·<7 hex> (main/build_id.h)")
    endif()
    set(PROJECT_VER "$ENV{FW_BUILD_ID}")
else()
    # Do not rely on a git binary: in the CI/release container the rev-parse
    # below failed silently and every published image fell back to version
    # "1" (dashboard "Installed: 1 (built ...)", manifest version "1"), even
    # though the dashboard and manifest code were correct. Take the commit
    # from GITHUB_SHA when Actions provides it, else git, else read .git
    # directly (detached HEAD holds the SHA; a branch HEAD names a ref file
    # or a packed-refs entry).
    set(fw_commit "")
    if(DEFINED ENV{GITHUB_SHA} AND "$ENV{GITHUB_SHA}" MATCHES "^[0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]+$")
        string(SUBSTRING "$ENV{GITHUB_SHA}" 0 7 fw_commit)
    endif()
    if(fw_commit STREQUAL "")
        execute_process(
            COMMAND git -c safe.directory=* -C "${CMAKE_CURRENT_LIST_DIR}" rev-parse --short=7 HEAD
            OUTPUT_VARIABLE fw_commit OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE fw_git_rc ERROR_QUIET)
        if(NOT fw_git_rc EQUAL 0)
            set(fw_commit "")
        endif()
    endif()
    if(fw_commit STREQUAL "")
        set(fw_git_dir "${CMAKE_CURRENT_LIST_DIR}/../../.git")
        if(EXISTS "${fw_git_dir}" AND NOT IS_DIRECTORY "${fw_git_dir}")
            file(READ "${fw_git_dir}" fw_git_file)
            string(REGEX MATCH "gitdir: ([^\r\n]+)" _ "${fw_git_file}")
            if(CMAKE_MATCH_1)
                set(fw_git_dir "${CMAKE_MATCH_1}")
                if(NOT IS_ABSOLUTE "${fw_git_dir}")
                    set(fw_git_dir "${CMAKE_CURRENT_LIST_DIR}/../../${fw_git_dir}")
                endif()
            endif()
        endif()
        if(EXISTS "${fw_git_dir}/HEAD")
            file(READ "${fw_git_dir}/HEAD" fw_head)
            string(STRIP "${fw_head}" fw_head)
            if(fw_head MATCHES "^[0-9a-f]+$")
                string(SUBSTRING "${fw_head}" 0 7 fw_commit)
            elseif(fw_head MATCHES "^ref: (.+)$")
                set(fw_ref "${CMAKE_MATCH_1}")
                if(EXISTS "${fw_git_dir}/${fw_ref}")
                    file(READ "${fw_git_dir}/${fw_ref}" fw_sha)
                    string(STRIP "${fw_sha}" fw_sha)
                    string(SUBSTRING "${fw_sha}" 0 7 fw_commit)
                elseif(EXISTS "${fw_git_dir}/packed-refs")
                    file(STRINGS "${fw_git_dir}/packed-refs" fw_packed)
                    foreach(fw_line IN LISTS fw_packed)
                        if(fw_line MATCHES "^([0-9a-f]+) ${fw_ref}$")
                            string(SUBSTRING "${CMAKE_MATCH_1}" 0 7 fw_commit)
                        endif()
                    endforeach()
                endif()
            endif()
        endif()
    endif()
    string(TIMESTAMP fw_now "%Y.%m.%d-%H%M")
    string(LENGTH "${fw_commit}" fw_commit_len)
    if(fw_commit_len EQUAL 7 AND fw_commit MATCHES "^[0-9a-f]+$")
        set(PROJECT_VER "${fw_now}·${fw_commit}")
    elseif(DEFINED ENV{GITHUB_ACTIONS} OR DEFINED ENV{CI})
        # A CI/release image without a build id is the bug above: fail the
        # build instead of publishing another anonymous version "1".
        message(FATAL_ERROR "freebirdwall: no commit for the build id in CI; refusing to build version \"1\"")
    else()
        message(WARNING "freebirdwall: no git commit for the build id; app version falls back to \"1\"")
    endif()
endif()
if(DEFINED PROJECT_VER)
    message(STATUS "freebirdwall build id (PROJECT_VER): ${PROJECT_VER}")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# Logos are 32x32 on the wall (fw_logo.h): one setting for every component.
idf_build_set_property(COMPILE_DEFINITIONS "-DFW_LOGO_MAX_SIDE=32" APPEND)
project(freebirdwall)
