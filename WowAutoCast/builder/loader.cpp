#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

namespace {
constexpr int W = 100;
constexpr int H = 50;
constexpr COLORREF RED = RGB(255, 0, 0);
constexpr COLORREF GREEN = RGB(0, 255, 0);
constexpr COLORREF BLACK = RGB(0, 0, 0);
constexpr std::array<std::array<int, 3>, 9> COLORS{{
    {{255, 69, 69}}, {{255, 135, 69}}, {{255, 222, 69}},
    {{69, 255, 69}}, {{69, 255, 222}}, {{69, 135, 255}},
    {{171, 69, 255}}, {{255, 69, 171}}, {{255, 255, 255}}
}};

struct Pixel { int r, g, b; };
struct Component {
    int x0, y0, x1, y1, w, h, cx, cy;
};
struct PointPair { int sx, sy, kx, ky; };

std::mt19937& Rng() {
    static thread_local std::mt19937 rng(std::random_device{}());
    return rng;
}
int RandomInt(int lo, int hi) {
    return std::uniform_int_distribution<int>(lo, hi)(Rng());
}
void SleepRandom(int lo, int hi) { Sleep(static_cast<DWORD>(RandomInt(lo, hi))); }

void ConsoleInit() {
    if (!GetConsoleWindow()) AttachConsole(ATTACH_PARENT_PROCESS);
    SetConsoleOutputCP(CP_UTF8);
    FILE* f = nullptr;
    freopen_s(&f, "CONOUT$", "w", stdout);
    setvbuf(stdout, nullptr, _IONBF, 0);
}

BOOL CALLBACK FindWindowEnum(HWND hwnd, LPARAM param) {
    if (!IsWindowVisible(hwnd)) return TRUE;
    wchar_t title[512]{};
    int n = GetWindowTextW(hwnd, title, static_cast<int>(std::size(title)));
    if (n <= 0) return TRUE;
    std::wstring s(title);
    if (s.find(L"魔兽世界") != std::wstring::npos ||
        s.find(L"World of Warcraft") != std::wstring::npos) {
        *reinterpret_cast<HWND*>(param) = hwnd;
        return FALSE;
    }
    return TRUE;
}

HWND FindWowWindow() {
    HWND result = nullptr;
    EnumWindows(FindWindowEnum, reinterpret_cast<LPARAM>(&result));
    return result;
}

bool Capture(HWND hwnd, std::vector<Pixel>& pixels) {
    HDC windowDC = GetWindowDC(hwnd);
    if (!windowDC) return false;
    HDC memDC = CreateCompatibleDC(windowDC);
    if (!memDC) { ReleaseDC(hwnd, windowDC); return false; }
    HBITMAP bitmap = CreateCompatibleBitmap(windowDC, W, H);
    if (!bitmap) {
        DeleteDC(memDC); ReleaseDC(hwnd, windowDC); return false;
    }
    HGDIOBJ old = SelectObject(memDC, bitmap);
    BOOL ok = PrintWindow(hwnd, memDC, 2);
    if (ok) {
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = W;
        bi.bmiHeader.biHeight = -H; // top-down rows
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        std::vector<std::uint8_t> raw(W * H * 4);
        int lines = GetDIBits(memDC, bitmap, 0, H, raw.data(), &bi, DIB_RGB_COLORS);
        if (lines == H) {
            pixels.resize(W * H);
            for (int i = 0; i < W * H; ++i)
                pixels[i] = Pixel{raw[i * 4 + 2], raw[i * 4 + 1], raw[i * 4]};
        } else ok = FALSE;
    }
    SelectObject(memDC, old);
    DeleteObject(bitmap);
    DeleteDC(memDC);
    ReleaseDC(hwnd, windowDC);
    return ok != FALSE;
}

bool Eq(const Pixel& p, int r, int g, int b) {
    return p.r == r && p.g == g && p.b == b;
}
bool IsColor(const Pixel& p, const std::array<int, 3>& c) {
    return Eq(p, c[0], c[1], c[2]);
}
Pixel Sample3(const std::vector<Pixel>& img, int x, int y, bool& valid) {
    std::array<int, 3> rs{}, gs{}, bs{};
    int n = 0;
    const int dx[3] = {0, -1, 1};
    const int dy[3] = {0, -1, 1};
    for (int i = 0; i < 3; ++i) {
        int px = x + dx[i], py = y + dy[i];
        if (px >= 0 && px < W && py >= 0 && py < H) {
            const Pixel& p = img[py * W + px];
            rs[n] = p.r; gs[n] = p.g; bs[n] = p.b; ++n;
        }
    }
    if (!n) { valid = false; return {}; }
    auto med = [n](std::array<int, 3> a) {
        std::sort(a.begin(), a.begin() + n);
        return a[n / 2];
    };
    valid = true;
    return Pixel{med(rs), med(gs), med(bs)};
}

std::vector<Component> FindComponents(const std::vector<std::uint8_t>& mask,
                                      int minW = 3, int minH = 3, int minArea = 9,
                                      double solid = 0.6) {
    std::vector<Component> out;
    std::vector<std::uint8_t> seen(W * H, 0);
    std::vector<int> stack;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        int start = y * W + x;
        if (!mask[start] || seen[start]) continue;
        stack.clear(); stack.push_back(start); seen[start] = 1;
        int x0 = x, x1 = x, y0 = y, y1 = y, count = 0;
        while (!stack.empty()) {
            int v = stack.back(); stack.pop_back();
            int cx = v % W, cy = v / W; ++count;
            x0 = (std::min)(x0, cx); x1 = (std::max)(x1, cx);
            y0 = (std::min)(y0, cy); y1 = (std::max)(y1, cy);
            const int ns[4] = {v - 1, v + 1, v - W, v + W};
            for (int k = 0; k < 4; ++k) {
                int nv = ns[k];
                if (k == 0 && cx == 0) continue;
                if (k == 1 && cx == W - 1) continue;
                if (k == 2 && cy == 0) continue;
                if (k == 3 && cy == H - 1) continue;
                if (mask[nv] && !seen[nv]) { seen[nv] = 1; stack.push_back(nv); }
            }
        }
        int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
        if (bw < minW || bh < minH || count < minArea) continue;
        if (count < solid * bw * bh) continue;
        out.push_back(Component{x0, y0, x1, y1, bw, bh,
                                (x0 + x1) / 2, (y0 + y1) / 2});
    }
    return out;
}

