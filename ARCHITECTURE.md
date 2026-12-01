# Kiến Trúc Phần Mềm — XiaoZhi ESP32 (`xiaozhi-esp32`)

Tài liệu này phân tích toàn diện kiến trúc phần mềm của dự án **XiaoZhi ESP32**, đồng thời đi sâu giải thích từng module mở rộng nằm trong thư mục `myhandler/` và máy chủ phụ trợ `music_server/`.

---

## 1. Tổng Quan Dự Án & Cấu Hình Hiện Hành

**XiaoZhi** là firmware trợ lý giọng nói AI viết bằng C/C++ trên nền tảng **ESP-IDF**, hỗ trợ tương tác âm thanh hai chiều thời gian thực (Opus streaming), nhận diện từ khóa đánh thức offline (ESP-SR), hiển thị giao diện LVGL/OLED/Emote, điều khiển phần cứng qua giao thức **MCP (Model Context Protocol)** và cấu hình mạng qua Wi-Fi SoftAP / BluFi / 4G / Ethernet.

Theo cấu hình build hiện tại của workspace (`CMakeLists.txt`, `sdkconfig`, `main/boards/bread-compact-wifi-lcd/config.json`):

| Thuộc tính | Giá trị cấu hình hiện tại |
| :--- | :--- |
| **Tên dự án** | `XiaoZhi_ESP32_V1.0.0` (`CMakeLists.txt`) |
| **Vi điều khiển mục tiêu** | `esp32s3` (`CONFIG_IDF_TARGET_ESP32S3=y`), bật PSRAM (`CONFIG_SPIRAM=y`) |
| **Board đang chọn** | `bread-compact-wifi-lcd` (`CONFIG_BOARD_TYPE_BREAD_COMPACT_WIFI_LCD=y`) |
| **Màn hình LCD** | 240×320 SPI (`CONFIG_LCD_ILI9341_240X320_NO_IPS=y` trong `sdkconfig`; `config.json` mặc định `ST7789_240X320`) |
| **Ngôn ngữ hệ thống** | Tiếng Việt (`CONFIG_LANGUAGE_VI_VN=y`) |
| **Audio Engine** | `AfeAudioEngine` (`CONFIG_USE_AFE_WAKE_WORD=y`, `CONFIG_USE_AUDIO_PROCESSOR=y`) |
| **Bảng phân vùng Flash** | `partitions/v2/16m.csv` (16MB Flash: `ota_0` ~4MB, `ota_1` ~4MB, `assets` 8MB tại `0x800000`) |
| **Module tùy chỉnh nổi bật** | Thư mục `myhandler/` (Âm nhạc, UI phát nhạc, Robot 4 Servo, Gemini AI, Hình nền LCD, Captive Portal Wi-Fi) + `music_server/` (Python LAN Server) |

---

## 2. Kiến Trúc Phân Tầng Tổng Thể

Hệ thống được thiết kế theo kiến trúc phân tầng hướng sự kiện (Event-Driven Layered Architecture), tách biệt logic điều phối trung tâm khỏi phần cứng board cụ thể:

```mermaid
flowchart TB
    subgraph Entry["Tầng Khởi Động & Điều Phối Chính"]
        Main["app_main() (main/main.cc)"]
        App["Application Singleton (main/application.*)"]
        SM["DeviceStateMachine (main/device_state_machine.*)"]
        MCP["McpServer JSON-RPC 2.0 (main/mcp_server.*)"]
        OTA["Ota & Assets (main/ota.*, main/assets.*)"]
    end

    subgraph Services["Tầng Dịch Vụ Lõi"]
        Audio["AudioService + AudioEngine (main/audio/*)"]
        Notify["NotifyPlayer (main/notify/*)"]
        Proto["Protocol: WebSocket / MQTT+UDP (main/protocols/*)"]
        Disp["Display / LcdDisplay / LvglTheme (main/display/*)"]
        NVS["Settings / NVS & SsidManager (main/settings.*)"]
    end

    subgraph BoardLayer["Tầng Trừu Tượng Phần Cứng (Board HAL)"]
        Board["Board & WifiBoard (main/boards/common/*)"]
        Compact["CompactWifiBoardLCD (main/boards/bread-compact-wifi-lcd/*)"]
        Lamp["LampController & SingleLed"]
    end

    subgraph Custom["Tầng Mở Rộng Tùy Chỉnh (myhandler/)"]
        Music["MyMusicPlayer (alias Esp32Music)"]
        MusicUI["MyMusicUI (LVGL Screen)"]
        Servo["RobotServoController (4x SG90 LEDC)"]
        Gemini["GeminiAi (HTTPS + LAN Proxy)"]
        CustomBG["CustomBackground (Flash 7MB + PSRAM)"]
        WifiAP["MyWifiConfigurationAp + wifi_config_html.h"]
    end

    subgraph External["Dịch Vụ Bên Ngoài / LAN"]
        Cloud["XiaoZhi Cloud Server (ASR/LLM/TTS/MCP)"]
        GeminiAPI["Google Gemini API"]
        PyServer["music_server/server.py (Port 5005)"]
    end

    Main --> App
    App --> SM
    App --> Audio
    App --> Notify
    App --> Proto
    App --> OTA
    App --> Board
    MCP <--> Proto
    Proto <--> Cloud

    Board <|-- Compact
    Board --> Music
    Compact --> Servo
    Compact --> Gemini
    Compact --> CustomBG
    Compact --> WifiAP
    Compact --> Lamp

    MCP --> Music
    MCP --> Servo
    MCP --> Gemini
    MCP --> Lamp

    Music --> Audio
    Music --> MusicUI
    Music <--> PyServer
    Gemini <--> GeminiAPI
    Gemini -.->|Fallback| PyServer
    WifiAP --> CustomBG
    CustomBG --> Disp
```

