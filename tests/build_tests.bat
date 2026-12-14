@echo off
rem Build + chạy unit test và test tích hợp (máy in giả) ở chế độ DEBUG.
rem [2026-11-13 R17] /Od /Zi /RTC1 (kiểm tra stack/biến chưa khởi tạo) + AddressSanitizer (tràn bộ nhớ, use-after-free).
rem Chạy từ "Developer Command Prompt for VS". Đặt NOASAN=1 để tắt AddressSanitizer.
setlocal
rem [2026-11-22 R41] Nhật ký / giấy phép của test ghi vào thư mục tạm, không đụng dữ liệu thật trong %LOCALAPPDATA%.
set LOCALAPPDATA=%TEMP%\linx_test_appdata
cd /d "%~dp0"
set SRC=..\Linx v2.1.2
set FLAGS=/I"%SRC%\include" /nologo /std:c++17 /EHsc /W3 /Od /Zi /RTC1 /DUNICODE /D_UNICODE /MDd
if not defined NOASAN set FLAGS=%FLAGS% /fsanitize=address
rem Đặt TEST_PORT=<cổng> để chạy test ở cổng khác 29043 (vd khi đang chạy simulator thật).
if defined TEST_PORT set FLAGS=%FLAGS% /DLINX_RCI_PORT=%TEST_PORT%

cl %FLAGS% /Fe:RciFrameTests.exe RciFrameTests.cpp "%SRC%\src\rci\RciClient.cpp" "%SRC%\src\debug\RciTrace.cpp" "%SRC%\src\rci\RciWarnings.cpp" ws2_32.lib || exit /b 1
cl %FLAGS% /Fe:LogTests.exe LogTests.cpp || exit /b 1
cl /I"%SRC%\include" /nologo /std:c++17 /EHsc /W3 /Od /Zi /DUNICODE /D_UNICODE /MDd /Fe:CrashTests.exe CrashTests.cpp "%SRC%\src\common\CrashHandler.cpp" || exit /b 1
cl %FLAGS% /Fe:RciTraceTests.exe RciTraceTests.cpp "%SRC%\src\debug\RciTrace.cpp" "%SRC%\src\rci\RciClient.cpp" "%SRC%\src\rci\RciWarnings.cpp" ws2_32.lib || exit /b 1
cl %FLAGS% /Fe:LicenseTests.exe LicenseTests.cpp "%SRC%\src\license\LicenseCore.cpp" advapi32.lib bcrypt.lib || exit /b 1
cl %FLAGS% /Fe:UiTests.exe UiTests.cpp "%SRC%\src\settings\AppSettings.cpp" || exit /b 1
cl %FLAGS% /Fe:AuthTests.exe AuthTests.cpp "%SRC%\src\auth\AuthCore.cpp" bcrypt.lib || exit /b 1
rem [2026-12-06 R58] cua so Debug RCI: tu cuon xuong
cl %FLAGS% /Fe:DebugWindowTests.exe DebugWindowTests.cpp "%SRC%\src\ui\dialogs\RciDebugWindow.cpp" "%SRC%\src\debug\RciTrace.cpp" "%SRC%\src\rci\RciClient.cpp" "%SRC%\src\rci\RciWarnings.cpp" ws2_32.lib user32.lib gdi32.lib shell32.lib || exit /b 1
cl %FLAGS% /Fe:RciSimTests.exe RciSimTests.cpp "%SRC%\src\rci\RciClient.cpp" "%SRC%\src\debug\RciTrace.cpp" "%SRC%\src\rci\RciWarnings.cpp" ws2_32.lib || exit /b 1

cl %FLAGS% /Fe:AppControllerTests.exe AppControllerTests.cpp "%SRC%\src\controller\AppController.cpp" "%SRC%\src\rci\RciClient.cpp" "%SRC%\src\debug\RciTrace.cpp" "%SRC%\src\rci\RciWarnings.cpp" ws2_32.lib user32.lib gdi32.lib || exit /b 1

cl %FLAGS% /Fe:ManualFlowTests.exe ManualFlowTests.cpp "%SRC%\src\controller\AppController.cpp" "%SRC%\src\rci\RciClient.cpp" "%SRC%\src\debug\RciTrace.cpp" "%SRC%\src\rci\RciWarnings.cpp" ws2_32.lib user32.lib gdi32.lib || exit /b 1

