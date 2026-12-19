; Import slots the x86/Windows 7 build defines itself instead of taking them
; from kernel32.lib - see Win7Compat.cpp for why. Each slot is the pointer an
; "__imp_" reference of the static STL calls through; here it points to the
; replacement in Win7Compat.cpp instead of being filled in by the loader.

        .686P
        .MODEL FLAT

        EXTERN _AVTailGetSystemTimePreciseAsFileTime@4:PROC
        PUBLIC __imp__GetSystemTimePreciseAsFileTime@4

        .CONST
__imp__GetSystemTimePreciseAsFileTime@4 DD _AVTailGetSystemTimePreciseAsFileTime@4

        END
