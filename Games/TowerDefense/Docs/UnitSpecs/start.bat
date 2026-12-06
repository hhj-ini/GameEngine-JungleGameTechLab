@echo off
chcp 65001 >nul
cd /d "%~dp0"
echo 유닛 스펙표를 엽니다. 이 창을 닫으면 저장 서버가 꺼집니다.
start "" "http://127.0.0.1:8765"
where py >nul 2>nul && (py serve.py 8765) || (python serve.py 8765)
pause
