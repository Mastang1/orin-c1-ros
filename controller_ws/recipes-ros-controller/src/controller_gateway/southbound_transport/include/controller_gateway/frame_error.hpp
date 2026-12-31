#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace controller {
namespace southbound {

// Preserve the complete rejected payload, including bad lengths and embedded zeros.
// The IPCS callback may pass volatile UIO bytes. Do not allocate or throw here.
inline void report_invalid(const char* direction, const volatile std::uint8_t* bytes,
                           std::size_t length) noexcept
{
    flockfile(stderr);
    std::fprintf(stderr, "Invalid %s frame len=%zu hex=", direction, length);
    for (std::size_t i = 0; i < length; ++i) {
        std::fprintf(stderr, "%s%02X", i == 0 ? "" : " ", static_cast<unsigned>(bytes[i]));
    }
    std::fputc('\n', stderr);
    funlockfile(stderr);
}

}  // namespace southbound
}  // namespace controller
