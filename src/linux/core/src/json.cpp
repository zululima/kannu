#include "json.h"

#include <cstdint>
#include <cstdlib>

namespace kannu::json {

namespace {

class Reader {
public:
    explicit Reader(const std::string& text) : text_(text) {}

    std::optional<Value> document() {
        auto value = read(0);
        skipSpace();
        if (!value || at_ != text_.size()) return std::nullopt;
        return value;
    }

private:
    static constexpr int maxDepth = 32;

    void skipSpace() {
        while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\t' ||
                                      text_[at_] == '\n' || text_[at_] == '\r'))
            ++at_;
    }

    bool take(const char* word) {
        std::size_t length = 0;
        while (word[length]) ++length;
        if (text_.compare(at_, length, word) != 0) return false;
        at_ += length;
        return true;
    }

    std::optional<Value> read(int depth) {
        if (depth > maxDepth) return std::nullopt;
        skipSpace();
        if (at_ >= text_.size()) return std::nullopt;
        const char next = text_[at_];
        if (next == '{') return readObject(depth);
        if (next == '[') return readArray(depth);
        if (next == '"') {
            auto text = readString();
            if (!text) return std::nullopt;
            return Value{std::move(*text)};
        }
        if (take("true")) return Value{true};
        if (take("false")) return Value{false};
        if (take("null")) return Value{nullptr};
        return readNumber();
    }

    std::optional<Value> readObject(int depth) {
        ++at_;
        Object object;
        skipSpace();
        if (at_ < text_.size() && text_[at_] == '}') {
            ++at_;
            return Value{std::move(object)};
        }
        while (true) {
            skipSpace();
            if (at_ >= text_.size() || text_[at_] != '"') return std::nullopt;
            auto key = readString();
            if (!key) return std::nullopt;
            skipSpace();
            if (at_ >= text_.size() || text_[at_] != ':') return std::nullopt;
            ++at_;
            auto value = read(depth + 1);
            if (!value) return std::nullopt;
            object.emplace_back(std::move(*key), std::move(*value));
            skipSpace();
            if (at_ >= text_.size()) return std::nullopt;
            if (text_[at_] == '}') {
                ++at_;
                return Value{std::move(object)};
            }
            if (text_[at_] != ',') return std::nullopt;
            ++at_;
        }
    }

    std::optional<Value> readArray(int depth) {
        ++at_;
        Array array;
        skipSpace();
        if (at_ < text_.size() && text_[at_] == ']') {
            ++at_;
            return Value{std::move(array)};
        }
        while (true) {
            auto value = read(depth + 1);
            if (!value) return std::nullopt;
            array.push_back(std::move(*value));
            skipSpace();
            if (at_ >= text_.size()) return std::nullopt;
            if (text_[at_] == ']') {
                ++at_;
                return Value{std::move(array)};
            }
            if (text_[at_] != ',') return std::nullopt;
            ++at_;
        }
    }

    std::optional<unsigned> readHex4() {
        if (at_ + 4 > text_.size()) return std::nullopt;
        unsigned value = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = text_[at_++];
            value <<= 4;
            if (c >= '0' && c <= '9') value |= unsigned(c - '0');
            else if (c >= 'a' && c <= 'f') value |= unsigned(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') value |= unsigned(c - 'A' + 10);
            else return std::nullopt;
        }
        return value;
    }

    static void appendUtf8(std::string& out, std::uint32_t code) {
        if (code < 0x80) {
            out += char(code);
        } else if (code < 0x800) {
            out += char(0xc0 | (code >> 6));
            out += char(0x80 | (code & 0x3f));
        } else if (code < 0x10000) {
            out += char(0xe0 | (code >> 12));
            out += char(0x80 | ((code >> 6) & 0x3f));
            out += char(0x80 | (code & 0x3f));
        } else {
            out += char(0xf0 | (code >> 18));
            out += char(0x80 | ((code >> 12) & 0x3f));
            out += char(0x80 | ((code >> 6) & 0x3f));
            out += char(0x80 | (code & 0x3f));
        }
    }

    std::optional<std::string> readString() {
        ++at_;
        std::string out;
        while (at_ < text_.size()) {
            const unsigned char c = static_cast<unsigned char>(text_[at_++]);
            if (c == '"') return out;
            if (c < 0x20) return std::nullopt;
            if (c != '\\') {
                out += char(c);
                continue;
            }
            if (at_ >= text_.size()) return std::nullopt;
            switch (text_[at_++]) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                auto first = readHex4();
                if (!first) return std::nullopt;
                std::uint32_t code = *first;
                if (code >= 0xd800 && code <= 0xdbff) {
                    if (!take("\\u")) return std::nullopt;
                    auto second = readHex4();
                    if (!second || *second < 0xdc00 || *second > 0xdfff) return std::nullopt;
                    code = 0x10000 + ((code - 0xd800) << 10) + (*second - 0xdc00);
                } else if (code >= 0xdc00 && code <= 0xdfff) {
                    return std::nullopt;
                }
                appendUtf8(out, code);
                break;
            }
            default:
                return std::nullopt;
            }
        }
        return std::nullopt;
    }

    std::optional<Value> readNumber() {
        const std::size_t start = at_;
        if (at_ < text_.size() && text_[at_] == '-') ++at_;
        auto digits = [&] {
            const std::size_t from = at_;
            while (at_ < text_.size() && text_[at_] >= '0' && text_[at_] <= '9') ++at_;
            return at_ - from;
        };
        const std::size_t whole = digits();
        if (whole == 0 || (whole > 1 && text_[at_ - whole] == '0')) return std::nullopt;
        if (at_ < text_.size() && text_[at_] == '.') {
            ++at_;
            if (digits() == 0) return std::nullopt;
        }
        if (at_ < text_.size() && (text_[at_] == 'e' || text_[at_] == 'E')) {
            ++at_;
            if (at_ < text_.size() && (text_[at_] == '+' || text_[at_] == '-')) ++at_;
            if (digits() == 0) return std::nullopt;
        }
        const std::string number = text_.substr(start, at_ - start);
        return Value{std::strtod(number.c_str(), nullptr)};
    }

    const std::string& text_;
    std::size_t at_ = 0;
};

}  // namespace

const Value* Value::member(const std::string& key) const {
    const Object* members = object();
    if (!members) return nullptr;
    const Value* found = nullptr;
    for (const auto& [name, value] : *members)
        if (name == key) found = &value;
    return found;
}

std::optional<Value> parse(const std::string& text) {
    return Reader(text).document();
}

std::string quoted(const std::string& text) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string out = "\"";
    for (const char c : text) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) {
                out += "\\u00";
                out += hex[(c >> 4) & 0xf];
                out += hex[c & 0xf];
            } else {
                out += c;
            }
        }
    }
    out += '"';
    return out;
}

}  // namespace kannu::json
