#include "deepseek.h"
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <string>

using json = nlohmann::json;

/* ---------- curl 回调 ---------- */
static size_t WriteCallback(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t total = size * nmemb;
    ((std::string*)userp)->append((char*)contents, total);
    return total;
}

/* ---------- DeepSeek 请求函数 ---------- */
std::string deepseek_chat(const std::string& apiKey, const std::string& userContent) {
    const std::string url = "https://api.deepseek.com/chat/completions";

    json payload = {
        {"model", "deepseek-chat"},
        {"messages", {
            {{"role", "system"}, {"content", "You are a helpful assistant."}},
            {{"role", "user"}, {"content", userContent}}
        }}
    };

    CURL* curl = curl_easy_init();
    if (!curl) return "curl init failed";

    std::string response;

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(
        headers,
        ("Authorization: Bearer " + apiKey).c_str()
    );

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);

    std::string body = payload.dump();
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());

    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);

    CURLcode res = curl_easy_perform(curl);

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        return std::string("curl error: ") + curl_easy_strerror(res);
    }

    try {
        json j = json::parse(response);
        return j["choices"][0]["message"]["content"].get<std::string>();
    }
    catch (...) {
        return "JSON parse failed:\n" + response;
    }
}
