#include <wifi_manager.h>
#include "application.h"
#include "assets/lang_config.h"
#include "button.h"
#include "codecs/no_audio_codec.h"
#include "config.h"
#include "display/lcd_display.h"
#include "display/lvgl_display/lvgl_image.h"
#include "display/lvgl_display/lvgl_theme.h"
#include "lamp_controller.h"
#include "led/single_led.h"
#include "mcp_server.h"
#include "my_handler.h"
#include "system_reset.h"
#include "wifi_board.h"

#include <driver/i2c_master.h>
#include <driver/ledc.h>
#include <driver/spi_common.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <algorithm>
#include <atomic>
#include <stdexcept>
#include <string>

#if defined(LCD_TYPE_ILI9341_SERIAL)
#include "esp_lcd_ili9341.h"
#endif

#if defined(LCD_TYPE_GC9A01_SERIAL)
#include "esp_lcd_gc9a01.h"
static const gc9a01_lcd_init_cmd_t gc9107_lcd_init_cmds[] = {
    //  {cmd, { data }, data_size, delay_ms}
    {0xfe, (uint8_t[]){0x00}, 0, 0},
    {0xef, (uint8_t[]){0x00}, 0, 0},
    {0xb0, (uint8_t[]){0xc0}, 1, 0},
    {0xb1, (uint8_t[]){0x80}, 1, 0},
    {0xb2, (uint8_t[]){0x27}, 1, 0},
    {0xb3, (uint8_t[]){0x13}, 1, 0},
    {0xb6, (uint8_t[]){0x19}, 1, 0},
    {0xb7, (uint8_t[]){0x05}, 1, 0},
    {0xac, (uint8_t[]){0xc8}, 1, 0},
    {0xab, (uint8_t[]){0x0f}, 1, 0},
    {0x3a, (uint8_t[]){0x05}, 1, 0},
    {0xb4, (uint8_t[]){0x04}, 1, 0},
    {0xa8, (uint8_t[]){0x08}, 1, 0},
    {0xb8, (uint8_t[]){0x08}, 1, 0},
    {0xea, (uint8_t[]){0x02}, 1, 0},
    {0xe8, (uint8_t[]){0x2A}, 1, 0},
    {0xe9, (uint8_t[]){0x47}, 1, 0},
    {0xe7, (uint8_t[]){0x5f}, 1, 0},
    {0xc6, (uint8_t[]){0x21}, 1, 0},
    {0xc7, (uint8_t[]){0x15}, 1, 0},
    {0xf0,
     (uint8_t[]){0x1D, 0x38, 0x09, 0x4D, 0x92, 0x2F, 0x35, 0x52, 0x1E, 0x0C, 0x04, 0x12, 0x14,
                 0x1f},
     14, 0},
    {0xf1,
     (uint8_t[]){0x16, 0x40, 0x1C, 0x54, 0xA9, 0x2D, 0x2E, 0x56, 0x10, 0x0D, 0x0C, 0x1A, 0x14,
                 0x1E},
     14, 0},
    {0xf4, (uint8_t[]){0x00, 0x00, 0xFF}, 3, 0},
    {0xba, (uint8_t[]){0xFF, 0xFF}, 2, 0},
};
#endif

#define TAG "CompactWifiBoardLCD"

extern const uint8_t background_rgb565_start[] asm("_binary_background_rgb565_start");

namespace {

class EmbeddedRgb565Image : public LvglImage {
public:
    explicit EmbeddedRgb565Image(const uint8_t* pixels) {
        image_dsc_.header.magic = LV_IMAGE_HEADER_MAGIC;
        image_dsc_.header.cf = LV_COLOR_FORMAT_RGB565;
        image_dsc_.header.w = DISPLAY_WIDTH;
        image_dsc_.header.h = DISPLAY_HEIGHT;
        image_dsc_.header.stride = DISPLAY_WIDTH * sizeof(uint16_t);
        image_dsc_.data_size = DISPLAY_WIDTH * DISPLAY_HEIGHT * sizeof(uint16_t);
        image_dsc_.data = pixels;
    }

    const lv_img_dsc_t* image_dsc() const override { return &image_dsc_; }

private:
    lv_img_dsc_t image_dsc_{};
};

}  // namespace

class CompactWifiBoardLCD : public WifiBoard {
private:
    Button boot_button_;
    LcdDisplay* display_;

