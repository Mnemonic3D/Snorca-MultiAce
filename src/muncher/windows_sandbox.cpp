// The worker receives no network capabilities and inherits only its diagnostic and null input handles.
#define NOMINMAX
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>
#include <userenv.h>
#include <aclapi.h>
#include <sddl.h>
#include <algorithm>
#include <cstdio>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void require(bool ok, const char* what, DWORD error) {
    if (!ok) throw std::runtime_error(std::string(what) + " (Windows " + std::to_string(error) + ")");
}
void require(bool ok, const char* what) {
    if (!ok) require(false, what, GetLastError());
}
struct Handle {
    HANDLE value = nullptr;
    ~Handle() { if (value) CloseHandle(value); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    explicit Handle(HANDLE h = nullptr) : value(h) {}
};
struct Local {
    void* value = nullptr;
    ~Local() { if (value) LocalFree(value); }
};
struct Profile {
    std::wstring name;
    PSID sid = nullptr;
    explicit Profile(const std::wstring& suffix) : name(L"Mnemonic3D.Munch." + suffix) {
        HRESULT hr = CreateAppContainerProfile(name.c_str(), L"Snorca Munch conversion", L"Offline 3MF conversion",
                                               nullptr, 0, &sid);
        require(SUCCEEDED(hr), "Create private AppContainer", static_cast<DWORD>(hr));
    }
    ~Profile() { DeleteAppContainerProfile(name.c_str()); FreeSid(sid); }
};

void grant_tree(std::wstring path, PSID sid, DWORD mask) {
    PACL current = nullptr;
    Local descriptor;
    DWORD status = GetNamedSecurityInfoW(path.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
                                         nullptr, nullptr, &current, nullptr, &descriptor.value);
    require(status == ERROR_SUCCESS && current, "Read sandbox directory permissions", status);
    EXPLICIT_ACCESSW allow{};
    allow.grfAccessPermissions = mask;
    allow.grfAccessMode = GRANT_ACCESS;
    allow.grfInheritance = OBJECT_INHERIT_ACE | CONTAINER_INHERIT_ACE;
    BuildTrusteeWithSidW(&allow.Trustee, sid);
    PACL updated = nullptr;
    status = SetEntriesInAclW(1, &allow, current, &updated);
    require(status == ERROR_SUCCESS, "Prepare sandbox directory permissions", status);
    Local owner;
    owner.value = updated;
    status = SetNamedSecurityInfoW(path.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION,
                                   nullptr, nullptr, updated, nullptr);
    require(status == ERROR_SUCCESS, "Grant access to staged files", status);
}

void allow_low_integrity_output(std::wstring path) {
    Local descriptor;
    require(ConvertStringSecurityDescriptorToSecurityDescriptorW(L"S:(ML;OICI;NW;;;LW)",
                SDDL_REVISION_1, &descriptor.value, nullptr), "Prepare low-integrity output");
    BOOL present, inherited;
    PACL label;
    require(GetSecurityDescriptorSacl(descriptor.value, &present, &label, &inherited) && present,
            "Read low-integrity label");
    DWORD status = SetNamedSecurityInfoW(path.data(), SE_FILE_OBJECT, LABEL_SECURITY_INFORMATION,
                                          nullptr, nullptr, nullptr, label);
    require(status == ERROR_SUCCESS, "Label sandbox output", status);
}

struct Attributes {
    std::vector<unsigned char> memory;
    LPPROC_THREAD_ATTRIBUTE_LIST list = nullptr;
    explicit Attributes(DWORD count) {
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, count, 0, &bytes);
        require(bytes != 0, "Size process attributes");
        memory.resize(bytes);
        list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory.data());
        require(InitializeProcThreadAttributeList(list, count, 0, &bytes), "Create process attributes");
    }
    void set(DWORD_PTR key, void* value, SIZE_T size) {
        require(UpdateProcThreadAttribute(list, 0, key, value, size, nullptr, nullptr),
                "Apply process restrictions");
    }
    ~Attributes() { DeleteProcThreadAttributeList(list); }
};

