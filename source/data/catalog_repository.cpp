#include "data/catalog_repository.hpp"

#include "data/http_client.hpp"
#include "data/text_utils.hpp"
#include "data/xtream_client.hpp"

#include <new>
#include "third_party/nlohmann/json.hpp"

namespace iptv {

namespace {

std::string actionForCategories(ContentTab tab) {
    switch (tab) {
        case ContentTab::Live:
            return "get_live_categories";
        case ContentTab::Vod:
            return "get_vod_categories";
        case ContentTab::Series:
            return "get_series_categories";
    }
    return "";
}

std::string actionForItems(ContentTab tab) {
    switch (tab) {
        case ContentTab::Live:
            return "get_live_streams";
        case ContentTab::Vod:
            return "get_vod_streams";
        case ContentTab::Series:
            return "get_series";
    }
    return "";
}

std::string jsonToString(const nlohmann::json& value) {
    if (value.is_string()) return value.get<std::string>();
    if (value.is_number()) return value.dump();
    return "";
}

std::string categoryNameFor(const std::vector<Category>& categories, const std::string& categoryId) {
    for (const auto& c : categories) {
        if (c.id == categoryId) return c.name;
    }
    return "";
}

// Lê o array de itens em fluxo (SAX), guardando só os campos usados pelo app.
// Catálogos têm dezenas de milhares de itens: montar o JSON inteiro na memória
// (ou filtrar com o parser de callback, que é quadrático) é lento demais no
// Switch.
class ItemsReader {
  public:
    ItemsReader(ContentTab tab, const std::vector<Category>& categories, std::vector<CatalogItem>& out)
        : tab(tab), categories(categories), out(out) {}

    bool isArray() const { return rootIsArray; }

    bool null() { return value(""); }
    bool boolean(bool) { return value(""); }
    bool number_integer(long long number) { return value(std::to_string(number)); }
    bool number_unsigned(unsigned long long number) { return value(std::to_string(number)); }
    bool number_float(double number, const std::string&) {
        // Fora do intervalo de inteiro a conversão é comportamento indefinido.
        if (!(number > -9e18 && number < 9e18)) return value("");
        return value(std::to_string(static_cast<long long>(number)));
    }
    bool string(std::string& text) { return value(text); }
    bool binary(nlohmann::json::binary_t&) { return true; }

    bool start_object(std::size_t) {
        depth++;
        if (depth == 2) fields = {};
        return true;
    }
    bool end_object() {
        if (depth == 2 && rootIsArray) finishItem();
        depth--;
        return true;
    }
    bool start_array(std::size_t) {
        if (depth == 0) rootIsArray = true;
        depth++;
        return true;
    }
    bool end_array() {
        depth--;
        return true;
    }
    bool key(std::string& name) {
        if (depth == 2) currentKey = name;
        return true;
    }
    bool parse_error(std::size_t, const std::string&, const nlohmann::json::exception&) { return false; }

  private:
    struct Fields {
        std::string categoryId, name, streamId, seriesId, streamIcon, cover, containerExtension;
    };

    bool value(const std::string& text) {
        if (depth != 2) return true;  // valores aninhados não interessam
        if (currentKey == "category_id") fields.categoryId = text;
        else if (currentKey == "name") fields.name = text;
        else if (currentKey == "stream_id") fields.streamId = text;
        else if (currentKey == "series_id") fields.seriesId = text;
        else if (currentKey == "stream_icon") fields.streamIcon = text;
        else if (currentKey == "cover") fields.cover = text;
        else if (currentKey == "container_extension") fields.containerExtension = text;
        return true;
    }

    void finishItem() {
        CatalogItem item;
        item.categoryId = fields.categoryId;
        item.categoryName = categoryNameFor(categories, fields.categoryId);
        item.name = stripEmoji(fields.name);
        if (item.name.empty()) item.name = "Sem nome";

        if (tab == ContentTab::Series) {
            item.kind = ContentKind::Series;
            item.streamId = toLong(fields.seriesId);
            item.id = "series-" + std::to_string(item.streamId);
            item.logo = fields.cover;
        } else {
            bool live = tab == ContentTab::Live;
            item.kind = live ? ContentKind::Live : ContentKind::Vod;
            item.streamId = toLong(fields.streamId);
            item.id = (live ? "live-" : "vod-") + std::to_string(item.streamId);
            item.logo = fields.streamIcon;
            item.containerExtension = fields.containerExtension;
            if (item.containerExtension.empty()) item.containerExtension = live ? "ts" : "mp4";
        }
        out.push_back(std::move(item));
    }

    static long toLong(const std::string& text) {
        try {
            return std::stol(text);
        } catch (...) {
            return 0;
        }
    }

    ContentTab tab;
    const std::vector<Category>& categories;
    std::vector<CatalogItem>& out;
    Fields fields;
    std::string currentKey;
    int depth = 0;
    bool rootIsArray = false;
};

}  // namespace

CategoriesResult fetchCategories(const Credentials& creds, ContentTab tab) {
    CategoriesResult result;
    HttpResponse response = httpGetCatalog(buildApiUrl(creds, actionForCategories(tab)));
    if (!response.ok) {
        result.error = !response.error.empty() ? response.error : "Erro ao carregar categorias";
        return result;
    }

    try {
        nlohmann::json data = nlohmann::json::parse(response.body);
        if (!data.is_array()) {
            result.error = "Resposta inválida do servidor";
            return result;
        }
        for (const auto& entry : data) {
            if (!entry.is_object()) continue;  // um item inválido não descarta a lista
            Category category;
            category.id = jsonToString(entry.value("category_id", nlohmann::json("")));
            category.name = stripEmoji(jsonToString(entry.value("category_name", nlohmann::json(""))));
            result.categories.push_back(std::move(category));
        }
        result.ok = true;
    } catch (const nlohmann::json::exception&) {
        result.error = "Resposta inválida do servidor";
    }
    return result;
}

ItemsResult fetchItems(const Credentials& creds, ContentTab tab, const std::string& categoryId,
                        const std::vector<Category>& categories) {
    ItemsResult result;
    std::vector<std::pair<std::string, std::string>> extra;
    if (!categoryId.empty()) extra.push_back({"category_id", categoryId});

    HttpResponse response = httpGetCatalog(buildApiUrl(creds, actionForItems(tab), extra));
    if (!response.ok) {
        result.error = !response.error.empty() ? response.error : "Erro ao carregar conteúdo";
        return result;
    }

    try {
        ItemsReader reader(tab, categories, result.items);
        if (!nlohmann::json::sax_parse(response.body, &reader) || !reader.isArray()) {
            result.items.clear();
            result.error = "Resposta inválida do servidor";
            return result;
        }
        result.ok = true;
    } catch (const nlohmann::json::exception&) {
        result.items.clear();
        result.error = "Resposta inválida do servidor";
    } catch (const std::bad_alloc&) {
        result.items.clear();
        result.error = "Memória insuficiente. Abra o Homebrew Launcher segurando R sobre um jogo.";
    }
    return result;
}

M3uCatalogResult fetchM3uCatalog(const std::string& m3uUrl) {
    M3uCatalogResult result;
    HttpResponse response = httpGetCatalog(m3uUrl);
    if (!response.ok) {
        result.error = !response.error.empty() ? response.error : "Erro ao carregar playlist M3U";
        return result;
    }
    try {
        result.categories = parseM3u(response.body);
        result.ok = true;
    } catch (const std::bad_alloc&) {
        result.error = "Playlist grande demais para a memória disponível";
    }
    return result;
}

}  // namespace iptv
