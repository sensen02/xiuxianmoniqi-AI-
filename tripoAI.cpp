#include "tripoAI.h"

#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>

using json = nlohmann::json;

// 写回调
static size_t TripoWriteCallback(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t total = size * nmemb;
    ((std::string*)userp)->append((char*)contents, total);
    return total;
}

// 下载文件回调
static size_t TripoWriteFile(void* ptr, size_t size, size_t nmemb, void* stream) {
    FILE* fp = (FILE*)stream;
    return fwrite(ptr, size, nmemb, fp);
}

std::string tripo_submit_system(const std::string& apiKey, const std::string& prompt) {
    const std::string url = "https://api.tripo3d.ai/v2/openapi/task";
    CURL* curl = curl_easy_init();
    if (!curl) return "error";

    std::string response;
    json payload = {
    {"type", "text_to_model"},
    {"prompt", prompt},
    {"negative_prompt", "low quality, blurry"}
    };
    std::string body = payload.dump();

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, ("Authorization: Bearer " + apiKey).c_str());

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, TripoWriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);

    CURLcode res = curl_easy_perform(curl);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) return "error";

    try {
        nlohmann::json j = nlohmann::json::parse(response);
        if (j.contains("data") && j["data"].contains("task_id"))
            return j["data"]["task_id"].get<std::string>();
    }
    catch (...) {}
    std::cout << "Submit Response: " << response << std::endl;

    return "error";
}

std::string tripo_status_system(const std::string& apiKey, const std::string& taskId) {
    const std::string url = "https://api.tripo3d.ai/v2/openapi/task/" + taskId;
    CURL* curl = curl_easy_init();
    if (!curl) return "";

    std::string response;
    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, ("Authorization: Bearer " + apiKey).c_str());

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, TripoWriteCallback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);

    CURLcode res = curl_easy_perform(curl);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    return (res == CURLE_OK) ? response : "";
}

bool tripo_download_system(const std::string& url, const std::string& savePath) {
    CURL* curl = curl_easy_init();
    if (!curl) return false;

    FILE* fp = fopen(savePath.c_str(), "wb");
    if (!fp) { curl_easy_cleanup(curl); return false; }

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, TripoWriteFile);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, fp);

    CURLcode res = curl_easy_perform(curl);
    fclose(fp);
    curl_easy_cleanup(curl);

    return (res == CURLE_OK);
}
