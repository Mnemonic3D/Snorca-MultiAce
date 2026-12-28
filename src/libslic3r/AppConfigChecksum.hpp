#pragma once

#include <boost/algorithm/hex.hpp>
#include <boost/uuid/detail/md5.hpp>
#include <cassert>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

namespace Slic3r::AppConfigChecksum {

// Keep the exact existing AppConfig writer's checksum representation.
inline std::string line(std::string_view data)
{
    boost::uuids::detail::md5 hash;
    boost::uuids::detail::md5::digest_type digest{};
    std::string hex;
    hash.process_bytes(data.data(), data.size());
    hash.get_digest(digest);
    boost::algorithm::hex(digest, digest + std::size(digest), std::back_inserter(hex));
    assert(hex.size() == 32);
    return "# MD5 checksum " + hex + "\n";
}

// A save confirmation is stricter than a legacy configuration load. Windows
// writes this checksum line in text mode; wxFile reads the raw CRLF bytes.
// Normalize only CRLF to the same LF representation used by AppConfig's
// text-stream loader. Reject a missing/corrupt/incomplete or extra trailer.
inline std::optional<std::string> verified_windows_json_body(std::string_view raw)
{
    std::string text;
    text.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\r') {
            if (i + 1 >= raw.size() || raw[i + 1] != '\n') return std::nullopt;
            continue;
        }
        text.push_back(raw[i]);
    }
    const auto trailer = text.rfind("\n# MD5 checksum ");
    if (trailer == std::string::npos) return std::nullopt;
    const std::string_view body(text.data(), trailer);
    if (std::string_view(text).substr(trailer + 1) != line(body)) return std::nullopt;
    return std::string(body);
}

inline std::optional<std::string> saved_json_body(std::string_view raw)
{
#ifdef _WIN32
    return verified_windows_json_body(raw);
#else
    return std::string(raw);
#endif
}

} // namespace Slic3r::AppConfigChecksum
