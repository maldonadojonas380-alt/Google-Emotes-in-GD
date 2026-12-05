#include <Geode/Geode.hpp>
#include <Geode/modify/CCTextInputNode.hpp>
#include <Geode/modify/CommentCell.hpp>
#include <Geode/ui/LazySprite.hpp>
#include <string>
#include <vector>

using namespace geode::prelude;

static std::vector<char32_t> decode(std::string const& s) {
    std::vector<char32_t> out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
        if (i + n > s.size()) break;
        char32_t cp = n == 1 ? c : c & (0xFF >> (n + 1));
        for (int j = 1; j < n; j++) cp = (cp << 6) | (s[i + j] & 0x3F);
        i += n;
        // Android puede mandar pares sustitutos
        if (cp >= 0xDC00 && cp <= 0xDFFF && !out.empty() && out.back() >= 0xD800 && out.back() <= 0xDBFF) {
            out.back() = 0x10000 + ((out.back() - 0xD800) << 10) + (cp - 0xDC00);
        } else out.push_back(cp);
    }
    return out;
}

static bool isEmoji(char32_t c) {
    return (c >= 0x1F000 && c <= 0x1FAFF) || (c >= 0x2300 && c <= 0x2BFF);
}

// Convierte emojis en codigos ~1f600~ (secuencias unidas con _)
static std::string encode(std::string const& text) {
    auto cps = decode(text);
    std::string out;
    for (size_t i = 0; i < cps.size(); i++) {
        auto c = cps[i];
        if (c == 0xFE0F) continue;
        if (!isEmoji(c)) {
            if (c < 128) out += static_cast<char>(c);
            continue;
        }
        std::string code = fmt::format("{:04x}", static_cast<uint32_t>(c));
        while (i + 1 < cps.size()) {
            auto n = cps[i + 1];
            if (n == 0xFE0F) i++;
            else if (n >= 0x1F3FB && n <= 0x1F3FF) {
                code += fmt::format("_{:04x}", static_cast<uint32_t>(n)); i++;
            } else if (n == 0x200D && i + 2 < cps.size()) {
                code += fmt::format("_200d_{:04x}", static_cast<uint32_t>(cps[i + 2])); i += 2;
            } else break;
        }
        out += "~" + code + "~";
    }
    return out;
}

class $modify(EmojiInput, CCTextInputNode) {
    bool onTextFieldInsertText(cocos2d::CCTextFieldTTF* sender, char const* text, int len, cocos2d::enumKeyCodes key) {
        std::string raw(text, len);
        bool hasEmoji = false;
        for (auto c : decode(raw)) hasEmoji = hasEmoji || isEmoji(c);
        if (!hasEmoji) return CCTextInputNode::onTextFieldInsertText(sender, text, len, key);

        auto allowed = m_allowedChars;
        // Solo en campos que aceptan espacios (comentarios, descripciones)
        if (!allowed.empty() && std::string(allowed.c_str()).find(' ') == std::string::npos) return false;
        std::string code = encode(raw);
        m_allowedChars = "";
        bool result = false;
        for (char ch : code) {
            char buf[2] = { ch, 0 };
            result = CCTextInputNode::onTextFieldInsertText(sender, buf, 1, key);
        }
        m_allowedChars = allowed;
        return result;
    }
};

class $modify(EmojiComment, CommentCell) {
    void loadFromComment(GJComment* comment) {
        CommentCell::loadFromComment(comment);
        if (auto old = this->getChildByID("emoji-row"_spr)) old->removeFromParent();
        if (!comment) return;

        std::string s = comment->m_commentString;
        auto row = CCNode::create();
        row->setID("emoji-row"_spr);
        row->setPosition({ 180.f, 8.f });
        int count = 0;
        size_t start = s.find('~');
        while (start != std::string::npos && count < 8) {
            size_t end = s.find('~', start + 1);
            if (end == std::string::npos) break;
            std::string code = s.substr(start + 1, end - start - 1);
            if (code.size() >= 4 && code.find_first_not_of("0123456789abcdef_") == std::string::npos) {
                auto sprite = LazySprite::create({ 16.f, 16.f }, false);
                sprite->setAutoResize(true);
                sprite->setPosition({ count * 18.f, 0.f });
                sprite->loadFromUrl("https://raw.githubusercontent.com/googlefonts/noto-emoji/main/png/72/emoji_u" + code + ".png");
                row->addChild(sprite);
                count++;
                start = s.find('~', end + 1);
            } else start = end;
        }
        if (count) this->addChild(row, 100);
    }
};
