#include "my_music_player.h"
#include "my_music_ui.h"

#include "application.h"
#include "audio/audio_codec.h"
#include "board.h"
#include "display/display.h"
#include "http.h"
#include "protocols/protocol.h"
#include "settings.h"
#include "system_info.h"

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_pthread.h>
#include <esp_timer.h>
#include <cJSON.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sdkconfig.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <thread>

#define TAG "MyMusicPlayer"

namespace {

static std::string url_encode(const std::string& str) {
    std::string encoded;
    char hex[4];
    for (size_t i = 0; i < str.length(); i++) {
        unsigned char c = str[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            encoded += c;
        } else if (c == ' ') {
            encoded += '+';
        } else {
            snprintf(hex, sizeof(hex), "%%%02X", c);
            encoded += hex;
        }
    }
    return encoded;
}

static std::string cleanServerUrl(const std::string& raw) {
    size_t start = raw.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) {
        return "";
    }
    size_t end = raw.find_last_not_of(" \t\r\n/");
    if (end == std::string::npos || end < start) {
        return "";
    }
    return raw.substr(start, end - start + 1);
}

static std::string resolveMusicUrl(const std::string& base_url, const std::string& url_or_path) {
    if (url_or_path.empty())
        return "";
    if (url_or_path.rfind("http://", 0) == 0 || url_or_path.rfind("https://", 0) == 0) {
        return url_or_path;
    }
    std::string clean_base = base_url;
    while (!clean_base.empty() && clean_base.back() == '/') {
        clean_base.pop_back();
    }
    std::string clean_path = url_or_path;
    if (clean_path.front() != '/') {
        clean_path = "/" + clean_path;
    }
    return clean_base + clean_path;
}

}  // namespace

MyMusicPlayer::MyMusicPlayer()
    : last_downloaded_data_(),
      last_error_(),
      current_music_url_(),
      current_song_name_(),
      current_artist_name_(),
      song_name_displayed_(false),
      display_mode_(DISPLAY_MODE_SPECTRUM),
      is_playing_(false),
      is_downloading_(false),
      play_thread_(),
      download_thread_(),
      ring_buffer_(nullptr),
      ring_capacity_(0),
      ring_read_pos_(0),
      ring_write_pos_(0),
      buffer_mutex_(),
      buffer_cv_(),
      buffer_size_(0),
      mp3_decoder_(nullptr),
      mp3_frame_info_(),
      mp3_decoder_initialized_(false),
      pcm_resampler_(nullptr),
      pcm_resampler_source_rate_(0),
      pcm_resampler_target_rate_(0) {
    ESP_LOGI(TAG, "MyMusicPlayer initialized in myhandler (Default Server: %s)",
             DEFAULT_MUSIC_SERVER_URL);
    InitializeMp3Decoder();
}

MyMusicPlayer::~MyMusicPlayer() {
    StopStreaming();
    FreeRingBuffer();
    CleanupPcmResampler();
    CleanupMp3Decoder();
}

void MyMusicPlayer::SetDisplayMode(DisplayMode mode) {
    display_mode_ = mode;
    ESP_LOGI(TAG, "Display mode set to: %s",
             (mode == DISPLAY_MODE_SPECTRUM) ? "SPECTRUM" : "LYRICS");
}

void MyMusicPlayer::UpdateMusicUI(bool is_playing, const std::string& song_name,
                                  const std::string& artist_name) {
    auto display = Board::GetInstance().GetDisplay();
    if (!display)
        return;

    if (is_playing) {
        display->SetStatus("Đang phát nhạc");
        // Không tạo bong bóng chat LVGL để tiết kiệm SRAM nội
        MyMusicUI::GetInstance().Show(song_name.empty() ? current_song_name_ : song_name,
                                      artist_name.empty() ? current_artist_name_ : artist_name);
    } else {
        MyMusicUI::GetInstance().Hide();
        display->SetStatus("Sẵn sàng");
    }
}

std::string MyMusicPlayer::GetBaseUrl() const {
    Settings settings("music", true);
    std::string url = cleanServerUrl(settings.GetString("server_url", ""));
    if (!url.empty()) {
        return url;
    }
    return DEFAULT_MUSIC_SERVER_URL;
}

std::string MyMusicPlayer::GetOnlineBaseUrl() const {
    Settings settings("music", true);
    std::string url = cleanServerUrl(settings.GetString("online_url", ""));
    if (!url.empty()) {
        return url;
    }
    return cleanServerUrl(DEFAULT_ONLINE_MUSIC_SERVER_URL);
}

void MyMusicPlayer::SetServerUrl(const std::string& url) {
    Settings settings("music", true);
    std::string clean_url = cleanServerUrl(url);
    settings.SetString("server_url", clean_url);
    ESP_LOGI(TAG, "Music server URL set to: %s", clean_url.c_str());
}

std::string MyMusicPlayer::GetServerUrl() const { return GetBaseUrl(); }

void MyMusicPlayer::SetOnlineServerUrl(const std::string& url) {
    Settings settings("music", true);
    std::string clean_url = cleanServerUrl(url);
    settings.SetString("online_url", clean_url);
    ESP_LOGI(TAG, "Online music server URL set to: %s", clean_url.c_str());
}

