#include "custom_background.h"
#include "display/lcd_display.h"
#include "display/lvgl_display/lvgl_theme.h"
#include "board.h"

#include <esp_log.h>
#include <esp_heap_caps.h>
#include <cJSON.h>
#include <cstring>
#include <algorithm>

#define TAG "CustomBackground"
#define PARTITION_LABEL "assets"

CustomBackground& CustomBackground::GetInstance() {
    static CustomBackground instance;
    return instance;
}

CustomBackground::CustomBackground() {
    partition_ = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, PARTITION_LABEL);
    if (!partition_) {
        ESP_LOGE(TAG, "Partition '%s' not found!", PARTITION_LABEL);
    } else {
        ESP_LOGI(TAG, "Found partition '%s', total size: %lu bytes", PARTITION_LABEL, (unsigned long)partition_->size);
    }
}

CustomBackground::~CustomBackground() {
    if (custom_pixels_) {
        heap_caps_free(custom_pixels_);
        custom_pixels_ = nullptr;
    }
}

void CustomBackground::Initialize(const uint8_t* default_pixels) {
    default_pixels_ = default_pixels;

    if (partition_ != nullptr) {
        CustomBgHeader header = {};
        esp_err_t err = esp_partition_read(partition_, kFlashOffset, &header, sizeof(header));
        if (err == ESP_OK && header.magic == kMagic && header.width == kImageWidth &&
            header.height == kImageHeight && header.data_size == kImageSize) {
            
            uint8_t* psram_buf = (uint8_t*)heap_caps_malloc(kImageSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (!psram_buf) {
                psram_buf = (uint8_t*)malloc(kImageSize);
            }

            if (psram_buf) {
                err = esp_partition_read(partition_, kFlashOffset + sizeof(CustomBgHeader), psram_buf, kImageSize);
                if (err == ESP_OK) {
                    uint32_t sum = 0;
                    for (size_t i = 0; i < kImageSize; i++) {
                        sum += psram_buf[i];
                    }
                    if (sum == header.checksum) {
                        ESP_LOGI(TAG, "Loaded custom wallpaper from flash (checksum 0x%08lX)", (unsigned long)sum);
                        custom_pixels_ = psram_buf;
                        has_custom_bg_ = true;
                        auto custom_img = std::make_shared<DynamicRgb565Image>(custom_pixels_, kImageWidth, kImageHeight);
                        ApplyImageToThemes(custom_img);
                        return;
                    } else {
                        ESP_LOGW(TAG, "Wallpaper checksum mismatch: calc 0x%08lX != header 0x%08lX",
                                 (unsigned long)sum, (unsigned long)header.checksum);
                    }
                }
                heap_caps_free(psram_buf);
            }
        }
    }

    ESP_LOGI(TAG, "Using default embedded wallpaper");
    if (default_pixels_) {
        auto default_img = std::make_shared<DynamicRgb565Image>(default_pixels_, kImageWidth, kImageHeight);
        ApplyImageToThemes(default_img);
    }
}

void CustomBackground::ApplyImageToThemes(std::shared_ptr<LvglImage> image) {
    active_image_ = image;
    auto& theme_manager = LvglThemeManager::GetInstance();
    for (const char* theme_name : {"light", "dark"}) {
        auto* theme = theme_manager.GetTheme(theme_name);
        if (theme != nullptr) {
            theme->set_background_image(image);
        }
    }
}

void CustomBackground::RefreshDisplay() {
    auto* display = Board::GetInstance().GetDisplay();
    if (display != nullptr) {
        DisplayLockGuard lock(display);
        auto* lcd = dynamic_cast<LcdDisplay*>(display);
        if (lcd != nullptr) {
            auto* theme = LvglThemeManager::GetInstance().GetTheme("light");
            if (theme != nullptr) {
                lcd->SetTheme(theme);
            }
        }
    }
}

bool CustomBackground::SaveBackground(const uint8_t* rgb565_data, size_t size) {
    if (rgb565_data == nullptr || size != kImageSize) {
        ESP_LOGE(TAG, "Invalid image data or size: %zu", size);
        return false;
    }
    if (!partition_) {
        ESP_LOGE(TAG, "Partition '%s' not available", PARTITION_LABEL);
        return false;
    }

    uint32_t checksum = 0;
    for (size_t i = 0; i < size; i++) {
        checksum += rgb565_data[i];
    }

    CustomBgHeader header = {};
    header.magic = kMagic;
    header.width = kImageWidth;
    header.height = kImageHeight;
    header.data_size = kImageSize;
    header.checksum = checksum;

    size_t total_to_write = sizeof(header) + size;
    size_t erase_size = ((total_to_write + 4095) / 4096) * 4096;

    ESP_LOGI(TAG, "Erasing %zu bytes at offset 0x%08X...", erase_size, (unsigned int)kFlashOffset);
    esp_err_t err = esp_partition_erase_range(partition_, kFlashOffset, erase_size);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Flash erase failed: %s", esp_err_to_name(err));
        return false;
    }

    err = esp_partition_write(partition_, kFlashOffset, &header, sizeof(header));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Header write failed: %s", esp_err_to_name(err));
        return false;
    }

    const size_t chunk_size = 4096;
    size_t written = 0;
    while (written < size) {
        size_t to_write = std::min(chunk_size, size - written);
        err = esp_partition_write(partition_, kFlashOffset + sizeof(header) + written, rgb565_data + written, to_write);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Data write failed at offset %zu: %s", written, esp_err_to_name(err));
            return false;
        }
        written += to_write;
    }

    ESP_LOGI(TAG, "Saved custom wallpaper to flash successfully");

    if (!custom_pixels_) {
        custom_pixels_ = (uint8_t*)heap_caps_malloc(kImageSize, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!custom_pixels_) {
            custom_pixels_ = (uint8_t*)malloc(kImageSize);
        }
    }

    if (custom_pixels_) {
        memcpy(custom_pixels_, rgb565_data, kImageSize);
        has_custom_bg_ = true;
        auto new_img = std::make_shared<DynamicRgb565Image>(custom_pixels_, kImageWidth, kImageHeight);
        ApplyImageToThemes(new_img);
        RefreshDisplay();
    }

    return true;
}

