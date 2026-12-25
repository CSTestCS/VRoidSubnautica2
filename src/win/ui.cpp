// The settings window (F8). Plain Win32 on its own thread, so it never blocks the game.
#include "app.h"
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <thread>
extern HMODULE gModule;
static HWND win, list, pane, status, info; static HFONT font, bold; static std::shared_ptr<const LoadedAvatar> shown; static std::vector<std::string> files; static std::vector<HWND> combos; static std::vector<HBITMAP> thumbs; static std::atomic<HWND> ready{nullptr}; static std::string shownKey; static int dpi = 96;
enum { ID_LIST = 100, ID_ADD, ID_REMOVE, ID_FOLDER, ID_ON, ID_HANDS, ID_SHEER, ID_BLINK, ID_HEIGHT, ID_PHYS, ID_DRY, ID_TEX, ID_RATE, ID_RESET, ID_COMBO = 1000 };
static int px(int v) { return MulDiv(v, dpi, 96); }
static HWND make(HWND p, const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h, int id) { HWND c = CreateWindowExW(wcscmp(cls, L"LISTBOX") ? 0 : WS_EX_CLIENTEDGE, cls, text, WS_CHILD | WS_VISIBLE | style, px(x), px(y), px(w), px(h), p, (HMENU)(INT_PTR)id, gModule, nullptr); SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE); return c; }
template <class F> static void change(F f) { { std::lock_guard l(app.mu); f(app.cfg); app.cfgVersion++; saveConfig(); } app.cv.notify_all(); }

