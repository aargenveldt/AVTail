#include "Console.h"

#include <conio.h>
#include <windows.h>

#include <algorithm>
#include <iostream>

#include "TimeFormat.h"

namespace tdg {

void PrintBanner() {
    const PreciseTime now = CurrentLocalTime();
    std::wcout << kProgramName << L" v" << kProgramVersion << L" - started "
               << FormatDateTime(now, L"yyyy-MM-dd HH:mm:ss") << L"\n";
}

void PrintNoArgumentsHint() {
    std::wcout << L"No arguments given. Use -h, -? or --help to display usage information.\n";
}

void PrintTimestamped(const std::wstring& message) {
    std::wcout << FormatDateTime(CurrentLocalTime(), L"yyyy-MM-dd HH:mm:ss") << L" - " << message << L"\n";
}

bool PromptOverwrite(const std::wstring& path) {
    std::wcout << L"File '" << path << L"' already exists. Overwrite? [y/N]: ";
    std::wcout.flush();
    // A plain (narrow) read is enough here since only the leading 'y'/'Y'
    // matters; this also sidesteps std::wcin's inconsistent behavior on a
    // stdin that isn't attached to a real console (e.g. piped input).
    std::string answer;
    std::getline(std::cin, answer);
    // A piped answer (e.g. from a script) may be prefixed with a UTF-8 BOM
    // (some shells add one when piping a string to a native process's
    // stdin); skip it so it isn't mistaken for a "no".
    if (answer.compare(0, 3, "\xEF\xBB\xBF") == 0) {
        answer.erase(0, 3);
    }
    return !answer.empty() && (answer[0] == 'y' || answer[0] == 'Y');
}

bool WaitForCycleOrKeyPress(int totalMs) {
    int remaining = totalMs;
    while (remaining > 0) {
        if (_kbhit()) {
            _getch();
            return true;
        }
        const int step = std::min(remaining, 100);
        Sleep(static_cast<DWORD>(step));
        remaining -= step;
    }
    if (_kbhit()) {
        _getch();
        return true;
    }
    return false;
}

void PrintHelp() {
    std::wcout <<
        LR"(TestDataGenerator - generates text files (in a configurable encoding - see
-e/--encoding) for AVTail testing.

Usage:
  TestDataGenerator <path> [options]

  <path>   Required, must be the first argument. Path to the target file
           (absolute or relative). If the file does not exist, it is created
           and filled with generated text. If it already exists, the program
           switches directly into append mode (see -a/--append below) unless
           -o/--overwrite is given.

Options (short form: -x or /x, long form: --xxxx; a value follows separated
by a space or '='; values may optionally be wrapped in double quotes, and ""
inside a quoted value is an escaped literal quote):

  -p, --pattern <pattern>
        Pattern used to generate each line. Consists of literal text and
        variables in curly braces; '{{' / '}}' escape a literal '{' / '}'.
        Default: "{timestamp} - {llevel} [{thread:5}] - {text:20-200}"

        Variables:
          {line:[[-[0]]n][,m]}   Line number, counting up from 1 by default
                                 (also on a fresh append run - see also
                                 -i/--initallinenumber). n = minimum field
                                 width, left-aligned by default, '-' =
                                 right-aligned, '0' (only with '-') =
                                 zero-padded; default is as-is (no padding).
                                 A negative number's '-' sign counts toward
                                 the width like a digit. ",m" sets the first
                                 line's number (may be negative); the comma
                                 is required even without n, e.g. "{line:,5}"
                                 to start at 5 with default width.
          {date:[<fmt>]}         Local date. Default format "yyyy-MM-dd".
          {udate:[<fmt>]}        Same as {date}, but UTC.
          {time:[<fmt>]}         Local time. Default format "HH:mm:ss.fff".
          {utime:[<fmt>]}        Same as {time}, but UTC.
          {timestamp:[<fmt>]}    Local date+time. Default
                                 "yyyy-MM-dd HH:mm:ss.fff".
          {utimestamp:[<fmt>]}   Same as {timestamp}, but UTC.
                                 Format tokens: yyyy/yy, MM/M, dd/d, HH/H,
                                 mm/m, ss/s, 1-7 'f' for fractional seconds,
                                 K for the UTC offset (e.g. +01:30, Z). Any
                                 other character is copied through as-is.
          {thread:[m:][[-[0]]n]} A fictional thread number, picked randomly
                                 each line from a pool of m numbers (default
                                 m = 1) drawn from 1..M, where M is m rounded
                                 up to the next hundred. n formats the number
                                 like {line}.
          {level:[E n,W n,I n,D n,T n,V n]}
                                 Outputs ERR/WRN/INF/DBG/TRC/VBS, randomly
                                 chosen with relative weights for Error,
                                 Warning, Info, Debug, Trace and Verbose
                                 (comma-separated, any subset, any order,
                                 e.g. "E1,W5,I50,D150,T300,V494"). Weights
                                 left unspecified use their default share.
                                 Default: ~0.1% ERR, 0.5% WRN, 5% INF, 15%
                                 DBG, 30% TRC, rest VBS.
          {llevel:[...]}         Same as {level}, but ERROR/WARN/INFO/DEBUG/
                                 TRACE/VERBOSE.
          {text:[n][-m]}         Random pseudo-text made of space-separated
                                 words. n = exact length (if m is omitted or
                                 equals n), "-m" = length in 0..m, "n-m" =
                                 length in n..m (swapped if m < n). Default:
                                 20-200.

