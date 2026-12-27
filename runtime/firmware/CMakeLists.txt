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
    execute_process(
        COMMAND git -c safe.directory=* -C "${CMAKE_CURRENT_LIST_DIR}" rev-parse --short=7 HEAD
        OUTPUT_VARIABLE fw_commit OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE fw_git_rc ERROR_QUIET)
    string(TIMESTAMP fw_now "%Y.%m.%d-%H%M")
    string(LENGTH "${fw_commit}" fw_commit_len)
    if(fw_git_rc EQUAL 0 AND fw_commit_len EQUAL 7 AND fw_commit MATCHES "^[0-9a-f]+$")
        set(PROJECT_VER "${fw_now}·${fw_commit}")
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