---

## 3. Phân Tích Các Phân Hệ Lõi (`main/`)

### 3.1. Vòng Lặp Sự Kiện Trung Tâm (`main/main.cc`, `main/application.*`)
- `app_main()` khởi tạo `nvs_flash_init()`, sau đó gọi `Application::GetInstance().Initialize()` và `Application::GetInstance().Run()` (không bao giờ trả về).
- `Application` chạy trên **main task** (mức ưu tiên FreeRTOS `10`), lắng nghe `EventGroupHandle_t` với các bit sự kiện:
  - Âm thanh & giọng nói: `MAIN_EVENT_SEND_AUDIO`, `MAIN_EVENT_WAKE_WORD_DETECTED`, `MAIN_EVENT_VAD_CHANGE`, `MAIN_EVENT_PLAYBACK_DRAINED`.
  - Mạng & giao thức: `MAIN_EVENT_NETWORK_CONNECTED`, `MAIN_EVENT_NETWORK_DISCONNECTED`, `MAIN_EVENT_ACTIVATION_DONE`.
  - Giao diện & điều khiển: `MAIN_EVENT_TOGGLE_CHAT`, `MAIN_EVENT_START_LISTENING`, `MAIN_EVENT_STOP_LISTENING`, `MAIN_EVENT_STATE_CHANGED`, `MAIN_EVENT_CLOCK_TICK`, `MAIN_EVENT_ERROR`.
  - Thực thi an toàn đa luồng: `MAIN_EVENT_SCHEDULE` rút toàn bộ lambda từ hàng đợi `main_tasks_` (thêm qua `Application::Schedule()`) để chạy tuần tự trên main task. Mọi callback từ mạng, timer, hay MCP tool đều dùng cơ chế này để tránh race condition.

### 3.2. Máy Trạng Thái Thiết Bị (`main/device_state.h`, `main/device_state_machine.*`)
`DeviceStateMachine` áp đặt quy tắc chuyển đổi hợp lệ giữa 12 trạng thái:
- Khởi động & cấu hình: `kDeviceStateUnknown` → `kDeviceStateStarting` → `kDeviceStateWifiConfiguring` ↔ `kDeviceStateAudioTesting`.
- Kích hoạt & nâng cấp: `kDeviceStateActivating` ↔ `kDeviceStateUpgrading` → `kDeviceStateIdle`.
- Hội thoại & thông báo: `kDeviceStateIdle` ↔ `kDeviceStateConnecting` ↔ `kDeviceStateListening` ↔ `kDeviceStateSpeaking`, hoặc `kDeviceStateIdle` ↔ `kDeviceStateNotifying`.
- Lỗi nghiêm trọng: `kDeviceStateFatalError` (không thể thoát trừ khi reboot).

### 3.3. Hệ Thống Âm Thanh (`main/audio/audio_service.h`, `main/audio/README.md`)
`AudioService` tách biệt hoàn toàn I/O phần cứng (`AudioCodec`), xử lý tiếng nói (`AudioEngine`) và mã hóa Opus thành các FreeRTOS task chuyên biệt:
1. **Luồng thu (Uplink)**: `Microphone` → `AudioCodec` → `AudioInputTask` → `AudioEngine` (`AfeAudioEngine` trên ESP32-S3/P4/S31 gồm WakeNet/MultiNet + FD AEC + VAD; hoặc `LiteAudioEngine` trên C3/C5/C6/ESP32) → `audio_encode_queue_` → `OpusCodecTask` → `audio_send_queue_` → `Protocol::SendAudio()`.
2. **Luồng phát (Downlink)**: `Protocol::OnIncomingAudio` → `audio_decode_queue_` → `OpusCodecTask` → `audio_playback_queue_` → `AudioOutputTask` → `AudioCodec` → `Speaker`.
3. **Chèn PCM trực tiếp**: `AudioService::PushPcmToPlaybackQueue(std::vector<int16_t>)` cho phép `MyMusicPlayer` (và `NotifyPlayer`) đẩy dữ liệu PCM đã giải mã thẳng xuống `AudioOutputTask` mà không cần qua Opus decoder.

### 3.4. Giao Thức Mạng & MCP Server (`main/protocols/*`, `main/mcp_server.*`)
- **`Protocol`**: Lớp trừu tượng cho hai transport chính:
  - `WebsocketProtocol`: Truyền JSON điều khiển và binary Opus frames (BinaryProtocol v2/v3) qua WebSocket.
  - `MqttProtocol`: Truyền JSON điều khiển qua MQTT và gói âm thanh Opus mã hóa AES-CTR (dùng PSA Crypto) qua UDP.
  - Khi `Application::ActivationTask()` hoàn tất `Ota::CheckVersion()`, `InitializeProtocol()` chọn MQTT hoặc WebSocket theo cấu hình server trả về.
