#include "gemini_ai.h"

#include <esp_log.h>
#include <cJSON.h>
#include <cstring>
#include <sstream>
#include <iomanip>

#include "boards/common/board.h"
#include "settings.h"
#include "display/display.h"

static const char* TAG = "GeminiAi";

namespace {
static std::string url_encode(const std::string& str) {
    std::ostringstream escaped;
    escaped.fill('0');
    escaped << std::hex;
    for (char c : str) {
        if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~') {
            escaped << c;
        } else {
            escaped << '%' << std::setw(2) << ((int)(unsigned char)c);
        }
    }
    return escaped.str();
}
}

GeminiAi& GeminiAi::GetInstance() {
    static GeminiAi instance;
    return instance;
}

GeminiAi::GeminiAi() {
    ESP_LOGI(TAG, "Gemini AI module initialized with model: %s", GetModel().c_str());
}

std::string GeminiAi::GetApiKey() const {
    Settings settings("gemini", true);
    std::string key = settings.GetString("api_key", "");
    if (!key.empty()) {
        return key;
    }
    return DEFAULT_GEMINI_API_KEY;
}

void GeminiAi::SetApiKey(const std::string& key) {
    Settings settings("gemini", true);
    settings.SetString("api_key", key);
    ESP_LOGI(TAG, "Gemini API key updated in NVS");
}

std::string GeminiAi::GetModel() const {
    Settings settings("gemini", true);
    std::string model = settings.GetString("model", "");
    if (!model.empty()) {
        return model;
    }
    return DEFAULT_GEMINI_MODEL;
}

void GeminiAi::SetModel(const std::string& model) {
    Settings settings("gemini", true);
    settings.SetString("model", model);
    ESP_LOGI(TAG, "Gemini model updated: %s", model.c_str());
}

std::string GeminiAi::GetProxyUrl() const {
    Settings settings("gemini", true);
    std::string proxy = settings.GetString("proxy_url", "");
    if (!proxy.empty()) {
        return proxy;
    }
    // Mặc định dùng server máy tính LAN nếu có
    Settings music_settings("music", true);
    return music_settings.GetString("server_url", "http://192.168.165.89:5005");
}

void GeminiAi::SetProxyUrl(const std::string& proxy_url) {
    Settings settings("gemini", true);
    settings.SetString("proxy_url", proxy_url);
}

std::string GeminiAi::QueryDirect(const std::string& question, const std::string& key, const std::string& model) {
    auto network = Board::GetInstance().GetNetwork();
    if (!network) {
        ESP_LOGE(TAG, "Network not available");
        return "";
    }

    std::string url = "https://generativelanguage.googleapis.com/v1beta/models/" + model + ":generateContent?key=" + key;
    ESP_LOGI(TAG, "Connecting to Google Gemini API (model: %s)...", model.c_str());

    // Tạo payload JSON gửi tới Gemini
    cJSON* root = cJSON_CreateObject();
    cJSON* contents = cJSON_CreateArray();
    cJSON* content_obj = cJSON_CreateObject();
    cJSON* parts = cJSON_CreateArray();
    cJSON* part_obj = cJSON_CreateObject();

    cJSON_AddStringToObject(part_obj, "text", question.c_str());
    cJSON_AddItemToArray(parts, part_obj);
    cJSON_AddItemToObject(content_obj, "parts", parts);
    cJSON_AddItemToArray(contents, content_obj);
    cJSON_AddItemToObject(root, "contents", contents);

    cJSON* gen_config = cJSON_CreateObject();
    cJSON_AddNumberToObject(gen_config, "temperature", 0.7);
    cJSON_AddNumberToObject(gen_config, "maxOutputTokens", 800);
    cJSON_AddItemToObject(root, "generationConfig", gen_config);

    char* json_str = cJSON_PrintUnformatted(root);
    std::string post_data = json_str ? json_str : "";
    if (json_str) cJSON_free(json_str);
    cJSON_Delete(root);

    if (post_data.empty()) return "";

    auto http = network->CreateHttp(3);
    if (!http) {
        ESP_LOGE(TAG, "Failed to create HTTP client");
        return "";
    }

    http->SetHeader("Content-Type", "application/json");
    http->SetHeader("User-Agent", "XiaoZhi-ESP32-Gemini/1.0");
    http->SetTimeout(12000);
    http->SetContent(std::move(post_data));

    if (!http->Open("POST", url)) {
        ESP_LOGW(TAG, "Failed to open HTTPS connection to Gemini API");
        http->Close();
        return "";
    }

    int status = http->GetStatusCode();
    std::string response = http->ReadAll();
    http->Close();

    if (status != 200) {
        ESP_LOGW(TAG, "Gemini API HTTP Error %d: %s", status, response.c_str());
        return "";
    }

    cJSON* resp_root = cJSON_Parse(response.c_str());
    if (!resp_root) {
        ESP_LOGE(TAG, "Failed to parse JSON response from Gemini");
        return "";
    }

    cJSON* candidates = cJSON_GetObjectItem(resp_root, "candidates");
    if (!cJSON_IsArray(candidates) || cJSON_GetArraySize(candidates) == 0) {
        cJSON_Delete(resp_root);
        return "";
    }

    cJSON* cand = cJSON_GetArrayItem(candidates, 0);
    cJSON* content = cJSON_GetObjectItem(cand, "content");
    if (!content) { cJSON_Delete(resp_root); return ""; }

    cJSON* parts_arr = cJSON_GetObjectItem(content, "parts");
    if (!parts_arr || cJSON_GetArraySize(parts_arr) == 0) { cJSON_Delete(resp_root); return ""; }

    cJSON* part0 = cJSON_GetArrayItem(parts_arr, 0);
    cJSON* text_obj = cJSON_GetObjectItem(part0, "text");

    std::string answer;
    if (cJSON_IsString(text_obj) && text_obj->valuestring) {
        answer = text_obj->valuestring;
    }
    cJSON_Delete(resp_root);
    return answer;
}

