#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <istream>
#include <memory>
#include <stdexcept>
#include <string>

#include <openssl/evp.h>
#include <zlib.h>

namespace Slic3r {
namespace snorca {

struct GzipResult {
    std::uint64_t original_size{};
    std::uint64_t gzip_size{};
    std::string sha256;
    bool cancelled{};
};

// The digest and compressed bytes are generated from the same read of the file.
template<class Write, class Cancelled>
GzipResult compress_gcode(std::istream &input, std::uint64_t limit, Write write, Cancelled cancelled)
{
    GzipResult result;
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> digest(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    if (!digest || EVP_DigestInit_ex(digest.get(), EVP_sha256(), nullptr) != 1)
        throw std::runtime_error("Could not initialize SHA-256.");
    z_stream codec{};
    if (deflateInit2(&codec, Z_BEST_SPEED, Z_DEFLATED, MAX_WBITS + 16, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        throw std::runtime_error("Could not initialize gzip.");
    struct End { z_stream &s; ~End() { deflateEnd(&s); } } end{codec};
    std::array<unsigned char, 64 * 1024> in, out;
    int status = Z_OK;
    while (status != Z_STREAM_END) {
        if (cancelled()) { result.cancelled = true; return result; }
        input.read(reinterpret_cast<char*>(in.data()), in.size());
        const auto count = static_cast<std::size_t>(input.gcount());
        if (input.bad() || (input.fail() && !input.eof()))
            throw std::runtime_error("Could not read the print file.");
        if (count > limit - result.original_size)
            throw std::runtime_error("Print file exceeded the negotiated size limit.");
        result.original_size += count;
        if (EVP_DigestUpdate(digest.get(), in.data(), count) != 1)
            throw std::runtime_error("Could not hash the print file.");
        codec.next_in = in.data();
        codec.avail_in = static_cast<uInt>(count);
        do {
            codec.next_out = out.data();
            codec.avail_out = static_cast<uInt>(out.size());
            status = deflate(&codec, input.eof() ? Z_FINISH : Z_NO_FLUSH);
            if (status != Z_OK && status != Z_STREAM_END)
                throw std::runtime_error("Could not compress the print file.");
            const auto produced = out.size() - codec.avail_out;
            if (produced && !write(out.data(), produced))
                throw std::runtime_error("Could not write the compressed print file.");
            result.gzip_size += produced;
        } while (codec.avail_in || (input.eof() && status != Z_STREAM_END));
    }
    unsigned char sha[EVP_MAX_MD_SIZE];
    unsigned length = 0;
    if (EVP_DigestFinal_ex(digest.get(), sha, &length) != 1 || length != 32)
        throw std::runtime_error("Could not finish hashing the print file.");
    static constexpr char hex[] = "0123456789abcdef";
    for (unsigned i = 0; i < length; ++i) {
        result.sha256 += hex[sha[i] >> 4];
        result.sha256 += hex[sha[i] & 15];
    }
    return result;
}

} // namespace snorca
} // namespace Slic3r
