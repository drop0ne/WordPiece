#ifndef WORDPIECE_HPP
#define WORDPIECE_HPP

#include <array>
#include <climits>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace wordpiece {
static_assert(CHAR_BIT == 8 && sizeof(std::size_t) >= 4, "need octets and 32-bit size_t");
struct Token { std::uint32_t id; std::size_t start, end; };

class Model {
    static constexpr std::size_t max_word = 100, max_token = 256;
    std::map<std::string, std::uint32_t, std::less<>> ids_;
    std::array<std::array<bool, max_token + 1>, 2> lengths_{};
    std::uint32_t unknown_ = 0;
    Model() = default;

    static bool space(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }

    static void validate(std::string_view text) {
        for (std::size_t i = 0; i < text.size();) {
            const auto b = static_cast<unsigned char>(text[i++]);
            if (b && b < 128) continue;
            if (b < 0xc2 || b > 0xf4) throw std::invalid_argument("invalid UTF-8 or NUL");
            const std::size_t n = b < 0xe0 ? 1u : b < 0xf0 ? 2u : 3u;
            if (n > text.size() - i) throw std::invalid_argument("truncated UTF-8");
            const auto c = static_cast<unsigned char>(text[i]);
            if ((b == 0xe0 && c < 0xa0) || (b == 0xed && c >= 0xa0) ||
                (b == 0xf0 && c < 0x90) || (b == 0xf4 && c >= 0x90))
                throw std::invalid_argument("invalid scalar");
            for (std::size_t j = 0; j < n; ++j)
                if ((static_cast<unsigned char>(text[i++]) & 0xc0u) != 0x80u)
                    throw std::invalid_argument("invalid UTF-8 continuation");
        }
    }

    // Commit only complete words. A failed suffix discards all earlier matches.
    void segment(std::string_view text, std::size_t start, std::size_t end,
                 std::vector<Token> &out) const {
        const auto saved = out.size();
        const auto fallback = [&] {
            out.resize(saved);
            out.push_back({unknown_, start, end});
        };
        std::array<std::size_t, max_word + 1> boundary{};
        std::size_t chars = 0;
        for (auto i = start; i < end; ++i) {
            if ((static_cast<unsigned char>(text[i]) & 0xc0u) == 0x80u) continue;
            if (chars == max_word) return fallback();
            boundary[chars++] = i;
        }
        boundary[chars] = end;
        std::string key;
        for (std::size_t i = 0; i < chars;) {
            auto j = chars;
            for (; j > i; --j) {
                const auto raw = text.substr(boundary[i], boundary[j] - boundary[i]);
                const auto length = raw.size() + (i ? 2u : 0u);
                if (length > max_token || !lengths_[i != 0][length]) continue;
                if (!i && raw.substr(0, 2) == "##") continue;
                key = i ? "##" : "";
                key.append(raw);
                const auto found = ids_.find(key);
                if (found == ids_.end() || found->second == unknown_) continue;
                out.push_back({found->second, boundary[i], boundary[j]});
                break;
            }
            if (j == i) return fallback();
            i = j;
        }
    }

public:
    static Model load(std::string_view bytes) {
        if (bytes.size() > 8388608) throw std::length_error("vocabulary too large");
        validate(bytes);
        if (bytes.substr(0, 3) == "\xef\xbb\xbf") throw std::invalid_argument("vocabulary BOM");
        Model m;
        while (!bytes.empty()) {
            auto lf = bytes.find('\n');
            auto item = bytes.substr(0, lf);
            if (lf != bytes.npos && !item.empty() && item.back() == '\r') item.remove_suffix(1);
            if (m.size() >= 65536 || item.size() > max_token)
                throw std::length_error("vocabulary limit");
            if (item.empty() || item == "##") throw std::invalid_argument("empty entry");
            for (char ch : item)
                if (space(ch)) throw std::invalid_argument("whitespace in entry");
            if (!m.ids_.emplace(std::string(item), static_cast<std::uint32_t>(m.size())).second)
                throw std::invalid_argument("duplicate entry");
            m.lengths_[item.substr(0, 2) == "##"][item.size()] = true;
            if (lf == bytes.npos) break;
            bytes.remove_prefix(lf + 1);
        }
        const auto unk = m.ids_.find("[UNK]");
        if (unk == m.ids_.end()) throw std::invalid_argument("missing [UNK]");
        m.unknown_ = unk->second;
        return m;
    }

    std::size_t size() const noexcept { return ids_.size(); }

    std::vector<Token> encode(std::string_view text) const {
        if (text.size() > 1048576) throw std::length_error("input too large");
        validate(text);
        std::vector<Token> out;
        for (std::size_t i = 0; i < text.size();) {
            if (space(text[i])) { ++i; continue; }
            const auto start = i;
            while (i < text.size() && !space(text[i])) ++i;
            segment(text, start, i, out);
        }
        return out;
    }
};
}  // namespace wordpiece
#endif
