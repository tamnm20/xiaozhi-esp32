#ifndef WIFI_CONFIG_HTML_H
#define WIFI_CONFIG_HTML_H

static const char kConfigHtml[] = R"rawhtml(<!DOCTYPE html>
<html>
<head>
    <title>XiaoZhi Configuration</title>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1, user-scalable=no">
    <style>
        :root {
            --accent: #2563eb;
            --accent-hover: #1d4ed8;
            --accent-soft: rgba(37, 99, 235, 0.10);
            --bg-grad-1: #eef2ff;
            --bg-grad-2: #e0f2fe;
            --surface: #ffffff;
            --surface-muted: #f5f7fb;
            --border: #e2e8f0;
            --border-strong: #cbd5e1;
            --text: #0f172a;
            --text-muted: #64748b;
            --danger: #dc2626;
            --success: #16a34a;
            --radius: 14px;
            --radius-sm: 10px;
            --shadow: 0 10px 30px rgba(15, 23, 42, 0.08), 0 2px 6px rgba(15, 23, 42, 0.04);
        }
        @media (prefers-color-scheme: dark) {
            :root {
                --accent: #60a5fa;
                --accent-hover: #93c5fd;
                --accent-soft: rgba(96, 165, 250, 0.16);
                --bg-grad-1: #0b1220;
                --bg-grad-2: #111827;
                --surface: #1e293b;
                --surface-muted: #18233a;
                --border: #334155;
                --border-strong: #475569;
                --text: #e2e8f0;
                --text-muted: #94a3b8;
                --danger: #f87171;
                --success: #4ade80;
                --shadow: 0 12px 34px rgba(0, 0, 0, 0.45);
            }
        }
        * { box-sizing: border-box; margin: 0; padding: 0; }
        body {
            font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Helvetica, Arial, sans-serif;
            padding: 12px 16px 32px;
            color: var(--text);
            background: linear-gradient(160deg, var(--bg-grad-1), var(--bg-grad-2));
            background-attachment: fixed;
            min-height: 100vh;
        }
        .page { max-width: 460px; margin: 0 auto; }
        .app-header {
            display: flex; align-items: center; justify-content: space-between;
            margin: 8px 4px 14px;
        }
        .header-title { display: flex; align-items: center; gap: 10px; font-weight: 700; font-size: 18px; }
        .logo-box {
            width: 32px; height: 32px; border-radius: 9px; background: var(--accent);
            color: #fff; display: flex; align-items: center; justify-content: center;
        }
        .lang-select {
            padding: 6px 10px; border-radius: 8px; border: 1px solid var(--border);
            background: var(--surface); color: var(--text); font-size: 13px; outline: none;
        }
        .card {
            background: var(--surface); border: 1px solid var(--border);
            border-radius: var(--radius); box-shadow: var(--shadow); overflow: hidden;
        }
        .tabs {
            display: flex; gap: 4px; padding: 6px; background: var(--surface-muted);
            border-bottom: 1px solid var(--border);
        }
        .tab {
            flex: 1; padding: 10px 8px; text-align: center; font-size: 13px; font-weight: 600;
            color: var(--text-muted); border-radius: 9px; cursor: pointer; border: none;
            background: transparent; transition: all 0.15s;
        }
        .tab.active { background: var(--surface); color: var(--accent); box-shadow: var(--shadow); }
        .tab-content { display: none; padding: 20px; }
        .tab-content.active { display: block; }
        h3 {
            font-size: 13px; font-weight: 600; text-transform: uppercase;
            letter-spacing: 0.03em; color: var(--text-muted); margin-bottom: 12px;
        }
        label { display: block; margin-bottom: 6px; font-size: 13px; font-weight: 500; color: var(--text-muted); }
        input[type="text"], input[type="password"], select {
            width: 100%; padding: 11px 12px; font-size: 15px; color: var(--text);
            background: var(--surface-muted); border: 1px solid var(--border);
            border-radius: var(--radius-sm); outline: none; margin-bottom: 14px;
        }
        input:focus, select:focus {
            border-color: var(--accent); background: var(--surface);
            box-shadow: 0 0 0 3px var(--accent-soft);
        }
        .btn-primary {
            width: 100%; background: var(--accent); color: #fff; border: none;
            border-radius: var(--radius-sm); padding: 13px; font-size: 15px;
            font-weight: 600; cursor: pointer; transition: all 0.15s;
        }
        .btn-primary:hover { background: var(--accent-hover); }
        .btn-primary:disabled { opacity: 0.5; cursor: not-allowed; }
        .btn-outline {
            width: 100%; background: transparent; color: var(--text-muted);
            border: 1px solid var(--border); border-radius: var(--radius-sm);
            padding: 10px; font-size: 13px; font-weight: 500; cursor: pointer;
        }
        .ap-item {
            display: flex; align-items: center; justify-content: space-between;
            padding: 10px 12px; background: var(--surface-muted); border: 1px solid var(--border);
            border-radius: var(--radius-sm); margin-bottom: 6px; cursor: pointer;
        }
        .ap-item:hover { border-color: var(--accent); background: var(--surface); }
        .ap-ssid { font-weight: 600; font-size: 14px; }
        .ap-rssi { font-size: 12px; color: var(--text-muted); }
        .saved-item {
            display: flex; align-items: center; justify-content: space-between;
            padding: 8px 12px; background: var(--surface-muted); border: 1px solid var(--border);
            border-radius: var(--radius-sm); margin-bottom: 6px; font-size: 13px;
        }
        .saved-del { color: var(--danger); cursor: pointer; font-weight: bold; padding: 4px 8px; }
        .tip-box {
            background: var(--surface-muted); border: 1px solid var(--border);
            border-radius: var(--radius-sm); padding: 10px 12px; margin-bottom: 14px;
            font-size: 12px; line-height: 1.5; color: var(--text-muted);
        }
        .toast {
            position: fixed; bottom: 20px; left: 50%; transform: translateX(-50%);
            background: rgba(15, 23, 42, 0.9); color: #fff; padding: 10px 18px;
            border-radius: 20px; font-size: 13px; opacity: 0; pointer-events: none;
            transition: opacity 0.2s; z-index: 1000; box-shadow: 0 4px 12px rgba(0,0,0,0.2);
        }
        .toast.show { opacity: 1; }
    </style>
