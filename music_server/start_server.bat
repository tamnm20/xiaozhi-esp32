@echo off
chcp 65001 > nul
title XiaoZhi Dedicated Music Server
echo ================================================================
echo       KHỞI ĐỘNG XIAOZHI DEDICATED MUSIC SERVER (VIỆT NAM)
echo ================================================================

cd /d "%~dp0"

echo [*] Kiểm tra môi trường Python...
python --version >nul 2>&1
if errorlevel 1 (
    echo [LỖI] Không tìm thấy Python trong hệ thống! Hãy cài đặt Python 3.10+ từ python.org
    pause
    exit /b 1
)

echo [*] Kiểm tra thư viện và công cụ giải mã âm thanh (yt-dlp, requests, static-ffmpeg)...
python -c "import yt_dlp, requests, static_ffmpeg; static_ffmpeg.add_paths()" >nul 2>&1
if errorlevel 1 (
    echo [*] Đang cài đặt thư viện cần thiết (yt-dlp, requests, static-ffmpeg)...
    pip install -r requirements.txt
    python -c "import static_ffmpeg; static_ffmpeg.add_paths()"
)

echo [*] Khởi động Music Server trên cổng 5005...
python server.py

pause