- **`McpServer`**: Triển khai JSON-RPC 2.0 (`initialize`, `tools/list`, `tools/call`), điều phối lệnh gọi tool thông qua `Application::Schedule()`.
  - **Common Tools** (AI cloud gọi được): `self.get_device_status`, `self.audio_speaker.set_volume`, `self.screen.set_brightness`, `self.screen.set_theme`, `self.camera.take_photo` (nếu có camera), cùng 7 tool âm nhạc `self.music.*` (`play_song`, `play_youtube`, `stop`, `play_url`, `set_display_mode`, `set_server`, `get_server`).
  - **User-Only Tools** (chỉ client/user với `withUserTools` truy cập): `self.get_system_info`, `self.reboot`, `self.upgrade_firmware`, `self.screen.get_info`, `self.screen.snapshot`, `self.screen.preview_image`, `self.assets.set_download_url`.
  - **Board Tools** (do `CompactWifiBoardLCD` đăng ký): `self.lamp.*`, `self.robot.*`, `self.gemini.*`.

### 3.5. Tầng Board & Phần Cứng `bread-compact-wifi-lcd`
`Board` (`main/boards/common/board.h`, `board.cc`) tạo singleton qua `DECLARE_BOARD(CompactWifiBoardLCD)` và khởi tạo `music_ = new Esp32Music()` ngay trong constructor.
`CompactWifiBoardLCD` (`main/boards/bread-compact-wifi-lcd/compact_wifi_board_lcd.cc`, `config.h`) cấu hình chân phần cứng ESP32-S3:
- **Audio I2S Simplex** (`NoAudioCodecSimplex`, Input 16kHz / Output 24kHz):
  - Mic: `WS = GPIO4`, `SCK = GPIO5`, `DIN = GPIO6`
  - Speaker: `DOUT = GPIO7`, `BCLK = GPIO15`, `LRCK = GPIO16`
- **Màn hình SPI3 LCD (`SpiLcdDisplay`, 40MHz)**:
  - `MOSI = GPIO11`, `CLK = GPIO12`, `DC = GPIO10`, `RST = GPIO9`, `CS = GPIO46`, `Backlight PWM = GPIO13`
- **Ngoại vi & điều khiển**:
  - `BOOT_BUTTON_GPIO = GPIO0` (Nhấn khi phát nhạc để dừng nhạc và bật lại lắng nghe; nhấn khi idle để bật/tắt hội thoại)
  - `BUILTIN_LED_GPIO = GPIO48` (`SingleLed` WS2812 dùng RMT, bổ sung `BlinkForRobotWave()`)
  - `LAMP_GPIO = GPIO18` (`LampController`)
  - **4 Servo SG90**: Tay phải `GPIO45`, Chân phải `GPIO47`, Tay trái `GPIO21`, Chân trái `GPIO20`.

### 3.6. Lưu Trữ Bền Vững (`Settings` & `partitions/v2/16m.csv`)
- **NVS Flash** (thông qua lớp `Settings` trong `main/settings.*`):
  - `"board"`: lưu `uuid` thiết bị.
  - `"display"`: lưu `theme` (`"light"` / `"dark"`).
  - `"assets"`: lưu `download_url`.
  - `"music"`: lưu `server_url` cho `MyMusicPlayer` và làm fallback proxy cho `GeminiAi`.
  - `"gemini"`: lưu `api_key`, `model`, `proxy_url`.
  - `"wifi"` / `SsidManager`: thông tin SSID đã lưu và cấu hình Wi-Fi nâng cao.
- **Phân vùng `assets` (8MB tại `0x800000`)**: Dùng để mmap font, emoji, model ESP-SR (`Assets`) ở vùng đầu, và dành offset `7MB` cuối cho ảnh nền tùy chỉnh (`CustomBackground`).

---

## 4. Phân Tích Chi Tiết Thư Mục `myhandler/`

Thư mục `myhandler/` chứa toàn bộ các module tính năng tùy chỉnh được tác giả tách riêng khỏi core của XiaoZhi để dễ bảo trì và mở rộng.

### 4.1. Cách Tích Hợp Vào Hệ Thống Build & Codebase
1. **Build system (`main/CMakeLists.txt`)**:
   - Dòng `67–72`: Biên dịch trực tiếp 6 file nguồn: `my_music_player.cc`, `robot_servo_controller.cc`, `my_music_ui.cc`, `gemini_ai.cc`, `custom_background.cc`, `my_wifi_configuration_ap.cc`.
   - Dòng `77`: Thêm `${PROJECT_DIR}/myhandler` vào `INCLUDE_DIRS`.
   - Dòng `575–576`: Khi chọn `CONFIG_BOARD_TYPE_BREAD_COMPACT_WIFI_LCD`, nhúng `${PROJECT_DIR}/myhandler/image/background.rgb565` qua `EMBED_FILES` (tạo symbol `_binary_background_rgb565_start`).
