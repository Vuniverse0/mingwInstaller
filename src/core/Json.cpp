#include "Json.hpp"
#include "Error.hpp"

#include <cstdlib>
#include <cstring>

namespace {
struct Parser {
    std::string_view s;
    std::size_t i = 0;

    [[noreturn]] void fail(const char* what) const
    {
        throw Error(ErrorCode::BadResponse, std::string("JSON: ") + what + " at byte " + std::to_string(i));
    }
    void space() { while (i < s.size() && std::strchr(" \t\r\n", s[i]) && s[i]) ++i; }
    char peek() const { return i < s.size() ? s[i] : '\0'; }
    void expect(char c) { if (peek() != c) fail("unexpected character"); ++i; }

    unsigned hex4()
    {
        unsigned v = 0;
        for (int n = 0; n < 4; ++n, ++i) {
            const char c = peek();
            v <<= 4;
            if (c >= '0' && c <= '9') v |= unsigned(c - '0');
            else if (c >= 'a' && c <= 'f') v |= unsigned(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= unsigned(c - 'A' + 10);
            else fail("bad \\u escape");
        }
        return v;
    }
    static void utf8(std::string& out, unsigned c)
    {
        if (c < 0x80) out += char(c);
        else if (c < 0x800) { out += char(0xC0 | c >> 6); out += char(0x80 | (c & 63)); }
        else if (c < 0x10000) { out += char(0xE0 | c >> 12); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
        else { out += char(0xF0 | c >> 18); out += char(0x80 | (c >> 12 & 63)); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
    }
    std::string str()
    {
        expect('"');
        std::string out;
        for (;;) {
            if (i >= s.size()) fail("unterminated string");
            const char c = s[i++];
            if (c == '"') return out;
            if (c != '\\') { out += c; continue; }
            const char e = peek(); ++i;
            switch (e) {
            case '"': case '\\': case '/': out += e; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                unsigned v = hex4();
                if (v >= 0xD800 && v < 0xDC00 && s.substr(i, 2) == "\\u") {
                    i += 2;
                    const unsigned low = hex4();
                    v = 0x10000 + ((v - 0xD800) << 10) + ((low - 0xDC00) & 0x3FF);
                }
                utf8(out, v);
                break;
            }
            default: fail("bad escape");
            }
        }
    }
    Json value(int depth)
    {
        if (depth > 64) fail("nested too deep");
        space();
        Json v;
        const char c = peek();
        if (c == '{') {
            v.type = Json::Type::Object;
            ++i; space();
            if (peek() == '}') { ++i; return v; }
            for (;;) {
                space();
                std::string key = str();
                space(); expect(':');
                v.members.emplace_back(std::move(key), value(depth + 1));
                space();
                if (peek() == ',') { ++i; continue; }
                expect('}');
                return v;
            }
        }
        if (c == '[') {
            v.type = Json::Type::Array;
            ++i; space();
            if (peek() == ']') { ++i; return v; }
            for (;;) {
                v.items.push_back(value(depth + 1));
                space();
                if (peek() == ',') { ++i; continue; }
                expect(']');
                return v;
            }
        }
        if (c == '"') { v.type = Json::Type::String; v.text = str(); return v; }
        for (const char* word : {"true", "false", "null"})
            if (s.substr(i, std::strlen(word)) == word) {
                i += std::strlen(word);
                v.type = *word == 'n' ? Json::Type::Null : Json::Type::Bool;
                v.text = word;
                return v;
            }
        const std::size_t start = i;
        while (i < s.size() && s[i] && std::strchr("+-.0123456789eE", s[i])) ++i;
        if (start == i) fail("unexpected character");
        v.type = Json::Type::Number;
        v.text = std::string(s.substr(start, i - start));
        return v;
    }
};
}

Json Json::parse(std::string_view source)
{
    Parser p{source};
    Json v = p.value(0);
    p.space();
    if (p.i != source.size()) p.fail("extra data");
    return v;
}

const Json* Json::find(std::string_view key) const
{
    for (auto& m : members)
        if (m.first == key) return &m.second;
    return nullptr;
}

std::string Json::string(std::string_view key) const
{
    const Json* v = find(key);
    return v && v->type == Type::String ? v->text : std::string();
}

unsigned long long Json::number(std::string_view key) const
{
    const Json* v = find(key);
    return v && v->type == Type::Number ? std::strtoull(v->text.c_str(), nullptr, 10) : 0;
}