bool CustomBackground::ResetToDefault() {
    if (partition_) {
        esp_partition_erase_range(partition_, kFlashOffset, 4096);
    }
    has_custom_bg_ = false;
    if (custom_pixels_) {
        heap_caps_free(custom_pixels_);
        custom_pixels_ = nullptr;
    }

    if (default_pixels_) {
        auto default_img = std::make_shared<DynamicRgb565Image>(default_pixels_, kImageWidth, kImageHeight);
        ApplyImageToThemes(default_img);
    } else {
        ApplyImageToThemes(nullptr);
    }
    RefreshDisplay();
    ESP_LOGI(TAG, "Reset to default wallpaper");
    return true;
}

const uint8_t* CustomBackground::GetCurrentPixels() const {
    if (has_custom_bg_ && custom_pixels_) {
        return custom_pixels_;
    }
    return default_pixels_;
}

void CustomBackground::RegisterHttpRoutes(httpd_handle_t server) {
    if (!server) return;

    ESP_LOGI(TAG, "Registering custom background HTTP routes");

    // 1. POST /background/upload
    httpd_uri_t bg_upload = {
        .uri = "/background/upload",
        .method = HTTP_POST,
        .handler = [](httpd_req_t* req) -> esp_err_t {
            size_t total_len = req->content_len;
            if (total_len != CustomBackground::kImageSize) {
                ESP_LOGE(TAG, "Upload size mismatch: %zu != %zu", total_len, CustomBackground::kImageSize);
                httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid image size (must be 153600 bytes RGB565)");
                return ESP_FAIL;
            }

            uint8_t* buf = (uint8_t*)heap_caps_malloc(total_len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (!buf) {
                buf = (uint8_t*)malloc(total_len);
            }
            if (!buf) {
                httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Out of memory");
                return ESP_FAIL;
            }

            size_t received = 0;
            while (received < total_len) {
                int ret = httpd_req_recv(req, (char*)(buf + received), total_len - received);
                if (ret <= 0) {
                    if (ret == HTTPD_SOCK_ERR_TIMEOUT) {
                        continue;
                    }
                    heap_caps_free(buf);
                    httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Failed to receive data");
                    return ESP_FAIL;
                }
                received += ret;
            }

            bool success = CustomBackground::GetInstance().SaveBackground(buf, total_len);
            heap_caps_free(buf);

            httpd_resp_set_type(req, "application/json");
            httpd_resp_set_hdr(req, "Connection", "close");
            if (success) {
                httpd_resp_send(req, "{\"success\":true,\"message\":\"Wallpaper updated\"}", HTTPD_RESP_USE_STRLEN);
            } else {
                httpd_resp_send(req, "{\"success\":false,\"message\":\"Failed to save wallpaper\"}", HTTPD_RESP_USE_STRLEN);
            }
            return ESP_OK;
        },
        .user_ctx = nullptr
    };
    httpd_register_uri_handler(server, &bg_upload);

    // 2. POST /background/reset
    httpd_uri_t bg_reset = {
        .uri = "/background/reset",
        .method = HTTP_POST,
        .handler = [](httpd_req_t* req) -> esp_err_t {
            bool ok = CustomBackground::GetInstance().ResetToDefault();
            httpd_resp_set_type(req, "application/json");
            httpd_resp_set_hdr(req, "Connection", "close");
            if (ok) {
                httpd_resp_send(req, "{\"success\":true,\"message\":\"Default wallpaper restored\"}", HTTPD_RESP_USE_STRLEN);
            } else {
                httpd_resp_send(req, "{\"success\":false,\"message\":\"Reset failed\"}", HTTPD_RESP_USE_STRLEN);
            }
            return ESP_OK;
        },
        .user_ctx = nullptr
    };
    httpd_register_uri_handler(server, &bg_reset);

    // 3. GET /background/info
    httpd_uri_t bg_info = {
        .uri = "/background/info",
        .method = HTTP_GET,
        .handler = [](httpd_req_t* req) -> esp_err_t {
            bool has_custom = CustomBackground::GetInstance().HasCustomBackground();
            char buf[128];
            snprintf(buf, sizeof(buf), "{\"success\":true,\"has_custom\":%s,\"width\":%u,\"height\":%u}",
                     has_custom ? "true" : "false",
                     (unsigned int)CustomBackground::kImageWidth,
                     (unsigned int)CustomBackground::kImageHeight);
            httpd_resp_set_type(req, "application/json");
            httpd_resp_set_hdr(req, "Connection", "close");
            httpd_resp_send(req, buf, HTTPD_RESP_USE_STRLEN);
            return ESP_OK;
        },
        .user_ctx = nullptr
    };
    httpd_register_uri_handler(server, &bg_info);

    // 4. GET /background/current
    httpd_uri_t bg_current = {
        .uri = "/background/current",
        .method = HTTP_GET,
        .handler = [](httpd_req_t* req) -> esp_err_t {
            const uint8_t* pixels = CustomBackground::GetInstance().GetCurrentPixels();
            if (!pixels) {
                httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, "No image");
                return ESP_FAIL;
            }
            httpd_resp_set_type(req, "application/octet-stream");
            httpd_resp_set_hdr(req, "Connection", "close");
            size_t total = CustomBackground::kImageSize;
            size_t sent = 0;
            const size_t chunk_size = 4096;
            while (sent < total) {
                size_t to_send = std::min(chunk_size, total - sent);
                esp_err_t err = httpd_resp_send_chunk(req, (const char*)(pixels + sent), to_send);
                if (err != ESP_OK) {
                    return err;
                }
                sent += to_send;
            }
            httpd_resp_send_chunk(req, nullptr, 0);
            return ESP_OK;
        },
        .user_ctx = nullptr
    };
    httpd_register_uri_handler(server, &bg_current);
}