2. **File gom header (`myhandler/my_handler.h`)**: Include 6 header của `myhandler/` để `compact_wifi_board_lcd.cc` chỉ cần `#include "my_handler.h"`.
3. **Cầu nối tương thích ngược (`main/boards/common/esp32_music.*`)**:
   - `my_music_player.h` khai báo `using Esp32Music = MyMusicPlayer;`.
   - `main/boards/common/esp32_music.h` chỉ còn `#include "my_music_player.h"` và `using AudioChunk = MyAudioChunk;`. Nhờ vậy, `Board` và `McpServer` vẫn khởi tạo và sử dụng `Esp32Music` như mặc định nhưng thực chất chạy toàn bộ logic của `MyMusicPlayer`.

---

### 4.2. Module 1: `MyMusicPlayer` (`my_music_player.h`, `my_music_player.cc`)

**Vai trò**: Trình phát nhạc streaming HTTP/MP3 có bộ đệm PSRAM, giải mã phần mềm Helix MP3, resample tần số mẫu, đồng bộ lời bài hát LRC và điều phối trạng thái âm thanh hệ thống.

#### Kiến trúc đa luồng & luồng dữ liệu
```mermaid
sequenceDiagram
    participant MCP as McpServer / AI
    participant MP as MyMusicPlayer
    participant Srv as Music Server (:5005)
    participant DL as download_thread_
    participant PL as play_thread_
    participant AS as AudioService
    participant UI as MyMusicUI

    MCP->>MP: Download(song, artist) / DownloadYoutube()
    MP->>Srv: GET /stream_pcm?song=...&artist=...
    Srv-->>MP: JSON {audio_url, lyric_url, song_name, artist_name}
    MP->>MP: StartStreaming(audio_url)
    MP->>UI: Show(song_name, artist_name)
    par Luồng tải & Luồng phát & Luồng lời
        MP->>DL: Spawn music_download (16KB stack)
        DL->>Srv: GET audio_url (Range: bytes=0-)
        DL->>DL: Đẩy MyAudioChunk vào audio_buffer_ (PSRAM, max 256KB)
    and
        MP->>PL: Spawn music_play (16KB stack)
        PL->>AS: AbortSpeaking + Tắt WakeWord & VoiceProcessing
        PL->>PL: Chờ buffer >= 32KB (MUSIC_MIN_BUFFER_SIZE)
        loop Từng frame MP3
            PL->>PL: SkipId3Tag -> MP3FindSyncWord -> MP3Decode (Helix)
            PL->>PL: Stereo->Mono + esp_ae_rate_cvt -> 24kHz
            PL->>AS: PushPcmToPlaybackQueue(pcm)
            PL->>UI: UpdatePlaybackProgress & UpdateSpectrum (mỗi 100ms)
            PL->>UI: UpdateLyrics (nếu khớp timestamp LRC)
        end
        PL->>AS: Chờ IsPlaybackIdle() (tối đa 5s) -> Bật lại WakeWord
        PL->>UI: Hide() -> Khôi phục màn hình mặc định
    and
        MP->>MP: (Nếu Download có lyric_url) Spawn music_lyric -> DownloadLyrics() & ParseLrc()
    end
```

#### Chi tiết kỹ thuật quan trọng:
- **Quản lý URL Server**: Đọc/ghi NVS namespace `"music"`, key `"server_url"`. Nếu chưa thiết lập, dùng `DEFAULT_MUSIC_SERVER_URL` (`"http://192.168.89.122:5005"`). Hỗ trợ `resolveMusicUrl()` để tự ghép đường dẫn tương đối `/audio/...` hoặc `/proxy_stream?...` vào `base_url`.
- **Quản lý bộ nhớ đệm (`audio_buffer_`)**: Dùng `std::queue<MyAudioChunk>` kết hợp `std::mutex` và `std::condition_variable`.
  - Cấp phát chunk 1KB ưu tiên PSRAM (`MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT`).
  - Backpressure: Chờ tối đa 500ms nếu `buffer_size_ >= MUSIC_MAX_BUFFER_SIZE` (256KB). Chỉ bắt đầu giải mã khi `buffer_size_ >= MUSIC_MIN_BUFFER_SIZE` (32KB) hoặc tải xong.
- **Tránh tràn Stack trên ESP32-S3**:
  - `mp3_input_buffer` (8192 bytes) và `pcm_buffer` (2304 `int16_t` = 4608 bytes) được cấp phát động trên PSRAM/Heap thay vì stack; cả `music_download` và `music_play` được cấu hình `stack_size = 16384`, `prio = 5` qua `esp_pthread_set_cfg`.
- **Giải mã & Resample**:
  - Dùng `chmorgan/esp-libhelix-mp3` (`MP3InitDecoder`, `MP3FindSyncWord`, `MP3Decode`, `MP3GetLastFrameInfo`).
  - Hỗ trợ trộn Stereo về Mono và dùng `esp_ae_rate_cvt` (`ESP_AE_RATE_CVT_PERF_TYPE_SPEED`, `complexity = 2`) chuyển từ sample rate của MP3 (thường 44.1kHz) về `codec->output_sample_rate()` (24kHz).
- **Đồng bộ Lyrics (`.lrc`)**: `ParseLrc()` phân tích định dạng `[mm:ss.xx] text`, sắp xếp theo timestamp ms; `UpdateLyricDisplay()` bù trước +500ms (`current_play_time_ms_ + 500`) để khớp độ trễ buffer I2S.
- **Tương tác với AI Voice**: Khi bắt đầu phát, gọi `app.AbortSpeaking(kAbortReasonNone)`, tắt `WakeWordDetection` và `VoiceProcessing`, đưa state về `kDeviceStateIdle`. Khi dừng (`StopStreaming()` hoặc phát hết bài), bật lại cả hai.

