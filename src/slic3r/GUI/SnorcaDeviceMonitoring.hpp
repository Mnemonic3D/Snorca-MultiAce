#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <nlohmann/json.hpp>

namespace Slic3r::GUI::DeviceMonitoring {

inline constexpr const char* camera_info = "/multiace/api/webcam/info";
inline constexpr const char* camera_snapshot = "/multiace/api/webcam/snapshot";
inline constexpr const char* display_info = "/multiace/api/screen-available";
inline constexpr const char* display_snapshot = "/screen/snapshot";
inline constexpr std::size_t max_frame_bytes = 2 * 1024 * 1024;

enum class Availability { Unknown, Unavailable, Available };
enum class Raster { Invalid, PNG, JPEG };

inline Availability availability(const nlohmann::json& data, bool camera)
{
    if (!data.is_object() || !data.contains("available") || !data["available"].is_boolean())
        return Availability::Unknown;
    if (!data["available"].get<bool>())
        return Availability::Unavailable;
    if (camera && (!data.contains("snapshot_path") || data["snapshot_path"] != "/api/webcam/snapshot"))
        return Availability::Unavailable;
    return Availability::Available;
}

inline bool bounded_dimensions(unsigned w, unsigned h)
{
    return w && h && w <= 2048 && h <= 2048 && w * h <= 2048 * 1200;
}

inline unsigned big_endian(std::string_view data, std::size_t at, std::size_t count)
{
    unsigned value = 0;
    for (std::size_t i = at; i < at + count; ++i)
        value = (value << 8) | static_cast<unsigned char>(data[i]);
    return value;
}

// Strip PNG metadata before decoding. Chunks are length checked before access.
inline bool clean_png(std::string& data)
{
    if (data.size() < 45 || data.substr(0, 8) != "\x89PNG\r\n\x1a\n" ||
        big_endian(data, 8, 4) != 13 || data.compare(12, 4, "IHDR") != 0 ||
        !bounded_dimensions(big_endian(data, 16, 4), big_endian(data, 20, 4))) return false;
    std::string pixels = data.substr(0, 33);
    bool has_image_data = false;
    for (std::size_t at = 33; at + 12 <= data.size();) {
        const unsigned len = big_endian(data, at, 4);
        if (len > data.size() - at - 12) return false;
        const auto tag = std::string_view(data).substr(at + 4, 4);
        if (tag == "IDAT") has_image_data = true;
        if (tag == "IEND") {
            if (len || at + 12 != data.size() || !has_image_data) return false;
            pixels.append(data, at, 12);
            data = std::move(pixels);
            return true;
        }
        if (tag == "IDAT" || tag == "PLTE" || tag == "tRNS")
            pixels.append(data, at, 12 + len);
        else if ((tag[0] & 32) == 0)
            return false;
        at += 12 + len;
    }
    return false;
}

inline Raster raster(std::string& data)
{
    if (data.size() < 12 || data.size() > max_frame_bytes) return Raster::Invalid;
    if (data.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0)
        return clean_png(data) ? Raster::PNG : Raster::Invalid;
    const auto big = [&](std::size_t at, std::size_t count) { return big_endian(data, at, count); };
    if (big(0, 2) != 0xffd8 || big(data.size() - 2, 2) != 0xffd9)
        return Raster::Invalid;
    // JPEG frame header precedes the compressed scan data.
    for (std::size_t at = 2; at + 4 <= data.size();) {
        if (big(at++, 1) != 0xff) return Raster::Invalid;
        while (at < data.size() && big(at, 1) == 0xff) ++at;
        if (at + 3 > data.size()) return Raster::Invalid;
        const unsigned marker = big(at++, 1);
        if (marker == 0xda || marker == 0xd9) return Raster::Invalid;
        const unsigned len = big(at, 2);
        if (len < 2 || len > data.size() - at) return Raster::Invalid;
        if (marker == 0xc0 || marker == 0xc1 || marker == 0xc2)
            return len >= 8 && bounded_dimensions(big(at + 5, 2), big(at + 3, 2))
                ? Raster::JPEG : Raster::Invalid;
        at += len;
    }
    return Raster::Invalid;
}

} // namespace Slic3r::GUI::DeviceMonitoring
