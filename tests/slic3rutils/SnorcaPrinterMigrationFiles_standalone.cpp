#include "slic3r/GUI/SnorcaPrinterMigration.hpp"
#include <cassert>
#include <iostream>

namespace migration = Slic3r::GUI::PrinterMigration;
namespace fs = std::filesystem;
using Json = nlohmann::json;

static void write(const fs::path &file, const std::string &bytes)
{
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out << bytes;
}

int main()
{
    const auto root = fs::temp_directory_path() / ("snorca-test-" + std::to_string(std::random_device{}()));
    if (!fs::create_directory(root)) return 2;
    struct Cleanup {
        fs::path root;
        ~Cleanup() { std::error_code ec; fs::remove_all(root, ec); }
    } cleanup{root};
    const auto src = root / "Snapmaker_Orca";
    const auto dst = root / "FOrcaSlicer";
    const auto conf = dst / "FOrcaSlicer.conf";
    const fs::path profile = fs::path("user") / "default" / "machine" / "Studio.json";
    const auto encode = [](const std::string &body) { return body + "\n"; };
    const auto preset = Json{{"version","2.4.1.0"},{"name","Studio"},{"type","printer"},
                             {"mms_host","192.0.2.10"}}.dump();
    write(src / profile, preset);
    auto sidecar = profile;
    sidecar.replace_extension(".info");
    write(src / sidecar, "sync_info = local");
    fs::permissions(src / profile, fs::perms::owner_read);
    fs::permissions(src / sidecar, fs::perms::owner_read);
    write(src / "Snapmaker_Orca.conf", Json{{"presets",{{"machine","Studio"}}}}.dump());
    write(dst / "Snapmaker_Orca.conf", "incomplete legacy config");
    write(conf, Json{{"app",{{"language","existing"}}},{"presets",{{"machine","Default Printer"}}}}.dump());

    Json loaded = migration::config_json(migration::read(conf));
    Json newer = loaded;
    newer["app"]["language"] = "changed by another writer";
    write(conf, newer.dump());
    const auto upgrade = migration::migrate(dst, src, encode, &loaded);
    assert(upgrade.committed && upgrade.copied == 1 && upgrade.incomplete == 1);
    assert(loaded["presets"]["machine"] == "Studio");
    assert(migration::read(conf) == newer.dump());
    assert(migration::read(dst / profile) == preset && migration::read(src / profile) == preset);

    for (const auto &name : {profile, sidecar}) {
        const auto writable = [](const fs::path &p) {
            return (fs::status(p).permissions() & fs::perms::owner_write) != fs::perms::none;
        };
        assert(!writable(src / name) && writable(dst / name));
        write(dst / name, "user edit");
        assert(migration::read(dst / name) == "user edit");
        // Allow the test's read-only input files to be cleaned up on Windows.
        fs::permissions(src / name, fs::perms::owner_read | fs::perms::owner_write);
    }

    fs::remove(dst / profile);
    const auto again = migration::migrate(dst, src, encode, &loaded);
    assert(!again.committed && !fs::exists(dst / profile));

    const auto portable = root / "portable";
    fs::create_directory(portable);
    assert(!migration::migrate(portable, {}, encode).committed && !fs::exists(portable / profile));

    const auto fresh = root / "new";
    fs::create_directory(fresh);
    assert(migration::migrate(fresh, src, encode).committed);
    assert(migration::config_json(migration::read(fresh / "FOrcaSlicer.conf"))["presets"]["machine"] == "Studio");
    assert(migration::read(fresh / profile) == preset);

    write(root / "pending","pending");
    write(root / "winner","earlier");
    bool refused = false;
    try { migration::publish_new(root / "pending",root / "winner"); }
    catch (const std::exception &) { refused = true; }
    assert(refused && migration::read(root / "winner") == "earlier");
    std::cout << "Printer profile migration file checks passed\n";
}