std::string MyMusicPlayer::GetOnlineServerUrl() const { return GetOnlineBaseUrl(); }

bool MyMusicPlayer::QueryServerTrack(const std::string& base_url, const std::string& query_params,
                                     int timeout_ms) {
    if (base_url.empty()) {
        last_error_ = "Dia chi music server trong";
        return false;
    }

    std::string full_url = base_url + "/stream_pcm?" + query_params;
    ESP_LOGI(TAG, "Querying music server (timeout=%dms): %s", timeout_ms, full_url.c_str());

    auto network = Board::GetInstance().GetNetwork();
    if (!network) {
        last_error_ = "Khong co ket noi mang";
        return false;
    }
    auto http = network->CreateHttp(0);
    if (!http) {
        last_error_ = "Khong tao duoc ket noi HTTP";
        return false;
    }

    http->SetTimeout(timeout_ms);
    http->SetHeader("User-Agent", "ESP32-MyMusicPlayer/1.0");
    http->SetHeader("Accept", "application/json");

    if (!http->Open("GET", full_url)) {
        ESP_LOGW(TAG, "Failed to connect to music server at '%s'", base_url.c_str());
        last_error_ = "Khong ket noi duoc toi music server";
        return false;
    }

    int status_code = http->GetStatusCode();
    if (status_code < 0) {
        ESP_LOGW(TAG, "Music server timed out for '%s'", full_url.c_str());
        http->Close();
        last_error_ = "Music server phan hoi qua thoi gian (timeout)";
        return false;
    }
    if (status_code != 200) {
        ESP_LOGW(TAG, "Music server returned HTTP %d for '%s'", status_code, full_url.c_str());
        http->Close();
        last_error_ =
            "Khong tim thay bai hat tren server (HTTP " + std::to_string(status_code) + ")";
        return false;
    }

    last_downloaded_data_ = http->ReadAll();
    http->Close();
    return HandleServerTrackResponse(last_downloaded_data_, base_url);
}

bool MyMusicPlayer::HandleServerTrackResponse(const std::string& response_body,
                                              const std::string& base_url) {
    if (response_body.empty()) {
        last_error_ = "Phan hoi tu music server bi rong";
        return false;
    }

    cJSON* response_json = cJSON_Parse(response_body.c_str());
    if (!response_json) {
        last_error_ = "JSON phan hoi tu music server khong hop le";
        return false;
    }

    bool started = false;
    cJSON* audio_url = cJSON_GetObjectItem(response_json, "audio_url");
    cJSON* resp_song = cJSON_GetObjectItem(response_json, "song_name");
    cJSON* resp_artist = cJSON_GetObjectItem(response_json, "artist_name");

    if (cJSON_IsString(resp_song) && resp_song->valuestring && strlen(resp_song->valuestring) > 0) {
        current_song_name_ = resp_song->valuestring;
    }
    if (cJSON_IsString(resp_artist) && resp_artist->valuestring &&
        strlen(resp_artist->valuestring) > 0) {
        current_artist_name_ = resp_artist->valuestring;
    }

    if (cJSON_IsString(audio_url) && audio_url->valuestring && strlen(audio_url->valuestring) > 0) {
        current_music_url_ = resolveMusicUrl(base_url, audio_url->valuestring);
        ESP_LOGI(TAG, "Resolved audio URL: %s", current_music_url_.c_str());

        UpdateMusicUI(true, current_song_name_, current_artist_name_);
        song_name_displayed_ = true;

        if (StartStreaming(current_music_url_)) {
            started = true;
        } else {
            UpdateMusicUI(false);
        }
    } else {
        last_error_ = "Server khong tra ve link audio_url";
    }

    cJSON_Delete(response_json);
    return started;
}

bool MyMusicPlayer::Download(const std::string& song_name, const std::string& artist_name) {
    return DownloadWithMode(song_name, artist_name, "auto");
}