    void InitializeSpi() {
        spi_bus_config_t buscfg = {};
        buscfg.mosi_io_num = DISPLAY_MOSI_PIN;
        buscfg.miso_io_num = GPIO_NUM_NC;
        buscfg.sclk_io_num = DISPLAY_CLK_PIN;
        buscfg.quadwp_io_num = GPIO_NUM_NC;
        buscfg.quadhd_io_num = GPIO_NUM_NC;
        buscfg.max_transfer_sz = DISPLAY_WIDTH * DISPLAY_HEIGHT * sizeof(uint16_t);
        ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &buscfg, SPI_DMA_CH_AUTO));
    }

    void InitializeLcdDisplay() {
        esp_lcd_panel_io_handle_t panel_io = nullptr;
        esp_lcd_panel_handle_t panel = nullptr;
        // 液晶屏控制IO初始化
        ESP_LOGD(TAG, "Install panel IO");
        esp_lcd_panel_io_spi_config_t io_config = {};
        io_config.cs_gpio_num = DISPLAY_CS_PIN;
        io_config.dc_gpio_num = DISPLAY_DC_PIN;
        io_config.spi_mode = DISPLAY_SPI_MODE;
        io_config.pclk_hz = 40 * 1000 * 1000;
        io_config.trans_queue_depth = 10;
        io_config.lcd_cmd_bits = 8;
        io_config.lcd_param_bits = 8;
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI3_HOST, &io_config, &panel_io));

        // 初始化液晶屏驱动芯片
        ESP_LOGD(TAG, "Install LCD driver");
        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = DISPLAY_RST_PIN;
        panel_config.rgb_ele_order = DISPLAY_RGB_ORDER;
        panel_config.bits_per_pixel = 16;
#if defined(LCD_TYPE_ILI9341_SERIAL)
        ESP_ERROR_CHECK(esp_lcd_new_panel_ili9341(panel_io, &panel_config, &panel));
#elif defined(LCD_TYPE_GC9A01_SERIAL)
        ESP_ERROR_CHECK(esp_lcd_new_panel_gc9a01(panel_io, &panel_config, &panel));
        gc9a01_vendor_config_t gc9107_vendor_config = {
            .init_cmds = gc9107_lcd_init_cmds,
            .init_cmds_size = sizeof(gc9107_lcd_init_cmds) / sizeof(gc9a01_lcd_init_cmd_t),
        };
#else
        ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(panel_io, &panel_config, &panel));
#endif

        esp_lcd_panel_reset(panel);

        esp_lcd_panel_init(panel);
        esp_lcd_panel_invert_color(panel, DISPLAY_INVERT_COLOR);
        esp_lcd_panel_swap_xy(panel, DISPLAY_SWAP_XY);
        esp_lcd_panel_mirror(panel, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y);
#ifdef LCD_TYPE_GC9A01_SERIAL
        panel_config.vendor_config = &gc9107_vendor_config;