static void refreshFiles() {
    std::string cur; { std::lock_guard l(app.mu); cur = app.cfg.avatar; } files.clear(); WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((app.dir + L"\\Avatars\\*.vrm").c_str(), &d);
    if (h != INVALID_HANDLE_VALUE) { do if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) files.push_back(utf8(d.cFileName)); while (FindNextFileW(h, &d)); FindClose(h); }
    SendMessageW(list, LB_RESETCONTENT, 0, 0); SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)L"(Normal character)"); int sel = 0;
    for (size_t i = 0; i < files.size(); i++) { std::wstring n = wide(files[i]); SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)n.substr(0, n.size() - 4).c_str()); if (files[i] == cur) sel = (int)i + 1; } SendMessageW(list, LB_SETCURSEL, sel, 0);
}
static void addAvatar(const std::wstring& path) {
    std::wstring name = path.substr(path.find_last_of(L"\\/") + 1), dst = app.dir + L"\\Avatars\\" + name; if (name.size() < 5 || _wcsicmp(name.c_str() + name.size() - 4, L".vrm")) { MessageBoxW(win, L"That is not a .vrm file.\n\nIn VRoid Studio, open your character and choose Export > Export as VRM.", L"VRoid Avatar", MB_ICONINFORMATION); return; }
    CreateDirectoryW((app.dir + L"\\Avatars").c_str(), nullptr);
    if (_wcsicmp(path.c_str(), dst.c_str())) { if (GetFileAttributesW(dst.c_str()) != INVALID_FILE_ATTRIBUTES && MessageBoxW(win, (L"\"" + name + L"\" is already in your list. Replace it with this file?").c_str(), L"VRoid Avatar", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
        if (!CopyFileW(path.c_str(), dst.c_str(), FALSE)) { MessageBoxW(win, L"The file could not be copied into the mod's Avatars folder. The game folder may be read-only.", L"VRoid Avatar", MB_ICONERROR); return; } }
    std::string n = utf8(name); bool same; { std::lock_guard l(app.mu); same = app.cfg.avatar == n; } if (same) { change([](Config& c) { c.avatar = ""; }); Sleep(150); } change([&](Config& c) { c.avatar = n; c.enabled = true; }); SendDlgItemMessageW(win, ID_ON, BM_SETCHECK, BST_CHECKED, 0); refreshFiles();
}
static HBITMAP toBitmap(const Bitmap& b, int size) {
    BITMAPINFO bi{}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), size, -size, 1, 32, BI_RGB, 0, 0, 0, 0, 0}; uint32_t* d = nullptr; HBITMAP h = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, (void**)&d, nullptr, 0); if (!h || !b.w) return h;
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) { const uint8_t* q = &b.px[((size_t)(y * b.h / size) * b.w + x * b.w / size) * 4]; int bg = ((x / 6 + y / 6) & 1) ? 225 : 250, a = q[3]; auto m = [&](int c) { return (uint32_t)((c * a + bg * (255 - a)) / 255); }; d[y * size + x] = m(q[0]) << 16 | m(q[1]) << 8 | m(q[2]); }
    return h;
}
static void rebuildPane() {
    for (HWND c = GetWindow(pane, GW_CHILD); c;) { HWND n = GetWindow(c, GW_HWNDNEXT); DestroyWindow(c); c = n; } for (auto b : thumbs) DeleteObject(b); thumbs.clear(); combos.clear(); SetScrollPos(pane, SB_VERT, 0, FALSE); int y = 6, n = shown ? (int)shown->sec.size() : 0;
    std::vector<int> order; for (int pass = 0; pass < 2; pass++) for (int s = 0; s < n; s++) { std::string g = guessFabric(shown->model.materials[shown->model.sections[s].material].name); if ((g == "face" || g == "eye") == (pass == 1)) order.push_back(s); }  // clothes, hair and skin first
    for (int s : order) {
        auto& o = shown->sec[s]; HWND im = make(pane, L"STATIC", L"", SS_BITMAP, 6, y, 44, 44, -1); thumbs.push_back(toBitmap(o.thumb, px(44))); SendMessageW(im, STM_SETIMAGE, IMAGE_BITMAP, (LPARAM)thumbs.back());
        make(pane, L"STATIC", wide(o.label).c_str(), SS_ENDELLIPSIS | SS_CENTERIMAGE | SS_NOPREFIX, 60, y + 8, 190, 26, -1); HWND c = make(pane, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 256, y + 10, 200, 420, ID_COMBO + s); combos.push_back(c);
        std::string cur; { std::lock_guard l(app.mu); cur = app.fabricFor(*shown, s); } int i = 0; for (auto& f : fabrics()) { SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)wide(f.name).c_str()); if (cur == f.id) SendMessageW(c, CB_SETCURSEL, i, 0); i++; }
        y += 52;
    }
    RECT r; GetClientRect(pane, &r); SCROLLINFO si{sizeof si, SIF_RANGE | SIF_PAGE | SIF_POS, 0, px(y) - 1, (UINT)r.bottom, 0, 0}; SetScrollInfo(pane, SB_VERT, &si, TRUE); InvalidateRect(pane, nullptr, TRUE);
}
static void scrollTo(int pos) { SCROLLINFO si{sizeof si, SIF_ALL, 0, 0, 0, 0, 0}; GetScrollInfo(pane, SB_VERT, &si); int max = std::max(0, si.nMax - (int)si.nPage + 1); pos = std::clamp(pos, 0, max); if (pos == si.nPos) return; ScrollWindowEx(pane, 0, si.nPos - pos, nullptr, nullptr, nullptr, nullptr, SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE); SetScrollPos(pane, SB_VERT, pos, TRUE); }
static LRESULT CALLBACK paneProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_VSCROLL || m == WM_MOUSEWHEEL) { SCROLLINFO si{sizeof si, SIF_ALL, 0, 0, 0, 0, 0}; GetScrollInfo(h, SB_VERT, &si); int p = si.nPos;
        if (m == WM_MOUSEWHEEL) p -= GET_WHEEL_DELTA_WPARAM(w) * px(52) / 120; else switch (LOWORD(w)) { case SB_LINEUP: p -= px(26); break; case SB_LINEDOWN: p += px(26); break; case SB_PAGEUP: p -= si.nPage; break; case SB_PAGEDOWN: p += si.nPage; break; case SB_THUMBTRACK: case SB_THUMBPOSITION: p = si.nTrackPos; break; }
        scrollTo(p); return 0; }
    if (m == WM_COMMAND && HIWORD(w) == CBN_CLOSEUP) SetFocus(h);  // so the mouse wheel scrolls the list instead of changing a material by accident
    if (m == WM_COMMAND && HIWORD(w) == CBN_SELCHANGE && shown) { int s = LOWORD(w) - ID_COMBO; int i = (int)SendMessageW((HWND)l, CB_GETCURSEL, 0, 0); if (s >= 0 && s < (int)shown->sec.size() && i >= 0) change([&](Config& c) { c.fabrics[shown->file][shown->sec[s].key] = fabrics()[i].id; }); return 0; }
    return DefWindowProcW(h, m, w, l);
}
static void poll() {
    std::shared_ptr<const LoadedAvatar> a; std::string st; { std::lock_guard l(app.mu); a = app.loaded; st = app.status; if (app.loading) st = "Loading avatar..."; else if (!app.loadError.empty()) st = app.loadError; if (app.safeMode && !app.cfg.enabled) st = "The game closed while the avatar was being created last time, so it is switched off. Tick \"Use my avatar\" to try again."; }
    if (a != shown) { shown = a; rebuildPane(); std::wstring t = L"Choose an avatar on the left, or add one."; if (a) { t = wide(a->model.title.empty() ? a->file : a->model.title); if (!a->model.author.empty()) t += L"  by " + wide(a->model.author); } SetWindowTextW(info, t.c_str()); }
    static std::string last; if (st != last) { last = st; SetWindowTextW(status, wide(st).c_str()); }
}
static void combo(int id, const std::vector<std::wstring>& items, int sel) { HWND c = GetDlgItem(win, id); for (auto& s : items) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)s.c_str()); SendMessageW(c, CB_SETCURSEL, sel, 0); }
template <class T> static int nearest(const std::vector<T>& v, T x) { int b = 0; for (size_t i = 0; i < v.size(); i++) if (std::fabs(double(v[i] - x)) < std::fabs(double(v[b] - x))) b = (int)i; return b; }
static const std::vector<double> kHeight = {.9, .95, 1, 1.05, 1.1}, kPhys = {0, .5, 1, 1.5}, kDry = {.5, 1, 2, 4}; static const std::vector<int> kTex = {512, 1024, 2048}, kRate = {30, 60, 0};
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_CREATE: {
            win = h; Config c; { std::lock_guard k(app.mu); c = app.cfg; } auto t = [&](const wchar_t* s, int x, int y, int ww, HFONT f = nullptr) { HWND q = make(h, L"STATIC", s, SS_NOPREFIX | SS_ENDELLIPSIS, x, y, ww, 20, -1); if (f) SendMessageW(q, WM_SETFONT, (WPARAM)f, TRUE); return q; };
            t(L"Avatars", 14, 12, 200, bold); list = make(h, L"LISTBOX", L"", LBS_NOTIFY | WS_VSCROLL | WS_TABSTOP | LBS_NOINTEGRALHEIGHT, 14, 36, 220, 230, ID_LIST);
            make(h, L"BUTTON", L"Add avatar...", WS_TABSTOP | BS_DEFPUSHBUTTON, 14, 274, 107, 30, ID_ADD); make(h, L"BUTTON", L"Remove", WS_TABSTOP, 127, 274, 107, 30, ID_REMOVE);
            struct { int id; const wchar_t* s; bool on; } ch[] = {{ID_ON, L"Use my avatar", c.enabled}, {ID_SHEER, L"Thin sleeves and legs go sheer", c.sheer}, {ID_HANDS, L"Keep hands on tools and ladders", c.matchHands}, {ID_BLINK, L"Blink", c.blink}}; int y = 314; for (auto& q : ch) { SendMessageW(make(h, L"BUTTON", q.s, BS_AUTOCHECKBOX | WS_TABSTOP, 14, y, 225, 22, q.id), BM_SETCHECK, q.on, 0); y += 24; }
            y += 6; const wchar_t* lab[] = {L"Height", L"Hair and cloth", L"Drying", L"Texture detail", L"Smoothness"}; for (int i = 0; i < 5; i++, y += 30) { t(lab[i], 14, y + 4, 96); make(h, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 112, y, 122, 200, ID_HEIGHT + i); }
            combo(ID_HEIGHT, {L"90%", L"95%", L"Match character", L"105%", L"110%"}, nearest(kHeight, c.heightScale)); combo(ID_PHYS, {L"Still", L"Calm", L"Natural", L"Lively"}, nearest(kPhys, c.physics)); combo(ID_DRY, {L"Slow", L"Natural", L"Fast", L"Very fast"}, nearest(kDry, c.drying)); combo(ID_TEX, {L"Low (512)", L"Normal (1024)", L"High (2048)"}, nearest(kTex, c.texture)); combo(ID_RATE, {L"30 per second", L"60 per second", L"Every frame"}, c.rate == 30 ? 0 : c.rate == 0 ? 2 : 1);
            t(L"Materials", 254, 12, 80, bold); info = t(L"Choose an avatar on the left, or add one.", 336, 12, 290); make(h, L"BUTTON", L"Reset materials", WS_TABSTOP, 634, 7, 112, 26, ID_RESET);
            pane = make(h, L"VRoidPane", L"", WS_VSCROLL | WS_BORDER | WS_CLIPCHILDREN | WS_TABSTOP, 254, 36, 492, 530, -1); SetWindowLongPtrW(pane, GWL_EXSTYLE, GetWindowLongPtrW(pane, GWL_EXSTYLE) | WS_EX_CONTROLPARENT);
            status = make(h, L"STATIC", L"", SS_NOPREFIX, 14, 576, 732, 36, -1); refreshFiles(); DragAcceptFiles(h, TRUE); SetTimer(h, 1, 250, nullptr); return 0; }
        case WM_TIMER: if (IsWindowVisible(h)) poll(); return 0;
        case WM_MOUSEWHEEL: return SendMessageW(pane, m, w, l);
        case WM_DROPFILES: { wchar_t b[4096]; if (DragQueryFileW((HDROP)w, 0, b, 4096)) addAvatar(b); DragFinish((HDROP)w); return 0; }
        case WM_COMMAND: {
            int id = LOWORD(w), n = HIWORD(w); auto on = [&] { return SendMessageW((HWND)l, BM_GETCHECK, 0, 0) == BST_CHECKED; }; auto sel = [&] { return std::max(0, (int)SendMessageW((HWND)l, CB_GETCURSEL, 0, 0)); };
            if (id == ID_LIST && n == LBN_SELCHANGE) { int i = (int)SendMessageW(list, LB_GETCURSEL, 0, 0); change([&](Config& c) { c.avatar = i > 0 && i <= (int)files.size() ? files[i - 1] : ""; }); }
            else if (id == ID_ADD) { wchar_t b[4096] = L""; OPENFILENAMEW o{}; o.lStructSize = sizeof o; o.hwndOwner = h; o.lpstrFilter = L"VRoid / VRM avatars (*.vrm)\0*.vrm\0"; o.lpstrFile = b; o.nMaxFile = 4096; o.lpstrTitle = L"Choose a VRM avatar"; o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY; if (GetOpenFileNameW(&o)) addAvatar(b); }
            else if (id == ID_REMOVE) { int i = (int)SendMessageW(list, LB_GETCURSEL, 0, 0); if (i > 0 && i <= (int)files.size() && MessageBoxW(h, (L"Remove \"" + wide(files[i - 1]) + L"\" from the mod's Avatars folder?\n\nIt goes to the Recycle Bin.").c_str(), L"VRoid Avatar", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                std::wstring p = app.dir + L"\\Avatars\\" + wide(files[i - 1]); p.push_back(0); p.push_back(0); SHFILEOPSTRUCTW f{}; f.hwnd = h; f.wFunc = FO_DELETE; f.pFrom = p.c_str(); f.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT; SHFileOperationW(&f); std::string cur = files[i - 1]; change([&](Config& c) { if (c.avatar == cur) c.avatar = ""; }); refreshFiles(); } }
            else if (id == ID_RESET && shown) { change([&](Config& c) { c.fabrics.erase(shown->file); }); rebuildPane(); }
            else if (n == BN_CLICKED && id == ID_ON) { bool v = on(); change([&](Config& c) { c.enabled = v; app.safeMode = false; }); } else if (n == BN_CLICKED && id == ID_HANDS) { bool v = on(); change([&](Config& c) { c.matchHands = v; }); } else if (n == BN_CLICKED && id == ID_SHEER) { bool v = on(); change([&](Config& c) { c.sheer = v; }); } else if (n == BN_CLICKED && id == ID_BLINK) { bool v = on(); change([&](Config& c) { c.blink = v; }); }
            else if (n == CBN_SELCHANGE && id >= ID_HEIGHT && id <= ID_RATE) { int i = sel(); change([&](Config& c) { if (id == ID_HEIGHT) c.heightScale = kHeight[i]; if (id == ID_PHYS) c.physics = kPhys[i]; if (id == ID_DRY) c.drying = kDry[i]; if (id == ID_TEX) c.texture = kTex[i]; if (id == ID_RATE) c.rate = kRate[i]; }); }
            return 0; }
        case WM_APP: refreshFiles(); poll(); ShowWindow(h, SW_SHOWNORMAL); SetForegroundWindow(h); BringWindowToTop(h); return 0;
        case WM_CTLCOLORSTATIC: SetBkMode((HDC)w, TRANSPARENT); return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
        case WM_CLOSE: change([](Config&) {}); ShowWindow(h, SW_HIDE); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void run() {
    ACTCTXW ac{}; ac.cbSize = sizeof ac; ac.dwFlags = ACTCTX_FLAG_HMODULE_VALID | ACTCTX_FLAG_RESOURCE_NAME_VALID; ac.hModule = gModule; ac.lpResourceName = MAKEINTRESOURCEW(2); HANDLE ctx = CreateActCtxW(&ac); ULONG_PTR cookie; if (ctx != INVALID_HANDLE_VALUE) ActivateActCtx(ctx, &cookie);
    INITCOMMONCONTROLSEX ic{sizeof ic, ICC_STANDARD_CLASSES}; InitCommonControlsEx(&ic); CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    HDC dc = GetDC(nullptr); dpi = GetDeviceCaps(dc, LOGPIXELSY); ReleaseDC(nullptr, dc); auto f = [&](int wt) { return CreateFontW(-MulDiv(9, dpi, 72), 0, 0, 0, wt, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); }; font = f(400); bold = f(700);
    WNDCLASSW p{}; p.lpfnWndProc = paneProc; p.hInstance = gModule; p.lpszClassName = L"VRoidPane"; p.hCursor = LoadCursorW(nullptr, IDC_ARROW); p.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); RegisterClassW(&p); WNDCLASSW c = p; c.lpfnWndProc = proc; c.lpszClassName = L"VRoidAvatarWindow"; RegisterClassW(&c);
    RECT r{0, 0, px(760), px(620)}; DWORD st = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX; AdjustWindowRect(&r, st, FALSE); int w = r.right - r.left, h = r.bottom - r.top;
    HWND q = CreateWindowExW(WS_EX_TOPMOST, L"VRoidAvatarWindow", L"VRoid Avatar", st, (GetSystemMetrics(SM_CXSCREEN) - w) / 2, std::max(0, (GetSystemMetrics(SM_CYSCREEN) - h) / 2), w, h, nullptr, nullptr, gModule, nullptr); if (!q) { logf("could not create the settings window (%lu)", GetLastError()); return; } ready = q;
    bool first = app.safeMode || GetFileAttributesW((app.dir + L"\\settings.json").c_str()) == INVALID_FILE_ATTRIBUTES;  // opens by itself until it has been used once
    if (first) PostMessageW(q, WM_APP, 0, 0);
    MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) if (!IsDialogMessageW(q, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
}
void startUi() { std::thread(run).detach(); }
void openUi() { if (HWND h = ready) { AllowSetForegroundWindow(GetCurrentProcessId()); PostMessageW(h, WM_APP, 0, 0); } }
