// SPDX-License-Identifier: MIT
// AST representing the I++ DME wire grammar (spec 6.1.4.2).
//
//   Property :== Name "(" PropertyArgList ")"
//      where PropertyArgList :== [Number {"," Number}]
//   Argument :== String | Number | Property | ETag | BasicName
//   Method   :== BasicName "(" [Argument {"," Argument}] ")"
//   Command  :== (Tag | ETag) " " Method
//
// We use std::variant + recursive structs so a parsed line can be inspected
// with std::visit and re-serialised losslessly (modulo allowed whitespace).
#pragma once

#include "Errors.hpp"
#include "Tag.hpp"

#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace iplusplusdme {

struct Property; // forward
struct Method;   // forward

/// Argument := String | Number | Property | ETag | BasicName
/// Numbers are kept as their original textual form to avoid round-trip loss
/// (spec mandates "total number of digits shall not exceed 16" - serialising
/// through double would silently truncate).
struct StringArg { std::string value;     }; // unquoted; raw text between the q marks
struct NumberArg { std::string text;      }; // verbatim numeric text
struct NameArg   { std::string name;      }; // BasicName, e.g. "PartCsy"
struct ETagArg   { Tag tag;               }; // 'E' + 4 digits

using Argument = std::variant<
    StringArg,
    NumberArg,
    NameArg,
    ETagArg,
    std::shared_ptr<Property>,
    std::shared_ptr<Method>      // some grammars allow Method as Argument (rarely used)
>;

/// Property: Name "(" [Number {"," Number}] ")"
/// "Name" may be dotted, e.g. "Tool.PtMeasPar.Speed".
struct Property {
    std::string                name;       // dotted Name
    std::vector<NumberArg>     args;       // 0..n numbers
};

/// Method: BasicName "(" MethodArgList ")"
struct Method {
    std::string            name;
    std::vector<Argument>  args;
};

// -----------------------------------------------------------------------------
// Top-level message types
// -----------------------------------------------------------------------------
struct Command {
    Tag    tag;
    Method method;
};

struct AckResponse              { Tag tag; };
struct DoneResponse             { Tag tag; };

/// DataData :== NumData | PropData | Method | PropertyList   (spec 6.1.4.2)
/// We keep them as separate variants for clarity.
struct DataResponse {
    Tag tag;
    // The actual payload uses one of the four forms above. We store as a
    // sequence of "Property"-like tokens which is the most common form on
    // the wire (e.g. "X(99.93), Y(17.148)"). Less common forms can be
    // represented by callers serialising directly through Formatter.
    std::vector<Property> properties;     // payload, may be empty
    std::vector<NumberArg> numbers;       // alternative: NumData
    std::vector<StringArg> strings;       // alternative: PropData (pair)
    std::optional<Method>  method;        // alternative: Method form
};

struct ErrorResponse {
    Tag       tag;
    ErrorInfo info;
};

using Response = std::variant<AckResponse,
                              DoneResponse,
                              DataResponse,
                              ErrorResponse>;

} // namespace iplusplusdme
