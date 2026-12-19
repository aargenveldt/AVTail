# Writes THIRD-PARTY-NOTICES.txt: the licences of all third-party components
# that end up in AVTail.exe. The file is embedded in the EXE (Help -> Third-Party
# Licenses, About dialog) and shipped next to it (tools/Sign-Release.ps1).
#
# Usage: cmake -DSOURCE_DIR=<repo> -DOUTPUT=<file> -DPCRE2_VERSION=<x.y> -P GenerateThirdPartyNotices.cmake
#
# The licence texts come from third_party/ (PCRE2, its JIT compiler sljit and
# toml++ copied from their release sources, as vcpkg ships them in
# share/<port>/copyright - update them together with the vcpkg baseline).

set(licenses "${SOURCE_DIR}/third_party/licenses")
file(READ "${licenses}/PCRE2-LICENCE.md" pcre2)
file(READ "${licenses}/sljit-LICENSE.txt" sljit)
file(READ "${licenses}/tomlplusplus-LICENSE.txt" toml)
file(READ "${SOURCE_DIR}/third_party/fugue-icons/LICENSE-ICONS.md" fugue)

set(rule "--------------------------------------------------------------------------------")
set(text "AVTail - Third-Party Notices
============================

AVTail contains the following third-party components. Their copyright notices
and licences are reproduced below.

  1. PCRE2 ${PCRE2_VERSION} (16-bit)  BSD-3-Clause WITH PCRE2-exception
     https://github.com/PCRE2Project/pcre2
  2. toml++                    MIT
     https://github.com/marzer/tomlplusplus
  3. Fugue Icons               CC BY 3.0
     https://p.yusukekamiyamane.com/

The Microsoft C/C++ runtime is linked statically under the Microsoft Visual
Studio license terms; the Windows API and Common Controls are part of Windows.


${rule}
1. PCRE2
${rule}

${pcre2}

The JIT compiler (deps/sljit, used by AVTail) has its own licence:

${sljit}
${rule}
2. toml++
${rule}

${toml}

${rule}
3. Fugue Icons
${rule}

Fugue Icons (c) Yusuke Kamiyamane. All rights reserved.

${fugue}
AVTail uses a selection of these icons for its toolbar; some of them are
combined with the overlay icons of the same set and all are converted to the
.ico format (tools/make_toolbar_icons.py). These adaptations are licensed under
the same terms.

Licence: Creative Commons Attribution 3.0 Unported (CC BY 3.0)
https://creativecommons.org/licenses/by/3.0/
")

# One line ending (LF); the viewer converts as needed.
string(REPLACE "\r\n" "\n" text "${text}")
# Only rewrite on change - otherwise AVTail.rc would be recompiled every build.
if(EXISTS "${OUTPUT}")
    file(READ "${OUTPUT}" old)
    if(old STREQUAL text)
        return()
    endif()
endif()
file(WRITE "${OUTPUT}" "${text}")
