#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace renegade::bridge
{
    bool ComputePayloadSha256(const std::uint8_t* data, std::size_t size,
        std::string& digest, std::string& error);
    bool ComputePayloadSha256(const std::vector<std::uint8_t>& payload,
        std::string& digest, std::string& error);
}
