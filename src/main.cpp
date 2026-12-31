#define UNICODE
#define _UNICODE
#include "Desktop.h"
#include <shlobj.h>
#include <wtsapi32.h>
#include <dwmapi.h>
#include <wrl.h>
#include <WebView2.h>
#include <filesystem>
#include <algorithm>
#include <string>
#include <thread>
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Callback;
namespace fs = std::filesystem;
using std::wstring;

struct Wall { HWND hwnd; ComPtr<ICoreWebView2Controller> c; ComPtr<ICoreWebView2> v; };
static HWND mainWnd;
static ComPtr<ICoreWebView2Environment> env;
static ComPtr<ICoreWebView2Controller> uiC;
static ComPtr<ICoreWebView2> ui;
static std::vector<Wall*> walls;
static std::vector<wstring> items;
static wstring appDir, userDir, oneDir, libDir;
static bool manual = false;
static int reapplyIn = 0;
static UINT taskbarMsg;

static wstring reg(const wchar_t* key) {
    wchar_t b[2048]; DWORD n = sizeof(b);
    return RegGetValueW(HKEY_CURRENT_USER, L"Software\\Wavora", key, RRF_RT_REG_SZ, nullptr, b, &n) ? L"" : b;
}
static void save(const wchar_t* key, const wstring& v) {
    RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Wavora", key, REG_SZ, v.c_str(), DWORD((v.size() + 1) * 2));
}
static wstring enc(const wstring& s, bool slash) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string u(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), u.data(), n, nullptr, nullptr);
    wstring o;
    for (unsigned char c : u) {
        if (isalnum(c) || c == '-' || c == '.' || c == '_' || (slash && c == '/')) o += (wchar_t)c;
        else { o += L'%'; o += L"0123456789ABCDEF"[c >> 4]; o += L"0123456789ABCDEF"[c & 15]; }
    }
    return o;
}
static wstring esc(const wstring& s) {
    wstring o;
    for (wchar_t c : s) { if (c == L'"' || c == L'\\') o += L'\\'; if (c >= 32) o += c; }
    return o;
}
static wstring urlFor(const wstring& p) {
    const wstring roots[] = { appDir + L"\\wallpapers", userDir, libDir };
    for (int i = 0; i < 3; i++)
        if (!roots[i].empty() && p.rfind(roots[i] + L"\\", 0) == 0)
            return L"https://lib" + std::to_wstring(i) + L".wavora/" +
                   enc(fs::path(p.substr(roots[i].size() + 1)).generic_wstring(), true);
    oneDir = fs::path(p).parent_path().wstring();
    return L"https://one.wavora/" + enc(fs::path(p).filename().wstring(), true);
}
static void mapHosts(ICoreWebView2* v) {
    ComPtr<ICoreWebView2_3> v3;
    if (FAILED(v->QueryInterface(IID_PPV_ARGS(&v3)))) return;
    const std::pair<const wchar_t*, wstring> m[] = { {L"app.wavora", appDir + L"\\ui"},
        {L"lib0.wavora", appDir + L"\\wallpapers"}, {L"lib1.wavora", userDir}, {L"one.wavora", oneDir}, {L"lib2.wavora", libDir} };
    for (auto& [host, dir] : m)
        if (!dir.empty()) v3->SetVirtualHostNameToFolderMapping(host, dir.c_str(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
}
static wstring extOf(const wstring& p) {
    wstring e = fs::path(p).extension().wstring();
    for (auto& c : e) c = towlower(c);
    return e;
}
static bool isStill(const wstring& e) { return e == L".jpg" || e == L".jpeg" || e == L".png" || e == L".bmp"; }
static bool supported(const wstring& e) { return isStill(e) || e == L".webp" || e == L".gif" || e == L".mp4" || e == L".webm"; }

static bool isMine(const wstring& p) { return p.rfind(libDir + L"\\", 0) == 0; }
static void post(const wstring& json) { if (ui) ui->PostWebMessageAsJson(json.c_str()); }
static void state(const wstring& msg = L"") {
    post(L"{\"type\":\"state\",\"paused\":" + wstring(manual ? L"true" : L"false") + L",\"status\":\"" + esc(msg) + L"\"}");
}
static void sendList(const wstring& sel = L"") {
    items.clear();
    wstring j = L"{\"type\":\"list\",\"items\":[";
    for (const wstring& root : { libDir, appDir + L"\\wallpapers" }) {
        if (root.empty()) continue;
        std::error_code ec;
        fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
        for (; !ec && it != end && items.size() < 2000; it.increment(ec)) {
            wstring p = it->path().wstring(), e = extOf(p);
            if (!supported(e)) continue;
            const wchar_t* type = (e == L".mp4" || e == L".webm") ? L"video" : e == L".gif" ? L"gif" : L"image";
            if (!items.empty()) j += L",";
            j += L"{\"i\":" + std::to_wstring(items.size()) + L",\"n\":\"" + esc(it->path().stem().wstring()) +
                 L"\",\"c\":\"" + esc(it->path().parent_path().filename().wstring()) + L"\",\"u\":\"" +
                 urlFor(p) + (isMine(p) ? L"\",\"m\":true,\"t\":\"" : L"\",\"m\":false,\"t\":\"") + type + L"\"}";
            items.push_back(p);
        }
    }
    post(j + L"],\"sel\":\"" + (sel.empty() ? L"" : urlFor(sel)) + L"\"}");
}
static void clearWalls() {
    for (Wall* w : walls) { if (w->c) w->c->Close(); DestroyWindow(w->hwnd); delete w; }
    walls.clear();
}
static void apply(const wstring& path) {
    std::error_code ec;
    const wstring e = extOf(path);
    if (!fs::exists(path, ec) || !supported(e)) return state(L"File not found or not supported");
    if (isStill(e)) {
        if (!desk::setStatic(path.c_str())) return state(L"Windows rejected this image");
        clearWalls();
    } else {
        clearWalls();
        manual = false;
        const wstring page = L"https://app.wavora/wall.html?u=" + enc(urlFor(path), false);
        for (const RECT& r : desk::monitors()) {
            HWND h = CreateWindowExW(WS_EX_TOOLWINDOW, L"WVWall", L"", WS_POPUP, r.left, r.top,
                                     r.right - r.left, r.bottom - r.top, nullptr, nullptr, nullptr, nullptr);
            if (!h || !desk::attach(h, r)) { if (h) DestroyWindow(h); clearWalls(); return state(L"Could not attach to the desktop"); }
            Wall* w = new Wall{ h };
            walls.push_back(w);
            env->CreateCoreWebView2Controller(h, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                [w, h, page](HRESULT, ICoreWebView2Controller* c) -> HRESULT {
                    // The wallpaper may have been replaced while this was loading.
                    auto live = std::find_if(walls.begin(), walls.end(), [&](Wall* x) { return x == w && x->hwnd == h; });
                    if (!c || live == walls.end()) { if (c) c->Close(); return S_OK; }
                    w->c = c;
                    c->get_CoreWebView2(&w->v);
                    RECT b; GetClientRect(h, &b);
                    c->put_Bounds(b);
                    mapHosts(w->v.Get());
                    EventRegistrationToken failed;
                    w->v->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
                        [](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs*) -> HRESULT { reapplyIn = 2; return S_OK; }).Get(), &failed);
                    w->v->Navigate(page.c_str());
                    return S_OK;
                }).Get());
        }
    }
    save(L"last", path);
    state(L"Applied " + fs::path(path).stem().wstring());
}
static wstring pick(bool folder) {
    ComPtr<IFileOpenDialog> d;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) return L"";
    DWORD o; d->GetOptions(&o);
    d->SetOptions(o | (folder ? FOS_PICKFOLDERS : 0));
    ComPtr<IShellItem> item; PWSTR p = nullptr; wstring out;
    if (SUCCEEDED(d->Show(mainWnd)) && SUCCEEDED(d->GetResult(&item)) &&
        SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p))) { out = p; CoTaskMemFree(p); }
    return out;
}
// Copies into the library, so renaming or removing never touches the originals.
static void importFolder(const fs::path src) {
    std::thread([src] {
        std::error_code ec;
        const fs::path dest = fs::path(libDir) / src.filename();
        fs::recursive_directory_iterator it(src, fs::directory_options::skip_permission_denied, ec), end;
        for (; !ec && it != end; it.increment(ec)) {
            if (!supported(extOf(it->path().wstring()))) continue;
            const fs::path to = dest / it->path().lexically_relative(src);
            std::error_code e;
            fs::create_directories(to.parent_path(), e);
            fs::copy_file(it->path(), to, fs::copy_options::skip_existing, e);
        }
        PostMessageW(mainWnd, WM_APP + 1, 0, (LPARAM)new wstring(L"ready"));
    }).detach();
}
static void edit(const wstring& m) {
    const bool del = m[2] == L'm';  // "remove|i" or "rename|i|name"
    wchar_t* rest = nullptr;
    const size_t i = wcstoul(m.c_str() + 7, &rest, 10);
    if (i >= items.size() || !isMine(items[i])) return;
    const fs::path old = items[i];
    fs::path next;
    if (!del) {
        wstring name = *rest ? rest + 1 : L"";
        std::erase_if(name, [](wchar_t c) { return c < 32 || wcschr(L"\\/:*?\"<>|", c); });
        if (name.find_first_not_of(L" .") == wstring::npos) return state(L"Enter a valid name");
        next = old.parent_path() / (name + old.extension().wstring());
        std::error_code e;
        if (fs::exists(next, e)) return state(L"That name is already used");
    }
    const bool current = reg(L"last") == old.wstring();
    const bool playing = current && !walls.empty();
    if (playing) clearWalls();
    if (del) {
        wstring from = old.wstring() + L'\0';  // the API needs a double null
        SHFILEOPSTRUCTW op{};
        op.hwnd = mainWnd; op.wFunc = FO_DELETE; op.pFrom = from.c_str();
        op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT;
        const bool ok = !SHFileOperationW(&op);
        if (ok && current) save(L"last", L"");
        sendList();
        state(ok ? L"Moved to Recycle Bin" : L"Could not remove this file");
    } else {
        std::error_code e;
        fs::rename(old, next, e);
        const fs::path now = e ? old : next;
        if (current) save(L"last", now.wstring());
        sendList(now.wstring());
        if (playing) apply(now.wstring());
        state(e ? L"Could not rename this file" : L"Renamed");
    }
}
static void onMessage(const wstring& m) {
    if (m.rfind(L"remove|", 0) == 0 || m.rfind(L"rename|", 0) == 0) return edit(m);
    if (m == L"ready") { sendList(); state(); }
    else if (m.rfind(L"apply|", 0) == 0) {
        size_t i = wcstoul(m.c_str() + 6, nullptr, 10);
        if (i < items.size()) apply(items[i]);
    } else if (m == L"pause") { manual = !manual; state(); }
    else if (m == L"stop") { clearWalls(); save(L"last", L""); state(L"Live wallpaper stopped"); }
    else if (m == L"file") { wstring p = pick(false);
        if (p.empty()) return;
        if (!supported(extOf(p))) return state(L"This file type is not supported");
        std::error_code ec;
        const fs::path copy = fs::path(libDir) / fs::path(p).filename();
        fs::copy_file(p, copy, fs::copy_options::update_existing, ec);
        const bool ok = fs::exists(copy);
        if (ok) sendList(copy.wstring());
        apply(ok ? copy.wstring() : p);
    }
    else if (m == L"folder") {
        wstring p = pick(true);
        if (!p.empty()) { state(L"Adding folder..."); importFolder(p); }
    }
}
static void show(bool on) {
    ShowWindow(mainWnd, on ? SW_RESTORE : SW_HIDE);
    if (on) SetForegroundWindow(mainWnd);
    if (uiC) uiC->put_IsVisible(on);
    if (on && uiC) {  // repaint properly after being hidden or after sleep
        RECT r; GetClientRect(mainWnd, &r); uiC->put_Bounds(r);
        uiC->NotifyParentWindowPositionChanged();
    }
}
// "Start with Windows" is a per-user Run entry that launches into the tray.
static const wchar_t* runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static bool autoStart() { return !RegGetValueW(HKEY_CURRENT_USER, runKey, L"Wavora", RRF_RT_REG_SZ, nullptr, nullptr, nullptr); }
static void toggleAutoStart() {
    if (autoStart()) { RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, L"Wavora"); return; }
    wchar_t exe[2048]; GetModuleFileNameW(nullptr, exe, 2048);
    const wstring v = L"\"" + wstring(exe) + L"\" --tray";
    RegSetKeyValueW(HKEY_CURRENT_USER, runKey, L"Wavora", REG_SZ, v.c_str(), DWORD((v.size() + 1) * 2));
}
// Once a second: put the live wallpaper back if sleep or Explorer removed it.
static void keepAlive() {
    static int tick = 0;
    ++tick;
    const wstring last = reg(L"last");
    if (last.empty() || isStill(extOf(last)) || !env) { reapplyIn = 0; return; }
    bool broken = false;
    for (Wall* w : walls) broken |= !IsWindow(w->hwnd) || !IsWindow(GetParent(w->hwnd));
    const bool due = reapplyIn > 0 && --reapplyIn == 0;
    if (due || broken || (walls.empty() && tick % 5 == 0)) {
        const bool paused = manual;
        apply(last);
        manual = paused;
    }
}
static void tray(DWORD action) {
    NOTIFYICONDATAW n{ sizeof(n) };
    n.hWnd = mainWnd; n.uID = 1; n.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    n.uCallbackMessage = WM_APP; n.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
    wcscpy_s(n.szTip, L"Wavora");
    Shell_NotifyIconW(action, &n);
}
static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == taskbarMsg || msg == WM_DISPLAYCHANGE) {  // Explorer restarted or monitors changed
        if (msg == taskbarMsg) tray(NIM_ADD);
        reapplyIn = 2;
    }
    switch (msg) {
    case WM_POWERBROADCAST:  // woke from sleep or lid close
        if (wp == PBT_APMRESUMEAUTOMATIC) reapplyIn = 4;
        return TRUE;
    case WM_WTSSESSION_CHANGE:
        if (wp == WTS_SESSION_UNLOCK) reapplyIn = 2;
        return 0;
    case WM_SIZE:
        if (uiC) { RECT r; GetClientRect(h, &r); uiC->put_Bounds(r); uiC->put_IsVisible(wp != SIZE_MINIMIZED); }
        return 0;
    case WM_GETMINMAXINFO: reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = { 560, 480 }; return 0;
    case WM_CLOSE: show(false); return 0;
    case WM_TIMER: {
        keepAlive();
        const wchar_t* c = manual || desk::fullscreenBusy() ? L"pause" : L"play";
        for (Wall* w : walls) if (w->v) w->v->PostWebMessageAsString(c);
        return 0;
    }
    case WM_APP:
        if (lp == WM_LBUTTONUP) show(true);
        else if (lp == WM_RBUTTONUP) {
            HMENU m = CreatePopupMenu();
            AppendMenuW(m, 0, 1, L"Open Wavora");
            AppendMenuW(m, 0, 2, L"Pause or resume");
            AppendMenuW(m, autoStart() ? MF_CHECKED : 0, 4, L"Start with Windows");
            AppendMenuW(m, 0, 3, L"Quit");
            POINT p; GetCursorPos(&p); SetForegroundWindow(h);
            int id = TrackPopupMenu(m, TPM_RETURNCMD, p.x, p.y, 0, h, nullptr);
            DestroyMenu(m);
            if (id == 1) show(true);
            if (id == 2) onMessage(L"pause");
            if (id == 3) DestroyWindow(h);
            if (id == 4) toggleAutoStart();
        }
        return 0;
    case WM_DESTROY: tray(NIM_DELETE); clearWalls(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmd, int) {
    const bool quiet = wcsstr(cmd, L"--tray") != nullptr;
    CreateMutexW(nullptr, TRUE, L"WavoraSingle");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {  // show the running copy instead
        if (!quiet) PostMessageW(FindWindowW(L"WVMain", nullptr), WM_APP, 0, WM_LBUTTONUP);
        return 0;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    wchar_t exe[2048]; GetModuleFileNameW(nullptr, exe, 2048);
    appDir = fs::path(exe).parent_path().wstring();
    userDir = reg(L"folder");
    std::error_code uiError;
    if (!fs::exists(appDir + L"\\ui\\index.html", uiError)) {
        MessageBoxW(nullptr, L"The ui folder is missing. Keep Wavora.exe together with its ui and wallpapers folders, "
                             L"and use a shortcut to open it from elsewhere.", L"Wavora", MB_ICONWARNING);
        return 1;
    }
    wchar_t local[MAX_PATH]; SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, local);
    const wstring data = wstring(local) + L"\\Wavora";
    libDir = data + L"\\library";
    std::error_code dirError;
    const fs::path oldLibrary = wstring(local) + L"\\CrishDesk\\library";  // keep earlier uploads
    if (!fs::exists(libDir, dirError) && fs::exists(oldLibrary, dirError)) {
        fs::create_directories(data, dirError);
        fs::rename(oldLibrary, libDir, dirError);
    }
    fs::create_directories(libDir, dirError);
    taskbarMsg = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSW wc{};
    wc.lpfnWndProc = proc; wc.hInstance = inst; wc.lpszClassName = L"WVMain";
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassW(&wc);
    wc.lpfnWndProc = DefWindowProcW; wc.lpszClassName = L"WVWall"; wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassW(&wc);
    const int dpi = GetDpiForSystem();
    mainWnd = CreateWindowExW(0, L"WVMain", L"Wavora", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                              MulDiv(1200, dpi, 96), MulDiv(760, dpi, 96), nullptr, nullptr, inst, nullptr);
    BOOL dark = TRUE;
    DwmSetWindowAttribute(mainWnd, 20, &dark, sizeof(dark));
    // Acrylic glass (Windows 11 22H2+); older versions just ignore it.
    const MARGINS all{ -1, -1, -1, -1 };
    DwmExtendFrameIntoClientArea(mainWnd, &all);
    const int acrylic = 3;
    DwmSetWindowAttribute(mainWnd, 38, &acrylic, sizeof(acrylic));
    if (!quiet) ShowWindow(mainWnd, SW_SHOW);
    WTSRegisterSessionNotification(mainWnd, NOTIFY_FOR_THIS_SESSION);
    tray(NIM_ADD);
    SetTimer(mainWnd, 1, 1000, nullptr);

    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, data.c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
        [](HRESULT, ICoreWebView2Environment* e) -> HRESULT {
            if (!e) return E_FAIL;
            env = e;
            env->CreateCoreWebView2Controller(mainWnd, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                [](HRESULT, ICoreWebView2Controller* c) -> HRESULT {
                    if (!c) return E_FAIL;
                    uiC = c;
                    c->get_CoreWebView2(&ui);
                    ComPtr<ICoreWebView2Controller2> c2;
                    if (SUCCEEDED(c->QueryInterface(IID_PPV_ARGS(&c2)))) c2->put_DefaultBackgroundColor({ 0, 0, 0, 0 });
                    RECT r; GetClientRect(mainWnd, &r); c->put_Bounds(r);
                    c->put_IsVisible(IsWindowVisible(mainWnd));
                    EventRegistrationToken failed;
                    ui->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
                        [](ICoreWebView2* v, ICoreWebView2ProcessFailedEventArgs*) -> HRESULT { v->Reload(); return S_OK; }).Get(), &failed);
                    mapHosts(ui.Get());
                    EventRegistrationToken t;
                    ui->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                        [](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* a) -> HRESULT {
                            PWSTR s = nullptr;
                            if (SUCCEEDED(a->TryGetWebMessageAsString(&s))) {
                                // Post, so file dialogs do not run inside the WebView2 callback.
                                PostMessageW(mainWnd, WM_APP + 1, 0, (LPARAM)new wstring(s));
                                CoTaskMemFree(s);
                            }
                            return S_OK;
                        }).Get(), &t);
                    ui->Navigate(L"https://app.wavora/index.html");
                    const wstring last = reg(L"last");
                    if (!last.empty()) apply(last);
                    return S_OK;
                }).Get());
            return S_OK;
        }).Get());
    if (FAILED(hr)) { MessageBoxW(mainWnd, L"Microsoft Edge WebView2 Runtime is missing.", L"Wavora", 0); return 1; }

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (m.message == WM_APP + 1) { auto* s = (wstring*)m.lParam; onMessage(*s); delete s; continue; }
        TranslateMessage(&m); DispatchMessageW(&m);
    }
    CoUninitialize();
    return 0;
}