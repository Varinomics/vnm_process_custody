#pragma once

#include <cstddef>
#include <cstdint>

namespace vnm::process_custody::detail {

inline constexpr std::size_t k_length_prefix_bytes = 4;

constexpr void encode_length(std::size_t in_size, std::uint8_t out_prefix[k_length_prefix_bytes])
{
    const auto value = static_cast<std::uint32_t>(in_size);
    out_prefix[0] = static_cast<std::uint8_t>(value >> 24);
    out_prefix[1] = static_cast<std::uint8_t>(value >> 16);
    out_prefix[2] = static_cast<std::uint8_t>(value >> 8);
    out_prefix[3] = static_cast<std::uint8_t>(value);
}

constexpr std::uint32_t decode_length(const std::uint8_t in_prefix[k_length_prefix_bytes])
{
    return
        (static_cast<std::uint32_t>(in_prefix[0]) << 24) |
        (static_cast<std::uint32_t>(in_prefix[1]) << 16) |
        (static_cast<std::uint32_t>(in_prefix[2]) << 8)  |
        static_cast<std::uint32_t>(in_prefix[3]);
}

} // namespace vnm::process_custody::detail
