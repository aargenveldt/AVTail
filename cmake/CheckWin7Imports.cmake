# Fails the build if a binary of the Windows 7 build (x86-win7 presets,
# AVTAIL_MIN_WINDOWS_VERSION 0x0601) cannot start on Windows 7: an import
# that only exists from Windows 8 on (Windows 7 then refuses to start the EXE:
# "entry point not found"), or a PE header asking for a newer subsystem
# version than 6.01. _WIN32_WINNT only guards AVTail's own code; precompiled
# libraries (static STL/CRT, vcpkg) bring their imports along unchecked - see
# src/Common/Win7Compat.cpp for the case that made this check necessary.
#
# The list below names the Windows 8+ APIs the MSVC runtime libraries and
# typical Win32 code are known to use; it is not complete. Imports from API
# sets (api-ms-win-*) and from DLLs Windows 7 does not have are rejected as a
# whole.
#
# Usage: cmake -DBINARY=<file> -DDUMPBIN=<dumpbin.exe> -P CheckWin7Imports.cmake

if(NOT EXISTS "${BINARY}")
    message(FATAL_ERROR "CheckWin7Imports: ${BINARY} not found")
endif()
if(NOT DUMPBIN)
    message(FATAL_ERROR "CheckWin7Imports: dumpbin.exe not found (DUMPBIN)")
endif()

set(win8_functions
    # kernel32 (Windows 8 / 8.1)
    GetSystemTimePreciseAsFileTime
    WaitOnAddress WakeByAddressSingle WakeByAddressAll
    CreateFile2 CopyFile2
    GetCurrentThreadStackLimits
    GetOverlappedResultEx
    PrefetchVirtualMemory DiscardVirtualMemory OfferVirtualMemory ReclaimVirtualMemory
    SetThreadInformation GetThreadInformation
    GetProcessMitigationPolicy SetProcessMitigationPolicy
    GetFirmwareType
    GetCurrentPackageId GetCurrentPackageFullName GetCurrentPackageFamilyName
    GetPackageFamilyName GetPackageFullName
    # kernel32 (Windows 10 / 11)
    SetThreadDescription GetThreadDescription
    GetTempPath2W GetTempPath2A
    IsWow64Process2
    GetSystemCpuSetInformation
    VirtualAlloc2 MapViewOfFile3
    # user32 (Windows 8.1 / 10)
    GetDpiForWindow GetDpiForSystem
    SetProcessDpiAwarenessContext SetThreadDpiAwarenessContext
    AdjustWindowRectExForDpi SystemParametersInfoForDpi GetSystemMetricsForDpi
    EnableNonClientDpiScaling
)
# DLLs Windows 7 does not have (shcore: Windows 8.1) and API sets.
set(win8_dll_regex "^(api-ms-win-.*|ext-ms-win-.*|shcore\\.dll)$")

execute_process(
    COMMAND "${DUMPBIN}" /nologo /imports /headers "${BINARY}"
    OUTPUT_VARIABLE dump
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "CheckWin7Imports: dumpbin failed for ${BINARY} (${result})")
endif()
string(REPLACE "\r" "" dump "${dump}")
string(REPLACE ";" "," dump "${dump}")
string(REPLACE "\n" ";" lines "${dump}")

set(found "")
set(subsystem_version "")
set(dll "")
foreach(line IN LISTS lines)
    string(STRIP "${line}" text)
    if(text MATCHES "^([0-9]+\\.[0-9]+) subsystem version$")
        set(subsystem_version "${CMAKE_MATCH_1}")
    elseif(text MATCHES "^[^ ]+\\.(dll|DLL)$")
        string(TOLOWER "${text}" dll)
        if(dll MATCHES "${win8_dll_regex}")
            list(APPEND found "${dll} (DLL)")
        endif()
    elseif(dll AND text MATCHES "^[0-9A-Fa-f]+ ([A-Za-z_][A-Za-z0-9_]*)$")
        if(CMAKE_MATCH_1 IN_LIST win8_functions)
            list(APPEND found "${dll}!${CMAKE_MATCH_1}")
        endif()
    endif()
endforeach()

if(subsystem_version STREQUAL "")
    list(APPEND found "subsystem version not found in the PE header")
elseif(subsystem_version VERSION_GREATER "6.01")
    list(APPEND found "subsystem version ${subsystem_version} (Windows 7 needs 6.01 or lower)")
endif()

if(found)
    list(REMOVE_DUPLICATES found)
    list(JOIN found "\n  " text)
    message(FATAL_ERROR "CheckWin7Imports: ${BINARY} does not start on Windows 7:\n  ${text}")
endif()
message(STATUS "CheckWin7Imports: ${BINARY} has no Windows 8+ imports")
