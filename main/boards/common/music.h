#ifndef MUSIC_H
#define MUSIC_H

#include <stdint.h>
#include <string>

class Music {
public:
    virtual ~Music() = default;  // 添加虚析构函数
    
    virtual bool Download(const std::string& song_name, const std::string& artist_name = "") = 0;
    virtual bool DownloadWithMode(const std::string& song_name, const std::string& artist_name = "",
                                  const std::string& prefer = "auto") {
        return Download(song_name, artist_name);
    }
    virtual bool DownloadYoutube(const std::string& query, const std::string& artist_name = "") {
        return Download(query, artist_name);
    }
    virtual std::string GetDownloadResult() = 0;
    virtual std::string GetLastError() const { return ""; }
    
    // 新增流式播放相关方法
    virtual bool StartStreaming(const std::string& music_url) = 0;
    virtual bool StopStreaming() = 0;  // 停止流式播放
    virtual size_t GetBufferSize() const = 0;
    virtual bool IsDownloading() const = 0;
    virtual bool IsPlaying() const { return false; }
    virtual int16_t* GetAudioData() = 0;

    virtual void SetServerUrl(const std::string& url) {}
    virtual std::string GetServerUrl() const { return ""; }
    virtual void SetOnlineServerUrl(const std::string& url) {}
    virtual std::string GetOnlineServerUrl() const { return ""; }
};

#endif // MUSIC_H 