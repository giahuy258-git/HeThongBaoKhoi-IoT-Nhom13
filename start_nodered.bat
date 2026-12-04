@echo off
set PATH=D:\nodejs;%APPDATA%\npm;%PATH%
title Node-RED Server - He Thong Bao Khoi (De Tai 4)
echo =====================================================================
echo           KHOI DONG NODE-RED SERVER - DE TAI 4 (BAO KHOI)
echo =====================================================================
echo [INFO] He thong dang chay Node-RED tai:
echo        - Giao dien thiet ke Flow: http://localhost:1880
echo        - Giao dien Dashboard (UI): http://localhost:1880/ui
echo.
echo [Luu y] De dung server, nhan to hop phim Ctrl + C trong cua so nay.
echo =====================================================================
node "%APPDATA%\npm\node_modules\node-red\red.js" %*
pause