int convert(const std::wstring& stage, const std::wstring& mode, const std::wstring& nonce) {
    require(nonce.size() == 32 && nonce.find_first_not_of(L"0123456789abcdef") == std::wstring::npos,
            "Invalid sandbox identifier", ERROR_INVALID_PARAMETER);
    require(mode == L"analyze" || mode == L"active" || mode == L"reference" || mode == L"review",
            "Invalid converter mode", ERROR_INVALID_PARAMETER);
    Profile profile(nonce);
    grant_tree(stage, profile.sid, FILE_GENERIC_READ | FILE_GENERIC_EXECUTE);
    grant_tree(stage + L"\\out", profile.sid, FILE_GENERIC_READ | FILE_GENERIC_WRITE | FILE_GENERIC_EXECUTE);
    allow_low_integrity_output(stage + L"\\out");

    Handle job(CreateJobObjectW(nullptr, nullptr));
    require(job.value != nullptr, "Create worker job");
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE |
        JOB_OBJECT_LIMIT_ACTIVE_PROCESS | JOB_OBJECT_LIMIT_PROCESS_MEMORY | JOB_OBJECT_LIMIT_PROCESS_TIME;
    limits.BasicLimitInformation.ActiveProcessLimit = 1;
    limits.BasicLimitInformation.PerProcessUserTimeLimit.QuadPart = 65LL * 10000000;
    limits.ProcessMemoryLimit = 2ULL * 1024 * 1024 * 1024;
    require(SetInformationJobObject(job.value, JobObjectExtendedLimitInformation, &limits, sizeof(limits)),
            "Set worker limits");

    SECURITY_CAPABILITIES restrictions{};
    restrictions.AppContainerSid = profile.sid;
    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    Handle error_log(CreateFileW((stage + L"\\out\\bootstrap.log").c_str(), GENERIC_WRITE,
        FILE_SHARE_READ, &inherit, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
    require(error_log.value != INVALID_HANDLE_VALUE, "Open worker diagnostics");
    Handle empty_input(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        &inherit, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    require(empty_input.value != INVALID_HANDLE_VALUE, "Open worker input");
    HANDLE streams[] = {error_log.value, empty_input.value};
    Attributes attributes(3);
    attributes.set(PROC_THREAD_ATTRIBUTE_HANDLE_LIST, streams, sizeof(streams));
    attributes.set(PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES, &restrictions, sizeof(restrictions));
    attributes.set(PROC_THREAD_ATTRIBUTE_JOB_LIST, &job.value, sizeof(job.value));
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.lpAttributeList = attributes.list;
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = empty_input.value;
    startup.StartupInfo.hStdOutput = error_log.value;
    startup.StartupInfo.hStdError = error_log.value;
    PROCESS_INFORMATION pi{};
    std::wstring runtime = stage + L"\\runtime";
    std::wstring exe = runtime + L"\\python.exe";
    std::wstring args = L"python.exe -I -B -X utf8 worker.py " + mode;
    // Windows constructs each lowbox profile and redirections from the user's shell folders.
    // Include the ordinary Windows profile and system paths, without application credentials.
    std::map<std::wstring, std::wstring> paths;
    for (const wchar_t* key : {L"ALLUSERSPROFILE", L"APPDATA", L"CommonProgramFiles", L"CommonProgramFiles(x86)",
                               L"CommonProgramW6432", L"HOMEDRIVE", L"HOMEPATH", L"LOCALAPPDATA",
                               L"ProgramData", L"ProgramFiles", L"ProgramFiles(x86)", L"ProgramW6432", L"PUBLIC",
                               L"SystemDrive", L"SystemRoot", L"USERDOMAIN", L"USERNAME", L"USERPROFILE", L"windir"}) {
        DWORD count = GetEnvironmentVariableW(key, nullptr, 0);
        if (!count) continue;
        std::vector<wchar_t> value(count);
        DWORD length = GetEnvironmentVariableW(key, value.data(), count);
        require(length && length < count, "Read Windows profile environment");
        paths[key] = std::wstring(value.data(), length);
    }
    paths[L"TEMP"] = stage + L"\\out";
    paths[L"TMP"] = paths[L"TEMP"];
    std::wstring env;
    for (const auto& entry : paths) {
        env += entry.first + L"=" + entry.second;
        env.push_back(0);
    }
    env.push_back(0);
    require(CreateProcessW(exe.c_str(), args.data(), nullptr, nullptr, TRUE,
            EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT,
            env.data(), runtime.c_str(), &startup.StartupInfo, &pi), "Start isolated converter");
    Handle process(pi.hProcess), thread(pi.hThread);
    DWORD wait = WaitForSingleObject(process.value, 80000);
    if (wait != WAIT_OBJECT_0) {
        TerminateJobObject(job.value, ERROR_TIMEOUT);
        WaitForSingleObject(process.value, 5000);
        throw std::runtime_error("The isolated converter exceeded its time limit.");
    }
    DWORD code;
    require(GetExitCodeProcess(process.value, &code), "Read converter exit status");
    if (code != 0) std::fprintf(stderr, "Isolated Python worker exited with status 0x%08lx.\n", static_cast<unsigned long>(code));
    return code == 0 ? 0 : 1;
}
}
int wmain(int argc, wchar_t** argv) {
    if (argc != 4) return 2;
    try { return convert(argv[1], argv[2], argv[3]); }
    catch (const std::exception& e) { std::fprintf(stderr, "%s\n", e.what()); return 1; }
}
