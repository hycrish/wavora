#pragma once
#include <windows.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <vector>
namespace desk {
inline std::vector<RECT> monitors() {
    std::vector<RECT> out;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR, HDC, LPRECT r, LPARAM p) -> BOOL {
        reinterpret_cast<std::vector<RECT>*>(p)->push_back(*r);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&out));
    return out;
}
// Puts w behind the desktop icons. Relies on an undocumented Explorer message.
inline bool attach(HWND w, const RECT& r) {
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (!progman) return false;
    SendMessageTimeoutW(progman, 0x052C, 0xD, 0x1, SMTO_NORMAL, 1000, nullptr);
    HWND parent = nullptr, after = nullptr;
    HWND view = FindWindowExW(progman, nullptr, L"SHELLDLL_DefView", nullptr);
    if (view) {  // Windows 11 24H2+: icons stay inside Progman
        parent = progman;
        after = view;
    } else {     // older layout: a separate WorkerW behind the icons
        EnumWindows([](HWND top, LPARAM p) -> BOOL {
            if (FindWindowExW(top, nullptr, L"SHELLDLL_DefView", nullptr))
                *reinterpret_cast<HWND*>(p) = FindWindowExW(nullptr, top, L"WorkerW", nullptr);
            return TRUE;
        }, reinterpret_cast<LPARAM>(&parent));
    }
    if (!parent) return false;
    SetWindowLongPtrW(w, GWL_STYLE, WS_CHILD | WS_VISIBLE);
    if (view) {
        SetWindowLongPtrW(w, GWL_EXSTYLE, GetWindowLongPtrW(w, GWL_EXSTYLE) | WS_EX_LAYERED);
        SetLayeredWindowAttributes(w, 0, 255, LWA_ALPHA);
    }
    if (!SetParent(w, parent)) return false;
    POINT pt{r.left, r.top};
    ScreenToClient(parent, &pt);
    return SetWindowPos(w, after, pt.x, pt.y, r.right - r.left, r.bottom - r.top,
                        SWP_NOACTIVATE | SWP_SHOWWINDOW | (after ? 0 : SWP_NOZORDER));
}
inline bool setStatic(const wchar_t* path) {
    IDesktopWallpaper* dw = nullptr;
    if (FAILED(CoCreateInstance(CLSID_DesktopWallpaper, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dw))))
        return false;
    dw->SetPosition(DWPOS_FILL);
    HRESULT hr = dw->SetWallpaper(nullptr, path);  // every monitor
    dw->Release();
    return SUCCEEDED(hr);
}
inline bool fullscreenBusy() {
    QUERY_USER_NOTIFICATION_STATE s;
    return SUCCEEDED(SHQueryUserNotificationState(&s)) &&
           (s == QUNS_BUSY || s == QUNS_RUNNING_D3D_FULL_SCREEN || s == QUNS_PRESENTATION_MODE);
}
}
