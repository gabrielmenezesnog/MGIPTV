#pragma once

#include <string>
#include <vector>

namespace iptv {

// Remove emoji/símbolos decorativos de um texto — alguns provedores IPTV
// colocam isso em nomes de canal/categoria, e a fonte bundled do app não
// tem esses glifos (mostra caixinha/glifo errado). Mais simples do que
// arrumar cobertura de fonte pra isso.
std::string stripEmoji(const std::string& input);

// Forma comparável para a busca: minúsculas, sem acentos, pontuação virando
// espaço e sem espaços repetidos.
std::string foldForSearch(const std::string& input);

// Termo de busca já preparado, para comparar com milhares de nomes. Ignora
// maiúsculas, acentos e pontuação; aceita as palavras em qualquer ordem.
class SearchQuery {
  public:
    explicit SearchQuery(const std::string& text);

    bool empty() const { return words.empty(); }
    // -1 = não casa; senão, quanto menor, mais relevante.
    int score(const std::string& name) const;

  private:
    static std::string withoutSpaces(std::string text);

    std::string folded;
    std::string joined;
    std::vector<std::string> words;
};

}  // namespace iptv
