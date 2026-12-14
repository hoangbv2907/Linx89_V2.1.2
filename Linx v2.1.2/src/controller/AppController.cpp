
#include "controller/AppController.h"
#include "logging/Logger.h"
#include "ui/FontManager.h"
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <chrono>
#include <thread>
#include <algorithm>
#include <cmath>
#include <future>
#include "controller/PrintPersistData.h"
#include "controller/PrintPersistStorage.h"
#include "rci/MessageBuilder.h"
#include "common/EncodingUtils.h"
#include "rci/RciWarnings.h"
// ================== Helper functions (namespace ẩn) ==================
static std::wstring ToHex2(uint8_t v) {
    wchar_t buf[8];
    swprintf(buf, 8, L"%02X", v);
    return buf;
}

static std::wstring ToHex8(uint32_t v) {
    wchar_t buf[16];
    swprintf(buf, 16, L"%08X", v);
    return buf;
}

// [2026-11-16 R18/R21/R23/R24] Hằng số điều khiển worker.
static const int kMaxStatusFailures = 5;                              // số lần status lỗi liên tiếp -> coi như mất kết nối
// [2026-12-12 R59] 5 -> 10 phút: máy thật khởi động jet mất 4,5-5,3 phút (trace 07/12, 12/12) -> 5 phút báo quá hạn sai.
static const auto kJetTransitionTimeout = std::chrono::minutes(10);   // tài liệu: jet shutdown có thể tới 4 phút
static const auto kReconnectInterval = std::chrono::seconds(2);       // giãn cách giữa các lần reconnect
static const int kPollIntervalMs = 300;                               // chu kỳ poll bình thường (status + print count)
static const int kNearPollIntervalMs = 100;                           // [R54] chu kỳ hỏi print count khi gần đủ sản lượng
static const int kNearMinRemaining = 5;                               // [R54] gần đủ: còn <= 5 bản ...
static const double kNearLookaheadSec = 1.5;                          // [R54] ... hoặc còn <= tốc độ in * 1.5 giây
static const int kPollTimeoutMs = 500;
static const int kStopFirstTimeoutMs = 700;                           // [R56] lần gửi Dừng in đầu: chờ ngắn, không có trả lời thì kiểm tra + gửi lại
static const int kStopRetryTimeoutMs = 2000;                          // [R56] lần gửi lại (manual: Wait For Stop Print có thể giữ ACK tới ~1,5 s)
static const double kMaxJumpBase = 20;        // [2026-12-06 R57] bộ đếm tăng > 20 + 100 bản/giây x thời gian từ lần đọc trước
static const double kMaxPrintRatePerSec = 100; //   -> coi là bất thường, chờ lần đọc sau xác nhận
static const int kEnhancedPollMs = 5000;   // [2026-12-13 R60] hỏi 174D (hộp mực/dung môi) mỗi 5 s, không hỏi khi gần đủ sản lượng
static const int kProgressSaveMs = 2000;                             // [R56] lưu tiến độ khi đang in tối đa mỗi 2 s                                // timeout cho lệnh poll (status / print count)

// [2026-11-13 R13] Chuyển what() (ANSI code page) sang wstring đúng, thay cho cách copy từng byte (sai với non-ASCII).
static std::wstring AnsiToWide(const char* s) {
    if (!s || !*s) return L"";
    int n = MultiByteToWideChar(CP_ACP, 0, s, -1, nullptr, 0);
    if (n <= 1) return L"";
    std::wstring w(n - 1, L'\0');
    MultiByteToWideChar(CP_ACP, 0, s, -1, w.data(), n);
    return w;
}

// [2026-11-13 R13] Đếm số ký tự (code point) của chuỗi UTF-8.
static size_t Utf8CharCount(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++n;
    return n;
}

static std::wstring JoinWithComma(const std::vector<std::wstring>& items) {
    std::wstring out;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i) out += L", ";
        out += items[i];
    }
    return out;
}

namespace {
    template<typename T>  // T: kiểu status trả về từ RciClient::RequestStatusEx()
    PrinterStatus ConvertFromRciStatus(const T& raw) {
        if (raw.errorMask != 0) {   // Có lỗi → Error
            return PrinterStatus::Error;
        }
        if (raw.printing) {        // Đang in
            return PrinterStatus::Printing;
        }
        if (raw.paused) {        // Paused (đang tạm dừng)
            return PrinterStatus::Idle;
        }
        if (!raw.jetOn) {        // Chưa bật jet
            return PrinterStatus::Idle;
        }
        return PrinterStatus::Connected;        // Jet đang chạy, không in
    }
    template<typename T>
    std::wstring BuildStatusText(const T& raw) {
        std::wstring text = L"Jet=" + std::to_wstring(raw.jetState) +
            L", Print=" + std::to_wstring(raw.printState) +
            L", ErrMask=0x" + ToHex8(raw.errorMask);   // [2026-11-13 R13] trước đây in số thập phân sau "0x"
        return text;
    }
}
// ================== Constructor / Destructor ==================
AppController::AppController(HWND mainWindow) : mainWindow_(mainWindow), resourceTracker("AppController"), lastJetOn_(false) {
    printerModel_ = std::make_unique<PrinterModel>();   // Model lưu trạng thái máy in
    rciClient_ = std::make_unique<RciClient>();      // Client RCI Linx 8900

    //== ĐĂNG KÝ CALLBACK LOG TỪ RCI CLIENT ==
    rciClient_->SetMessageCallback([this](const std::wstring& msg, int level) {
        this->SendLogMessage(L"[Máy in] " + msg, level | kLogTech);   // [R61] chi tiết RCI = kỹ thuật
        });
    // ========== ĐĂNG KÝ CLEANUP TASKS ==========
    // 1. RCI Client cleanup
    resourceTracker.addCleanup("RciClient_Disconnect", [this]() {
        if (rciClient_) {
            Logger::GetInstance().Write(L"Disconnecting RCI client...");
            rciClient_->Disconnect();
            Logger::GetInstance().Write(L"RCI client disconnected");
        }
        });
    // 2. Worker thread cleanup
    resourceTracker.addCleanup("WorkerThread_Stop", [this]() {
        Logger::GetInstance().Write(L"Stopping worker thread...");
        StopWorkerThread(3000);
        Logger::GetInstance().Write(L"Worker thread stopped");
        });
    // 3. Request queue cleanup
    resourceTracker.addCleanup("RequestQueue_Clear", [this]() {
        Logger::GetInstance().Write(L"Clearing request queue...");
        requestQueue_.Clear();   // [2026-11-13 R15] trước đây chỉ ghi log, không xoá gì
        Logger::GetInstance().Write(L"Request queue cleared");
        });
    // 4. Model cleanup
    resourceTracker.addCleanup("PrinterModel_Cleanup", [this]() {
        if (printerModel_) {
            Logger::GetInstance().Write(L"Cleaning printer model...");
            printerModel_.reset();
            Logger::GetInstance().Write(L"Printer model cleaned");
        }
        });
    // 5. Message callback cleanup
    resourceTracker.addCleanup("MessageCallback_Clear", [this]() {
        if (rciClient_) {
            Logger::GetInstance().Write(L"Clearing message callbacks...");
            rciClient_->SetMessageCallback(nullptr);
            Logger::GetInstance().Write(L"Message callbacks cleared");
        }
        });
    Logger::GetInstance().Write(
        L"AppController initialized with " +
        std::to_wstring(resourceTracker.getPendingCleanupCount()) + L" cleanup tasks"
    );
}

AppController::~AppController() {
    // [2026-11-13 R10] Cờ gắn với từng object (trước đây là static toàn process).
    if (destructorCalled_.exchange(true)) {
        return;
    }
    try {
        // [2026-11-13 R11] Dừng worker TRƯỚC khi lưu để model không bị đổi giữa chừng.
        StopWorkerThread(2000);
        if (printerModel_) {
            SavePrintDataOnExit();
        }
        resourceTracker.cleanupAll();
    }
    catch (const std::exception& e) {
        Logger::GetInstance().Write(L"Exception in destructor: " + AnsiToWide(e.what()), 2);
    }
}
// ================== Worker Thread Control ==================
void AppController::StartWorkerThread() {
    if (running_) return;
    requestQueue_.ResetInterrupt();   // [2026-11-16 R23]
    running_ = true;
    workerThread_ = std::thread(&AppController::WorkerLoop, this);
}

// [2026-11-13 R12] Viết lại: không còn std::async + detach (nguy cơ use-after-free và race trên join).
// Cách làm: tắt cờ running_, đóng socket để mọi send/recv đang chặn thoát ngay, rồi join.
// Tham số timeoutMs được giữ lại cho tương thích chữ ký cũ nhưng không còn dùng (join luôn an toàn
// vì mọi thao tác socket đã có timeout và bị ngắt bởi Disconnect()).
bool AppController::StopWorkerThread(int /*timeoutMs*/) {
    std::lock_guard<std::mutex> lock(stopMutex_);
    running_ = false;
    requestQueue_.Interrupt();        // [2026-11-16 R23] đánh thức worker đang chờ trên queue

    if (!workerThread_.joinable()) {
        Logger::GetInstance().Write(L"Worker thread already stopped");
        return true;
    }
    if (std::this_thread::get_id() == workerThread_.get_id()) {
        Logger::GetInstance().Write(L"StopWorkerThread gọi từ chính worker - bỏ qua join", 2);
        return false;
    }
    try {
        if (rciClient_) rciClient_->Disconnect();   // mở khoá recv/send đang chặn
        workerThread_.join();
        Logger::GetInstance().Write(L"Worker thread stopped gracefully");
        return true;
    }
    catch (const std::exception& e) {
        Logger::GetInstance().Write(L"StopWorkerThread join failed: " + AnsiToWide(e.what()), 2);
        return false;
    }
}
// Cleanup khẩn cấp
// [2026-11-13 R12] Không còn detach thread; dùng cùng cơ chế đóng socket + join như StopWorkerThread.
void AppController::EmergencyCleanup() {
    if (emergencyInProgress_.exchange(true)) {
        Logger::GetInstance().Write(L"EmergencyCleanup already in progress");
        return;
    }
    StopWorkerThread(0);
    if (rciClient_) {
        rciClient_->Disconnect();
    }
    resourceTracker.clearWithoutCleanup();
    Logger::GetInstance().Write(L"⚠️ EMERGENCY CLEANUP COMPLETED");
    emergencyInProgress_ = false;
}

void AppController::ComprehensiveCleanup() {
    Logger::GetInstance().Write(L"=== STARTING COMPREHENSIVE CLEANUP ===");
    if (comprehensiveInProgress_.exchange(true)) {   // [2026-11-13 R10] member thay cho static
        Logger::GetInstance().Write(L"ComprehensiveCleanup already in progress");
        return;
    }
    struct ScopeGuard {
        std::atomic<bool>& flag;
        ~ScopeGuard() { flag = false; }
    } guard{ comprehensiveInProgress_ };

    Logger::GetInstance().Write(L"1. Stopping worker threads...");
    if (!StopWorkerThread(5000)) {
        Logger::GetInstance().Write(L"⚠️ Worker thread không dừng sạch", 1);
    }
    // [2026-11-13 R11] Lưu dữ liệu SAU khi worker đã dừng (trước đây lưu khi worker còn chạy).
    if (printerModel_) {
        Logger::GetInstance().Write(L"[Persist] ComprehensiveCleanup -> SavePrintDataOnExit()");
        SavePrintDataOnExit();
    }

    Logger::GetInstance().Write(L"2. Closing network connections...");
    if (rciClient_) {
        rciClient_->Disconnect();
    }

    Logger::GetInstance().Write(L"3. Releasing GDI resources...");
    FontManager::GetInstance().Cleanup();

    Logger::GetInstance().Write(L"4. Clearing containers...");

    Logger::GetInstance().Write(L"5. Additional resource cleanup...");

    printerModel_.reset();
    rciClient_.reset();
    mainWindow_ = nullptr;

    resourceTracker.cleanupAll();

    Logger::GetInstance().Write(L"=== COMPREHENSIVE CLEANUP COMPLETED ===");
}
// ================== UI Facade (enqueue request only) ==================
// [2026-11-16 R20] UI thread KHÔNG còn ghi PrinterState (trước đây GetState -> sửa -> SetState ở đây
// chạy song song với worker cũng đọc-sửa-ghi, bên ghi sau đè mất cập nhật của bên kia).
// Quy ước: PrinterState chỉ được GHI trong worker thread; UI thread chỉ đọc.
// Trạng thái "Đang kết nối..." do HandleConnectRequest (worker) đặt.
void AppController::Connect(const std::wstring& ipAddress) {
    PrinterState st = printerModel_->GetState();   // chỉ đọc
    if (st.status == PrinterStateType::Connecting ||
        st.status == PrinterStateType::Connected)
    {
        Logger::GetInstance().Write(L"Connect ignored: already connecting/connected");
        return;
    }
    Request req{ RequestType::RequestConnect };
    req.data = ipAddress;
    requestQueue_.Push(req);
}

