// OS-lagret på Windows: UTF-16, systemets feltexter, miljön, programuppslaget,
// kommandoradens argument och jobbstarten. Delat av processen och Terminalens
// pty-lager (detail/os.h).

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>   // CommandLineToArgvW

#include <algorithm>
#include <cwchar>
#include <filesystem>
#include <string>
#include <vector>

#include "glaze_ipc/command_line.h"
#include "glaze_ipc/detail/os.h"
#include "glaze_ipc/environment.h"

namespace glaze::ipc {
namespace detail {

std::wstring toWide(std::string_view s)
{
    if (s.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                                      nullptr, 0);
    std::wstring ut(static_cast<std::size_t>(std::max(n, 0)), L'\0');
    if (n > 0)
        MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), ut.data(), n);
    return ut;
}

std::string toUtf8(std::wstring_view w)
{
    if (w.empty())
        return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
                                      nullptr, 0, nullptr, nullptr);
    std::string ut(static_cast<std::size_t>(std::max(n, 0)), '\0');
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), ut.data(), n,
                            nullptr, nullptr);
    return ut;
}

std::string systemErrorText(const char* vad, unsigned long kod)
{
    wchar_t*    buf = nullptr;
    const DWORD n   = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER |
                                         FORMAT_MESSAGE_FROM_SYSTEM |
                                         FORMAT_MESSAGE_IGNORE_INSERTS,
                                     nullptr, kod, 0, reinterpret_cast<LPWSTR>(&buf), 0,
                                     nullptr);
    std::string t = (n && buf) ? toUtf8(std::wstring_view(buf, n)) : std::string("okänt fel");
    if (buf)
        LocalFree(buf);
    while (!t.empty() && (t.back() == '\n' || t.back() == '\r' || t.back() == ' '))
        t.pop_back();
    return std::string(vad) + ": " + t + " (" + std::to_string(kod) + ")";
}

namespace {

// Två namn — skiftlägesokänsligt och ordinalt, som CreateProcess jämför.
int compareNames(std::string_view a, std::string_view b)
{
    const std::wstring wa = toWide(a), wb = toWide(b);
    return CompareStringOrdinal(wa.c_str(), static_cast<int>(wa.size()), wb.c_str(),
                                static_cast<int>(wb.size()), TRUE) -
           CSTR_EQUAL;
}

Code codeOf(DWORD e)
{
    switch (e) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
        return Code::NotFound;
    case ERROR_INVALID_NAME:
    case ERROR_BAD_EXE_FORMAT:   // finns, men är inget program för den här datorn
        return Code::InvalidArgument;
    case ERROR_ACCESS_DENIED:
    case ERROR_ACCESS_DISABLED_BY_POLICY:   // AppLocker, WDAC, programbegränsning
    case ERROR_ELEVATION_REQUIRED:
        return Code::Permission;
    default:
        return Code::Failed;
    }
}

} // namespace

std::wstring environmentBlock(const EnvList& env)
{
    EnvList sorterad = env;
    std::stable_sort(sorterad.begin(), sorterad.end(), [](const auto& a, const auto& b) {
        return compareNames(a.first, b.first) < 0;
    });
    std::wstring block;
    for (const auto& [namn, värde] : sorterad) {
        block += toWide(namn);
        block += L'=';
        block += toWide(värde);
        block += L'\0';
    }
    block += L'\0';
    return block;
}

Result<SpawnedProcess> spawnInJob(const std::wstring& application,
                                  const std::wstring& commandLine,
                                  const std::wstring& environment,
                                  const std::wstring& workingDirectory, void* attributeList,
                                  unsigned long extraFlags, const StdHandles* stdHandles)
{
    std::vector<wchar_t> cmdBuf(commandLine.begin(), commandLine.end());
    cmdBuf.push_back(L'\0');
    // Blocket slutar med "\0\0"; den tomma miljön är bara "\0", så ett
    // avslutande NUL till (det `data()` hade gett) läggs alltid på.
    std::vector<wchar_t> envBuf(environment.begin(), environment.end());
    if (!envBuf.empty())
        envBuf.push_back(L'\0');

    STARTUPINFOEXW si{};
    si.StartupInfo.cb      = sizeof si;
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    if (stdHandles) {
        si.StartupInfo.hStdInput  = static_cast<HANDLE>(stdHandles->input);
        si.StartupInfo.hStdOutput = static_cast<HANDLE>(stdHandles->output);
        si.StartupInfo.hStdError  = static_cast<HANDLE>(stdHandles->error);
    }
    si.lpAttributeList     = static_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributeList);
    DWORD flaggor          = CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED | extraFlags;
    if (attributeList)
        flaggor |= EXTENDED_STARTUPINFO_PRESENT;

    // SUSPENDERAD tills processen sitter i jobbet — annars hinner ett barn den
    // startar födas utanför.
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(application.empty() ? nullptr : application.c_str(), cmdBuf.data(),
                        nullptr, nullptr, stdHandles ? TRUE : FALSE, flaggor,
                        envBuf.empty() ? nullptr : envBuf.data(),
                        workingDirectory.empty() ? nullptr : workingDirectory.c_str(),
                        &si.StartupInfo, &pi)) {
        const DWORD e = GetLastError();
        return Error{codeOf(e), systemErrorText("CreateProcess", e)};
    }

    // JOBBET: kill() och rivningen tar hela processkedjan. Går jobbet inte att
    // skapa, ställa in eller tilldela startar processen INTE: en vars barn inte
    // kan dödas hade kunnat överleva sin ägare. Den suspenderade har inte kört
    // en rad.
    HANDLE                               job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION li{};
    li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    const char* steg = !job ? "CreateJobObject"
                       : !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li,
                                                  sizeof li)
                           ? "SetInformationJobObject"
                       : !AssignProcessToJobObject(job, pi.hProcess) ? "AssignProcessToJobObject"
                                                                     : nullptr;
    if (steg) {
        const DWORD e = GetLastError();
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, INFINITE);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        if (job)
            CloseHandle(job);
        return Error{Code::Failed, systemErrorText(steg, e)};
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    return SpawnedProcess{pi.hProcess, job, pi.dwProcessId};
}

} // namespace detail

