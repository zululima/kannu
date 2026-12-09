#pragma once

#include <cstdint>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace kannu::test {

// NIP-19's bech32 form of a secret key given in hex, so a test can sign in with a key it made.
inline std::string nsec(const std::string& secretKeyHex) {
    static constexpr char charset[] = "qpzry9x8gf2tvdw0s3jn54khce6mua7l";
    if (secretKeyHex.size() != 64) throw std::invalid_argument("a secret key is 32 bytes");
    std::vector<std::uint8_t> data;
    std::uint32_t accumulator = 0;
    int bits = 0;
    for (std::size_t i = 0; i < 64; i += 2) {
        const auto byte = static_cast<std::uint32_t>(std::stoul(secretKeyHex.substr(i, 2), nullptr, 16));
        accumulator = (accumulator << 8) | byte;
        bits += 8;
        while (bits >= 5) {
            bits -= 5;
            data.push_back((accumulator >> bits) & 31);
        }
    }
    if (bits > 0) data.push_back((accumulator << (5 - bits)) & 31);

    auto polymod = [](const std::vector<std::uint8_t>& values) {
        static constexpr std::uint32_t generator[] = {0x3b6a57b2, 0x26508e6d, 0x1ea119fa,
                                                      0x3d4233dd, 0x2a1462b3};
        std::uint32_t check = 1;
        for (auto value : values) {
            const std::uint32_t top = check >> 25;
            check = ((check & 0x1ffffff) << 5) ^ value;
            for (int i = 0; i < 5; ++i)
                if ((top >> i) & 1) check ^= generator[i];
        }
        return check;
    };
    const std::string prefix = "nsec";
    std::vector<std::uint8_t> values;
    for (char c : prefix) values.push_back(static_cast<std::uint8_t>(c) >> 5);
    values.push_back(0);
    for (char c : prefix) values.push_back(static_cast<std::uint8_t>(c) & 31);
    values.insert(values.end(), data.begin(), data.end());
    values.insert(values.end(), 6, 0);
    const std::uint32_t check = polymod(values) ^ 1;

    std::string result = prefix + "1";
    for (auto value : data) result += charset[value];
    for (int i = 0; i < 6; ++i) result += charset[(check >> (5 * (5 - i))) & 31];
    return result;
}

// 32 random bytes in hex: a throwaway secret key that only this test ever holds.
inline std::string randomSecretKeyHex() {
    std::random_device device;
    static constexpr char digits[] = "0123456789abcdef";
    std::string hex;
    for (int i = 0; i < 32; ++i) {
        const unsigned value = device() & 0xff;
        hex += digits[value >> 4];
        hex += digits[value & 15];
    }
    return hex;
}

}  // namespace kannu::test