---

### 4.3. Module 2: `MyMusicUI` (`my_music_ui.h`, `my_music_ui.cc`)

**Vai trò**: Cung cấp một màn hình LVGL độc lập, giao diện Dark Obsidian chuyên dụng cho trình phát nhạc (tách khỏi màn hình chat robot mặc định).

#### Cơ chế hoạt động:
- **Chuyển đổi màn hình an toàn**:
  - `CreateWidgets()` tạo một root screen mới (`music_screen_ = lv_obj_create(NULL)`) và lưu lại màn hình đang hoạt động vào `default_screen_`.
  - `Show()` gọi `lv_screen_load(music_screen_)`; `Hide()` gọi `lv_screen_load(default_screen_)`. Mọi hàm (`Show`, `Hide`, `UpdateLyrics`, `UpdatePlaybackProgress`, `UpdateSpectrum`) đều dùng `DisplayLockGuard lock(display)` để bảo vệ LVGL thread-safety.
  - Tự động nhận diện màn hình dọc/ngang (`is_portrait = screen_h >= screen_w`) và kế thừa `LvglTheme::text_font()` để hiển thị tiếng Việt có dấu chuẩn xác.
- **6 khu vực giao diện trên `music_screen_`**:
  1. **Header (`top_box_`)**: Tiêu đề `🎵 NOW PLAYING` và huy hiệu pill `Hi-Fi`.
  2. **Vinyl Disc (`disc_outer_`, `disc_middle_`, `disc_inner_`)**: Đĩa than đồng tâm 3 lớp với biểu tượng `♫`; viền ngoài tự luân phiên 4 màu (`0x06B6D4`, `0x8B5CF6`, `0x38BDF8`, `0x10B981`) mỗi 3 bước cập nhật.
  3. **9-Band Equalizer (`spectrum_bars_[9]`)**: 9 cột bo tròn (Cyan → Sky → Emerald → Purple peak). `UpdateSpectrum()` chia mảng PCM thành 9 bin, tính trị tuyệt đối biên độ trung bình và ánh xạ sang chiều cao `4..22 px` (hoặc chạy sóng 4-frame giả lập khi không có PCM).
  4. **Metadata (`meta_box_`)**: Tên bài hát (trắng) và ca sĩ (vàng Amber), chế độ `LV_LABEL_LONG_SCROLL_CIRCULAR` tự cuộn ngang nếu tên dài.
  5. **Progress & Time (`prog_box_`)**: Thanh `lv_bar` mô phỏng chu kỳ tiến độ (`(total_sec % 180) * 100 / 180`), đồng hồ `MM:SS` (chỉ vẽ lại khi `total_sec != last_sec_`) và nhãn `● HQ AUDIO` / `STEREO`.
  6. **Lyrics Card (`lyrics_box_`)**: Thẻ bo góc hiển thị từng câu lời bài hát cuộn tròn màu xanh ngọc (`0x6EE7B7`).

---

### 4.4. Module 3: `RobotServoController` (`robot_servo_controller.h`, `robot_servo_controller.cc`)

**Vai trò**: Điều khiển chuyển động của robot hình người 4 bậc tự do (4 servo SG90: 2 tay, 2 chân) chạy bất đồng bộ trên FreeRTOS task riêng.

#### Cấu hình phần cứng & PWM (LEDC):
- Sử dụng `LEDC_LOW_SPEED_MODE`, `LEDC_TIMER_1`, độ phân giải `LEDC_TIMER_14_BIT`, tần số `50 Hz` (chu kỳ 20ms).
- Công thức quy đổi góc `0..180°` sang độ rộng xung `500..2500 µs`:
  $$\text{pulse\_us} = 500 + \frac{\text{angle} \times (2500 - 500)}{180}$$
  $$\text{duty} = \frac{\text{pulse\_us} \times 2^{14} \times 50}{1\,000\,000}$$

| Khớp (`RobotServo`) | Macro GPIO mặc định | Kênh LEDC | Góc mặc định |
| :--- | :--- | :--- | :--- |
| `kRightArm` (Tay phải) | `SERVO_RIGHT_ARM_GPIO` (`GPIO_NUM_45`) | `LEDC_CHANNEL_4` | `90°` |
| `kRightLeg` (Chân phải) | `SERVO_RIGHT_LEG_GPIO` (`GPIO_NUM_47`) | `LEDC_CHANNEL_5` | `90°` |
| `kLeftArm` (Tay trái) | `SERVO_LEFT_ARM_GPIO` (`GPIO_NUM_21`) | `LEDC_CHANNEL_6` | `90°` |
| `kLeftLeg` (Chân trái) | `SERVO_LEFT_LEG_GPIO` (`GPIO_NUM_20`) | `LEDC_CHANNEL_7` | `90°` |