std::string GeminiAi::QueryProxy(const std::string& question, const std::string& proxy_url, const std::string& key, const std::string& model) {
    if (proxy_url.empty()) return "";
    auto network = Board::GetInstance().GetNetwork();
    if (!network) return "";

    std::string clean_proxy = proxy_url;
    while (!clean_proxy.empty() && clean_proxy.back() == '/') {
        clean_proxy.pop_back();
    }

    std::string url = clean_proxy + "/gemini_ask?q=" + url_encode(question) + "&model=" + url_encode(model);
    ESP_LOGI(TAG, "Querying Gemini via PC LAN proxy: %s", url.c_str());

    auto http = network->CreateHttp(0);
    if (!http) return "";

    http->SetHeader("User-Agent", "XiaoZhi-ESP32-Gemini-Proxy/1.0");
    http->SetHeader("Accept", "application/json");
    http->SetTimeout(12000);

    if (!http->Open("GET", url)) {
        ESP_LOGW(TAG, "Failed to connect to Gemini proxy at %s", url.c_str());
        http->Close();
        return "";
    }

    int status = http->GetStatusCode();
    std::string response = http->ReadAll();
    http->Close();

    if (status != 200 || response.empty()) {
        ESP_LOGW(TAG, "Gemini proxy returned HTTP %d", status);
        return "";
    }

    cJSON* root = cJSON_Parse(response.c_str());
    if (!root) return "";

    cJSON* ans = cJSON_GetObjectItem(root, "answer");
    std::string answer;
    if (cJSON_IsString(ans) && ans->valuestring) {
        answer = ans->valuestring;
    }
    cJSON_Delete(root);
    return answer;
}

std::string GeminiAi::Ask(const std::string& question) {
    if (question.empty()) {
        return "Bạn muốn hỏi điều gì?";
    }

    ESP_LOGI(TAG, "Gemini query received: '%s'", question.c_str());
    auto display = Board::GetInstance().GetDisplay();
    if (display) {
        display->SetStatus("🤖 Đang hỏi Gemini...");
        display->SetEmotion("thinking");
        std::string user_msg = "❓ " + question;
        display->SetChatMessage("user", user_msg.c_str());
    }

    std::string key = GetApiKey();
    std::string model = GetModel();

    // 1. Thử gửi trực tiếp tới Google Gemini API
    std::string answer = QueryDirect(question, key, model);

    // 2. Nếu direct gặp sự cố mạng/DNS, fallback qua server máy tính LAN
    if (answer.empty()) {
        std::string proxy = GetProxyUrl();
        if (!proxy.empty()) {
            ESP_LOGI(TAG, "Direct Gemini failed, attempting fallback to LAN proxy...");
            answer = QueryProxy(question, proxy, key, model);
        }
    }

    if (answer.empty()) {
        answer = "Xin lỗi, hiện không thể kết nối tới Google Gemini AI. Vui lòng kiểm tra lại mạng Wi-Fi hoặc API Key.";
    }

    if (display) {
        display->SetStatus("Sẵn sàng");
        display->SetEmotion("neutral");
        display->SetChatMessage("assistant", answer.c_str());
    }

    ESP_LOGI(TAG, "Gemini answer: '%s'", answer.c_str());
    return answer;
}