// [2026-11-16 R24] Disconnect / Stop Jet / Stop Print là request KHẨN: chen lên đầu hàng đợi.
void AppController::Disconnect() {
    Request req{ RequestType::RequestDisconnect };
    requestQueue_.PushFront(req);
}

void AppController::UploadContent(const std::wstring& content, int count) {
    if (LicenseBlocked()) return;   // [2026-11-22 R42]
    if (!ValidatePrintContent(content)) {
        SendLogMessage(L"Nội dung in không hợp lệ", 2);
        return;
    }
    if (count <= 0) count = printerModel_->GetTargetCount();
    Request req{ RequestType::RequestUploadContent };
    req.data = content;
    req.count = count;
    requestQueue_.Push(req);
}

void AppController::SetCount(int count) {
    if (LicenseBlocked()) return;   // [2026-11-22 R42]
    Request req{ RequestType::RequestSetCount };
    req.count = count;
    requestQueue_.Push(req);
}

void AppController::StartJet() {
    if (LicenseBlocked()) return;   // [2026-11-22 R42]
    Request req{ RequestType::RequestStartJet };
    requestQueue_.Push(req);
}

void AppController::StopJet() {
    Request req{ RequestType::RequestStopJet };
    requestQueue_.PushFront(req);   // [2026-11-16 R24]
}

void AppController::StartPrinting(const std::wstring& content, int count) {
    if (LicenseBlocked()) return;   // [2026-11-22 R42]
    if (!ValidatePrintContent(content)) {
        SendLogMessage(L"Nội dung in không hợp lệ", 2);
        return;
    }
    if (!ValidatePrintCount(count)) {
        SendLogMessage(L"Số lượng in phải từ 1 đến 999.999", 2);
        return;
    }

    Request req{ RequestType::RequestStartPrint };
    req.data = content;
    req.count = count;
    requestQueue_.Push(req);
}

void AppController::StopPrinting() {
    Request req{ RequestType::RequestStopPrint };
    requestQueue_.PushFront(req);   // [2026-11-16 R24]
}

void AppController::UploadRemoteFieldData(const std::wstring& fieldName, const std::wstring& value)
{
    if (LicenseBlocked()) return;   // [2026-11-22 R42]
    Request req{ RequestType::RequestUploadRemoteField };
    req.fieldName = fieldName;
    req.data = value;              // tận dụng sẵn field data (wstring)
    requestQueue_.Push(req);
}
// [2026-12-14 R62] Gửi mọi remote field của bản tin hiện hành (nút Upload). fieldName rỗng = nhiều trường.
void AppController::UploadRemoteFields(const std::wstring& content)
{
    if (LicenseBlocked()) return;
    Request req{ RequestType::RequestUploadRemoteField };
    req.data = content;
    requestQueue_.Push(req);
}
void AppController::DownloadFromPrinter() {
    Request req{ RequestType::RequestDownloadFromPrinter };
    requestQueue_.Push(req);
}

void AppController::AdjustCount(int delta) {
    if (LicenseBlocked()) return;   // [2026-11-22 R42]
    Request req{ RequestType::RequestAdjustCount };
    req.count = delta;
    requestQueue_.Push(req);
}
// [2026-11-22 R44] Danh sách bản tin / chọn bản tin
void AppController::RefreshMessageList() {
    Request req{ RequestType::RequestRefreshMessages };
    requestQueue_.Push(req);
}

void AppController::SelectMessage(const std::wstring& name) {
    if (LicenseBlocked()) return;
    if (name.empty()) return;
    Request req{ RequestType::RequestSelectMessage };
    req.data = name;
    requestQueue_.Push(req);
}

// [2026-11-22 R42] Hết thời gian sử dụng -> không cho điều khiển in.
bool AppController::LicenseBlocked() {
    if (!licenseGate_ || licenseGate_()) return false;
    SendLogMessage(L"⛔ Đã hết thời gian sử dụng - vào ⚙ Cài đặt › Bản quyền để nhập mã gia hạn và tiếp tục điều khiển máy in", 2);
    return true;
}

// ================== Validation / Policy ==================
bool AppController::ValidatePrintContent(const std::wstring& content) {
    // [2026-12-14 R62] trường để trống hợp lệ (gửi khoảng trắng); 4 trường x 255 ký tự + dấu phân cách
    return content.length() <= (size_t)kMaxRemoteFields * 256;
}

bool AppController::ValidatePrintCount(int count) {
    // [2026-11-13 R16] Lệnh 140D nhận 0..999,999,999 (tài liệu: Message Print Count). UI vẫn yêu cầu >= 1.
    return count > 0 && count <= 999999999;
}
// ================== Getters ==================
PrinterState AppController::GetCurrentState() const {
    return printerModel_->GetState();
}

bool AppController::IsConnected() const {
    return rciClient_ && rciClient_->IsConnected();
}

void AppController::SetLastIp(const std::wstring& ip) {
    if (printerModel_) {
        printerModel_->SetConnectionInfo(ip, kRciDefaultPort);
    }
}
// ================== Data persistence ==================
void AppController::SavePrintDataOnExit() {
    // [2026-12-06 R57] Dữ liệu lượt in do luồng worker ghi: luồng khác (UI) gọi khi worker đang chạy thì bỏ qua
    // (worker tự lưu khi SET / khi in / khi đổi nội dung; lúc thoát lưu SAU khi worker dừng) -> không tranh chấp dữ liệu.
    if (workerThread_.joinable() && std::this_thread::get_id() != workerThread_.get_id()) return;
    PrintPersistData data;
    data.message = WideToUtf8(printerModel_->GetCurrentJobContent());
    data.targetCount = printerModel_->GetTargetCount();
    data.printedCount = printerModel_->GetCurrentCount();
    // [2026-12-06 R57] lưu cả lượt in đang theo dõi (số đã in + bộ đếm máy tương ứng) để mở lại phần mềm vẫn đếm tiếp
    data.jobActive = jobActive_;
    if (jobActive_) {
        data.printedCount = (uint32_t)jobPrinted_;
        data.jobContent = WideToUtf8(jobContent_);
        data.jobMessage = jobMessage_;
        data.machineCount = lastMachineCount_;
    }
    PrintPersistStorage::Save(data);
}

void AppController::LoadPrintDataOnStart() {
    if (persistLoaded_) return;
    persistLoaded_ = true;

    auto loaded = PrintPersistStorage::Load();
    if (!loaded) return;

    const auto& d = *loaded;

    printerModel_->SetCurrentJob(Utf8ToWide(d.message), d.targetCount);
    printerModel_->UpdateJobProgress(d.printedCount);
    // [2026-12-06 R57] khôi phục lượt in (gọi trước khi chạy luồng worker): máy còn in khi mở lại phần mềm -> đếm tiếp
    // từ bộ đếm máy đã lưu (kể cả các bản in trong lúc phần mềm tắt) và tự dừng khi đủ.
    if (d.jobActive && !d.jobMessage.empty()) {
        jobActive_ = true;
        jobPrinted_ = (int)d.printedCount;
        jobContent_ = Utf8ToWide(d.jobContent);
        jobMessage_ = d.jobMessage;
        lastMachineCount_ = d.machineCount;
        hasCountTime_ = false;
        isTargetConfirmed_ = d.targetCount > 0 && d.printedCount < d.targetCount;   // cho phép bấm IN để in tiếp
    }
    SendStateUpdate();
}

void AppController::SendStateUpdate() {
    if (!mainWindow_) return;

    auto state = printerModel_->GetState();
    auto statusText = printerModel_->GetStatusText();
    // [2026-11-13 R14] bỏ SetStatusText(statusText): ghi lại chính giá trị vừa đọc, không có tác dụng.

    // ✅ Lấy dữ liệu job/count từ model
    const auto& job = printerModel_->GetCurrentJobContent();
    int target = (int)state.targetCount;     // hoặc printerModel_->GetTargetCount()
    int printed = (int)state.printedCount;   // hoặc printerModel_->GetCurrentCount()

    auto* msg = new PrinterStateMessage{};
    msg->state = state;
    msg->statusText = statusText;
    msg->jobContent = job;
    msg->targetCount = target;
    msg->printedCount = printed;

    if (!PostMessage(mainWindow_, WM_APP_PRINTER_UPDATE, (WPARAM)msg, 0)) delete msg;
}
// ================== Worker loop helpers ==================
void AppController::WorkerLoop() {
    // [2026-11-16 R23] Mọi lần chờ đều qua requestQueue_.WaitForRequest(): bị đánh thức ngay khi UI gửi request
    // hoặc khi StopWorkerThread() gọi Interrupt(). Không còn sleep_for không ngắt được.
    const int POLL_INTERVAL_MS = 100;

    try {
        while (running_) {
            try {
                // 0) ƯU TIÊN TUYỆT ĐỐI: XỬ LÝ REQUEST TỪ UI TRƯỚC
                Request req;
                if (requestQueue_.Pop(req, 0)) {   // [R54] không chặn thêm 50 ms mỗi vòng (chu kỳ poll gần đủ sản lượng = 100 ms)
                    HandleRequest(req);
                    continue;
                }
                if (!running_) break;

                // 1) KIỂM TRA KẾT NỐI
                bool connected = (rciClient_ && rciClient_->IsConnected());
                // [2026-11-16 R22] Vừa mất kết nối -> cập nhật model + UI NGAY (trước đây UI giữ trạng thái cũ).
                if (!connected && wasConnected_) {
                    OnConnectionLost();
                }
                wasConnected_ = connected;

                if (!connected) {
                    PrinterState currentState = printerModel_->GetState();
                    const bool noReconnect =
                        currentState.status == PrinterStateType::Connecting   // 1.1) đang connecting
                        || !autoReconnect_                                     // 1.2) autoReconnect tắt
                        || printerModel_->GetIpAddress().empty()               // 1.3) không có IP
                        || reconnectAttempts_ >= MAX_RECONNECT_ATTEMPTS;       // 1.4) hết lượt
                    if (!autoReconnect_) reconnectAttempts_ = 0;
                    if (noReconnect) {
                        requestQueue_.WaitForRequest(POLL_INTERVAL_MS);
                        continue;
                    }
                    // 1.5) Reconnect, giãn cách kRECONNECT_INTERVAL giữa các lần thử
                    const auto now = std::chrono::steady_clock::now();
                    if (now < nextReconnectTime_) {
                        requestQueue_.WaitForRequest(POLL_INTERVAL_MS);
                        continue;
                    }
                    nextReconnectTime_ = now + kReconnectInterval;
                    TryReconnect();
                    continue;
                }
                // 2) Nếu đã kết nối → poll hoặc idle
                DoPeriodicPoll();
                requestQueue_.WaitForRequest(nearTarget_ ? 20 : POLL_INTERVAL_MS);   // [R54] gần đủ: thức dày để poll mỗi 100 ms
            }
            // Catch lỗi trong vòng lặp nội bộ
            catch (const std::exception& e) {
                SendLogMessage(L"Lỗi trong WorkerLoop: " +
                    AnsiToWide(e.what()), 2 | kLogTech);
                requestQueue_.WaitForRequest(POLL_INTERVAL_MS);
            }
            catch (...) {
                SendLogMessage(L"Lỗi không xác định trong WorkerLoop", 2 | kLogTech);
                requestQueue_.WaitForRequest(POLL_INTERVAL_MS);
            }
        }
    }
    // Catch lỗi crash toàn bộ loop
    catch (...) {
        Logger::GetInstance().Write(L"CRITICAL: WorkerLoop bị crash", 2);
    }
    Logger::GetInstance().Write(L"WorkerLoop exited normally");
}

