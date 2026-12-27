#include "data/http_client.hpp"

#include <cstdio>

#include <curl/curl.h>

#include <new>

namespace iptv {

namespace {

size_t writeCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* out = static_cast<std::string*>(userdata);
    // Retornar menos que o recebido faz o libcurl abortar com erro, em vez de
    // o app cair por falta de memória (exceção não pode atravessar código C).
    constexpr size_t kMaxBodyBytes = 128 * 1024 * 1024;
    if (out->size() + size * nmemb > kMaxBodyBytes) return 0;
    try {
        out->append(ptr, size * nmemb);
    } catch (const std::bad_alloc&) {
        return 0;
    }
    return size * nmemb;
}

size_t writeToFileCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
    auto* file = static_cast<FILE*>(userdata);
    return fwrite(ptr, size, nmemb, file);
}

// Para o atualizador: o que ele baixa vira o próprio app, então o servidor
// precisa provar quem é e nada pode cair para HTTP num redirecionamento.
void requireVerifiedHttps(CURL* curl) {
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "https");
#else
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS, CURLPROTO_HTTPS);
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTPS);
#endif
    // Raízes embutidas no .nro, para não depender só das que o firmware traz.
#if defined(__SWITCH__) && !defined(IPTV_CA_BUNDLE)
#define IPTV_CA_BUNDLE "romfs:/certs/github-roots.pem"
#endif
#ifdef IPTV_CA_BUNDLE
    curl_easy_setopt(curl, CURLOPT_CAINFO, IPTV_CA_BUNDLE);
#endif
}

HttpResponse performGet(const std::string& url, long timeoutSeconds, long stallSeconds, bool verify = false) {
    HttpResponse response;
    CURL* curl = curl_easy_init();
    if (!curl) {
        response.error = "Falha ao iniciar libcurl";
        return response;
    }

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.body);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, timeoutSeconds);
    // "" = aceita toda compressão que o libcurl suporta (gzip). Um catálogo
    // de filmes de 42 MB cai para cerca de 7 MB.
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    if (stallSeconds > 0) {
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1024L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, stallSeconds);
    }
    if (verify) {
        requireVerifiedHttps(curl);
    } else {
        // Provedores IPTV costumam usar certificado próprio ou vencido.
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
    }
    // A API do GitHub (usada pelo atualizador) responde 403 sem isso —
    // inofensivo pros outros usos (Xtream/M3U ignoram).
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "MGIPTV");

    CURLcode res = curl_easy_perform(curl);
    if (res != CURLE_OK) {
        response.error = curl_easy_strerror(res);
    } else {
        long code = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
        response.statusCode = code;
        response.ok = code >= 200 && code < 300;
    }

    curl_easy_cleanup(curl);
    return response;
}

}  // namespace

HttpResponse httpGetWithTimeout(const std::string& url, long timeoutSeconds) {
    return performGet(url, timeoutSeconds, 0L);
}

HttpResponse httpGetVerified(const std::string& url, long timeoutSeconds) {
    return performGet(url, timeoutSeconds, 0L, true);
}

HttpResponse httpGet(const std::string& url) {
    return httpGetWithTimeout(url, 15L);
}

HttpResponse httpGetCatalog(const std::string& url) {
    return performGet(url, 300L, 30L);
}

HttpResponse httpPostJson(const std::string& url, const std::string& jsonBody) {
    HttpResponse response;
    CURL* curl = curl_easy_init();
    if (!curl) {
        response.error = "Falha ao iniciar libcurl";
        return response;
    }

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, jsonBody.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.body);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);

    CURLcode res = curl_easy_perform(curl);
    if (res != CURLE_OK) {
        response.error = curl_easy_strerror(res);
    } else {
        long code = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
        response.statusCode = code;
        response.ok = code >= 200 && code < 300;
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return response;
}

namespace {
int xferInfoCallback(void* clientp, curl_off_t dltotal, curl_off_t dlnow, curl_off_t, curl_off_t) {
    auto* callback = static_cast<std::function<void(double, double)>*>(clientp);
    if (callback && *callback && dltotal > 0) {
        (*callback)(static_cast<double>(dlnow), static_cast<double>(dltotal));
    }
    return 0;
}
}  // namespace

bool httpDownloadToFile(const std::string& url, const std::string& destPath, std::string& error,
                         std::function<void(double, double)> onProgress) {
    FILE* file = fopen(destPath.c_str(), "wb");
    if (!file) {
        error = "Não foi possível criar o arquivo temporário";
        return false;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        fclose(file);
        error = "Falha ao iniciar libcurl";
        return false;
    }

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeToFileCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, file);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    // Sem limite total (Wi-Fi lento baixa dezenas de MB devagar); só desiste
    // se não conectar ou se a transferência parar.
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1024L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 30L);
    requireVerifiedHttps(curl);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "MGIPTV");
    if (onProgress) {
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, xferInfoCallback);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &onProgress);
    }

    CURLcode res = curl_easy_perform(curl);
    long code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    curl_easy_cleanup(curl);
    bool closed = fclose(file) == 0;

    if (!closed) {
        error = "Falha ao gravar no cartão SD (espaço insuficiente?)";
        return false;
    }
    if (res != CURLE_OK) {
        error = curl_easy_strerror(res);
        return false;
    }
    if (code < 200 || code >= 300) {
        error = "Servidor respondeu " + std::to_string(code);
        return false;
    }
    return true;
}

}  // namespace iptv
