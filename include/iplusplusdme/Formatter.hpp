// SPDX-License-Identifier: MIT
// Wire-format serialiser for I++ DME messages.
//
// Output rules (spec 6.1.4.2 + 6.2):
//   - No optional whitespace is inserted; we emit the canonical compact form.
//   - No CRLF is appended; callers add the line terminator before sending.
//   - Strings are emitted with surrounding double quotes; characters outside
//     the legal range cause an exception.
//
// All format() functions throw std::invalid_argument on bad inputs (e.g.
// strings containing CR/LF).
#pragma once

#include "Message.hpp"

#include <string>

namespace iplusplusdme {

class Formatter {
public:
    static std::string formatTag(const Tag& t);
    static std::string formatNumber(const NumberArg& n);
    static std::string formatString(const StringArg& s);
    static std::string formatProperty(const Property& p);
    static std::string formatArgument(const Argument& a);
    static std::string formatMethod(const Method& m);

    /// Full command line "TTTTT Method(args)". CRLF is NOT appended.
    static std::string formatCommand(const Command& c);

    /// Full response line.  CRLF is NOT appended.
    static std::string formatResponse(const Response& r);

    /// Convenience: shortcut for the four basic responses.
    static std::string formatAck(const Tag& t);
    static std::string formatDone(const Tag& t);
    static std::string formatData(const Tag& t,
                                  const std::vector<Property>& props);
    static std::string formatError(const Tag& t, const ErrorInfo& e);
};

} // namespace iplusplusdme