  -o, --overwrite
        If the target file already exists, ask for confirmation at the
        console and, if confirmed, delete and regenerate it. Default: an
        existing file is never overwritten.

  -f, --force
        Together with -o/--overwrite, skip the confirmation prompt and
        proceed as if the user had confirmed it. Has no effect without
        -o/--overwrite.

  -s, --size <bytes>
        Target size of a newly generated file, in bytes, or with a KB/MB/GB
        suffix (KiB/MiB/GiB, i.e. multiples of 1024). Fractional values are
        truncated after any unit multiplication. The actual size may exceed
        this value slightly; the last line is sized to land as close to it
        as possible. 0 generates an empty file. Default: 1.0MB.

  -a, --append
        After generating (or if the file already existed), keep appending
        one freshly generated line at a time, waiting --cycletime between
        lines. Without this switch, an existing file with no -o just ends
        the program without changing it, and a newly generated file is not
        appended to. Press any key at any time (checked every 100ms,
        including mid-wait) to stop.

  -c, --cycletime <time>[,<time>]
        Wait time between appended lines. A bare number is seconds; use an
        "ms" or "s" suffix to be explicit. A single value is used every
        cycle; two comma-separated values (min,max; swapped if min > max)
        pick a random wait time in that range after each cycle. Fractional
        seconds are rounded to whole milliseconds. Default: 1.0s,1.0s.

  -l, --lineend <LF|CR|CRLF>
        Line ending used for generated/appended lines. Default: CRLF.

  -e, --encoding <name>[+bom]
        Encoding the target file is written in. <name> is one of UTF8, UTF16
        (= UTF16LE), UTF16BE, UTF32 (= UTF32LE), UTF32BE, or a numeric code
        page (e.g. 1252); case-insensitive. Append "+bom" (only valid with a
        UTF <name>, not a numeric code page) to write a byte-order mark at
        the start of a newly generated file; appending to an already-
        existing file never writes one, even then. The encoding actually
        used is printed to the console. Default: the system's current
        default code page, or Windows-1252 if the system has none configured.

  -i, --initallinenumber <n>
        Starting value for {line} (may be negative). If the pattern's own
        {line} ",m" is absent and a file is generated, this is used for
        generation too; if ",m" is present, generation uses ",m" and this
        value applies only to the append phase's numbering (also when no
        generation happens and the program appends directly to an existing
        file). When a generated file is then appended to in the same run,
        the line number normally continues from where generation left off -
        unless this option is given, in which case appending restarts at
        this value. Default: 1.

  -h, -?, --help
        Show this help and exit.

  @<path>[,<encoding>], -@<path>[,<encoding>], /@<path>[,<encoding>]
        Read parameters from a command file, one per line ("-p some value"
        or "--pattern=some value"; the value runs to the end of the line, so
        it never needs quoting - only use quotes to keep leading/trailing
        spaces or to embed a literal quote as ""). "//" starts a line
        comment to the end of the line; blank and comment-only lines are
        ignored. The file's first non-comment line may be a bare path (no
        "-x"/"--xxx"/"/x" prefix) to use as the target file; if given, it
        must be that first line. No long form; the value may follow with no
        separator, '=', or a space, and may be quoted. Can appear anywhere,
        even as the very first argument (the target path then becomes the
        second, if given directly on the command line too). Parameters
        given directly on the command line override the same ones from the
        file; if the file gives no target path, the command line must.
        '@' itself is not allowed inside a command file.
        An optional ",<encoding>" after the path selects its encoding:
        UTF8, UTF16 (= UTF16LE), UTF16BE, UTF32 (= UTF32LE), UTF32BE, or a
        numeric code page (e.g. 1252); case-insensitive. A BOM in the file
        always wins over this. Default without a BOM: UTF8.
)";
}

} // namespace tdg