#endif
        display_ = new SpiLcdDisplay(panel_io, panel, DISPLAY_WIDTH, DISPLAY_HEIGHT,
                                     DISPLAY_OFFSET_X, DISPLAY_OFFSET_Y, DISPLAY_MIRROR_X,
                                     DISPLAY_MIRROR_Y, DISPLAY_SWAP_XY);
    }

    void InitializeButtons() {
        boot_button_.OnClick([this]() {
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
                return;
            }
            auto music = GetMusic();
            if (music && (music->IsPlaying() || music->IsDownloading())) {
                ESP_LOGI(TAG, "BOOT button clicked: stopping music and listening for new command");
            }
            app.ToggleChatState();
        });
    }

    // 物联网初始化，添加对 AI 可见设备
    void InitializeTools() {
        static LampController lamp(LAMP_GPIO);
        static RobotServoController servo_controller;
        auto& mcp_server = McpServer::GetInstance();

        mcp_server.AddTool(
            "self.robot.action",
            "Thực hiện hành động hoặc di chuyển của robot hình người 4 servo SG90: "
            "action: 'walk_forward' (đi tới), 'walk_backward' (đi lùi), 'turn_left' (rẽ trái), "
            "'turn_right' (rẽ phải), 'stand' (đứng thẳng), 'sit' (ngồi), 'bow' (cúi chào), "
            "'hands_up' (giơ 2 tay lên), 'hands_down' (hạ 2 tay), 'greet' (vẫy tay phải chào), "
            "'wave_left' (vẫy tay trái), 'wave_both' (vẫy cả 2 tay), 'dance' (nhảy múa theo nhạc), "
            "'cheer' (hoan hô/vẫy mừng), 'warmup' (tập thể dục), 'stop' (dừng lại). "
            "steps: số bước hoặc số lần lặp (1-50, mặc định 3). speed: thời gian một bước ms "
            "(80-1500, mặc định 250).",
            PropertyList({Property("action", kPropertyTypeString, "stand"),
                          Property("steps", kPropertyTypeInteger, 3, 1, 50),
                          Property("speed", kPropertyTypeInteger, 250, 80, 1500)}),
            [this](const PropertyList& properties) -> ReturnValue {
                const auto action = properties["action"].value<std::string>();
                const int steps = properties["steps"].value<int>();
                const int speed = properties["speed"].value<int>();
                if (action == "greet" || action == "wave") {
                    auto* led = dynamic_cast<SingleLed*>(GetLed());
                    if (led != nullptr) {
                        led->BlinkForRobotWave(steps * 2, speed);
                    }
                }
                servo_controller.StartAction(action, steps, speed);
                return "{\"success\": true, \"message\": \"Robot action started\"}";
            });

        mcp_server.AddTool("self.robot.move_part",
                           "Điều khiển servo riêng lẻ của robot: part là right_arm (tay phải, "
                           "GPIO45), right_leg (chân phải, "
                           "GPIO47), left_arm (tay trái, GPIO21), left_leg (chân trái, GPIO20), "
                           "arms, legs hoặc all. "
                           "direction là up (lên), down (xuống) hoặc center (ở giữa/90 độ).",
                           PropertyList({Property("part", kPropertyTypeString),
                                         Property("direction", kPropertyTypeString)}),
                           [](const PropertyList& properties) -> ReturnValue {
                               const auto part = properties["part"].value<std::string>();
                               const auto direction = properties["direction"].value<std::string>();
                               if (!servo_controller.MovePart(part, direction)) {
                                   return "Part không hợp lệ "
                                          "(right_arm/right_leg/left_arm/left_leg/arms/legs/all) "
                                          "hoặc direction không hợp lệ (up/down/center).";
                               }
                               return true;
                           });

        mcp_server.AddTool(
            "self.robot.set_servo_angle",
            "Đặt góc chính xác 0-180 độ cho một servo: right_arm (GPIO45), right_leg (GPIO47), "
            "left_arm (GPIO21), left_leg (GPIO20). Dùng công cụ này để hiệu chỉnh nếu chiều lắp "
            "servo khiến lệnh lên/xuống bị lệch.",
            PropertyList({Property("servo", kPropertyTypeString),
                          Property("angle", kPropertyTypeInteger, 0, 180)}),
            [](const PropertyList& properties) -> ReturnValue {
                const auto servo = properties["servo"].value<std::string>();
                RobotServo target;
                if (servo == "right_arm") {
                    target = RobotServo::kRightArm;
                } else if (servo == "right_leg") {
                    target = RobotServo::kRightLeg;
                } else if (servo == "left_arm") {
                    target = RobotServo::kLeftArm;
                } else if (servo == "left_leg") {
                    target = RobotServo::kLeftLeg;
                } else {
                    return "Servo không hợp lệ; hãy chọn right_arm, right_leg, left_arm hoặc "
                           "left_leg.";
                }
                return servo_controller.SetAngle(target, properties["angle"].value<int>());
            });

        mcp_server.AddTool("self.robot.set_pose",
                           "Đặt tư thế robot: stand (đứng thẳng), sit (ngồi), bow (cúi chào), "
                           "arms_up (giơ tay lên), "
                           "arms_down (hạ tay), greet (vẫy tay chào), dance (nhảy múa), cheer "
                           "(hoan hô), warmup (thể dục).",
                           PropertyList({Property("pose", kPropertyTypeString)}),
                           [this](const PropertyList& properties) -> ReturnValue {
                               const auto pose = properties["pose"].value<std::string>();
                               auto* led = dynamic_cast<SingleLed*>(GetLed());
                               if (pose == "greet" && led != nullptr) {
                                   led->BlinkForRobotWave(3, 250);
                               }
                               servo_controller.SetPose(pose);
                               return true;
                           });

        mcp_server.AddTool("self.robot.stop",
                           "Dừng ngay lập tức mọi hoạt động di chuyển hoặc diễn hoạt của robot và "
                           "trở về tư thế đứng thẳng an toàn.",
                           PropertyList(), [](const PropertyList& properties) -> ReturnValue {
                               servo_controller.Stop();
                               return true;
                           });

        // Tích hợp Google Gemini AI
        mcp_server.AddTool(
            "self.gemini.ask",
            "Sử dụng trí tuệ nhân tạo Google Gemini AI (mô hình Gemini 2.5 Flash thông minh, chính "
            "xác nhất) để trả lời câu hỏi, giải đáp thắc mắc, cung cấp kiến thức khoa học, lịch "
            "sử, văn hóa, dịch thuật, lập trình hoặc giải toán. Hãy luôn gọi công cụ này khi người "
            "dùng yêu cầu hỏi Gemini, cần Gemini giải đáp, hoặc cần câu trả lời chi tiết và thông "
            "minh từ Gemini AI.",
            PropertyList({Property("question", kPropertyTypeString)}),
            [](const PropertyList& properties) -> ReturnValue {
                const auto question = properties["question"].value<std::string>();
                std::string answer = GeminiAi::GetInstance().Ask(question);
                if (answer.empty()) {
                    return "{\"success\": false, \"message\": \"Không nhận được câu trả lời từ "
                           "Gemini AI\"}";
                }
                cJSON* res = cJSON_CreateObject();
                cJSON_AddBoolToObject(res, "success", true);
                cJSON_AddStringToObject(res, "source", "Google Gemini 2.5 Flash");
                cJSON_AddStringToObject(res, "answer", answer.c_str());
                char* printed = cJSON_PrintUnformatted(res);
                std::string res_str = printed ? printed : "";
                if (printed)
                    cJSON_free(printed);
                cJSON_Delete(res);
                return res_str;
            });

        mcp_server.AddTool("self.gemini.set_key",
                           "Cài đặt hoặc cập nhật Google Gemini API Key mới vào bộ nhớ thiết bị.",
                           PropertyList({Property("api_key", kPropertyTypeString)}),
                           [](const PropertyList& properties) -> ReturnValue {
                               const auto key = properties["api_key"].value<std::string>();
                               GeminiAi::GetInstance().SetApiKey(key);
                               return "{\"success\": true, \"message\": \"Đã cập nhật Gemini API "
                                      "Key thành công\"}";
                           });

        mcp_server.AddTool(
            "self.gemini.set_model",
            "Cài đặt mô hình Google Gemini AI (ví dụ: 'gemini-2.5-flash').",
            PropertyList({Property("model", kPropertyTypeString)}),
            [](const PropertyList& properties) -> ReturnValue {
                const auto model = properties["model"].value<std::string>();
                GeminiAi::GetInstance().SetModel(model);
                return "{\"success\": true, \"message\": \"Đã cập nhật Gemini model thành công\"}";
            });
    }

