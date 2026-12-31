#pragma once

// Small self-contained JSON value/parser/writer used by the MCP server.
// No external dependency so it also compiles in the standalone test target.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace EasyHammerJson {

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };
    using Array = std::vector<Value>;
    using Object = std::map<std::string, Value>;

    Value() : type_(Type::Null) {}
    Value(std::nullptr_t) : type_(Type::Null) {}
    Value(bool b) : type_(Type::Bool), bool_(b) {}
    Value(int n) : type_(Type::Number), number_(n) {}
    Value(unsigned int n) : type_(Type::Number), number_(n) {}
    Value(long long n) : type_(Type::Number), number_(static_cast<double>(n)) {}
    Value(unsigned long long n) : type_(Type::Number), number_(static_cast<double>(n)) {}
    Value(float n) : type_(Type::Number), number_(n) {}
    Value(double n) : type_(Type::Number), number_(n) {}
    Value(const char* s) : type_(Type::String), string_(s ? s : "") {}
    Value(std::string s) : type_(Type::String), string_(std::move(s)) {}
    Value(Array a) : type_(Type::Array), array_(std::move(a)) {}
    Value(Object o) : type_(Type::Object), object_(std::move(o)) {}

    static Value ArrayValue() { return Value(Array{}); }
    static Value ObjectValue() { return Value(Object{}); }

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    bool asBool(bool fallback = false) const {
        if (type_ == Type::Bool) return bool_;
        if (type_ == Type::Number) return number_ != 0.0;
        if (type_ == Type::String) return string_ == "true" || string_ == "1";
        return fallback;
    }
    double asDouble(double fallback = 0.0) const {
        if (type_ == Type::Number) return number_;
        if (type_ == Type::Bool) return bool_ ? 1.0 : 0.0;
        if (type_ == Type::String) {
            char* end = nullptr;
            const double v = std::strtod(string_.c_str(), &end);
            return end != string_.c_str() ? v : fallback;
        }
        return fallback;
    }
    long long asInt(long long fallback = 0) const {
        if (type_ == Type::Number || type_ == Type::Bool || type_ == Type::String)
            return static_cast<long long>(std::llround(asDouble(static_cast<double>(fallback))));
        return fallback;
    }
    std::string asString(const std::string& fallback = {}) const {
        if (type_ == Type::String) return string_;
        if (type_ == Type::Number) return dumpNumber(number_);
        if (type_ == Type::Bool) return bool_ ? "true" : "false";
        return fallback;
    }

    // Object access (inserts null on missing for non-const).
    Value& operator[](const std::string& key) {
        if (type_ != Type::Object) { type_ = Type::Object; object_.clear(); }
        return object_[key];
    }
    const Value& operator[](const std::string& key) const;
    Value* find(const std::string& key) {
        if (type_ != Type::Object) return nullptr;
        auto it = object_.find(key);
        return it == object_.end() ? nullptr : &it->second;
    }
    const Value* find(const std::string& key) const {
        if (type_ != Type::Object) return nullptr;
        auto it = object_.find(key);
        return it == object_.end() ? nullptr : &it->second;
    }
    bool contains(const std::string& key) const { return find(key) != nullptr; }
    Object& object() { if (type_ != Type::Object) { type_ = Type::Object; object_.clear(); } return object_; }
    const Object& object() const { return object_; }

    // Array access.
    Value& operator[](size_t index) { if (type_ != Type::Array) { type_ = Type::Array; array_.clear(); } return array_[index]; }
    const Value& operator[](size_t index) const { return array_.at(index); }
    Array& array() { if (type_ != Type::Array) { type_ = Type::Array; array_.clear(); } return array_; }
    const Array& array() const { return array_; }
    void push_back(Value v) { array().push_back(std::move(v)); }
    size_t size() const {
        if (type_ == Type::Array) return array_.size();
        if (type_ == Type::Object) return object_.size();
        return 0;
    }
    bool empty() const { return size() == 0; }

    std::string dump(bool pretty = false, int indent = 0) const {
        return dumpImpl(pretty, indent);
    }

    static Value parse(const std::string& text, std::string* error = nullptr) {
        Parser parser(text);
        try {
            Value value = parser.parseValue();
            parser.skipWhitespace();
            if (!parser.atEnd()) throw std::runtime_error("Unexpected trailing characters in JSON");
            return value;
        } catch (const std::exception& e) {
            if (error) *error = e.what();
            return Value();
        }
    }

    static std::string Number(double n) { return dumpNumber(n); }

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    Array array_;
    Object object_;

    static std::string dumpNumber(double value) {
        if (!std::isfinite(value)) return "null";
        if (std::floor(value) == value && std::abs(value) < 1e15)
            return std::to_string(static_cast<long long>(value));
        char buffer[64];
        std::snprintf(buffer, sizeof(buffer), "%.10g", value);
        return buffer;
    }

    static std::string escapeString(const std::string& s) {
        std::string out = "\"";
        for (unsigned char c : s) {
            switch (c) {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\b': out += "\\b"; break;
                case '\f': out += "\\f"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (c < 0x20) {
                        char buf[8];
                        std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                        out += buf;
                    } else {
                        out += static_cast<char>(c);
                    }
            }
        }
        out += "\"";
        return out;
    }

    std::string dumpImpl(bool pretty, int indent) const {
        const std::string pad = pretty ? std::string((size_t)indent * 2, ' ') : std::string();
        const std::string padChild = pretty ? std::string((size_t)(indent + 1) * 2, ' ') : std::string();
        switch (type_) {
            case Type::Null: return "null";
            case Type::Bool: return bool_ ? "true" : "false";
            case Type::Number: return dumpNumber(number_);
            case Type::String: return escapeString(string_);
            case Type::Array: {
                if (array_.empty()) return "[]";
                std::string out = pretty ? "[\n" : "[";
                for (size_t i = 0; i < array_.size(); ++i) {
                    if (i) out += pretty ? ",\n" : ",";
                    if (pretty) out += padChild;
                    out += array_[i].dumpImpl(pretty, indent + 1);
                }
                if (pretty) out += "\n" + pad;
                out += "]";
                return out;
            }
            case Type::Object: {
                if (object_.empty()) return "{}";
                std::string out = pretty ? "{\n" : "{";
                size_t i = 0;
                for (const auto& [key, value] : object_) {
                    if (i++) out += pretty ? ",\n" : ",";
                    if (pretty) out += padChild;
                    out += escapeString(key);
                    out += pretty ? ": " : ":";
                    out += value.dumpImpl(pretty, indent + 1);
                }
                if (pretty) out += "\n" + pad;
                out += "}";
                return out;
            }
        }
        return "null";
    }

    struct Parser {
        explicit Parser(const std::string& text) : text(text) {}
        const std::string& text;
        size_t pos = 0;

        bool atEnd() const { return pos >= text.size(); }
        void skipWhitespace() {
            while (pos < text.size() && (text[pos] == ' ' || text[pos] == '\t' || text[pos] == '\n' || text[pos] == '\r')) ++pos;
        }
        [[noreturn]] void fail(const std::string& message) const {
            throw std::runtime_error(message + " at byte " + std::to_string(pos));
        }
        char peek() {
            skipWhitespace();
            if (atEnd()) fail("Unexpected end of JSON");
            return text[pos];
        }
        char get() {
            if (atEnd()) fail("Unexpected end of JSON");
            return text[pos++];
        }
        void expect(char c) {
            if (peek() != c) fail(std::string("Expected '") + c + "'");
            ++pos;
        }

        Value parseValue() {
            char c = peek();
            if (c == '{') return parseObject();
            if (c == '[') return parseArray();
            if (c == '"') return Value(parseString());
            if (c == 't') { expectLiteral("true"); return Value(true); }
            if (c == 'f') { expectLiteral("false"); return Value(false); }
            if (c == 'n') { expectLiteral("null"); return Value(); }
            if (c == '-' || (c >= '0' && c <= '9')) return parseNumber();
            fail("Unexpected character in JSON");
        }
        void expectLiteral(const char* literal) {
            for (const char* p = literal; *p; ++p) {
                if (atEnd() || text[pos] != *p) fail("Invalid JSON literal");
                ++pos;
            }
        }
        Value parseObject() {
            expect('{');
            Value::Object object;
            if (peek() == '}') { ++pos; return Value(std::move(object)); }
            for (;;) {
                if (peek() != '"') fail("Expected object key string");
                std::string key = parseString();
                expect(':');
                object[key] = parseValue();
                char c = peek();
                if (c == ',') { ++pos; continue; }
                if (c == '}') { ++pos; break; }
                fail("Expected ',' or '}' in object");
            }
            return Value(std::move(object));
        }
        Value parseArray() {
            expect('[');
            Value::Array array;
            if (peek() == ']') { ++pos; return Value(std::move(array)); }
            for (;;) {
                array.push_back(parseValue());
                char c = peek();
                if (c == ',') { ++pos; continue; }
                if (c == ']') { ++pos; break; }
                fail("Expected ',' or ']' in array");
            }
            return Value(std::move(array));
        }
        static void appendUtf8(std::string& out, uint32_t cp) {
            if (cp <= 0x7F) out += static_cast<char>(cp);
            else if (cp <= 0x7FF) {
                out += static_cast<char>(0xC0 | (cp >> 6));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            } else if (cp <= 0xFFFF) {
                out += static_cast<char>(0xE0 | (cp >> 12));
                out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            } else {
                out += static_cast<char>(0xF0 | (cp >> 18));
                out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
                out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (cp & 0x3F));
            }
        }
        uint32_t parseHex4() {
            if (pos + 4 > text.size()) fail("Truncated unicode escape");
            uint32_t value = 0;
            for (int i = 0; i < 4; ++i) {
                char c = text[pos++];
                value <<= 4;
                if (c >= '0' && c <= '9') value |= static_cast<uint32_t>(c - '0');
                else if (c >= 'a' && c <= 'f') value |= static_cast<uint32_t>(c - 'a' + 10);
                else if (c >= 'A' && c <= 'F') value |= static_cast<uint32_t>(c - 'A' + 10);
                else fail("Invalid unicode escape");
            }
            return value;
        }
        std::string parseString() {
            expect('"');
            std::string out;
            for (;;) {
                if (atEnd()) fail("Unterminated string");
                char c = text[pos++];
                if (c == '"') break;
                if (c == '\\') {
                    if (atEnd()) fail("Unterminated escape");
                    char esc = text[pos++];
                    switch (esc) {
                        case '"': out += '"'; break;
                        case '\\': out += '\\'; break;
                        case '/': out += '/'; break;
                        case 'b': out += '\b'; break;
                        case 'f': out += '\f'; break;
                        case 'n': out += '\n'; break;
                        case 'r': out += '\r'; break;
                        case 't': out += '\t'; break;
                        case 'u': {
                            uint32_t cp = parseHex4();
                            if (cp >= 0xD800 && cp <= 0xDBFF) {
                                if (pos + 2 <= text.size() && text[pos] == '\\' && text[pos + 1] == 'u') {
                                    pos += 2;
                                    uint32_t low = parseHex4();
                                    if (low >= 0xDC00 && low <= 0xDFFF)
                                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                                }
                            }
                            appendUtf8(out, cp);
                            break;
                        }
                        default: fail("Invalid escape sequence");
                    }
                } else {
                    out += c;
                }
            }
            return out;
        }
        Value parseNumber() {
            const size_t start = pos;
            if (text[pos] == '-') ++pos;
            if (atEnd()) fail("Invalid number");
            if (text[pos] == '0') ++pos;
            else if (text[pos] >= '1' && text[pos] <= '9') {
                while (!atEnd() && text[pos] >= '0' && text[pos] <= '9') ++pos;
            } else fail("Invalid number");
            if (!atEnd() && text[pos] == '.') {
                ++pos;
                while (!atEnd() && text[pos] >= '0' && text[pos] <= '9') ++pos;
            }
            if (!atEnd() && (text[pos] == 'e' || text[pos] == 'E')) {
                ++pos;
                if (!atEnd() && (text[pos] == '+' || text[pos] == '-')) ++pos;
                while (!atEnd() && text[pos] >= '0' && text[pos] <= '9') ++pos;
            }
            const std::string token = text.substr(start, pos - start);
            char* end = nullptr;
            const double value = std::strtod(token.c_str(), &end);
            if (!end || *end != '\0') fail("Invalid number");
            return Value(value);
        }
    };
};

inline const Value& Value::operator[](const std::string& key) const {
    static const Value nullValue;
    auto it = object_.find(key);
    return it == object_.end() ? nullValue : it->second;
}

}  // namespace EasyHammerJson