// [2026-11-16 R22] Gọi trong worker khi phát hiện socket vừa đứt (không phải do người dùng bấm ngắt).
void AppController::OnConnectionLost() {
    jetTransitioning_ = false;      // trạng thái jet không còn biết chắc; sẽ đọc lại sau khi nối lại
    hasInitialStatus_ = false;
    statusFailCount_ = 0;

    const bool willRetry = autoReconnect_
        && reconnectAttempts_ < MAX_RECONNECT_ATTEMPTS
        && !printerModel_->GetIpAddress().empty();

    PrinterState st = printerModel_->GetState();
    st.status = willRetry ? PrinterStateType::Reconnecting : PrinterStateType::Disconnected;
    st.statusText = willRetry ? L"Đang kết nối lại..." : L"Mất kết nối";
    st.jetOn = false;
    st.printing = false;
    st.jetTransitioning = false;
    st.warnings.clear();
    st.printerSerial.clear();   // [2026-11-22 R42]
    printerModel_->SetState(st);
    printerModel_->SetStatusText(st.statusText);

    SendLogMessage(L"🔌 Mất kết nối với máy in", 2);
    SendStateUpdate();
    SendConnectionUpdate(false);
    nextReconnectTime_ = std::chrono::steady_clock::now();   // thử lại ngay lần đầu
}

void AppController::HandleRequest(const Request& request) {
    try {
        switch (request.type) {
        case RequestType::RequestConnect:
            HandleConnectRequest(request);
            break;
        case RequestType::RequestDisconnect:
            HandleDisconnectRequest();
            break;
        case RequestType::RequestStartPrint:
            HandleStartPrintRequest(request);
            break;
        case RequestType::RequestStopPrint:
            HandleStopPrintRequest();
            break;
        case RequestType::RequestSetCount:
            HandleSetCountRequest(request);
            break;
        case RequestType::RequestStartJet:
            HandleStartJetRequest();
            break;
        case RequestType::RequestStopJet:
            HandleStopJetRequest();
            break;
        case RequestType::RequestUploadContent:
            HandleUploadContentRequest(request);
            break;
        case RequestType::RequestUploadRemoteField:
            HandleUploadRemoteFieldRequest(request);
            break;
        case RequestType::RequestDownloadFromPrinter:
            HandleDownloadFromPrinterRequest();
            break;
        case RequestType::RequestAdjustCount:
            HandleAdjustCountRequest(request);
            break;
        case RequestType::RequestRefreshMessages:
            HandleRefreshMessagesRequest();
            break;
        case RequestType::RequestSelectMessage:
            HandleSelectMessageRequest(request);
            break;

        default:
            break;
        }

        SendStateUpdate();
    }
    catch (const std::exception& e) {
        std::string errorMsg = e.what();
        SendLogMessage(L"Lỗi xử lý request: " +
            AnsiToWide(errorMsg.c_str()), 2 | kLogTech);
    }
}

void AppController::DoPeriodicPoll() {
    if (!rciClient_ || !rciClient_->IsConnected()) return;
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastCommandTime_).count();

    const bool fastPoll = nearTarget_ && printerModel_->GetState().status == PrinterStateType::Printing;
    if (elapsed < (fastPoll ? kNearPollIntervalMs : kPollIntervalMs)) return;
    // [R54] Gần đủ sản lượng: hỏi print count mỗi 100 ms, còn status vẫn giữ chu kỳ 300 ms (không tăng tải lên máy in).
    const auto statusAge = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastStatusPoll_).count();
    if (!fastPoll || statusAge >= kPollIntervalMs) {
        lastStatusPoll_ = now;
        HandleStatusRequest();
        // [2026-11-16 R24] Có request của UI đang chờ (vd Stop Print) -> dừng poll để xử lý ngay.
        if (!requestQueue_.Empty()) return;
    }
    if (ShouldGetPrintCount()) {
        ReadPrintCount(true);   // [R56]
    }
    if (ShouldAutoStartJet()) {
        HandleStartJetRequest();
    }
    // [2026-11-16 R22] bỏ UpdatePrinterState(): việc báo mất kết nối do OnConnectionLost() đảm nhiệm
    // (gọi ở đây sẽ gửi thông báo trùng).
}

