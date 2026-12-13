#include "Json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace json {

const Value* Value::find(const std::string& key) const {
    if (type != Type::Object) return nullptr;
    for (const auto& entry : objectValue) {
        if (entry.first == key) return &entry.second;
    }
    return nullptr;
}

bool Value::asNumber(double& out) const {
    if (type != Type::Number) return false;
    out = numberValue;
    return true;
}

bool Value::asString(std::string& out) const {
    if (type != Type::String) return false;
    out = stringValue;
    return true;
}

namespace {

class Parser {
  public:
    Parser(const std::string& text) : text_(text) {}

    bool parseDocument(Value& out, std::string& error) {
        skipSpace();
        if (!parseValue(out)) {
            error = error_ + " at character " + std::to_string(pos_ + 1);
            return false;
        }
        skipSpace();
        if (pos_ != text_.size()) {
            error = "Unexpected text after the JSON value at character " +
                    std::to_string(pos_ + 1);
            return false;
        }
        return true;
    }

  private:
    void skipSpace() {
        while (pos_ < text_.size()) {
            const char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool fail(const std::string& message) {
        if (error_.empty()) error_ = message;
        return false;
    }

    bool parseValue(Value& out) {
        skipSpace();
        if (pos_ >= text_.size()) return fail("Unexpected end of input");
        const char c = text_[pos_];
        switch (c) {
            case '{': return parseObject(out);
            case '[': return parseArray(out);
            case '"': {
                out.type = Value::Type::String;
                return parseString(out.stringValue);
            }
            case 't': return parseLiteral("true", out, true);
            case 'f': return parseLiteral("false", out, false);
            case 'n': return parseNull(out);
            default:
                if (c == '-' || (c >= '0' && c <= '9')) return parseNumber(out);
                return fail(std::string("Unexpected character '") + c + "'");
        }
    }

    bool parseLiteral(const char* literal, Value& out, bool value) {
        const std::string word(literal);
        if (text_.compare(pos_, word.size(), word) != 0) return fail("Invalid literal");
        pos_ += word.size();
        out.type = Value::Type::Bool;
        out.boolValue = value;
        return true;
    }

    bool parseNull(Value& out) {
        if (text_.compare(pos_, 4, "null") != 0) return fail("Invalid literal");
        pos_ += 4;
        out.type = Value::Type::Null;
        return true;
    }

    bool parseNumber(Value& out) {
        const std::size_t start = pos_;
        if (text_[pos_] == '-') ++pos_;
        while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        if (pos_ < text_.size() && text_[pos_] == '.') {
            ++pos_;
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        }
        if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < text_.size() && (text_[pos_] == '+' || text_[pos_] == '-')) ++pos_;
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        }
        const std::string token = text_.substr(start, pos_ - start);
        if (token.empty() || token == "-") return fail("Invalid number");
        char* end = nullptr;
        const double parsed = std::strtod(token.c_str(), &end);
        if (end == nullptr || *end != '\0') return fail("Invalid number");
        out.type = Value::Type::Number;
        out.numberValue = parsed;
        return true;
    }

