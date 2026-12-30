// Shows the keyboard on screen and turns every key green once it has been pressed. Changes nothing.
#include "../tool/src/via.hpp"
#include "../tool/src/cdboot.hpp"
#include <windows.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>
using namespace sk61;
struct Key { int r, c; double x, w; std::wstring name; std::atomic<int> n{0}; std::atomic<bool> down{false}; std::atomic<int> bounce{0}; DWORD up = 0; };
static std::vector<Key*> keys; static std::atomic<int> state{0}; static std::atomic<bool> quit{false}; static HWND win; static bool demo;
static std::wstring name_of(int k) {
    static const wchar_t* mods[] = { L"Ctrl", L"Shift", L"Alt", L"Win", L"Ctrl", L"Shift", L"Alt", L"Win" };
    if (k >= 4 && k < 30) return std::wstring(1, wchar_t(L'A' + k - 4));
    if (k >= 30 && k < 40) return std::wstring(1, L"1234567890"[k - 30]);
    static const wchar_t* sym[] = { L"Enter", L"Esc", L"Bksp", L"Tab", L"Space", L"-", L"=", L"[", L"]", L"\\", L"", L";", L"'", L"`", L",", L".", L"/", L"Caps" };
    if (k >= 40 && k < 58) return sym[k - 40];
    if (k >= 0xE0 && k < 0xE8) return mods[k - 0xE0];
    if (k == 0x5221 || k == 0x7E01 || k == 0x7C77) return L"Fn";
    wchar_t b[8]; swprintf(b, 8, L"%04X", k); return b;
}
static void report(const char* why) { int seen = 0; for (auto k : keys) seen += k->n > 0; std::printf("%s: %d of %zu keys\n", why, seen, keys.size()); for (auto k : keys) if (!k->n || k->bounce) std::printf("  %ls (%d,%d): presses %d, doubles %d\n", k->name.c_str(), k->r, k->c, k->n.load(), k->bounce.load()); std::fflush(stdout); }
static void watch() { std::unique_ptr<HidDevice> d; int fails = 0, at = 2; DWORD done = 0;
    while (!quit) { try { if (!d) { d = open_hid_rw(find_via_path()); at = via_exchange(*d, {2, 4})[4] >= 5 ? 3 : 2; } auto a = via_exchange(*d, {2, 3}); if (a[0] != 2 || a[1] != 3) continue; fails = 0; bool ch = state.exchange(1) != 1; DWORD now = GetTickCount(); int seen = 0;
            for (auto k : keys) { bool on = (a[at + k->r * 2] << 8 | a[at + 1 + k->r * 2]) >> k->c & 1; if (on != k->down) { ch = true; if (on) { if (k->n && now - k->up < 40) ++k->bounce; ++k->n; } else k->up = now; k->down = on; } seen += k->n > 0; }
            if (ch) InvalidateRect(win, nullptr, FALSE);
            if (seen == int(keys.size())) { if (!done) done = now | 1; else if (now - done > 6000) { PostMessage(win, WM_CLOSE, 0, 0); return; } } }
        catch (...) { d.reset(); if (++fails > 3 && state.exchange(2) != 2) InvalidateRect(win, nullptr, FALSE); }
        std::this_thread::sleep_for(std::chrono::milliseconds(4)); } }
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_DESTROY) { quit = true; PostQuitMessage(0); return 0; }
    if (m == WM_SYSKEYDOWN || m == WM_SYSKEYUP || m == WM_SYSCHAR) return 0;   /* Alt must not open the window menu */
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) { PAINTSTRUCT p; HDC s = BeginPaint(h, &p); RECT R; GetClientRect(h, &R); HDC d = CreateCompatibleDC(s); HBITMAP b = CreateCompatibleBitmap(s, R.right, R.bottom); SelectObject(d, b);
        HBRUSH bg = CreateSolidBrush(RGB(22, 24, 30)); FillRect(d, &R, bg); DeleteObject(bg); SetBkMode(d, TRANSPARENT); SetTextColor(d, RGB(240, 240, 245));
        double u = (R.right - 40) / 15.0; HFONT f1 = CreateFontW(-int(u * .42), 0, 0, 0, 600, 0, 0, 0, 1, 0, 0, 5, 0, L"Segoe UI"), f2 = CreateFontW(-int(u * .28), 0, 0, 0, 600, 0, 0, 0, 1, 0, 0, 5, 0, L"Segoe UI"); int seen = 0; for (auto k : keys) seen += k->n > 0;
        std::wstring t = state == 2 ? L"Can't reach the keyboard. Close VIA tabs and check the cable." : seen == int(keys.size()) ? L"All 61 keys work! This window closes by itself." : L"Press every key once. " + std::to_wstring(seen) + L" of " + std::to_wstring(keys.size()) + L" done";
        SelectObject(d, f1); RECT q{ 20, 12, R.right - 20, int(12 + u * .7) }; DrawTextW(d, t.c_str(), -1, &q, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        SelectObject(d, f2); double top = 24 + u * .7; for (auto k : keys) { RECT z{ int(20 + k->x * u + 2), int(top + k->r * u + 2), int(20 + (k->x + k->w) * u - 2), int(top + (k->r + 1) * u - 2) }; HBRUSH c = CreateSolidBrush(k->down ? RGB(230, 170, 20) : k->n ? RGB(30, 140, 70) : RGB(62, 66, 78)); FillRect(d, &z, c); DeleteObject(c); DrawTextW(d, k->name.c_str(), -1, &z, DT_CENTER | DT_SINGLELINE | DT_VCENTER); }
        RECT v{ 20, int(top + 5 * u + 6), R.right - 20, int(top + 5.7 * u + 6) }; DrawTextW(d, L"Is a different key lighting up than the one you pressed? Write down which one.", -1, &v, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
        BitBlt(s, 0, 0, R.right, R.bottom, d, 0, 0, SRCCOPY); DeleteDC(d); DeleteObject(b); DeleteObject(f1); DeleteObject(f2); EndPaint(h, &p); return 0; }
    return DefWindowProcW(h, m, w, l); }
int main(int n, char** v) try { demo = n > 1 && std::string(v[1]) == "demo"; const int secs = demo ? 4 : 1800;
    const std::vector<std::vector<std::pair<int, double>>> rows = { { {0,1},{1,1},{2,1},{3,1},{4,1},{5,1},{6,1},{7,1},{8,1},{9,1},{10,1},{11,1},{12,1},{13,2} }, { {0,1.5},{1,1},{2,1},{3,1},{4,1},{5,1},{6,1},{7,1},{8,1},{9,1},{10,1},{11,1},{12,1},{13,1.5} }, { {0,1.75},{1,1},{2,1},{3,1},{4,1},{5,1},{6,1},{7,1},{8,1},{9,1},{10,1},{11,1},{12,2.25} }, { {0,2.25},{1,1},{2,1},{3,1},{4,1},{5,1},{6,1},{7,1},{8,1},{9,1},{10,1},{12,2.75} }, { {0,1.25},{1,1.25},{2,1.25},{5,6.25},{9,1.25},{11,1.25},{12,1.25},{10,1.25} } };
    { auto d = open_hid_rw(find_via_path()); for (int r = 0; r < 5; ++r) { double x = 0; for (auto [c, w] : rows[r]) { auto a = via_exchange(*d, {4, 0, std::uint8_t(r), std::uint8_t(c)}); auto k = new Key; k->r = r; k->c = c; k->x = x; k->w = w; k->name = name_of(a[4] << 8 | a[5]); keys.push_back(k); x += w; } if (x != 15) throw std::runtime_error("bad row"); } }
    SetProcessDPIAware(); WNDCLASSW c{}; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); c.lpszClassName = L"gk61check"; RegisterClassW(&c);
    int W = GetSystemMetrics(SM_CXSCREEN) * 55 / 100, H = W * 50 / 100; win = CreateWindowExW(WS_EX_TOPMOST, c.lpszClassName, L"GK61 keyboard check", WS_OVERLAPPEDWINDOW | WS_VISIBLE, GetSystemMetrics(SM_CXSCREEN) * 22 / 100, 80, W, H, nullptr, nullptr, c.hInstance, nullptr); SetForegroundWindow(win); SetTimer(win, 1, secs * 1000, [](HWND h, UINT, UINT_PTR, DWORD) { DestroyWindow(h); });
    std::thread t(watch); MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m); quit = true; t.join(); report("Finished"); return 0;
} catch (const std::exception& e) { std::printf("Error: %s\n", e.what()); return 1; }
