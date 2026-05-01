// SPDX-License-Identifier: MIT
// I++ DME Version 1.7 Protocol Constants
// Reference: I++ DME Specification v1.7, Section 6 (Protocol)
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace iplusplusdme {

// -----------------------------------------------------------------------------
// TCP/IP ports (spec 2.4)
// -----------------------------------------------------------------------------
inline constexpr std::uint16_t kApplicationPort = 1294; // required (2.4.1)
// Monitor / Diagnostics / Info ports are vendor-defined (2.4.2 - 2.4.4).

// -----------------------------------------------------------------------------
// Line termination and limits (spec 6.1.1, 6.2)
// -----------------------------------------------------------------------------
inline constexpr char        kCR              = '\r'; // ASCII 13
inline constexpr char        kLF              = '\n'; // ASCII 10
inline constexpr std::string_view kLineTerminator = "\r\n";
inline constexpr std::size_t kMaxLineLength    = 65536; // 6.2

// ASCII printable range (6.1.1): 32 .. 126, excluding 34 (double quote) for Char,
// but the double quote itself is allowed as a string delimiter.
inline constexpr char kAsciiMin = 32;   // space
inline constexpr char kAsciiMax = 126;  // ~

// -----------------------------------------------------------------------------
// Response markers at column 7 (spec 6.2.2.2 / 6.2.2.3)
// -----------------------------------------------------------------------------
enum class ResponseKind : char {
    Ack                 = '&', // command accepted
    TransactionComplete = '%', // command finished
    Data                = '#', // data line
    Error               = '!', // error line
};

// -----------------------------------------------------------------------------
// Tag layout (spec 6.2.1)
// -----------------------------------------------------------------------------
//  CommandTag : 5 ASCII digits, "00001" .. "99999"   (00000 forbidden)
//  EventTag   : 'E' + 4 ASCII digits, "E0001" .. "E9999"
//  ETag0      : "E0000"   reserved for unsolicited events from server.
inline constexpr std::size_t kTagWidth      = 5; // both forms occupy 5 chars
inline constexpr std::uint32_t kCommandTagMin = 1;
inline constexpr std::uint32_t kCommandTagMax = 99999;
inline constexpr std::uint32_t kEventTagMin   = 1;
inline constexpr std::uint32_t kEventTagMax   = 9999;

// -----------------------------------------------------------------------------
// Units (spec 6.1.2). Numeric values exchanged on the wire MUST use these.
// -----------------------------------------------------------------------------
//   Length      : millimetres
//   Time        : seconds
//   Angles      : decimal degrees
//   Temperature : degrees Celsius
//   Force       : newtons
// (We don't enforce types here; this is documentation for implementers.)

// -----------------------------------------------------------------------------
// Number formatting (spec 6.1.4.2)
// -----------------------------------------------------------------------------
// "the total number of digits shall not exceed 16"
inline constexpr int kNumberMaxDigits = 16;

// -----------------------------------------------------------------------------
// XMLData delimiter (spec 6.1.4.2)
// -----------------------------------------------------------------------------
//   XMLData :== §XMLDocument§§§
// The U+00A7 SECTION SIGN ('§') in the spec is encoded here as the ASCII
// fallback recommended by NIST test bed implementations: a literal $.
// Implementers may override at compile time if a different convention is
// required by the peer.
#ifndef IPLUSPLUSDME_XML_DELIM
#  define IPLUSPLUSDME_XML_DELIM "$"
#endif
inline constexpr std::string_view kXmlOpenDelim  = IPLUSPLUSDME_XML_DELIM;
inline constexpr std::string_view kXmlCloseDelim = IPLUSPLUSDME_XML_DELIM IPLUSPLUSDME_XML_DELIM IPLUSPLUSDME_XML_DELIM;

} // namespace iplusplusdme