void AppController::TryReconnect() {
    if (reconnectAttempts_ >= MAX_RECONNECT_ATTEMPTS) return; // không log nữa
    auto lastIp = printerModel_->GetIpAddress();
    if (lastIp.empty()) return;

    reconnectAttempts_++;
    SendLogMessage(
        L"Tự động reconnect lần " + std::to_wstring(reconnectAttempts_) +
        L" tới " + lastIp + L"...", 1 | kLogTech);
    Request req{ RequestType::RequestConnect };
    req.data = lastIp;
    requestQueue_.Push(req);
}
// ================== Request handlers ==================
// Poll/status
void AppController::HandleStatusRequest() {
    if (!rciClient_ || !rciClient_->IsConnected()) return;

    PrinterStatus raw = rciClient_->RequestStatusEx();
    if (!rciClient_->IsConnected()) return;

    // [2026-11-16 R18] Reply không hợp lệ (timeout/NAK/sai checksum): KHÔNG dùng dữ liệu mặc định
    // (trước đây bị hiểu là jet tắt/không in/hết cảnh báo). Lỗi liên tiếp nhiều lần -> coi như mất kết nối.
    if (!raw.valid) {
        if (++statusFailCount_ >= kMaxStatusFailures) {
            SendLogMessage(L"❌ Máy in không trả lời status " + std::to_wstring(kMaxStatusFailures) +
                L" lần liên tiếp - coi như mất kết nối", 2);
            statusFailCount_ = 0;
            rciClient_->Disconnect();   // vòng lặp worker sẽ gọi OnConnectionLost()
        }
        return;
    }
    statusFailCount_ = 0;

    // =========================
    // A) LOG P-STATUS / C-STATUS (chỉ khi đổi)
    // =========================

    // 1) P-STATUS
    if (!hasLastStatus_ || raw.pStatus != lastPStatus_) {
        if (raw.pStatus == 0 && hasLastStatus_ && lastPStatus_ != 0) {
            SendLogMessage(L"✅ Máy in đã hết lỗi", 4);
        }
        else if (raw.pStatus != 0) {
            SendLogMessage(L"🔴 Lỗi máy in: " + raw.pStatusText, 2);
            SendLogMessage(L"P-STATUS=0x" + ToHex2(raw.pStatus), 2 | kLogTech);
        }
        lastPStatus_ = raw.pStatus;
    }

    // 2) C-STATUS (thêm log cleared + sửa level)
    if (!hasLastStatus_ || raw.cStatus != lastCStatus_) {
        if (raw.cStatus == 0 && hasLastStatus_ && lastCStatus_ != 0) {
            SendLogMessage(L"✅ C-STATUS cleared", 4 | kLogTech);
        }
        else if (raw.cStatus != 0) {
            // 0x42/0x43 là warning; còn lại coi như error
            int level = (raw.cStatus == 0x42 || raw.cStatus == 0x43) ? 1 : 2;
            SendLogMessage(L"🟠 C-STATUS=0x" + ToHex2(raw.cStatus) + L" " + raw.cStatusText, level | kLogTech);
        }
        lastCStatus_ = raw.cStatus;
    }

    // =========================
    // B) WARNING MASK (0x14) - DIFF BIT (ON/OFF)
    // =========================
    if (!hasLastStatus_ || raw.errorMask != lastErrorMask_) {
        const uint32_t prev = hasLastStatus_ ? lastErrorMask_ : 0;
        const uint32_t now = raw.errorMask;

        const uint32_t added = now & ~prev;
        const uint32_t cleared = prev & ~now;

        if (added) {
            auto addedList = DecodeWarningMask(added);
            if (!addedList.empty()) {
                SendLogMessage(L"⚠️ Warning ON: " + JoinWithComma(addedList), 1);
            }
            else {
                SendLogMessage(L"⚠️ Warning ON (mask=0x" + ToHex8(added) + L")", 1 | kLogTech);
            }
        }

        if (cleared) {
            auto clearedList = DecodeWarningMask(cleared);
            if (!clearedList.empty()) {
                SendLogMessage(L"✅ Warning OFF: " + JoinWithComma(clearedList), 4);
            }
            else {
                SendLogMessage(L"✅ Warning OFF (mask=0x" + ToHex8(cleared) + L")", 4 | kLogTech);
            }
        }

        if (hasLastStatus_ && prev != 0 && now == 0) {
            SendLogMessage(L"✅ All warnings cleared (mask=0)", 4 | kLogTech);
        }

        lastErrorMask_ = now;
    }

    hasLastStatus_ = true;
    PollEnhancedErrors();   // [2026-12-13 R60] thiếu / sai / hết hạn hộp mực - dung môi (lệnh 14H không báo)

    // [2026-12-06 R56] Máy vừa chuyển từ ĐANG IN sang không in (đủ sản lượng / bấm DỪNG / dừng trên máy / lỗi):
    // đọc bộ đếm lần cuối để tính cả các bản in sau lần hỏi gần nhất, ghi số thật (kể cả in thừa).
    if (lastRawPrinting_ && !raw.printing) FinishJob();
    // [2026-12-06 R57] Máy BẮT ĐẦU in lại (bấm IN trên bảng điều khiển sau lỗi / sau khi đủ...): lượt in vẫn mở -> đếm tiếp,
    // cho phép gửi lại lệnh dừng khi đủ sản lượng.
    if (!lastRawPrinting_ && raw.printing && jobActive_) stopAtTargetSent_ = false;
    lastRawPrinting_ = raw.printing;

    // =========================
    // C) UPDATE STATE MACHINE
    // =========================
    PrinterState st = printerModel_->GetState();

    st.jetOn = raw.jetOn;
    st.printing = raw.printing;
    st.jetTransitioning = jetTransitioning_;
    st.warnings = BuildActiveWarnings(raw.pStatus, raw.jetState, raw.errorMask);   // [2026-11-18 R35] hiển thị cảnh báo của máy trên UI
    if (hasEnhanced_)   // [2026-12-13 R60]
        for (const auto& w : DecodeEnhancedErrors(enhancedM1_, enhancedM2_)) st.warnings.push_back(L"Cảnh báo: " + w);

    const bool jetFault = (raw.jetState == 0x04);
    const bool hasFault = (raw.pStatus != 0) || jetFault;
    const bool hasWarning = (raw.errorMask != 0);

    const bool jetOnNow = raw.jetOn;

    // =========================
    // D) HANDLE TRANSITION (Start/Stop Jet)
    // =========================
    if (jetTransitioning_) {
        if (!hasInitialStatus_) {
            lastJetOn_ = jetOnNow;
            hasInitialStatus_ = true;
        }

        // ✅ Nếu có FAULT trong lúc transition → kết thúc transition ngay để khỏi kẹt
        bool transitionDone = hasFault;

        // [2026-12-13 R60] MP65969-7: máy kiểm tra mực/dung môi SAU khi ACK Start Jet, thấp thì HUỶ khởi động
        // (jet vẫn Stopped, không có P-STATUS). Trước đây phần mềm chờ "Đang khởi động Jet..." tới hết thời gian chờ.
        if (!transitionDone && st.status == PrinterStateType::StartingJet && raw.jetState == 0x03) {
            std::wstring why;
            if (raw.errorMask & ((1u << 3) | (1u << 4))) why = CheckJetStartBlockers(0, raw.jetState, raw.errorMask);
            else if (hasEnhanced_) why = CheckJetStartEnhancedBlockers(enhancedM1_, enhancedM2_);
            if (!why.empty()) {
                SendLogMessage(L"⛔ Máy huỷ khởi động jet: " + why, 2);
                transitionDone = true;
            }
        }

        // [2026-11-16 R21] Watchdog: quá thời gian chờ thì thôi chờ, lấy trạng thái thật của máy (tránh kẹt vĩnh viễn).
        if (!transitionDone &&
            std::chrono::steady_clock::now() - jetTransitionStart_ > kJetTransitionTimeout) {
            SendLogMessage(L"⚠️ Quá thời gian chờ jet chuyển trạng thái - lấy trạng thái hiện tại của máy", 1);
            transitionDone = true;
        }

        if (!transitionDone) {
            if (st.status == PrinterStateType::StartingJet) {
                transitionDone = (raw.jetState == 0x00 /*RUNNING*/);
            }
            else if (st.status == PrinterStateType::StopingJet) {
                transitionDone = (raw.jetState == 0x03 /*STOPPED*/);
            }
            else {
                transitionDone = (jetOnNow != lastJetOn_);
            }
        }

        if (transitionDone) {
            jetTransitioning_ = false;
            st.jetTransitioning = false;

            if (hasFault) {
                st.status = PrinterStateType::Error;
                st.errorMessage = (raw.pStatus != 0)
                    ? (L"P-STATUS=0x" + ToHex2(raw.pStatus) + L" " + raw.pStatusText)
                    : L"JET FAULT (jetState=0x04)";
            }
            else if (raw.printing) {
                st.status = PrinterStateType::Printing;
                st.errorMessage.clear();
            }
            else if (raw.jetOn) {
                st.status = PrinterStateType::Ready;
                st.errorMessage.clear();
            }
            else {
                st.status = PrinterStateType::Idle;
                st.errorMessage.clear();
            }

            // (tuỳ chọn) warning chỉ hiển thị nhẹ
            // if (!hasFault && hasWarning) st.statusText += L" ⚠️";

            st.statusText = StateToText(st);

            lastJetOn_ = jetOnNow;
            printerModel_->SetState(st);
            SendStateUpdate();
            return;
        }

        // [2026-11-16 R21] bỏ dòng log lặp lại mỗi chu kỳ poll ("Transition chưa xong").

        st.statusText = StateToText(st);
        printerModel_->SetStatusText(st.statusText);
        printerModel_->SetState(st);
        SendStateUpdate();
        return;
    }

    // =========================
    // E) NORMAL STATE
    // =========================
    if (hasFault) {
        st.status = PrinterStateType::Error;
        st.errorMessage = (raw.pStatus != 0)
            ? (L"P-STATUS=0x" + ToHex2(raw.pStatus) + L" " + raw.pStatusText)
            : L"JET FAULT (jetState=0x04)";
    }
    else if (raw.printing) {
        st.status = PrinterStateType::Printing;
        st.errorMessage.clear();
    }
    else if (raw.jetOn) {
        st.status = PrinterStateType::Ready;
        st.errorMessage.clear();
    }
    else {
        st.status = PrinterStateType::Idle;
        st.errorMessage.clear();
    }

    st.statusText = StateToText(st);

    lastJetOn_ = jetOnNow;
    hasInitialStatus_ = true;
    printerModel_->SetStatusText(st.statusText);
    printerModel_->SetState(st);
    SendStateUpdate();
}
// [2026-12-06 R56] Đọc bộ đếm máy (141D) và cộng dồn sản lượng theo từng bước tăng (thay "count - mốc" của R38).
// allowStop = true: đủ sản lượng thì gửi lệnh dừng (poll thường); false: chỉ cập nhật số (lần đọc cuối sau khi máy dừng).
bool AppController::ReadPrintCount(bool allowStop) {
    if (!rciClient_ || !rciClient_->IsConnected()) return false;

    uint32_t count = 0;
    std::string msgName;
    if (!rciClient_->RequestMessagePrintCount(count, msgName, "", kPollTimeoutMs)) return false;
    // [2026-12-12 R59] Máy thật không trả tên bản tin trong 141D -> tên rỗng là bình thường (không còn coi là lỗi).
    while (!msgName.empty() && msgName.back() == ' ') msgName.pop_back();

    if (!jobActive_) {
        // Máy đang in nhưng KHÔNG phải lượt in do phần mềm bắt đầu (in từ bảng điều khiển, hoặc phần mềm mở lại giữa chừng):
        // chỉ theo dõi, KHÔNG tự dừng theo số lượng (không biết mốc bắt đầu).
        if (allowStop && !foreignPrintWarned_) {
            foreignPrintWarned_ = true;
            SendLogMessage(L"⚠️ Máy đang in nhưng không phải lệnh IN từ phần mềm - phần mềm KHÔNG tự dừng theo số lượng", 1);
        }
        lastMachineCount_ = count;
        return true;
    }

    // Máy đã chuyển sang bản tin khác (đổi trên bảng điều khiển) -> bộ đếm không thuộc lượt in này.
    // [2026-12-06 R57] KHÔNG đóng lượt in: tạm ngừng đếm, dừng in 1 lần; quay lại đúng bản tin thì đếm tiếp.
    // [R59] chỉ so được khi máy có trả tên; máy không trả tên -> dựa vào kiểm tra bộ đếm bất thường bên dưới.
    if (!msgName.empty() && !jobMessage_.empty() && _stricmp(msgName.c_str(), jobMessage_.c_str()) != 0) {
        if (!msgMismatch_) {
            msgMismatch_ = true;
            SendLogMessage(L"⛔ Máy đã chuyển sang bản tin '" + Utf8ToWide(msgName) + L"' trong khi lượt in dùng '" + Utf8ToWide(jobMessage_) +
                L"' - tạm ngừng tính sản lượng (đã in " + std::to_wstring(jobPrinted_) + L") và dừng in", 2);
            SavePrintDataOnExit();
            if (allowStop) StopPrintReliable(L"đổi bản tin");
        }
        return true;
    }
    const auto tnow = std::chrono::steady_clock::now();
    if (msgMismatch_ || rebaseline_) {   // lấy mốc mới, không cộng (bộ đếm vừa bị SET / thuộc lúc máy ở bản tin khác)
        if (msgMismatch_)
            SendLogMessage(L"↩️ Máy đã quay lại bản tin '" + Utf8ToWide(jobMessage_) + L"' - đếm tiếp từ " + std::to_wstring(jobPrinted_), 1);
        msgMismatch_ = false; rebaseline_ = false; suspectPending_ = false;
        lastMachineCount_ = count; lastCountTime_ = tnow; hasCountTime_ = true;
        return true;
    }

    // [2026-12-06 R57] Giá trị bất thường (bộ đếm GIẢM, hoặc tăng nhanh hơn mức máy có thể in) phải được lần đọc kế tiếp
    // xác nhận mới dùng: 1 lần đọc sai không làm báo "đã đạt" sai / dừng sớm (N5).
    const double dt = hasCountTime_ ? std::chrono::duration<double>(tnow - lastCountTime_).count() : -1.0;
    const bool down = count < lastMachineCount_;
    const bool jump = !down && dt >= 0 && (double)(count - lastMachineCount_) > kMaxJumpBase + kMaxPrintRatePerSec * dt;
    if (down || jump) {
        if (!suspectPending_) {
            suspectPending_ = true; suspectDown_ = down; suspectValue_ = count;
            return true;   // chờ lần đọc sau
        }
    }
    else if (suspectPending_ && (suspectDown_ || suspectValue_ > count)) {
        SendLogMessage(L"⚠️ Bỏ qua 1 lần đọc bộ đếm bất thường (" + std::to_wstring(suspectValue_) + L", trước đó " +
            std::to_wstring(lastMachineCount_) + L", hiện tại " + std::to_wstring(count) + L")", 1);
    }
    suspectPending_ = false;

    // [2026-12-12 R59] Thay đổi bất thường ĐÃ được lần đọc sau xác nhận mà phần tăng không thể là bản in thật
    // (vd đổi bản tin trên bảng điều khiển: bộ đếm nhảy sang bộ đếm của bản tin khác; máy thật không trả tên trong 141D
    // nên không so tên được) -> KHÔNG cộng vào sản lượng, lấy mốc mới, dừng in để người vận hành kiểm tra
    // (bấm IN lại = in tiếp từ số đã in).
    {
        const uint32_t implied = down ? count : count - lastMachineCount_;
        if ((down || jump) && dt >= 0 && (double)implied > kMaxJumpBase + kMaxPrintRatePerSec * dt) {
            SendLogMessage(L"⛔ Bộ đếm máy thay đổi bất thường (" + std::to_wstring(lastMachineCount_) + L" → " + std::to_wstring(count) +
                L") - có thể đã đổi bản tin / đặt lại bộ đếm trên máy. KHÔNG cộng vào sản lượng (đã in " + std::to_wstring(jobPrinted_) +
                L"), dừng in để kiểm tra", 2);
            lastMachineCount_ = count;
            lastCountTime_ = tnow; hasCountTime_ = true;
            SavePrintDataOnExit();
            if (allowStop) StopPrintReliable(L"bộ đếm bất thường");
            return true;
        }
    }

    uint32_t delta = 0;
    if (!down) {
        delta = count - lastMachineCount_;
    }
    else {   // bộ đếm GIẢM 2 lần liên tiếp: bị đặt lại trên máy -> coi như đếm lại từ 0
        delta = count;
        SendLogMessage(L"⚠️ Bộ đếm trên máy giảm từ " + std::to_wstring(lastMachineCount_) + L" về " + std::to_wstring(count) +
            L" (bị đặt lại?) - tiếp tục cộng dồn sản lượng", 1);
    }
    lastMachineCount_ = count;
    lastCountTime_ = tnow; hasCountTime_ = true;
    jobPrinted_ += (int)delta;
    const int printed = jobPrinted_;
    const int targetCount = printerModel_->GetTargetCount();

    {   // [R54] ước lượng tốc độ in và xác định "gần đủ sản lượng" (theo số đã in cộng dồn)
        if (hasPrevCount_ && (uint32_t)printed >= prevCount_) {
            const double dt = std::chrono::duration<double>(tnow - prevCountTime_).count();
            if (dt > 0.05) {
                const double inst = (printed - (int)prevCount_) / dt;
                printRate_ = printRate_ <= 0 ? inst : 0.5 * printRate_ + 0.5 * inst;
            }
        }
        prevCount_ = (uint32_t)printed; prevCountTime_ = tnow; hasPrevCount_ = true;
        const int remaining = targetCount - printed;
        nearTarget_ = targetCount > 0 && remaining > 0 &&
            remaining <= (std::max)(kNearMinRemaining, (int)std::ceil(printRate_ * kNearLookaheadSec));
    }

    const bool changed = printed != printerModel_->GetCurrentCount();
    printerModel_->UpdateJobProgress(printed);   // [R56] hiển thị số THẬT (có thể lớn hơn mục tiêu nếu in thừa)

    if (allowStop && targetCount > 0 && printed >= targetCount && !stopAtTargetSent_) {
        // ĐỦ SẢN LƯỢNG -> dừng in để tránh in thừa (gửi lại nếu máy không xác nhận).
        stopAtTargetSent_ = true;
        isTargetConfirmed_ = false;
        SendLogMessage(L"✅ Đã đạt số lượng in", 4);
        if (StopPrintReliable(L"đủ sản lượng")) {
            SendLogMessage(L"⏹️ Đủ sản lượng - đã dừng in", 0);
        }
        else {
            stopAtTargetSent_ = false;
            isTargetConfirmed_ = true;
            SendLogMessage(L"❌ Đủ sản lượng nhưng chưa dừng được máy - sẽ thử lại", 2);
        }
    }

    // [R56] Lưu tiến độ định kỳ khi đang in (mất điện giữa ca không mất số đã in).
    const auto now = std::chrono::steady_clock::now();
    if (changed && now - lastProgressSave_ >= std::chrono::milliseconds(kProgressSaveMs)) {
        lastProgressSave_ = now;
        SavePrintDataOnExit();
    }
    lastCommandTime_ = now;
    return true;
}

// [2026-12-06 R56] Máy đã dừng in: đọc bộ đếm lần cuối, báo số thật (kể cả in thừa / còn thiếu), lưu tiến độ.
// [2026-12-06 R57] KHÔNG đóng lượt in: máy in lại (bấm IN trên máy sau lỗi, hoặc bấm IN trên phần mềm) thì đếm tiếp và vẫn tự dừng khi đủ.
void AppController::FinishJob() {
    if (!jobActive_) return;
    ReadPrintCount(false);
    const int target = printerModel_->GetTargetCount();
    const int printed = jobPrinted_;
    std::wstring msg;
    int level = 4;
    if (target > 0 && printed < target) {
        msg = L"⏸️ Máy ngừng in: đã in " + std::to_wstring(printed) + L"/" + std::to_wstring(target) +
            L" (còn thiếu " + std::to_wstring(target - printed) + L") - bấm IN để in tiếp";
    }
    else {
        msg = L"📊 Kết thúc lượt in: đã in " + std::to_wstring(printed) + L"/" + std::to_wstring(target);
        if (target > 0 && printed > target) { msg += L" (in thừa " + std::to_wstring(printed - target) + L")"; level = 1; }
    }
    SendLogMessage(msg, level);
    lastProgressSave_ = std::chrono::steady_clock::now();
    SavePrintDataOnExit();
    SendStateUpdate();
}