#### Thiết kế phần mềm & hành động:
- **Khởi tạo lười (Lazy Init)**: `EnsureInitialized()` chỉ cấu hình LEDC timer/channel khi nhận lệnh đầu tiên, đặt toàn bộ về `90°`.
- **Task bất đồng bộ (`robot_motion`)**: Chạy trên Core `1`, stack `4096`, prio `5`, chờ tín hiệu `ulTaskNotifyTake()`. Nhờ đó MCP tool trả về ngay lập tức mà không block AI/mạng.
- **Nội suy mượt (`SmoothMoveTo`)**: Chia chuyển động từ `current_angles_` đến góc đích thành các bước `20 ms`, kiểm tra cờ nguyên tử `stop_requested_` ở mỗi bước để dừng khẩn cấp.
- **Tập lệnh hỗ trợ**:
  - `MovePart(part, direction)`: `part` ∈ {`right_arm`, `right_leg`, `left_arm`, `left_leg`, `arms`, `legs`, `all`}; `direction` ∈ {`up` (45°), `down` (135°), `center` (90°)}.
  - `StartAction(action, steps, speed_ms)` (`steps` giới hạn 1..50, `speed_ms` giới hạn 80..1500ms): hỗ trợ `stand`/`home`, `sit`, `bow`, `hands_up`/`arms_up`, `hands_down`/`arms_down`, `greet`/`wave`, `wave_left`, `wave_both`, `cheer`, `walk_forward`/`walk`, `walk_backward`, `turn_left`, `turn_right`, `dance`, `warmup`, hoặc bất kỳ chuỗi nào khác sẽ về tư thế đứng `90°`.
  - Khi gọi `self.robot.action` với `greet`/`wave` hoặc `self.robot.set_pose` với `greet`, `CompactWifiBoardLCD` phối hợp gọi thêm `SingleLed::BlinkForRobotWave()` để nháy LED xanh dương đồng bộ.

---

### 4.5. Module 4: `GeminiAi` (`gemini_ai.h`, `gemini_ai.cc`)

**Vai trò**: Tích hợp trực tiếp mô hình Google Gemini AI vào thiết bị qua các MCP tool `self.gemini.ask`, `self.gemini.set_key`, `self.gemini.set_model`, với cơ chế fallback qua LAN proxy.

#### Cơ chế hoạt động (`GeminiAi::Ask`):
1. **Hiển thị phản hồi tức thì**: Cập nhật `Display`: status `"🤖 Đang hỏi Gemini..."`, emotion `"thinking"`, chat message `"❓ <question>"`.
2. **Đọc cấu hình NVS (`"gemini"`)**: Lấy `api_key` (mặc định `DEFAULT_GEMINI_API_KEY`), `model` (mặc định `gemini-2.5-flash`), và `proxy_url` (nếu rỗng thì lấy từ NVS `"music"`/`"server_url"`, fallback cuối `"http://192.168.165.122:5005"`).
3. **Tầng 1 — Gọi trực tiếp HTTPS (`QueryDirect`)**:
   - Tạo `http = network->CreateHttp(3)`, timeout `12000 ms`.
   - `POST https://generativelanguage.googleapis.com/v1beta/models/<model>:generateContent?key=<key>` với JSON `contents` + `generationConfig` (`temperature: 0.7`, `maxOutputTokens: 800`).
   - Parse `candidates[0].content.parts[0].text`.
4. **Tầng 2 — Fallback qua LAN Proxy (`QueryProxy`)**:
   - Nếu `QueryDirect` thất bại (lỗi DNS/TLS/mạng), gửi `GET <proxy_url>/gemini_ask?q=<encoded>&model=<encoded>` tới `music_server/server.py` (port 5005), parse trường `"answer"`.
5. **Trả kết quả**: Cập nhật lại `Display` (`"Sẵn sàng"`, `"neutral"`, chat message câu trả lời) và trả về JSON cho `McpServer`.

---

### 4.6. Module 5: `CustomBackground` & `image/` (`custom_background.*`, `image/background.rgb565`)

**Vai trò**: Cho phép người dùng thay đổi hình nền LCD (240×320 RGB565 = 153,600 bytes) qua trình duyệt web mà không cần biên dịch hay nạp lại firmware.

#### Cơ chế lưu trữ & hiển thị:
- **Bố cục trong Flash**: Lưu vào phân vùng `"assets"` tại offset `kFlashOffset = 7 * 1024 * 1024` (tức 1MB cuối cùng của phân vùng `assets` 8MB trong `partitions/v2/16m.csv`).
- **Định dạng Header (`CustomBgHeader`, 28 bytes)**:
  - `magic`: `0x585A4247` (`"XZBG"`)
  - `width`: `240`, `height`: `320`, `data_size`: `153600`
  - `checksum`: Tổng giá trị tất cả 153,600 bytes dữ liệu ảnh
  - `reserved[12]`
- **Nạp khi khởi động (`Initialize`)**:
  - Kiểm tra `CustomBgHeader` tại offset 7MB. Nếu hợp lệ và khớp `checksum`, cấp phát 153,600 bytes trên **PSRAM** (`MALLOC_CAP_SPIRAM`), đọc dữ liệu vào `custom_pixels_`, tạo `DynamicRgb565Image : public LvglImage` và gắn vào cả hai theme `"light"` và `"dark"` trong `LvglThemeManager` (`ApplyImageToThemes`).
  - Nếu chưa có ảnh tùy chỉnh hoặc checksum sai, dùng con trỏ ảnh nhúng trong Flash firmware (`background_rgb565_start` từ `myhandler/image/background.rgb565`).
