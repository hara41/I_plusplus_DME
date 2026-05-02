// SPDX-License-Identifier: MIT
#include "iplusplusdme/Parser.hpp"

#include <cctype>
#include <charconv>
#include <cstdlib>
#include <string>

namespace iplusplusdme {

namespace {

// ---------- Tokenizer -------------------------------------------------------
class Cursor {
public:
    explicit Cursor(std::string_view s) : s_(s) {}

    bool   eof() const noexcept { return pos_ >= s_.size(); }
    char   peek() const         { return eof() ? '\0' : s_[pos_]; }
    char   get()                { return eof() ? '\0' : s_[pos_++]; }
    std::size_t pos() const     { return pos_; }
    std::string_view rest() const { return s_.substr(pos_); }

    void skipSpaces() { while (!eof() && s_[pos_] == ' ') ++pos_; }

    bool consume(char c) {
        if (peek() == c) { ++pos_; return true; }
        return false;
    }
    void expect(char c, std::uint16_t errCode, const char* msg) {
        if (!consume(c)) throw ParseError(errCode, msg);
    }
private:
    std::string_view s_;
    std::size_t      pos_ = 0;
};

// BasicName :== Alp { Alp | Num }
bool isAlpha(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}
bool isDigit(char c) { return c >= '0' && c <= '9'; }

std::string parseBasicName(Cursor& cur) {
    if (cur.eof() || !isAlpha(cur.peek())) {
        throw ParseError(error_codes::ProtocolError,
                         "Expected BasicName (letter)");
    }
    std::string out;
    out.push_back(cur.get());
    while (!cur.eof() && (isAlpha(cur.peek()) || isDigit(cur.peek()))) {
        out.push_back(cur.get());
    }
    return out;
}

// Name :== BasicName { "." BasicName }
std::string parseDottedName(Cursor& cur) {
    std::string out = parseBasicName(cur);
    while (cur.peek() == '.') {
        cur.get();
        out.push_back('.');
        out += parseBasicName(cur);
    }
    return out;
}

// Number :== ["+"|"-"]( (digits["."]digits) | ("."digits) )[Exponent]
//   max 16 digits total (not enforced strictly here; we just scan).
std::string parseNumber(Cursor& cur) {
    std::string out;
    if (cur.peek() == '+' || cur.peek() == '-') out.push_back(cur.get());

    bool sawDigit = false;
    while (isDigit(cur.peek())) { out.push_back(cur.get()); sawDigit = true; }
    if (cur.peek() == '.') {
        out.push_back(cur.get());
        while (isDigit(cur.peek())) { out.push_back(cur.get()); sawDigit = true; }
    }
    if (!sawDigit) {
        throw ParseError(error_codes::BadArgument,
                         "Number requires at least one digit");
    }
    // Exponent
    if (cur.peek() == 'E' || cur.peek() == 'e') {
        out.push_back(cur.get());
        if (cur.peek() == '+' || cur.peek() == '-') out.push_back(cur.get());
        int eDigits = 0;
        while (isDigit(cur.peek()) && eDigits < 3) {
            out.push_back(cur.get());
            ++eDigits;
        }
        if (eDigits == 0) {
            throw ParseError(error_codes::BadArgument,
                             "Exponent without digits");
        }
    }
    return out;
}

// String :== '"' Char {Char} '"'
//   where Char is ASCII 32..126 except '"'.
std::string parseQuotedString(Cursor& cur) {
    if (!cur.consume('"')) {
        throw ParseError(error_codes::BadArgument,
                         "Expected opening '\"' for String");
    }
    std::string out;
    while (true) {
        if (cur.eof()) {
            throw ParseError(error_codes::BadArgument,
                             "Unterminated String literal");
        }
        const char c = cur.get();
        if (c == '"') break;
        if (c < kAsciiMin || c > kAsciiMax) {
            throw ParseError(error_codes::IllegalCharacter,
                             "Illegal character inside String");
        }
        out.push_back(c);
    }
    return out;
}

// Forward declarations for mutual recursion with parseArgument.
Method   parseMethodInner(Cursor& cur);
Property parsePropertyInner(Cursor& cur, std::string firstName);

// PropertyArgList :== [Number { "," Number }]
std::vector<NumberArg> parsePropertyArgs(Cursor& cur) {
    std::vector<NumberArg> args;
    cur.skipSpaces();
    if (cur.peek() == ')') return args;
    args.push_back(NumberArg{ parseNumber(cur) });
    while (true) {
        cur.skipSpaces();
        if (cur.peek() != ',') break;
        cur.get();
        cur.skipSpaces();
        args.push_back(NumberArg{ parseNumber(cur) });
    }
    return args;
}

// Argument :== String | Number | Property | ETag | BasicName
Argument parseArgument(Cursor& cur) {
    cur.skipSpaces();
    const char c = cur.peek();

    if (c == '"') {
        return StringArg{ parseQuotedString(cur) };
    }
    if (c == '+' || c == '-' || c == '.' || isDigit(c)) {
        return NumberArg{ parseNumber(cur) };
    }
    if (isAlpha(c)) {
        // ETag, Property, or BasicName.
        // ETag is "E" followed by exactly 4 digits, no '(' afterward.
        if (c == 'E') {
            // Look ahead 5 characters for the strict ETag pattern.
            std::string_view remain = cur.rest();
            if (remain.size() >= 5 &&
                isDigit(remain[1]) && isDigit(remain[2]) &&
                isDigit(remain[3]) && isDigit(remain[4]) &&
                (remain.size() == 5 || (remain[5] != '.' && remain[5] != '('))) {
                // consume E####
                std::string et;
                for (int i = 0; i < 5; ++i) et.push_back(cur.get());
                auto t = Tag::parse(et);
                if (!t) {
                    throw ParseError(error_codes::IllegalTag,
                                     "Malformed ETag in argument");
                }
                return ETagArg{ *t };
            }
        }
        // Otherwise it's a (possibly dotted) name. If followed by '(' it's a
        // Property; if not, it's a BasicName/Name argument.
        std::string name = parseDottedName(cur);
        cur.skipSpaces();
        if (cur.peek() == '(') {
            cur.get();
            Property p;
            p.name = std::move(name);
            p.args = parsePropertyArgs(cur);
            cur.skipSpaces();
            cur.expect(')', error_codes::ProtocolError,
                       "Expected ')' to close Property");
            return std::make_shared<Property>(std::move(p));
        }
        return NameArg{ std::move(name) };
    }
    throw ParseError(error_codes::BadArgument,
                     std::string("Unexpected character in Argument: '") + c + "'");
}

// Method := BasicName "(" [Argument {"," Argument}] ")"
Method parseMethodInner(Cursor& cur) {
    Method m;
    m.name = parseBasicName(cur);
    cur.skipSpaces();
    cur.expect('(', error_codes::ProtocolError, "Expected '('");
    cur.skipSpaces();
    if (cur.peek() == ')') {
        cur.get();
        return m;
    }
    m.args.push_back(parseArgument(cur));
    while (true) {
        cur.skipSpaces();
        if (cur.peek() != ',') break;
        cur.get();
        m.args.push_back(parseArgument(cur));
    }
    cur.skipSpaces();
    cur.expect(')', error_codes::ProtocolError, "Expected ')' to close Method");
    return m;
}

Property parsePropertyInner(Cursor& cur, std::string firstName) {
    Property p;
    p.name = std::move(firstName);
    cur.skipSpaces();
    cur.expect('(', error_codes::ProtocolError, "Expected '(' in Property");
    p.args = parsePropertyArgs(cur);
    cur.skipSpaces();
    cur.expect(')', error_codes::ProtocolError, "Expected ')' in Property");
    return p;
}

// Parse "X(99.93), Y(17.148), ..." into a list of Property tokens.
std::vector<Property> parsePropertyList(Cursor& cur) {
    std::vector<Property> out;
    cur.skipSpaces();
    if (cur.eof()) return out;
    while (true) {
        std::string name = parseDottedName(cur);
        out.push_back(parsePropertyInner(cur, std::move(name)));
        cur.skipSpaces();
        if (cur.peek() != ',') break;
        cur.get();
        cur.skipSpaces();
    }
    return out;
}

ErrorInfo parseErrorPayload(Cursor& cur) {
    // Expect:  Error ( F1 , F2 , F3 , Text )
    cur.skipSpaces();
    if (parseBasicName(cur) != "Error") {
        throw ParseError(error_codes::ProtocolError,
                         "Error response missing 'Error' keyword");
    }
    cur.skipSpaces();
    cur.expect('(', error_codes::ProtocolError, "Expected '(' in Error");

    // F1: a single severity digit (we accept 0, 1, 2, 3, 9).
    cur.skipSpaces();
    if (!isDigit(cur.peek())) {
        throw ParseError(error_codes::ProtocolError, "Expected F1 digit");
    }
    const char sev = cur.get();
    cur.skipSpaces();
    cur.expect(',', error_codes::ProtocolError, "Expected ',' after F1");

    // F2: 4-digit error number.
    cur.skipSpaces();
    std::string f2;
    while (isDigit(cur.peek())) f2.push_back(cur.get());
    if (f2.empty()) {
        throw ParseError(error_codes::ProtocolError, "Expected F2 digits");
    }
    cur.skipSpaces();
    cur.expect(',', error_codes::ProtocolError, "Expected ',' after F2");

    // F3: bare BasicName (method name, no spaces, NOT quoted).
    cur.skipSpaces();
    std::string f3 = parseDottedName(cur);
    cur.skipSpaces();
    cur.expect(',', error_codes::ProtocolError, "Expected ',' after F3");

    // Text: quoted string.
    cur.skipSpaces();
    std::string text = parseQuotedString(cur);
    cur.skipSpaces();
    cur.expect(')', error_codes::ProtocolError, "Expected ')' to close Error");

    ErrorInfo info;
    info.severity = static_cast<Severity>(sev - '0');
    std::uint16_t code = 0;
    auto [_, ec] = std::from_chars(f2.data(), f2.data() + f2.size(), code);
    if (ec != std::errc{}) {
        throw ParseError(error_codes::ProtocolError, "Bad F2 number");
    }
    info.code   = code;
    info.method = std::move(f3);
    info.text   = std::move(text);
    return info;
}

// Split a line into (tag, marker, payload). The first 5 chars are the tag,
// column 6 (index 5) must be a space, and column 7 (index 6) is the marker.
struct LineHead {
    Tag           tag;
    char          marker;       // '&' '%' '#' '!' or first method char
    std::string_view payload;   // text after marker (leading space stripped)
};

LineHead splitHead(std::string_view line, bool isResponse) {
    if (line.size() < kTagWidth + 1) {
        throw ParseError(error_codes::IllegalTag,
                         "Line too short for tag + space");
    }
    auto t = Tag::parse(line.substr(0, kTagWidth));
    if (!t) {
        throw ParseError(error_codes::IllegalTag, "Illegal tag");
    }
    if (line[kTagWidth] != ' ') {
        // Spec 6.2.2.x: column 6 must be a space. Error code 0002.
        throw ParseError(error_codes::NoSpaceAtPos6, "No space at pos. 6");
    }
    LineHead h;
    h.tag = *t;
    if (line.size() == kTagWidth + 1) {
        // "00001 " - tag with trailing space. Allowed only for empty
        // commands? Treat as protocol error.
        throw ParseError(error_codes::ProtocolError, "Empty line body");
    }
    h.marker = line[kTagWidth + 1];

    // For responses, column 8 must be space if line longer than 7
    // (spec 6.2.2.2). For commands, column 7 is the start of the Method.
    if (isResponse) {
        if (line.size() > kTagWidth + 2) {
            if (line[kTagWidth + 2] != ' ') {
                throw ParseError(error_codes::ProtocolError,
                                 "Missing space after response marker");
            }
            h.payload = line.substr(kTagWidth + 3);
        } else {
            h.payload = {};
        }
    } else {
        // Command: marker is the first char of the Method name.
        h.payload = line.substr(kTagWidth + 1);
    }
    return h;
}

} // namespace

void Parser::requireLegalChars(std::string_view line) {
    for (char c : line) {
        if (c == kCR || c == kLF) {
            throw ParseError(error_codes::IllegalCharacter,
                             "Stray CR/LF inside line");
        }
        const auto u = static_cast<unsigned char>(c);
        if (u < kAsciiMin || u > kAsciiMax) {
            throw ParseError(error_codes::IllegalCharacter,
                             "Non-printable character");
        }
    }
}

Command Parser::parseCommandLine(std::string_view line) {
    requireLegalChars(line);
    auto head = splitHead(line, /*isResponse=*/false);
    // The Method begins at index 6 (the marker is actually the Method's
    // first character for command lines). We pass the whole tail to
    // parseMethodInner.
    Cursor cur(head.payload);
    Command cmd;
    cmd.tag    = head.tag;
    cmd.method = parseMethodInner(cur);
    cur.skipSpaces();
    if (!cur.eof()) {
        throw ParseError(error_codes::ProtocolError,
                         "Trailing characters after Method");
    }
    return cmd;
}

Response Parser::parseResponseLine(std::string_view line) {
    requireLegalChars(line);
    auto head = splitHead(line, /*isResponse=*/true);
    switch (head.marker) {
    case '&': return AckResponse{ head.tag };
    case '%': return DoneResponse{ head.tag };
    case '!': {
        Cursor cur(head.payload);
        ErrorResponse er;
        er.tag  = head.tag;
        er.info = parseErrorPayload(cur);
        return er;
    }
    case '#': {
        // Try to parse as PropertyList first - that's the most common shape
        // in v1.7 examples (e.g. "X(99.93), Y(17.148)"). Fall back to a
        // raw-NumberArg list if parsing fails. (PropData and pure Method
        // payloads are rarer; users can extend here.)
        Cursor cur(head.payload);
        DataResponse dr;
        dr.tag = head.tag;
        try {
            dr.properties = parsePropertyList(cur);
            cur.skipSpaces();
            if (!cur.eof()) {
                throw ParseError(error_codes::ProtocolError,
                                 "Trailing chars in DataResponse");
            }
        } catch (const ParseError&) {
            // Retry as NumData.
            Cursor cur2(head.payload);
            cur2.skipSpaces();
            if (!cur2.eof()) {
                dr.numbers.push_back(NumberArg{ parseNumber(cur2) });
                while (true) {
                    cur2.skipSpaces();
                    if (cur2.peek() != ',') break;
                    cur2.get();
                    cur2.skipSpaces();
                    dr.numbers.push_back(NumberArg{ parseNumber(cur2) });
                }
                cur2.skipSpaces();
                if (!cur2.eof()) {
                    throw ParseError(error_codes::ProtocolError,
                                     "Unparseable DataResponse payload");
                }
            }
        }
        return dr;
    }
    default:
        throw ParseError(error_codes::ProtocolError,
                         std::string("Unknown response marker: '") +
                         head.marker + "'");
    }
}

Method Parser::parseMethod(std::string_view text) {
    Cursor cur(text);
    cur.skipSpaces();
    auto m = parseMethodInner(cur);
    cur.skipSpaces();
    if (!cur.eof()) {
        throw ParseError(error_codes::ProtocolError,
                         "Trailing characters after Method");
    }
    return m;
}

Property Parser::parseProperty(std::string_view text) {
    Cursor cur(text);
    cur.skipSpaces();
    std::string name = parseDottedName(cur);
    auto p = parsePropertyInner(cur, std::move(name));
    cur.skipSpaces();
    if (!cur.eof()) {
        throw ParseError(error_codes::ProtocolError,
                         "Trailing characters after Property");
    }
    return p;
}

} // namespace iplusplusdme
