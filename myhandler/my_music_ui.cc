#include "my_music_ui.h"

#include <esp_log.h>
#include <cstdio>

#include "boards/common/board.h"
#include "display/display.h"
#include "display/lvgl_display/lvgl_theme.h"

static const char* TAG = "MyMusicUI";

MyMusicUI& MyMusicUI::GetInstance() {
    static MyMusicUI instance;
    return instance;
}

MyMusicUI::MyMusicUI() {}

MyMusicUI::~MyMusicUI() {}

void MyMusicUI::ResetWidgetPointers() {
    music_screen_ = nullptr;
    top_box_ = nullptr;
    header_label_ = nullptr;
    format_badge_ = nullptr;
    format_label_ = nullptr;
    disc_outer_ = nullptr;
    disc_middle_ = nullptr;
    disc_inner_ = nullptr;
    disc_icon_ = nullptr;
    spectrum_container_ = nullptr;
    for (int i = 0; i < kNumBars; ++i) {
        spectrum_bars_[i] = nullptr;
    }
    meta_box_ = nullptr;
    title_label_ = nullptr;
    artist_label_ = nullptr;
    prog_box_ = nullptr;
    progress_bar_ = nullptr;
    time_row_ = nullptr;
    time_elapsed_label_ = nullptr;
    audio_quality_label_ = nullptr;
    time_status_label_ = nullptr;
    is_initialized_ = false;
}