    bool parseString(std::string& out) {
        if (text_[pos_] != '"') return fail("Expected a string");
        ++pos_;
        out.clear();
        while (pos_ < text_.size()) {
            const char c = text_[pos_++];
            if (c == '"') return true;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= text_.size()) return fail("Unfinished escape sequence");
            const char esc = text_[pos_++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    if (pos_ + 4 > text_.size()) return fail("Unfinished \\u escape");
                    const std::string hex = text_.substr(pos_, 4);
                    pos_ += 4;
                    const unsigned code =
                        static_cast<unsigned>(std::strtoul(hex.c_str(), nullptr, 16));
                    // Only ASCII is needed by the simulator; encode it as UTF-8.
                    if (code < 0x80) {
                        out.push_back(static_cast<char>(code));
                    } else if (code < 0x800) {
                        out.push_back(static_cast<char>(0xC0 | (code >> 6)));
                        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                    } else {
                        out.push_back(static_cast<char>(0xE0 | (code >> 12)));
                        out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                    }
                    break;
                }
                default: return fail("Unknown escape sequence");
            }
        }
        return fail("Unfinished string");
    }

    bool parseArray(Value& out) {
        out.type = Value::Type::Array;
        ++pos_; // '['
        skipSpace();
        if (pos_ < text_.size() && text_[pos_] == ']') {
            ++pos_;
            return true;
        }
        while (true) {
            Value item;
            if (!parseValue(item)) return false;
            out.arrayValue.push_back(std::move(item));
            skipSpace();
            if (pos_ >= text_.size()) return fail("Unfinished array");
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == ']') {
                ++pos_;
                return true;
            }
            return fail("Expected ',' or ']' in array");
        }
    }

    bool parseObject(Value& out) {
        out.type = Value::Type::Object;
        ++pos_; // '{'
        skipSpace();
        if (pos_ < text_.size() && text_[pos_] == '}') {
            ++pos_;
            return true;
        }
        while (true) {
            skipSpace();
            std::string name;
            if (!parseString(name)) return false;
            skipSpace();
            if (pos_ >= text_.size() || text_[pos_] != ':') return fail("Expected ':'");
            ++pos_;
            Value item;
            if (!parseValue(item)) return false;
            out.objectValue.emplace_back(std::move(name), std::move(item));
            skipSpace();
            if (pos_ >= text_.size()) return fail("Unfinished object");
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == '}') {
                ++pos_;
                return true;
            }
            return fail("Expected ',' or '}' in object");
        }
    }

    const std::string& text_;
    std::size_t pos_ = 0;
    std::string error_;
};

} // namespace

bool parse(const std::string& text, Value& out, std::string& error) {
    Parser parser(text);
    return parser.parseDocument(out, error);
}

std::string escape(const std::string& text) {
    std::string result;
    result.reserve(text.size() + 2);
    for (const char c : text) {
        switch (c) {
            case '"': result += "\\\""; break;
            case '\\': result += "\\\\"; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            case '\t': result += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buffer[8];
                    std::snprintf(buffer, sizeof(buffer), "\\u%04x", c);
                    result += buffer;
                } else {
                    result.push_back(c);
                }
        }
    }
    return result;
}

std::string number(double value) {
    if (!std::isfinite(value)) return "0";
    // Keep 4 decimals, then drop trailing zeros.
    double rounded = value;
    const bool nearlyWhole = std::fabs(value - std::round(value)) < 1e-9;
    if (nearlyWhole) {
        rounded = std::round(value);
    } else {
        rounded = std::round(value * 10000.0) / 10000.0;
    }
    char buffer[64];
    if (std::fabs(rounded - std::round(rounded)) < 1e-9) {
        std::snprintf(buffer, sizeof(buffer), "%.0f", rounded);
    } else {
        std::snprintf(buffer, sizeof(buffer), "%.4f", rounded);
        // Strip trailing zeros and a trailing dot.
        std::string text(buffer);
        while (!text.empty() && text.back() == '0') text.pop_back();
        if (!text.empty() && text.back() == '.') text.pop_back();
        return text;
    }
    return buffer;
}

void Writer::separate() {
    if (pendingKey_) {
        pendingKey_ = false;
        return;
    }
    if (!firstInScope_) buffer_ += ",";
    firstInScope_ = false;
}

void Writer::beginObject() {
    separate();
    buffer_ += "{";
    firstStack_.push_back(firstInScope_);
    firstInScope_ = true;
}

void Writer::endObject() {
    buffer_ += "}";
    if (!firstStack_.empty()) {
        firstInScope_ = firstStack_.back();
        firstStack_.pop_back();
    }
    firstInScope_ = false;
}

void Writer::beginArray() {
    separate();
    buffer_ += "[";
    firstStack_.push_back(firstInScope_);
    firstInScope_ = true;
}

void Writer::endArray() {
    buffer_ += "]";
    if (!firstStack_.empty()) {
        firstInScope_ = firstStack_.back();
        firstStack_.pop_back();
    }
    firstInScope_ = false;
}

void Writer::key(const std::string& name) {
    separate();
    buffer_ += "\"" + escape(name) + "\":";
    pendingKey_ = true;
}

void Writer::value(double v) {
    separate();
    buffer_ += number(v);
}

void Writer::value(int v) {
    separate();
    buffer_ += std::to_string(v);
}

void Writer::value(const std::string& v) {
    separate();
    buffer_ += "\"" + escape(v) + "\"";
}

void Writer::value(bool v) {
    separate();
    buffer_ += v ? "true" : "false";
}

} // namespace json