std::vector<std::uint8_t> MakeMask(const std::vector<Pixel>& img,
                                   const std::vector<std::array<int, 3>>& refs) {
    std::vector<std::uint8_t> mask(W * H, 0);
    for (int i = 0; i < W * H; ++i)
        for (const auto& c : refs)
            if (IsColor(img[i], c)) { mask[i] = 1; break; }
    return mask;
}

int MatchColor(const Pixel& p) {
    for (int i = 0; i < static_cast<int>(COLORS.size()); ++i)
        if (IsColor(p, COLORS[i])) return i + 1;
    return 0;
}

bool Locate(const std::vector<Pixel>& img, PointPair& result) {
    std::vector<std::array<int, 3>> stateColors{{{255, 0, 0}}, {{69, 255, 69}}};
    std::vector<Component> comps;
    bool found = false;
    Component status{};
    for (const auto& color : stateColors) {
        comps = FindComponents(MakeMask(img, {color}));
        if (!comps.empty()) {
            status = *std::min_element(comps.begin(), comps.end(), [](const Component& a, const Component& b) {
                return a.cx * a.cx + a.cy * a.cy < b.cx * b.cx + b.cy * b.cy;
            });
            found = true; break;
        }
    }
    if (!found) return false;
    int sx = status.cx, sy = status.cy;
    int x2 = static_cast<int>(std::lround(sx + 2.0 * status.w));
    bool valid = false;
    Pixel kc = Sample3(img, x2, sy, valid);
    if (valid && (MatchColor(kc) != 0 || Eq(kc, 0, 0, 0))) {
        result = {sx, sy, x2, sy}; return true;
    }

    int xStart = status.x1 + 1;
    if (xStart >= W || status.y0 > status.y1) return false;
    std::vector<std::array<int, 3>> refs(COLORS.begin(), COLORS.end());
    refs.push_back({{0, 0, 0}});
    auto fullMask = MakeMask(img, refs);
    std::vector<std::uint8_t> mask(W * H, 0);
    for (int y = status.y0; y <= status.y1; ++y)
        for (int x = xStart; x < W; ++x) mask[y * W + x] = fullMask[y * W + x];

    for (const auto& c : FindComponents(mask)) {
        if (std::abs(c.cy - sy) > (std::max)(2, status.h / 4)) continue;
        if (std::abs(c.cx - x2) > (std::max)(2, status.h / 2)) continue;
        if (!(0.5 * status.h <= c.h && c.h <= 2.0 * status.h)) continue;
        if (c.w > 3 * status.h) continue;
        result = {sx, sy, c.cx, c.cy}; return true;
    }
    return false;
}

void SendKey(HWND hwnd, int key) {
    LPARAM down = 1 | (1 << 30);
    LPARAM up = 1 | (3 << 30) | (1u << 31);
    PostMessageW(hwnd, WM_KEYDOWN, static_cast<WPARAM>(0x30 + key), down);
    SleepRandom(50, 90);
    PostMessageW(hwnd, WM_KEYUP, static_cast<WPARAM>(0x30 + key), up);
}

DWORD WINAPI Worker(void*) {
    SetProcessDPIAware();
    HWND hwnd = FindWowWindow();
    if (!hwnd) {
        printf("未找到魔兽世界窗口，请先启动游戏。\n");
        return 1;
    }
    std::vector<Pixel> image;
    while (IsWindow(hwnd)) {
        if (!Capture(hwnd, image)) { Sleep(50); continue; }
        PointPair coords{};
        if (!Locate(image, coords)) { Sleep(200); continue; }
        bool valid = false;
        Pixel state = Sample3(image, coords.sx, coords.sy, valid);
        if (valid && Eq(state, 69, 255, 69)) {
            SleepRandom(150, 300); continue;
        }
        if (valid && Eq(state, 255, 0, 0)) {
            Pixel skill = Sample3(image, coords.kx, coords.ky, valid);
            int key = valid ? MatchColor(skill) : 0;
            if (key) SendKey(hwnd, key);
        }
        SleepRandom(150, 200);
    }
    printf("魔兽世界窗口已关闭，程序停止。\n");
    return 0;
}
} // namespace

// rundll32.exe loader.dll,RunAutoCast
extern "C" __declspec(dllexport) void CALLBACK RunAutoCast(HWND, HINSTANCE, LPSTR, int) {
    ConsoleInit();
    HANDLE thread = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
    if (!thread) {
        printf("启动 AutoCast 线程失败，错误码：%lu\n", GetLastError());
        return;
    }
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
}