void MyMusicUI::CreateWidgets() {
    auto display = Board::GetInstance().GetDisplay();
    if (!display || !display->IsSetupUICalled())
        return;

    if (music_screen_ && lv_obj_is_valid(music_screen_)) {
        return;
    }

    lv_obj_t* cur_scr = lv_screen_active();
    if (cur_scr != nullptr) {
        default_screen_ = cur_scr;
    }

    int screen_w = display->width();
    int screen_h = display->height();
    if (screen_w <= 0)
        screen_w = 240;
    if (screen_h <= 0)
        screen_h = 320;

    bool is_portrait = (screen_h >= screen_w);

    // ==========================================
    // ROOT SCREEN: Nền Dark Obsidian như bản trước (không Lyrics, không anim cuộn)
    // ==========================================
    music_screen_ = lv_obj_create(NULL);
    lv_obj_set_size(music_screen_, screen_w, screen_h);
    lv_obj_set_style_radius(music_screen_, 0, 0);
    lv_obj_set_style_border_width(music_screen_, 0, 0);
    lv_obj_set_style_bg_color(music_screen_, lv_color_hex(0x080B12), 0);
    lv_obj_set_style_bg_opa(music_screen_, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(music_screen_, is_portrait ? 10 : 6, 0);
    lv_obj_set_style_pad_row(music_screen_, is_portrait ? 8 : 4, 0);
    lv_obj_set_flex_flow(music_screen_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(music_screen_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(music_screen_, LV_OBJ_FLAG_SCROLLABLE);

    auto lvgl_theme = static_cast<LvglTheme*>(display->GetTheme());
    if (lvgl_theme && lvgl_theme->text_font()) {
        const lv_font_t* font = lvgl_theme->text_font()->font();
        if (font) {
            lv_obj_set_style_text_font(music_screen_, font, 0);
        }
    }

    // ==========================================
    // 1. HEADER BAR: Tiêu đề & Badge Hi-Fi Audio
    // ==========================================
    top_box_ = lv_obj_create(music_screen_);
    lv_obj_set_size(top_box_, LV_PCT(100), is_portrait ? 22 : 18);
    lv_obj_set_style_bg_opa(top_box_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(top_box_, 0, 0);
    lv_obj_set_style_pad_all(top_box_, 0, 0);
    lv_obj_set_flex_flow(top_box_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top_box_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(top_box_, LV_OBJ_FLAG_SCROLLABLE);

    header_label_ = lv_label_create(top_box_);
    lv_label_set_text(header_label_, "♫ NOW PLAYING");
    lv_obj_set_style_text_color(header_label_, lv_color_hex(0x38BDF8), 0);
    lv_obj_set_style_text_align(header_label_, LV_TEXT_ALIGN_LEFT, 0);

    format_badge_ = lv_obj_create(top_box_);
    lv_obj_set_size(format_badge_, 48, 18);
    lv_obj_set_style_radius(format_badge_, 9, 0);
    lv_obj_set_style_bg_color(format_badge_, lv_color_hex(0x131D2E), 0);
    lv_obj_set_style_border_width(format_badge_, 1, 0);
    lv_obj_set_style_border_color(format_badge_, lv_color_hex(0x0284C7), 0);
    lv_obj_set_style_pad_all(format_badge_, 0, 0);
    lv_obj_clear_flag(format_badge_, LV_OBJ_FLAG_SCROLLABLE);

    format_label_ = lv_label_create(format_badge_);
    lv_label_set_text(format_label_, "Hi-Fi");
    lv_obj_set_style_text_color(format_label_, lv_color_hex(0x38BDF8), 0);
    lv_obj_center(format_label_);

    // ==========================================
    // 2. VINYL RECORD: Đĩa than cổ điển phát sáng
    // ==========================================
    int disc_size = is_portrait ? 88 : 58;
    disc_outer_ = lv_obj_create(music_screen_);
    lv_obj_set_size(disc_outer_, disc_size, disc_size);
    lv_obj_set_style_radius(disc_outer_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(disc_outer_, lv_color_hex(0x111827), 0);
    lv_obj_set_style_border_width(disc_outer_, 2, 0);
    lv_obj_set_style_border_color(disc_outer_, lv_color_hex(0x06B6D4), 0);
    lv_obj_set_style_pad_all(disc_outer_, 0, 0);
    lv_obj_clear_flag(disc_outer_, LV_OBJ_FLAG_SCROLLABLE);

    int middle_size = (disc_size * 65) / 100;
    disc_middle_ = lv_obj_create(disc_outer_);
    lv_obj_set_size(disc_middle_, middle_size, middle_size);
    lv_obj_set_style_radius(disc_middle_, LV_RADIUS_CIRCLE, 0);
    lv_obj_align(disc_middle_, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(disc_middle_, lv_color_hex(0x162032), 0);
    lv_obj_set_style_border_width(disc_middle_, 1, 0);
    lv_obj_set_style_border_color(disc_middle_, lv_color_hex(0x2A374E), 0);
    lv_obj_clear_flag(disc_middle_, LV_OBJ_FLAG_SCROLLABLE);

    int inner_size = (disc_size * 35) / 100;
    disc_inner_ = lv_obj_create(disc_middle_);
    lv_obj_set_size(disc_inner_, inner_size, inner_size);
    lv_obj_set_style_radius(disc_inner_, LV_RADIUS_CIRCLE, 0);
    lv_obj_align(disc_inner_, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(disc_inner_, lv_color_hex(0x0B0F19), 0);
    lv_obj_set_style_border_width(disc_inner_, 2, 0);
    lv_obj_set_style_border_color(disc_inner_, lv_color_hex(0xF59E0B), 0);
    lv_obj_clear_flag(disc_inner_, LV_OBJ_FLAG_SCROLLABLE);

    disc_icon_ = lv_label_create(disc_inner_);
    lv_label_set_text(disc_icon_, "♫");
    lv_obj_center(disc_icon_);
    lv_obj_set_style_text_color(disc_icon_, lv_color_hex(0xFBBF24), 0);

    // ==========================================
    // 3. 9-BAND EQUALIZER: Họa tiết sóng âm tĩnh cân đối
    // ==========================================
    spectrum_container_ = lv_obj_create(music_screen_);
    lv_obj_set_size(spectrum_container_, 160, is_portrait ? 24 : 16);
    lv_obj_set_style_bg_opa(spectrum_container_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(spectrum_container_, 0, 0);
    lv_obj_set_style_pad_all(spectrum_container_, 0, 0);
    lv_obj_set_flex_flow(spectrum_container_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(spectrum_container_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(spectrum_container_, LV_OBJ_FLAG_SCROLLABLE);

    static const uint32_t bar_colors[kNumBars] = {0x06B6D4, 0x0EA5E9, 0x38BDF8, 0x10B981, 0x8B5CF6,
                                                  0x10B981, 0x38BDF8, 0x0EA5E9, 0x06B6D4};
    static const int bar_heights_portrait[kNumBars] = {8, 13, 18, 22, 24, 22, 18, 13, 8};
    static const int bar_heights_landscape[kNumBars] = {6, 9, 12, 15, 16, 15, 12, 9, 6};

    for (int i = 0; i < kNumBars; ++i) {
        int h = is_portrait ? bar_heights_portrait[i] : bar_heights_landscape[i];
        spectrum_bars_[i] = lv_obj_create(spectrum_container_);
        lv_obj_set_size(spectrum_bars_[i], 6, h);
        lv_obj_set_style_radius(spectrum_bars_[i], 3, 0);
        lv_obj_set_style_bg_color(spectrum_bars_[i], lv_color_hex(bar_colors[i]), 0);
        lv_obj_set_style_border_width(spectrum_bars_[i], 0, 0);
        lv_obj_set_style_margin_left(spectrum_bars_[i], 2, 0);
        lv_obj_set_style_margin_right(spectrum_bars_[i], 2, 0);
        lv_obj_clear_flag(spectrum_bars_[i], LV_OBJ_FLAG_SCROLLABLE);
    }

    // ==========================================
    // 4. METADATA: Tên bài hát & Tên ca sĩ (không dùng animation cuộn)
    // ==========================================
    meta_box_ = lv_obj_create(music_screen_);
    lv_obj_set_size(meta_box_, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(meta_box_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(meta_box_, 0, 0);
    lv_obj_set_style_pad_all(meta_box_, 0, 0);
    lv_obj_set_style_pad_row(meta_box_, 4, 0);
    lv_obj_set_flex_flow(meta_box_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(meta_box_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(meta_box_, LV_OBJ_FLAG_SCROLLABLE);

    title_label_ = lv_label_create(meta_box_);
    lv_label_set_text(title_label_, "Đang tải bài hát...");
    lv_obj_set_width(title_label_, screen_w - 24);
    lv_label_set_long_mode(title_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(title_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(title_label_, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_line_space(title_label_, 2, 0);

    artist_label_ = lv_label_create(meta_box_);
    lv_label_set_text(artist_label_, "");
    lv_obj_set_width(artist_label_, screen_w - 24);
    lv_label_set_long_mode(artist_label_, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(artist_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(artist_label_, lv_color_hex(0xFBBF24), 0);

    // ==========================================
    // 5. PROGRESS & TIMESTAMPS: Chỉ khu vực này thay đổi mỗi giây khi stream
    // ==========================================
    prog_box_ = lv_obj_create(music_screen_);
    lv_obj_set_size(prog_box_, LV_PCT(100), is_portrait ? 30 : 24);
    lv_obj_set_style_bg_opa(prog_box_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(prog_box_, 0, 0);
    lv_obj_set_style_pad_all(prog_box_, 0, 0);
    lv_obj_set_style_pad_row(prog_box_, 4, 0);
    lv_obj_set_flex_flow(prog_box_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(prog_box_, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(prog_box_, LV_OBJ_FLAG_SCROLLABLE);

    progress_bar_ = lv_bar_create(prog_box_);
    lv_obj_set_size(progress_bar_, screen_w - 28, 5);
    lv_bar_set_range(progress_bar_, 0, 100);
    lv_bar_set_value(progress_bar_, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(progress_bar_, lv_color_hex(0x1E293B), LV_PART_MAIN);
    lv_obj_set_style_bg_color(progress_bar_, lv_color_hex(0x06B6D4), LV_PART_INDICATOR);
    lv_obj_set_style_radius(progress_bar_, 2, LV_PART_MAIN);
    lv_obj_set_style_radius(progress_bar_, 2, LV_PART_INDICATOR);

    time_row_ = lv_obj_create(prog_box_);
    lv_obj_set_size(time_row_, screen_w - 28, 16);
    lv_obj_set_style_bg_opa(time_row_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(time_row_, 0, 0);
    lv_obj_set_style_pad_all(time_row_, 0, 0);
    lv_obj_set_flex_flow(time_row_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(time_row_, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(time_row_, LV_OBJ_FLAG_SCROLLABLE);

    time_elapsed_label_ = lv_label_create(time_row_);
    lv_label_set_text(time_elapsed_label_, "00:00");
    lv_obj_set_style_text_color(time_elapsed_label_, lv_color_hex(0xCBD5E1), 0);

    audio_quality_label_ = lv_label_create(time_row_);
    lv_label_set_text(audio_quality_label_, "● HQ AUDIO");
    lv_obj_set_style_text_color(audio_quality_label_, lv_color_hex(0x34D399), 0);

    time_status_label_ = lv_label_create(time_row_);
    lv_label_set_text(time_status_label_, "STREAM");
    lv_obj_set_style_text_color(time_status_label_, lv_color_hex(0x94A3B8), 0);

    is_initialized_ = true;
    ESP_LOGI(TAG, "Classic music player screen created without lyrics (%dx%d)", screen_w, screen_h);
}

void MyMusicUI::Show(const std::string& song_name, const std::string& artist_name) {
    auto display = Board::GetInstance().GetDisplay();
    if (!display)
        return;
    DisplayLockGuard lock(display);

    if (!is_initialized_ || !music_screen_ || !lv_obj_is_valid(music_screen_)) {
        CreateWidgets();
    }
    if (!music_screen_ || !lv_obj_is_valid(music_screen_))
        return;

    lv_obj_t* cur_scr = lv_screen_active();
    if (cur_scr != music_screen_ && cur_scr != nullptr) {
        default_screen_ = cur_scr;
    }

    if (title_label_) {
        std::string title = song_name.empty() ? "Đang tải bài hát..." : song_name;
        lv_label_set_text(title_label_, title.c_str());
    }

    if (artist_label_) {
        std::string artist = artist_name;
        if (artist == "Local Library" || artist == "Online V-Pop" || artist == "YouTube" ||
            artist.empty()) {
            artist = "XiaoZhi Hi-Fi";
        }
        lv_label_set_text(artist_label_, artist.c_str());
    }

    if (time_elapsed_label_) {
        lv_label_set_text(time_elapsed_label_, "00:00");
    }

    if (progress_bar_) {
        lv_bar_set_value(progress_bar_, 0, LV_ANIM_OFF);
    }

    last_sec_ = -1;

    if (lv_screen_active() != music_screen_) {
        lv_screen_load(music_screen_);
    }
    is_visible_ = true;
    ESP_LOGI(TAG, "Switched to music player screen: '%s' by '%s'", song_name.c_str(),
             artist_name.c_str());
}

void MyMusicUI::Hide() {
    auto display = Board::GetInstance().GetDisplay();
    if (!display) {
        is_visible_ = false;
        return;
    }
    DisplayLockGuard lock(display);

    if (default_screen_ && lv_obj_is_valid(default_screen_)) {
        if (lv_screen_active() == music_screen_) {
            lv_screen_load(default_screen_);
        }
    }
    if (music_screen_ && lv_obj_is_valid(music_screen_) && lv_screen_active() != music_screen_) {
        lv_obj_del(music_screen_);
    }
    ResetWidgetPointers();
    is_visible_ = false;
}

void MyMusicUI::UpdatePlaybackProgress(int64_t current_time_ms) {
    if (!is_visible_ || !music_screen_)
        return;
    int total_sec = static_cast<int>(current_time_ms / 1000);
    if (total_sec == last_sec_)
        return;

    auto display = Board::GetInstance().GetDisplay();
    if (!display)
        return;
    DisplayLockGuard lock(display);

    if (!is_visible_ || !music_screen_ || !lv_obj_is_valid(music_screen_))
        return;
    last_sec_ = total_sec;

    int min = total_sec / 60;
    int sec = total_sec % 60;

    if (time_elapsed_label_) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%02d:%02d", min, sec);
        lv_label_set_text(time_elapsed_label_, buf);
    }

    if (progress_bar_) {
        int prog = (total_sec % 180) * 100 / 180;
        lv_bar_set_value(progress_bar_, prog, LV_ANIM_OFF);
    }
}
