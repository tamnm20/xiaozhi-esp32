#ifndef MY_MUSIC_PLAYER_H
#define MY_MUSIC_PLAYER_H

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "boards/common/music.h"
#include "esp_ae_rate_cvt.h"

class Http;

// Helix MP3 Decoder
extern "C" {
#include "mp3dec.h"
}

// Cấu hình URL mặc định của Dedicated Music Server (chạy trên máy tính LAN)
#ifndef DEFAULT_MUSIC_SERVER_URL
#define DEFAULT_MUSIC_SERVER_URL "http://192.168.165.89:5005"
#endif

// Cấu hình URL mặc định của Music Server trực tuyến tùy chọn (ưu tiên thử trước, rỗng = bỏ qua)
#ifndef DEFAULT_ONLINE_MUSIC_SERVER_URL
#define DEFAULT_ONLINE_MUSIC_SERVER_URL "https://xiaozhi-music-server-l95h.onrender.com"
#endif

// Cấu hình kích thước buffer trong PSRAM
#define MUSIC_MAX_BUFFER_SIZE (128 * 1024)
#define MUSIC_MIN_BUFFER_SIZE (16 * 1024)

struct MyAudioChunk {
    uint8_t* data;
    size_t size;

    MyAudioChunk() : data(nullptr), size(0) {}
    MyAudioChunk(uint8_t* d, size_t s) : data(d), size(s) {}
};

class MyMusicPlayer : public Music {
public:
    enum DisplayMode { DISPLAY_MODE_SPECTRUM = 0, DISPLAY_MODE_LYRICS = 1 };

    MyMusicPlayer();
    virtual ~MyMusicPlayer();

    // Các hàm giao tiếp chính
    virtual bool Download(const std::string& song_name,
                          const std::string& artist_name = "") override;
    virtual bool DownloadWithMode(const std::string& song_name, const std::string& artist_name = "",
                                  const std::string& prefer = "auto") override;
    virtual bool DownloadYoutube(const std::string& query,
                                 const std::string& artist_name = "") override;
    virtual std::string GetDownloadResult() override { return last_downloaded_data_; }
    virtual std::string GetLastError() const override { return last_error_; }
    virtual bool StartStreaming(const std::string& music_url) override;
    virtual bool StopStreaming() override;

    virtual size_t GetBufferSize() const override { return buffer_size_; }
    virtual bool IsDownloading() const override { return is_downloading_; }
    virtual bool IsPlaying() const override { return is_playing_.load(); }
    virtual int16_t* GetAudioData() override { return nullptr; }

    virtual void SetServerUrl(const std::string& url) override;
    virtual std::string GetServerUrl() const override;
    virtual void SetOnlineServerUrl(const std::string& url) override;
    virtual std::string GetOnlineServerUrl() const override;

    void SetDisplayMode(DisplayMode mode);
    DisplayMode GetDisplayMode() const { return display_mode_; }

    void UpdateMusicUI(bool is_playing, const std::string& song_name = "",
                       const std::string& artist_name = "");

private:
    std::string last_downloaded_data_;
    std::string last_error_;
    std::string current_music_url_;
    std::string current_song_name_;
    std::string current_artist_name_;
    bool song_name_displayed_;

    std::atomic<DisplayMode> display_mode_;
    std::atomic<bool> is_playing_;
    std::atomic<bool> is_downloading_;
    std::thread play_thread_;
    std::thread download_thread_;
    int64_t current_play_time_ms_;
    int64_t last_frame_time_ms_;
    int total_frames_decoded_;

    // Bộ đệm vòng âm thanh cố định trong PSRAM (tránh phân mảnh heap và không vứt gói)
    uint8_t* ring_buffer_;
    size_t ring_capacity_;
    size_t ring_read_pos_;
    size_t ring_write_pos_;
    std::mutex buffer_mutex_;
    std::condition_variable buffer_cv_;
    std::atomic<size_t> buffer_size_;
    std::mutex http_mutex_;
    std::shared_ptr<Http> active_http_;

    // MP3 Decoder
    HMP3Decoder mp3_decoder_;
    MP3FrameInfo mp3_frame_info_;
    bool mp3_decoder_initialized_;

    // Resampler (dùng lại buffer trong PSRAM để tránh cấp phát SRAM nội mỗi frame)
    void* pcm_resampler_;
    int pcm_resampler_source_rate_;
    int pcm_resampler_target_rate_;
    std::vector<int16_t> resample_scratch_;

    // Phương thức nội bộ
    bool StopActiveStreams(bool restore_ui);
    void CloseActiveHttp();
    bool HandleServerTrackResponse(const std::string& response_body, const std::string& base_url);
    void DownloadAudioStream(const std::string& music_url);
    void PlayAudioStream();
    void ClearAudioBuffer();
    bool AllocateRingBuffer();
    void FreeRingBuffer();
    size_t WriteRingBufferLocked(const uint8_t* data, size_t len);
    size_t ReadRingBufferLocked(uint8_t* dst, size_t max_len);
    bool InitializeMp3Decoder();
    void CleanupMp3Decoder();
    bool AppendResampledPcm(int16_t* pcm_data, size_t samples, int source_sample_rate,
                            std::vector<int16_t>& out_pcm);
    void CleanupPcmResampler();
    size_t SkipId3Tag(const uint8_t* data, size_t length);
    std::string GetBaseUrl() const;
    std::string GetOnlineBaseUrl() const;
    bool QueryServerTrack(const std::string& base_url, const std::string& query_params,
                          int timeout_ms = 12000);
};

// Định nghĩa alias Esp32Music để tương thích ngược 100% với toàn bộ codebase
using Esp32Music = MyMusicPlayer;

#endif  // MY_MUSIC_PLAYER_H
