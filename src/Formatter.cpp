// SPDX-License-Identifier: MIT
#include "iplusplusdme/Formatter.hpp"

#include <stdexcept>
#include <variant>

namespace iplusplusdme {

namespace {

void requireLegalStringChars(std::string_view s) {
    for (char c : s) {
        if (c == '"') {
            throw std::invalid_argument("String cannot contain double quotes");
        }
        const auto u = static_cast<unsigned char>(c);
        if (u < kAsciiMin || u > kAsciiMax) {
            throw std::invalid_argument("String contains illegal character");
        }
    }
}

} // namespace

std::string Formatter::formatTag(const Tag& t) { return t.toString(); }

std::string Formatter::formatNumber(const NumberArg& n) {
    if (n.text.empty()) {
        throw std::invalid_argument("Empty Number");
    }
    return n.text;
}

std::string Formatter::formatString(const StringArg& s) {
    requireLegalStringChars(s.value);
    std::string out;
    out.reserve(s.value.size() + 2);
    out.push_back('"');
    out += s.value;
    out.push_back('"');
    return out;
}

std::string Formatter::formatProperty(const Property& p) {
    std::string out = p.name;
    out.push_back('(');
    for (std::size_t i = 0; i < p.args.size(); ++i) {
        if (i) out.push_back(',');
        out += formatNumber(p.args[i]);
    }
    out.push_back(')');
    return out;
}

std::string Formatter::formatArgument(const Argument& a) {
    return std::visit([](const auto& v) -> std::string {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, StringArg>)            return formatString(v);
        else if constexpr (std::is_same_v<T, NumberArg>)       return formatNumber(v);
        else if constexpr (std::is_same_v<T, NameArg>)         return v.name;
        else if constexpr (std::is_same_v<T, ETagArg>)         return formatTag(v.tag);
        else if constexpr (std::is_same_v<T, std::shared_ptr<Property>>)
            return formatProperty(*v);
        else if constexpr (std::is_same_v<T, std::shared_ptr<Method>>)
            return formatMethod(*v);
        else
            return {};
    }, a);
}

std::string Formatter::formatMethod(const Method& m) {
    std::string out = m.name;
    out.push_back('(');
    for (std::size_t i = 0; i < m.args.size(); ++i) {
        if (i) out.push_back(',');
        out += formatArgument(m.args[i]);
    }
    out.push_back(')');
    return out;
}

std::string Formatter::formatCommand(const Command& c) {
    std::string out = formatTag(c.tag);
    out.push_back(' ');
    out += formatMethod(c.method);
    if (out.size() > kMaxLineLength) {
        throw std::invalid_argument("Command line exceeds 65536 chars");
    }
    return out;
}

std::string Formatter::formatAck(const Tag& t) {
    std::string out = formatTag(t);
    out += " &";
    return out;
}

std::string Formatter::formatDone(const Tag& t) {
    std::string out = formatTag(t);
    out += " %";
    return out;
}

std::string Formatter::formatData(const Tag& t,
                                  const std::vector<Property>& props) {
    std::string out = formatTag(t);
    out += " # ";
    for (std::size_t i = 0; i < props.size(); ++i) {
        if (i) out += ",";
        out += formatProperty(props[i]);
    }
    return out;
}

std::string Formatter::formatError(const Tag& t, const ErrorInfo& e) {
    std::string out = formatTag(t);
    out += " ! Error(";
    out += std::to_string(static_cast<int>(e.severity));
    out += ',';
    // F2 must be 4 digits.
    char buf[8]{};
    std::snprintf(buf, sizeof(buf), "%04u", static_cast<unsigned>(e.code));
    out += buf;
    out += ',';
    out += e.method;     // bare BasicName, no quoting
    out += ',';
    StringArg textArg{ e.text };
    out += formatString(textArg);
    out += ')';
    return out;
}

std::string Formatter::formatResponse(const Response& r) {
    return std::visit([](const auto& v) -> std::string {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, AckResponse>)
            return formatAck(v.tag);
        else if constexpr (std::is_same_v<T, DoneResponse>)
            return formatDone(v.tag);
        else if constexpr (std::is_same_v<T, ErrorResponse>)
            return formatError(v.tag, v.info);
        else if constexpr (std::is_same_v<T, DataResponse>) {
            // Prefer property list, then numbers, then method.
            if (!v.properties.empty()) return formatData(v.tag, v.properties);
            if (!v.numbers.empty()) {
                std::string out = formatTag(v.tag);
                out += " # ";
                for (std::size_t i = 0; i < v.numbers.size(); ++i) {
                    if (i) out += ",";
                    out += formatNumber(v.numbers[i]);
                }
                return out;
            }
            if (v.method) {
                std::string out = formatTag(v.tag);
                out += " # ";
                out += formatMethod(*v.method);
                return out;
            }
            std::string out = formatTag(v.tag);
            out += " #";
            return out;
        }
        else
            return {};
    }, r);
}

} // namespace iplusplusdme