bool sameEnvironmentName(std::string_view a, std::string_view b)
{
    return detail::compareNames(a, b) == 0;
}

EnvList currentEnvironment()
{
    EnvList ut;
    if (wchar_t* blk = GetEnvironmentStringsW()) {
        for (const wchar_t* p = blk; *p; p += std::wcslen(p) + 1) {
            const std::wstring_view e(p);
            const std::size_t       eq = e.find(L'=', 1);   // `=C:=C:\…` börjar med `=`
            if (eq != std::wstring_view::npos)
                ut.emplace_back(detail::toUtf8(e.substr(0, eq)),
                                detail::toUtf8(e.substr(eq + 1)));
        }
        FreeEnvironmentStringsW(blk);
    }
    return ut;
}

namespace {

bool isFile(const std::wstring& p)
{
    const DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring fullPath(const std::wstring& p)
{
    const DWORD n = GetFullPathNameW(p.c_str(), 0, nullptr, nullptr);
    if (n == 0)
        return p;
    std::wstring ut(n, L'\0');
    const DWORD m = GetFullPathNameW(p.c_str(), n, ut.data(), nullptr);
    ut.resize(m < n ? m : 0);
    return ut.empty() ? p : ut;
}

} // namespace

Result<std::string> findProgram(std::string_view program, std::string_view workingDirectory)
{
    if (program.empty())
        return Error{Code::InvalidArgument, "programmet saknar namn"};
    const std::wstring namn = detail::toWide(program);
    auto absolut = [](const std::wstring& p) { return std::filesystem::path(p).is_absolute(); };
    // Utan ändelse provas också ".exe" — som CreateProcess gör.
    const std::wstring::size_type snedstreck = namn.find_last_of(L"\\/:");
    const bool         ändelse = namn.find(L'.', snedstreck == std::wstring::npos
                                                     ? 0
                                                     : snedstreck + 1) != std::wstring::npos;
    auto prova = [&](const std::wstring& bas) -> std::wstring {
        if (isFile(bas))
            return bas;
        if (!ändelse && isFile(bas + L".exe"))
            return bas + L".exe";
        return {};
    };
    if (snedstreck != std::wstring::npos) {
        // Ett relativt namn avser barnets arbetskatalog.
        const std::wstring bas =
            workingDirectory.empty() || absolut(namn)
                ? namn
                : (std::filesystem::path(detail::toWide(workingDirectory)) / namn).wstring();
        const std::wstring hittad = prova(fullPath(bas));
        if (hittad.empty())
            return Error{Code::NotFound, "programmet '" + std::string(program) + "' finns inte"};
        return detail::toUtf8(hittad);
    }
    const DWORD  n = GetEnvironmentVariableW(L"PATH", nullptr, 0);
    std::wstring path(n, L'\0');
    if (n > 0)
        path.resize(GetEnvironmentVariableW(L"PATH", path.data(), n));
    std::size_t start = 0;
    while (start < path.size()) {
        std::size_t slut = path.find(L';', start);
        if (slut == std::wstring::npos)
            slut = path.size();
        std::wstring dir = path.substr(start, slut - start);
        if (dir.size() >= 2 && dir.front() == L'"' && dir.back() == L'"')
            dir = dir.substr(1, dir.size() - 2);
        // Bara en absolut post: en tom, "." och en relativ avser arbetskatalogen.
        if (!dir.empty() && absolut(dir)) {
            if (dir.back() != L'\\' && dir.back() != L'/')
                dir += L'\\';
            const std::wstring hittad = prova(dir + namn);
            if (!hittad.empty())
                return detail::toUtf8(fullPath(hittad));
        }
        start = slut + 1;
    }
    return Error{Code::NotFound, "programmet '" + std::string(program) + "' hittades inte i PATH"};
}

std::vector<std::string> arguments(int, char**)
{
    std::vector<std::string> ut;
    int                      n    = 0;
    wchar_t**                argv = CommandLineToArgvW(GetCommandLineW(), &n);
    if (!argv)
        return ut;
    for (int i = 1; i < n; ++i)
        ut.push_back(detail::toUtf8(argv[i]));
    LocalFree(argv);
    return ut;
}

} // namespace glaze::ipc