bool MyMusicPlayer::DownloadWithMode(const std::string& song_name, const std::string& artist_name,
                                     const std::string& prefer) {
    ESP_LOGI(TAG, "Download song: '%s' by '%s' (prefer=%s)", song_name.c_str(), artist_name.c_str(),
             prefer.c_str());

    // Giải phóng luồng/TLS/buffer bài trước NGAY LẬP TỨC trước khi mở request mới
    StopActiveStreams(false);
    last_downloaded_data_.clear();
    last_error_.clear();
    current_song_name_ = song_name;
    current_artist_name_ = artist_name;

    std::string mode = prefer;
    std::transform(mode.begin(), mode.end(), mode.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    std::string base_params = "song=" + url_encode(song_name) +
                              "&artist=" + url_encode(artist_name) +
                              "&prefer_language=vietnamese&language_priority=vi,en,zh";

    std::string online_url = GetOnlineBaseUrl();
    std::string local_url = GetBaseUrl();

    if (mode == "local") {
        if (!local_url.empty()) {
            UpdateMusicUI(true, song_name, "Đang tìm ở server local...");
            if (QueryServerTrack(local_url, base_params + "&prefer=local_first", 20000)) {
                return true;
            }
        } else {
            last_error_ = "Chua cau hinh server local";
        }
        UpdateMusicUI(false);
        return false;
    }

    if (mode == "online") {
        std::string target_url = !online_url.empty() ? online_url : local_url;
        if (!target_url.empty()) {
            UpdateMusicUI(true, song_name, "Đang tìm trên server trực tuyến...");
            if (QueryServerTrack(target_url, base_params + "&prefer=online_first", 15000)) {
                return true;
            }
        }
        UpdateMusicUI(false);
        return false;
    }

    if (!online_url.empty() && online_url != local_url) {
        UpdateMusicUI(true, song_name, "Đang tìm trên server trực tuyến...");
        if (QueryServerTrack(online_url, base_params, 15000)) {
            return true;
        }
        ESP_LOGW(TAG, "Online server '%s' không có hoặc lỗi, chuyển sang server local '%s'",
                 online_url.c_str(), local_url.c_str());
    }

    if (!local_url.empty()) {
        UpdateMusicUI(true, song_name, "Đang tải từ server nhạc...");
        if (QueryServerTrack(local_url, base_params, 20000)) {
            return true;
        }
    }

    UpdateMusicUI(false);
    return false;
}

bool MyMusicPlayer::DownloadYoutube(const std::string& query, const std::string& artist_name) {
    ESP_LOGI(TAG, "Download YouTube: '%s' by '%s'", query.c_str(), artist_name.c_str());

    StopActiveStreams(false);
    last_downloaded_data_.clear();
    last_error_.clear();
    current_song_name_ = query;
    current_artist_name_ = artist_name;

    std::string query_params =
        "song=" + url_encode(query) + "&artist=" + url_encode(artist_name) +
        "&source=youtube&prefer_language=vietnamese&language_priority=vi,en,zh";

    std::string online_url = GetOnlineBaseUrl();
    std::string local_url = GetBaseUrl();

    if (!online_url.empty() && online_url != local_url) {
        UpdateMusicUI(true, query, "Đang tìm YouTube (trực tuyến)...");
        if (QueryServerTrack(online_url, query_params, 15000)) {
            return true;
        }
    }

    if (!local_url.empty()) {
        UpdateMusicUI(true, query, "Đang tìm kiếm YouTube...");
        if (QueryServerTrack(local_url, query_params, 20000)) {
            return true;
        }
    }

    return DownloadWithMode(query, artist_name, "auto");
}

void MyMusicPlayer::CloseActiveHttp() {
    std::shared_ptr<Http> http_to_close;
    {
        std::lock_guard<std::mutex> lock(http_mutex_);
        http_to_close = std::move(active_http_);
    }
    if (http_to_close) {
        http_to_close->Close();
    }
}

bool MyMusicPlayer::StopActiveStreams(bool restore_ui) {
    {
        std::lock_guard<std::mutex> lock(buffer_mutex_);
        is_downloading_ = false;
        is_playing_ = false;
        buffer_cv_.notify_all();
    }

    // Đóng HTTP stream đang mở để thoát http->Read() ngay lập tức khi nhấn nút BOOT
    CloseActiveHttp();

    if (download_thread_.joinable()) {
        download_thread_.join();
    }
    if (play_thread_.joinable()) {
        play_thread_.join();
    }

    ClearAudioBuffer();
    FreeRingBuffer();
    CleanupPcmResampler();
    CleanupMp3Decoder();
    InitializeMp3Decoder();

    if (restore_ui) {
        UpdateMusicUI(false);
        auto& app = Application::GetInstance();
        app.GetAudioService().ResetDecoder();
        if (app.GetDeviceState() == kDeviceStateIdle) {
            app.GetAudioService().EnableVoiceProcessing(false);
            app.GetAudioService().EnableWakeWordDetection(true);
        }
    }

    return true;
}

bool MyMusicPlayer::StartStreaming(const std::string& music_url) {
    if (music_url.empty()) {
        last_error_ = "Link nhac rong";
        return false;
    }

    // Dừng luồng cũ & giải phóng TLS/buffer mà không đóng UI màn hình phát nhạc
    StopActiveStreams(false);

    if (!AllocateRingBuffer()) {
        ESP_LOGE(TAG, "Failed to allocate ring buffer for streaming (free heap=%u, internal=%u)",
                 (unsigned)SystemInfo::GetFreeHeapSize(),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
        last_error_ = "Bo nho phat nhac (RAM/PSRAM) khong du de tao vung dem";
        UpdateMusicUI(false);
        return false;
    }

    // Chỉ bật UI nếu chưa hiển thị (tránh reset trạng thái UI khi Download() đã mở sẵn)
    if (!MyMusicUI::GetInstance().IsVisible()) {
        UpdateMusicUI(true, current_song_name_, current_artist_name_);
        song_name_displayed_ = true;
    }

    uint32_t stack_caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
#if defined(CONFIG_SPIRAM_ALLOW_STACK_EXTERNAL_MEMORY)
    if (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0) {
        stack_caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    }
#endif

    ESP_LOGI(TAG, "StartStreaming memory - int free=%u (max blk=%u), psram free=%u",
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));

    // 1. Tạo luồng Download với stack 8KB (ưu tiên PSRAM nếu cấu hình cho phép)
    esp_pthread_cfg_t cfg_dl = esp_pthread_get_default_config();
    cfg_dl.stack_size = 8192;
    cfg_dl.prio = 5;
    cfg_dl.thread_name = "music_download";
    cfg_dl.stack_alloc_caps = stack_caps;
    esp_pthread_set_cfg(&cfg_dl);

    is_downloading_ = true;
    download_thread_ = std::thread(&MyMusicPlayer::DownloadAudioStream, this, music_url);

    // 2. Tạo luồng Play với stack 12KB (buffer giải mã/PCM đều nằm trên PSRAM)
    esp_pthread_cfg_t cfg_play = esp_pthread_get_default_config();
    cfg_play.stack_size = 12288;
    cfg_play.prio = 5;
    cfg_play.thread_name = "music_play";
    cfg_play.stack_alloc_caps = stack_caps;
    esp_pthread_set_cfg(&cfg_play);

    is_playing_ = true;
    play_thread_ = std::thread(&MyMusicPlayer::PlayAudioStream, this);

    return true;
}

bool MyMusicPlayer::StopStreaming() {
    ESP_LOGI(TAG, "StopStreaming requested");
    return StopActiveStreams(true);
}

void MyMusicPlayer::DownloadAudioStream(const std::string& music_url) {
    auto finish_download = [this]() {
        std::lock_guard<std::mutex> lock(buffer_mutex_);
        is_downloading_ = false;
        buffer_cv_.notify_all();
    };

    if (music_url.empty() || music_url.find("http") != 0) {
        ESP_LOGE(TAG, "Invalid audio stream URL: %s", music_url.c_str());
        finish_download();
        return;
    }

    if (!is_downloading_ || !is_playing_) {
        finish_download();
        return;
    }

    auto network = Board::GetInstance().GetNetwork();
    if (!network) {
        finish_download();
        return;
    }
    std::shared_ptr<Http> http = network->CreateHttp(0);
    if (!http) {
        finish_download();
        return;
    }

    http->SetTimeout(12000);
    http->SetHeader("User-Agent", "ESP32-MyMusicPlayer/1.0");
    http->SetHeader("Accept", "*/*");
    http->SetHeader("Connection", "close");

    ESP_LOGI(TAG, "Connecting to audio stream: %s", music_url.c_str());
    if (!http->Open("GET", music_url)) {
        ESP_LOGE(TAG, "Failed to connect to audio stream: %s", music_url.c_str());
        finish_download();
        return;
    }

    {
        std::lock_guard<std::mutex> lock(http_mutex_);
        active_http_ = http;
    }

    if (!is_downloading_ || !is_playing_) {
        CloseActiveHttp();
        finish_download();
        return;
    }

    int status_code = http->GetStatusCode();
    if (status_code != 200 && status_code != 206) {
        ESP_LOGE(TAG, "Audio stream HTTP failed: %d (URL: %s)", status_code, music_url.c_str());
        CloseActiveHttp();
        finish_download();
        return;
    }

    ESP_LOGI(TAG, "Audio streaming connected successfully - Status: %d", status_code);

    // 4096 bytes > CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL (2048) -> cấp phát vào PSRAM
    constexpr size_t kNetReadSize = 4096;
    std::vector<uint8_t> read_buf(kNetReadSize);
    size_t total_downloaded = 0;
    int consecutive_errors = 0;

    while (is_downloading_ && is_playing_) {
        // Đợi cho tới khi Ring Buffer có chỗ trống TRƯỚC khi đọc socket;
        // tuyệt đối không đọc rồi vứt bỏ chunk khi đầy đệm.
        size_t free_space = 0;
        {
            std::unique_lock<std::mutex> lock(buffer_mutex_);
            buffer_cv_.wait(lock, [this] {
                return !is_downloading_ || !is_playing_ || !ring_buffer_ ||
                       buffer_size_.load() < ring_capacity_;
            });
            if (!is_downloading_ || !is_playing_ || !ring_buffer_) {
                break;
            }
            free_space = ring_capacity_ - buffer_size_.load();
        }

        size_t to_read = std::min(kNetReadSize, free_space);
        int bytes_read = http->Read(reinterpret_cast<char*>(read_buf.data()), to_read);
        if (bytes_read < 0) {
            consecutive_errors++;
            if (consecutive_errors >= 5) {
                ESP_LOGE(TAG, "Too many read errors, stopping download");
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(150));
            continue;
        }

        if (bytes_read == 0) {
            ESP_LOGI(TAG, "Audio stream download completed: %d bytes", (int)total_downloaded);
            break;
        }

        consecutive_errors = 0;

        {
            std::lock_guard<std::mutex> lock(buffer_mutex_);
            if (!is_downloading_ || !is_playing_ || !ring_buffer_) {
                break;
            }
            total_downloaded +=
                WriteRingBufferLocked(read_buf.data(), static_cast<size_t>(bytes_read));
            buffer_cv_.notify_one();
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }

    CloseActiveHttp();
    finish_download();
    ESP_LOGI(TAG, "Download thread exited - Total downloaded: %d bytes", (int)total_downloaded);
}

void MyMusicPlayer::PlayAudioStream() {
    current_play_time_ms_ = 0;
    last_frame_time_ms_ = 0;
    total_frames_decoded_ = 0;

    auto codec = Board::GetInstance().GetAudioCodec();
    if (!codec) {
        ESP_LOGE(TAG, "Audio codec unavailable");
        std::lock_guard<std::mutex> lock(buffer_mutex_);
        is_playing_ = false;
        is_downloading_ = false;
        buffer_cv_.notify_all();
        return;
    }
    if (!codec->output_enabled()) {
        codec->EnableOutput(true);
    }

    if (!mp3_decoder_initialized_) {
        InitializeMp3Decoder();
    }

    auto& app = Application::GetInstance();
    app.GetAudioService().EnableWakeWordDetection(false);
    app.GetAudioService().EnableVoiceProcessing(false);
    // Dọn sạch hàng đợi Opus/PCM TTS cũ trước khi đẩy nhạc vào AudioService
    app.GetAudioService().ResetDecoder();

    // Đẩy thao tác thay đổi DeviceState lên main task và tắt lại wake word ngay trong cùng lambda
    app.Schedule([this, &app]() {
        if (!is_playing_.load()) {
            return;
        }
        if (app.GetDeviceState() == kDeviceStateSpeaking) {
            app.AbortSpeaking(kAbortReasonNone);
        }
        if (app.GetDeviceState() != kDeviceStateIdle) {
            app.SetDeviceState(kDeviceStateIdle);
        }
        app.GetAudioService().EnableWakeWordDetection(false);
        app.GetAudioService().EnableVoiceProcessing(false);
    });

    size_t min_start_bytes = std::min<size_t>(MUSIC_MIN_BUFFER_SIZE, ring_capacity_);
    {
        std::unique_lock<std::mutex> lock(buffer_mutex_);
        buffer_cv_.wait(lock, [this, min_start_bytes] {
            return !is_playing_ || buffer_size_.load() >= min_start_bytes || !is_downloading_;
        });
    }

    ESP_LOGI(TAG, "Starting playback, initial buffer: %d bytes (capacity: %d), int free=%u",
             (int)buffer_size_.load(), (int)ring_capacity_,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));

    constexpr size_t kMp3InputBufSize = 8192;
    uint8_t* mp3_input_buffer =
        (uint8_t*)heap_caps_malloc(kMp3InputBufSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!mp3_input_buffer) {
        mp3_input_buffer = (uint8_t*)malloc(kMp3InputBufSize);
    }

    int16_t* pcm_buffer =
        (int16_t*)heap_caps_malloc(2304 * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!pcm_buffer) {
        pcm_buffer = (int16_t*)malloc(2304 * sizeof(int16_t));
    }

    constexpr size_t kPsramPcmBatchReserve = 2304;  // 4608 bytes > 2048 -> luôn nằm trên PSRAM
    constexpr size_t kPlaybackBatchSamples =
        1152;  // 48ms @ 24kHz -> NoAudioCodec::Write cũng dùng PSRAM
    std::vector<int16_t> pending_pcm;
    pending_pcm.reserve(kPsramPcmBatchReserve);

    int bytes_left = 0;
    uint8_t* read_ptr = mp3_input_buffer;
    int64_t last_ui_sec = -1;

    auto read_ring = [this](uint8_t* dst, size_t max_len) -> size_t {
        std::unique_lock<std::mutex> lock(buffer_mutex_);
        if (buffer_size_.load() == 0) {
            if (!is_downloading_ || !is_playing_) {
                return 0;
            }
            buffer_cv_.wait(lock, [this] {
                return !is_playing_ || buffer_size_.load() > 0 || !is_downloading_;
            });
            if (!is_playing_ || buffer_size_.load() == 0) {
                return 0;
            }
        }
        size_t got = ReadRingBufferLocked(dst, max_len);
        if (got > 0) {
            buffer_cv_.notify_one();
        }
        return got;
    };

    auto refill_buffer = [&](size_t target_bytes) -> bool {
        if (!mp3_input_buffer) {
            return false;
        }
        if (bytes_left < 0) {
            bytes_left = 0;
        }
        if (bytes_left > 0 && read_ptr != mp3_input_buffer) {
            memmove(mp3_input_buffer, read_ptr, bytes_left);
        }
        read_ptr = mp3_input_buffer;

        while (is_playing_ && static_cast<size_t>(bytes_left) < target_bytes &&
               static_cast<size_t>(bytes_left) < kMp3InputBufSize) {
            size_t space = kMp3InputBufSize - static_cast<size_t>(bytes_left);
            size_t got = read_ring(mp3_input_buffer + bytes_left, space);
            if (got == 0) {
                break;
            }
            bytes_left += static_cast<int>(got);
        }
        return bytes_left > 0;
    };

    if (mp3_input_buffer && pcm_buffer && is_playing_) {
        // Bỏ qua toàn bộ thẻ ID3v2 ở đầu stream (hỗ trợ tag lớn chứa ảnh bìa > 8KB)
        while (is_playing_) {
            if (!refill_buffer(10) || bytes_left < 10) {
                break;
            }
            size_t id3_total = SkipId3Tag(read_ptr, static_cast<size_t>(bytes_left));
            if (id3_total == 0) {
                break;
            }
            ESP_LOGI(TAG, "Skipping ID3v2 tag: %zu bytes", id3_total);
            size_t remaining_to_skip = id3_total;
            while (remaining_to_skip > 0 && is_playing_) {
                if (bytes_left > 0) {
                    size_t drop = std::min(remaining_to_skip, static_cast<size_t>(bytes_left));
                    read_ptr += drop;
                    bytes_left -= static_cast<int>(drop);
                    remaining_to_skip -= drop;
                }
                if (remaining_to_skip > 0) {
                    size_t want = std::min(remaining_to_skip, kMp3InputBufSize);
                    size_t got = read_ring(mp3_input_buffer, want);
                    if (got == 0) {
                        remaining_to_skip = 0;
                        break;
                    }
                    remaining_to_skip -= got;
                    read_ptr = mp3_input_buffer;
                    bytes_left = 0;
                }
            }
        }

        while (is_playing_) {
            if (!song_name_displayed_ && !current_song_name_.empty()) {
                UpdateMusicUI(true, current_song_name_, current_artist_name_);
                song_name_displayed_ = true;
            }

            if (bytes_left < 4096) {
                if (!refill_buffer(4096) && bytes_left == 0) {
                    break;
                }
            }
            if (bytes_left <= 0) {
                break;
            }

            int sync_offset = MP3FindSyncWord(read_ptr, bytes_left);
            if (sync_offset < 0) {
                // Giữ lại byte 0xFF cuối buffer phòng trường hợp sync word bị cắt đôi
                if (bytes_left > 1 && read_ptr[bytes_left - 1] == 0xFF) {
                    read_ptr += (bytes_left - 1);
                    bytes_left = 1;
                    if (!refill_buffer(4096) || bytes_left <= 1) {
                        bytes_left = 0;
                        break;
                    }
                    continue;
                }
                bytes_left = 0;
                continue;
            }
            if (sync_offset > 0) {
                read_ptr += sync_offset;
                bytes_left -= sync_offset;
            }

            uint8_t* frame_start = read_ptr;
            int frame_bytes_left = bytes_left;
            int decode_res = MP3Decode(mp3_decoder_, &read_ptr, &bytes_left, pcm_buffer, 0);
            if (decode_res == ERR_MP3_NONE) {
                MP3GetLastFrameInfo(mp3_decoder_, &mp3_frame_info_);
                total_frames_decoded_++;

                if (mp3_frame_info_.samprate == 0 || mp3_frame_info_.nChans == 0) {
                    continue;
                }

                int frame_ms = (mp3_frame_info_.outputSamps * 1000) /
                               (mp3_frame_info_.samprate * mp3_frame_info_.nChans);
                current_play_time_ms_ += frame_ms;

                int64_t current_sec = current_play_time_ms_ / 1000;
                if (current_sec != last_ui_sec) {
                    last_ui_sec = current_sec;
                    MyMusicUI::GetInstance().UpdatePlaybackProgress(current_play_time_ms_);
                }

                if (mp3_frame_info_.outputSamps > 0) {
                    size_t mono_samples = static_cast<size_t>(mp3_frame_info_.outputSamps);
                    if (mp3_frame_info_.nChans == 2) {
                        mono_samples /= 2;
                        for (size_t i = 0; i < mono_samples; ++i) {
                            pcm_buffer[i] =
                                static_cast<int16_t>((static_cast<int32_t>(pcm_buffer[i * 2]) +
                                                      static_cast<int32_t>(pcm_buffer[i * 2 + 1])) /
                                                     2);
                        }
                    }

                    if (AppendResampledPcm(pcm_buffer, mono_samples, mp3_frame_info_.samprate,
                                           pending_pcm) &&
                        pending_pcm.size() >= kPlaybackBatchSamples) {
                        app.GetAudioService().PushPcmToPlaybackQueue(std::move(pending_pcm));
                        pending_pcm.clear();
                        pending_pcm.reserve(kPsramPcmBatchReserve);
                    }
                }
            } else if (decode_res == ERR_MP3_INDATA_UNDERFLOW) {
                // Khôi phục vị trí đầu frame vì MP3Decode đã dịch con trỏ qua header
                read_ptr = frame_start;
                bytes_left = frame_bytes_left;
                int prev_bytes = bytes_left;
                refill_buffer(kMp3InputBufSize);
                if (bytes_left == prev_bytes) {
                    if (bytes_left > 1) {
                        read_ptr++;
                        bytes_left--;
                    } else {
                        bytes_left = 0;
                        break;
                    }
                }
            } else if (decode_res == ERR_MP3_MAINDATA_UNDERFLOW) {
                continue;
            } else {
                // Frame hỏng hoặc sync word giả: nhích đúng 1 byte từ frame_start
                read_ptr = frame_start + 1;
                bytes_left = frame_bytes_left - 1;
            }
        }
    } else {
        ESP_LOGE(TAG, "Failed to allocate MP3/PCM decode buffers");
    }

    if (mp3_input_buffer)
        heap_caps_free(mp3_input_buffer);
    if (pcm_buffer)
        heap_caps_free(pcm_buffer);

    bool stopped_by_user = !is_playing_.load();
    if (!stopped_by_user && !pending_pcm.empty()) {
        app.GetAudioService().PushPcmToPlaybackQueue(std::move(pending_pcm));
    }
    pending_pcm.clear();

    {
        std::lock_guard<std::mutex> lock(buffer_mutex_);
        is_playing_ = false;
        is_downloading_ = false;
        buffer_cv_.notify_all();
    }
    CleanupPcmResampler();
    ClearAudioBuffer();

    // Chỉ chờ I2S phát hết nếu có dữ liệu hợp lệ và không bị dừng chủ động
    if (total_frames_decoded_ > 0 && !stopped_by_user) {
        int drain_wait_ms = 0;
        while (!app.GetAudioService().IsPlaybackIdle() && drain_wait_ms < 5000) {
            vTaskDelay(pdMS_TO_TICKS(100));
            drain_wait_ms += 100;
            int64_t drain_sec = (current_play_time_ms_ + drain_wait_ms) / 1000;
            if (drain_sec != last_ui_sec) {
                last_ui_sec = drain_sec;
                MyMusicUI::GetInstance().UpdatePlaybackProgress(current_play_time_ms_ +
                                                                drain_wait_ms);
            }
        }
    }

    if (!stopped_by_user) {
        int decoded_frames = total_frames_decoded_;
        if (decoded_frames == 0) {
            ESP_LOGE(TAG, "Playback failed: 0 valid MP3 frames decoded (URL: %s)",
                     current_music_url_.c_str());
        }
        app.Schedule([this, &app, decoded_frames]() {
            if (is_playing_.load()) {
                return;
            }
            UpdateMusicUI(false);
            if (decoded_frames == 0) {
                auto display = Board::GetInstance().GetDisplay();
                if (display) {
                    display->ShowNotification(
                        "Lỗi phát nhạc: tệp không phải MP3 hợp lệ hoặc lỗi tải", 4000);
                }
            }
            app.OnMusicFinished();
        });
    }

    ESP_LOGI(TAG, "Playback finished - Total frames decoded: %d", total_frames_decoded_);
}

bool MyMusicPlayer::AllocateRingBuffer() {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    ring_read_pos_ = 0;
    ring_write_pos_ = 0;
    buffer_size_.store(0);
    if (ring_buffer_) {
        return true;
    }

    size_t cap = MUSIC_MAX_BUFFER_SIZE;
    uint8_t* ptr =
        static_cast<uint8_t*>(heap_caps_malloc(cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!ptr) {
        cap = 64 * 1024;
        ptr = static_cast<uint8_t*>(malloc(cap));
    }
    if (!ptr) {
        ring_capacity_ = 0;
        return false;
    }
    ring_buffer_ = ptr;
    ring_capacity_ = cap;
    return true;
}

void MyMusicPlayer::FreeRingBuffer() {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    if (ring_buffer_) {
        heap_caps_free(ring_buffer_);
        ring_buffer_ = nullptr;
    }
    ring_capacity_ = 0;
    ring_read_pos_ = 0;
    ring_write_pos_ = 0;
    buffer_size_.store(0);
}

size_t MyMusicPlayer::WriteRingBufferLocked(const uint8_t* data, size_t len) {
    if (!ring_buffer_ || ring_capacity_ == 0 || len == 0) {
        return 0;
    }
    size_t cur_size = buffer_size_.load();
    size_t avail = (ring_capacity_ > cur_size) ? (ring_capacity_ - cur_size) : 0;
    size_t to_write = std::min(len, avail);
    if (to_write == 0) {
        return 0;
    }
    size_t first = std::min(to_write, ring_capacity_ - ring_write_pos_);
    memcpy(ring_buffer_ + ring_write_pos_, data, first);
    if (to_write > first) {
        memcpy(ring_buffer_, data + first, to_write - first);
    }
    ring_write_pos_ = (ring_write_pos_ + to_write) % ring_capacity_;
    buffer_size_.store(cur_size + to_write);
    return to_write;
}

size_t MyMusicPlayer::ReadRingBufferLocked(uint8_t* dst, size_t max_len) {
    if (!ring_buffer_ || ring_capacity_ == 0 || max_len == 0) {
        return 0;
    }
    size_t cur_size = buffer_size_.load();
    size_t to_read = std::min(max_len, cur_size);
    if (to_read == 0) {
        return 0;
    }
    size_t first = std::min(to_read, ring_capacity_ - ring_read_pos_);
    memcpy(dst, ring_buffer_ + ring_read_pos_, first);
    if (to_read > first) {
        memcpy(dst + first, ring_buffer_, to_read - first);
    }
    ring_read_pos_ = (ring_read_pos_ + to_read) % ring_capacity_;
    buffer_size_.store(cur_size - to_read);
    return to_read;
}

void MyMusicPlayer::ClearAudioBuffer() {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    ring_read_pos_ = 0;
    ring_write_pos_ = 0;
    buffer_size_.store(0);
}

bool MyMusicPlayer::InitializeMp3Decoder() {
    if (mp3_decoder_initialized_)
        return true;
    mp3_decoder_ = MP3InitDecoder();
    if (!mp3_decoder_) {
        ESP_LOGE(TAG, "Failed to initialize Helix MP3 decoder");
        return false;
    }
    mp3_decoder_initialized_ = true;
    return true;
}

void MyMusicPlayer::CleanupMp3Decoder() {
    if (mp3_decoder_) {
        MP3FreeDecoder(mp3_decoder_);
        mp3_decoder_ = nullptr;
    }
    mp3_decoder_initialized_ = false;
}

bool MyMusicPlayer::AppendResampledPcm(int16_t* pcm_data, size_t samples, int source_sample_rate,
                                       std::vector<int16_t>& out_pcm) {
    if (!pcm_data || samples == 0) {
        return true;
    }
    auto codec = Board::GetInstance().GetAudioCodec();
    if (!codec || source_sample_rate <= 0 || codec->output_sample_rate() <= 0) {
        return false;
    }

    const int target_sample_rate = codec->output_sample_rate();
    if (source_sample_rate == target_sample_rate) {
        CleanupPcmResampler();
        out_pcm.insert(out_pcm.end(), pcm_data, pcm_data + samples);
        return true;
    }

    if (!pcm_resampler_ || pcm_resampler_source_rate_ != source_sample_rate ||
        pcm_resampler_target_rate_ != target_sample_rate) {
        CleanupPcmResampler();

        esp_ae_rate_cvt_cfg_t config = {
            .src_rate = static_cast<uint32_t>(source_sample_rate),
            .dest_rate = static_cast<uint32_t>(target_sample_rate),
            .channel = ESP_AUDIO_MONO,
            .bits_per_sample = ESP_AUDIO_BIT16,
            .complexity = 2,
            .perf_type = ESP_AE_RATE_CVT_PERF_TYPE_SPEED,
        };
        auto ret = esp_ae_rate_cvt_open(&config, &pcm_resampler_);
        if (!pcm_resampler_) {
            ESP_LOGE(TAG, "Failed to open PCM resampler: %d", ret);
            return false;
        }
        pcm_resampler_source_rate_ = source_sample_rate;
        pcm_resampler_target_rate_ = target_sample_rate;
    }

    uint32_t max_out = 0;
    auto ret = esp_ae_rate_cvt_get_max_out_sample_num(pcm_resampler_, samples, &max_out);
    if (ret != ESP_AE_ERR_OK || max_out == 0)
        return false;

    // Giữ scratch buffer tối thiểu 2048 mẫu (4096 bytes > 2048) để luôn nằm trên PSRAM
    const size_t min_psram_scratch = std::max<size_t>(max_out, 2048);
    if (resample_scratch_.capacity() < min_psram_scratch) {
        resample_scratch_.reserve(min_psram_scratch);
    }
    resample_scratch_.resize(max_out);

    uint32_t actual_out = max_out;
    ret = esp_ae_rate_cvt_process(
        pcm_resampler_, reinterpret_cast<esp_ae_sample_t*>(pcm_data), samples,
        reinterpret_cast<esp_ae_sample_t*>(resample_scratch_.data()), &actual_out);
    if (ret != ESP_AE_ERR_OK)
        return false;

    out_pcm.insert(out_pcm.end(), resample_scratch_.begin(),
                   resample_scratch_.begin() + actual_out);
    return true;
}

void MyMusicPlayer::CleanupPcmResampler() {
    if (pcm_resampler_) {
        esp_ae_rate_cvt_close(pcm_resampler_);
        pcm_resampler_ = nullptr;
    }
    pcm_resampler_source_rate_ = 0;
    pcm_resampler_target_rate_ = 0;
    std::vector<int16_t>().swap(resample_scratch_);
}

size_t MyMusicPlayer::SkipId3Tag(const uint8_t* data, size_t length) {
    if (length < 10)
        return 0;
    if (data[0] == 'I' && data[1] == 'D' && data[2] == '3' && data[3] < 0xFF && data[4] < 0xFF &&
        (data[6] & 0x80) == 0 && (data[7] & 0x80) == 0 && (data[8] & 0x80) == 0 &&
        (data[9] & 0x80) == 0) {
        size_t tag_size = (static_cast<size_t>(data[6] & 0x7F) << 21) |
                          (static_cast<size_t>(data[7] & 0x7F) << 14) |
                          (static_cast<size_t>(data[8] & 0x7F) << 7) |
                          static_cast<size_t>(data[9] & 0x7F);
        size_t footer_size = (data[5] & 0x10) ? 10 : 0;
        return 10 + tag_size + footer_size;
    }
    return 0;
}
