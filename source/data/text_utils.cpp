#include "data/text_utils.hpp"

#include <algorithm>

namespace iptv {

namespace {

bool isEmojiCodepoint(char32_t cp) {
    // Faixas comuns de emoji/símbolos decorativos + seletores de variação +
    // letras regionais (bandeiras). A fonte bundled (CJK) não tem esses
    // glifos, então melhor remover do que mostrar caixinha/glifo errado.
    if (cp >= 0x1F300 && cp <= 0x1FAFF) return true;  // emoji, símbolos diversos
    if (cp >= 0x2600 && cp <= 0x27BF) return true;    // símbolos diversos + dingbats
    if (cp >= 0x2190 && cp <= 0x21FF) return true;    // setas
    if (cp >= 0x2B00 && cp <= 0x2BFF) return true;    // símbolos diversos adicionais
    if (cp == 0xFE0F || cp == 0xFE0E) return true;    // seletores de variação
    if (cp >= 0x1F1E6 && cp <= 0x1F1FF) return true;  // letras regionais (bandeiras)
    if (cp >= 0x2300 && cp <= 0x23FF) return true;    // símbolos técnicos diversos
    return false;
}

}  // namespace

std::string stripEmoji(const std::string& input) {
    std::string output;
    output.reserve(input.size());

    size_t i = 0;
    size_t n = input.size();
    while (i < n) {
        unsigned char c = static_cast<unsigned char>(input[i]);
        size_t len = 1;
        char32_t cp = c;

        if ((c & 0x80) == 0x00) {
            len = 1;
            cp = c;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < n) {
            len = 2;
            cp = (c & 0x1F) << 6 | (static_cast<unsigned char>(input[i + 1]) & 0x3F);
        } else if ((c & 0xF0) == 0xE0 && i + 2 < n) {
            len = 3;
            cp = (c & 0x0F) << 12 | (static_cast<unsigned char>(input[i + 1]) & 0x3F) << 6 |
                 (static_cast<unsigned char>(input[i + 2]) & 0x3F);
        } else if ((c & 0xF8) == 0xF0 && i + 3 < n) {
            len = 4;
            cp = (c & 0x07) << 18 | (static_cast<unsigned char>(input[i + 1]) & 0x3F) << 12 |
                 (static_cast<unsigned char>(input[i + 2]) & 0x3F) << 6 |
                 (static_cast<unsigned char>(input[i + 3]) & 0x3F);
        }

        if (!isEmojiCodepoint(cp)) {
            output.append(input, i, len);
        }
        i += len;
    }

    return output;
}

std::string foldForSearch(const std::string& input) {
    // Letra base de U+00C0 a U+017F (Latin-1 e Latin Estendido-A).
    static const char kLatin[] =
        "aaaaaaaceeeeiiiidnooooo ouuuuytsaaaaaaaceeeeiiiidnooooo ouuuuyty"
        "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkklllllll"
        "lllnnnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";

    std::string out;
    out.reserve(input.size());
    bool pendingSpace = false;
    auto put = [&](char c) {
        if (pendingSpace && !out.empty()) out.push_back(' ');
        pendingSpace = false;
        out.push_back(c);
    };

    for (size_t i = 0; i < input.size(); i++) {
        unsigned char c = static_cast<unsigned char>(input[i]);
        unsigned char next = i + 1 < input.size() ? static_cast<unsigned char>(input[i + 1]) : 0;
        bool continuation = next >= 0x80 && next <= 0xBF;

        if (c < 0x80) {
            if (c >= 'A' && c <= 'Z') put(static_cast<char>(c - 'A' + 'a'));
            else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) put(static_cast<char>(c));
            else if (c != '\'') pendingSpace = true;  // pontuação separa palavras; apóstrofo some
        } else if (c >= 0xC3 && c <= 0xC5 && continuation) {
            char base = kLatin[(c - 0xC3) * 64 + (next - 0x80)];
            if (base == ' ') pendingSpace = true;
            else put(base);
            i++;
        } else if ((c == 0xCC && continuation) || (c == 0xCD && next >= 0x80 && next <= 0xAF)) {
            i++;  // acento combinante (texto decomposto): descarta
        } else {
            put(static_cast<char>(c));  // outros alfabetos ficam como estão
        }
    }
    return out;
}

SearchQuery::SearchQuery(const std::string& text) : folded(foldForSearch(text)) {
    size_t start = 0;
    while (start < folded.size()) {
        size_t end = folded.find(' ', start);
        if (end == std::string::npos) end = folded.size();
        words.push_back(folded.substr(start, end - start));
        start = end + 1;
    }
    joined = withoutSpaces(folded);
}

std::string SearchQuery::withoutSpaces(std::string text) {
    text.erase(std::remove(text.begin(), text.end(), ' '), text.end());
    return text;
}

int SearchQuery::score(const std::string& name) const {
    if (words.empty()) return -1;
    std::string target = foldForSearch(name);

    bool allWords = true;
    for (const auto& word : words) allWords = allWords && target.find(word) != std::string::npos;
    // "spiderman" também acha "Spider-Man". Só a partir do início de uma
    // palavra, para não juntar o fim de uma com o começo de outra.
    if (!allWords) {
        bool found = false;
        for (size_t start = 0; !found && start < target.size(); start = target.find(' ', start) + 1) {
            found = withoutSpaces(target.substr(start)).compare(0, joined.size(), joined) == 0;
            if (target.find(' ', start) == std::string::npos) break;
        }
        if (!found) return -1;
    }

    if (target.compare(0, folded.size(), folded) == 0) return 0;          // começa com o termo
    if ((" " + target).find(" " + folded) != std::string::npos) return 1;  // palavra começa com o termo
    return 2;
}

}  // namespace iptv
