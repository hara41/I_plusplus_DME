// SPDX-License-Identifier: MIT
// Line-oriented parser for I++ DME (spec 6.1.4.2 / 6.2)
//
//   The parser consumes ONE line (without the terminating CRLF) and produces
//   either a Command (for client->server lines) or a Response (for the
//   reverse direction). The discriminator is the character at column 7 of
//   the line:
//
//       column 7         | message kind
//       -----------------+--------------------------
//       letter / digit   | Command (Method follows)
//       '&'              | Ack
//       '%'              | TransactionComplete
//       '#'              | Data
//       '!'              | Error
//
//   A ParseError is thrown for grammatical violations. The intended use is:
//
//       try {
//           auto cmd = Parser::parseCommandLine(line);
//           ...
//       } catch (const ParseError& e) {
//           // respond with error 0001 (Illegal tag), 0007 (Illegal char), etc.
//       }
#pragma once

#include "Message.hpp"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace iplusplusdme {

class ParseError : public std::runtime_error {
public:
    ParseError(std::uint16_t code, std::string what)
        : std::runtime_error(std::move(what)), code_(code) {}
    [[nodiscard]] std::uint16_t code() const noexcept { return code_; }
private:
    std::uint16_t code_;
};

class Parser {
public:
    /// Parse a command line (client -> server). The argument must NOT contain
    /// the terminating CRLF.
    static Command parseCommandLine(std::string_view line);

    /// Parse a response line (server -> client). The argument must NOT contain
    /// the terminating CRLF.
    static Response parseResponseLine(std::string_view line);

    // ---- low-level helpers, exposed mainly for tests ----------------------

    /// Parse a Method "Name(args...)" starting at position 0 in text. The
    /// entire input must be consumed.
    static Method parseMethod(std::string_view text);

    /// Parse a Property "Name(numbers...)".
    static Property parseProperty(std::string_view text);

    /// Validate that all bytes are within the printable ASCII range allowed
    /// by spec 6.1.1. Throws ParseError(0007) on violation.
    static void requireLegalChars(std::string_view line);
};

} // namespace iplusplusdme