// [2026-12-06 R56] Gửi Dừng in tin cậy: lần đầu chờ ngắn; không có xác nhận thì hỏi trạng thái, máy còn in thì gửi lại
// (manual: khi dùng encoder, máy có thể không trả lời lệnh dừng đầu tiên). Tối đa 3 lần.
bool AppController::StopPrintReliable(const std::wstring& why) {
    for (int attempt = 1; attempt <= 3; ++attempt) {
        if (!rciClient_ || !rciClient_->IsConnected()) return false;
        if (rciClient_->StopPrint(attempt == 1 ? kStopFirstTimeoutMs : kStopRetryTimeoutMs)) {
            if (attempt > 1) SendLogMessage(L"⏹️ Máy xác nhận dừng in sau " + std::to_wstring(attempt) + L" lần gửi", 1 | kLogTech);
            lastCommandTime_ = std::chrono::steady_clock::now();
            return true;
        }
        const PrinterStatus s = rciClient_->RequestStatusEx();
        if (s.valid && !s.printing) {
            SendLogMessage(L"⏹️ Máy đã dừng in (không nhận được xác nhận lệnh dừng)", 1 | kLogTech);
            return true;
        }
        if (attempt < 3)
            SendLogMessage(L"⚠️ Lệnh dừng in (" + why + L") chưa được máy xác nhận - gửi lại lần " + std::to_wstring(attempt + 1), 1 | kLogTech);
    }
    SendLogMessage(L"❌ Gửi lệnh dừng in 3 lần không thành công - HÃY DỪNG IN TRÊN MÁY", 2);
    return false;
}
// Print
// [2026-11-13 R07] Quy trình in theo tài liệu RCI (MP65969-7):
//   (1) bật jet nếu cần -> (2) Load Print Message (30D) một message ĐÃ CÓ trên máy
//   -> (3) Download Remote Field Data (29D, UTF-8) -> (4) Start Print (17D).
// Trước đây code tải remote field TRƯỚC khi có message rồi Load một tên "JOBn" chưa từng tồn tại.
// Lưu ý: 8800/8900/CJ400 bỏ qua print count của 30D; số lượng đích dùng 140D (nút SET).
void AppController::HandleStartPrintRequest(const Request& req) {
    if (!rciClient_ || !rciClient_->IsConnected()) {
        SendLogMessage(L"Chưa kết nối máy in", 2);
        return;
    }
    if (!isTargetConfirmed_) {
        SendLogMessage(L"⚠️ Vui lòng SET lại số lượng trước khi in", 1);
        return;
    }
    // [2026-12-06 R56] Người dùng bấm DỪNG trong lúc chuỗi lệnh bắt đầu in đang chạy -> huỷ, KHÔNG gửi Start Print.
    auto aborted = [&]() {
        if (!StopRequested()) return false;
        SendLogMessage(L"⏹️ Huỷ lệnh IN vì đã bấm DỪNG", 1);
        return true;
    };
    PrinterStatus raw = rciClient_->RequestStatusEx();
    if (!raw.valid) {   // [2026-11-16 R18]
        SendLogMessage(L"Không đọc được trạng thái máy in - huỷ in", 2);
        return;
    }
    // [2026-11-18 R34] Điều kiện bắt đầu in: hết mực/dung môi, lỗi nghiêm trọng chưa xoá -> KHÔNG in.
    {
        const std::wstring why = CheckPrintBlockers(raw.pStatus, raw.jetState, raw.errorMask);
        if (!why.empty()) {
            SendLogMessage(L"⛔ Không cho phép in: " + why, 2);
            return;
        }
    }
    std::string messageName;
    {   // [2026-11-16 R28]
        std::lock_guard<std::mutex> lock(nameMutex_);
        messageName = printMessageName_;
    }
    if (aborted()) return;
    if (!raw.jetOn && !HandleStartJetRequest()) {
        SendLogMessage(L"Không bật được jet - huỷ in", 2);
        return;
    }
    if (aborted()) return;
    // (2) Load message
    if (!messageName.empty()) {
        const uint16_t cnt = (uint16_t)(std::min)(req.count, 65535);
        if (!rciClient_->LoadMessage(messageName, cnt)) {
            SendLogMessage(L"❌ Máy không nhận bản tin '" + Utf8ToWide(messageName) +
                L"' - kiểm tra bản tin còn trên máy và tên bản tin không có dấu", 2);
            return;
        }
        PrinterState st = printerModel_->GetState();   // [2026-12-12 R59] bản tin hiện hành = bản tin vừa tải
        st.messageName = Utf8ToWide(messageName);
        printerModel_->SetState(st);
    }
    else {
        SendLogMessage(L"Dùng message đang chọn trên máy (chưa đặt tên message)", 1);
    }
    // (3) Remote field data (UTF-8). [2026-11-18 R33] kích thước dữ liệu phải BẰNG đúng kích thước remote field:
    //     đọc 157D, từ chối nếu dài hơn, đệm khoảng trắng nếu ngắn hơn.
    // [2026-11-23 R47] Gửi theo TÊN (158D) thay vì 29D (29D đòi tổng ký tự của tất cả field -> NAK 64).
    // [2026-12-14 R62] Gửi MỌI trường của bản tin (tối đa 4) trong MỘT lệnh 158D; trường trống = khoảng trắng.
    if (aborted()) return;
    {
        std::vector<std::pair<std::string, std::string>> pairs;
        if (!PrepareFieldPairs(req.data, pairs)) return;
        if (!pairs.empty() && !rciClient_->SendRemoteFieldsByName(pairs, 3000)) {
            SendLogMessage(L"❌ Máy không nhận dữ liệu in (remote field) - kiểm tra tên / độ dài các trường - huỷ in", 2);
            return;
        }
    }
    if (aborted()) return;
    // [2026-12-06 R56] Bộ đếm máy + bản tin lúc bắt đầu (bắt buộc; trước đây đọc lỗi thì mốc = 0 -> báo "đã đạt" sai).
    uint32_t c0 = 0; std::string n0;
    if (!rciClient_->RequestMessagePrintCount(c0, n0, "", kPollTimeoutMs) &&
        !rciClient_->RequestMessagePrintCount(c0, n0, "", 1000)) {
        SendLogMessage(L"❌ Không đọc được bộ đếm của máy (141D) - huỷ in để tránh tính sai sản lượng", 2);
        return;
    }
    while (!n0.empty() && n0.back() == ' ') n0.pop_back();
    if (n0.empty()) n0 = messageName;   // [2026-12-12 R59] máy không trả tên trong 141D -> dùng bản tin vừa tải (30D)
    if (aborted()) return;

    // [2026-12-06 R57] IN TIẾP: lượt in trước chưa đủ, cùng nội dung + cùng bản tin -> đếm tiếp từ số đã in (bấm DỪNG = tạm dừng).
    // [R59] không biết tên bản tin (chưa chọn bản tin + máy không trả tên) -> chỉ so nội dung.
    const int target = printerModel_->GetTargetCount();
    const bool sameMsg = (n0.empty() && jobMessage_.empty()) ||
        (!n0.empty() && !jobMessage_.empty() && _stricmp(n0.c_str(), jobMessage_.c_str()) == 0);
    const bool resume = jobActive_ && jobPrinted_ > 0 && target > 0 && jobPrinted_ < target &&
        SameFieldValues(req.data, jobContent_) && sameMsg;   // [R62] so từng trường (bỏ khoảng trắng đệm)
    if (resume) {
        if (!msgMismatch_ && !rebaseline_ && c0 > lastMachineCount_) {   // bản in lúc phần mềm không theo dõi (vd đang mất kết nối)
            const uint32_t extra = c0 - lastMachineCount_;
            jobPrinted_ += (int)extra;
            SendLogMessage(L"⚠️ Bộ đếm máy tăng thêm " + std::to_wstring(extra) + L" trong lúc tạm dừng - đã cộng vào sản lượng", 1);
        }
        lastMachineCount_ = c0;
        lastCountTime_ = std::chrono::steady_clock::now(); hasCountTime_ = true;
        msgMismatch_ = false; rebaseline_ = false; suspectPending_ = false;
        printerModel_->UpdateJobProgress(jobPrinted_);
        if (jobPrinted_ >= target) {
            isTargetConfirmed_ = false;
            SendLogMessage(L"✅ Đã đủ sản lượng (" + std::to_wstring(jobPrinted_) + L"/" + std::to_wstring(target) + L") - không in tiếp", 4);
            SavePrintDataOnExit();
            SendStateUpdate();
            return;
        }
    }
    else {
        if (jobActive_ && jobPrinted_ > 0 && jobPrinted_ < target)
            SendLogMessage(L"ℹ️ Bắt đầu lượt in mới (nội dung / bản tin khác) " +
                std::to_wstring(jobPrinted_) + L"/" + std::to_wstring(target), 1);
        StartJobTracking(req.data, c0, n0);
        printerModel_->SetCurrentJob(req.data, req.count);
    }
    // [2026-12-06 R57] Lượt in được bật TRƯỚC khi gửi Start Print: máy trả lời chậm / mất trả lời nhưng vẫn in
    // thì vẫn đếm và tự dừng khi đủ (N2).
    jobActive_ = true;
    stopAtTargetSent_ = false;
    foreignPrintWarned_ = false;
    ResetRateTracking();
    lastProgressSave_ = std::chrono::steady_clock::now();
    SavePrintDataOnExit();
    // (4) Start print (đã kiểm tra ACK + P-STATUS)
    if (!rciClient_->StartPrint()) {
        const PrinterStatus s = rciClient_->IsConnected() ? rciClient_->RequestStatusEx() : PrinterStatus{};
        if (s.valid && !s.printing) {
            SendLogMessage(L"❌ Máy không bắt đầu in (Lỗi StartPrint)", 2);
            return;
        }
        if (!s.valid) {   // không biết máy có in hay không: lượt in vẫn mở -> nếu máy in thì vẫn đếm + tự dừng khi đủ
            SendLogMessage(L"⚠️ Máy không xác nhận lệnh Start Print và chưa đọc được trạng thái - kiểm tra máy; "
                L"nếu máy in, phần mềm vẫn đếm và tự dừng khi đủ", 2);
            return;
        }
        SendLogMessage(L"⚠️ Máy không xác nhận lệnh Start Print nhưng ĐANG IN - vẫn theo dõi sản lượng và tự dừng khi đủ", 1);
    }
    if (resume)
        SendLogMessage(L"▶️ In tiếp: đã in " + std::to_wstring(jobPrinted_) + L"/" + std::to_wstring(target), 4);
    else
        SendLogMessage(L"▶️ Đã gửi job in mới", 4);
    lastCommandTime_ = std::chrono::steady_clock::now();
}

