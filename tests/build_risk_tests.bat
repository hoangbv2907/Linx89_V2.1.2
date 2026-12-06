@echo off
rem [2026-12-06] Test TAI HIEN rui ro (khong phai test hoi quy): do hanh vi that cua AppController + RciClient
rem tren may in gia co chen loi. Chay tu "Developer Command Prompt for VS". Xem tests\RISK_ASSESSMENT.md.
setlocal
set LOCALAPPDATA=%TEMP%\linx_test_appdata
cd /d "%~dp0"
set SRC=..\Linx v2.1.2
set FLAGS=/I"%SRC%\include" /nologo /std:c++17 /EHsc /W3 /O2 /DUNICODE /D_UNICODE /MD
if defined TEST_PORT set FLAGS=%FLAGS% /DLINX_RCI_PORT=%TEST_PORT%
cl %FLAGS% /Fe:RiskTests.exe RiskTests.cpp "%SRC%\src\controller\AppController.cpp" "%SRC%\src\rci\RciClient.cpp" "%SRC%\src\debug\RciTrace.cpp" "%SRC%\src\rci\RciWarnings.cpp" ws2_32.lib user32.lib gdi32.lib || exit /b 1
"%~dp0RiskTests.exe"