rem [2026-12-13 R60] muc / dung moi / hop muc (174D), khoi dong jet khi muc thap
cl %FLAGS% /Fe:FluidTests.exe FluidTests.cpp "%SRC%\src\controller\AppController.cpp" "%SRC%\src\rci\RciClient.cpp" "%SRC%\src\debug\RciTrace.cpp" "%SRC%\src\rci\RciWarnings.cpp" ws2_32.lib user32.lib gdi32.lib || exit /b 1
rem [2026-12-13] dang in thi hop muc / dung moi bao het hoac bi thao
cl %FLAGS% /Fe:FluidPrintTests.exe FluidPrintTests.cpp "%SRC%\src\controller\AppController.cpp" "%SRC%\src\rci\RciClient.cpp" "%SRC%\src\debug\RciTrace.cpp" "%SRC%\src\rci\RciWarnings.cpp" ws2_32.lib user32.lib gdi32.lib || exit /b 1
rem [2026-12-14 R62] ban tin nhieu remote field (toi da 4)
cl %FLAGS% /Fe:RemoteFieldsTests.exe RemoteFieldsTests.cpp "%SRC%\src\controller\AppController.cpp" "%SRC%\src\rci\RciClient.cpp" "%SRC%\src\debug\RciTrace.cpp" "%SRC%\src\rci\RciWarnings.cpp" ws2_32.lib user32.lib gdi32.lib || exit /b 1

rem [2026-12-10] danh gia loi thuc te 97D tra 44 byte (chua sua ma nguon)
cl %FLAGS% /Fe:Msg97DTests.exe Msg97DTests.cpp "%SRC%\src\controller\AppController.cpp" "%SRC%\src\rci\RciClient.cpp" "%SRC%\src\debug\RciTrace.cpp" "%SRC%\src\rci\RciWarnings.cpp" ws2_32.lib user32.lib gdi32.lib || exit /b 1

cl %FLAGS% /Fe:RiskTests.exe RiskTests.cpp "%SRC%\src\controller\AppController.cpp" "%SRC%\src\rci\RciClient.cpp" "%SRC%\src\debug\RciTrace.cpp" "%SRC%\src\rci\RciWarnings.cpp" ws2_32.lib user32.lib gdi32.lib || exit /b 1

set RC=0
echo ===== RciFrameTests =====
"%~dp0RciFrameTests.exe" || set RC=1
echo ===== LogTests =====
"%~dp0LogTests.exe" || set RC=1
echo ===== RciTraceTests =====
"%~dp0RciTraceTests.exe" || set RC=1
echo ===== CrashTests =====
"%~dp0CrashTests.exe" || set RC=1
echo ===== LicenseTests =====
"%~dp0LicenseTests.exe" || set RC=1
echo ===== UiTests =====
"%~dp0UiTests.exe" || set RC=1
echo ===== AuthTests =====
"%~dp0AuthTests.exe" || set RC=1
echo ===== DebugWindowTests =====
"%~dp0DebugWindowTests.exe" || set RC=1
echo ===== RciSimTests =====
"%~dp0RciSimTests.exe" || set RC=1
echo ===== AppControllerTests (can cong 127.0.0.1:29043 trong) =====
"%~dp0AppControllerTests.exe" || set RC=1
echo ===== ManualFlowTests (test case theo manual, xem TEST_CASES.md) =====
"%~dp0ManualFlowTests.exe" || set RC=1
echo ===== FluidTests (muc / dung moi / hop muc) =====
"%~dp0FluidTests.exe" || set RC=1
echo ===== FluidPrintTests (dang in: het / thao hop muc, dung moi) =====
"%~dp0FluidPrintTests.exe" || set RC=1
echo ===== RemoteFieldsTests (ban tin nhieu truong) =====
"%~dp0RemoteFieldsTests.exe" || set RC=1
echo ===== Msg97DTests (danh gia 97D 44 byte) =====
"%~dp0Msg97DTests.exe" || set RC=1
echo ===== RiskTests (tai hien rui ro, xem RISK_ASSESSMENT.md) =====
"%~dp0RiskTests.exe" || set RC=1
exit /b %RC%
