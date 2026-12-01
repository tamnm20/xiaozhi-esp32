# Hướng Dẫn Sử Dụng XiaoZhi Dedicated Music Server

Server nhạc chuyên dụng cho trợ lý AI XiaoZhi ESP32, giải quyết triệt để lỗi không tải được bài hát từ server mặc định.

---

## 1. Tính Năng Nổi Bật

1. **Hỗ trợ 3 nguồn nhạc phong phú**:
   - **Kho nhạc Local**: Chép file `.mp3` vào thư mục `music/`, server sẽ phát ngay lập tức không có độ trễ.
   - **YouTube & YouTube Music**: Tự động tìm kiếm và trích xuất audio stream chất lượng cao qua `yt-dlp`.
   - **Zing MP3 / NhacCuaTui**: Tìm kiếm kho nhạc Việt Nam trực tuyến.
2. **Giao diện Web Dashboard**:
   - Truy cập vào `http://<IP-Máy-Tính>:5005` trên trình duyệt để kiểm tra trạng thái và test bài hát trực quan.
3. **Tương thích 100% với firmware XiaoZhi**:
   - Cung cấp endpoint `/stream_pcm` với định dạng JSON chuẩn mà `Esp32Music` của XiaoZhi yêu cầu.
   - Hỗ trợ HTTP Range requests (chia nhỏ chunk truyền qua Wi-Fi) để ESP32 phát nhạc mượt mà không bị tràn RAM hay sụt áp.

---

## 2. Cách Khởi Động Server

### Trên Windows:
Chỉ cần nhấp đúp vào file:
```
start_server.bat
```
Hoặc mở Terminal/CMD trong thư mục `music_server`:
```bash
pip install -r requirements.txt
python server.py
```

Khi chạy thành công, console sẽ hiển thị địa chỉ IP, ví dụ:
```
=================================================================
   XIAOZHI DEDICATED MUSIC SERVER (VIETNAMESE & YOUTUBE)
=================================================================
[*] Server đang chạy tại : http://192.168.1.100:5005
[*] Thư mục nhạc Local   : ...\music_server\music
[*] Hỗ trợ YouTube       : BẬT (yt-dlp)
[*] Hỗ trợ Zing MP3      : BẬT (requests)
-----------------------------------------------------------------
[*] CÂU LỆNH CÀI ĐẶT TRÊN ESP32:
    self.music.set_server("http://192.168.1.100:5005")
=================================================================
```

---

## 3. Cách Kết Nối ESP32 Đến Server Mới

Bạn có 2 cách cực kỳ đơn giản để trỏ ESP32 về server vừa dựng:

### Cách 1: Ra lệnh bằng giọng nói (AI Voice Command)
Sau khi bật XiaoZhi, bạn chỉ cần nói:
> *"Đổi server nhạc sang http://192.168.1.100:5005"* (thay bằng IP máy tính của bạn)

AI sẽ tự động gọi công cụ `self.music.set_server(url="http://192.168.1.100:5005")` và lưu vĩnh viễn vào bộ nhớ flash NVS của ESP32.

### Cách 2: Gọi qua giao thức MCP hoặc Test Tool
Gửi lệnh MCP:
```json
{
  "jsonrpc": "2.0",
  "method": "tools/call",
  "params": {
    "name": "self.music.set_server",
    "arguments": {
      "url": "http://192.168.1.100:5005"
    }
  },
  "id": 1
}
```

---

## 4. Kiểm Tra Trên Trình Duyệt

Mở trình duyệt trên điện thoại hoặc máy tính cùng mạng Wi-Fi và vào:
```
http://192.168.1.100:5005
```
Bạn sẽ thấy Dashboard, có thể gõ tên bài hát tiếng Việt (ví dụ: *"Lạc Trôi"*, *"Cắt Đôi Nỗi Sầu"*) để kiểm tra phản hồi API trực tiếp!
