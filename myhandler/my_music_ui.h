#ifndef MY_MUSIC_UI_H
#define MY_MUSIC_UI_H

#include <lvgl.h>
#include <cstdint>
#include <string>

class MyMusicUI {
public:
    static MyMusicUI& GetInstance();

    void Show(const std::string& song_name, const std::string& artist_name = "");
    void Hide();
    void UpdateLyrics(const std::string&) {}
    void UpdatePlaybackProgress(int64_t current_time_ms);
    void UpdateSpectrum(const int16_t*, size_t) {}
    bool IsVisible() const { return is_visible_; }

private:
    MyMusicUI();
    ~MyMusicUI();
    MyMusicUI(const MyMusicUI&) = delete;
    MyMusicUI& operator=(const MyMusicUI&) = delete;

    void CreateWidgets();
    void ResetWidgetPointers();

    bool is_initialized_ = false;
    bool is_visible_ = false;

    lv_obj_t* music_screen_ = nullptr;
    lv_obj_t* default_screen_ = nullptr;

    // Header & Badge
    lv_obj_t* top_box_ = nullptr;
    lv_obj_t* header_label_ = nullptr;
    lv_obj_t* format_badge_ = nullptr;
    lv_obj_t* format_label_ = nullptr;

    // Đĩa than Vinyl trang trí tĩnh
    lv_obj_t* disc_outer_ = nullptr;
    lv_obj_t* disc_middle_ = nullptr;
    lv_obj_t* disc_inner_ = nullptr;
    lv_obj_t* disc_icon_ = nullptr;

    // Dải 9 cột sóng âm trang trí tĩnh (không vẽ lại 10Hz để tiết kiệm CPU & SRAM)
    static constexpr int kNumBars = 9;
    lv_obj_t* spectrum_container_ = nullptr;
    lv_obj_t* spectrum_bars_[kNumBars] = {nullptr};

    // Thông tin bài hát
    lv_obj_t* meta_box_ = nullptr;
    lv_obj_t* title_label_ = nullptr;
    lv_obj_t* artist_label_ = nullptr;

    // Thanh tiến trình & thời gian (chỉ phần này cập nhật 1s/lần khi stream)
    lv_obj_t* prog_box_ = nullptr;
    lv_obj_t* progress_bar_ = nullptr;
    lv_obj_t* time_row_ = nullptr;
    lv_obj_t* time_elapsed_label_ = nullptr;
    lv_obj_t* audio_quality_label_ = nullptr;
    lv_obj_t* time_status_label_ = nullptr;

    int last_sec_ = -1;
};

#endif  // MY_MUSIC_UI_H
