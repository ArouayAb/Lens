#pragma once

// Runs a program the way a user would, and brings back what it printed and how it ended. For the end-to-end tests: they run the built examples
// and Collector as separate programs. Works on macOS and Linux (posix_spawn) and on Windows (CreateProcess; not yet run there).
//
//     const ProcessResult result = runProcess("/path/to/lens_inspect", {"scene.json"}, {{"LENS_LOG", "off"}});
//     CHECK(result.exitCode == 0);
//     CHECK(matches(result.output, "5 entities"));

#include <cstdio>
#include <filesystem>
#include <map>
#include <regex>
#include <string>
#include <vector>

#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace LensTest {

    struct ProcessResult {
        bool started{false};  // false if the program could not be started at all (it is not there, or not executable)
        int exitCode{-1};     // the program's own; 128 plus the signal number if it was killed by a signal
        bool signaled{false}; // the program crashed or was killed
        std::string output;   // everything it wrote to its standard output and its standard error, in the order it was written
    };

    // Environment variables set (or replaced) for the program, on top of what this process has.
    using Environment = std::map<std::string, std::string>;

    // True if `pattern` (an ECMAScript regular expression) is found anywhere in `text`. `ignoreCase` for words that may be written either way.
    [[nodiscard]] inline bool matches(const std::string& text, const char* pattern, bool ignoreCase = false)
    {
        const auto flags = ignoreCase ? std::regex::ECMAScript | std::regex::icase : std::regex::ECMAScript;
        return std::regex_search(text, std::regex(pattern, flags));
    }

#if defined(_WIN32)

    namespace detail {

        inline std::wstring widen(const std::string& text)
        {
            if (text.empty()) return {};
            const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
            std::wstring result(static_cast<size_t>(size), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size);
            return result;
        }

        // The command line rules of Windows: a word with spaces or quotes is quoted, and quotes inside it are escaped.
        inline std::wstring quote(const std::wstring& word)
        {
            if (!word.empty() && word.find_first_of(L" \t\"") == std::wstring::npos) return word;
            std::wstring result = L"\"";
            size_t backslashes = 0;
            for (const wchar_t c : word) {
                if (c == L'\\') {
                    ++backslashes;
                    continue;
                }
                if (c == L'"') result.append(backslashes * 2 + 1, L'\\');
                else result.append(backslashes, L'\\');
                backslashes = 0;
                result += c;
            }
            result.append(backslashes * 2, L'\\');
            return result + L"\"";
        }

    } // namespace detail

    inline ProcessResult runProcess(const std::filesystem::path& program, const std::vector<std::string>& arguments = {}, const Environment& environment = {})
    {
        ProcessResult result;
        SECURITY_ATTRIBUTES inheritable{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        HANDLE readEnd = nullptr;
        HANDLE writeEnd = nullptr;
        if (!CreatePipe(&readEnd, &writeEnd, &inheritable, 0)) return result;
        SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0);

        std::wstring commandLine = detail::quote(program.wstring());
        for (const std::string& argument : arguments) commandLine += L" " + detail::quote(detail::widen(argument));

        // The environment block: this process's variables, with ours on top.
        std::map<std::wstring, std::wstring> variables;
        if (wchar_t* block = GetEnvironmentStringsW()) {
            for (const wchar_t* entry = block; *entry != L'\0'; entry += wcslen(entry) + 1) {
                const std::wstring text = entry;
                const size_t equals = text.find(L'=', 1); // entries like "=C:=C:\" start with '='
                if (equals != std::wstring::npos) variables[text.substr(0, equals)] = text.substr(equals + 1);
            }
            FreeEnvironmentStringsW(block);
        }
        for (const auto& [name, value] : environment) variables[detail::widen(name)] = detail::widen(value);
        std::wstring environmentBlock;
        for (const auto& [name, value] : variables) environmentBlock += name + L"=" + value + L'\0';
        environmentBlock += L'\0';

        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        startup.hStdOutput = writeEnd;
        startup.hStdError = writeEnd;
        PROCESS_INFORMATION process{};
        const BOOL created = CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, TRUE, CREATE_UNICODE_ENVIRONMENT, environmentBlock.data(),
                                            nullptr, &startup, &process);
        CloseHandle(writeEnd);
        if (!created) {
            CloseHandle(readEnd);
            return result;
        }
        result.started = true;
        char buffer[4096];
        DWORD count = 0;
        while (ReadFile(readEnd, buffer, sizeof(buffer), &count, nullptr) && count > 0) result.output.append(buffer, count);
        CloseHandle(readEnd);
        WaitForSingleObject(process.hProcess, INFINITE);
        DWORD code = 0;
        GetExitCodeProcess(process.hProcess, &code);
        result.exitCode = static_cast<int>(code);
        result.signaled = code >= 0xC0000000u; // an exception (access violation and the like) ends a program with a code like this
        CloseHandle(process.hProcess);
        CloseHandle(process.hThread);
        return result;
    }

#else

    inline ProcessResult runProcess(const std::filesystem::path& program, const std::vector<std::string>& arguments = {}, const Environment& environment = {})
    {
        ProcessResult result;
        int pipeEnds[2];
        if (pipe(pipeEnds) != 0) return result;

        posix_spawn_file_actions_t actions;
        posix_spawn_file_actions_init(&actions);
        posix_spawn_file_actions_adddup2(&actions, pipeEnds[1], STDOUT_FILENO);
        posix_spawn_file_actions_adddup2(&actions, pipeEnds[1], STDERR_FILENO);
        posix_spawn_file_actions_addclose(&actions, pipeEnds[0]);
        posix_spawn_file_actions_addclose(&actions, pipeEnds[1]);

        std::vector<std::string> words{program.string()};
        words.insert(words.end(), arguments.begin(), arguments.end());
        std::vector<char*> argv;
        for (std::string& word : words) argv.push_back(word.data());
        argv.push_back(nullptr);

        // This process's variables, with ours on top.
        std::map<std::string, std::string> variables;
        for (char** entry = environ; entry != nullptr && *entry != nullptr; ++entry) {
            const std::string text = *entry;
            const size_t equals = text.find('=');
            if (equals != std::string::npos) variables[text.substr(0, equals)] = text.substr(equals + 1);
        }
        for (const auto& [name, value] : environment) variables[name] = value;
        std::vector<std::string> entries;
        for (const auto& [name, value] : variables) entries.push_back(name + "=" + value);
        std::vector<char*> envp;
        for (std::string& entry : entries) envp.push_back(entry.data());
        envp.push_back(nullptr);

        pid_t pid = 0;
        const int started = posix_spawn(&pid, program.c_str(), &actions, nullptr, argv.data(), envp.data());
        posix_spawn_file_actions_destroy(&actions);
        close(pipeEnds[1]);
        if (started != 0) {
            close(pipeEnds[0]);
            return result;
        }
        result.started = true;

        char buffer[4096];
        ssize_t count = 0;
        while ((count = read(pipeEnds[0], buffer, sizeof(buffer))) > 0) result.output.append(buffer, static_cast<size_t>(count));
        close(pipeEnds[0]);

        int status = 0;
        waitpid(pid, &status, 0);
        if (WIFEXITED(status)) {
            result.exitCode = WEXITSTATUS(status);
        } else if (WIFSIGNALED(status)) {
            result.exitCode = 128 + WTERMSIG(status);
            result.signaled = true;
        }
        return result;
    }

#endif

} // namespace LensTest