// [2026-12-13 R60] Hỏi 174D (Enhanced Error Request) định kỳ: "không tìm thấy hộp mực / dung môi", hộp không hợp lệ / hết hạn...
// Lệnh 14H KHÔNG báo các cảnh báo này (trace 12/12: màn hình máy báo thiếu cả 2 hộp, 14H chỉ có bit 6).
// Máy không hỗ trợ (NAK 17) hoặc 3 lần liên tiếp không trả lời -> thôi hỏi trong phiên kết nối này.
bool AppController::PollEnhancedErrors(bool force) {
    if (enhancedSupport_ == 0 || !rciClient_ || !rciClient_->IsConnected()) return false;
    if (!force && nearTarget_) return false;
    const auto now = std::chrono::steady_clock::now();
    if (!force && lastEnhancedPoll_ != std::chrono::steady_clock::time_point{} &&
        now - lastEnhancedPoll_ < std::chrono::milliseconds(jetTransitioning_ ? 1000 : kEnhancedPollMs)) return false;   // đang khởi động jet: 1 s
    lastEnhancedPoll_ = now;

    uint32_t m1 = 0, m2 = 0; bool unsupported = false;
    if (!rciClient_->RequestEnhancedErrors(m1, m2, kPollTimeoutMs, &unsupported)) {
        if (unsupported) {
            enhancedSupport_ = 0;
            SendLogMessage(L"ℹ️ Máy không hỗ trợ lệnh 174D (cảnh báo hộp mực/dung môi) - chỉ dùng cảnh báo của lệnh trạng thái", 3 | kLogTech);
        }
        else if (++enhancedFail_ >= 3) {
            enhancedSupport_ = 0;
            SendLogMessage(L"⚠️ Máy không trả lời lệnh 174D 3 lần liên tiếp - thôi đọc cảnh báo hộp mực/dung môi trong lần kết nối này", 1 | kLogTech);
        }
        return false;
    }
    enhancedSupport_ = 1; enhancedFail_ = 0;
    const uint32_t p1 = hasEnhanced_ ? enhancedM1_ : 0, p2 = hasEnhanced_ ? enhancedM2_ : 0;
    const uint32_t c31 = ~(1u << 31);   // bit 31 mask 1 chỉ là cờ "có cảnh báo ở mask 2"
    const auto added = DecodeEnhancedErrors((m1 & ~p1) & c31, m2 & ~p2);
    const auto cleared = DecodeEnhancedErrors((p1 & ~m1) & c31, p2 & ~m2);
    if (!added.empty()) SendLogMessage(L"⚠️ Warning ON: " + JoinList(added, L", "), 1);
    if (!cleared.empty()) SendLogMessage(L"✅ Warning OFF: " + JoinList(cleared, L", "), 4);
    enhancedM1_ = m1; enhancedM2_ = m2; hasEnhanced_ = true;
    return true;
}

// [2026-12-06 R57] Bắt đầu theo dõi một lượt in mới: số đã in = 0, mốc = bộ đếm máy hiện tại.
void AppController::StartJobTracking(const std::wstring& content, uint32_t machineCount, const std::string& msg) {
    jobActive_ = true;
    jobPrinted_ = 0;
    jobContent_ = content;
    jobMessage_ = msg;
    lastMachineCount_ = machineCount;
    lastCountTime_ = std::chrono::steady_clock::now(); hasCountTime_ = true;
    msgMismatch_ = false; rebaseline_ = false; suspectPending_ = false;
}

void AppController::HandleStopPrintRequest() {
    // [2026-12-06 R56] Chưa kết nối: KHÔNG được báo "đã gửi lệnh dừng" (trước đây báo sai).
    if (!rciClient_ || !rciClient_->IsConnected()) {
        SendLogMessage(L"❌ Chưa kết nối máy in - KHÔNG gửi được lệnh dừng. Hãy dừng in trên máy", 2);
        return;
    }
    // [R56] gửi lại nếu máy không xác nhận (vd encoder dừng giữa bản in)
    if (!StopPrintReliable(L"bấm DỪNG")) return;
    SendLogMessage(L"⏹️ Đã gửi lệnh dừng in", 4);
    lastCommandTime_ = std::chrono::steady_clock::now();
}
// Job/content/count
void AppController::HandleUploadContentRequest(const Request& request) {
    int target = request.count;
    if (target <= 0) target = 1;
    printerModel_->SetCurrentJob(request.data, target);
    SendLogMessage(L"Đã cập nhật nội dung in và số lượng: " + std::to_wstring(target), 4);
    SavePrintDataOnExit();
    lastCommandTime_ = std::chrono::steady_clock::now();
}

void AppController::HandleSetCountRequest(const Request& req) {
    int newTarget = req.count;
    if (!ValidatePrintCount(newTarget)) {
        SendLogMessage(L"Số lượng in phải từ 1 đến 999.999", 2);
        return;
    }
    if (!rciClient_ || !rciClient_->IsConnected()) {   // [2026-11-13 R14] thiếu kiểm tra kết nối
        SendLogMessage(L"Chưa kết nối máy in", 2);
        return;
    }
    // ✅ đảm bảo chọn đúng message trước khi set count
    // ví dụ: dùng lastLoadedMsgName_ (bạn cần lưu nó khi LoadMessage OK)
    bool ok = rciClient_->SetMessagePrintCount((uint32_t)newTarget, "", 3000);
    if (!ok) {
        SendLogMessage(L"❌ Máy không nhận số lượng in - bấm SET lại", 2);
        SendLogMessage(L"Set Message Print Count (0x8C) thất bại", 2 | kLogTech);
        return;
    }
    // ✅ cập nhật model sau khi printer OK
    stopAtTargetSent_ = false;   // [2026-11-18 R38]
    isTargetConfirmed_ = true;
    // [2026-12-06 R57] SET = lô mới: bỏ tiến độ lượt trước. Không giả định 140D đặt bộ đếm máy bằng bao nhiêu (C1):
    // lần đọc bộ đếm tới chỉ lấy mốc; bấm IN sẽ đọc mốc mới.
    if (jobActive_ && jobPrinted_ > 0)
        SendLogMessage(L"ℹ️ SET số lượng mới - bắt đầu lô mới " + std::to_wstring(jobPrinted_) + L")", 1);
    rebaseline_ = true;
    suspectPending_ = false;
    jobPrinted_ = 0;
    int curPrinted = printerModel_->GetCurrentCount();
    printerModel_->SetCurrentJob(printerModel_->GetCurrentJobContent(), newTarget);
    printerModel_->UpdateJobProgress(0);
    SavePrintDataOnExit();   // [2026-12-06 R57] lưu trên worker (trước đây UI gọi lưu ngay sau SetCount - trước khi worker xử lý)

    SendStateUpdate();
    SendLogMessage(L"✅ Đã gửi số lượng in lên máy", 4);
    lastCommandTime_ = std::chrono::steady_clock::now();
}

// [2026-11-13 R08] Lệnh 158D yêu cầu số ký tự của giá trị ĐÚNG bằng số ký tự tối đa của field
// (ngược lại máy trả NAK 23 "Parameter rejected"). Đọc độ dài bằng 157D rồi đệm khoảng trắng.
void AppController::HandleUploadRemoteFieldRequest(const Request& req)
{
    if (!rciClient_ || !rciClient_->IsConnected()) {
        SendLogMessage(L"❌ Chưa kết nối máy in", 2);
        return;
    }
    if (req.fieldName.empty()) {   // [2026-12-14 R62] nút Upload: mọi trường của bản tin hiện hành
        std::vector<std::pair<std::string, std::string>> pairs;
        if (!PrepareFieldPairs(req.data, pairs)) return;
        if (pairs.empty()) {
            SendLogMessage(L"⚠️ Bản tin hiện hành không có trường nhập liệu - không có gì để gửi", 1);
            return;
        }
        if (!rciClient_->SendRemoteFieldsByName(pairs, 3000)) {
            SendLogMessage(L"❌ Máy không nhận dữ liệu in - kiểm tra tên / độ dài các trường", 2);
            return;
        }
        std::wstring names;
        for (const auto& p : pairs) names += (names.empty() ? L"" : L", ") + Utf8ToWide(p.first);
        SendLogMessage(L"📤 Đã gửi dữ liệu " + std::to_wstring(pairs.size()) + L" trường: " + names, 4);
        SendLogMessage(L"158D: " + DescribeFieldValues(req.data), 0 | kLogTech);
    }
    else {
        std::string field = WideToUtf8(req.fieldName);
        std::string value;
        // [2026-11-18 R33] Dùng chung PrepareRemoteValue (đọc 157D, kiểm tra, đệm đúng kích thước). Không đọc được 157D -> huỷ.
        if (!PrepareRemoteValue(field, req.data, value, true)) return;
        if (!rciClient_->SendRemoteFieldDataByName(field, value, 3000)) {
            SendLogMessage(L"❌ Máy không nhận dữ liệu của trường " + req.fieldName, 2);
            return;
        }
    }
    int target = printerModel_->GetTargetCount();
    if (target <= 0) target = 1;

    printerModel_->SetCurrentJob(req.data, target);
    SavePrintDataOnExit();
    SendLogMessage(L"✅ Đã gửi nội dung in lên máy ", 4);
    lastCommandTime_ = std::chrono::steady_clock::now();
}
// [2026-11-18 R33] Chuẩn bị giá trị remote field: UTF-8, đúng BẰNG số ký tự của field (đệm khoảng trắng).
// requireField=true  : field phải tồn tại (upload theo tên).
// requireField=false : (đường 29D) nếu máy không báo field nào thì không đệm, để máy tự từ chối (NAK 63);
//                      field tên không khớp thì dùng field đầu tiên.
bool AppController::PrepareRemoteValue(const std::string& fieldName, const std::wstring& text,
    std::string& outValue, bool requireField)
{
    {
        const auto bytes = MessageBuilder().BuildTextUtf8(text);
        outValue.assign(bytes.begin(), bytes.end());
    }

    std::vector<RemoteFieldInfo> fields;
    if (!rciClient_->RequestRemoteFields(fields)) {
        SendLogMessage(L"❌ Không đọc được kích thước remote field (157D)", 2);
        return false;
    }
    if (fields.empty()) {
        if (requireField) {
            SendLogMessage(L"❌ Remote field không tồn tại trên máy: " + Utf8ToWide(fieldName), 2);
            return false;
        }
        return true;
    }
    const RemoteFieldInfo* info = nullptr;
    for (const auto& f : fields) if (f.name == fieldName) { info = &f; break; }
    if (!info) {
        if (requireField) {
            SendLogMessage(L"❌ Remote field không tồn tại trên máy: " + Utf8ToWide(fieldName), 2);
            return false;
        }
        info = &fields.front();
    }
    const size_t chars = Utf8CharCount(outValue);
    if (chars > info->maxChars) {
        SendLogMessage(L"❌ Giá trị dài " + std::to_wstring(chars) + L" ký tự, field chỉ nhận " +
            std::to_wstring((int)info->maxChars), 2);
        return false;
    }
    outValue.append(info->maxChars - chars, ' ');
    StoreRemoteFieldInfo(info->name, info->maxChars);
    return true;
}

// [2026-12-14 R62] Lưu toàn bộ danh sách trường của bản tin hiện hành (UI dựng số dòng nhập theo danh sách này).
void AppController::StoreRemoteFields(const std::vector<RemoteFieldInfo>& fields) {
    PrinterState st = printerModel_->GetState();
    st.remoteFields.clear();
    for (const auto& f : fields) st.remoteFields.push_back({ Utf8ToWide(f.name), (int)f.maxChars });
    st.remoteFieldsKnown = true;
    if (!fields.empty()) { st.remoteFieldName = Utf8ToWide(fields.front().name); st.remoteFieldMax = fields.front().maxChars; }
    else st.remoteFieldMax = 0;
    printerModel_->SetState(st);
}

// [2026-12-14 R62] content = giá trị các trường theo thứ tự 157D (nối bằng kFieldSep; nội dung cũ một chuỗi = trường 1).
bool AppController::PrepareFieldPairs(const std::wstring& content, std::vector<std::pair<std::string, std::string>>& out) {
    out.clear();
    std::vector<RemoteFieldInfo> fields;
    if (!rciClient_->RequestRemoteFields(fields)) {
        SendLogMessage(L"❌ Không đọc được danh sách trường của bản tin - huỷ để tránh gửi sai", 2);
        return false;
    }
    StoreRemoteFields(fields);
    SendStateUpdate();
    if ((int)fields.size() > kMaxRemoteFields) {
        SendLogMessage(L"⛔ Bản tin có " + std::to_wstring(fields.size()) + L" trường nhập liệu - phần mềm chỉ hỗ trợ tối đa " +
            std::to_wstring(kMaxRemoteFields) + L" trường - không gửi dữ liệu, không in", 2);
        return false;
    }
    const std::vector<std::wstring> values = SplitFieldValues(content);
    for (size_t i = fields.size(); i < values.size(); ++i) {
        std::wstring v = values[i];
        while (!v.empty() && v.back() == L' ') v.pop_back();
        if (!v.empty()) {
            if (fields.empty())
                SendLogMessage(L"❌ Bản tin hiện hành không có trường nhập liệu nhưng có dữ liệu in - chọn lại bản tin - huỷ", 2);
            else
                SendLogMessage(L"❌ Dữ liệu có " + std::to_wstring(values.size()) + L" trường nhưng bản tin chỉ có " +
                    std::to_wstring(fields.size()) + L" trường - chọn lại bản tin", 2);
            return false;
        }
    }
    for (size_t i = 0; i < fields.size(); ++i) {
        const std::wstring text = i < values.size() ? values[i] : std::wstring();
        const auto bytes = MessageBuilder().BuildTextUtf8(text);
        std::string v(bytes.begin(), bytes.end());
        const size_t chars = Utf8CharCount(v);
        if (chars > fields[i].maxChars) {
            SendLogMessage(L"❌ Trường " + Utf8ToWide(fields[i].name) + L": dài " + std::to_wstring(chars) +
                L" ký tự, trường chỉ nhận " + std::to_wstring((int)fields[i].maxChars), 2);
            return false;
        }
        v.append(fields[i].maxChars - chars, ' ');   // trường trống / ngắn -> khoảng trắng cho đủ độ dài
        out.emplace_back(fields[i].name, std::move(v));
    }
    if (fields.empty()) SendLogMessage(L"Bản tin hiện hành không có remote field - không gửi 158D", 0 | kLogTech);
    return true;
}

