#ifndef SLIC3R_GUI_SNORCAPRINTERMIGRATION_HPP
#define SLIC3R_GUI_SNORCAPRINTERMIGRATION_HPP

#include "SnorcaPrinterMigrationConfig.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <cerrno>
#include <regex>
#include <stdexcept>
#include <system_error>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#ifdef __linux__
#include <sys/syscall.h>
#endif
#include <unistd.h>
#endif

namespace Slic3r::GUI::PrinterMigration {
namespace fs = std::filesystem;
using Json = nlohmann::json;

struct Result {
    size_t copied = 0;
    size_t conflicts = 0;
    size_t incomplete = 0;
    bool committed = false;
};

inline bool linked(const fs::path &p)
{
#ifdef _WIN32
    DWORD attr = GetFileAttributesW(p.c_str());
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_REPARSE_POINT))
        return true;
#endif
    return fs::is_symlink(fs::symlink_status(p));
}

inline bool directory(const fs::path &p) { return !linked(p) && fs::is_directory(p); }
inline bool regular(const fs::path &p) { return !linked(p) && fs::is_regular_file(p); }

// Kernel lock releases on exit, including a crashed first launch. Refuse linked lock files.
class ImportLock {
public:
    explicit ImportLock(const fs::path &p) {
        if (linked(p) || (fs::exists(p) && !regular(p)))
            throw std::runtime_error("unsafe migration lock");
#ifdef _WIN32
        handle = CreateFileW(p.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (handle == INVALID_HANDLE_VALUE)
            throw std::runtime_error("cannot open migration lock");
        OVERLAPPED pos{};
        if (!LockFileEx(handle, LOCKFILE_EXCLUSIVE_LOCK, 0, 1, 0, &pos)) {
            CloseHandle(handle);
            throw std::runtime_error("cannot lock printer migration");
        }
#else
        fd = ::open(p.c_str(), O_CREAT | O_RDWR | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd < 0)
            throw std::runtime_error("cannot open migration lock");
        if (::flock(fd, LOCK_EX) != 0) {
            ::close(fd);
            throw std::runtime_error("cannot lock printer migration");
        }
#endif
    }
    ~ImportLock() {
#ifdef _WIN32
        CloseHandle(handle);
#else
        ::close(fd);
#endif
    }
    ImportLock(const ImportLock&) = delete;
    ImportLock& operator=(const ImportLock&) = delete;
private:
#ifdef _WIN32
    HANDLE handle;
#else
    int fd;
#endif
};

// The temporary directory is private before the first byte of a preset is staged.
class Staging {
public:
    explicit Staging(const fs::path &parent) {
        std::random_device random;
        for (int attempt = 0; attempt < 8; ++attempt) {
            dir = parent / (".snorca-printer-import-" + std::to_string(random()) + "-" + std::to_string(random()));
#ifdef _WIN32
            if (CreateDirectoryW(dir.c_str(), nullptr)) return;
            if (GetLastError() != ERROR_ALREADY_EXISTS) break;
#else
            if (::mkdir(dir.c_str(), 0700) == 0) return;
            if (errno != EEXIST) break;
#endif
        }
        throw std::runtime_error("cannot create private staging directory");
    }
    ~Staging() {
        std::error_code ec;
        fs::remove(file(),ec);
        fs::remove(dir,ec);
    }
    fs::path file() const { return dir / "pending"; }
    Staging(const Staging&) = delete;
    Staging& operator=(const Staging&) = delete;
private:
    fs::path dir;
};

inline void publish_new(const fs::path &staged, const fs::path &destination)
{
#ifdef _WIN32
    if (!MoveFileExW(staged.c_str(), destination.c_str(), MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("cannot commit new printer profile file");
#else
#ifdef SYS_renameat2
    if (::syscall(SYS_renameat2, AT_FDCWD, staged.c_str(), AT_FDCWD, destination.c_str(), 1 /* RENAME_NOREPLACE */) == 0)
        return;
    if (errno != ENOSYS && errno != EINVAL && errno != EOPNOTSUPP)
        throw std::runtime_error("cannot commit new printer profile file");
#endif
    fs::create_hard_link(staged, destination);
    fs::remove(staged);
#endif
}

inline std::string read(const fs::path &p)
{
    if (!regular(p) || fs::file_size(p) > 64 * 1024 * 1024)
        throw std::runtime_error("invalid printer profile file");
    std::ifstream in(p, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read printer profile");
    std::string bytes((std::istreambuf_iterator<char>(in)), {});
    if (in.bad()) throw std::runtime_error("incomplete printer profile read");
    return bytes;
}

inline Json config_json(std::string bytes)
{
    // Windows AppConfig writes a trailing checksum comment. Never silently accept other trailing data.
    static const std::regex footer(R"(\r?\n# MD5 checksum [0-9a-fA-F]{32}\r?\n?$)");
    const auto pos = bytes.rfind('\n', bytes.rfind("# MD5 checksum "));
    if (pos != std::string::npos && bytes.find("# MD5 checksum ", pos) != std::string::npos &&
        std::regex_match(bytes.cbegin() + pos, bytes.cend(), footer))
        bytes.resize(pos);
    auto j = Json::parse(bytes);
    if (!j.is_object() || (j.contains("app") && !j["app"].is_object()))
        throw std::runtime_error("invalid slicer configuration");
    return j;
}

inline std::string profile_folder(const Json &j)
{
    if (!j.contains("app")) return "default";
    auto folder = j["app"].value("preset_folder", std::string());
    if (folder.empty()) return "default";
    if (folder == "." || folder == ".." || folder.find_first_of("/\\:") != std::string::npos ||
        folder.find('\0') != std::string::npos || folder.back() == '.' || folder.back() == ' ')
        throw std::runtime_error("invalid preset folder");
    return folder;
}

inline void ensure_directory(const fs::path &p)
{
    if (!fs::exists(p) && !linked(p)) fs::create_directory(p);
    if (!directory(p)) throw std::runtime_error("unsafe preset directory");
}

struct PresetFile { fs::path dir; fs::path file; std::string name; };

// Match PresetCollection's one documented recursive 'base' directory and JSON-name precedence.
inline void presets(const fs::path &root, const fs::path &rel, std::vector<PresetFile> &out)
{
    fs::path dir = root / rel;
    if (!directory(dir)) return;
    if (directory(dir / "base")) presets(root, rel / "base", out);
    for (const auto &entry : fs::directory_iterator(dir)) {
        const auto f = entry.path();
        if (f.extension() != ".json" || !regular(f)) continue;
        auto j = Json::parse(read(f), nullptr, false);
        if (!j.is_object() || !j.contains("version") || !j["version"].is_string()) continue;
        const auto type = rel.begin()->u8string();
        if (j.contains("type") && j["type"] != type &&
            !(type == "machine" && j["type"] == "printer") &&
            !(type == "process" && j["type"] == "print")) continue;
        auto name = config_detail::text(j, "name");
        if (name.empty()) name = f.stem().u8string();
        out.push_back({rel,f.filename(),name});
    }
}

// Caller holds the target profile lock. Metadata is committed before the JSON that registers
// the preset, so a failed copy can be retried without exposing a half-written machine.
inline bool copy_pair(const fs::path &src, const fs::path &dst, const fs::path &scratch)
{
    fs::path meta_src = src, meta_dst = dst;
    meta_src.replace_extension(".info");
    meta_dst.replace_extension(".info");
    if (linked(meta_src) || linked(meta_dst) || linked(dst)) return false;
    for (const auto &pair : {std::make_pair(src,dst), std::make_pair(meta_src,meta_dst)}) {
        if (fs::exists(pair.second) &&
            (!regular(pair.second) || !regular(pair.first) || read(pair.first) != read(pair.second))) return false;
    }
    for (const auto &pair : {std::make_pair(meta_src,meta_dst), std::make_pair(src,dst)}) {
        if (!regular(pair.first) || fs::exists(pair.second)) continue;
        fs::copy_file(pair.first, scratch, fs::copy_options::overwrite_existing);
        // Imported user presets remain editable even if restored from read-only media.
        fs::permissions(scratch, fs::perms::owner_read | fs::perms::owner_write);
        if (fs::exists(pair.second) || linked(pair.second)) return false;
        publish_new(scratch, pair.second);
    }
    return regular(dst);
}

inline std::string key(std::string value)
{
    for (char &c : value) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return value;
}

inline void import_type(const fs::path &src, const fs::path &dst, const std::string &type,
                        const fs::path &scratch, Result &r, std::set<std::string> &machines)
{
    std::vector<PresetFile> old_files, current;
    presets(src, type, old_files);
    if (old_files.empty()) return;
    ensure_directory(dst / type);
    presets(dst, type, current);
    std::map<std::string,fs::path> names;
    for (const auto &f : current) names.emplace(key(f.name), f.dir / f.file);
    for (const auto &f : old_files) {
        fs::path rel = f.dir / f.file;
        auto found = names.find(key(f.name));
        if (found != names.end() && found->second != rel) { ++r.conflicts; continue; }
        fs::path parent = dst;
        for (const auto &part : f.dir) { parent /= part; ensure_directory(parent); }
        bool conflict = false;
        for (const auto &other : fs::directory_iterator(parent)) {
            if (other.path().filename() != f.file &&
                key(other.path().filename().u8string()) == key(f.file.u8string())) { conflict = true; break; }
        }
        const bool existed = regular(dst / rel);
        if (conflict || !copy_pair(src / rel, dst / rel, scratch)) { ++r.conflicts; continue; }
        if (!existed) ++r.copied;
        names.emplace(key(f.name),rel);
        if (type == "machine") machines.insert(f.name);
    }
}

inline bool complete(const Json &j, const std::string &marker) {
    if (!j.contains("app") || !j["app"].is_object()) return false;
    const auto it = j["app"].find(marker);
    return it != j["app"].end() && (*it == true || *it == "true");
}

// standard_legacy must be empty for explicit --datadir and portable installs.
template<class EncodeConfig>
Result migrate(const fs::path &target, const fs::path &standard_legacy, EncodeConfig encode, Json *loaded = nullptr)
{
    Result r;
    std::vector<std::pair<fs::path,fs::path>> sources;
    if (!directory(target)) return r;
    if (regular(target / "Snapmaker_Orca.conf"))
        sources.emplace_back(target,target / "Snapmaker_Orca.conf");
    if (!standard_legacy.empty() && directory(standard_legacy) && !fs::equivalent(target, standard_legacy)) {
        auto conf = standard_legacy / "Snapmaker_Orca.conf";
        if (!regular(conf)) conf = standard_legacy / "FOrcaSlicer.conf";
        if (regular(conf) || directory(standard_legacy / "user")) sources.emplace_back(standard_legacy,conf);
    }
    if (sources.empty()) return r;

    const fs::path active = target / "FOrcaSlicer.conf";
    if (loaded && !loaded->is_object()) return r;
    const std::string account = loaded ? profile_folder(*loaded) : "default";
    const auto marker_for = [&](const fs::path &source) {
        return std::string("snorca_printer_import_v1_") + (source == target ? "local_" : "legacy_") + account;
    };
    if (loaded && std::all_of(sources.begin(), sources.end(), [&](const auto &source) {
            return complete(*loaded, marker_for(source.first));
        })) return r;
    ImportLock lock(target / ".snorca-printer-import.lock");
    const bool fresh = !loaded;
    if (fresh && (fs::exists(active) || linked(active))) return r;
    if (!fresh && !regular(active)) return r;
    Json config = fresh ? Json::object() : *loaded;
    Staging staging(target);
    const auto scratch = staging.file();
    bool changed = false;
    for (const auto &[source, conf] : sources) {
        const auto marker = marker_for(source);
        if (complete(config,marker)) continue;
        try {
            Json legacy = regular(conf) ? config_json(read(conf)) : Json::object();
            if (profile_folder(legacy) != account) continue;
            const auto source_user = source / "user";
            std::set<std::string> available;
            const auto previous_count = r.copied + r.conflicts;
            if (directory(source_user) && directory(source_user / fs::u8path(account))) {
                const auto target_user = target / "user";
                ensure_directory(target_user);
                const auto dst = target_user / fs::u8path(account);
                ensure_directory(dst);
                for (const auto &type : {"machine", "filament", "process"})
                    import_type(source_user / fs::u8path(account), dst, type, scratch, r, available);
            }
            if (merge_printer_config(config,legacy,available,fresh,true) || !available.empty() ||
                previous_count != r.copied + r.conflicts) {
                config["app"][marker] = true;
                changed = true;
            }
        } catch (const std::exception &) {
            // A damaged or unreadable source must neither mask another usable installation
            // nor be recorded as complete. Files already published are safe to retry.
            ++r.incomplete;
        }
    }
    if (!changed) return r;
    if (loaded) {
        // A prior app may still save to the canonical file. Hand additions to the native
        // loader in memory; only an ordinary later AppConfig save writes existing settings.
        *loaded = std::move(config);
        r.committed = true;
        return r;
    }
    {
        std::ofstream out(scratch,std::ios::binary | std::ios::trunc);
        out.exceptions(std::ios::badbit | std::ios::failbit);
#ifndef _WIN32
        fs::permissions(scratch,fs::perms::owner_read | fs::perms::owner_write);
#endif
        out << encode(config.dump(4)); out.close();
    }
    publish_new(scratch, active);
    r.committed = true;
    return r;
}
} // namespace Slic3r::GUI::PrinterMigration
#endif
