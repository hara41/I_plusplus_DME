// SPDX-License-Identifier: MIT
#include "iplusplusdme/Tag.hpp"

#include <array>
#include <cctype>
#include <cstdio>

namespace iplusplusdme {

std::optional<Tag> Tag::parse(std::string_view text) {
    if (text.size() != kTagWidth) {
        return std::nullopt;
    }

    if (text[0] == 'E') {
        // EventTag : 'E' + 4 digits, "E0000" .. "E9999"
        std::uint32_t v = 0;
        for (std::size_t i = 1; i < kTagWidth; ++i) {
            const char c = text[i];
            if (c < '0' || c > '9') return std::nullopt;
            v = v * 10 + static_cast<std::uint32_t>(c - '0');
        }
        // 'E0000' is the legitimate unsolicited-event tag (spec 6.2.1).
        if (v == 0) {
            return unsolicitedEvent();
        }
        // Other range checks already covered by 4-digit width.
        return Tag{TagKind::Event, v};
    }

    // CommandTag : 5 digits. "00000" is forbidden (spec 6.2.1).
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < kTagWidth; ++i) {
        const char c = text[i];
        if (c < '0' || c > '9') return std::nullopt;
        v = v * 10 + static_cast<std::uint32_t>(c - '0');
    }
    if (v < kCommandTagMin) return std::nullopt;
    return Tag{TagKind::Command, v};
}

std::string Tag::toString() const {
    std::array<char, kTagWidth + 1> buf{};
    if (kind_ == TagKind::Event) {
        // value_ may legitimately be 0 here for ETag0.
        std::snprintf(buf.data(), buf.size(), "E%04u",
                      static_cast<unsigned>(value_));
    } else {
        std::snprintf(buf.data(), buf.size(), "%05u",
                      static_cast<unsigned>(value_));
    }
    return std::string(buf.data(), kTagWidth);
}

} // namespace iplusplusdme
