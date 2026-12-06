# Fuegt die Hilfetexte einer Sprache zu einer Datei zusammen ([23] Hilfe und
# Cheat-Sheets, docs/Decisions.md #53). AVTail.rc bettet sie als RCDATA ein.
#
# Usage: cmake -DHELP_DIR=<docs/help/<lang>> -DOUTPUT=<file> -P GenerateHelpContent.cmake
#
# Reihenfolge: die Dateien direkt im Sprachordner (sortiert), danach
# cheatsheets/*.md (sortiert). Jede Datei beginnt mit "<!-- @file <Pfad> -->"
# - dasselbe Format wie help::JoinSources() (src/Common/HelpDocument.h).

file(GLOB top RELATIVE "${HELP_DIR}" "${HELP_DIR}/*.md")
file(GLOB sheets RELATIVE "${HELP_DIR}" "${HELP_DIR}/cheatsheets/*.md")
list(SORT top)
list(SORT sheets)

set(content "")
foreach(name IN LISTS top sheets)
    file(READ "${HELP_DIR}/${name}" text)
    # CRLF aus dem Checkout vereinheitlichen.
    string(REPLACE "\r\n" "\n" text "${text}")
    string(APPEND content "<!-- @file ${name} -->\n${text}")
    string(LENGTH "${text}" length)
    if(length GREATER 0)
        math(EXPR last "${length} - 1")
        string(SUBSTRING "${text}" ${last} 1 tail)
        if(NOT tail STREQUAL "\n")
            string(APPEND content "\n")
        endif()
    endif()
endforeach()

# Nur bei geaendertem Inhalt schreiben (kein unnoetiger Neubau).
if(EXISTS "${OUTPUT}")
    file(READ "${OUTPUT}" old)
    if(old STREQUAL content)
        return()
    endif()
endif()
file(WRITE "${OUTPUT}" "${content}")