- **Cập nhật nóng & HTTP API (`RegisterHttpRoutes`)**:
  - `POST /background/upload`: Kiểm tra `content_len == 153600`, đọc toàn bộ stream vào PSRAM, xóa theo bội số sector 4KB và ghi header + pixel vào flash, sau đó gọi `RefreshDisplay()` (`lcd->SetTheme(...)`) để đổi nền ngay lập tức.
  - `POST /background/reset`: Xóa 4KB đầu tại `kFlashOffset`, giải phóng `custom_pixels_`, khôi phục ảnh mặc định.
  - `GET /background/info`: Trả JSON `{"success":true,"has_custom":...,"width":240,"height":320}`.
  - `GET /background/current`: Gửi ảnh RGB565 hiện tại theo từng chunk 4KB (`application/octet-stream`) để giao diện web vẽ lại lên `<canvas>`.

---

### 4.7. Module 6: `MyWifiConfigurationAp` & `wifi_config_html.h` (`my_wifi_configuration_ap.*`, `wifi_config_html.h`)

**Vai trò**: Thay thế cổng cấu hình Wi-Fi AP mặc định của `WifiBoard` bằng một Captive Portal Web UI tùy chỉnh tại `http://192.168.4.1`, tích hợp 3 chức năng: cấu hình Wi-Fi, đổi hình nền LCD, và cấu hình Music Server LAN.

#### Cơ chế hoạt động:
- **Điểm móc vào hệ thống**: `CompactWifiBoardLCD::StartWifiConfigMode()` override phương thức ảo của `WifiBoard`, gọi `WifiManager::GetInstance().StopStation()` và khởi chạy `MyWifiConfigurationAp::GetInstance().Start()`. Khi cấu hình xong (`on_exit_requested_`), board gọi `OnNetworkEvent(NetworkEvent::WifiConfigModeExit)` để `WifiBoard` thử kết nối lại Wi-Fi (`TryWifiConnect()`).
- **Mạng & Captive Portal**:
  - Tạo SoftAP chuẩn `WIFI_MODE_APSTA` với SSID `Xiaozhi-XXXX` (2 byte cuối MAC SoftAP), IP tĩnh `192.168.4.1/24`, bật DHCP server và `DnsServer` chuyển hướng DNS.
  - Khởi động bộ quét Wi-Fi nền mỗi 10 giây (`esp_timer` `my_wifi_scan_timer`), trừ khi đang trong quá trình thử kết nối (`is_connecting_`).
- **HTTP Endpoints trên cổng 80 (`httpd_uri_match_wildcard`)**:

| Method & URI | Chức năng |
| :--- | :--- |
| `GET /` | Trả về toàn bộ SPA HTML/CSS/JS từ `kConfigHtml` (`wifi_config_html.h`), hỗ trợ 3 ngôn ngữ (`vi`, `en`, `zh`) và Dark/Light mode tự động. |
| `GET /scan` | Trả JSON danh sách các mạng Wi-Fi quét được (`ssid`, `rssi`, `authmode`). |
| `POST /submit` | Nhận JSON `{ssid, password}`, gọi `ConnectToWifi()` (tối đa 2 lần thử, timeout 10s/lần); nếu thành công thì ngắt STA tạm, lưu qua `SsidManager::AddSsid()`, và tạo task `"cfg_exit"` đợi 1s rồi gọi `Stop()` + `on_exit_requested_()`. |
| `GET /saved/list` & `GET /saved/delete?index=` | Liệt kê và xóa các mạng Wi-Fi đã lưu trong `SsidManager`. |
| `GET /music/server` & `POST /music/server` | Đọc và lưu `server_url` vào NVS namespace `"music"`. |
| `POST /exit` | Thoát chế độ cấu hình AP sau 500ms. |
| `/background/*` | 4 endpoint của `CustomBackground` (`upload`, `reset`, `info`, `current`). |
| Captive URLs (`/hotspot-detect.html`, `/generate_204*`, `/ncsi.txt`, ...) | Trả `302 Found` chuyển hướng về `http://192.168.4.1/` để điện thoại tự bật trang cấu hình. |
- **Xử lý ảnh phía trình duyệt (`wifi_config_html.h`)**: Khi người dùng chọn ảnh bất kỳ (JPG/PNG/WebP/BMP) ở Tab Hình nền, JavaScript dùng `<canvas>` 240×320 để crop căn giữa giữ đúng tỷ lệ, lấy `ImageData` và nén từng pixel RGBA sang RGB565 little-endian (153,600 bytes) ngay trên thiết bị người dùng trước khi `POST` thô lên ESP32, giúp ESP32 không cần bộ giải mã PNG/JPG nặng nề khi đang chạy AP Webserver.

---

## 5. Hệ Thống Phụ Trợ LAN: `music_server/`

Thư mục `music_server/` (`server.py`, `start_server.bat`, `requirements.txt`, `music/`, `lyrics/`) là backend Python đa luồng (`ThreadingHTTPServer`, cổng `5005`) đồng hành trực tiếp với `MyMusicPlayer` và `GeminiAi`:

- **Endpoint `GET /stream_pcm`**: Tìm bài hát theo thứ tự ưu tiên:
  1. **Local MP3** trong `music_server/music/` (so khớp tiếng Việt không dấu `remove_accents`, kèm file `.lrc` cùng tên trong `lyrics/` nếu có).
  2. **YouTube** (nếu `source=youtube` hoặc fallback ở bước 4): dùng `yt-dlp` lấy stream gốc, rồi `handle_proxy_stream` gọi FFmpeg transcode real-time sang MP3 chuẩn ESP32 (`libmp3lame`, 44100Hz, stereo, 128kbps).
  3. **Zing MP3 v2**: tìm qua `ac.mp3.zing.vn` và lấy link MP3 128kbps có chữ ký `HMAC-SHA512`.
  - **Auto-cache**: Khi stream qua `/proxy_stream` (YouTube hoặc Zing MP3), server vừa gửi cho ESP32 vừa ghi vào `music_server/music/<title>.mp3` (nếu nhận > 100KB) để lần sau phát offline tức thì.
- **Endpoint `GET /audio/<file>` & `GET /lyrics/<file>`**: Phục vụ file tĩnh có hỗ trợ HTTP `Range` (`206 Partial Content`).
- **Endpoint `GET /gemini_ask`**: Nhận `q` và `model`, gọi Google Gemini API thay cho ESP32 khi dùng chế độ proxy.
- **DNS Patch**: Tự động ghi đè `socket.getaddrinfo` với fallback UDP DNS (`8.8.8.8`, `1.1.1.1`) và Cloudflare DoH để tránh lỗi phân giải tên miền trên Windows.
- **Web Dashboard (`GET /`)**: Giao diện web hiển thị IP cấu hình, trạng thái `yt-dlp` / `requests` / `ffmpeg`, công cụ test `/stream_pcm` và danh sách nhạc local.

---

## 6. Ghi Nhận Kỹ Thuật & Điểm Cần Lưu Ý Khi Bảo Trì

Qua quá trình đọc mã nguồn thực tế, có một số điểm phụ thuộc và hành vi kỹ thuật quan trọng cần lưu ý:

1. **Ràng buộc bộ nhớ Flash của `CustomBackground`**:
   - `kFlashOffset = 7 * 1024 * 1024` nằm cố định tại mốc 7MB trong phân vùng `assets`. Cấu hình này hoạt động đúng với `partitions/v2/16m.csv` (`assets` = 8MB), nhưng **không tương thích** với `partitions/v2/8m.csv` (`assets` = 2MB) và có thể bị ghi đè nếu gói `assets.bin` vượt quá 7MB.
2. **Đồng bộ Lyrics khi phát YouTube**:
   - `MyMusicPlayer::Download()` khởi tạo `lyric_thread_` nếu server trả về `lyric_url`, nhưng `MyMusicPlayer::DownloadYoutube()` không có đoạn khởi tạo `lyric_thread_` (và `server.py` hiện cũng trả `lyric_url: ""` cho nguồn YouTube/Zing MP3). Ngoài ra, `LyricDisplayThread()` chỉ tải `.lrc` một lần rồi sleep theo vòng `while (is_lyric_running_)`, còn việc cập nhật từng dòng lời thực tế được gọi từ `PlayAudioStream()`.
3. **Chuyển màn hình `MyMusicUI` & trạng thái `default_screen_`**:
   - Trong khi phát nhạc, `MyMusicPlayer::UpdateMusicUI()` vừa chuyển sang `music_screen_` của `MyMusicUI`, vừa gọi `display->SetStatus / SetEmotion / SetChatMessage` lên `Display` gốc (tác động ngầm tới `default_screen_`).
4. **URL mặc định & API Key**:
   - URL mặc định giữa `MyMusicPlayer` (`http://192.168.89.122:5005`) và fallback của `GeminiAi::GetProxyUrl()` (`http://192.168.165.122:5005`) khác IP subnet, tuy nhiên cả hai đều ưu tiên đọc từ NVS `"music"`/`"server_url"` sau khi người dùng cấu hình qua Web Portal hoặc MCP tool `self.music.set_server`.
   - `DEFAULT_GEMINI_API_KEY` hiện đang được hardcode trong `myhandler/gemini_ai.h` và `music_server/server.py`; nên chuyển sang cấu hình ngoài (`Kconfig` / biến môi trường) trước khi public mã nguồn.
5. **Form Nâng cao & Redirect trên Captive Portal (`wifi_config_html.h`)**:
   - Trong Tab Nâng cao, `submitAdvanced()` hiện mới gửi `POST /music/server`; các ô `adv_ota`, `adv_power`, `adv_sleep` trên HTML chưa gửi request về `MyWifiConfigurationAp` (dù phía C++ đã có sẵn code đọc các key `"ota_url"`, `"max_tx_power"`, `"remember_bssid"`, `"sleep_mode"` từ NVS `"wifi"`).
   - Sau khi `POST /submit` thành công, JS chuyển hướng tới `/done.html` trong khi server không đăng ký handler `/done.html` (SoftAP sẽ tắt sau 1 giây để board chuyển về chế độ STA).
6. **Thread-safety trong `RobotServoController`**:
   - `MovePart()`/`SetAngle()` gọi `WriteAngle()` trực tiếp từ ngữ cảnh caller (MCP/main task), trong khi `StartAction()` chạy trên task `robot_motion`. Nếu gọi đồng thời `Stop()`/`StartAction()` với `SetAngle()` có thể cập nhật `current_angles_` hoặc LEDC channel chồng lấn nhau.