public:
    CompactWifiBoardLCD() : boot_button_(BOOT_BUTTON_GPIO) {
        InitializeSpi();
        InitializeLcdDisplay();
        CustomBackground::GetInstance().Initialize(background_rgb565_start);
        InitializeButtons();
        InitializeTools();
        if (DISPLAY_BACKLIGHT_PIN != GPIO_NUM_NC) {
            GetBacklight()->RestoreBrightness();
        }
    }

    virtual void StartWifiConfigMode() override {
        in_config_mode_ = true;
        Application::GetInstance().SetDeviceState(kDeviceStateWifiConfiguring);
        WifiManager::GetInstance().StopStation();

        auto& my_ap = MyWifiConfigurationAp::GetInstance();
        my_ap.SetOnExitRequested([this]() {
            in_config_mode_ = false;
            OnNetworkEvent(NetworkEvent::WifiConfigModeExit);
        });
        my_ap.Start();

        Application::GetInstance().Schedule([&my_ap]() {
            std::string hint = Lang::Strings::CONNECT_TO_HOTSPOT;
            hint += my_ap.GetSsid();
            hint += Lang::Strings::ACCESS_VIA_BROWSER;
            hint += "http://192.168.4.1";

            Application::GetInstance().Alert(Lang::Strings::WIFI_CONFIG_MODE, hint.c_str(), "gear",
                                             Lang::Sounds::OGG_WIFICONFIG);
        });
    }

    virtual Led* GetLed() override {
        static SingleLed led(BUILTIN_LED_GPIO);
        return &led;
    }

    virtual AudioCodec* GetAudioCodec() override {
#ifdef AUDIO_I2S_METHOD_SIMPLEX
        static NoAudioCodecSimplex audio_codec(AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
                                               AUDIO_I2S_SPK_GPIO_BCLK, AUDIO_I2S_SPK_GPIO_LRCK,
                                               AUDIO_I2S_SPK_GPIO_DOUT, AUDIO_I2S_MIC_GPIO_SCK,
                                               AUDIO_I2S_MIC_GPIO_WS, AUDIO_I2S_MIC_GPIO_DIN);
#else
        static NoAudioCodecDuplex audio_codec(AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
                                              AUDIO_I2S_GPIO_BCLK, AUDIO_I2S_GPIO_WS,
                                              AUDIO_I2S_GPIO_DOUT, AUDIO_I2S_GPIO_DIN);
#endif
        return &audio_codec;
    }

    virtual Display* GetDisplay() override { return display_; }

    virtual Backlight* GetBacklight() override {
        if (DISPLAY_BACKLIGHT_PIN != GPIO_NUM_NC) {
            static PwmBacklight backlight(DISPLAY_BACKLIGHT_PIN, DISPLAY_BACKLIGHT_OUTPUT_INVERT);
            return &backlight;
        }
        return nullptr;
    }
};

DECLARE_BOARD(CompactWifiBoardLCD);
