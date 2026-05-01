// SPDX-License-Identifier: MIT
// Tag types for I++ DME protocol (spec 6.2.1)
#pragma once

#include "Protocol.hpp"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace iplusplusdme {

/// Discriminates the two tag forms defined by the spec.
enum class TagKind { Command, Event };

/// A 5-character tag identifying a transaction (CommandTag) or an event
/// channel (EventTag). Internally the numeric value and kind are stored;
/// the zero-padded textual form is reproduced exactly per spec 6.2.1.
class Tag {
public:
    Tag() = default;

    static Tag command(std::uint32_t value) {
        if (value < kCommandTagMin || value > kCommandTagMax) {
            throw std::out_of_range(
                "CommandTag out of range (must be 00001..99999)");
        }
        return Tag{TagKind::Command, value};
    }

    static Tag event(std::uint32_t value) {
        // 'E0000' is reserved (ETag0) for unsolicited events. It is a *valid*
        // value to receive, but it cannot be created via event(); use
        // unsolicitedEvent() for clarity.
        if (value < kEventTagMin || value > kEventTagMax) {
            throw std::out_of_range(
                "EventTag out of range (must be E0001..E9999)");
        }
        return Tag{TagKind::Event, value};
    }

    /// 'E0000' - the unsolicited-event tag. Spec 6.2.1.
    static Tag unsolicitedEvent() { return Tag{TagKind::Event, 0}; }

    /// Parse a 5-character tag exactly as it appears at the start of a line.
    /// Returns std::nullopt if the text doesn't match either tag grammar.
    static std::optional<Tag> parse(std::string_view text);

    [[nodiscard]] TagKind        kind()  const { return kind_; }
    [[nodiscard]] std::uint32_t  value() const { return value_; }
    [[nodiscard]] bool           isCommand() const { return kind_ == TagKind::Command; }
    [[nodiscard]] bool           isEvent()   const { return kind_ == TagKind::Event; }
    [[nodiscard]] bool           isUnsolicited() const {
        return kind_ == TagKind::Event && value_ == 0;
    }

    /// Render the tag as it appears on the wire. Always 5 characters.
    [[nodiscard]] std::string toString() const;

    bool operator==(const Tag& rhs) const noexcept {
        return kind_ == rhs.kind_ && value_ == rhs.value_;
    }
    bool operator!=(const Tag& rhs) const noexcept { return !(*this == rhs); }

private:
    Tag(TagKind k, std::uint32_t v) : kind_(k), value_(v) {}

    TagKind       kind_  = TagKind::Command;
    std::uint32_t value_ = 0; // 0 only valid when kind_==Event (ETag0)
};

} // namespace iplusplusdme
