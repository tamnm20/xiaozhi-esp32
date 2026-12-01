#ifndef GEMINI_AI_H
#define GEMINI_AI_H

#include <string>

#ifndef DEFAULT_GEMINI_API_KEY
#define DEFAULT_GEMINI_API_KEY ""
#endif

#ifndef DEFAULT_GEMINI_MODEL
#define DEFAULT_GEMINI_MODEL "gemini-2.5-flash"
#endif

class GeminiAi {
public:
    static GeminiAi& GetInstance();

    // Hỏi Gemini AI một câu hỏi và nhận câu trả lời dạng văn bản tiếng Việt
    std::string Ask(const std::string& question);

    // Cấu hình API Key (lưu persistent vào NVS)
    void SetApiKey(const std::string& key);
    std::string GetApiKey() const;

    // Cấu hình Model (mặc định gemini-2.5-flash)
    void SetModel(const std::string& model);
    std::string GetModel() const;

    // Cấu hình Server proxy PC (fallback qua máy tính LAN nếu cần)
    void SetProxyUrl(const std::string& proxy_url);
    std::string GetProxyUrl() const;

private:
    GeminiAi();
    ~GeminiAi() = default;
    GeminiAi(const GeminiAi&) = delete;
    GeminiAi& operator=(const GeminiAi&) = delete;

    std::string QueryDirect(const std::string& question, const std::string& key, const std::string& model);
    std::string QueryProxy(const std::string& question, const std::string& proxy_url, const std::string& key, const std::string& model);
};

#endif // GEMINI_AI_H