</head>
<body>
    <div class="page">
        <header class="app-header">
            <div class="header-title">
                <div class="logo-box">
                    <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M5 12.55a11 11 0 0 1 14.08 0M1.42 9a16 16 0 0 1 21.16 0M8.53 16.11a6 6 0 0 1 6.95 0M12 20h.01"/></svg>
                </div>
                <span>XiaoZhi</span>
            </div>
            <select class="lang-select" id="lang_select" onchange="switchLang(this.value)">
                <option value="vi">Tiếng Việt</option>
                <option value="en">English</option>
                <option value="zh">中文</option>
            </select>
        </header>

        <div class="card">
            <!-- Tabs -->
            <div class="tabs">
                <button type="button" class="tab active" onclick="switchTab('wifi')" id="tab_btn_wifi">Cấu hình Wi-Fi</button>
                <button type="button" class="tab" onclick="switchTab('bg')" id="tab_btn_bg">Hình nền LCD</button>
                <button type="button" class="tab" onclick="switchTab('adv')" id="tab_btn_adv">Nâng cao</button>
            </div>

            <!-- Tab 1: Wi-Fi -->
            <div id="tab-wifi" class="tab-content active">
                <div id="saved_section" style="display: none; margin-bottom: 16px;">
                    <h3 id="txt_saved_title">Wi-Fi Đã Lưu</h3>
                    <div id="saved_list"></div>
                </div>

                <h3 id="txt_connect_title">Kết nối Wi-Fi mới</h3>
                <form id="wifi_form" onsubmit="submitWifi(event)">
                    <label id="lbl_ssid">Tên Wi-Fi (SSID):</label>
                    <input type="text" id="wifi_ssid" required placeholder="Chọn từ danh sách hoặc nhập tên...">
                    <label id="lbl_pwd">Mật khẩu:</label>
                    <input type="password" id="wifi_pwd" placeholder="Nhập mật khẩu Wi-Fi...">
                    <button type="submit" class="btn-primary" id="btn_connect">Kết nối</button>
                </form>

                <div style="margin-top: 20px;">
                    <div style="display: flex; justify-content: space-between; align-items: center; margin-bottom: 8px;">
                        <h3 id="txt_scan_title" style="margin: 0;">Danh sách Wi-Fi xung quanh</h3>
                        <span id="scan_status" style="font-size: 12px; color: var(--accent); cursor: pointer;" onclick="loadScanList()">🔄 Quét lại</span>
                    </div>
                    <div id="ap_list" style="max-height: 220px; overflow-y: auto;">
                        <div style="text-align: center; padding: 20px; color: var(--text-muted); font-size: 13px;">Đang quét...</div>
                    </div>
                </div>
            </div>

            <!-- Tab 2: Hình nền (Background) -->
            <div id="tab-bg" class="tab-content">
                <h3 id="txt_bg_title">Cài đặt hình nền LCD (240x320)</h3>
                <p style="font-size: 13px; color: var(--text-muted); margin-bottom: 14px;" id="txt_bg_desc">
                    Chọn ảnh bất kỳ từ điện thoại hoặc máy tính. Ảnh sẽ được tự động căn chỉnh và chuyển đổi tương thích với màn hình LCD 240x320.
                </p>

                <!-- Full Touch Overlay File Picker Button -->
                <div style="position: relative; width: 100%; margin-bottom: 12px; overflow: hidden; border-radius: var(--radius-sm);">
                    <div style="width: 100%; padding: 14px; background: var(--surface-muted); border: 2px dashed var(--accent); border-radius: var(--radius-sm); color: var(--accent); font-weight: 600; display: flex; align-items: center; justify-content: center; gap: 8px;">
                        <svg width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="3" y="3" width="18" height="18" rx="2" ry="2"/><circle cx="8.5" cy="8.5" r="1.5"/><polyline points="21 15 16 10 5 21"/></svg>
                        <span id="txt_select_btn">📁 Bấm vào đây để chọn ảnh</span>
                    </div>
                    <input type="file" id="bg_file_input" accept="image/*,image/jpeg,image/png,image/webp,.jpg,.jpeg,.png,.webp,.bmp" style="position: absolute; top: 0; left: 0; width: 100%; height: 100%; opacity: 0; cursor: pointer; z-index: 10;" onchange="handleImagePicked(event)">
                </div>

                <div class="tip-box" id="txt_mobile_tip">
                    💡 <b>Mẹo trên điện thoại:</b> Nếu bạn đang xem trang này trên cửa sổ đăng nhập tự động của Wi-Fi và không mở được thư viện ảnh, hãy mở trình duyệt <b>Safari</b> hoặc <b>Chrome</b> rồi truy cập vào <b>http://192.168.4.1</b>.
                </div>

                <!-- Live Preview Mockup -->
                <div style="display: flex; flex-direction: column; align-items: center; margin-bottom: 16px;">
                    <div style="font-size: 12px; font-weight: 500; color: var(--text-muted); margin-bottom: 8px;" id="txt_preview_hint">
                        Xem trước trên màn hình LCD (240 x 320)
                    </div>
                    <div style="width: 180px; height: 240px; border-radius: 12px; border: 3px solid var(--border-strong); overflow: hidden; background: #111; box-shadow: 0 6px 18px rgba(0,0,0,0.2); display: flex; align-items: center; justify-content: center;">
                        <canvas id="bg_canvas" width="240" height="320" style="width: 100%; height: 100%; object-fit: contain;"></canvas>
                    </div>
                    <div id="bg_file_info" style="font-size: 12px; color: var(--text-muted); margin-top: 8px;">Chưa chọn ảnh mới</div>
                </div>

                <div style="display: flex; flex-direction: column; gap: 10px;">
                    <button type="button" class="btn-primary" id="btn_save_bg" onclick="uploadBackground()" disabled style="opacity: 0.5;">
                        <span id="txt_save_btn">🚀 Lưu & Cài làm hình nền</span>
                    </button>
                    <button type="button" class="btn-outline" id="btn_reset_bg" onclick="resetBackground()">
                        <span id="txt_reset_btn">↺ Khôi phục hình nền gốc</span>
                    </button>
                </div>
                <div id="bg_status_msg" style="margin-top: 12px; text-align: center; font-size: 13px; font-weight: 500; min-height: 20px;"></div>
            </div>

            <!-- Tab 3: Nâng cao (Advanced) -->
            <div id="tab-adv" class="tab-content">
                <h3 id="txt_adv_title">Tùy chọn nâng cao</h3>
                <form id="adv_form" onsubmit="submitAdvanced(event)">
                    <label id="lbl_online_music_server" style="color: var(--accent); font-weight: 600;">🌐 Music Server trực tuyến (tùy chọn - ưu tiên tìm trước):</label>
                    <input type="text" id="adv_online_music_server" placeholder="https://your-music-server.onrender.com (bỏ trống nếu không dùng)">
                    <p style="font-size: 12px; color: var(--text-muted); margin-top: -8px; margin-bottom: 12px;">
                        Nếu có server trực tuyến (/stream_pcm), ESP32 sẽ tìm ở đây trước; không thấy hoặc mất kết nối sẽ tự lùi về Server Local bên dưới.
                    </p>

                    <label id="lbl_music_server" style="color: var(--accent); font-weight: 600;">🎵 Music Server Local / Dự phòng (URL):</label>
                    <input type="text" id="adv_music_server" placeholder="http://192.168.165.89:5005">
                    <p style="font-size: 12px; color: var(--text-muted); margin-top: -8px; margin-bottom: 12px;">
                        Nhập địa chỉ IP máy tính đang chạy Music Server (cổng 5005). Ví dụ: http://192.168.165.89:5005
                    </p>

                    <label id="lbl_ota">Địa chỉ OTA tùy chỉnh:</label>
                    <input type="text" id="adv_ota" placeholder="https://...">

                    <label id="lbl_power">Công suất phát Wi-Fi (TX Power):</label>
                    <select id="adv_power">
                        <option value="80">20 dBm (Mạnh nhất)</option>
                        <option value="72">18 dBm</option>
                        <option value="60">15 dBm</option>
                        <option value="44">11 dBm</option>
                        <option value="20">5 dBm</option>
                    </select>

                    <div style="display: flex; align-items: center; justify-content: space-between; margin-bottom: 16px;">
                        <label for="adv_sleep" style="margin: 0;" id="lbl_sleep">Bật chế độ tiết kiệm năng lượng (Sleep):</label>
                        <input type="checkbox" id="adv_sleep" style="width: 18px; height: 18px;">
                    </div>

                    <button type="submit" class="btn-primary" id="btn_save_adv">Lưu cấu hình nâng cao</button>
                </form>

                <div style="margin-top: 16px;">
                    <button type="button" class="btn-outline" onclick="exitConfigMode()" style="color: var(--danger); border-color: var(--danger);">
                        🚪 Thoát chế độ cấu hình Wi-Fi
                    </button>
                </div>
            </div>
        </div>
    </div>

    <div class="toast" id="toast_msg"></div>

    <script>
        const dict = {
            vi: {
                wifi_tab: "Cấu hình Wi-Fi", bg_tab: "Hình nền LCD", adv_tab: "Nâng cao",
                saved_title: "Wi-Fi Đã Lưu", connect_title: "Kết nối Wi-Fi mới",
                lbl_ssid: "Tên Wi-Fi (SSID):", lbl_pwd: "Mật khẩu:", btn_connect: "Kết nối",
                scan_title: "Danh sách Wi-Fi xung quanh",
                bg_title: "Cài đặt hình nền LCD (240x320)",
                bg_desc: "Chọn ảnh bất kỳ từ điện thoại hoặc máy tính. Ảnh sẽ được tự động căn chỉnh và chuyển đổi tương thích với màn hình LCD 240x320.",
                select_btn: "📁 Bấm vào đây để chọn ảnh",
                preview_hint: "Xem trước trên màn hình LCD (240 x 320)",
                save_btn: "🚀 Lưu & Cài làm hình nền", reset_btn: "↺ Khôi phục hình nền gốc",
                mobile_tip: "💡 <b>Mẹo trên điện thoại:</b> Nếu bạn đang xem trang này trên cửa sổ đăng nhập tự động của Wi-Fi và không mở được thư viện ảnh, hãy mở trình duyệt <b>Safari</b> hoặc <b>Chrome</b> rồi truy cập vào <b>http://192.168.4.1</b>.",
                adv_title: "Tùy chọn nâng cao",
                lbl_online_music_server: "🌐 Music Server trực tuyến (tùy chọn - ưu tiên tìm trước):",
                lbl_music_server: "🎵 Music Server Local / Dự phòng (URL):",
                lbl_ota: "Địa chỉ OTA tùy chỉnh:",
                lbl_power: "Công suất phát Wi-Fi:", lbl_sleep: "Bật chế độ tiết kiệm năng lượng:",
                save_adv: "Lưu cấu hình nâng cao"
            },
            en: {
                wifi_tab: "Wi-Fi Config", bg_tab: "LCD Wallpaper", adv_tab: "Advanced",
                saved_title: "Saved Wi-Fi", connect_title: "Connect New Wi-Fi",
                lbl_ssid: "Wi-Fi Name (SSID):", lbl_pwd: "Password:", btn_connect: "Connect",
                scan_title: "Available Wi-Fi Networks",
                bg_title: "LCD Wallpaper Settings (240x320)",
                bg_desc: "Choose any image from your device. It will be cropped and formatted automatically for the 240x320 LCD.",
                select_btn: "📁 Tap here to select image",
                preview_hint: "Display Preview (240 x 320)",
                save_btn: "🚀 Save & Apply Wallpaper", reset_btn: "↺ Restore Default Wallpaper",
                mobile_tip: "💡 <b>Mobile Tip:</b> If your phone opened this in a captive portal sheet and photo selection is blocked, open <b>Safari</b> or <b>Chrome</b> and visit <b>http://192.168.4.1</b>.",
                adv_title: "Advanced Options",
                lbl_online_music_server: "🌐 Online Music Server (optional - primary):",
                lbl_music_server: "🎵 Local / Fallback Music Server (URL):",
                lbl_ota: "Custom OTA URL:",
                lbl_power: "Wi-Fi TX Power:", lbl_sleep: "Enable Sleep Mode:",
                save_adv: "Save Advanced Settings"
            },
            zh: {
                wifi_tab: "Wi-Fi 配置", bg_tab: "LCD 壁纸", adv_tab: "高级选项",
                saved_title: "已保存 Wi-Fi", connect_title: "连接新 Wi-Fi",
                lbl_ssid: "Wi-Fi 名称 (SSID):", lbl_pwd: "密码:", btn_connect: "连接",
                scan_title: "附近的 Wi-Fi 列表",
                bg_title: "LCD 壁纸设置 (240x320)",
                bg_desc: "选择任何设备中的图片，将自动裁剪并适配 240x320 屏幕。",
                select_btn: "📁 点击此处选择图片",
                preview_hint: "屏幕实时预览 (240 x 320)",
                save_btn: "🚀 保存并应用壁纸", reset_btn: "↺ 恢复默认壁纸",
                mobile_tip: "💡 <b>提示:</b> 若在弹窗中无法访问相册，请打开 <b>Safari</b> 或 <b>Chrome</b> 访问 <b>http://192.168.4.1</b>。",
                adv_title: "高级配置",
                lbl_online_music_server: "🌐 在线音乐服务器 (可选 - 优先尝试):",
                lbl_music_server: "🎵 本地 / 备用音乐服务器 (URL):",
                lbl_ota: "自定义 OTA 地址:",
                lbl_power: "发射功率:", lbl_sleep: "启用休眠模式:",
                save_adv: "保存高级配置"
            }
        };

        let currentLang = 'vi';
        let bgRawBytes = null;

        function showToast(msg) {
            const el = document.getElementById('toast_msg');
            el.innerText = msg; el.classList.add('show');
            setTimeout(() => el.classList.remove('show'), 3000);
        }

        function switchTab(name) {
            document.querySelectorAll('.tab').forEach(t => t.classList.remove('active'));
            document.querySelectorAll('.tab-content').forEach(c => c.classList.remove('active'));
            document.getElementById('tab_btn_' + name).classList.add('active');
            document.getElementById('tab-' + name).classList.add('active');

            if (name === 'bg') {
                loadCurrentBackground();
            } else if (name === 'adv') {
                loadMusicServerConfig();
            }
        }

        function switchLang(lang) {
            currentLang = lang;
            const t = dict[lang] || dict.vi;
            document.getElementById('tab_btn_wifi').innerText = t.wifi_tab;
            document.getElementById('tab_btn_bg').innerText = t.bg_tab;
            document.getElementById('tab_btn_adv').innerText = t.adv_tab;
            document.getElementById('txt_saved_title').innerText = t.saved_title;
            document.getElementById('txt_connect_title').innerText = t.connect_title;
            document.getElementById('lbl_ssid').innerText = t.lbl_ssid;
            document.getElementById('lbl_pwd').innerText = t.lbl_pwd;
            document.getElementById('btn_connect').innerText = t.btn_connect;
            document.getElementById('txt_scan_title').innerText = t.scan_title;
            document.getElementById('txt_bg_title').innerText = t.bg_title;
            document.getElementById('txt_bg_desc').innerText = t.bg_desc;
            document.getElementById('txt_select_btn').innerText = t.select_btn;
            document.getElementById('txt_preview_hint').innerText = t.preview_hint;
            document.getElementById('txt_save_btn').innerText = t.save_btn;
            document.getElementById('txt_reset_btn').innerText = t.reset_btn;
            document.getElementById('txt_mobile_tip').innerHTML = t.mobile_tip;
            document.getElementById('txt_adv_title').innerText = t.adv_title;
            document.getElementById('lbl_online_music_server').innerText = t.lbl_online_music_server;
            document.getElementById('lbl_music_server').innerText = t.lbl_music_server;
            document.getElementById('lbl_ota').innerText = t.lbl_ota;
            document.getElementById('lbl_power').innerText = t.lbl_power;
            document.getElementById('lbl_sleep').innerText = t.lbl_sleep;
            document.getElementById('btn_save_adv').innerText = t.save_adv;
        }

        // ================= Background Image Processing =================
        function drawRgb565ToCanvas(bytes, canvas) {
            const ctx = canvas.getContext('2d');
            const imgData = ctx.createImageData(240, 320);
            const d = imgData.data;
            let byteIdx = 0, pixIdx = 0;
            for (let i = 0; i < 240 * 320; i++) {
                const low = bytes[byteIdx++];
                const high = bytes[byteIdx++];
                const val = (high << 8) | low;
                d[pixIdx++] = Math.round(((val >> 11) & 0x1F) * 255 / 31);
                d[pixIdx++] = Math.round(((val >> 5) & 0x3F) * 255 / 63);
                d[pixIdx++] = Math.round((val & 0x1F) * 255 / 31);
                d[pixIdx++] = 255;
            }
            ctx.putImageData(imgData, 0, 0);
        }

        async function loadCurrentBackground() {
            try {
                const infoRes = await fetch('/background/info');
                const info = await infoRes.json();
                const infoEl = document.getElementById('bg_file_info');
                if (info.has_custom) {
                    infoEl.innerText = 'Đang dùng hình nền tùy chỉnh trên màn hình';
                    const imgRes = await fetch('/background/current');
                    if (imgRes.ok) {
                        const buf = await imgRes.arrayBuffer();
                        drawRgb565ToCanvas(new Uint8Array(buf), document.getElementById('bg_canvas'));
                    }
                } else {
                    infoEl.innerText = 'Đang dùng hình nền mặc định';
                }
            } catch (e) {
                console.error(e);
            }
        }

        function handleImagePicked(event) {
            const files = event.target.files;
            if (!files || !files.length) return;
            const file = files[0];

            const statusEl = document.getElementById('bg_status_msg');
            const infoEl = document.getElementById('bg_file_info');
            const saveBtn = document.getElementById('btn_save_bg');

            statusEl.innerHTML = '';
            infoEl.innerText = file.name + ' (' + Math.round(file.size / 1024) + ' KB)';

            const reader = new FileReader();
            reader.onerror = () => {
                statusEl.style.color = 'var(--danger)';
                statusEl.innerText = 'Không thể đọc file ảnh này.';
            };
            reader.onload = function(e) {
                const img = new Image();
                img.onload = function() {
                    const canvas = document.getElementById('bg_canvas');
                    const ctx = canvas.getContext('2d');
                    const targetW = 240, targetH = 320;
                    const targetRatio = targetW / targetH;
                    const imgRatio = img.width / img.height;

                    let sx = 0, sy = 0, sw = img.width, sh = img.height;
                    if (imgRatio > targetRatio) {
                        sw = img.height * targetRatio;
                        sx = (img.width - sw) / 2;
                    } else {
                        sh = img.width / targetRatio;
                        sy = (img.height - sh) / 2;
                    }

                    ctx.clearRect(0, 0, targetW, targetH);
                    ctx.drawImage(img, sx, sy, sw, sh, 0, 0, targetW, targetH);

                    const imgData = ctx.getImageData(0, 0, targetW, targetH).data;
                    const rgb565Buf = new Uint8Array(targetW * targetH * 2);
                    let bufIdx = 0;
                    for (let i = 0; i < imgData.length; i += 4) {
                        const r = imgData[i], g = imgData[i + 1], b = imgData[i + 2];
                        const rgb565 = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
                        rgb565Buf[bufIdx++] = rgb565 & 0xFF;
                        rgb565Buf[bufIdx++] = (rgb565 >> 8) & 0xFF;
                    }
                    bgRawBytes = rgb565Buf;
                    saveBtn.disabled = false;
                    saveBtn.style.opacity = '1';
                };
                img.src = e.target.result;
            };
            reader.readAsDataURL(file);
            event.target.value = '';
        }

        async function uploadBackground() {
            if (!bgRawBytes || bgRawBytes.length !== 153600) {
                showToast('Vui lòng chọn ảnh trước!');
                return;
            }
            const saveBtn = document.getElementById('btn_save_bg');
            const statusEl = document.getElementById('bg_status_msg');
            saveBtn.disabled = true; saveBtn.style.opacity = '0.5';
            statusEl.style.color = 'var(--accent)';
            statusEl.innerText = '⏳ Đang tải lên và lưu hình nền LCD...';

            try {
                const res = await fetch('/background/upload', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/octet-stream' },
                    body: bgRawBytes
                });
                const json = await res.json();
                if (json.success) {
                    statusEl.style.color = 'var(--success)';
                    statusEl.innerText = '✅ Đã cài đặt hình nền thành công!';
                    showToast('Đã lưu hình nền LCD!');
                } else {
                    statusEl.style.color = 'var(--danger)';
                    statusEl.innerText = '❌ ' + (json.message || 'Lỗi lưu ảnh');
                }
            } catch (err) {
                statusEl.style.color = 'var(--danger)';
                statusEl.innerText = '❌ Lỗi kết nối: ' + err.message;
            } finally {
                saveBtn.disabled = false; saveBtn.style.opacity = '1';
            }
        }

        async function resetBackground() {
            if (!confirm('Khôi phục về hình nền mặc định ban đầu?')) return;
            const statusEl = document.getElementById('bg_status_msg');
            statusEl.style.color = 'var(--accent)';
            statusEl.innerText = '⏳ Đang khôi phục hình nền gốc...';
            try {
                const res = await fetch('/background/reset', { method: 'POST' });
                const json = await res.json();
                if (json.success) {
                    statusEl.style.color = 'var(--success)';
                    statusEl.innerText = '✅ Đã khôi phục hình nền gốc thành công!';
                    showToast('Đã khôi phục hình nền gốc!');
                    const canvas = document.getElementById('bg_canvas');
                    canvas.getContext('2d').clearRect(0, 0, canvas.width, canvas.height);
                    document.getElementById('bg_file_info').innerText = 'Đang dùng hình nền mặc định';
                    bgRawBytes = null;
                    document.getElementById('btn_save_bg').disabled = true;
                    document.getElementById('btn_save_bg').style.opacity = '0.5';
                }
            } catch (err) {
                statusEl.style.color = 'var(--danger)';
                statusEl.innerText = '❌ Lỗi: ' + err.message;
            }
        }

        // ================= Wi-Fi API =================
        async function loadScanList() {
            const el = document.getElementById('ap_list');
            el.innerHTML = '<div style="text-align:center;padding:15px;color:var(--text-muted);font-size:13px;">Đang quét mạng Wi-Fi...</div>';
            try {
                const res = await fetch('/scan');
                const data = await res.json();
                if (data.aps && data.aps.length) {
                    el.innerHTML = '';
                    data.aps.forEach(ap => {
                        const item = document.createElement('div');
                        item.className = 'ap-item';
                        item.innerHTML = `<span class="ap-ssid">${ap.ssid}</span><span class="ap-rssi">${ap.rssi} dBm</span>`;
                        item.onclick = () => {
                            document.getElementById('wifi_ssid').value = ap.ssid;
                            document.getElementById('wifi_pwd').focus();
                        };
                        el.appendChild(item);
                    });
                } else {
                    el.innerHTML = '<div style="text-align:center;padding:15px;color:var(--text-muted);font-size:13px;">Không tìm thấy Wi-Fi nào.</div>';
                }
            } catch (e) {
                el.innerHTML = '<div style="text-align:center;padding:15px;color:var(--danger);font-size:13px;">Lỗi khi quét Wi-Fi.</div>';
            }
        }

        async function loadSavedList() {
            try {
                const res = await fetch('/saved/list');
                const list = await res.json();
                const container = document.getElementById('saved_section');
                const listEl = document.getElementById('saved_list');
                if (list && list.length) {
                    container.style.display = 'block';
                    listEl.innerHTML = '';
                    list.forEach((ssid, idx) => {
                        const row = document.createElement('div');
                        row.className = 'saved-item';
                        row.innerHTML = `<span><b>${ssid}</b></span><span class="saved-del" onclick="deleteSaved(${idx})">✕ Xóa</span>`;
                        listEl.appendChild(row);
                    });
                } else {
                    container.style.display = 'none';
                }
            } catch (e) { console.error(e); }
        }

        async function deleteSaved(idx) {
            if (!confirm('Xóa Wi-Fi này khỏi bộ nhớ?')) return;
            await fetch('/saved/delete?index=' + idx);
            loadSavedList();
        }

        async function submitWifi(e) {
            e.preventDefault();
            const btn = document.getElementById('btn_connect');
            btn.disabled = true; btn.innerText = 'Đang kết nối...';
            const body = {
                ssid: document.getElementById('wifi_ssid').value,
                password: document.getElementById('wifi_pwd').value
            };
            try {
                const res = await fetch('/submit', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json' },
                    body: JSON.stringify(body)
                });
                const json = await res.json();
                if (json.success) {
                    showToast('Kết nối thành công! Đang chuyển chế độ...');
                    setTimeout(() => window.location.href = '/done.html', 1500);
                } else {
                    showToast('Không thể kết nối Wi-Fi: ' + (json.error || 'Sai mật khẩu'));
                    btn.disabled = false; btn.innerText = 'Kết nối';
                }
            } catch (err) {
                showToast('Lỗi gửi thông tin Wi-Fi: ' + err.message);
                btn.disabled = false; btn.innerText = 'Kết nối';
            }
        }

        async function loadMusicServerConfig() {
            try {
                const res = await fetch('/music/server');
                const data = await res.json();
                if (data) {
                    if (data.url !== undefined) {
                        document.getElementById('adv_music_server').value = data.url;
                    }
                    if (data.online_url !== undefined) {
                        document.getElementById('adv_online_music_server').value = data.online_url;
                    }
                }
            } catch (err) {}
        }

        async function submitAdvanced(e) {
            e.preventDefault();
            const musicServerUrl = document.getElementById('adv_music_server').value.trim();
            const onlineServerUrl =
                document.getElementById('adv_online_music_server').value.trim();
            const payload = { online_url: onlineServerUrl };
            if (musicServerUrl) {
                payload.url = musicServerUrl;
            }
            try {
                await fetch('/music/server', {
                    method: 'POST',
                    headers: { 'Content-Type': 'application/json' },
                    body: JSON.stringify(payload)
                });
                showToast('Đã lưu cấu hình Music Server (Online + Local) thành công!');
            } catch (e) { showToast('Lỗi lưu cấu hình: ' + e.message); }
        }

        async function exitConfigMode() {
            if (!confirm('Thoát chế độ cấu hình Wi-Fi?')) return;
            await fetch('/exit', { method: 'POST' });
            showToast('Đang thoát cấu hình...');
        }

        document.addEventListener('DOMContentLoaded', () => {
            loadScanList();
            loadSavedList();
            loadMusicServerConfig();
        });
    </script>
</body>
</html>
)rawhtml";

#endif // WIFI_CONFIG_HTML_H