// Lưu tên + kích thước field vào state để UI hiển thị / giới hạn ô nhập.
void AppController::StoreRemoteFieldInfo(const std::string& name, int maxChars) {
    PrinterState st = printerModel_->GetState();
    st.remoteFieldName = Utf8ToWide(name);
    st.remoteFieldMax = maxChars;
    printerModel_->SetState(st);
}

// [2026-11-22 R44] ----- Danh sách bản tin trên máy (97D) + chọn bản tin (30D) -----
// Danh sách chỉ đọc được khi máy KHÔNG in (manual: 97D không hợp lệ khi đang in) -> đang in thì dùng danh sách đã lưu.
void AppController::HandleRefreshMessagesRequest() {
    if (!rciClient_ || !rciClient_->IsConnected()) return;
    PrinterStatus s = rciClient_->RequestStatusEx();
    if (s.valid && s.printing) {
        SendLogMessage(L"⏸️ Máy đang in - không đọc lại được danh sách bản tin (dùng danh sách đã lưu)", 1);
        return;
    }
    std::vector<std::string> names;
    bool busy = false;
    // [2026-12-12 R59] 3000 -> 1000 ms: máy thật trả 946 byte trong 5-10 ms (chậm nhất 323 ms); máy im lặng thì bớt treo worker.
    if (!rciClient_->RequestMessageList(names, 1000, &busy)) {
        if (busy) SendLogMessage(L"⏸️ Máy đang in - không đọc lại được danh sách bản tin", 1);
        else SendLogMessage(L"❌ Không đọc được danh sách bản tin từ máy (97D)", 2);
        return;
    }
    std::vector<std::wstring> list;
    for (const auto& n : names) list.push_back(Utf8ToWide(n));
    std::sort(list.begin(), list.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
    auto has = [&](const std::wstring& n) {
        for (const auto& x : list) if (_wcsicmp(x.c_str(), n.c_str()) == 0) return true;
        return false;
    };
    PrinterState st = printerModel_->GetState();
    if (st.messageName.empty()) {   // chưa biết bản tin đang tải trên máy: hỏi bằng 141D (tên toàn 0 = hiện hành)
        uint32_t c = 0; std::string cur;
        if (rciClient_->RequestMessagePrintCount(c, cur, "", kPollTimeoutMs) && !cur.empty()) st.messageName = Utf8ToWide(cur);
    }
    std::string sel;
    { std::lock_guard<std::mutex> lock(nameMutex_); sel = printMessageName_; }
    std::wstring selW = Utf8ToWide(sel);
    if (!list.empty() && !selW.empty() && !has(selW)) {
        SendLogMessage(L"⚠️ Bản tin đã chọn trước đó '" + selW + L"' không còn trên máy", 1);
        selW.clear();
        SetPrintMessageName("");
    }
    if (selW.empty() && has(st.messageName)) selW = st.messageName;   // mặc định: bản tin đang tải trên máy
    st.messages = list;
    st.selectedMessage = selW;
    printerModel_->SetState(st);
    SendLogMessage(L"📋 Có " + std::to_wstring(list.size()) + L" bản tin trên máy", 3);
}

void AppController::HandleSelectMessageRequest(const Request& req) {
    if (!rciClient_ || !rciClient_->IsConnected()) {
        SendLogMessage(L"❌ Chưa kết nối máy in", 2);
        return;
    }
    const std::string name = WideToUtf8(req.data);
    PrinterStatus s = rciClient_->RequestStatusEx();
    if (!s.valid) { SendLogMessage(L"❌ Không đọc được trạng thái máy in", 2); return; }
    if (s.printing) {
        SendLogMessage(L"⛔ Máy đang in - không đổi được bản tin", 2);
        PrinterState st = printerModel_->GetState();       // trả ô chọn về bản tin cũ
        std::string cur;
        { std::lock_guard<std::mutex> lock(nameMutex_); cur = printMessageName_; }
        st.selectedMessage = Utf8ToWide(cur);
        printerModel_->SetState(st);
        return;
    }
    if (!rciClient_->LoadMessage(name, 0)) {
        SendLogMessage(L"❌ Không tải được bản tin '" + req.data , 2);
        HandleRefreshMessagesRequest();
        return;
    }
    SetPrintMessageName(name);
    {
        PrinterState st = printerModel_->GetState();
        st.selectedMessage = req.data;
        st.messageName = req.data;   // [2026-12-12 R59] 30D đã ACK = bản tin hiện hành (máy thật không trả tên trong 141D)
        printerModel_->SetState(st);
    }
    HandleDownloadFromPrinterRequest();                    // đọc lại kích thước field (157D) + tên bản tin hiện hành (141D)
    PrinterState st = printerModel_->GetState();
    if (_wcsicmp(st.messageName.c_str(), req.data.c_str()) != 0 && !st.messageName.empty()) {
        SendLogMessage(L"⚠️ Máy báo bản tin hiện hành là '" + st.messageName + L"', khác bản tin đã chọn '" + req.data + L"'", 1);
    }
    else {
        SendLogMessage(L"✅ Đã chọn bản tin '" + req.data + L"'" +
            [&] {   // [R62] liệt kê mọi trường
                if (!st.remoteFieldsKnown) return std::wstring();
                if (st.remoteFields.empty()) return std::wstring(L" - không có trường nhập liệu");
                std::wstring t = L" - " + std::to_wstring(st.remoteFields.size()) + L" trường: ";
                for (size_t i = 0; i < st.remoteFields.size(); ++i)
                    t += (i ? L", " : L"") + st.remoteFields[i].name + L" (" + std::to_wstring(st.remoteFields[i].maxChars) + L")";
                return t;
            }(), 4);
    }
    lastCommandTime_ = std::chrono::steady_clock::now();
}

// [2026-11-18 R36] Tải thông tin từ máy in về phần mềm: field (tên + số ký tự), message, count.
// RCI KHÔNG có lệnh đọc giá trị hiện tại của field -> nội dung lấy từ bản lưu cục bộ (model), bỏ khoảng trắng đệm.
void AppController::HandleDownloadFromPrinterRequest() {
    if (!rciClient_ || !rciClient_->IsConnected()) {
        SendLogMessage(L"❌ Chưa kết nối máy in", 2);
        return;
    }
    std::vector<RemoteFieldInfo> fields;
    if (!rciClient_->RequestRemoteFields(fields)) {
        SendLogMessage(L"❌ Không đọc được remote field từ máy (157D)", 2);
        return;
    }
    StoreRemoteFields(fields);   // [2026-12-14 R62]
    PrinterState st = printerModel_->GetState();
    if ((int)fields.size() > kMaxRemoteFields)
        SendLogMessage(L"⛔ Bản tin có " + std::to_wstring(fields.size()) + L" trường nhập liệu - phần mềm chỉ hỗ trợ tối đa " +
            std::to_wstring(kMaxRemoteFields) + L" trường (không in được bản tin này)", 2);
    if (fields.empty()) {
        st.remoteFieldMax = 0;
        SendLogMessage(L"⚠️ Message hiện tại trên máy không có remote field", 1);
    }
    else {
        // [R62] trường thứ nhất (đã lưu trong StoreRemoteFields) - giữ để tương thích
       
    }
    uint32_t count = 0; std::string msgName;
    if (rciClient_->RequestMessagePrintCount(count, msgName, "", 3000)) {
        if (!msgName.empty()) {
            st.messageName = Utf8ToWide(msgName);
            //SendLogMessage(L"📥 Message: " + st.messageName + L" - print count trên máy: " + std::to_wstring(count), 3);
        }
        else {   // [2026-12-12 R59] máy không trả tên trong 141D: giữ tên bản tin đang biết, chỉ báo bộ đếm
            SendLogMessage(L"📥 Print count trên máy: " + std::to_wstring(count) +
                (st.messageName.empty() ? L"" : L" (bản tin: " + st.messageName + L")"), 3);
        }
    }
    else {
        SendLogMessage(L"⚠️ Không đọc được message/print count (141D)", 1);
    }
    printerModel_->SetState(st);

    const std::wstring content = NormalizeFieldValues(printerModel_->GetCurrentJobContent());   // [R62] bỏ khoảng trắng đệm từng trường
    printerModel_->SetCurrentJob(content, printerModel_->GetTargetCount());
    printerModel_->UpdateJobProgress(printerModel_->GetCurrentCount());
    lastCommandTime_ = std::chrono::steady_clock::now();
}

// [2026-11-18 R37] In bù/trừ khi máy vẫn đang chạy: chỉ đổi mục tiêu phía phần mềm (không động tới count trên máy,
// không làm gián đoạn lệnh in). Đủ sản lượng mới (R38) sẽ được so với mục tiêu mới.
void AppController::HandleAdjustCountRequest(const Request& req) {
    if (!rciClient_ || !rciClient_->IsConnected()) {
        SendLogMessage(L"❌ Chưa kết nối máy in", 2);
        return;
    }
    const int target = printerModel_->GetTargetCount();
    const int printed = printerModel_->GetCurrentCount();
    if (target <= 0) {
        SendLogMessage(L"❌ Chưa có số lượng mục tiêu - hãy SET số lượng trước", 2);
        return;
    }
    const long long nt = (long long)target + req.count;
    if (nt < 1 || nt > 999999999) {
        SendLogMessage(L"❌ Số lượng sau điều chỉnh (" + std::to_wstring(nt) + L") ngoài phạm vi 1..999.999.999", 2);
        return;
    }
    if (nt < printed) {
        SendLogMessage(L"❌ Số lượng sau điều chỉnh (" + std::to_wstring(nt) + L") nhỏ hơn số đã in (" +
            std::to_wstring(printed) + L")", 2);
        return;
    }
    printerModel_->SetTargetCount((int)nt);
    // [2026-12-14 R61] In bù = TIẾP TỤC lô đang in, không phải lô mới: mục tiêu mới đã được người dùng xác nhận
    // -> bấm IN là in tiếp từ số đã in (không bắt SET lại; SET sẽ đưa số đã in về 0).
    if (nt > printed) {
        stopAtTargetSent_ = false;   // nâng mục tiêu: cho phép cơ chế dừng khi đủ chạy lại
        isTargetConfirmed_ = true;
    }
    SavePrintDataOnExit();
    std::wstring msg = std::wstring(req.count >= 0 ? L"➕ In bù " : L"➖ In trừ ") + std::to_wstring(req.count >= 0 ? req.count : -req.count) +
        L": mục tiêu " + std::to_wstring(target) + L" → " + std::to_wstring(nt);
    if (nt > printed && !printerModel_->GetState().printing)
        msg += L" - bấm IN để in tiếp " + std::to_wstring(nt - printed) + L" bản (đã in " + std::to_wstring(printed) + L")";
    SendLogMessage(msg, 4);
    SendStateUpdate();
}

// Jet
bool AppController::HandleStartJetRequest() {
    if (!rciClient_ || !rciClient_->IsConnected()) return false;
    if (jetTransitioning_)
    {
        auto st0 = printerModel_->GetState();
        if (st0.jetOn) {
            return true;
        }
    }

    // [2026-12-13 R60] MP65969-7 (Start Jet): kiểm tra mức mực/dung môi TRƯỚC khi gửi lệnh. Máy không khởi động jet
    // khi mực/dung môi thấp hoặc đang lỗi -> báo rõ lý do, không gửi lệnh, không treo ở "Đang khởi động Jet...".
    {
        const PrinterStatus pre = rciClient_->RequestStatusEx();
        if (pre.valid) {
            const std::wstring why = CheckJetStartBlockers(pre.pStatus, pre.jetState, pre.errorMask);
            if (!why.empty()) {
                SendLogMessage(L"⛔ Không khởi động jet: " + why, 2);
                return false;
            }
            if (pre.jetOn) {   // jet đã chạy / đang khởi động: không gửi lệnh (máy sẽ NAK 19 Jet not idle)
                SendLogMessage(L"ℹ️ Jet đang chạy - không cần khởi động", 3);
                HandleStatusRequest();
                return true;
            }
        }
        // [2026-12-13 R60] Đọc cảnh báo hộp mực/dung môi (174D) NGAY trước khi khởi động: máy KHÔNG khởi động jet khi
        // thiếu / không hợp lệ / hết hạn hộp (mask 1 bit 24-29) hoặc sai loại mực / dung môi (mask 2 bit 0-1).
        if (enhancedSupport_ != 0) {
            if (PollEnhancedErrors(true)) {
                const std::wstring whyEnh = CheckJetStartEnhancedBlockers(enhancedM1_, enhancedM2_);
                if (!whyEnh.empty()) {
                    SendLogMessage(L"⛔ Không khởi động jet: " + whyEnh, 2);
                    HandleStatusRequest();   // cập nhật danh sách cảnh báo trên UI
                    return false;
                }
            }
            else if (enhancedSupport_ != 0) {
                SendLogMessage(L"⚠️ Không đọc được cảnh báo hộp mực/dung môi (174D) trước khi khởi động jet - vẫn gửi lệnh, máy sẽ tự từ chối nếu thiếu hộp", 1 | kLogTech);
            }
        }
    }

    jetTransitioning_ = true; jetTransitionStart_ = std::chrono::steady_clock::now();
    hasInitialStatus_ = false; // QUAN TRỌNG: reset để theo dõi

    PrinterState st = printerModel_->GetState();
    st.status = PrinterStateType::StartingJet;
    st.statusText = L"Đang khởi động Jet...";
    st.jetTransitioning = true;

    printerModel_->SetState(st);
    SendStateUpdate();

    uint8_t nak = 0;
    bool result = rciClient_->StartJet(&nak);

    if (!result) {
        jetTransitioning_ = false;
        // [2026-12-13 R60] báo lý do máy từ chối (vd 47 Ink low / 48 Solvent low) + trả trạng thái về đúng thực tế
        SendLogMessage(L"⛔ Máy không khởi động jet: " + (nak ? DescribeJetStartNak(nak) : std::wstring(L"không có xác nhận từ máy")), 2);
        HandleStatusRequest();
        return false;
    }
    lastCommandTime_ = std::chrono::steady_clock::now();
    return true;
}

void AppController::HandleStopJetRequest() {
    if (!rciClient_ || !rciClient_->IsConnected()) return;
    if (jetTransitioning_) return;

    jetTransitioning_ = true; jetTransitionStart_ = std::chrono::steady_clock::now(); // 🔒 LOCK
    hasInitialStatus_ = false; // QUAN TRỌNG: reset;

    PrinterState st = printerModel_->GetState();
    st.status = PrinterStateType::StopingJet;
    st.statusText = L"Đang dừng Jet...";
    st.jetTransitioning = true;

    printerModel_->SetState(st);
    SendStateUpdate();

    if (!rciClient_->StopJet()) {
        jetTransitioning_ = false;
        return;
    }
    lastCommandTime_ = std::chrono::steady_clock::now();
    SendStateUpdate();
}
// Connection
void AppController::HandleConnectRequest(const Request& req) {
    // [2026-11-16 R20] Bỏ qua yêu cầu trùng (vd bấm 2 lần, hoặc reconnect tự động trùng với bấm tay).
    if (rciClient_->IsConnected()) {
        Logger::GetInstance().Write(L"Connect request ignored: already connected");
        return;
    }
    SendLogMessage(L"Đang kết nối...", 3);
    printerModel_->SetConnectionInfo(req.data, kRciDefaultPort);
    {   // [2026-11-16 R20] Trạng thái "Connecting" do worker đặt (trước đây UI thread ghi).
        PrinterState c = printerModel_->GetState();
        if (c.status != PrinterStateType::Reconnecting) {
            c.status = PrinterStateType::Connecting;
            c.statusText = L"Đang kết nối...";
            printerModel_->SetState(c);
            printerModel_->SetStatusText(c.statusText);
            SendStateUpdate();
        }
    }
    bool ok = rciClient_->Connect(req.data, kRciDefaultPort, 3000);
    // [2026-12-12 R59] TCP nối được CHƯA chắc là máy in Linx (trace 12/12: 192.168.0.1 nhận TCP nhưng không trả lời RCI
    // -> trước đây vẫn chạy 152D/97D/157D, treo ~8,5 s mỗi vòng và tự kết nối lại vô hạn vì bộ đếm lượt thử bị đặt lại).
    // Chỉ coi là đã kết nối khi máy trả lời Status (14H) hợp lệ (thử 2 lần).
    if (ok) {
        PrinterStatus probe = rciClient_->RequestStatusEx();
        if (!probe.valid && rciClient_->IsConnected()) probe = rciClient_->RequestStatusEx();
        if (!probe.valid) {
            SendLogMessage(L"❌ Thiết bị " + req.data + L" nhận kết nối TCP nhưng KHÔNG trả lời lệnh RCI (14H) - kiểm tra lại IP / máy in", 2);
            rciClient_->Disconnect();
            ok = false;
        }
    }
    PrinterState st = printerModel_->GetState();

    // ❌ CONNECT FAIL
    if (!ok)
    {
        EnableAutoReconnect();//BẬT LẠI AUTORECONNECT
        nextReconnectTime_ = std::chrono::steady_clock::now() + kReconnectInterval;   // [2026-11-16 R23]
        // 🔁 Nếu vẫn còn lượt thử lại → giữ nguyên trạng thái hiện tại (Connecting = vàng)
        if (autoReconnect_ && reconnectAttempts_ < MAX_RECONNECT_ATTEMPTS)
        {
            PrinterState st2 = st;
            st2.status = PrinterStateType::Reconnecting;
            st2.statusText = L"Đang kết nối lại...";
            printerModel_->SetState(st2);

            SendStateUpdate();
            return;
        }
        st.status = PrinterStateType::Error;
        st.statusText = L"Lỗi kết nối";
        printerModel_->SetState(st);
        printerModel_->SetStatusText(st.statusText);
        SendLogMessage(L"❌ Không thể kết nối", 2);
        SendStateUpdate();
        SendConnectionUpdate(false);
        return;
    }
    // ✅ CONNECT SUCCESS
    reconnectAttempts_ = 0; // reset lại bộ đếm nếu kết nối thành công
    enhancedSupport_ = -1; enhancedFail_ = 0; hasEnhanced_ = false; enhancedM1_ = enhancedM2_ = 0;   // [R60] máy có thể khác
    lastEnhancedPoll_ = std::chrono::steady_clock::time_point{};
    // [2026-11-16 R21/R22] Kết nối mới: bỏ mọi trạng thái chờ cũ, sẽ đọc lại từ máy.
    jetTransitioning_ = false;
    hasInitialStatus_ = false;
    statusFailCount_ = 0;
    wasConnected_ = true;
    st.status = PrinterStateType::Connected;
    st.statusText = StateToText(st);
    st.jetOn = false;
    st.printing = false;
    st.errorMessage.clear();

    printerModel_->SetState(st);

    SendConnectionUpdate(true);
    SendStateUpdate();

    if (rciClient_ && rciClient_->IsConnected()) {
        HandleStatusRequest();   // sẽ cập nhật PrinterModel + SendStateUpdate()
    }
    else {
        SendStateUpdate();
    }
    // [2026-11-22 R42] Serial máy in (152D) - dùng để gắn mã gia hạn với máy in
    if (rciClient_ && rciClient_->IsConnected()) {
        std::string sn;
        PrinterState ps = printerModel_->GetState();
        if (rciClient_->RequestPrinterSerial(sn)) {
            ps.printerSerial = Utf8ToWide(sn);
            SendLogMessage(L"🏷️ Serial máy in: " + ps.printerSerial, 3 | kLogTech);
        }
        else {
            ps.printerSerial.clear();
            SendLogMessage(L"⚠️ Không đọc được serial máy in (152D) ", 1);
        }
        printerModel_->SetState(ps);
        SendStateUpdate();
        HandleRefreshMessagesRequest();   // [2026-11-22 R44] danh sách bản tin để người dùng chọn
        HandleDownloadFromPrinterRequest();   // [R47] đọc luôn kích thước field + bản tin hiện hành, không cần bấm Tải Về
    }
    EnableAutoReconnect();
    lastCommandTime_ = std::chrono::steady_clock::now();
}

void AppController::HandleDisconnectRequest() {
    DisableAutoReconnect();
    if (jobActive_) {   // [2026-12-06 R57] GIỮ lượt in: kết nối lại thì đếm tiếp (kể cả bản in trong lúc ngắt) và tự dừng khi đủ
        SavePrintDataOnExit();
    }

    jetTransitioning_ = false;   // ⬅️ RESET
    hasInitialStatus_ = false;   // ⬅️ RESET
    lastJetOn_ = false;          // ⬅️ RESET
    wasConnected_ = false;       // [2026-11-16 R22] ngắt chủ động, không phải mất kết nối
    statusFailCount_ = 0;

    if (rciClient_) {
        rciClient_->Disconnect();
    }
    PrinterState st = printerModel_->GetState();

    st.status = PrinterStateType::Disconnected;
    st.statusText = L"Ngắt kết nối";
    st.warnings.clear();
    st.printerSerial.clear();   // [2026-11-22 R42]
    st.jetOn = false;
    st.printing = false;

    printerModel_->SetState(st);

    SendStateUpdate();            // bắt buộc
    SendConnectionUpdate(false);  // UI chỉ là phụ
    lastCommandTime_ = std::chrono::steady_clock::now();
}
// ================== State machine / policy ==================
void AppController::UpdatePrinterState() {
    auto currentState = printerModel_->GetState();
    if (!rciClient_ || !rciClient_->IsConnected())// Nếu socket KHÔNG KẾT NỐI
    {
        // 1. Nếu đang autoReconnect và chưa quá số lần → báo Reconnecting
        if (autoReconnect_ && reconnectAttempts_ < MAX_RECONNECT_ATTEMPTS)
        {
            SendLogMessage(L"🔄 Đang kết nối lại...", 1);
            // KHÔNG đổi PrinterState (để không phá state Idle/Printing/Ready)
            SendConnectionUpdate(false);
            return;
        }
        // 2. Hết lượt hoặc autoReconnect tắt → báo Disconnected
        SendLogMessage(L"🔌 Mất kết nối với máy in", 2);
        return;
    }
}

bool AppController::ShouldPollStatus() const {
    return rciClient_ && rciClient_->IsConnected();
}

bool AppController::ShouldGetPrintCount() const {
    auto state = printerModel_->GetState();
    return state.status == PrinterStateType::Printing;
}

bool AppController::ShouldAutoStartJet() const {
    auto state = printerModel_->GetState();
    return (!state.jetOn)
        && printerModel_->HasPendingPrintJob()
        && !jetTransitioning_;
}
// ================== Messaging to UI ==================
void AppController::SendLogMessage(const std::wstring& text, int level) {
    if (!mainWindow_) return;
    auto* msg = new LogMessage{ text, level };
    if (!PostMessage(mainWindow_, WM_APP_LOG, (WPARAM)msg, 0)) delete msg;
}

void AppController::SendConnectionUpdate(bool connected) {
    if (!mainWindow_) return;
    auto ip = printerModel_->GetIpAddress();
    auto* msg = new ConnectionMessage{ connected, ip, kRciDefaultPort };
    if (!PostMessage(mainWindow_, WM_APP_CONNECTION_UPDATE, (WPARAM)msg, 0)) delete msg;
}