# Writes AVTailVersion.h from AVTailVersion.h.in with the git state of the
# source tree. Runs as a script (cmake -P) on every build - see the target
# AVTailVersionHeader in src/AVTail/CMakeLists.txt - so the version always
# names the commit the EXE was built from. configure_file() only rewrites the
# header when its content changes, so an unchanged state rebuilds nothing.
#
# Inputs (-D): SOURCE_DIR, TEMPLATE, OUTPUT, VERSION_MAJOR, VERSION_MINOR,
# VERSION_PATCH.
#
# Result:
#   AVTAIL_VERSION_BUILD  - number of commits up to HEAD (4th numeric field of
#                           VERSIONINFO, 16 bit, clamped to 65535), 0 without git
#   AVTAIL_VERSION_STRING - "1.0.0.a1b2c3", plus "+" when tracked files have
#                           uncommitted changes; "1.0.0.unknown" without git
#   AVTAIL_FILE_VERSION   - "1.0.0.220" (commit count as 4th field, [19])

set(GIT_HASH "unknown")
set(GIT_COUNT 0)
set(GIT_DIRTY "")

find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${SOURCE_DIR}" rev-parse --short=6 HEAD
                    OUTPUT_VARIABLE hash RESULT_VARIABLE hashResult
                    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(hashResult EQUAL 0 AND NOT hash STREQUAL "")
        set(GIT_HASH "${hash}")
        execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${SOURCE_DIR}" rev-list --count HEAD
                        OUTPUT_VARIABLE count RESULT_VARIABLE countResult
                        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(countResult EQUAL 0 AND count MATCHES "^[0-9]+$")
            if(count GREATER 65535)
                set(count 65535)
            endif()
            set(GIT_COUNT "${count}")
        endif()
        # Nur versionierte Dateien zaehlen - unversionierte (Testdaten,
        # Notizen) machen den Stand nicht "geaendert".
        execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${SOURCE_DIR}" status --porcelain --untracked-files=no
                        OUTPUT_VARIABLE status RESULT_VARIABLE statusResult
                        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(statusResult EQUAL 0 AND NOT status STREQUAL "")
            set(GIT_DIRTY "+")
        endif()
    endif()
endif()

set(PROJECT_VERSION_MAJOR "${VERSION_MAJOR}")
set(PROJECT_VERSION_MINOR "${VERSION_MINOR}")
set(PROJECT_VERSION_PATCH "${VERSION_PATCH}")
set(AVTAIL_VERSION_BUILD "${GIT_COUNT}")
set(AVTAIL_VERSION_FULL "${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_PATCH}.${GIT_HASH}${GIT_DIRTY}")
set(AVTAIL_FILE_VERSION "${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_PATCH}.${GIT_COUNT}")
configure_file("${TEMPLATE}" "${OUTPUT}" @ONLY)
