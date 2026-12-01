#ifndef CUSTOM_BACKGROUND_H
#define CUSTOM_BACKGROUND_H

#include <cstdint>
#include <cstddef>
#include <memory>
#include <esp_http_server.h>
#include <esp_partition.h>
#include "display/lvgl_display/lvgl_image.h"

struct CustomBgHeader {
    uint32_t magic;      // 0x585A4247 ("XZBG")
    uint16_t width;      // 240
    uint16_t height;     // 320
    uint32_t data_size;  // 153600
    uint32_t checksum;   // Simple sum of all bytes
    uint8_t  reserved[12];
};

class DynamicRgb565Image : public LvglImage {
public:
    DynamicRgb565Image(const uint8_t* pixels, int width, int height) {
        image_dsc_.header.magic = LV_IMAGE_HEADER_MAGIC;
        image_dsc_.header.cf = LV_COLOR_FORMAT_RGB565;
        image_dsc_.header.w = width;
        image_dsc_.header.h = height;
        image_dsc_.header.stride = width * sizeof(uint16_t);
        image_dsc_.data_size = width * height * sizeof(uint16_t);
        image_dsc_.data = pixels;
    }

    const lv_img_dsc_t* image_dsc() const override { return &image_dsc_; }

private:
    lv_img_dsc_t image_dsc_{};
};

class CustomBackground {
public:
    static constexpr size_t kImageWidth = 240;
    static constexpr size_t kImageHeight = 320;
    static constexpr size_t kImageSize = kImageWidth * kImageHeight * 2; // 153600 bytes
    static constexpr uint32_t kMagic = 0x585A4247; // "XZBG"
    static constexpr size_t kFlashOffset = 7 * 1024 * 1024; // 7MB offset inside "assets" partition

    static CustomBackground& GetInstance();

    void Initialize(const uint8_t* default_pixels);
    bool SaveBackground(const uint8_t* rgb565_data, size_t size);
    bool ResetToDefault();
    bool HasCustomBackground() const { return has_custom_bg_; }
    const uint8_t* GetCurrentPixels() const;
    size_t GetCurrentPixelSize() const { return kImageSize; }

    void RegisterHttpRoutes(httpd_handle_t server);

private:
    CustomBackground();
    ~CustomBackground();

    void ApplyImageToThemes(std::shared_ptr<LvglImage> image);
    void RefreshDisplay();

    const esp_partition_t* partition_ = nullptr;
    const uint8_t* default_pixels_ = nullptr;
    uint8_t* custom_pixels_ = nullptr; // Allocated in PSRAM
    bool has_custom_bg_ = false;
    std::shared_ptr<LvglImage> active_image_ = nullptr;
};

#endif // CUSTOM_BACKGROUND_H
