/* ============================================================================
 *  MiniEngine 4.0  ——  2D 坦克引擎（纯 C / Win32 / GDI 软件渲染）
 *  在 3.0 基础上新增：模块化损伤（含弹药架殉爆）、只刷 2 辆敌车、玩家换车
 *
 *  4.0 新增：
 *    1) 模块化损伤：每辆车 5 个独立模块——发动机、履带、火炮、炮塔座圈、弹药架
 *       打中哪个模块由炮弹落点决定（侧面=履带，车尾=发动机/弹药架，炮塔=火炮/座圈）
 *       发动机坏→速度 45%；履带坏→速度 40%；火炮坏→不能开火；炮塔座圈坏→炮塔转得极慢
 *       弹药架耐久归零→殉爆，整辆车直接炸掉（大爆炸、高伤害）
 *       被打坏的普通模块 7 秒后自动抢修到 50% 耐久
 *    2) 场上同时最多只有 2 辆敌方坦克，打死一辆才补一辆
 *    3) 玩家可以按 1/2/3/4 随时切换载具：轻型 / 中型 / 重型 / 狙击（血量按比例保留）
 *
 *  3.0 的特性（全部保留）：
 *    大地图 + 摄像机（世界 2600x1800，视野 1120x700）、俯视坦克外形、四型坦克、
 *    三张地图（旷野/城市/河谷）、场景活性、残骸、右上角小地图
 *
 *  编译：
 *    gcc -O2 -Wall -Wextra -std=c11 game_engine.c -o game_engine.exe -lgdi32 -lwinmm -mwindows
 *    gcc -O2 -Wall -Wextra -std=c11 game_engine.c -o selftest.exe     -lgdi32 -lwinmm -DSELFTEST
 *
 *  操作：WASD 移动，鼠标瞄准，左键/空格 开火，1-4 换车，TAB 切地图，R 重开，F1 调试，ESC 退出
 * ==========================================================================*/

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <stdarg.h>
#include <math.h>
#include <time.h>

/* =========================== 0. 全局配置 ================================= */

#define RGB32(r, g, b)   (((unsigned)(r) << 16) | ((unsigned)(g) << 8) | (unsigned)(b))

#define WIN_W            1120
#define WIN_H            700
#define MAX_ENTITIES     512
#define MAX_PARTICLES    2048
#define MAX_RINGS        32         /* 冲击波 / 水波光环数量上限 */
#define MAX_FLOATS       48         /* 飘字（伤害数字、击杀加分）上限 */
#define MAX_WALLS        1000        /* 4.7：地图再放大，树/石头也更多 */
#define MAX_WRECKS       24
#define MAX_TUFT         3600        /* 4.7：地图变大后草簇上限跟着抬 */
#define FIXED_DT         (1.0f / 60.0f)
#define MAX_STEPS_PER_FRAME 5
#define MAX_PLAYERS      2          /* 双人模式：最多 2 个玩家 */
#define VEHICLE_COUNT    16         /* 轻、中、重、狙、步战车、BMPT、CM25、防空车 + T-34/85、虎式、59 式 + 突击炮/主战/坦歼/ATGM导弹车/BT-7 */
#define PLANE_COUNT      6          /* 6 架二战 40 年代可操控飞机 */
#define LEVEL_SCALE      3.10f      /* 4.7 地图再放大：2600x1800 → 8060x5580（4.5 是 2.45 倍） */
#define MAX_AIR_ENEMIES  3          /* 空战模式场上最多敌机 */
#define MAX_SUPPORT_FOES 2          /* 坦克对局里叫支援时最多来 2 架敌机拦截 */
#define MAX_PATROL_PLANES 2         /* 陆战里固定在天上巡逻的敌方飞机 NPC 数量（很少主动攻击） */
#define GM_TANK          0          /* 游戏模式：坦克对局 */
#define GM_AIR           1          /* 游戏模式：单独的空战模式 */

#define PI_F             3.14159265f

#define PLAYER_ACCEL     2200.0f
#define PLAYER_DAMP      9.0f
#define PLAYER_RADIUS    25.0f
#define PLAYER_HP        200

#define COLOR_ACCENT     RGB32(80, 220, 200)
#define COLOR_PLAYER     RGB32(96, 196, 236)   /* P1：蓝色 */
#define COLOR_PLAYER2    RGB32(255, 170, 70)   /* P2：橙黄色 */
#define COLOR_BULLET     RGB32(255, 230, 120)
#define COLOR_TEXT       RGB32(230, 238, 250)
#define COLOR_DIM        RGB32(140, 152, 170)

/* 主菜单选项按钮的位置（输入和绘制共用）：4.7 起有 5 个选项
 * （单机 / 双人 / 空战 / 在线联机 / 车库买坦克） */
#define MENU_BX          (WIN_W / 2 - 280)
#define MENU_BW          560
/* 4.9：主菜单 7 项，按钮高度和行距按 7 项重新排过 */
#define MENU_BH          50
#define MENU_Y1          140
#define MENU_Y2          (MENU_Y1 + MENU_STEP)
#define MENU_Y3          (MENU_Y1 + MENU_STEP * 2)
#define MENU_Y4          (MENU_Y1 + MENU_STEP * 3)
#define MENU_Y5          (MENU_Y1 + MENU_STEP * 4)
#define MENU_STEP        60
#define MENU_ITEM_COUNT  7

/* 在线联机子菜单（创建房间 / 加入房间 / 返回）按钮位置 */
#define OM_BX            (WIN_W / 2 - 280)
#define OM_BW            560
#define OM_BH            68
#define OM_Y1            268
#define OM_Y2            (OM_Y1 + 82)
#define OM_Y3            (OM_Y1 + 164)

/* =========================== 1. 工具函数 ================================= */

#if defined(__GNUC__)
#define UNUSED_FN __attribute__((unused))
#else
#define UNUSED_FN
#endif

static UNUSED_FN float clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float minf(float a, float b) { return (a < b) ? a : b; }
static float maxf(float a, float b) { return (a > b) ? a : b; }
static int   maxi(int a, int b) { return (a > b) ? a : b; }

/* 两个颜色按比例混合 */
static unsigned mix_col(unsigned a, unsigned b, float t)
{
    float ar = (float)((a >> 16) & 0xFF), ag = (float)((a >> 8) & 0xFF), ab = (float)(a & 0xFF);
    float br = (float)((b >> 16) & 0xFF), bg = (float)((b >> 8) & 0xFF), bb = (float)(b & 0xFF);
    return RGB32((unsigned)(ar + (br - ar) * t),
                 (unsigned)(ag + (bg - ag) * t),
                 (unsigned)(ab + (bb - ab) * t));
}

static float lerpf(float a, float b, float t) { return a + (b - a) * t; }

/* 4.5：AI 队友涂装 —— 在原载具配色里掺进一截亮蓝色，一眼就能和敌人区分开 */
static unsigned ally_body_col(unsigned base) { return mix_col(base, RGB32(80, 150, 235), 0.52f); }
static unsigned ally_trim_col(unsigned base) { return mix_col(base, RGB32(24, 60, 104), 0.55f); }

static float randf(void) { return (float)rand() / (float)RAND_MAX; }
static float randf_range(float lo, float hi) { return lo + (hi - lo) * randf(); }

static float lenf(float x, float y) { return sqrtf(x * x + y * y); }

/* 角度插值：走最短的那一边，避免从 179 度转到 -179 度时绕一大圈 */
static float angle_lerp(float a, float b, float t)
{
    float d = b - a;
    while (d >  PI_F) d -= 2.0f * PI_F;
    while (d < -PI_F) d += 2.0f * PI_F;
    return a + d * clampf(t, 0.0f, 1.0f);
}

/* 地图装饰用的确定性随机（每次进同一张图，草和树都在老地方） */
static unsigned g_rng;

static unsigned rng_next(void)
{
    g_rng = g_rng * 1664525u + 1013904223u;
    return g_rng >> 8;
}

static float rng_f(float lo, float hi)
{
    return lo + (hi - lo) * (float)(rng_next() & 0xFFFF) / 65535.0f;
}

/* =========================== 2. 平台层：窗口 ============================= */

static HWND      g_hwnd;
static HDC       g_memDC;
static HBITMAP   g_bitmap;
static unsigned *g_fb;
static int       g_running = 1;
static HFONT     g_fontSmall;
static HFONT     g_fontBig;
static HFONT     g_fontTiny;
static HFONT     g_fontCNBig;      /* 主菜单中文字体（微软雅黑，宽字符绘制） */
static HFONT     g_fontCNMed;
static HFONT     g_fontCNSmall;

/* ---- 4.6 在线联机：加入界面输入 IP 用的小全局（WndProc 里也要用，所以先放这里） ---- */
static int       g_netTyping;      /* 1 = 正在“加入房间”界面输入 IP（WM_CHAR 会把数字和点写进缓冲） */
static char      g_netIpBuf[40];
static int       g_netIpLen;
static int       g_netJoinEnter;   /* 1 = 在输入框里按了回车 */

/* ---- 4.7 全屏切换：present / input / WndProc 都要用，声明放在平台层 ---- */
static int       g_fullscreen;         /* 0 = 窗口，1 = 无边框铺满主显示器 */
static int       g_rsW = WIN_W;        /* 客户区实际宽（窗口模式 = 1120） */
static int       g_rsH = WIN_H;        /* 客户区实际高（窗口模式 = 700） */
static RECT      g_winRect;            /* 进全屏前记下的窗口位置，退全屏还原 */
static void      present_to(HDC dc);   /* 定义在平台层渲染部分 */
static void      fullscreen_set(int on); /* 定义在第 14 节（WinMain 附近） */

/* ---- 4.8 高清渲染倍率 ----
 * 游戏逻辑、UI 布局、命中判定全部继续用 1120x700 的“逻辑坐标”，一个数字都不用改；
 * 只有最底层的图元（px / fill_rect / line / 椭圆 / 多边形 / 文字）在写像素时把坐标
 * 乘以 g_rsScale，于是后缓冲实际是 1120*s x 700*s 块真高分辨率画布。
 * 全屏时 s 取 2 或 3，就是真·高分辨率，不再是从 1120x700 拉伸出来的糊图。
 * （4.7 那版全屏是 StretchBlt 放大，文字和履带边缘都发虚，这版把它换掉。） */
static int       g_rsScale = 1;        /* 渲染倍率：1 / 2 / 3 / 4，F10 切换 */
static int       g_fbW = WIN_W;        /* 后缓冲实际宽（像素） */
static int       g_fbH = WIN_H;        /* 后缓冲实际高（像素） */
static float     g_scaleNotice;        /* 切换倍率后顶部提示剩余秒数 */
static char      g_scaleText[72] = "RENDER x1";
static int       render_alloc(int scale);

/* 逻辑坐标 -> 设备像素 */
#define RS(v)   ((v) * g_rsScale)
#define RSF(v)  ((float)(v) * (float)g_rsScale)

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CHAR:
        if (g_netTyping) {
            unsigned ch = (unsigned)wp;
            if (ch == 8 || ch == 127) {
                if (g_netIpLen > 0) g_netIpBuf[--g_netIpLen] = '\0';
            } else if (ch == 13) {
                g_netJoinEnter = 1;
            } else if (g_netIpLen < 21 && ((ch >= '0' && ch <= '9') || ch == '.' || ch == '-')) {
                g_netIpBuf[g_netIpLen++] = (char)ch;
                g_netIpBuf[g_netIpLen] = '\0';
            } else if (ch == ':' ) {
                /* 允许 IP:端口 写法 */
                if (g_netIpLen < 21) { g_netIpBuf[g_netIpLen++] = ':'; g_netIpBuf[g_netIpLen] = '\0'; }
            }
            return 0;
        }
        break;
    case WM_DESTROY:
        g_running = 0;
        PostQuitMessage(0);
        return 0;
    case WM_CLOSE:
        g_running = 0;
        DestroyWindow(hwnd);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_ACTIVATE:
        /* 4.7：全屏时失去焦点就取消置顶，免得 Alt+Tab 切不出去；切回来再置顶 */
        if (g_fullscreen) {
            if (LOWORD(wp) == WA_INACTIVE)
                SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            else
                SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        break;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        present_to(dc);            /* 4.7：窗口/全屏都要画，尺寸由客户区决定 */
        EndPaint(hwnd, &ps);
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static HFONT make_font(int size)
{
    return CreateFontA(size, 0, 0, 0, FW_BOLD, 0, 0, 0, ANSI_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_MODERN,
                       "Consolas");
}

/* 宽字符字体：给主菜单里中文用（TextOutA 写 UTF-8 中文会乱码，必须走 TextOutW） */
static HFONT make_font_w(int size, const wchar_t *face)
{
    return CreateFontW(size, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS,
                       face);
}

static void fonts_free(void)
{
    if (g_fontSmall) DeleteObject(g_fontSmall);
    if (g_fontBig)   DeleteObject(g_fontBig);
    if (g_fontTiny)  DeleteObject(g_fontTiny);
    if (g_fontCNBig)   DeleteObject(g_fontCNBig);
    if (g_fontCNMed)   DeleteObject(g_fontCNMed);
    if (g_fontCNSmall) DeleteObject(g_fontCNSmall);
    g_fontSmall = g_fontBig = g_fontTiny = NULL;
    g_fontCNBig = g_fontCNMed = g_fontCNSmall = NULL;
}

static void fonts_make(int s)
{
    if (s < 1) s = 1;
    g_fontSmall = make_font(16 * s);
    g_fontBig   = make_font(28 * s);
    g_fontTiny  = make_font(12 * s);
    g_fontCNBig   = make_font_w(34 * s, L"Microsoft YaHei");
    g_fontCNMed   = make_font_w(24 * s, L"Microsoft YaHei");
    g_fontCNSmall = make_font_w(16 * s, L"Microsoft YaHei");
}

/* 4.8：按倍率重建后缓冲（逻辑 1120x700 不变，画布变成 1120*s x 700*s 真高分辨率） */
static int render_alloc(int scale)
{
    HDC screen;
    BITMAPINFO bi;
    void *bits = NULL;
    HBITMAP old;

    if (scale < 1) scale = 1;
    if (scale > 4) scale = 4;
    screen = g_hwnd ? GetDC(g_hwnd) : GetDC(NULL);
    if (!screen) return 0;
    if (!g_memDC) {
        g_memDC = CreateCompatibleDC(screen);
        if (!g_memDC) { ReleaseDC(g_hwnd, screen); return 0; }
    }

    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth       = WIN_W * scale;
    bi.bmiHeader.biHeight      = -(WIN_H * scale);
    bi.bmiHeader.biPlanes      = 1;
    bi.bmiHeader.biBitCount    = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    old = CreateDIBSection(g_memDC, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!old || !bits) { ReleaseDC(g_hwnd, screen); return 0; }

    /* 选中新画布后才能删掉旧 bitmap */
    SelectObject(g_memDC, old);
    if (g_bitmap) DeleteObject(g_bitmap);
    g_bitmap = old;
    g_fb     = (unsigned *)bits;
    g_rsScale = scale;
    g_fbW = WIN_W * scale;
    g_fbH = WIN_H * scale;

    fonts_free();
    fonts_make(scale);
    SetBkMode(g_memDC, TRANSPARENT);
    ReleaseDC(g_hwnd, screen);
    return 1;
}

static int render_init(HWND hwnd)
{
    g_hwnd = hwnd;
    return render_alloc(1);
}

static void render_shutdown(void)
{
    fonts_free();
    if (g_bitmap) DeleteObject(g_bitmap);
    if (g_memDC)  DeleteDC(g_memDC);
    g_bitmap = NULL;
    g_memDC  = NULL;
    g_fb     = NULL;
}

/* 把后缓冲画到客户区：尺寸一致就 1:1 BitBlt（4.8 高清模式走这条路），
 * 不一致才 StretchBlt（窗口模式 1120x700 本来也是 1:1） */
static void present_to(HDC dc)
{
    RECT rc;
    int cw, ch;

    if (!g_memDC || !dc) return;
    GetClientRect(g_hwnd, &rc);
    cw = rc.right - rc.left;
    ch = rc.bottom - rc.top;
    if (cw <= 0 || ch <= 0) return;
    g_rsW = cw;
    g_rsH = ch;

    if (cw == g_fbW && ch == g_fbH) {
        BitBlt(dc, 0, 0, g_fbW, g_fbH, g_memDC, 0, 0, SRCCOPY);
    } else {
        SetStretchBltMode(dc, HALFTONE);
        SetBrushOrgEx(dc, 0, 0, NULL);
        StretchBlt(dc, 0, 0, cw, ch, g_memDC, 0, 0, g_fbW, g_fbH, SRCCOPY);
    }
}

static UNUSED_FN void present(void)
{
    HDC dc;
    if (!g_memDC || !g_hwnd) return;
    dc = GetDC(g_hwnd);
    if (!dc) return;
    present_to(dc);
    ReleaseDC(g_hwnd, dc);
}

/* 4.8：按客户区宽度挑最小的整数倍率，让后缓冲宽度 >= 客户区宽度。
 * 这样 present 时最多只是「缩小」，不会再把 1120x700 拉伸放大糊成一团。
 * 窗口模式客户区正好 1120 -> 倍率 1；1920 屏全屏 -> 2（2240 宽）；2560 屏 -> 3（3360 宽）；4K 屏 -> 4（4480 宽）。 */
static int render_pick_scale(int cw, int ch)
{
    int s;
    if (cw <= 0) return 1;
    for (s = 1; s <= 4; s++)
        if (WIN_W * s >= cw && WIN_H * s >= ch) break;
    if (s > 4) s = 4;
    return s;
}

static int g_scaleUser;   /* 0 = 自动按屏幕选，1/2/3/4 = 玩家用 F10 强制指定 */
static float g_scaleSlow;  /* 4.8：连续掉帧计时（自动模式下用来降档保护帧率） */
static float g_scaleLock;  /* 4.8：降档后的冷却，避免来回抖 */

/* 4.8：自动模式下帧率保护——2x/3x/4x 的像素量是 1x 的 4/9/16 倍，老机器扛不住时
 *      连续掉帧就自己降一档，并在屏幕上说明可以按 F10 手动锁回去 */
static void hud_notice(const char *txt, unsigned col, float t);

static void render_fps_guard(float dt, float fps)
{
    if (g_scaleUser || g_rsScale <= 1) { g_scaleSlow = 0.0f; return; }
    if (g_scaleLock > 0.0f) { g_scaleLock -= dt; return; }
    if (fps < 26.0f) {
        g_scaleSlow += dt;
        if (g_scaleSlow > 2.5f) {
            int s = g_rsScale - 1;
            g_scaleSlow = 0.0f;
            g_scaleLock = 6.0f;
            if (render_alloc(s)) {
                snprintf(g_scaleText, sizeof(g_scaleText),
                         "AUTO LOW-FPS -> RENDER x%d  (%dx%d)  F10 TO LOCK", s, g_fbW, g_fbH);
                g_scaleNotice = 3.0f;
                hud_notice(g_scaleText, RGB32(255, 200, 120), 3.0f);
            }
        }
    } else {
        g_scaleSlow = 0.0f;
    }
}

/* 重新决定并应用渲染倍率；返回应用后的倍率 */
static int render_apply(void)
{
    RECT rc;
    int cw = WIN_W, ch = WIN_H, want;

    if (g_hwnd) {
        GetClientRect(g_hwnd, &rc);
        cw = rc.right - rc.left;
        ch = rc.bottom - rc.top;
    }
    want = g_scaleUser ? g_scaleUser : render_pick_scale(cw, ch);
    if (want == g_rsScale) return want;
    if (!render_alloc(want)) render_alloc(1);
    return g_rsScale;
}

/* 4.7：F11 全屏 / 窗口切换。
 * 全屏 = 无边框窗口盖住主显示器；4.8 起进入全屏会顺便把后缓冲重建到 2x/3x 真高分辨率，
 * 逻辑坐标仍然固定 1120x700，所以战场坐标、UI 位置、准星全都不用改；
 * 鼠标在 input_poll 里按比例换算回来 */
static void fullscreen_set(int on)
{
    RECT rc;

    if (!g_hwnd) return;
    on = on ? 1 : 0;
    if (on == g_fullscreen) return;

#ifdef SELFTEST
    /* 自检不去动真窗口，只验证状态切换和坐标换算逻辑 */
    g_fullscreen = on;
    g_rsW = on ? 1920 : WIN_W;
    g_rsH = on ? 1080 : WIN_H;
    return;
#endif

    if (on) {
        LONG_PTR st = GetWindowLongPtrA(g_hwnd, GWL_STYLE);
        if (!(st & WS_POPUP)) GetWindowRect(g_hwnd, &g_winRect);   /* 记下窗口态位置大小 */
        SetWindowLongPtrA(g_hwnd, GWL_STYLE, (LONG_PTR)(WS_POPUP | WS_VISIBLE));
        SetWindowPos(g_hwnd, HWND_TOPMOST, 0, 0,
                     GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        g_fullscreen = 1;
    } else {
        SetWindowLongPtrA(g_hwnd, GWL_STYLE,
                          (LONG_PTR)(WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_VISIBLE));
        SetWindowPos(g_hwnd, HWND_NOTOPMOST,
                     g_winRect.left, g_winRect.top,
                     g_winRect.right - g_winRect.left, g_winRect.bottom - g_winRect.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        g_fullscreen = 0;
    }

    GetClientRect(g_hwnd, &rc);
    g_rsW = rc.right - rc.left;
    g_rsH = rc.bottom - rc.top;
    render_apply();                    /* 4.8：按新的客户区大小重建高分辨率后缓冲 */
    InvalidateRect(g_hwnd, NULL, FALSE);
}

/* =========================== 3. 平台层：输入 ============================= */

static unsigned char g_key[256];
static unsigned char g_keyPrev[256];
static int g_mouseX, g_mouseY;
static int g_mouseDown, g_mousePrev;

/* 4.7：把客户区像素坐标换算成 1120x700 逻辑坐标（全屏时客户区比逻辑画面大） */
static void mouse_to_logic(int px, int py, int *ox, int *oy)
{
    int x = px, y = py;
    if (g_rsW > 0 && g_rsH > 0) {
        x = (int)((float)px * (float)WIN_W / (float)g_rsW);
        y = (int)((float)py * (float)WIN_H / (float)g_rsH);
    }
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > WIN_W - 1) x = WIN_W - 1;
    if (y > WIN_H - 1) y = WIN_H - 1;
    *ox = x;
    *oy = y;
}

static UNUSED_FN void input_poll(void)
{
    int k;
    POINT p;
    memcpy(g_keyPrev, g_key, sizeof(g_key));
    for (k = 0; k < 256; k++)
        g_key[k] = (unsigned char)((GetAsyncKeyState(k) & 0x8000) ? 1 : 0);

    if (GetCursorPos(&p) && g_hwnd) {
        ScreenToClient(g_hwnd, &p);
        mouse_to_logic(p.x, p.y, &g_mouseX, &g_mouseY);
    }

    g_mousePrev = g_mouseDown;
    g_mouseDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) ? 1 : 0;
}

static int key_down(int vk)
{
    if (vk < 0 || vk > 255) return 0;
    return g_key[vk] != 0;
}

static int key_pressed(int vk)
{
    if (vk < 0 || vk > 255) return 0;
    return g_key[vk] && !g_keyPrev[vk];
}

static int mouse_pressed(void) { return g_mouseDown && !g_mousePrev; }

/* =========================== 4. 平台层：计时 ============================= */

static double g_qpcFreqInv;

static UNUSED_FN double now_sec(void)
{
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * g_qpcFreqInv;
}

/* =========================== 5. 渲染层：图元 ============================= */

/* 摄像机：世界坐标减去它，就是屏幕坐标 */
static float g_camX, g_camY;
static float g_time;                 /* 游戏内累计时间，驱动水波/树摆 */

#define TO_SX(wx)  ((float)((wx) - g_camX))
#define TO_SY(wy)  ((float)((wy) - g_camY))

/* ---- 4.8 图元层：坐标一律收“逻辑坐标”，内部按 g_rsScale 放大到真高分辨率画布。
 * 直线 / 椭圆 / 多边形改成在设备像素空间采样，所以 2x 不只是把方块放大，
 * 斜线和圆弧会多出真实细节（原来的楼梯边变成更细的台阶）。 ---- */

static inline void dpx(int dx, int dy, unsigned c)
{
    if ((unsigned)dx < (unsigned)g_fbW && (unsigned)dy < (unsigned)g_fbH)
        g_fb[dy * g_fbW + dx] = c;
}

/* 逻辑像素 -> 在高分辨率画布上盖一个 s*s 的实心块 */
static inline void pblock(int x, int y, unsigned c)
{
    int x0, x1, y0, y1, iy, ix;
    if ((unsigned)x >= (unsigned)WIN_W || (unsigned)y >= (unsigned)WIN_H) return;
    if (g_rsScale == 1) { g_fb[y * g_fbW + x] = c; return; }
    x0 = x * g_rsScale; y0 = y * g_rsScale;
    x1 = x0 + g_rsScale; y1 = y0 + g_rsScale;
    if (x1 > g_fbW) x1 = g_fbW;
    if (y1 > g_fbH) y1 = g_fbH;
    for (iy = y0; iy < y1; iy++) {
        unsigned *row = g_fb + iy * g_fbW;
        for (ix = x0; ix < x1; ix++) row[ix] = c;
    }
}

static inline void px(int x, int y, unsigned c) { pblock(x, y, c); }

static void clear(unsigned c)
{
    int row = g_fbW, y;
    unsigned *base = g_fb;
    if (row <= 0) return;
    for (y = 0; y < row; y++) base[y] = c;               /* 先填首行 */
    for (y = 1; y < g_fbH; y++) memcpy(base + y * row, base, (size_t)row * 4);
}

static void fill_rect(int x, int y, int w, int h, unsigned c)
{
    int x0, y0, x1, y1, iy, ix;
    if (w <= 0 || h <= 0) return;
    x0 = RS(x); y0 = RS(y); x1 = RS(x + w); y1 = RS(y + h);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > g_fbW) x1 = g_fbW;
    if (y1 > g_fbH) y1 = g_fbH;
    for (iy = y0; iy < y1; iy++) {
        unsigned *row = g_fb + iy * g_fbW;
        for (ix = x0; ix < x1; ix++) row[ix] = c;
    }
}

static void rect_outline(int x, int y, int w, int h, unsigned c)
{
    int t = (g_rsScale > 1) ? g_rsScale : 1;   /* 边框线宽跟着分辨率一起加粗 */
    fill_rect(x, y, w, t, c);
    fill_rect(x, y + h - t, w, t, c);
    fill_rect(x, y, t, h, c);
    fill_rect(x + w - t, y, t, h, c);
}

/* 设备空间走线：每走 1 个设备像素盖一个 s*s 块 —— 斜线比原来细腻得多 */
static void line(int x0, int y0, int x1, int y1, unsigned c)
{
    float ax = RSF(x0), ay = RSF(y0), bx = RSF(x1), by = RSF(y1);
    float ddx = bx - ax, ddy = by - ay;
    float t;
    int n;

    if (g_rsScale == 1) {
        int dx = abs((int)ddx), sx = x0 < x1 ? 1 : -1;
        int dy = -abs((int)ddy), sy = y0 < y1 ? 1 : -1;
        int err = dx + dy, ix = x0, iy = y0;
        for (;;) {
            pblock(ix, iy, c);
            if (ix == x1 && iy == y1) break;
            {
                int e2 = err << 1;
                if (e2 >= dy) { err += dy; ix += sx; }
                if (e2 <= dx) { err += dx; iy += sy; }
            }
        }
        return;
    }

    n = (int)(fabsf(ddx) > fabsf(ddy) ? fabsf(ddx) : fabsf(ddy));
    if (n < 1) n = 1;
    if (n > 24000) n = 24000;
    for (t = 0.0f; t <= (float)n; t += 1.0f) {
        float u = t / (float)n;
        dpx((int)(ax + ddx * u + 0.5f), (int)(ay + ddy * u + 0.5f), c);
    }
}

static void line_f(float x0, float y0, float x1, float y1, unsigned c)
{
    line((int)(x0 + 0.5f), (int)(y0 + 0.5f), (int)(x1 + 0.5f), (int)(y1 + 0.5f), c);
}

/* 屏幕坐标下的实心椭圆（设备空间扫描） */
static void fill_ellipse(float cx, float cy, float rx, float ry, unsigned c)
{
    int dy0, dy1, dy;
    float dcx, dcy, drx, dry;
    if (rx <= 0.0f || ry <= 0.0f) return;
    dcx = RSF(cx); dcy = RSF(cy); drx = RSF(rx); dry = RSF(ry);
    dy0 = (int)(dcy - dry);
    dy1 = (int)(dcy + dry) + 1;
    if (dy0 < 0) dy0 = 0;
    if (dy1 > g_fbH) dy1 = g_fbH;
    for (dy = dy0; dy < dy1; dy++) {
        float dyy = ((float)dy + 0.5f - dcy) / dry;
        float d = 1.0f - dyy * dyy;
        if (d <= 0.0f) continue;
        {
            float dx = drx * sqrtf(d);
            int xa = (int)(dcx - dx), xb = (int)(dcx + dx), xx;
            if (xb < 0 || xa >= g_fbW) continue;
            if (xa < 0) xa = 0;
            if (xb > g_fbW - 1) xb = g_fbW - 1;
            {
                unsigned *row = g_fb + dy * g_fbW;
                for (xx = xa; xx <= xb; xx++) row[xx] = c;
            }
        }
    }
}

static void fill_circle(float cx, float cy, float r, unsigned c)
{
    fill_ellipse(cx, cy, r, r, c);
}

/* 半透明混合（高分辨率下整块一起混，不会出现半个像素的接缝） */
static void dblend(int dx, int dy, unsigned c, float a)
{
    unsigned d, dr, dg, db, sr, sg, sb;
    if ((unsigned)dx >= (unsigned)g_fbW || (unsigned)dy >= (unsigned)g_fbH) return;
    d  = g_fb[dy * g_fbW + dx];
    dr = (d >> 16) & 0xFF; dg = (d >> 8) & 0xFF; db = d & 0xFF;
    sr = (c >> 16) & 0xFF; sg = (c >> 8) & 0xFF; sb = c & 0xFF;
    g_fb[dy * g_fbW + dx] = RGB32((unsigned)lerpf((float)dr, (float)sr, a),
                                  (unsigned)lerpf((float)dg, (float)sg, a),
                                  (unsigned)lerpf((float)db, (float)sb, a));
}

static void blend_px(int x, int y, unsigned c, float a)
{
    int x0, x1, y0, y1, ix, iy;
    if (a <= 0.0f) return;
    if ((unsigned)x >= (unsigned)WIN_W || (unsigned)y >= (unsigned)WIN_H) return;
    if (a >= 1.0f) { pblock(x, y, c); return; }
    if (g_rsScale == 1) { dblend(x, y, c, a); return; }
    x0 = x * g_rsScale; y0 = y * g_rsScale;
    x1 = x0 + g_rsScale; y1 = y0 + g_rsScale;
    if (x1 > g_fbW) x1 = g_fbW;
    if (y1 > g_fbH) y1 = g_fbH;
    for (iy = y0; iy < y1; iy++)
        for (ix = x0; ix < x1; ix++) dblend(ix, iy, c, a);
}

static void fill_ellipse_blend(float cx, float cy, float rx, float ry, unsigned c, float a)
{
    int dy0, dy1, dy;
    float dcx, dcy, drx, dry;
    if (rx <= 0.0f || ry <= 0.0f || a <= 0.0f) return;
    dcx = RSF(cx); dcy = RSF(cy); drx = RSF(rx); dry = RSF(ry);
    dy0 = (int)(dcy - dry);
    dy1 = (int)(dcy + dry) + 1;
    if (dy0 < 0) dy0 = 0;
    if (dy1 > g_fbH) dy1 = g_fbH;
    for (dy = dy0; dy < dy1; dy++) {
        float dyy = ((float)dy + 0.5f - dcy) / dry;
        float d = 1.0f - dyy * dyy;
        if (d <= 0.0f) continue;
        {
            float dx = drx * sqrtf(d);
            int xa = (int)(dcx - dx), xb = (int)(dcx + dx), xx;
            for (xx = xa; xx <= xb; xx++) dblend(xx, dy, c, a);
        }
    }
}

/* 任意多边形填充（扫描线 + 奇偶规则），最多 16 个顶点，屏幕坐标。
 * 4.8：顶点先放大到设备像素，再按设备行扫描 —— 高分辨率下斜边不会变成锯齿块 */
static void poly_fill(const float *xs, const float *ys, int n, unsigned c)
{
    float ix[16], vx[16], vy[16];
    float ymin, ymax;
    int i, y, y0, y1;

    if (n < 3 || n > 16) return;

    for (i = 0; i < n; i++) { vx[i] = xs[i] * (float)g_rsScale; vy[i] = ys[i] * (float)g_rsScale; }

    ymin = ymax = vy[0];
    for (i = 1; i < n; i++) {
        if (vy[i] < ymin) ymin = vy[i];
        if (vy[i] > ymax) ymax = vy[i];
    }
    y0 = (int)ceilf(ymin);
    y1 = (int)floorf(ymax);
    if (y0 < 0) y0 = 0;
    if (y1 > g_fbH - 1) y1 = g_fbH - 1;

    for (y = y0; y <= y1; y++) {
        float sy = (float)y + 0.5f;
        int m = 0, a, b;
        for (i = 0; i < n; i++) {
            int j = (i + 1) % n;
            float ya = vy[i], yb = vy[j];
            if ((ya <= sy && yb > sy) || (yb <= sy && ya > sy)) {
                float t = (sy - ya) / (yb - ya);
                if (m < 16) ix[m++] = vx[i] + (vx[j] - vx[i]) * t;
            }
        }
        for (a = 1; a < m; a++) {
            float v = ix[a];
            b = a - 1;
            while (b >= 0 && ix[b] > v) { ix[b + 1] = ix[b]; b--; }
            ix[b + 1] = v;
        }
        for (a = 0; a + 1 < m; a += 2) {
            int xa = (int)ceilf(ix[a] - 0.5f);
            int xb = (int)floorf(ix[a + 1] - 0.5f);
            if (xb < 0 || xa >= g_fbW) continue;
            if (xa < 0) xa = 0;
            if (xb > g_fbW - 1) xb = g_fbW - 1;
            {
                unsigned *row = g_fb + y * g_fbW;
                for (b = xa; b <= xb; b++) row[b] = c;
            }
        }
    }
}


/* 屏幕坐标下的粗线（坦克这种已经在屏幕空间算好的图形用它，别再用 wline，
 * 否则会再减一次摄像机偏移，整根炮管被画到屏幕外面去……这个坑踩过一次） */
static void sline(float x0, float y0, float x1, float y1, float w, unsigned c)
{
    float dx = x1 - x0, dy = y1 - y0;
    float len = lenf(dx, dy);
    float nx, ny;
    float pxs[4], pys[4];

    if (len < 0.0001f) { fill_circle(x0, y0, w * 0.5f, c); return; }
    nx = -dy / len * (w * 0.5f);
    ny =  dx / len * (w * 0.5f);

    pxs[0] = x0 + nx; pys[0] = y0 + ny;
    pxs[1] = x1 + nx; pys[1] = y1 + ny;
    pxs[2] = x1 - nx; pys[2] = y1 - ny;
    pxs[3] = x0 - nx; pys[3] = y0 - ny;
    poly_fill(pxs, pys, 4, c);
}

/* 文字：走 GDI 画进同一块 DIB。字体本身已经按倍率创建，坐标在这里放大 */
static void draw_text(int x, int y, const char *s, unsigned c, int big)
{
    if (!g_memDC) return;
    SelectObject(g_memDC, big ? g_fontBig : (big < 0 ? g_fontTiny : g_fontSmall));
    SetTextColor(g_memDC, RGB((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF));
    TextOutA(g_memDC, x * g_rsScale, y * g_rsScale, s, (int)strlen(s));
}

/* 宽字符文字（中文菜单用）：big > 0 大字，big == 0 中字，big < 0 小字 */
static void draw_text_w(int x, int y, const wchar_t *s, unsigned c, int big)
{
    if (!g_memDC) return;
    SelectObject(g_memDC, big > 0 ? g_fontCNBig : (big == 0 ? g_fontCNMed : g_fontCNSmall));
    SetTextColor(g_memDC, RGB((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF));
    TextOutW(g_memDC, x * g_rsScale, y * g_rsScale, s, (int)wcslen(s));
}

/* 宽字符文字居中版：cx 是文字的水平中心（sz.cx 已经是设备像素宽） */
static void draw_text_w_c(int cx, int y, const wchar_t *s, unsigned c, int big)
{
    SIZE sz;
    if (!g_memDC) return;
    SelectObject(g_memDC, big > 0 ? g_fontCNBig : (big == 0 ? g_fontCNMed : g_fontCNSmall));
    SetTextColor(g_memDC, RGB((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF));
    if (GetTextExtentPoint32W(g_memDC, s, (int)wcslen(s), &sz))
        TextOutW(g_memDC, cx * g_rsScale - sz.cx / 2, y * g_rsScale, s, (int)wcslen(s));
}

/* 英文文字居中版：cx 是文字的水平中心 */
static void draw_text_c(int cx, int y, const char *s, unsigned c, int big)
{
    SIZE sz;
    if (!g_memDC) return;
    SelectObject(g_memDC, big ? g_fontBig : (big < 0 ? g_fontTiny : g_fontSmall));
    SetTextColor(g_memDC, RGB((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF));
    if (GetTextExtentPoint32A(g_memDC, s, (int)strlen(s), &sz))
        TextOutA(g_memDC, cx * g_rsScale - sz.cx / 2, y * g_rsScale, s, (int)strlen(s));
}

/* =========================== 6. 实体系统 ================================= */

typedef struct Entity Entity;
typedef void (*UpdateFn)(Entity *e, float dt);

enum { T_NONE = 0, T_PLAYER, T_BULLET, T_TANK, T_PLANE };

/* ---- 模块化损伤：每辆坦克有 5 个独立模块 ---- */
enum {
    MOD_ENGINE = 0,   /* 发动机：坏了 → 速度掉到 45% */
    MOD_TRACKS,       /* 履带：   坏了 → 速度掉到 40% */
    MOD_GUN,          /* 火炮：   坏了 → 打不出炮弹 */
    MOD_TURRET,       /* 炮塔座圈：坏了 → 炮塔转得极慢 */
    MOD_AMMO,         /* 弹药架： 耐久归零 → 殉爆，整辆车直接炸掉 */
    MOD_COUNT
};

#define MOD_REPAIR_TIME  7.0f      /* 非弹药架模块被打坏后，野地抢修时间（秒） */
#define MOD_DMG_FACTOR   1.6f      /* 一发炮弹打模块的耐久 = 对车体伤害 × 1.6 */
#define MAX_ENEMIES      2         /* 场上同时最多 2 辆敌方坦克，打死一辆才补一辆 */
#define MAX_ALLIES       5         /* 4.9：AI 队友上限（匹配 5v5 时每队 5 辆） */
#define ALLY_RESPAWN_TIME 12.0f    /* AI 队友阵亡后多少秒重新归队 */
#define ENEMY_RESPAWN_DELAY 3.6f   /* 4.5 慢节奏：打死一辆敌车后要等这么久才补刷下一辆 */

/* ---- 4.9 匹配模式 ---- */
#define MATCH_QUEUE_SEC   180.0f   /* 排队超过 180 秒没匹配上 -> 自动进单机 */
#define MATCH_FAKE_SEC    3.0f     /* 本地模拟：3 秒后用 AI 填满对局（无真人匹配服务器） */
enum { MATCH_RULE_ANNIHIL = 0, MATCH_RULE_RESPAWN = 1 };
#define MENU_MATCH        7         /* 匹配模式界面：战前选择 + 排队 */

struct Entity {
    int       active;
    int       type;
    float     x, y;
    float     vx, vy;
    float     r;
    float     life;
    float     cooldown;
    int       hp;
    int       maxHp;
    unsigned  color;
    UpdateFn  update;

    int       team;          /* 0 = 玩家，1 = 敌方 */
    int       pid;           /* 玩家编号：0 = P1，1 = P2（敌人不用） */
    int       spec;          /* 坦克型号 0..4 */
    float     damage;
    float     hurt;
    float     aim;           /* 炮塔朝向 */
    float     heading;       /* 车体朝向 */
    float     strafe;
    float     muzzle;        /* 炮口火光剩余时间 */
    float     smokeAcc;      /* 冒烟累计器 */
    float     dustAcc;       /* 扬尘累计器 */
    float     engSmokeAcc;   /* 发动机损坏后冒黑烟的累计器 */
    float     blockT;        /* 被墙挡住的剩余"沿墙滑"时间 */

    /* ---- 飞机 / 子弹附加字段 ---- */
    float     throttle;      /* 飞机油门 0..1 */
    float     bank;          /* 飞机转弯倾斜（画机翼用） */
    float     dmgAir;        /* 子弹对飞机的伤害（0 = 用 damage；防空车很高） */
    float     vsGround;      /* 子弹对地面目标的伤害倍率（0 = 1；飞机对地减弱/IL-2 加强） */
    float     aiLife;        /* 敌机没有目标时的剩余留场时间 */
    int       gunSide;       /* 机翼机枪左右交替 */
    int       flak;          /* 1 = 高射炮弹：寿命到了在空中炸开 */
    int       heavy;         /* 1 = CM25 反坦克导弹：命中大爆炸 */
    int       airShot;       /* 1 = 天上飞的子弹/火箭：从树、楼房、水面上方飞过，不被地面挡住 */
    int       bomb;          /* 1 = 航空炸弹：引信烧完落地范围爆炸 */
    int       rocket;        /* 1 = 航空火箭弹：命中大爆炸 + 范围伤害 */
    float     fuse;          /* 炸弹引信倒计时 */
    float     bombCd;        /* 投弹冷却（飞机用） */
    float     rocketCd;      /* 火箭弹冷却（飞机用） */
    int       aiState;       /* 敌机 AI 状态：0 巡逻/追击  1 脱离/攻击航线 */
    float     auxCd;         /* 敌机 AI 计时（脱离时间 / 下次攻击倒计时） */
    /* ---- 4.4：物理 / CM25 制导导弹 ---- */
    int       missile;       /* 1 = CM25 有线制导反坦克导弹（会拐弯追准星 / 追玩家） */
    float     turnRate;      /* 导弹每秒最多能拐多少弧度 */
    float     thrust;        /* 导弹发动机推力（px/s^2） */
    float     maxSpeed;      /* 导弹油门全开的最高速度 */
    int       mpid;          /* 导弹是谁打的（玩家编号，用来读他的准星） */
    float     odo;           /* 履带里程：驱动履带齿、负重轮转动动画 */
    /* ---- 4.5：弹种 / 跳弹 / AI 队友 ---- */
    int       ammo;          /* 炮弹弹种：AMMO_AP / AMMO_HEAT / AMMO_HE（子弹用） */
    int       shell;         /* 1 = 坦克炮打出的炮弹（走跳弹判定和弹种溅射） */
    int       rico;          /* 这颗炮弹已经跳弹几次（最多 2 次） */
    int       ally;          /* 1 = AI 队友（team 也是 0，但由 AI 控制、蓝色涂装） */

    /* ---- 模块化损伤 ---- */
    float     modHp[MOD_COUNT];      /* 每个模块的剩余耐久 */
    float     modMax[MOD_COUNT];     /* 每个模块的最大耐久 */
    float     modHurt[MOD_COUNT];    /* 该模块刚挨打的闪白计时 */
    float     repairT[MOD_COUNT];    /* 损坏后的抢修倒计时 */
    float     noticeT;               /* 头顶提示文字剩余时间 */
    char      notice[32];            /* 头顶提示文字（模块受损/殉爆/抢修） */
    unsigned  noticeCol;
};

static Entity g_ent[MAX_ENTITIES];
static int    g_entCount;

static void ents_clear(void)
{
    memset(g_ent, 0, sizeof(g_ent));
    g_entCount = 0;
}

static Entity *spawn(int type)
{
    int i;
    for (i = 0; i < MAX_ENTITIES; i++) {
        if (!g_ent[i].active) {
            Entity *e = &g_ent[i];
            memset(e, 0, sizeof(*e));
            e->active = 1;
            e->type   = type;
            e->life   = 1e9f;
            g_entCount++;
            return e;
        }
    }
    return NULL;
}

static void kill(Entity *e)
{
    if (e && e->active) {
        e->active = 0;
        g_entCount--;
    }
}

/* =========================== 7. 粒子系统 ================================= */

typedef struct {
    int      active;
    float    x, y, vx, vy;
    float    life, maxLife;
    float    size;
    float    gravity;
    unsigned color;
} Particle;

static Particle g_par[MAX_PARTICLES];

static void par_clear(void) { memset(g_par, 0, sizeof(g_par)); }

static void par_spawn_g(float x, float y, float vx, float vy,
                        float life, float size, unsigned color, float gravity)
{
    int i;
    for (i = 0; i < MAX_PARTICLES; i++) {
        if (!g_par[i].active) {
            Particle *p = &g_par[i];
            p->active  = 1;
            p->x = x; p->y = y;
            p->vx = vx; p->vy = vy;
            p->life = p->maxLife = life;
            p->size = size;
            p->gravity = gravity;
            p->color = color;
            return;
        }
    }
}

static void par_spawn(float x, float y, float vx, float vy,
                      float life, float size, unsigned color)
{
    par_spawn_g(x, y, vx, vy, life, size, color, 260.0f);
}

static void burst(float x, float y, int n, unsigned color, float speed)
{
    int i;
    for (i = 0; i < n; i++) {
        float a = randf_range(0.0f, 2.0f * PI_F);
        float s = randf_range(speed * 0.25f, speed);
        par_spawn(x, y, cosf(a) * s, sinf(a) * s,
                  randf_range(0.25f, 0.8f), randf_range(1.5f, 3.6f), color);
    }
}

static void par_update(float dt)
{
    int i;
    for (i = 0; i < MAX_PARTICLES; i++) {
        Particle *p = &g_par[i];
        if (!p->active) continue;
        p->life -= dt;
        if (p->life <= 0.0f) { p->active = 0; continue; }
        p->vy += p->gravity * dt;
        p->vx *= (1.0f - 1.6f * dt);
        p->vy *= (1.0f - 1.6f * dt);
        p->x  += p->vx * dt;
        p->y  += p->vy * dt;
    }
}

/* ---------- 7.1 冲击波光环 + 飘字（4.1 特效） ---------- */

typedef struct {
    int      active;
    float    x, y;
    float    r0, r1;          /* 起始半径 → 结束半径 */
    float    life, maxLife;
    float    width;           /* 光环厚度（像素） */
    unsigned color;
} Ring;

static Ring g_ring[MAX_RINGS];

static void ring_clear(void) { memset(g_ring, 0, sizeof(g_ring)); }

static void ring_spawn(float x, float y, float r0, float r1, float life, unsigned color, float width)
{
    int i, slot = -1;
    for (i = 0; i < MAX_RINGS; i++) if (!g_ring[i].active) { slot = i; break; }
    if (slot < 0) {
        float best = 1e9f;
        slot = 0;
        for (i = 0; i < MAX_RINGS; i++)
            if (g_ring[i].life < best) { best = g_ring[i].life; slot = i; }
    }
    g_ring[slot].active  = 1;
    g_ring[slot].x = x; g_ring[slot].y = y;
    g_ring[slot].r0 = r0; g_ring[slot].r1 = r1;
    g_ring[slot].life = g_ring[slot].maxLife = life;
    g_ring[slot].width = width;
    g_ring[slot].color = color;
}

static void ring_update(float dt)
{
    int i;
    for (i = 0; i < MAX_RINGS; i++) {
        if (!g_ring[i].active) continue;
        g_ring[i].life -= dt;
        if (g_ring[i].life <= 0.0f) g_ring[i].active = 0;
    }
}

typedef struct {
    int      active;
    float    x, y;
    float    life, maxLife;
    unsigned color;
    int      big;
    char     text[24];
} FloatText;

static FloatText g_flt[MAX_FLOATS];

static void float_clear(void) { memset(g_flt, 0, sizeof(g_flt)); }

static void float_text_spawn(float x, float y, unsigned color, int big, const char *fmt, ...)
{
    int i, slot = -1;
    va_list ap;
    for (i = 0; i < MAX_FLOATS; i++) if (!g_flt[i].active) { slot = i; break; }
    if (slot < 0) {
        float best = 1e9f;
        slot = 0;
        for (i = 0; i < MAX_FLOATS; i++)
            if (g_flt[i].life < best) { best = g_flt[i].life; slot = i; }
    }
    g_flt[slot].active = 1;
    g_flt[slot].x = x; g_flt[slot].y = y;
    g_flt[slot].life = g_flt[slot].maxLife = big ? 0.95f : 0.6f;
    g_flt[slot].color = color;
    g_flt[slot].big = big;
    va_start(ap, fmt);
    vsnprintf(g_flt[slot].text, sizeof(g_flt[slot].text), fmt, ap);
    va_end(ap);
}

static void float_update(float dt)
{
    int i;
    for (i = 0; i < MAX_FLOATS; i++) {
        FloatText *f = &g_flt[i];
        if (!f->active) continue;
        f->life -= dt;
        f->y -= 34.0f * dt;            /* 往上飘 */
        if (f->life <= 0.0f) f->active = 0;
    }
}

/* =========================== 8. 地图数据 ================================= */

enum { K_BUILDING = 0, K_TREE, K_ROCK, K_WATER, K_SANDBAG };

typedef struct { float x, y, w, h; int kind; } Wall;
typedef struct { float x, y, w, h; } RectF;
typedef struct { float x, y, r; unsigned col; } Patch;

typedef struct {
    const char *name;
    float       worldW, worldH;
    unsigned    floorCol;
    unsigned    wallFill, wallEdge;
    unsigned    roadCol, roadLine;
    unsigned    waterCol;
    float       spawnX, spawnY;
    int         treeCount;          /* 程序生成的树的数量 */
    int         rockCount;
    int         wallCount;
    Wall        walls[MAX_WALLS];
    int         roadCount;
    RectF       roads[12];
    int         waterCount;
    RectF       waters[4];
    int         patchCount;
    Patch       patches[36];
    float       spawnMaxX;      /* 敌人只在这条竖线左侧刷（0 = 不限制），地图3用它避免隔着河出生 */
} Level;

/* ---- 地图 1：旷野（草地 + 土路 + 零星石头） ---- */
static const Level g_levels[] = {
{
    "OPEN FIELD", 2600.0f, 1800.0f,
    RGB32(29, 46, 30), RGB32(96, 78, 52), RGB32(140, 118, 84),
    RGB32(72, 64, 46), RGB32(158, 146, 108),
    RGB32(34, 62, 92),
    1300.0f, 900.0f, 46, 10,
    8,
    {
        {  320.0f,  260.0f, 180.0f, 120.0f, K_BUILDING },
        { 1900.0f,  300.0f, 220.0f, 120.0f, K_BUILDING },
        {  760.0f,  980.0f, 200.0f, 130.0f, K_BUILDING },
        { 2140.0f, 1180.0f, 180.0f, 160.0f, K_BUILDING },
        { 1180.0f,  420.0f,  90.0f, 260.0f, K_BUILDING },
        {  430.0f, 1380.0f, 240.0f, 110.0f, K_BUILDING },
        { 1620.0f, 1500.0f, 200.0f, 120.0f, K_BUILDING },
        {  980.0f,  760.0f,  70.0f,  70.0f, K_SANDBAG },
    },
    5,
    {
        {    0.0f,  860.0f, 2600.0f, 96.0f },
        { 1240.0f,    0.0f,  110.0f, 1800.0f },
        {  300.0f,  120.0f,   90.0f, 700.0f },
        { 2000.0f,  900.0f,  90.0f, 800.0f },
        {  700.0f, 1600.0f, 1200.0f, 80.0f },
    },
    1,
    { { 1780.0f, 620.0f, 420.0f, 250.0f } },
    14,
    {
        {  520.0f,  560.0f, 150.0f, RGB32(38, 58, 36) },
        {  940.0f, 1240.0f, 180.0f, RGB32(38, 58, 36) },
        { 1560.0f,  680.0f, 200.0f, RGB32(36, 56, 34) },
        { 2100.0f,  520.0f, 160.0f, RGB32(44, 60, 34) },
        {  300.0f, 1080.0f, 140.0f, RGB32(44, 60, 34) },
        { 1180.0f, 1520.0f, 170.0f, RGB32(38, 58, 36) },
        { 1860.0f, 1420.0f, 190.0f, RGB32(36, 56, 34) },
        {  660.0f,  260.0f, 130.0f, RGB32(50, 66, 38) },
        { 2300.0f, 1000.0f, 150.0f, RGB32(50, 66, 38) },
        {  120.0f,  420.0f, 120.0f, RGB32(48, 62, 36) },
        {  880.0f, 1720.0f, 160.0f, RGB32(48, 62, 36) },
        { 1460.0f, 1000.0f, 140.0f, RGB32(34, 52, 32) },
        { 2340.0f,  240.0f, 130.0f, RGB32(34, 52, 32) },
        {  400.0f,  760.0f, 110.0f, RGB32(56, 68, 40) },
    },
    0.0f
},
/* ---- 地图 2：城市（沥青路 + 成片楼） ---- */
{
    "URBAN", 2600.0f, 1800.0f,
    RGB32(42, 44, 50), RGB32(70, 74, 86), RGB32(120, 126, 142),
    RGB32(34, 35, 40), RGB32(150, 152, 160),
    RGB32(30, 48, 70),
    200.0f, 200.0f, 4, 2,
    26,
    {
        /* 第一排街区 */
        {  120.0f,  120.0f, 260.0f, 150.0f, K_BUILDING },
        {  470.0f,  120.0f, 200.0f, 150.0f, K_BUILDING },
        {  760.0f,  120.0f, 260.0f, 150.0f, K_BUILDING },
        { 1120.0f,  120.0f, 180.0f, 150.0f, K_BUILDING },
        { 1420.0f,  120.0f, 260.0f, 150.0f, K_BUILDING },
        { 1780.0f,  120.0f, 200.0f, 150.0f, K_BUILDING },
        { 2080.0f,  120.0f, 320.0f, 150.0f, K_BUILDING },
        /* 第二排 */
        {  120.0f,  470.0f, 200.0f, 200.0f, K_BUILDING },
        {  400.0f,  470.0f, 160.0f, 130.0f, K_BUILDING },
        {  700.0f,  500.0f, 220.0f, 180.0f, K_BUILDING },
        { 1060.0f,  440.0f, 180.0f, 240.0f, K_BUILDING },
        { 1360.0f,  500.0f, 200.0f, 160.0f, K_BUILDING },
        { 1700.0f,  460.0f, 170.0f, 210.0f, K_BUILDING },
        { 1980.0f,  500.0f, 240.0f, 170.0f, K_BUILDING },
        { 2320.0f,  460.0f, 160.0f, 220.0f, K_BUILDING },
        /* 第三排 */
        {  200.0f,  880.0f, 240.0f, 150.0f, K_BUILDING },
        {  560.0f,  860.0f, 180.0f, 160.0f, K_BUILDING },
        {  880.0f,  900.0f, 200.0f, 140.0f, K_BUILDING },
        { 1220.0f,  860.0f, 200.0f, 170.0f, K_BUILDING },
        { 1580.0f,  900.0f, 230.0f, 150.0f, K_BUILDING },
        { 1960.0f,  860.0f, 190.0f, 170.0f, K_BUILDING },
        { 2260.0f,  900.0f, 220.0f, 140.0f, K_BUILDING },
        /* 第四排 */
        {  300.0f, 1260.0f, 300.0f, 200.0f, K_BUILDING },
        {  760.0f, 1280.0f, 220.0f, 180.0f, K_BUILDING },
        { 1180.0f, 1240.0f, 260.0f, 220.0f, K_BUILDING },
        { 1640.0f, 1280.0f, 200.0f, 180.0f, K_BUILDING },
        { 2040.0f, 1240.0f, 320.0f, 220.0f, K_BUILDING },
    },
    4,
    {
        {    0.0f,  330.0f, 2600.0f, 110.0f },
        {    0.0f,  730.0f, 2600.0f, 120.0f },
        {    0.0f, 1130.0f, 2600.0f, 100.0f },
        {    0.0f, 1560.0f, 2600.0f, 110.0f },
    },
    0, { { 0, 0, 0, 0 } },
    10,
    {
        {  900.0f,  600.0f, 120.0f, RGB32(52, 54, 60) },
        { 1600.0f, 1050.0f, 130.0f, RGB32(52, 54, 60) },
        {  500.0f, 1120.0f, 110.0f, RGB32(50, 52, 58) },
        { 2100.0f,  600.0f, 140.0f, RGB32(50, 52, 58) },
        {  300.0f,  980.0f, 100.0f, RGB32(56, 58, 64) },
        { 1300.0f, 1600.0f, 120.0f, RGB32(56, 58, 64) },
        { 2300.0f, 1500.0f, 110.0f, RGB32(48, 50, 56) },
        {  120.0f, 1680.0f, 120.0f, RGB32(48, 50, 56) },
        { 1100.0f,  950.0f, 100.0f, RGB32(56, 58, 64) },
        { 1850.0f, 1650.0f, 110.0f, RGB32(52, 54, 60) },
    },
    0.0f
},
/* ---- 地图 3：河谷（新增，密林 + 河 + 两座桥） ---- */
{
    "RIVER VALLEY", 2600.0f, 1800.0f,
    RGB32(24, 40, 28), RGB32(84, 74, 56), RGB32(120, 108, 82),
    RGB32(66, 60, 44), RGB32(140, 132, 104),
    RGB32(38, 78, 108),
    200.0f, 900.0f, 96, 14,
    6,
    {
        /* 河两岸的村子 */
        {  420.0f,  260.0f, 200.0f, 130.0f, K_BUILDING },
        {  760.0f,  620.0f, 170.0f, 120.0f, K_BUILDING },
        {  380.0f, 1220.0f, 220.0f, 140.0f, K_BUILDING },
        { 1880.0f,  320.0f, 200.0f, 140.0f, K_BUILDING },
        { 2080.0f,  900.0f, 180.0f, 130.0f, K_BUILDING },
        { 1960.0f, 1380.0f, 220.0f, 150.0f, K_BUILDING },
    },
    2,
    {
        {    0.0f,  960.0f, 2600.0f,  90.0f },
        {  640.0f,    0.0f,   96.0f, 1800.0f },
    },
    3,
    {
        /* 河：上下两段，中间留出两座桥的缺口 */
        { 1300.0f,    0.0f, 240.0f, 700.0f },
        { 1300.0f,  820.0f, 240.0f, 360.0f },
        { 1300.0f, 1300.0f, 240.0f, 500.0f },
    },
    12,
    {
        {  220.0f,  520.0f, 150.0f, RGB32(30, 48, 32) },
        {  600.0f,  900.0f, 160.0f, RGB32(30, 48, 32) },
        {  980.0f, 1420.0f, 150.0f, RGB32(34, 52, 34) },
        { 1700.0f,  600.0f, 170.0f, RGB32(30, 48, 32) },
        { 2100.0f, 1160.0f, 160.0f, RGB32(34, 52, 34) },
        { 1840.0f, 1520.0f, 180.0f, RGB32(30, 48, 32) },
        {  760.0f, 1600.0f, 150.0f, RGB32(34, 52, 34) },
        {  260.0f, 1560.0f, 140.0f, RGB32(30, 48, 32) },
        { 2320.0f,  560.0f, 150.0f, RGB32(34, 52, 34) },
        { 1180.0f,  300.0f, 140.0f, RGB32(34, 52, 34) },
        { 1080.0f, 1180.0f, 130.0f, RGB32(30, 48, 32) },
        { 2280.0f, 1660.0f, 150.0f, RGB32(30, 48, 32) },
    },
    1250.0f
},
/* ---- 地图 4（新增）：沙漠机场（两条跑道 + 机库 + 绿洲） ---- */
{
    "DESERT AIRBASE", 2600.0f, 1800.0f,
    RGB32(98, 82, 54), RGB32(134, 114, 78), RGB32(178, 156, 110),
    RGB32(72, 70, 66), RGB32(236, 226, 192),
    RGB32(40, 92, 116),
    320.0f, 1500.0f, 20, 28,
    17,
    {
        /* 机库和营房 */
        {  200.0f,  180.0f, 260.0f, 130.0f, K_BUILDING },
        {  560.0f,  200.0f, 180.0f, 120.0f, K_BUILDING },
        {  940.0f,  180.0f, 280.0f, 150.0f, K_BUILDING },
        { 1560.0f,  180.0f, 260.0f, 140.0f, K_BUILDING },
        { 1960.0f,  220.0f, 220.0f, 120.0f, K_BUILDING },
        {  280.0f,  860.0f, 220.0f, 150.0f, K_BUILDING },
        {  720.0f,  860.0f, 240.0f, 150.0f, K_BUILDING },
        { 1480.0f,  880.0f, 200.0f, 140.0f, K_BUILDING },
        { 1900.0f,  860.0f, 240.0f, 160.0f, K_BUILDING },
        {  360.0f, 1180.0f, 240.0f, 150.0f, K_BUILDING },
        {  820.0f, 1180.0f, 220.0f, 140.0f, K_BUILDING },
        { 1680.0f, 1180.0f, 240.0f, 150.0f, K_BUILDING },
        { 2140.0f, 1180.0f, 200.0f, 140.0f, K_BUILDING },
        /* 沙袋掩体 */
        {  620.0f,  560.0f,  80.0f,  70.0f, K_SANDBAG },
        { 1100.0f,  930.0f,  80.0f,  70.0f, K_SANDBAG },
        { 1420.0f,  560.0f,  80.0f,  70.0f, K_SANDBAG },
        { 2020.0f,  560.0f,  80.0f,  70.0f, K_SANDBAG },
    },
    4,
    {
        {  100.0f,  640.0f, 2400.0f, 140.0f },   /* 主跑道 */
        { 1220.0f,    0.0f,  110.0f, 1800.0f },  /* 纵向滑行道 */
        {    0.0f, 1500.0f, 2600.0f,  90.0f },
        {    0.0f,  360.0f, 2600.0f,  70.0f },
    },
    1,
    { { 2060.0f, 1180.0f, 300.0f, 190.0f } },
    16,
    {
        {  520.0f,  520.0f, 170.0f, RGB32(132, 112, 74) },
        { 1000.0f, 1080.0f, 190.0f, RGB32(124, 104, 68) },
        { 1620.0f,  580.0f, 200.0f, RGB32(132, 112, 74) },
        { 2180.0f,  560.0f, 160.0f, RGB32(112, 96, 64) },
        {  240.0f, 1060.0f, 150.0f, RGB32(120, 102, 68) },
        { 1200.0f, 1480.0f, 170.0f, RGB32(132, 112, 74) },
        { 1880.0f, 1440.0f, 190.0f, RGB32(124, 104, 68) },
        {  760.0f,  280.0f, 140.0f, RGB32(108, 92, 60) },
        { 2320.0f, 1020.0f, 150.0f, RGB32(112, 96, 64) },
        {  120.0f,  420.0f, 120.0f, RGB32(110, 94, 62) },
        {  900.0f, 1720.0f, 160.0f, RGB32(120, 102, 68) },
        { 1460.0f, 1000.0f, 140.0f, RGB32(136, 116, 80) },
        { 2340.0f,  240.0f, 130.0f, RGB32(108, 92, 60) },
        {  420.0f,  760.0f, 110.0f, RGB32(136, 116, 80) },
        { 1760.0f, 1320.0f, 140.0f, RGB32(124, 104, 68) },
        {  560.0f, 1360.0f, 120.0f, RGB32(112, 96, 64) },
    },
    0.0f
},
/* ---- 地图 5（新增）：雪原港口（雪地 + 港口 + 仓库 + 结冰的松林） ---- */
{
    "FROST HARBOR", 2600.0f, 1800.0f,
    RGB32(178, 190, 204), RGB32(112, 120, 134), RGB32(152, 160, 174),
    RGB32(86, 92, 104), RGB32(222, 230, 242),
    RGB32(34, 72, 110),
    380.0f, 380.0f, 46, 16,
    14,
    {
        /* 港口仓库 */
        {  180.0f,  160.0f, 260.0f, 150.0f, K_BUILDING },
        {  560.0f,  180.0f, 220.0f, 140.0f, K_BUILDING },
        { 1040.0f,  160.0f, 300.0f, 160.0f, K_BUILDING },
        { 1680.0f,  180.0f, 240.0f, 150.0f, K_BUILDING },
        { 2080.0f,  200.0f, 260.0f, 150.0f, K_BUILDING },
        {  220.0f,  720.0f, 240.0f, 160.0f, K_BUILDING },
        {  640.0f,  760.0f, 280.0f, 170.0f, K_BUILDING },
        { 1160.0f,  720.0f, 220.0f, 150.0f, K_BUILDING },
        { 1820.0f,  740.0f, 260.0f, 160.0f, K_BUILDING },
        { 2200.0f,  760.0f, 200.0f, 140.0f, K_BUILDING },
        {  360.0f, 1080.0f, 280.0f, 150.0f, K_BUILDING },
        {  900.0f, 1100.0f, 240.0f, 150.0f, K_BUILDING },
        { 1500.0f, 1080.0f, 280.0f, 160.0f, K_BUILDING },
        { 2000.0f, 1100.0f, 240.0f, 150.0f, K_BUILDING },
    },
    3,
    {
        {    0.0f,  560.0f, 2600.0f, 100.0f },
        { 1240.0f,    0.0f,  110.0f, 1420.0f },
        {    0.0f, 1220.0f, 2600.0f,  90.0f },
    },
    1,
    { { 0.0f, 1420.0f, 2600.0f, 380.0f } },   /* 港口海面 */
    16,
    {
        {  520.0f,  480.0f, 180.0f, RGB32(206, 216, 228) },
        { 1040.0f,  520.0f, 200.0f, RGB32(158, 172, 190) },
        { 1640.0f,  480.0f, 190.0f, RGB32(206, 216, 228) },
        { 2200.0f,  520.0f, 170.0f, RGB32(162, 176, 194) },
        {  240.0f, 1000.0f, 150.0f, RGB32(200, 212, 226) },
        { 1180.0f, 1000.0f, 170.0f, RGB32(206, 216, 228) },
        { 1760.0f, 1000.0f, 180.0f, RGB32(160, 174, 192) },
        {  720.0f,  380.0f, 140.0f, RGB32(152, 166, 184) },
        { 2360.0f,  900.0f, 140.0f, RGB32(200, 212, 226) },
        {  140.0f,  460.0f, 120.0f, RGB32(156, 170, 188) },
        {  860.0f, 1340.0f, 150.0f, RGB32(206, 216, 228) },
        { 1460.0f,  880.0f, 140.0f, RGB32(158, 172, 190) },
        { 2360.0f,  340.0f, 130.0f, RGB32(204, 214, 228) },
        {  420.0f,  640.0f, 110.0f, RGB32(162, 176, 194) },
        { 1900.0f, 1320.0f, 140.0f, RGB32(200, 212, 226) },
        {  620.0f, 1380.0f, 120.0f, RGB32(150, 164, 182) },
    },
    0.0f
},
/* ---- 地图 6（4.7 新增）：红岩峡谷（沙岩地 + 干河床 + 巨石掩体 + 一条盘山公路） ---- */
{
    "CANYON ROAD", 2600.0f, 1800.0f,
    RGB32(178, 128, 92), RGB32(118, 76, 56), RGB32(204, 152, 110),
    RGB32(98, 90, 82), RGB32(232, 220, 186),
    RGB32(56, 112, 122),
    250.0f, 900.0f, 40, 34,
    24,
    {
        /* 峡谷两侧的岩壁（长条石壁，把战场切成几道口子） */
        {  360.0f,   80.0f, 150.0f, 420.0f, K_ROCK },
        {  360.0f, 1300.0f, 150.0f, 420.0f, K_ROCK },
        {  880.0f,  300.0f, 420.0f, 130.0f, K_ROCK },
        {  880.0f, 1370.0f, 420.0f, 130.0f, K_ROCK },
        { 1520.0f,  240.0f, 140.0f, 380.0f, K_ROCK },
        { 1520.0f, 1180.0f, 140.0f, 380.0f, K_ROCK },
        { 2020.0f,  560.0f, 380.0f, 150.0f, K_ROCK },
        { 2020.0f, 1090.0f, 380.0f, 150.0f, K_ROCK },
        /* 散落的巨石（可以当掩体，也能挡炮弹） */
        {  620.0f,  820.0f,  90.0f,  90.0f, K_ROCK },
        {  760.0f,  660.0f,  70.0f,  70.0f, K_ROCK },
        {  700.0f, 1080.0f,  80.0f,  76.0f, K_ROCK },
        { 1180.0f,  860.0f, 110.0f,  96.0f, K_ROCK },
        { 1300.0f,  640.0f,  76.0f,  70.0f, K_ROCK },
        { 1280.0f, 1120.0f,  84.0f,  84.0f, K_ROCK },
        { 1780.0f,  820.0f, 100.0f,  90.0f, K_ROCK },
        { 1900.0f,  420.0f,  80.0f,  74.0f, K_ROCK },
        { 1900.0f, 1320.0f,  86.0f,  80.0f, K_ROCK },
        { 2280.0f,  820.0f,  96.0f,  96.0f, K_ROCK },
        { 2440.0f,  300.0f, 110.0f, 120.0f, K_ROCK },
        { 2440.0f, 1420.0f, 110.0f, 120.0f, K_ROCK },
        /* 哨站废墟 */
        { 1040.0f,  500.0f, 200.0f, 120.0f, K_BUILDING },
        { 1040.0f, 1180.0f, 200.0f, 120.0f, K_BUILDING },
    },
    3,
    {
        {    0.0f,  840.0f, 2600.0f, 130.0f },   /* 贯穿全图的盘山公路 */
        {  820.0f,    0.0f,  120.0f, 1800.0f },  /* 纵向支路 */
        { 1700.0f,    0.0f,  110.0f, 1800.0f },
    },
    2,
    {
        /* 干河床里的水潭（坦克过不去，子弹打上去溅水花） */
        {  460.0f, 1180.0f, 300.0f, 110.0f },
        { 1880.0f,  620.0f, 260.0f, 100.0f },
    },
    14,
    {
        {  520.0f,  420.0f, 190.0f, RGB32(198, 150, 108) },
        {  980.0f,  980.0f, 230.0f, RGB32(160, 112, 80) },
        { 1420.0f,  460.0f, 200.0f, RGB32(204, 158, 114) },
        { 1560.0f, 1420.0f, 210.0f, RGB32(158, 110, 78) },
        { 2160.0f,  860.0f, 240.0f, RGB32(196, 148, 106) },
        { 2320.0f,  220.0f, 170.0f, RGB32(166, 120, 86) },
        {  300.0f, 1520.0f, 180.0f, RGB32(200, 154, 112) },
        {  760.0f,  240.0f, 160.0f, RGB32(154, 108, 76) },
        { 1200.0f, 1560.0f, 190.0f, RGB32(190, 142, 100) },
        { 1820.0f,  180.0f, 150.0f, RGB32(206, 160, 116) },
        { 2460.0f, 1180.0f, 170.0f, RGB32(162, 116, 82) },
        {  180.0f,  300.0f, 140.0f, RGB32(194, 146, 104) },
        { 1080.0f,  300.0f, 130.0f, RGB32(176, 128, 90) },
        { 1640.0f,  980.0f, 200.0f, RGB32(202, 156, 112) },
    },
    0.0f
},
/* ---- 地图 7（4.7 新增）：铁路调度场（碎石地 + 仓库 + 集装箱 + 铁轨） ---- */
{
    "RAIL YARD", 2600.0f, 1800.0f,
    RGB32(126, 124, 118), RGB32(84, 88, 96), RGB32(152, 158, 168),
    RGB32(66, 68, 74), RGB32(206, 210, 216),
    RGB32(50, 92, 112),
    280.0f, 1520.0f, 26, 44,
    26,
    {
        /* 仓库（长条建筑） */
        {  220.0f,  200.0f, 340.0f, 150.0f, K_BUILDING },
        {  700.0f,  200.0f, 300.0f, 150.0f, K_BUILDING },
        { 1300.0f,  180.0f, 380.0f, 160.0f, K_BUILDING },
        { 1900.0f,  220.0f, 300.0f, 140.0f, K_BUILDING },
        {  240.0f,  760.0f, 280.0f, 140.0f, K_BUILDING },
        { 1160.0f,  780.0f, 260.0f, 130.0f, K_BUILDING },
        { 1720.0f,  760.0f, 320.0f, 150.0f, K_BUILDING },
        {  260.0f, 1240.0f, 300.0f, 140.0f, K_BUILDING },
        {  900.0f, 1280.0f, 340.0f, 150.0f, K_BUILDING },
        { 1560.0f, 1260.0f, 280.0f, 140.0f, K_BUILDING },
        { 2060.0f, 1240.0f, 320.0f, 160.0f, K_BUILDING },
        /* 集装箱（矮一点，能当掩体） */
        {  640.0f,  560.0f, 140.0f,  60.0f, K_BUILDING },
        {  820.0f,  620.0f, 140.0f,  60.0f, K_BUILDING },
        { 1240.0f,  560.0f, 150.0f,  62.0f, K_BUILDING },
        { 1460.0f,  620.0f, 150.0f,  62.0f, K_BUILDING },
        { 2100.0f,  620.0f, 160.0f,  66.0f, K_BUILDING },
        {  700.0f, 1020.0f, 150.0f,  64.0f, K_BUILDING },
        { 1180.0f, 1040.0f, 160.0f,  64.0f, K_BUILDING },
        { 1600.0f, 1020.0f, 150.0f,  64.0f, K_BUILDING },
        { 2200.0f, 1020.0f, 150.0f,  64.0f, K_BUILDING },
        /* 砂袋堆 */
        {  520.0f,  940.0f,  80.0f,  70.0f, K_SANDBAG },
        { 1020.0f,  900.0f,  80.0f,  70.0f, K_SANDBAG },
        { 1380.0f,  940.0f,  80.0f,  70.0f, K_SANDBAG },
        { 1880.0f,  900.0f,  80.0f,  70.0f, K_SANDBAG },
        { 2340.0f,  860.0f,  86.0f,  74.0f, K_SANDBAG },
        {  300.0f,  520.0f,  80.0f,  70.0f, K_SANDBAG },
    },
    4,
    {
        {    0.0f,  460.0f, 2600.0f,  60.0f },   /* 三条铁轨 + 一条便道 */
        {    0.0f, 1120.0f, 2600.0f,  60.0f },
        {    0.0f, 1620.0f, 2600.0f,  56.0f },
        { 1180.0f,    0.0f,  120.0f, 1800.0f },
    },
    1,
    { { 2260.0f,  300.0f, 260.0f, 130.0f } },
    14,
    {
        {  420.0f,  660.0f, 200.0f, RGB32(142, 140, 132) },
        {  960.0f, 1120.0f, 220.0f, RGB32(110, 108, 102) },
        { 1520.0f,  480.0f, 210.0f, RGB32(146, 144, 136) },
        { 2000.0f, 1160.0f, 230.0f, RGB32(112, 110, 104) },
        {  620.0f, 1420.0f, 190.0f, RGB32(140, 138, 130) },
        { 1300.0f, 1520.0f, 200.0f, RGB32(108, 106, 100) },
        { 2180.0f,  420.0f, 180.0f, RGB32(144, 142, 134) },
        {  180.0f,  980.0f, 170.0f, RGB32(116, 114, 108) },
        {  860.0f,  380.0f, 160.0f, RGB32(138, 136, 128) },
        { 1740.0f,  560.0f, 180.0f, RGB32(114, 112, 106) },
        { 2400.0f, 1480.0f, 170.0f, RGB32(140, 138, 132) },
        { 1120.0f,  220.0f, 150.0f, RGB32(112, 110, 104) },
        {  520.0f, 1240.0f, 160.0f, RGB32(136, 134, 126) },
        { 1960.0f, 1560.0f, 190.0f, RGB32(118, 116, 110) },
    },
    0.0f
},
/* ---- 地图 8（4.7 新增）：海岛炮台（沙滩 + 潟湖 + 碉堡 + 椰林） ---- */
{
    "ISLAND FORT", 2600.0f, 1800.0f,
    RGB32(198, 184, 142), RGB32(132, 124, 108), RGB32(190, 182, 162),
    RGB32(162, 150, 128), RGB32(240, 232, 204),
    RGB32(46, 128, 150),
    240.0f, 300.0f, 46, 18,
    22,
    {
        /* 碉堡和营房 */
        {  420.0f,  260.0f, 200.0f, 180.0f, K_BUILDING },
        {  900.0f,  220.0f, 240.0f, 160.0f, K_BUILDING },
        { 1900.0f,  260.0f, 220.0f, 180.0f, K_BUILDING },
        {  360.0f,  700.0f, 180.0f, 160.0f, K_BUILDING },
        { 2060.0f,  760.0f, 200.0f, 170.0f, K_BUILDING },
        {  420.0f, 1320.0f, 220.0f, 170.0f, K_BUILDING },
        { 1020.0f, 1420.0f, 260.0f, 160.0f, K_BUILDING },
        { 1780.0f, 1380.0f, 240.0f, 170.0f, K_BUILDING },
        { 2260.0f, 1320.0f, 200.0f, 180.0f, K_BUILDING },
        /* 砂袋火力点 */
        {  700.0f,  520.0f,  90.0f,  76.0f, K_SANDBAG },
        { 1420.0f,  320.0f,  90.0f,  76.0f, K_SANDBAG },
        { 1740.0f,  620.0f,  90.0f,  76.0f, K_SANDBAG },
        {  760.0f, 1180.0f,  90.0f,  76.0f, K_SANDBAG },
        { 1520.0f, 1180.0f,  90.0f,  76.0f, K_SANDBAG },
        { 2140.0f, 1040.0f,  90.0f,  76.0f, K_SANDBAG },
        /* 礁石 */
        { 1180.0f,  240.0f, 120.0f, 100.0f, K_ROCK },
        {  240.0f, 1040.0f, 130.0f, 110.0f, K_ROCK },
        { 2400.0f,  420.0f, 120.0f, 100.0f, K_ROCK },
        { 1300.0f, 1620.0f, 140.0f, 110.0f, K_ROCK },
        { 2360.0f, 1600.0f, 130.0f, 110.0f, K_ROCK },
        {  180.0f,  520.0f, 110.0f,  96.0f, K_ROCK },
    },
    3,
    {
        {    0.0f,  880.0f, 2600.0f, 120.0f },
        {  960.0f,    0.0f,  120.0f, 1800.0f },
        { 1840.0f,    0.0f,  110.0f, 1800.0f },
    },
    3,
    {
        /* 中间一圈潟湖，留出入口，坦克开进去会陷住（水按墙处理） */
        { 1080.0f,  620.0f, 620.0f, 240.0f },
        { 1080.0f,  860.0f, 200.0f, 260.0f },
        { 1500.0f,  860.0f, 200.0f, 260.0f },
    },
    13,
    {
        {  520.0f,  340.0f, 190.0f, RGB32(214, 202, 160) },
        { 1240.0f,  200.0f, 210.0f, RGB32(186, 174, 136) },
        { 2040.0f,  360.0f, 200.0f, RGB32(216, 204, 162) },
        {  320.0f,  880.0f, 180.0f, RGB32(184, 172, 134) },
        { 2280.0f,  880.0f, 190.0f, RGB32(212, 200, 158) },
        {  620.0f, 1480.0f, 200.0f, RGB32(188, 176, 138) },
        { 1360.0f, 1560.0f, 220.0f, RGB32(214, 202, 160) },
        { 1980.0f, 1520.0f, 190.0f, RGB32(186, 174, 136) },
        {  900.0f,  620.0f, 160.0f, RGB32(160, 176, 150) },
        { 1720.0f, 1240.0f, 170.0f, RGB32(162, 178, 152) },
        {  240.0f,  200.0f, 150.0f, RGB32(210, 198, 156) },
        { 2420.0f, 1200.0f, 160.0f, RGB32(188, 176, 138) },
        { 1180.0f, 1300.0f, 170.0f, RGB32(214, 202, 160) },
    },
    0.0f
},
/* ---- 地图 9（4.7 新增）：雪山隘口（雪地 + 结冰湖面 + 松林 + 山口石壁） ---- */
{
    "SNOW PASS", 2600.0f, 1800.0f,
    RGB32(210, 218, 230), RGB32(118, 130, 146), RGB32(180, 192, 208),
    RGB32(146, 154, 166), RGB32(242, 248, 254),
    RGB32(126, 172, 196),
    300.0f, 1540.0f, 52, 20,
    20,
    {
        /* 山口石壁 */
        {  300.0f,  200.0f, 460.0f, 140.0f, K_ROCK },
        { 1000.0f,  140.0f, 420.0f, 130.0f, K_ROCK },
        { 1720.0f,  200.0f, 460.0f, 140.0f, K_ROCK },
        {  260.0f,  700.0f, 160.0f, 300.0f, K_ROCK },
        { 2200.0f,  660.0f, 170.0f, 320.0f, K_ROCK },
        {  700.0f, 1420.0f, 420.0f, 140.0f, K_ROCK },
        { 1420.0f, 1460.0f, 460.0f, 140.0f, K_ROCK },
        /* 护林站小木屋 */
        {  560.0f,  480.0f, 180.0f, 130.0f, K_BUILDING },
        { 1880.0f,  480.0f, 200.0f, 140.0f, K_BUILDING },
        { 1180.0f, 1220.0f, 220.0f, 150.0f, K_BUILDING },
        {  380.0f, 1200.0f, 180.0f, 130.0f, K_BUILDING },
        { 2180.0f, 1220.0f, 190.0f, 140.0f, K_BUILDING },
        /* 砂袋 / 反坦克拒马位 */
        {  940.0f,  720.0f,  90.0f,  76.0f, K_SANDBAG },
        { 1560.0f,  700.0f,  90.0f,  76.0f, K_SANDBAG },
        { 1240.0f,  460.0f,  90.0f,  76.0f, K_SANDBAG },
        { 1240.0f,  980.0f,  90.0f,  76.0f, K_SANDBAG },
        {  760.0f,  980.0f,  90.0f,  76.0f, K_SANDBAG },
        { 1820.0f,  980.0f,  90.0f,  76.0f, K_SANDBAG },
        /* 岩石 */
        {  180.0f,  420.0f, 120.0f, 100.0f, K_ROCK },
        { 2420.0f,  380.0f, 130.0f, 110.0f, K_ROCK },
    },
    3,
    {
        {    0.0f,  860.0f, 2600.0f, 120.0f },
        { 1220.0f,    0.0f,  120.0f, 1800.0f },
        {    0.0f, 1340.0f, 2600.0f,  70.0f },
    },
    2,
    {
        /* 结冰的湖面（薄冰按深水处理，坦克不能走） */
        {  980.0f,  560.0f, 520.0f, 240.0f },
        { 1680.0f, 1180.0f, 420.0f, 200.0f },
    },
    13,
    {
        {  480.0f,  320.0f, 210.0f, RGB32(226, 234, 244) },
        { 1320.0f,  260.0f, 230.0f, RGB32(200, 212, 226) },
        { 2080.0f,  340.0f, 200.0f, RGB32(228, 236, 246) },
        {  620.0f,  860.0f, 190.0f, RGB32(198, 210, 224) },
        { 1900.0f,  860.0f, 200.0f, RGB32(226, 234, 244) },
        {  340.0f, 1420.0f, 180.0f, RGB32(202, 214, 228) },
        { 1180.0f, 1560.0f, 220.0f, RGB32(228, 236, 246) },
        { 2160.0f, 1520.0f, 200.0f, RGB32(200, 212, 226) },
        {  880.0f, 1180.0f, 170.0f, RGB32(224, 232, 242) },
        { 1640.0f,  460.0f, 180.0f, RGB32(196, 208, 222) },
        {  180.0f,  980.0f, 160.0f, RGB32(226, 234, 244) },
        { 2440.0f,  980.0f, 160.0f, RGB32(204, 216, 230) },
        { 1420.0f,  940.0f, 190.0f, RGB32(228, 236, 246) },
    },
    0.0f
},
};

#define LEVEL_COUNT ((int)(sizeof(g_levels) / sizeof(g_levels[0])))

static int          g_levelIdx;
static Level        g_levelCur;         /* 按 LEVEL_SCALE 放大后的当前地图 */
static const Level *g_level;

/* 选地图：把原地图所有坐标统一乘 LEVEL_SCALE，世界从 2600x1800 变成 3770x2610 */
static void level_select(int idx)
{
    const Level *s = &g_levels[idx];
    int i;
    g_levelCur = *s;
    g_levelCur.worldW = s->worldW * LEVEL_SCALE;
    g_levelCur.worldH = s->worldH * LEVEL_SCALE;
    g_levelCur.spawnX = s->spawnX * LEVEL_SCALE;
    g_levelCur.spawnY = s->spawnY * LEVEL_SCALE;
    g_levelCur.spawnMaxX = s->spawnMaxX * LEVEL_SCALE;
    for (i = 0; i < s->wallCount; i++) {
        g_levelCur.walls[i].x *= LEVEL_SCALE; g_levelCur.walls[i].y *= LEVEL_SCALE;
        g_levelCur.walls[i].w *= LEVEL_SCALE; g_levelCur.walls[i].h *= LEVEL_SCALE;
    }
    for (i = 0; i < s->roadCount; i++) {
        g_levelCur.roads[i].x *= LEVEL_SCALE; g_levelCur.roads[i].y *= LEVEL_SCALE;
        g_levelCur.roads[i].w *= LEVEL_SCALE; g_levelCur.roads[i].h *= LEVEL_SCALE;
    }
    for (i = 0; i < s->waterCount; i++) {
        g_levelCur.waters[i].x *= LEVEL_SCALE; g_levelCur.waters[i].y *= LEVEL_SCALE;
        g_levelCur.waters[i].w *= LEVEL_SCALE; g_levelCur.waters[i].h *= LEVEL_SCALE;
    }
    for (i = 0; i < s->patchCount; i++) {
        g_levelCur.patches[i].x *= LEVEL_SCALE; g_levelCur.patches[i].y *= LEVEL_SCALE;
        g_levelCur.patches[i].r *= LEVEL_SCALE;
    }
    g_level = &g_levelCur;
}

/* 运行时的墙表 = 地图自带建筑 + 程序生成的树/石头 */
static Wall g_wall[MAX_WALLS];
static int  g_wallCount;

/* 草簇（纯装饰，不挡路） */
typedef struct { float x, y, h; float phase; unsigned col; } Tuft;
static Tuft g_tuft[MAX_TUFT];
static int  g_tuftCount;

static Entity *g_players[MAX_PLAYERS];   /* 0 = P1，1 = P2（单人模式只有 P1） */
static Entity *g_player;                 /* 指向 P1，很多地方当"第一玩家"用 */
static int     g_numPlayers = 1;         /* 1 = 单机，2 = 双人 */
static int     g_menu = 1;               /* 1 = 正在显示主菜单 */
static int     g_menuSel = 0;            /* 主菜单选中的选项：0 单机，1 双人 */

/* ---------- 8.1 圆的碰撞 ---------- */

static int circle_vs_wall(float x, float y, float r, const Wall *w)
{
    float cx = clampf(x, w->x, w->x + w->w);
    float cy = clampf(y, w->y, w->y + w->h);
    float dx = x - cx, dy = y - cy;
    return (dx * dx + dy * dy) < r * r;
}

static int circles_hit(const Entity *a, const Entity *b)
{
    float dx = b->x - a->x, dy = b->y - a->y;
    float rr = a->r + b->r;
    return (dx * dx + dy * dy) < (rr * rr);
}

static int point_in_wall(float x, float y)
{
    int i;
    for (i = 0; i < g_wallCount; i++) {
        const Wall *w = &g_wall[i];
        if (x >= w->x && x <= w->x + w->w && y >= w->y && y <= w->y + w->h) return 1;
    }
    return 0;
}

/* 返回撞到的墙的类型，撞不到返回 -1（子弹用来区分是溅水花还是打火星） */
static int wall_kind_at(float x, float y)
{
    int i;
    for (i = 0; i < g_wallCount; i++) {
        const Wall *w = &g_wall[i];
        if (x >= w->x && x <= w->x + w->w && y >= w->y && y <= w->y + w->h) return w->kind;
    }
    return -1;
}

/* 把卡进墙里的圆推出来 */
static void resolve_walls(Entity *e)
{
    int i;
    for (i = 0; i < g_wallCount; i++) {
        const Wall *w = &g_wall[i];
        float cx, cy, dx, dy, d2;
        if (!circle_vs_wall(e->x, e->y, e->r, w)) continue;

        cx = clampf(e->x, w->x, w->x + w->w);
        cy = clampf(e->y, w->y, w->y + w->h);
        dx = e->x - cx;
        dy = e->y - cy;
        d2 = dx * dx + dy * dy;

        if (d2 > 0.0001f) {
            float d = sqrtf(d2);
            float push = e->r - d;
            e->x += dx / d * push;
            e->y += dy / d * push;
            if (fabsf(dx) > fabsf(dy)) e->vx = 0.0f;
            else                         e->vy = 0.0f;
        } else {
            float dl = e->x - w->x, dr = (w->x + w->w) - e->x;
            float dt = e->y - w->y, db = (w->y + w->h) - e->y;
            float m = dl;
            int side = 0;
            if (dr < m) { m = dr; side = 1; }
            if (dt < m) { m = dt; side = 2; }
            if (db < m) { m = db; side = 3; }
            if (side == 0)      { e->x = w->x - e->r;        e->vx = 0.0f; }
            else if (side == 1) { e->x = w->x + w->w + e->r; e->vx = 0.0f; }
            else if (side == 2) { e->y = w->y - e->r;        e->vy = 0.0f; }
            else                { e->y = w->y + w->h + e->r; e->vy = 0.0f; }
        }
    }
}

/* 两点之间有没有被墙挡着 */
static int los_clear(float x0, float y0, float x1, float y1)
{
    float dx = x1 - x0, dy = y1 - y0;
    float len = lenf(dx, dy);
    int steps, i;
    steps = (int)(len / 16.0f) + 1;
    if (steps > 160) steps = 160;
    for (i = 1; i < steps; i++) {
        float t = (float)i / (float)steps;
        int kind;
        if (!point_in_wall(x0 + dx * t, y0 + dy * t)) continue;
        kind = wall_kind_at(x0 + dx * t, y0 + dy * t);
        if (kind == K_TREE || kind == K_SANDBAG) continue;   /* 树丛和沙袋挡不住视线 */
        return 0;
    }
    return 1;
}

/* 这个位置放得下一辆半径 r 的车吗 */
static int spot_free(float x, float y, float r)
{
    int i;
    if (!g_level) return 1;
    if (x - r < 20.0f || x + r > g_level->worldW - 20.0f) return 0;
    if (y - r < 20.0f || y + r > g_level->worldH - 20.0f) return 0;
    for (i = 0; i < g_wallCount; i++) {
        const Wall *w = &g_wall[i];
        if (w->kind == K_TREE) continue;                     /* 树丛可以穿，别浪费搜索次数 */
        if (circle_vs_wall(x, y, r + 8.0f, w)) return 0;
    }
    for (i = 0; i < MAX_ENTITIES; i++) {
        const Entity *o = &g_ent[i];
        if (!o->active) continue;
        if (lenf(o->x - x, o->y - y) < r + o->r + 40.0f) return 0;
    }
    return 1;
}

/* 随机找空位：不压墙、不压车、离玩家足够远 */
static void find_spot(float *px, float *py, float r, float minFromPlayer)
{
    int i;
    float maxX = (g_level->spawnMaxX > 0.0f) ? g_level->spawnMaxX : (g_level->worldW - 60.0f);

    for (i = 0; i < 500; i++) {
        float x = randf_range(60.0f, maxX);
        float y = randf_range(60.0f, g_level->worldH - 60.0f);
        int k, anyP = 0, tooClose = 0, nearEnough = 0;
        if (!spot_free(x, y, r)) continue;
        for (k = 0; k < MAX_PLAYERS; k++) {
            Entity *p = g_players[k];
            float d;
            if (!p || !p->active) continue;
            anyP = 1;
            d = lenf(x - p->x, y - p->y);
            if (d < minFromPlayer) { tooClose = 1; break; }   /* 别贴脸出生 */
            if (d <= 1500.0f) nearEnough = 1;                 /* 至少离一个玩家不太远 */
        }
        if (tooClose) continue;
        if (anyP && !nearEnough) continue;
        *px = x;
        *py = y;
        return;
    }
    {
        int gx, gy;
        for (gy = 80; gy < (int)g_level->worldH - 80; gy += 60) {
            for (gx = 80; gx < (int)maxX; gx += 60) {
                if (!spot_free((float)gx, (float)gy, r)) continue;
                *px = (float)gx;
                *py = (float)gy;
                return;
            }
        }
    }
    *px = g_level->spawnX + 200.0f;
    *py = g_level->spawnY;
}

/* ---------- 8.2 地图构建（建筑 + 程序生成的树/石头 + 草簇） ---------- */

static void build_world(void)
{
    int i;
    g_wallCount = 0;
    g_tuftCount = 0;

    for (i = 0; i < g_level->wallCount && g_wallCount < MAX_WALLS; i++)
        g_wall[g_wallCount++] = g_level->walls[i];

    /* 河也算墙：坦克过不去（靠桥），子弹打上去溅水花 */
    for (i = 0; i < g_level->waterCount && g_wallCount < MAX_WALLS; i++) {
        g_wall[g_wallCount].x    = g_level->waters[i].x;
        g_wall[g_wallCount].y    = g_level->waters[i].y;
        g_wall[g_wallCount].w    = g_level->waters[i].w;
        g_wall[g_wallCount].h    = g_level->waters[i].h;
        g_wall[g_wallCount].kind = K_WATER;
        g_wallCount++;
    }

    /* 树：小方块做碰撞（树干），画的时候画一大团树冠（地图放大后树也按比例多铺一些） */
    {
        int nTrees = (int)(g_level->treeCount * 3.85f);
        for (i = 0; i < nTrees && g_wallCount < MAX_WALLS; i++) {
        float x = rng_f(70.0f, g_level->worldW - 70.0f);
        float y = rng_f(70.0f, g_level->worldH - 70.0f);
        int k, bad = 0;
        if (lenf(x - g_level->spawnX, y - g_level->spawnY) < 260.0f) continue;
        for (k = 0; k < g_wallCount; k++) {
            if (circle_vs_wall(x, y, 46.0f, &g_wall[k])) { bad = 1; break; }
        }
        if (bad) continue;
        g_wall[g_wallCount].x = x - 9.0f;
        g_wall[g_wallCount].y = y - 9.0f;
        g_wall[g_wallCount].w = 18.0f;
        g_wall[g_wallCount].h = 18.0f;
        g_wall[g_wallCount].kind = K_TREE;
        g_wallCount++;
    }
    }

    /* 石头 */
    {
        int nRocks = (int)(g_level->rockCount * 3.70f);
        for (i = 0; i < nRocks && g_wallCount < MAX_WALLS; i++) {
        float x = rng_f(70.0f, g_level->worldW - 70.0f);
        float y = rng_f(70.0f, g_level->worldH - 70.0f);
        int k, bad = 0;
        float rw = rng_f(26.0f, 52.0f), rh = rw * rng_f(0.7f, 1.1f);
        if (lenf(x - g_level->spawnX, y - g_level->spawnY) < 200.0f) continue;
        for (k = 0; k < g_wallCount; k++) {
            if (circle_vs_wall(x, y, rw * 0.9f, &g_wall[k])) { bad = 1; break; }
        }
        if (bad) continue;
        g_wall[g_wallCount].x = x - rw * 0.5f;
        g_wall[g_wallCount].y = y - rh * 0.5f;
        g_wall[g_wallCount].w = rw;
        g_wall[g_wallCount].h = rh;
        g_wall[g_wallCount].kind = K_ROCK;
        g_wallCount++;
    }
    }

    /* 草簇：纯装饰，铺满地图 */
    for (i = 0; i < MAX_TUFT; i++) {
        float x = rng_f(0.0f, g_level->worldW);
        float y = rng_f(0.0f, g_level->worldH);
        if (point_in_wall(x, y)) continue;
        g_tuft[g_tuftCount].x = x;
        g_tuft[g_tuftCount].y = y;
        g_tuft[g_tuftCount].h = rng_f(2.5f, 5.5f);
        g_tuft[g_tuftCount].phase = rng_f(0.0f, 6.28f);
        g_tuft[g_tuftCount].col = (rng_next() & 1) ? RGB32(40, 68, 40) : RGB32(34, 58, 36);
        g_tuftCount++;
    }
}

/* =========================== 9. 游戏状态 ================================= */

/* 五型坦克：外形尺寸、速度、装甲、射速、射程、威力全都不一样 */
typedef struct {
    const char *name;
    float       hp;
    float       radius;      /* 碰撞半径 */
    float       speed;       /* 最高速度 */
    float       keepDist;    /* AI 想保持的交战距离 */
    float       range;       /* 开火距离 */
    float       fireCd;      /* 开火冷却 */
    float       bulletSpeed;
    float       damage;
    int         score;
    unsigned    body;
    unsigned    trim;
} TankSpec;

/* 4.5：全部坦克炮威力大幅上调（约 4.4 的 1.7~2.0 倍）、血量更厚、速度更慢、装填更久 —— 节奏全面放慢 */
static const TankSpec g_specs[VEHICLE_COUNT] = {
    /* 0 轻型 LIGHT：跑最快、皮薄、小炮连射 */
    { "LIGHT",   100.0f, 21.0f,  52.0f, 170.0f, 360.0f, 1.90f, 520.0f,  16.0f,  70,
      RGB32(128, 200, 96), RGB32(40, 84, 48) },
    /* 1 中型 MEDIUM：AI 主力，一炮 30 */
    { "MEDIUM",  190.0f, 26.0f,  98.0f, 300.0f, 460.0f, 3.20f, 600.0f,  30.0f, 110,
      RGB32(206, 158, 76), RGB32(110, 74, 28) },
    /* 2 重型 HEAVY：重甲推土机，一炮 60 很疼 */
    { "HEAVY",   360.0f, 34.0f,  74.0f, 240.0f, 440.0f, 5.20f, 540.0f,  60.0f, 190,
      RGB32(158, 164, 180), RGB32(64, 70, 86) },
    /* 3 狙击 SNIPER：远距离一炮 78 */
    { "SNIPER",   95.0f, 23.0f,  96.0f, 560.0f, 860.0f, 5.60f, 1050.0f, 78.0f, 170,
      RGB32(214, 96, 168), RGB32(96, 28, 74) },
    /* 4 步战车 IFV：小口径机炮连发 */
    { "IFV",     130.0f, 24.0f, 148.0f, 250.0f, 420.0f, 0.60f, 820.0f,  12.0f, 130,
      RGB32(196, 112, 70), RGB32(88, 46, 26) },
    /* 5 BMPT 终结者：皮厚、机炮射速快、单发 22 */
    { "BMPT",    280.0f, 31.0f,  92.0f, 280.0f, 460.0f, 0.42f, 840.0f,  22.0f, 250,
      RGB32(96, 118, 82), RGB32(42, 54, 38) },
    /* 6 CM25：敌方导弹车，慢速追踪导弹 120 伤害 */
    { "CM25",    150.0f, 25.0f, 110.0f, 560.0f, 820.0f, 5.60f, 215.0f, 120.0f, 220,
      RGB32(132, 140, 98), RGB32(62, 68, 44) },
    /* 7 防空车 SPAA：高射速打飞机，打坦克单发 7.5 */
    { "SPAA",    125.0f, 23.0f, 135.0f, 420.0f, 640.0f, 0.45f, 980.0f,   7.5f, 170,
      RGB32(112, 128, 136), RGB32(48, 58, 68) },
    /* ---- 4.8 新增：三种经典坦克（AI 也会开它们上场） ---- */
    /* 8 T-34/85：倾斜装甲最会跳弹，机动好，单发中等 */
    { "T-34/85", 210.0f, 26.0f, 108.0f, 300.0f, 470.0f, 3.00f, 620.0f,  34.0f, 120,
      RGB32(96, 132, 74), RGB32(38, 60, 32) },
    /* 9 虎式 Tiger I：88 炮一炮很疼、血厚，但慢、装填久 */
    { "TIGER",   420.0f, 32.0f,  70.0f, 320.0f, 520.0f, 5.60f, 700.0f,  72.0f, 220,
      RGB32(146, 138, 112), RGB32(62, 58, 46) },
    /* 10 59 式：中庸可靠的中型车，装填比虎式快很多 */
    { "TYPE59",  300.0f, 28.0f,  92.0f, 300.0f, 480.0f, 3.90f, 660.0f,  52.0f, 150,
      RGB32(74, 96, 62), RGB32(30, 44, 28) },
    /* ---- 4.9 新增 5 辆 ---- */
    /* 11 三号突击炮 STUG：低矮无炮塔，穿甲炮中距离稳打 */
    { "STUG",    240.0f, 22.0f,  46.0f, 180.0f, 420.0f, 2.60f, 640.0f,  42.0f, 140,
      RGB32(88, 104, 66), RGB32(38, 48, 28) },
    /* 12 豹式主战 LEOPARD：现代主战，机动火力均衡 */
    { "LEOPARD", 330.0f, 24.0f,  58.0f, 200.0f, 460.0f, 2.40f, 700.0f,  55.0f, 180,
      RGB32(150, 132, 92), RGB32(70, 58, 34) },
    /* 13 坦克歼击车 JAGDPZ：长炮管超远狙杀，皮薄 */
    { "JAGDPZ",  210.0f, 21.0f,  44.0f, 220.0f, 560.0f, 3.40f, 820.0f,  70.0f, 170,
      RGB32(96, 102, 92), RGB32(40, 44, 38) },
    /* 14 ATGM 反坦克导弹车：方盒车体 + 双联导弹，慢制导大威力 */
    { "ATGM",    160.0f, 25.0f, 105.0f, 540.0f, 800.0f, 5.40f, 220.0f, 110.0f, 210,
      RGB32(118, 130, 96), RGB32(52, 60, 40) },
    /* 15 BT-7 快速侦察：皮薄跑得快，小炮连射 */
    { "BT-7",    120.0f, 19.0f,  66.0f, 160.0f, 320.0f, 1.70f, 500.0f,  15.0f,  90,
      RGB32(128, 120, 76), RGB32(58, 52, 28) },
};

/* 坦克外形尺寸（从 11.3 挪上来，模块命中判定也要用它） */
typedef struct {
    float hw;        /* 车体半宽 */
    float hl;        /* 车体半长 */
    float turret;    /* 炮塔半径 */
    float barrel;    /* 炮管长度 */
    float barW;      /* 炮管粗细 */
    float trackW;    /* 履带宽度 */
} TankShape;

static const TankShape g_shape[VEHICLE_COUNT] = {
    { 17.5f, 24.0f, 10.0f, 30.0f, 5.6f, 9.0f },   /* LIGHT：小巧敏捷 */
    { 23.0f, 31.0f, 13.5f, 40.0f, 7.6f, 11.0f },   /* MEDIUM：标准 */
    { 31.0f, 38.0f, 18.5f, 44.0f, 11.0f, 13.6f },  /* HEAVY：又宽又厚 */
    { 19.0f, 32.0f, 11.0f, 64.0f, 5.2f, 8.4f },   /* SNIPER：一根长炮 */
    { 21.0f, 28.0f, 10.5f, 34.0f, 4.2f, 9.6f },   /* IFV：车体略小，细机炮管 */
    { 25.0f, 34.0f, 12.0f, 36.0f, 4.4f, 12.0f },  /* BMPT：厚底盘 + 双联机炮 */
    { 21.0f, 29.0f, 11.0f, 42.0f, 9.5f, 10.5f },  /* CM25：M113 盒子车体，大方盒导弹发射器 */
    { 21.0f, 28.0f, 11.5f, 38.0f, 4.2f, 9.8f },   /* SPAA：双联高炮 + 雷达 */
    /* 4.8 经典坦克：T-34 尖车头小炮塔；虎式大方车体长 88；59 式圆润车体 + 粗炮 */
    { 22.0f, 31.0f, 12.0f, 41.0f, 6.4f, 11.2f },  /* 8  T-34/85 */
    { 28.0f, 37.0f, 16.0f, 52.0f, 9.0f, 13.0f },  /* 9  虎式 */
    { 25.0f, 33.0f, 14.0f, 44.0f, 8.0f, 12.0f },  /* 10 59 式 */
    { 20.0f, 29.0f, 10.0f, 38.0f, 5.6f, 10.0f },  /* 11 STUG */
    { 24.0f, 32.0f, 13.0f, 42.0f, 7.6f, 11.5f },  /* 12 LEOPARD */
    { 20.0f, 31.0f, 10.0f, 56.0f, 5.0f,  9.6f },  /* 13 JAGDPZ */
    { 21.0f, 29.0f, 11.0f, 40.0f, 9.5f, 10.5f },  /* 14 ATGM 导弹车 */
    { 17.0f, 24.0f,  9.0f, 28.0f, 4.6f,  8.6f },  /* 15 BT-7 */
};

/* 玩家可切换的 5 种载具：血/速度/单发伤害/装填/弹速 各不相同 */
typedef struct {
    float hp;
    float speed;
    float damage;
    float fireCd;
    float bulletSpeed;
} PlayerSpec;

/* 4.5：玩家 8 种载具 —— 血量 ×1.6、速度 ×0.7、装填 ×1.5~1.9（节奏慢很多）、单发威力 ×1.8~2.0 */
static const PlayerSpec g_playerSpecs[VEHICLE_COUNT] = {
    /* 0 轻型：皮薄但机动好，一炮 25 */
    { 175.0f, 180.0f,  25.0f, 0.85f,  760.0f },
    /* 1 中型：均衡型（默认），一炮 50 */
    { 320.0f, 135.0f,  50.0f, 0.70f,  900.0f },
    /* 2 重型：装甲最厚，装填最久，一炮 95 */
    { 540.0f,  80.0f,  95.0f, 1.70f,  720.0f },
    /* 3 狙击：脆皮，超远射程，一炮 130 */
    { 190.0f, 105.0f, 130.0f, 2.50f, 1200.0f },
    /* 4 步战车 IFV：机炮连发，单发 17 */
    { 240.0f, 160.0f,  17.0f, 0.28f,  860.0f },
    /* 5 BMPT：血厚，双联机炮，单发 32 */
    { 500.0f, 105.0f,  32.0f, 0.30f,  900.0f },
    /* 6 CM25：陶式导弹——飞得慢（230）但能用准星牵着拐弯，威力 300 一发毁车，装填 4.2 秒 */
    { 210.0f, 115.0f, 300.0f, 4.20f,  230.0f },
    /* 7 防空车 SPAA：高射速，打飞机很疼，打坦克单发 14 */
    { 220.0f, 165.0f,  14.0f, 0.20f, 1050.0f },
    /* ---- 4.8 新增三种经典坦克 ---- */
    /* 8 T-34/85：跑得动的经典中型，一炮 62，倾斜装甲更容易把 AP 弹开 */
    { 300.0f, 145.0f,  62.0f, 1.25f,  780.0f },
    /* 9 虎式 Tiger I：88 炮一炮 118，血厚但慢、装填 2.2 秒 */
    { 560.0f,  76.0f, 118.0f, 2.20f,  820.0f },
    /* 10 59 式：100 毫米线膛炮，一炮 78，装填 1.6 秒，比虎式灵活 */
    { 420.0f, 118.0f,  78.0f, 1.60f,  760.0f },
    /* ---- 4.9 新增 5 辆（玩家侧数值） ---- */
    /* 11 STUG：突击炮，一炮 72 */
    { 380.0f, 120.0f,  72.0f, 1.90f,  780.0f },
    /* 12 LEOPARD：现代主战，一炮 88 */
    { 480.0f, 140.0f,  88.0f, 1.60f,  860.0f },
    /* 13 JAGDPZ：坦歼，一炮 140 超远狙 */
    { 300.0f, 100.0f, 140.0f, 2.90f, 1100.0f },
    /* 14 ATGM：制导导弹，慢（220）可拐弯，威力 280，装填 4.5 秒 */
    { 220.0f, 110.0f, 280.0f, 4.50f,  220.0f },
    /* 15 BT-7：侦察轻坦，皮薄跑得快，一炮 22 */
    { 160.0f, 190.0f,  22.0f, 0.75f,  680.0f },
};

/* ==================== 4.7 经济系统：击毁赚钱 + 车库买坦克 ===================
 * 打掉一辆敌人载具立刻进账（金额见 bounty 列）；一局结束（GAME OVER）再发一笔
 * 结算工资（出场费 + 每杀奖励 + 存活时间奖）。钱跨局累积，写进 progress.sav，
 * 关掉游戏重开还在。没买到的载具按数字键切不了（1-9 / 0 / -），得先去车库（主菜单第 5 项）。 */
typedef struct {
    const char *cn;      /* 中文名（车库界面用） */
    int price;           /* 车库售价，0 = 出厂自带不用买 */
    int bounty;          /* 击毁一辆同型号敌人给的钱 */
} VehEcon;

static const VehEcon g_econ[VEHICLE_COUNT] = {
    { "轻型坦克",       0,   60 },   /* 0 LIGHT  自带 */
    { "中型坦克",       0,  100 },   /* 1 MEDIUM 自带（P1 默认） */
    { "重型坦克",    1800,  190 },   /* 2 HEAVY  */
    { "狙击坦克",    1400,  160 },   /* 3 SNIPER */
    { "步战车",         0,   70 },   /* 4 IFV    自带（双人 P2 默认） */
    { "BMPT 支援战车", 4200,  260 },   /* 5 BMPT   */
    { "CM25 导弹车",   6500,  300 },   /* 6 CM25   */
    { "自行防空车",    2400,  130 },   /* 7 SPAA   */
    { "T-34/85 经典",  2600,  150 },   /* 8  T-34/85（4.8 新增） */
    { "虎式 Tiger I",  7800,  360 },   /* 9  虎式（4.8 新增） */
    { "59 式中型坦克", 3600,  210 },   /* 10 59 式（4.8 新增） */
    { "三号突击炮",    2200,  140 },   /* 11 STUG  */
    { "豹式主战坦克",  5200,  220 },   /* 12 LEOPARD */
    { "坦克歼击车",    4600,  200 },   /* 13 JAGDPZ */
    { "反坦克导弹车",  6200,  290 },   /* 14 ATGM  */
    { "BT-7 侦察坦克",  800,   60 },   /* 15 BT-7  */
};

/* 敌机击落赏金（打巡逻机 / 空战敌机 / 拦截机都给钱） */
#define PLANE_BOUNTY      120
#define MATCH_APPEAR      150     /* 局末出场费 */
#define MATCH_PER_KILL     30     /* 局末每个击杀追加 */
#define MATCH_PER_SEC       2     /* 每存活 1 秒追加，上限见 match_payout */
#define MATCH_SEC_CAP     300

/* 4.8 闯关模式：一共 8 关；选关界面的窗口编号（g_menu） */
#define CAMP_STAGES       8
#define MENU_CAMP         6

/* 关卡表（放在经济系统旁边：HUD、刷怪、伤害、选关界面都要读） */
typedef struct {
    const char *name;      /* 关卡名（UTF-8 中文） */
    int  map;              /* 使用哪张地图（0 起） */
    int  quota;            /* 过关需要的击毁数 */
    int  hpMul;            /* 敌人血量倍率（100 = 正常） */
    int  dmgMul;           /* 敌人伤害倍率 */
    int  reward;           /* 过关奖金 */
    int  pool[4];          /* 本关可能出现的敌车型号 */
    int  poolN;
    int  allies;           /* 带不带 AI 队友（1 = 带 2 个） */
} CampLevel;

static const CampLevel g_campLv[CAMP_STAGES] = {
    { "第一关 新手训练",   0,  4,  90,  85,  350, { 0, 0, 1, -1 }, 3, 1 },
    { "第二关 边境摩擦",   1,  6, 100, 100,  500, { 0, 1, 8, -1 }, 4, 1 },
    { "第三关 河谷伏击",   2,  8, 105, 105,  650, { 1, 8, 4, -1 }, 3, 2 },
    { "第四关 沙漠机场",   3, 10, 115, 110,  850, { 1, 2, 10, 7 },  4, 2 },
    { "第五关 冻土港口",   4, 12, 125, 115, 1100, { 2, 10, 5, 7 },  4, 2 },
    { "第六关 红岩峡谷",   5, 14, 135, 120, 1400, { 2, 9, 10, 5 },  4, 2 },
    { "第七关 铁路调车场", 6, 16, 150, 125, 1800, { 9, 5, 6, 7 },   4, 2 },
    { "第八关 海岛炮台",   7, 20, 170, 130, 2600, { 9, 6, 5, 2 },   4, 2 },
};

static int      g_money    = 300;                     /* 当前资金 */
static unsigned g_unlocked = (1u << 0) | (1u << 1) | (1u << 4);  /* 已拥有位掩码 */

/* ---- 本机专属全解锁开关 ---------------------------------------------------
 * 在 exe 同目录放一个名为 unlock_all.txt 的文件（内容随便，空文件就行），
 * 启动时就把 11 种载具全部解锁，车库里不用再花钱买。
 * GitHub 仓库里没有这个文件，也不把它提交上去，所以网上下的版本照常是
 * “打掉敌人赚钱 -> 车库买坦克”，行为完全没变。想关掉就把文件删掉。      */
static int g_unlockAll = 0;

/* 探测某个解锁开关文件在不在（exe 目录优先，其次当前目录） */
static int unlock_all_file(const char *name)
{
    char path[MAX_PATH];
    char *dirEnd;
    DWORD n = GetModuleFileNameA(NULL, path, (DWORD)sizeof(path) - 16);
    FILE *f;
    if (n > 0 && n < (DWORD)sizeof(path) - 16) {
        dirEnd = strrchr(path, '\\');
        if (dirEnd) {
            strcpy(dirEnd + 1, name);
            f = fopen(path, "rb");
            if (f) { fclose(f); return 1; }
        }
    }
    f = fopen(name, "rb");                       /* 双击快捷方式时的当前目录 */
    if (f) { fclose(f); return 1; }
    return 0;
}

static void unlock_all_apply(void)
{
    if (g_unlockAll) g_unlocked = (1u << VEHICLE_COUNT) - 1u;
}

static int      g_matchEarn = 0;                      /* 本局已经赚到的 */
static int      g_matchKills = 0;                     /* 本局击杀数（算工资用） */
static int      g_payoutDone = 0;                     /* 局末工资只发一次 */
static int      g_lastPayout = 0;                     /* 上一局结算拿到的钱 */
static int      g_garSel = 0;                         /* 车库界面选中项 */
static int      g_garReturn = 0;                      /* 车库关掉后回哪：0 主菜单，1 继续这局 */
static char     g_garMsg[96] = "";                    /* 车库提示语 */
static int      g_moneySaved = 0;                     /* 已成功读写过存档 */
static float    g_shopDelay = -1.0f;                  /* 局末进车库的倒计时；<0 = 没在等 */

/* 4.8 闯关模式状态（放在存档函数之前，progress.sav 第三行要用） */
static int   g_camp;               /* 1 = 本局是闯关关卡 */
static int   g_campLvIdx;          /* 当前关卡序号（0 起） */
static int   g_campKills;          /* 本关已击毁数 */
static int   g_campCleared;        /* 已通关掩码，bit i = 第 i+1 关通过 */
static int   g_campStage;          /* 0 进行中 / 1 已过关 / 2 已失败 */
static float g_campBanner;         /* 过关 / 失败横幅剩余显示秒数 */
static int   g_campSel;            /* 选关界面当前选中的关 */

/* 闯关函数定义在第 11 节文本绘制之后，这里先声明给赏金 / 刷怪 / 伤害用 */
static void  camp_on_kill(void);
static int   camp_max_hp_pct(void);
static float camp_dmg_pct(void);
static int   camp_pick_spec(void);
static void  camp_tick(float dt);
static void  camp_start(int lv);
static void  camp_open_select(void);
static int      g_garPage = 0;                        /* 4.8：车库当前页（每页 6 辆） */

static void match_end(void);      /* 定义在第 9 节（要用 g_state） */

/* 车库界面（g_menu == 5） */
#define GAR_BX           120
#define GAR_BW           880
/* 4.8：11 种载具改成每页 6 行 + 翻页，行距放宽（4.7 的 42 太挤） */
#define GAR_ROW0         208
#define GAR_STEP         62
#define GAR_PAGE_ROWS    6

/* 车库一共几页（11 辆 / 每页 6 辆 = 2 页） */
static int garage_pages(void)
{
    return (VEHICLE_COUNT + GAR_PAGE_ROWS - 1) / GAR_PAGE_ROWS;
}

static int veh_owned(int i)
{
    return (i >= 0 && i < VEHICLE_COUNT) ? (int)((g_unlocked >> i) & 1u) : 0;
}

/* 记一笔钱（正数进账 / 负数花钱），同时累加到本局收益 */
static void econ_add(int amount)
{
    g_money += amount;
    if (amount > 0) g_matchEarn += amount;
    if (g_money < 0) g_money = 0;
}

/* 击毁赏金：加钱 + 冒一个绿色的 "+xx $" 飘字 */
static void econ_bounty(int amount, float x, float y)
{
    if (amount <= 0) return;
    econ_add(amount);
    g_matchKills++;
    camp_on_kill();          /* 4.8：闯关关卡在这里累计击毁数 */
    float_text_spawn(x, y - 54.0f, RGB32(120, 255, 150), 0, "+%d $", amount);
}

/* 局末结算工资：出场费 + 每杀追加 + 存活时间奖 */
static void match_payout(void)
{
    int survive, secBonus, bonus;
    if (g_payoutDone) return;
    g_payoutDone = 1;
    survive = (int)g_time;
    if (survive > MATCH_SEC_CAP) survive = MATCH_SEC_CAP;
    secBonus = survive * MATCH_PER_SEC;
    bonus = MATCH_APPEAR + g_matchKills * MATCH_PER_KILL + secBonus;
    econ_add(bonus);
    return;
}

/* ---------- 存档：资金 + 已买载具，写在本目录 progress.sav ---------- */
static void progress_name(char *out, int cap)
{
    char dir[MAX_PATH];
    int n = GetModuleFileNameA(NULL, dir, (DWORD)sizeof(dir));
    int i;
    static const char fn[] = "progress.sav";
    if (n <= 0 || n >= (int)sizeof(dir)) { n = 0; dir[0] = '\0'; }
    else {
        dir[n] = '\0';
        for (i = n - 1; i >= 0; i--)
            if (dir[i] == '\\' || dir[i] == '/') { dir[i + 1] = '\0'; break; }
    }
    /* 手拼路径，不用 snprintf，免得编译器一直报“可能截断” */
    {
        int d = (int)strlen(dir);
        if (d + (int)sizeof(fn) >= cap) d = cap - (int)sizeof(fn);   /* 路径超长就退回当前目录 */
        if (d < 0) d = 0;
        memcpy(out, dir, (size_t)d);
        memcpy(out + d, fn, sizeof(fn));   /* 连结尾的 '\0' 一起复制 */
    }
}

static void progress_save(void)
{
    char path[MAX_PATH];
    FILE *f;
    progress_name(path, (int)sizeof(path));
    f = fopen(path, "wb");
    if (!f) return;
    /* 4.8：第三行 C = 闯关已通关掩码 */
    fprintf(f, "M %d\nU %u\nC %d\n", g_money, g_unlocked, g_campCleared);
    fclose(f);
    g_moneySaved = 1;
}

static void progress_load(void)
{
    char path[MAX_PATH];
    FILE *f;
    char tag[8];
    int m = 0;
    unsigned u = 0;
    progress_name(path, (int)sizeof(path));
    f = fopen(path, "rb");
    if (f) {
        if (fscanf(f, "%7s %d", tag, &m) == 2 && tag[0] == 'M') {
            if (m >= 0 && m <= 10000000) g_money = m;
        }
        if (fscanf(f, "%7s %u", tag, &u) == 2 && tag[0] == 'U') {
            u &= (1u << VEHICLE_COUNT) - 1u;
            u |= (1u << 0) | (1u << 1) | (1u << 4);   /* 三辆基础车永远解锁 */
            g_unlocked = u;
        }
        /* 4.8：闯关进度（老存档没有这一行也不报错，掩码保持 0） */
        if (fscanf(f, "%7s %d", tag, &m) == 2 && tag[0] == 'C') {
            if (m >= 0 && m < (1 << CAMP_STAGES)) g_campCleared = m;
        }
        fclose(f);
        g_moneySaved = 1;
    }
    unlock_all_apply();     /* 本机放了 unlock_all.txt -> 存档里的解锁位不作数 */
}

/* ---------- 本地好友名录（friends.txt：每行 名字|IP，只存本机，不是线上好友关系） ---------- */
#define FRIEND_MAX 16
#define FRIEND_NAME 32
#define FRIEND_IP 40
static char g_frName[FRIEND_MAX][FRIEND_NAME];
static char g_frIp[FRIEND_MAX][FRIEND_IP];
static int  g_frCount = 0;
static int  g_frSel = 0;
static int  g_frLoaded = 0;

static void friends_name(char *out, int cap)
{
    char dir[MAX_PATH];
    int n = GetModuleFileNameA(NULL, dir, (DWORD)sizeof(dir));
    int i;
    static const char fn[] = "friends.txt";
    if (n <= 0 || n >= (int)sizeof(dir)) { n = 0; dir[0] = '\0'; }
    else {
        dir[n] = '\0';
        for (i = n - 1; i >= 0; i--)
            if (dir[i] == '\\' || dir[i] == '/') { dir[i + 1] = '\0'; break; }
    }
    {
        int d = (int)strlen(dir);
        if (d + (int)sizeof(fn) >= cap) d = cap - (int)sizeof(fn);
        if (d < 0) d = 0;
        memcpy(out, dir, (size_t)d);
        memcpy(out + d, fn, sizeof(fn));
    }
}

static void friends_load(void)
{
    char path[MAX_PATH], line[96];
    FILE *f;
    if (g_frLoaded) return;
    g_frLoaded = 1;
    g_frCount = 0; g_frSel = 0;
    friends_name(path, (int)sizeof(path));
    f = fopen(path, "rb");
    if (!f) return;
    while (g_frCount < FRIEND_MAX && fgets(line, (int)sizeof(line), f)) {
        char *bar = strchr(line, '|');
        char *cr;
        if (!bar) continue;
        *bar = '\0';
        cr = strchr(bar + 1, '\r'); if (!cr) cr = strchr(bar + 1, '\n');
        if (cr) *cr = '\0';
        {
            char nm[FRIEND_NAME], ip[FRIEND_IP];
            memcpy(nm, line, FRIEND_NAME - 1); nm[FRIEND_NAME - 1] = '\0';
            memcpy(ip, bar + 1, FRIEND_IP - 1); ip[FRIEND_IP - 1] = '\0';
            snprintf(g_frName[g_frCount], FRIEND_NAME, "%s", nm);
            snprintf(g_frIp[g_frCount], FRIEND_IP, "%s", ip);
        }
        g_frCount++;
    }
    fclose(f);
}

static void friends_save(void)
{
    char path[MAX_PATH];
    FILE *f;
    int i;
    friends_name(path, (int)sizeof(path));
    f = fopen(path, "wb");
    if (!f) return;
    for (i = 0; i < g_frCount; i++)
        fprintf(f, "%s|%s\n", g_frName[i], g_frIp[i]);
    fclose(f);
}

/* 把当前输入的 IP 存为好友：1=新存，0=重复/满了/IP 无效 */
static int friends_add(const char *ip)
{
    char name[FRIEND_NAME];
    int i;
    if (!ip || !ip[0]) return 0;
    for (i = 0; i < g_frCount; i++)
        if (strcmp(g_frIp[i], ip) == 0) return 0;
    if (g_frCount >= FRIEND_MAX) return 0;
    snprintf(name, FRIEND_NAME, "好友 %d", g_frCount + 1);
    snprintf(g_frName[g_frCount], FRIEND_NAME, "%s", name);
    snprintf(g_frIp[g_frCount], FRIEND_IP, "%s", ip);
    g_frSel = g_frCount;
    g_frCount++;
    friends_save();
    return 1;
}

/* 车库里买载具：1 = 买到了，0 = 没买（附原因写进 g_garMsg） */
static int garage_buy(int i)
{
    char buf[96];
    if (i < 0 || i >= VEHICLE_COUNT) return 0;
    if (veh_owned(i)) {
        snprintf(g_garMsg, sizeof(g_garMsg), "%s 已经买过了（游戏里按 %d 直接切）",
                 g_econ[i].cn, i + 1);
        return 0;
    }
    if (g_money < g_econ[i].price) {
        snprintf(g_garMsg, sizeof(g_garMsg), "钱不够：%s 要 $%d，还差 $%d（打掉敌人就有钱）",
                 g_econ[i].cn, g_econ[i].price, g_econ[i].price - g_money);
        return 0;
    }
    econ_add(-g_econ[i].price);
    g_unlocked |= (1u << i);
    snprintf(buf, sizeof(buf), "购买成功：%s  -$%d  剩 $%d",
             g_econ[i].cn, g_econ[i].price, g_money);
    strncpy(g_garMsg, buf, sizeof(g_garMsg) - 1);
    g_garMsg[sizeof(g_garMsg) - 1] = '\0';
    progress_save();
    return 1;
}

/* ---- 4.5：三种弹种（玩家按 X / 双人 P2 按 . 循环切换） ---- */
enum { AMMO_AP = 0, AMMO_HEAT, AMMO_HE, AMMO_COUNT };
typedef struct {
    const char *name;      /* 弹种名（HUD 显示） */
    const char *desc;      /* 特点说明 */
    float dmgMul;          /* 伤害倍率 */
    float spdMul;          /* 炮弹初速倍率 */
    float radiusMul;       /* 炮弹粗细倍率（视觉 + 命中体积） */
    float ricoCos;         /* 跳弹阈值：入射角余弦 < 这个值就跳弹（越小越不容易跳） */
    float splashR;         /* 命中溅射半径（0 = 没有溅射） */
    float splashMul;       /* 溅射伤害 = 主伤害 × 这个倍率 */
    unsigned color;        /* 炮弹颜色 */
} AmmoSpec;

static const AmmoSpec g_ammo[AMMO_COUNT] = {
    /* AP 穿甲弹：伤害 1.0×、初速最快 1.15×、最容易被弹开（倾角超过约 65° 就跳） */
    { "AP",   "fast, bounces easily", 1.00f, 1.15f, 0.90f, 0.42f,   0.0f, 0.00f, RGB32(235, 240, 255) },
    /* HEAT 破甲弹：伤害 1.30×、弹速 0.85×、几乎不跳弹、带小范围溅射 */
    { "HEAT", "hard-hitting, rarely bounces", 1.30f, 0.85f, 1.15f, 0.12f,  60.0f, 0.35f, RGB32(255, 150, 90) },
    /* HE 高爆弹：直击伤害 0.72×，但爆炸溅射半径大（115），完全不会跳弹 */
    { "HE",   "big splash, never bounces", 0.72f, 0.75f, 1.45f, 0.00f, 115.0f, 0.55f, RGB32(255, 214, 96) },
};

#define PLAYER_SPEC     1       /* 单人默认：中型 */
#define IFV_SPEC        4       /* 双人模式 P2 默认：步战车 */
#define BMPT_SPEC       5
#define CM25_SPEC       6
#define ATGM_SPEC       14      /* 4.9 替换 IS-3：第二辆反坦克导弹车 */
#define SPAA_SPEC       7
#define T34_SPEC        8       /* 4.8 新增：三种经典坦克 */
#define TIGER_SPEC      9
#define T59_SPEC        10
/* 4.4 CM25 制导导弹：飞得慢、能拐弯（玩家用准星牵着走，敌人追玩家），威力巨大 */
#define MSL_TURN_PLAYER  2.30f     /* 玩家导弹每秒最多转 2.3 弧度（约 132°/s） */
#define MSL_TURN_ENEMY   1.30f     /* 敌人导弹拐得慢，能躲、能绕建筑甩掉 */
#define MSL_THRUST_PLAYER 150.0f
#define MSL_THRUST_ENEMY   90.0f

/* 两辆导弹车（CM25 / ATGM）共用制导导弹逻辑 */
static int is_missile_spec(int spec)
{
    return spec == CM25_SPEC || spec == ATGM_SPEC;
}

/* ---- 6 架可操控的二战飞机（约 1940 年代） ---- */
typedef struct {
    const char *name;
    int         year;
    float       hp;
    float       speed;       /* 满油门最高速度 */
    float       turn;        /* 每秒转多少弧度 */
    float       fireCd;
    float       damage;
    float       bulletSpeed;
    float       radius;
    float       vsGround;    /* 对地攻击伤害倍率：战斗机刮痧，IL-2 强击机加倍 */
    int         score;
    unsigned    body, trim;
    /* 4.3 新增：炸弹 / 火箭弹（每架飞机挂的都不一样） */
    float       bombDmg;     /* 一枚炸弹的爆炸伤害 */
    float       rocketDmg;   /* 一发火箭弹的伤害 */
    int         rockets;     /* 一次齐射打几发火箭弹 */
} PlaneSpec;

/* 4.3 手感重调：速度降到 185~290 px/s、转向提高到 2.5~3.8 rad/s，
 * 转弯半径 = 速度/转向 = 55~105 像素 —— 原来 190 像素的半径会让两架飞机
 * 你追我赶绕同一个圈死锁，谁也咬不到谁的尾巴（上一版空战“没法正常打”的原因）。 */
static const PlaneSpec g_planes[PLANE_COUNT] = {
    /* 0 喷火 Spitfire（英国 1940）：均衡狗斗机（4.4 机炮/炸弹/火箭伤害全部上调约 25%） */
    { "SPITFIRE", 1940, 130.0f, 235.0f, 3.3f, 0.10f, 6.5f, 880.0f, 22.0f, 0.35f, 100,
      RGB32(126, 144, 88), RGB32(52, 66, 38), 135.0f, 70.0f, 2 },
    /* 1 Bf 109（德国 1937/39）：速度快、机炮狠 */
    { "Bf109",    1939, 120.0f, 255.0f, 3.0f, 0.09f, 7.5f, 920.0f, 21.0f, 0.40f, 110,
      RGB32(152, 158, 142), RGB32(72, 76, 68), 130.0f, 65.0f, 2 },
    /* 2 零式 Zero（日本 1940）：极灵活、皮薄 */
    { "ZERO",     1940,  95.0f, 215.0f, 3.8f, 0.10f, 5.0f, 860.0f, 20.0f, 0.30f,  90,
      RGB32(214, 206, 166), RGB32(122, 44, 32),  120.0f, 60.0f, 2 },
    /* 3 P-51 野马（美国 1942）：最快、火力猛 */
    { "P-51",     1942, 140.0f, 275.0f, 2.9f, 0.08f, 7.5f, 960.0f, 22.0f, 0.45f, 130,
      RGB32(196, 200, 206), RGB32(170, 52, 40), 165.0f, 75.0f, 4 },
    /* 4 伊尔-2 IL-2（苏联 1941）：装甲最厚、慢，但打地面超疼（支援首选，炸弹火箭最多） */
    { "IL-2",     1941, 220.0f, 185.0f, 2.5f, 0.12f, 9.0f, 820.0f, 24.0f, 1.30f, 140,
      RGB32(84, 104, 70), RGB32(40, 52, 34), 200.0f, 105.0f, 4 },
    /* 5 F4U 海盗（美国 1940 首飞）：高速重战机 */
    { "F4U",      1940, 150.0f, 290.0f, 2.7f, 0.085f, 7.5f, 940.0f, 22.0f, 0.45f, 150,
      RGB32(58, 80, 116), RGB32(30, 42, 64), 175.0f, 80.0f, 4 },
};

static int     g_score;
static int     g_kills;
static int     g_gameMode = GM_TANK;         /* GM_TANK 坦克对局 / GM_AIR 空战模式 */
static int     g_planeSel = 3;               /* 当前选的飞机（默认 P-51，支援也用它） */
static Entity *g_airPlayer;                  /* 空战模式里的玩家飞机 */
static Entity *g_supPlane;                   /* 坦克对局里叫出来的支援飞机 */
static int     g_airSupport;                 /* 1 = 正在天上开支援飞机 */
static float   g_supCd;                      /* 支援冷却（秒） */
static float   g_spaaAim;                    /* 防空车瞄准角（备用） */
static int     g_airTier;                    /* 已经刷了多少架敌机 / 多少波 */
static float   g_airSpawnT;                  /* 敌机 / 防空车补刷倒计时 */
static float   g_patrolRespawnT;             /* 陆战巡逻机被打下来后的补刷倒计时 */
static float   g_patrolAttackT;              /* 陆战巡逻机上一次攻击到现在的时间（调试用） */
static int     g_pHp[MAX_PLAYERS];           /* 每个玩家的血量 */
static int     g_pMaxHp[MAX_PLAYERS];        /* 每个玩家的最大血量 */
static char    g_pNotice[MAX_PLAYERS][48];   /* 每个玩家最近一条模块提示 */
static float   g_pNoticeT[MAX_PLAYERS];
static unsigned g_pNoticeCol[MAX_PLAYERS];
/* ---- 4.5：弹种 / AI 队友 / 慢节奏刷新 ---- */
static int     g_pAmmo[MAX_PLAYERS];         /* 每个玩家当前弹种：AMMO_AP / HEAT / HE */
#define PLAYER_RESPAWN_TIME 8.0f             /* 复活规则：玩家阵亡后几秒重生 */
static float   g_pDeadT[MAX_PLAYERS];        /* 玩家阵亡倒计时（>0 = 等着重生） */
static int     g_pSpecSel[MAX_PLAYERS];      /* 重生沿用的出战载具序号 */
static Entity *g_allies[MAX_ALLIES];         /* AI 队友指针（死了对应 active=0） */
static int     g_allyEnabled = 1;            /* 1 = 坦克对局自动带 2 个 AI 队友（自检旧用例里临时关掉） */
static float   g_allyDeadT[MAX_ALLIES];      /* 每个队友格子各自的阵亡重生倒计时（互不影响） */
static float   g_enemySpawnT;                /* 慢节奏：敌车被击毁后隔几秒才补刷下一辆 */

/* ---- 4.9 匹配模式状态 ---- */
static int     g_matchActive = 0;     /* 当前对局是不是匹配模式 */
static int     g_matchTeam = 3;       /* 每队人数：3（3v3）或 5（5v5） */
static int     g_matchRule = MATCH_RULE_RESPAWN;  /* 0 歼灭 / 1 复活 */
static int     g_matchMapSel = 0;     /* 进图前选定的地图 */
static int     g_matchVehSel = 1;     /* 开战前选定的出战载具 */
static int     g_matchAllyCount = 2;  /* 本局 AI 队友数量（= 队伍人数 - 1） */
static float   g_matchQueueT = 0.0f;  /* 排队倒计时（剩余秒） */
static int     g_matchQueued = 0;     /* 是否正在排队 */
static float   g_matchFillT = 0.0f;    /* 本地模拟匹配：填 AI 的计时 */
static int     g_matchRow = 0;        /* 匹配界面当前选中的行（地图/战车/规则/队伍） */

static int     g_state;          /* 0=游戏中 1=结束 */
static float   g_aim;
static float   g_flash;
static float   g_shake;
static float   g_shakeX, g_shakeY;
static int     g_debug;
static float   g_fps;
static int     g_enemyMax;
static int     g_spawnSeq;

/* ---- 4.6 在线联机：联机状态 + 主机端保存的客户端输入（网络层在 10.5 节实现） ---- */
enum { NET_OFF = 0, NET_HOST, NET_CLIENT };
static int     g_netMode = NET_OFF;      /* 0 单机/本地，1 主机（房主=P1），2 客户端（P2） */
static int     g_netHasPeer;             /* 主机端：客户端是否在线 */
static int     g_netPeerLost;            /* 对方掉线 / 离开 */
static char    g_netLostMsg[72];         /* 掉线时屏幕上的提示 */
static float   g_netPing;                /* 客户端：到主机的往返延迟（毫秒） */
typedef struct {
    float    aimX, aimY;     /* 客户端鼠标在世界里的坐标（主机拿它当 P2 炮塔目标） */
    float    ax, ay;         /* 移动输入 -1..1 */
    int      fire;           /* 1 = 开火键按住 */
    unsigned ammoSeq;        /* 按 X 切弹种的累计次数（带序号，丢包也不丢事件） */
    unsigned specSeq;        /* 按 1-9/0/- 换车的累计次数 */
    unsigned char specVal;   /* 要换的车 0..7 */
    unsigned restartSeq;     /* 按 R 重开的累计次数 */
} NetInputState;
static NetInputState g_netIn;

static void reset_game(void);
static void upd_bullet(Entity *e, float dt);
static void upd_tank(Entity *e, float dt);
static void upd_ally(Entity *e, float dt);
static void player_switch_vehicle(int spec);
static void player_switch_vehicle_pid(int pid, int spec);
static void render_menu(void);
static void upd_plane_player(Entity *e, float dt);
static void upd_plane_enemy(Entity *e, float dt);
static void upd_spaa(Entity *e, float dt);
static void spawn_air_enemy(void);
static void spawn_spaa(void);
static void air_support_toggle(void);
static void player_switch_plane(int spec);
static void  bomb_drop(Entity *e);
static void  plane_fire_rockets(Entity *e);
static void  upd_bomb(Entity *e, float dt);
static void  splash_damage(float x, float y, float radius, float dmg, int team);
static void  splash_damage_x(float x, float y, float radius, float dmg, int team, int moduleHit);
static void  spawn_patrol_plane(int idx);
static void  upd_plane_patrol(Entity *e, float dt);
static void draw_plane(const Entity *e);
static void hud_notice(const char *txt, unsigned col, float t);
static void damage_plane(Entity *p, float dmg);
static Entity *nearest_player_plane(float x, float y);
static Entity *spawn_plane(int spec, int team, float x, float y, float heading);
/* 4.8：HUD 里的中文（关卡名）要提前声明，定义在第 11 节文本绘制那里 */
static void draw_utf8_w(int x, int y, const char *s, unsigned col, int big);
static void draw_utf8_w_c(int cx, int y, const char *s, unsigned col, int big);
static void menu_backdrop(void);      /* 4.8：选关界面比主菜单先定义 */

/* 4.7：一局结束（所有玩家阵亡 / 空战被击落）——发结算工资、存盘、延迟弹车库
 * 联机（房主/客户端）不自动弹车库，免得把对方的战场一起卡住 */
static void match_end(void)
{
    int before = g_money;
    g_state = 1;
    match_payout();
    progress_save();
    g_lastPayout = g_money - before;
    if (g_netMode == NET_OFF) g_shopDelay = 2.6f;
    else g_shopDelay = -1.0f;
}

/* ---------- 9.0 残骸 ---------- */

typedef struct {
    int   active;
    float x, y;
    float heading, aim;
    int   spec;
    float life;
    float smokeAcc;
} Wreck;

static Wreck g_wreck[MAX_WRECKS];

static void add_wreck(const Entity *e)
{
    int i, slot = -1;
    for (i = 0; i < MAX_WRECKS; i++) {
        if (!g_wreck[i].active) { slot = i; break; }
    }
    if (slot < 0) {
        /* 满了就顶掉剩余时间最短的那一具 */
        float best = 1e9f;
        slot = 0;
        for (i = 0; i < MAX_WRECKS; i++)
            if (g_wreck[i].life < best) { best = g_wreck[i].life; slot = i; }
    }
    g_wreck[slot].active  = 1;
    g_wreck[slot].x       = e->x;
    g_wreck[slot].y       = e->y;
    g_wreck[slot].heading = e->heading;
    g_wreck[slot].aim     = e->aim;
    g_wreck[slot].spec    = e->spec;
    g_wreck[slot].life    = 26.0f;
    g_wreck[slot].smokeAcc = 0.0f;
}

static void wreck_clear(void)
{
    memset(g_wreck, 0, sizeof(g_wreck));
}

/* ---------- 9.1 爆炸小工具 ---------- */

static void explode(float x, float y, unsigned color, int n, float speed, float shake)
{
    int i;
    burst(x, y, n, color, speed);
    burst(x, y, n / 3, RGB32(255, 240, 200), speed * 1.4f);
    burst(x, y, n / 2, RGB32(70, 66, 62), speed * 0.6f);

    /* 火球核心：一团亮橙色光斑 + 白芯，慢慢散开 */
    par_spawn_g(x, y, 0.0f, 0.0f, 0.30f, 18.0f + (float)n * 0.45f, RGB32(255, 168, 70), 0.0f);
    par_spawn_g(x, y, 0.0f, 0.0f, 0.24f, 11.0f + (float)n * 0.28f, RGB32(255, 205, 120), 0.0f);
    par_spawn_g(x, y, 0.0f, 0.0f, 0.18f,  9.0f + (float)n * 0.22f, RGB32(255, 244, 214), 0.0f);

    /* 爆炸火星：又快又亮，带一点下落 */
    for (i = 0; i < n / 2; i++) {
        float a = randf_range(0.0f, 2.0f * PI_F);
        float s = randf_range(speed * 0.7f, speed * 1.9f);
        par_spawn_g(x, y, cosf(a) * s, sinf(a) * s,
                    randf_range(0.25f, 0.55f), randf_range(1.2f, 2.2f),
                    (i & 1) ? RGB32(255, 236, 170) : RGB32(255, 150, 60), 90.0f);
    }

    /* 碎片：大块深色，飞得慢、掉得快 */
    for (i = 0; i < n / 4; i++) {
        float a = randf_range(0.0f, 2.0f * PI_F);
        float s = randf_range(speed * 0.3f, speed * 0.9f);
        par_spawn_g(x, y, cosf(a) * s, sinf(a) * s,
                    randf_range(0.6f, 1.1f), randf_range(2.2f, 4.4f),
                    (i & 1) ? RGB32(52, 48, 44) : RGB32(30, 26, 24), 520.0f);
    }

    /* 冲击波光环：外圈橙色；大爆炸再加白芯圈和更大的外圈 */
    ring_spawn(x, y, 6.0f, speed * 0.40f + 30.0f, 0.42f, RGB32(255, 200, 120), 4.0f);
    if (n >= 30) {
        ring_spawn(x, y,  2.0f, speed * 0.30f, 0.30f, RGB32(255, 255, 240), 3.0f);
        ring_spawn(x, y, 10.0f, speed * 0.62f, 0.55f, RGB32(255, 130, 60), 5.0f);
    }
    if (shake > g_shake) g_shake = shake;

    /* 4.4 爆炸冲击波：半径 130 内的坦克会被往外推一下（离得越近推得越猛） */
    {
        int j;
        const float R = 130.0f;
        for (j = 0; j < MAX_ENTITIES; j++) {
            Entity *t = &g_ent[j];
            float dx, dy, d, f;
            if (!t->active || (t->type != T_TANK && t->type != T_PLAYER)) continue;
            dx = t->x - x; dy = t->y - y; d = lenf(dx, dy);
            if (d > R || d < 0.01f) continue;
            f = (1.0f - d / R) * 95.0f;
            t->vx += dx / d * f;
            t->vy += dy / d * f;
        }
    }
}

/* 开火炮口特效：小冲击波 + 炮口烟 + 前喷火星 */
static void muzzle_fx(float x, float y, float ang, float size)
{
    float ca = cosf(ang), sa = sinf(ang);
    int i;
    ring_spawn(x + ca * 6.0f, y + sa * 6.0f, 3.0f, 16.0f + size * 14.0f, 0.14f,
               RGB32(255, 228, 156), 2.4f);
    /* 炮口烟：几团灰白烟往前飘、慢慢变淡 */
    for (i = 0; i < 3; i++) {
        float a = ang + randf_range(-0.38f, 0.38f);
        float s = randf_range(60.0f, 150.0f);
        par_spawn_g(x + ca * 10.0f, y + sa * 10.0f, cosf(a) * s, sinf(a) * s,
                    randf_range(0.35f, 0.7f), randf_range(3.0f, 5.0f),
                    RGB32(150, 146, 140), -30.0f);
    }
    /* 向前喷的火星 */
    for (i = 0; i < 4; i++) {
        float a = ang + randf_range(-0.22f, 0.22f);
        float s = randf_range(260.0f, 540.0f);
        par_spawn_g(x, y, cosf(a) * s, sinf(a) * s,
                    randf_range(0.10f, 0.22f), randf_range(1.2f, 2.2f),
                    (i & 1) ? RGB32(255, 244, 190) : RGB32(255, 190, 90), 0.0f);
    }
}

/* 炮弹命中的火花和冲击环 */
static void impact_fx(float x, float y, unsigned color, int heavy)
{
    int i, n = heavy ? 12 : 7;
    ring_spawn(x, y, 2.0f, heavy ? 32.0f : 18.0f, 0.22f, color, 2.0f);
    for (i = 0; i < n; i++) {
        float a = randf_range(0.0f, 2.0f * PI_F);
        float s = randf_range(160.0f, heavy ? 620.0f : 420.0f);
        par_spawn_g(x, y, cosf(a) * s, sinf(a) * s,
                    randf_range(0.12f, 0.34f), randf_range(1.2f, 2.6f),
                    (i & 1) ? color : RGB32(255, 246, 210), 120.0f);
    }
}

/* ---------- 9.1b 模块化损伤系统 ---------- */

static const char *g_modNames[MOD_COUNT] = { "ENGINE", "TRACKS", "GUN", "TURRET", "AMMO RACK" };

static void destroy_tank_scored(Entity *t, int detonated);
static void player_die(Entity *p);

/* 按车型血量给 5 个模块分配耐久：车越重，模块越结实（弹药架最脆） */
static void modules_init(Entity *e, float baseHp)
{
    int m;
    float f[MOD_COUNT];
    f[MOD_ENGINE] = 30.0f + baseHp * 0.18f;
    f[MOD_TRACKS] = 34.0f + baseHp * 0.12f;
    f[MOD_GUN]    = 26.0f + baseHp * 0.10f;
    f[MOD_TURRET] = 30.0f + baseHp * 0.10f;
    f[MOD_AMMO]   = 22.0f + baseHp * 0.08f;
    for (m = 0; m < MOD_COUNT; m++) {
        e->modMax[m]  = f[m];
        e->modHp[m]   = f[m];
        e->modHurt[m] = 0.0f;
        e->repairT[m] = 0.0f;
    }
}

static int mod_ok(const Entity *e, int m)
{
    return e->modHp[m] > 0.0f;
}

/* 发动机 / 履带损坏后的速度倍率 */
static float tank_speed_mul(const Entity *e)
{
    float mul = 1.0f;
    if (!mod_ok(e, MOD_ENGINE)) mul *= 0.45f;
    if (!mod_ok(e, MOD_TRACKS)) mul *= 0.40f;
    return mul;
}

static void module_notice(Entity *e, const char *txt, unsigned col)
{
    if (e->type == T_PLAYER) {
        int pid = (e->pid >= 0 && e->pid < MAX_PLAYERS) ? e->pid : 0;
        snprintf(g_pNotice[pid], sizeof(g_pNotice[pid]), "%.47s", txt);
        g_pNoticeT[pid] = 2.0f;
        g_pNoticeCol[pid] = col;
    } else {
        snprintf(e->notice, sizeof(e->notice), "%.31s", txt);
        e->noticeT = 1.6f;
        e->noticeCol = col;
    }
}

/* 根据炮弹落点判断打中了哪个模块：
 *   车体两侧  → 履带
 *   车尾      → 发动机 / 弹药架
 *   炮塔一圈  → 火炮 / 炮塔座圈 / 弹药架
 *   车体中前  → 炮塔座圈 / 火炮 / 弹药架 / 履带 */
static int module_pick(const Entity *t, float hx, float hy)
{
    const TankShape *sh = &g_shape[t->spec];
    float dx = hx - t->x, dy = hy - t->y;
    float c = cosf(t->heading), s = sinf(t->heading);
    float lx =  dx * c + dy * s;     /* 沿车体：正 = 车头，负 = 车尾 */
    float ly = -dx * s + dy * c;     /* 横向 */
    float r  = randf();

    if (fabsf(ly) > sh->hw * 0.55f && fabsf(lx) < sh->hl * 0.80f)
        return MOD_TRACKS;

    if (lx < -sh->hl * 0.20f) {
        if (r < 0.55f) return MOD_ENGINE;
        if (r < 0.92f) return MOD_AMMO;
        return MOD_TRACKS;
    }

    if (lenf(dx, dy) < sh->turret * 1.35f) {
        if (r < 0.40f) return MOD_GUN;
        if (r < 0.75f) return MOD_TURRET;
        if (r < 0.90f) return MOD_AMMO;
        return MOD_ENGINE;
    }

    if (r < 0.45f) return MOD_TURRET;
    if (r < 0.75f) return MOD_GUN;
    if (r < 0.90f) return MOD_AMMO;
    return MOD_TRACKS;
}

static void module_break(Entity *t, int m)
{
    if (m == MOD_AMMO) {
        /* 弹药架殉爆：大爆炸 + 直接击毁 */
        module_notice(t, "AMMO RACK DETONATION!", RGB32(255, 150, 60));
        explode(t->x, t->y, RGB32(255, 170, 70), 70, 640.0f, 15.0f);
        explode(t->x, t->y, RGB32(255, 240, 200), 36, 500.0f, 10.0f);
        if (t->type == T_PLAYER) {
            int pid = (t->pid >= 0 && t->pid < MAX_PLAYERS) ? t->pid : 0;
            g_pHp[pid] = 0;
            player_die(t);
        } else {
            destroy_tank_scored(t, 1);
        }
        return;
    }
    t->repairT[m] = MOD_REPAIR_TIME;
    {
        char buf[32];
        snprintf(buf, sizeof(buf), "%s DESTROYED!", g_modNames[m]);
        module_notice(t, buf, RGB32(255, 110, 90));
    }
    burst(t->x, t->y, 9, RGB32(255, 180, 90), 210.0f);
}

/* 一发炮弹打中 t：先按落点挑模块，再扣模块耐久，归零就触发损坏效果 */
static void module_on_hit(Entity *t, float dmg, float hx, float hy)
{
    int m = module_pick(t, hx, hy);
    float md = dmg * MOD_DMG_FACTOR;
    int k;

    /* 挑中的模块已经坏了：顺延到下一个还完好的模块，别让模块伤害白吃 */
    if (t->modHp[m] <= 0.0f) {
        int pick = -1;
        for (k = 1; k < MOD_COUNT; k++) {
            int mm = (m + k) % MOD_COUNT;
            if (t->modHp[mm] > 0.0f) { pick = mm; break; }
        }
        if (pick < 0) return;        /* 五个模块全坏了，只吃车体伤害 */
        m = pick;
    }

    t->modHurt[m] = 0.22f;
    t->modHp[m] -= md;
    if (t->modHp[m] <= 0.0f) {
        t->modHp[m] = 0.0f;
        module_break(t, m);
    } else if (t->modHp[m] < t->modMax[m] * 0.5f) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%s HIT", g_modNames[m]);
        module_notice(t, buf, RGB32(255, 214, 120));
    }
}

/* 每帧维护模块：闪白计时、野地抢修、头顶提示计时 */
static void modules_update(Entity *e, float dt)
{
    int m;
    for (m = 0; m < MOD_COUNT; m++) {
        if (e->modHurt[m] > 0.0f) e->modHurt[m] -= dt;
        if (e->modMax[m] > 0.0f && e->modHp[m] <= 0.0f) {
            e->repairT[m] -= dt;
            if (e->repairT[m] <= 0.0f) {
                char buf[32];
                e->modHp[m] = e->modMax[m] * 0.5f;
                e->modHurt[m] = 0.22f;
                snprintf(buf, sizeof(buf), "%s REPAIRED", g_modNames[m]);
                module_notice(e, buf, RGB32(130, 230, 150));
            }
        }
    }
    if (e->noticeT > 0.0f) e->noticeT -= dt;

    /* 发动机被打坏：车尾一直冒黑烟，偶尔冒火星 */
    if (e->active && e->modMax[MOD_ENGINE] > 0.0f && e->modHp[MOD_ENGINE] <= 0.0f) {
        e->engSmokeAcc += dt * 16.0f;
        while (e->engSmokeAcc > 1.0f) {
            float back = e->heading + PI_F + randf_range(-0.4f, 0.4f);
            float bx = e->x + cosf(back) * e->r * 0.85f;
            float by = e->y + sinf(back) * e->r * 0.85f;
            e->engSmokeAcc -= 1.0f;
            par_spawn_g(bx, by, cosf(back) * randf_range(20.0f, 60.0f),
                        sinf(back) * randf_range(20.0f, 60.0f),
                        randf_range(0.6f, 1.2f), randf_range(4.0f, 7.0f),
                        (randf() < 0.30f) ? RGB32(64, 62, 60) : RGB32(38, 36, 36), -42.0f);
            if (randf() < 0.25f)
                par_spawn_g(bx, by, randf_range(-90.0f, 90.0f), randf_range(-120.0f, 20.0f),
                            randf_range(0.2f, 0.45f), randf_range(1.2f, 2.0f),
                            RGB32(255, 170, 70), 160.0f);
        }
    }
}

/* ---------- 9.2 玩家 ---------- */

static void upd_player(Entity *e, float dt)
{
    const PlayerSpec *ps = &g_playerSpecs[e->spec];
    int pid = (e->pid == 1) ? 1 : 0;
    float ax = 0.0f, ay = 0.0f, l, spd;
    int fireHeld = 0;

    if (e->hurt > 0.0f) e->hurt -= dt;
    if (e->muzzle > 0.0f) e->muzzle -= dt;
    modules_update(e, dt);

    /* 坦克对局里开着支援机：P1 的坦克原地停稳等人回来，不受键盘控制 */
    if (g_airSupport && pid == 0) {
        e->vx *= 0.80f;
        e->vy *= 0.80f;
        e->x += e->vx * dt;
        e->y += e->vy * dt;
        return;
    }

    /* 两个玩家的按键互不抢：
     *   P1：W A S D 移动，鼠标瞄准，鼠标左键 / 空格 开火
     *   P2：↑ ↓ ← → 移动（炮塔跟着移动方向转），回车 开火
     * 单人模式下方向键也归 P1 用（和原版一样）
     * 4.6 在线联机：主机端的 P2 由网络输入驱动（客户端发来的 WASD + 鼠标瞄准 + 开火） */
    if (pid == 0) {
        if (key_down('A') || (g_numPlayers < 2 && key_down(VK_LEFT)))  ax -= 1.0f;
        if (key_down('D') || (g_numPlayers < 2 && key_down(VK_RIGHT))) ax += 1.0f;
        if (key_down('W') || (g_numPlayers < 2 && key_down(VK_UP)))    ay -= 1.0f;
        if (key_down('S') || (g_numPlayers < 2 && key_down(VK_DOWN)))  ay += 1.0f;
    } else if (g_netMode == NET_HOST) {
        ax = g_netIn.ax;
        ay = g_netIn.ay;
    } else {
        if (key_down(VK_LEFT))  ax -= 1.0f;
        if (key_down(VK_RIGHT)) ax += 1.0f;
        if (key_down(VK_UP))    ay -= 1.0f;
        if (key_down(VK_DOWN))  ay += 1.0f;
    }

    l = lenf(ax, ay);
    if (l > 0.0f) { ax /= l; ay /= l; }

    /* 4.4 更贴近现实的坦克运动学：
     *   - 车体不能瞬间掉头：按最大转向角速度把车头拧向想去的方向（速度越快转得越慢，原地也能慢慢转）
     *   - 只能沿车头方向加速（有惯性，起步要时间）
     *   - 履带抓地：横向侧滑速度被地面摩擦很快吃掉，不会横着漂移
     *   - 松开按键后靠阻力慢慢滑停，有制动距离
     * 发动机 / 履带坏了：最高速度和转向速度一起打折 */
    spd = ps->speed * tank_speed_mul(e);
    {
        float ch = cosf(e->heading), sh = sinf(e->heading);
        float fwd = e->vx * ch + e->vy * sh;           /* 沿车头方向的速度 */
        float lat = -e->vx * sh + e->vy * ch;          /* 横向侧滑速度 */
        float curSpd = fabsf(fwd);

        if (l > 0.0f) {
            float want = atan2f(ay, ax);
            float diff = want - e->heading;
            float maxTurn, throttle;
            while (diff >  PI_F) diff -= 2.0f * PI_F;
            while (diff < -PI_F) diff += 2.0f * PI_F;
            maxTurn = 3.4f - 1.2f * clampf(curSpd / maxf(1.0f, spd), 0.0f, 1.0f);
            if (!mod_ok(e, MOD_TRACKS)) maxTurn *= 0.55f;
            e->heading += clampf(diff, -maxTurn * dt, maxTurn * dt);
            ch = cosf(e->heading); sh = sinf(e->heading);
            /* 车头转了以后，把速度重新投影到新的车头 / 侧面方向 */
            {
                float f2 = e->vx * ch + e->vy * sh;
                float l2 = -e->vx * sh + e->vy * ch;
                fwd = f2; lat = l2;
            }
            throttle = clampf(cosf(diff), 0.25f, 1.0f);   /* 方向差太多时先减速再转向 */
            fwd += spd * 2.8f * dt * throttle;
            if (fwd > spd) fwd = spd;
            fwd *= 1.0f - 0.55f * dt;                      /* 滚动阻力 */
        } else {
            fwd *= 1.0f - 1.7f * dt;                       /* 松开油门：慢慢制动滑停 */
        }
        if (fwd < -spd * 0.30f) fwd = -spd * 0.30f;        /* 被撞 / 后坐力顶退的上限 */
        lat *= 1.0f - 9.5f * dt;                           /* 履带抓地：侧滑几乎立刻消失 */
        e->vx = ch * fwd - sh * lat;
        e->vy = sh * fwd + ch * lat;
        e->odo += fabsf(fwd) * dt;
    }

    e->x += e->vx * dt;
    e->y += e->vy * dt;

    resolve_walls(e);
    if (e->x - e->r < 0.0f)                { e->x = e->r;               e->vx = 0.0f; }
    if (e->x + e->r > g_level->worldW)     { e->x = g_level->worldW - e->r; e->vx = 0.0f; }
    if (e->y - e->r < 0.0f)                { e->y = e->r;               e->vy = 0.0f; }
    if (e->y + e->r > g_level->worldH)     { e->y = g_level->worldH - e->r; e->vy = 0.0f; }

    spd = lenf(e->vx, e->vy);

    /* 炮塔：P1 跟鼠标（很跟手）；P2 跟着移动方向转（停下就保持方向）。
     * 炮塔座圈坏了就转得极慢 */
    if (pid == 0) {
        g_aim = atan2f(((float)g_mouseY + g_camY) - e->y,
                       ((float)g_mouseX + g_camX) - e->x);
        e->aim = angle_lerp(e->aim, g_aim,
                            clampf(dt * (mod_ok(e, MOD_TURRET) ? 24.0f : 2.2f), 0.0f, 1.0f));
        fireHeld = g_mouseDown || key_down(VK_SPACE);
    } else if (g_netMode == NET_HOST) {
        /* 在线联机：P2 炮塔跟客户端鼠标（世界坐标）转，鼠标左键开火 */
        g_aim = atan2f(g_netIn.aimY - e->y, g_netIn.aimX - e->x);
        e->aim = angle_lerp(e->aim, g_aim,
                            clampf(dt * (mod_ok(e, MOD_TURRET) ? 24.0f : 2.2f), 0.0f, 1.0f));
        fireHeld = g_netIn.fire;
    } else {
        if (l > 0.0f) {
            float moveDir = atan2f(ay, ax);
            e->aim = angle_lerp(e->aim, moveDir,
                                clampf(dt * (mod_ok(e, MOD_TURRET) ? 14.0f : 2.2f), 0.0f, 1.0f));
        }
        fireHeld = key_down(VK_RETURN);
    }

    /* 履带扬尘 */
    if (spd > 90.0f) {
        e->dustAcc += dt * 12.0f;
        while (e->dustAcc > 1.0f) {
            float back = e->heading + PI_F + randf_range(-0.5f, 0.5f);
            e->dustAcc -= 1.0f;
            par_spawn_g(e->x + cosf(back) * e->r * 0.9f,
                        e->y + sinf(back) * e->r * 0.9f,
                        cosf(back) * 30.0f, sinf(back) * 30.0f,
                        randf_range(0.25f, 0.6f), randf_range(2.0f, 4.0f),
                        RGB32(96, 88, 70), -20.0f);
        }
    } else {
        e->dustAcc = 0.0f;
    }

    if (e->cooldown > 0.0f) e->cooldown -= dt;
    if (fireHeld && e->cooldown <= 0.0f) {
        if (!mod_ok(e, MOD_GUN)) {
            module_notice(e, "GUN DESTROYED - CANNOT FIRE", RGB32(255, 110, 90));
        } else {
            Entity *b = spawn(T_BULLET);
            if (b) {
                float ca = cosf(e->aim), sa = sinf(e->aim);
                b->x = e->x + ca * (e->r + 16.0f);
                b->y = e->y + sa * (e->r + 16.0f);
                b->vx = ca * ps->bulletSpeed;
                b->vy = sa * ps->bulletSpeed;
                b->r = 4.5f;
                b->life = 1.6f;
                b->team = 0;
                b->damage = ps->damage;
                b->color = COLOR_BULLET;
                if (is_missile_spec(e->spec)) {
                    /* 陶式导弹：慢、可制导、命中大爆炸 + 溅射，威力巨大 */
                    b->r = 7.0f;
                    b->life = 6.5f;
                    b->heavy = 1;
                    b->vsGround = 1.0f;
                    b->color = RGB32(255, 200, 110);
                    b->missile = 1;
                    b->turnRate = MSL_TURN_PLAYER;
                    b->thrust = MSL_THRUST_PLAYER;
                    b->maxSpeed = ps->bulletSpeed * 1.45f;    /* 越飞越快：230 → 最高约 335 */
                    b->mpid = pid;
                } else if (e->spec == SPAA_SPEC) {
                    /* 防空车高炮：对空伤害 ×3.5，打坦克很刮痧 */
                    b->dmgAir = ps->damage * 3.5f;
                    b->r = 4.0f;
                    b->color = RGB32(255, 170, 90);
                } else {
                    /* 4.5 弹种：坦克炮按当前弹种改伤害 / 初速 / 粗细 / 颜色，并带 shell 标记走跳弹判定 */
                    int am = (g_pAmmo[pid] >= 0 && g_pAmmo[pid] < AMMO_COUNT) ? g_pAmmo[pid] : AMMO_AP;
                    const AmmoSpec *as = &g_ammo[am];
                    b->shell = 1;
                    b->ammo = am;
                    b->damage = ps->damage * as->dmgMul;
                    b->vx *= as->spdMul;
                    b->vy *= as->spdMul;
                    b->r = 4.5f * as->radiusMul;
                    b->life = (as->spdMul < 1.0f) ? 2.0f : 1.6f;
                    b->color = as->color;
                }
                b->update = upd_bullet;
            }
            e->cooldown = ps->fireCd;
            e->muzzle = 0.07f;
            {
                float ma = 1.0f;
                if (is_missile_spec(e->spec)) ma = 1.6f;
                muzzle_fx(e->x + cosf(e->aim) * (e->r + 18.0f),
                          e->y + sinf(e->aim) * (e->r + 18.0f),
                          e->aim, g_shape[e->spec].barW * 0.16f * ma);
            }
            /* 4.4 后坐力：开炮把车往后推一点（炮越大推得越远；CM25 导弹发射反冲最大） */
            {
                float recoil = ps->damage * (is_missile_spec(e->spec) ? 0.55f : 0.45f);
                e->vx -= cosf(e->aim) * recoil;
                e->vy -= sinf(e->aim) * recoil;
            }
            if (g_shake < 2.5f) g_shake = 2.5f;
        }
    }
}

/* ---------- 9.3 子弹 ---------- */

static int any_player_alive(void)
{
    int i;
    for (i = 0; i < MAX_PLAYERS; i++)
        if (g_players[i] && g_players[i]->active && g_players[i]->type == T_PLAYER) return 1;
    return 0;
}

/* 敌人 AI 找最近的一个活着的玩家当目标（双人模式谁近打谁） */
static Entity *nearest_player(float x, float y)
{
    int i;
    Entity *best = NULL;
    float bd = 1e18f;
    /* 空战模式地面坦克不打飞机；坦克局里正开着支援机的 P1 坦克停火不挨打（双人时 P2 照常被追着打） */
    if (g_gameMode == GM_AIR) return NULL;
    for (i = 0; i < MAX_PLAYERS; i++) {
        Entity *p = g_players[i];
        float d;
        if (!p || !p->active || p->type != T_PLAYER) continue;
        if (g_airSupport && p->pid == 0) continue;
        d = lenf(p->x - x, p->y - y);
        if (d < bd) { bd = d; best = p; }
    }
    return best;
}

static void player_die(Entity *p)
{
    int pid, k;
    int respawnRule = (g_matchActive && g_matchRule == MATCH_RULE_RESPAWN);
    int otherAlive = 0, pending = 0;
    if (!p || !p->active) return;
    pid = (p->pid >= 0 && p->pid < MAX_PLAYERS) ? p->pid : 0;
    g_pHp[pid] = 0;
    p->hp = 0;
    explode(p->x, p->y, p->color, 44, 430.0f, 12.0f);
    add_wreck(p);
    p->active = 0;
    g_entCount--;
    /* 坦克被毁时人也没法继续开支援机了 */
    if (g_supPlane && g_supPlane->active) { g_supPlane->active = 0; g_entCount--; }
    g_supPlane = NULL;
    g_airSupport = 0;
    g_pSpecSel[pid] = p->spec;
    g_pDeadT[pid] = respawnRule ? PLAYER_RESPAWN_TIME : 0.0f;
    for (k = 0; k < MAX_PLAYERS; k++) {
        if (g_pDeadT[k] > 0.0f) pending = 1;
        if (k != pid && g_players[k] && g_players[k]->active) otherAlive = 1;
    }
    /* 还有活人或还有人在等重生 -> 接着打；全灭才结算 */
    if (respawnRule) {
        if (!otherAlive && !pending) match_end();
    } else {
        if (!any_player_alive()) match_end();
    }
}

static void damage_player(Entity *p, float dmg, float hx, float hy)
{
    int pid;
    if (g_state != 0 || !p || !p->active) return;
    if (g_camp) dmg *= camp_dmg_pct();     /* 4.8：闯关关卡的敌人伤害倍率 */
    pid = (p->pid >= 0 && p->pid < MAX_PLAYERS) ? p->pid : 0;
    g_pHp[pid] -= (int)dmg;
    if (g_pHp[pid] < 0) g_pHp[pid] = 0;
    p->hp = g_pHp[pid];
    g_flash = 0.25f;
    g_shake = 8.0f;
    p->hurt = 0.15f;
    if (g_pHp[pid] <= 0) {
        player_die(p);
        return;
    }
    module_on_hit(p, dmg, hx, hy);   /* 可能打坏模块，甚至打爆弹药架殉爆 */
    if (!p->active) return;
    if (p->hp <= 0) player_die(p);
}

/* 击毁一辆敌方坦克：加分、记击杀、爆炸、留残骸
 * detonated = 1 表示弹药架殉爆带走的（爆炸更大、闪白更强） */
static void destroy_tank_scored(Entity *t, int detonated)
{
    const TankSpec *sp;
    if (!t->active) return;
    sp = &g_specs[t->spec];
    /* 4.5：AI 队友被打爆不加分、不算击杀，只爆炸留残骸（等 ALLY_RESPAWN_TIME 后重新归队） */
    if (t->ally || t->team == 0) {
        int i;
        float_text_spawn(t->x, t->y - 30.0f, RGB32(255, 130, 110), 0, "ALLY DOWN!");
        explode(t->x, t->y, ally_body_col(sp->body), detonated ? 46 : 32,
                detonated ? 520.0f : 420.0f, detonated ? 12.0f : 7.0f);
        g_flash = detonated ? 0.26f : 0.15f;
        add_wreck(t);
        for (i = 0; i < MAX_ALLIES; i++) {
            if (g_allies[i] == t) g_allyDeadT[i] = ALLY_RESPAWN_TIME;
        }
        kill(t);
        return;
    }
    g_score += sp->score;
    g_kills++;
    /* 4.7 经济：击毁一辆敌车立刻进账（金额按型号，CM25 / BMPT 这种贵的赏金更高） */
    econ_bounty(g_econ[t->spec].bounty, t->x, t->y);
    /* 4.5 慢节奏：从击毁这一辆开始计时，到点才补刷下一辆 */
    g_enemySpawnT = ENEMY_RESPAWN_DELAY;
    /* 击杀飘字：金色大号 "+分数" 往上飘 */
    float_text_spawn(t->x, t->y - 30.0f, RGB32(255, 232, 130), 1, "+%d", sp->score);
    explode(t->x, t->y, sp->body, detonated ? 50 : 34,
            detonated ? 560.0f : 440.0f, detonated ? 14.0f : 8.0f);
    g_flash = detonated ? 0.30f : 0.18f;
    add_wreck(t);
    kill(t);
}

static void damage_tank(Entity *t, float dmg, float hx, float hy)
{
    if (!t->active) return;
    t->hp -= (int)dmg;
    t->hurt = 0.14f;
    if (t->hp <= 0) {
        destroy_tank_scored(t, 0);
        return;
    }
    /* 伤害飘字：打在敌人身上冒一个小号 "-伤害" */
    float_text_spawn(t->x + randf_range(-10.0f, 10.0f), t->y - 24.0f,
                     RGB32(255, 240, 200), 0, "-%d", (int)dmg);
    module_on_hit(t, dmg, hx, hy);
    if (!t->active) return;                 /* 弹药架殉爆可能已经把它带走了 */
    if (t->hp <= 0) destroy_tank_scored(t, 0);
}

/* ---- 4.5 跳弹判定 ----
 * 坦克炮打出的炮弹（shell=1）以大倾角（掠射）砸在装甲上会被弹开：不掉血、冒火花、飘 "RICOCHET!"
 * 哪块装甲挨打：看炮弹落在车体的正面/后面（沿车体朝向）还是侧面（垂直车体朝向）来定法线。
 * 入射角 = 炮弹方向与装甲法线的夹角，余弦越小越斜：AP 最容易被弹开（阈值 0.42），
 * HEAT 几乎不跳（0.12），HE 完全不会跳（0）。每颗炮弹最多跳 2 次，每次反弹速度 ×0.72。
 * 返回 1 = 跳弹了（子弹已反弹并挪到车外，调用方直接 return 不要杀子弹）。
 */
static int try_ricochet(Entity *e, Entity *t)
{
    const AmmoSpec *am;
    float sp, bx, by, ca, sa, dx, dy, lx, ly, nx, ny, dot, cosInc;
    if (!e->shell || e->missile || e->heavy || e->rocket) return 0;
    if (e->rico >= 2) return 0;
    if (e->ammo < 0 || e->ammo >= AMMO_COUNT) return 0;
    am = &g_ammo[e->ammo];
    if (am->ricoCos <= 0.0f) return 0;
    sp = lenf(e->vx, e->vy);
    if (sp < 1.0f) return 0;
    bx = e->vx / sp; by = e->vy / sp;
    ca = cosf(t->heading); sa = sinf(t->heading);
    dx = e->x - t->x; dy = e->y - t->y;
    lx = dx * ca + dy * sa;             /* 炮弹在车体坐标系里的前后位置 */
    ly = -dx * sa + dy * ca;            /* 左右位置 */
    if (fabsf(lx) >= fabsf(ly)) { nx = ca; ny = sa; }   /* 打的是正面 / 屁股装甲 */
    else                        { nx = -sa; ny = ca; }  /* 打的是侧面装甲 */
    dot = bx * nx + by * ny;
    cosInc = fabsf(dot);
    /* 4.8：T-34/85 的倾斜装甲等效更斜 —— 把入射余弦压掉一截，掠射更容易被弹开 */
    if (t->type == T_TANK && t->spec == T34_SPEC) cosInc *= 0.62f;
    if (cosInc >= am->ricoCos) return 0;

    /* 反射：v' = v - 2(v·n)n，速度衰减到 72% */
    e->vx = (e->vx - 2.0f * dot * nx) * 0.72f;
    e->vy = (e->vy - 2.0f * dot * ny) * 0.72f;
    e->rico++;
    if (e->life > 1.2f) e->life = 1.2f;
    /* 挪到装甲外面，免得下一帧又判定撞上同一辆车 */
    {
        float ns = lenf(e->vx, e->vy);
        if (ns > 0.01f) {
            e->x += e->vx / ns * (e->r + t->r + 6.0f);
            e->y += e->vy / ns * (e->r + t->r + 6.0f);
        } else {
            e->x += bx * (e->r + t->r + 6.0f);
            e->y += by * (e->r + t->r + 6.0f);
        }
    }
    burst(e->x, e->y, 10, RGB32(255, 238, 180), 320.0f);
    ring_spawn(e->x, e->y, 3.0f, 28.0f, 0.22f, RGB32(255, 230, 160), 2.2f);
    impact_fx(e->x, e->y, RGB32(255, 226, 150), 1);
    float_text_spawn(t->x, t->y - 40.0f, RGB32(255, 226, 150), 0, "RICOCHET!");
    if (g_shake < 1.4f) g_shake = 1.4f;
    return 1;
}

/* 4.5 弹种命中爆炸：HE / HEAT 炮弹打中东西时炸开，带范围溅射（队内不会误伤，只伤敌方） */
static void shell_splash(Entity *e, int team)
{
    const AmmoSpec *am;
    if (!e->shell || e->missile || e->ammo < 0 || e->ammo >= AMMO_COUNT) return;
    am = &g_ammo[e->ammo];
    if (am->splashR <= 0.0f) return;
    explode(e->x, e->y, am->color, e->ammo == AMMO_HE ? 22 : 16, am->splashR * 3.6f, e->ammo == AMMO_HE ? 5.0f : 3.5f);
    ring_spawn(e->x, e->y, 5.0f, am->splashR * 1.05f, 0.40f, am->color, 3.0f);
    if (g_shake < (e->ammo == AMMO_HE ? 4.5f : 3.5f)) g_shake = (e->ammo == AMMO_HE ? 4.5f : 3.5f);
    splash_damage(e->x, e->y, am->splashR, e->damage * am->splashMul, team);
}

static void upd_bullet(Entity *e, float dt)
{
    int i, kind;

    /* 4.4 CM25 制导导弹：发动机推进 + 限速转向（转弯半径 = 速度 ÷ 转向角速度，约 100~230 像素） */
    if (e->missile) {
        float sp = lenf(e->vx, e->vy);
        float cur = (sp > 1.0f) ? atan2f(e->vy, e->vx) : 0.0f;
        float tx = 0.0f, ty = 0.0f;
        int have = 0;
        if (e->team == 0) {
            /* 玩家：导弹跟着准星（鼠标在世界里的位置）拐弯 —— 指哪打哪，但飞得慢，要提前带一点 */
            tx = (float)g_mouseX + g_camX;
            ty = (float)g_mouseY + g_camY;
            have = 1;
        } else {
            Entity *tgt = nearest_player(e->x, e->y);
            if (tgt) { tx = tgt->x; ty = tgt->y; have = 1; }
        }
        if (have) {
            float want = atan2f(ty - e->y, tx - e->x);
            float diff = want - cur;
            while (diff >  PI_F) diff -= 2.0f * PI_F;
            while (diff < -PI_F) diff += 2.0f * PI_F;
            cur += clampf(diff, -e->turnRate * dt, e->turnRate * dt);
        }
        sp += e->thrust * dt;                       /* 发动机点火：越飞越快，到最高速封顶 */
        if (sp > e->maxSpeed) sp = e->maxSpeed;
        e->vx = cosf(cur) * sp;
        e->vy = sinf(cur) * sp;
        /* 尾焰 + 一路白烟 */
        e->dustAcc += dt * 40.0f;
        while (e->dustAcc > 1.0f) {
            e->dustAcc -= 1.0f;
            par_spawn_g(e->x - cosf(cur) * 10.0f + randf_range(-1.5f, 1.5f),
                        e->y - sinf(cur) * 10.0f + randf_range(-1.5f, 1.5f),
                        -cosf(cur) * randf_range(10.0f, 40.0f), -sinf(cur) * randf_range(10.0f, 40.0f),
                        randf_range(0.35f, 0.7f), randf_range(3.0f, 5.0f),
                        RGB32(196, 196, 190), -8.0f);
            if (randf() < 0.45f)
                par_spawn_g(e->x - cosf(cur) * 12.0f, e->y - sinf(cur) * 12.0f,
                            -cosf(cur) * randf_range(60.0f, 120.0f), -sinf(cur) * randf_range(60.0f, 120.0f),
                            randf_range(0.08f, 0.16f), randf_range(2.0f, 3.0f),
                            RGB32(255, 180, 90), 0.0f);
        }
    } else if (!e->airShot) {
        /* 4.4 空气阻力：普通炮弹一路减速（越飞越慢，远距离要多给点提前量） */
        float drag = 1.0f - 0.42f * dt;
        e->vx *= drag;
        e->vy *= drag;
    }

    e->x += e->vx * dt;
    e->y += e->vy * dt;
    e->life -= dt;

    if (e->life <= 0.0f ||
        e->x < -40.0f || e->x > g_level->worldW + 40.0f ||
        e->y < -40.0f || e->y > g_level->worldH + 40.0f) {
        if (e->flak) {
            explode(e->x, e->y, RGB32(255, 170, 90), 10, 240.0f, 0.0f);
            ring_spawn(e->x, e->y, 4.0f, 46.0f, 0.35f, RGB32(255, 190, 120), 2.5f);
        }
        if (e->rocket) {
            explode(e->x, e->y, RGB32(255, 160, 80), 16, 320.0f, 3.0f);
            ring_spawn(e->x, e->y, 4.0f, 62.0f, 0.35f, RGB32(255, 190, 120), 2.5f);
            splash_damage(e->x, e->y, 70.0f, e->damage * 0.6f, e->team);
        }
        if (e->missile) {
            /* 导弹没打中人自爆：照样有一圈小范围爆炸 */
            explode(e->x, e->y, RGB32(255, 170, 80), 24, 420.0f, 5.0f);
            ring_spawn(e->x, e->y, 6.0f, 96.0f, 0.40f, RGB32(255, 196, 120), 3.0f);
            splash_damage_x(e->x, e->y, 90.0f, e->damage * 0.45f, e->team, e->team == 0);
        }
        kill(e);
        return;
    }

    /* 飞机机炮 / 火箭弹在天上飞：从树、楼房上方掠过，不会被地面障碍挡住 */
    if (!e->airShot) {
        kind = wall_kind_at(e->x, e->y);
        if (kind >= 0) {
            if (kind == K_WATER) {
                burst(e->x, e->y, 7, RGB32(150, 210, 240), 190.0f);
                /* 水花涟漪：两圈慢慢扩散的光环 */
                ring_spawn(e->x, e->y, 2.0f, 30.0f, 0.40f, RGB32(170, 220, 245), 2.2f);
                ring_spawn(e->x, e->y, 1.0f, 16.0f, 0.55f, RGB32(210, 235, 250), 1.6f);
            } else if (kind == K_TREE) {
                burst(e->x, e->y, 6, RGB32(70, 120, 60), 160.0f);
                impact_fx(e->x, e->y, RGB32(120, 190, 100), 0);
            } else {
                burst(e->x, e->y, 5, e->color, 150.0f);
                impact_fx(e->x, e->y, RGB32(255, 220, 150), 0);
            }
            shell_splash(e, e->team);       /* 4.5：HE / HEAT 打在墙、树上也会炸开 */
            kill(e);
            return;
        }
    }

    if (e->team == 0) {
        int hit = 0;
        for (i = 0; i < MAX_ENTITIES; i++) {
            Entity *t = &g_ent[i];
            /* 4.5：玩家方子弹只打敌方坦克（team==1）；友军 AI 队友（team==0, ally=1）不会误伤 */
            if (!t->active || t->type != T_TANK || t->team != 1) continue;
            if (e->missile) {
                /* CM25 导弹直接命中：大爆炸 + 溅射（对附近敌车也炸），随后全额伤害 165 */
                if (lenf(e->x - t->x, e->y - t->y) > e->r + t->r + 6.0f) continue;
                explode(e->x, e->y, RGB32(255, 190, 110), 26, 480.0f, 6.0f);
                ring_spawn(e->x, e->y, 8.0f, 132.0f, 0.50f, RGB32(255, 220, 150), 4.0f);
                g_flash = 0.14f;
                if (g_shake < 6.0f) g_shake = 6.0f;
                kill(e);
                splash_damage(e->x, e->y, 120.0f, e->damage * 0.55f, 0);
                damage_tank(t, e->damage, e->x, e->y);
                hit = 1;
                break;
            }
            if (e->rocket) {
                if (lenf(e->x - t->x, e->y - t->y) > e->r + t->r + 4.0f) continue;
                explode(e->x, e->y, RGB32(255, 170, 80), 20, 380.0f, 4.0f);
                ring_spawn(e->x, e->y, 5.0f, 78.0f, 0.38f, RGB32(255, 196, 120), 3.0f);
                g_flash = 0.10f;
                kill(e);
                splash_damage(e->x, e->y, 84.0f, e->damage, 0);
                hit = 1;
                break;
            }
            if (!circles_hit(e, t)) continue;
            if (try_ricochet(e, t)) { hit = 1; break; }     /* 4.5：角度太斜被弹开，不扣血、子弹继续飞 */
            if (e->heavy) { explode(e->x, e->y, RGB32(255, 170, 80), 20, 380.0f, 5.0f); }
            else { burst(t->x, t->y, 10, e->color, 250.0f); impact_fx(e->x, e->y, RGB32(255, 190, 100), 0); }
            shell_splash(e, 0);                            /* 4.5：HE / HEAT 命中炸开溅射 */
            kill(e);
            damage_tank(t, e->damage * (e->vsGround > 0.0f ? e->vsGround : 1.0f), e->x, e->y);
            hit = 1;
            break;
        }
        if (hit) return;
        /* 玩家方子弹打敌方飞机（空战模式 / 支援时的拦截机 / 玩家防空车打敌机）；判定放宽 7 像素，狗斗时更容易打中 */
        for (i = 0; i < MAX_ENTITIES; i++) {
            Entity *t = &g_ent[i];
            if (!t->active || t->type != T_PLANE || t->team != 1) continue;
            if (lenf(e->x - t->x, e->y - t->y) > e->r + t->r + 7.0f) continue;
            kill(e);
            burst(t->x, t->y, 8, RGB32(255, 210, 140), 220.0f);
            impact_fx(e->x, e->y, RGB32(255, 190, 100), 0);
            damage_plane(t, e->dmgAir > 0.0f ? e->dmgAir : e->damage);
            return;
        }
    } else {
        int k;
        for (k = 0; k < MAX_PLAYERS; k++) {
            Entity *p = g_players[k];
            if (!p || !p->active || p->type != T_PLAYER) continue;
            if (e->missile) {
                /* 敌方 CM25 的导弹命中玩家：直接 68 伤害 + 一圈只扣血不炸模块的溅射 */
                if (lenf(e->x - p->x, e->y - p->y) > e->r + p->r + 6.0f) continue;
                explode(e->x, e->y, RGB32(255, 180, 100), 24, 430.0f, 5.0f);
                ring_spawn(e->x, e->y, 8.0f, 120.0f, 0.45f, RGB32(255, 200, 140), 3.5f);
                g_flash = 0.12f;
                if (g_shake < 5.5f) g_shake = 5.5f;
                kill(e);
                splash_damage_x(e->x, e->y, 95.0f, e->damage * 0.45f, 1, 0);
                damage_player(p, e->damage, e->x, e->y);
                return;
            }
            if (e->rocket) {
                if (lenf(e->x - p->x, e->y - p->y) > e->r + p->r + 4.0f) continue;
                explode(e->x, e->y, RGB32(255, 170, 80), 20, 380.0f, 4.0f);
                ring_spawn(e->x, e->y, 5.0f, 78.0f, 0.38f, RGB32(255, 196, 120), 3.0f);
                kill(e);
                splash_damage(e->x, e->y, 84.0f, e->damage, 1);
                return;
            }
            if (circles_hit(e, p)) {
                if (try_ricochet(e, p)) return;         /* 4.5：玩家车体倾角太大也能弹开敌方炮弹 */
                if (e->heavy) { explode(e->x, e->y, RGB32(255, 170, 80), 20, 380.0f, 5.0f); }
                else { burst(p->x, p->y, 11, RGB32(255, 140, 120), 270.0f); impact_fx(e->x, e->y, RGB32(255, 140, 100), 0); }
                kill(e);
                damage_player(p, e->damage, e->x, e->y);
                return;
            }
        }
        /* 4.5：敌方炮弹打 AI 队友（队里只有玩家的队友才会被敌方打） */
        for (i = 0; i < MAX_ENTITIES; i++) {
            Entity *t = &g_ent[i];
            if (!t->active || t->type != T_TANK || t->team != 0 || !t->ally) continue;
            if (e->missile) continue;                    /* 导弹只追玩家，队友只会被溅射波及 */
            if (!circles_hit(e, t)) continue;
            if (try_ricochet(e, t)) return;
            if (e->rocket) {
                explode(e->x, e->y, RGB32(255, 170, 80), 20, 380.0f, 4.0f);
                kill(e);
                splash_damage(e->x, e->y, 84.0f, e->damage, 1);
                return;
            }
            if (e->heavy) { explode(e->x, e->y, RGB32(255, 170, 80), 20, 380.0f, 5.0f); }
            else { burst(t->x, t->y, 10, RGB32(255, 140, 110), 260.0f); impact_fx(e->x, e->y, RGB32(255, 150, 110), 0); }
            kill(e);
            damage_tank(t, e->damage, e->x, e->y);
            return;
        }
        /* 敌方子弹（敌机 / 高射炮）打玩家方飞机 */
        for (i = 0; i < MAX_ENTITIES; i++) {
            Entity *t = &g_ent[i];
            if (!t->active || t->type != T_PLANE || t->team != 0) continue;
            if (lenf(e->x - t->x, e->y - t->y) > e->r + t->r + 7.0f) continue;
            if (e->flak) explode(e->x, e->y, RGB32(255, 170, 90), 12, 280.0f, 0.0f);
            else burst(t->x, t->y, 8, RGB32(255, 170, 130), 220.0f);
            kill(e);
            damage_plane(t, e->dmgAir > 0.0f ? e->dmgAir : e->damage);
            return;
        }
    }
}

/* 航空炸弹：挂在飞机肚子下面，引信烧完（约半秒）落地范围爆炸 */
static void upd_bomb(Entity *e, float dt)
{
    e->x += e->vx * dt;
    e->y += e->vy * dt;
    e->vx *= 0.985f;
    e->vy *= 0.985f;
    e->fuse -= dt;
    if (e->fuse > 0.0f) return;
    explode(e->x, e->y, RGB32(255, 176, 86), 36, 480.0f, 9.0f);
    explode(e->x, e->y, RGB32(255, 232, 170), 16, 300.0f, 3.0f);
    ring_spawn(e->x, e->y, 8.0f, 165.0f, 0.50f, RGB32(255, 200, 130), 4.0f);
    ring_spawn(e->x, e->y, 4.0f, 95.0f, 0.38f, RGB32(255, 236, 190), 2.6f);
    g_flash = 0.16f;
    if (g_shake < 7.0f) g_shake = 7.0f;
    {
        float bx = e->x, by = e->y, dmg = e->damage;
        int team = e->team;
        kill(e);
        /* 玩家丢的炸弹可以炸坏敌车模块甚至引爆弹药架；敌方巡逻机的骚扰炸弹只扣血、不炸玩家模块（免得偶尔一下直接殉爆） */
        splash_damage_x(bx, by, 140.0f, dmg, team, team == 0);
    }
}

/* ---------- 9.4 敌方 AI ---------- */

static void upd_tank(Entity *e, float dt)
{
    const TankSpec *sp;
    Entity *tgt;
    float dx, dy, dist, ax = 0.0f, ay = 0.0f, k, spd;
    float oldX, oldY;

    if (!e->active) return;
    sp = &g_specs[e->spec];

    if (e->hurt > 0.0f) e->hurt -= dt;
    if (e->cooldown > 0.0f) e->cooldown -= dt;
    if (e->muzzle > 0.0f) e->muzzle -= dt;
    modules_update(e, dt);

    /* 坦克对局里玩家开着支援机时，敌方防空车暂停对地、专门对空开火 */
    if (e->spec == SPAA_SPEC && g_airSupport && g_gameMode == GM_TANK &&
        nearest_player_plane(e->x, e->y)) {
        upd_spaa(e, dt);
        return;
    }

    tgt = nearest_player(e->x, e->y);
    if (!tgt || g_state != 0) {
        e->vx *= 0.9f;
        e->vy *= 0.9f;
        e->x += e->vx * dt;
        e->y += e->vy * dt;
        return;
    }

    dx = tgt->x - e->x;
    dy = tgt->y - e->y;
    dist = lenf(dx, dy);
    if (dist < 0.01f) { dx = 1.0f; dy = 0.0f; dist = 1.0f; }

    /* 三套性格：
     *   重型      —— 直线压上去，几乎不绕圈
     *   狙击      —— 你靠太近就往后撤
     *   轻/中型   —— 保持距离同时绕圈找角度 */
    if (e->spec == 2) {
        if (dist > sp->keepDist) { ax = dx / dist; ay = dy / dist; }
        else {
            ax = -dy / dist * e->strafe * 0.35f;
            ay =  dx / dist * e->strafe * 0.35f;
            ax += dx / dist * 0.15f;
            ay += dy / dist * 0.15f;
        }
    } else if (e->spec == 3) {
        if (dist < sp->keepDist - 80.0f) {
            ax = -dx / dist;
            ay = -dy / dist;
        } else if (dist > sp->keepDist + 120.0f) {
            ax = dx / dist;
            ay = dy / dist;
        } else {
            ax = -dy / dist * e->strafe;
            ay =  dx / dist * e->strafe;
        }
    } else {
        if (dist > sp->keepDist + 60.0f) {
            ax = dx / dist;
            ay = dy / dist;
        } else if (dist < sp->keepDist - 60.0f) {
            ax = -dx / dist;
            ay = -dy / dist;
        } else {
            ax = -dy / dist * e->strafe;
            ay =  dx / dist * e->strafe;
        }
    }

    /* 被墙顶住过：改成沿墙边蹭着走，别一直顶着楼角/河岸不动 */
    if (e->blockT > 0.0f) {
        float rx = -ay * e->strafe;
        float ry =  ax * e->strafe;
        ax = ax * 0.25f + rx * 0.95f;
        ay = ay * 0.25f + ry * 0.95f;
        {
            float l2 = lenf(ax, ay);
            if (l2 > 0.001f) { ax /= l2; ay /= l2; }
        }
    }

    k = clampf(dt * 6.0f, 0.0f, 1.0f);
    {
        float spdMax = sp->speed * tank_speed_mul(e);   /* 发动机 / 履带坏了会减速 */
        e->vx = lerpf(e->vx, ax * spdMax, k);
        e->vy = lerpf(e->vy, ay * spdMax, k);
    }

    oldX = e->x;
    oldY = e->y;
    e->x += e->vx * dt;
    e->y += e->vy * dt;
    e->odo += lenf(e->vx, e->vy) * dt;

    resolve_walls(e);
    if (e->x - e->r < 0.0f)            { e->x = e->r;                  e->vx = -e->vx * 0.4f; }
    if (e->x + e->r > g_level->worldW) { e->x = g_level->worldW - e->r; e->vx = -e->vx * 0.4f; }
    if (e->y - e->r < 0.0f)            { e->y = e->r;                  e->vy = -e->vy * 0.4f; }
    if (e->y + e->r > g_level->worldH) { e->y = g_level->worldH - e->r; e->vy = -e->vy * 0.4f; }

    /* 实际走了多远：远小于想走的速度就说明被挡住了 */
    {
        float moved = lenf(e->x - oldX, e->y - oldY) / (dt > 0.0001f ? dt : 0.0001f);
        if (moved < sp->speed * tank_speed_mul(e) * 0.45f) e->blockT = 0.55f;
        else if (e->blockT > 0.0f)     e->blockT -= dt;
    }

    /* 车体朝行进方向，炮塔朝你（炮塔座圈坏了转得极慢） */
    spd = lenf(e->vx, e->vy);
    if (spd > 25.0f)
        e->heading = angle_lerp(e->heading, atan2f(e->vy, e->vx), clampf(dt * 4.0f, 0.0f, 1.0f));
    e->aim = angle_lerp(e->aim, atan2f(dy, dx),
                        clampf(dt * (mod_ok(e, MOD_TURRET) ? 4.5f : 1.0f), 0.0f, 1.0f));

    /* 扬尘 */
    if (spd > 70.0f) {
        e->dustAcc += dt * 8.0f;
        while (e->dustAcc > 1.0f) {
            float back = e->heading + PI_F + randf_range(-0.5f, 0.5f);
            e->dustAcc -= 1.0f;
            par_spawn_g(e->x + cosf(back) * e->r, e->y + sinf(back) * e->r,
                        cosf(back) * 25.0f, sinf(back) * 25.0f,
                        randf_range(0.3f, 0.7f), randf_range(2.0f, 4.0f),
                        RGB32(92, 84, 68), -20.0f);
        }
    } else {
        e->dustAcc = 0.0f;
    }

    /* 残血冒黑烟 */
    if (e->hp * 2 < e->maxHp) {
        e->smokeAcc += dt * 14.0f;
        while (e->smokeAcc > 1.0f) {
            e->smokeAcc -= 1.0f;
            par_spawn_g(e->x + randf_range(-6.0f, 6.0f), e->y + randf_range(-6.0f, 6.0f),
                        randf_range(-14.0f, 14.0f), randf_range(-40.0f, -14.0f),
                        randf_range(0.5f, 1.2f), randf_range(3.0f, 6.0f),
                        RGB32(58, 56, 56), -30.0f);
        }
    }

    /* 开火条件：火炮没坏、够得着、看得见、炮口基本对准 */
    if (e->cooldown <= 0.0f && mod_ok(e, MOD_GUN) && dist < sp->range &&
        los_clear(e->x, e->y, tgt->x, tgt->y)) {
        float want = atan2f(dy, dx);
        float diff = e->aim - want;
        while (diff >  PI_F) diff -= 2.0f * PI_F;
        while (diff < -PI_F) diff += 2.0f * PI_F;
        if (fabsf(diff) < (e->spec == 2 ? 0.22f : 0.14f)) {
            Entity *b = spawn(T_BULLET);
            if (b) {
                float ca = cosf(e->aim), sa = sinf(e->aim);
                b->x = e->x + ca * (e->r + 16.0f);
                b->y = e->y + sa * (e->r + 16.0f);
                b->vx = ca * sp->bulletSpeed;
                b->vy = sa * sp->bulletSpeed;
                b->r = 4.5f;
                b->life = 2.6f;
                b->team = 1;
                b->damage = sp->damage;
                b->color = RGB32(255, 122, 96);
                if (is_missile_spec(e->spec)) {
                    b->r = 7.0f; b->life = 6.5f; b->heavy = 1;
                    b->missile = 1; b->turnRate = MSL_TURN_ENEMY;
                    b->thrust = MSL_THRUST_ENEMY; b->maxSpeed = sp->bulletSpeed * 1.40f;
                    b->vsGround = 1.0f;
                } else {
                    /* 4.5：敌车普通炮统一打 AP 弹（也会被跳弹，但炮弹本身不会跳） */
                    b->shell = 1;
                    b->ammo = AMMO_AP;
                }
                if (e->spec == SPAA_SPEC) { b->shell = 0; b->ammo = AMMO_AP; b->dmgAir = sp->damage * 3.0f; b->r = 4.0f; b->color = RGB32(255, 160, 90); }
                b->update = upd_bullet;
            }
            e->cooldown = sp->fireCd * randf_range(0.85f, 1.15f);
            e->muzzle = 0.07f;
            /* 4.4 后坐力：敌车开炮也会被顶退一点 */
            e->vx -= cosf(e->aim) * sp->damage * 0.42f;
            e->vy -= sinf(e->aim) * sp->damage * 0.42f;
            muzzle_fx(e->x + cosf(e->aim) * (e->r + 18.0f),
                      e->y + sinf(e->aim) * (e->r + 18.0f),
                      e->aim, g_shape[e->spec].barW * 0.16f);
            if (g_shake < 1.2f) g_shake = 1.2f;
        }
    }
}

/* 4.5：AI 队友找最近的敌方坦克（team==1）当目标 */
static Entity *nearest_enemy_tank(float x, float y, float maxDist)
{
    int i;
    Entity *best = NULL;
    float bd = maxDist;
    for (i = 0; i < MAX_ENTITIES; i++) {
        Entity *e = &g_ent[i];
        float d;
        if (!e->active || e->type != T_TANK || e->team != 1) continue;
        d = lenf(e->x - x, e->y - y);
        if (d < bd) { bd = d; best = e; }
    }
    return best;
}

/* 4.5：AI 队友 —— 比敌人更“稳”：慢慢挪到交火距离、提前量瞄好再开炮，伤害 ×0.62、装填稍慢 */
static void upd_ally(Entity *e, float dt)
{
    const TankSpec *sp;
    Entity *tgt;
    float dx, dy, dist, ax = 0.0f, ay = 0.0f, k, spd;
    float oldX, oldY, aimX, aimY, want;

    if (!e->active) return;
    sp = &g_specs[e->spec];

    if (e->hurt > 0.0f) e->hurt -= dt;
    if (e->cooldown > 0.0f) e->cooldown -= dt;
    if (e->muzzle > 0.0f) e->muzzle -= dt;
    modules_update(e, dt);

    tgt = nearest_enemy_tank(e->x, e->y, 1800.0f);
    if (!tgt || g_state != 0) {
        e->vx *= 0.9f;
        e->vy *= 0.9f;
        e->x += e->vx * dt;
        e->y += e->vy * dt;
        resolve_walls(e);
        return;
    }

    dx = tgt->x - e->x;
    dy = tgt->y - e->y;
    dist = lenf(dx, dy);
    if (dist < 0.01f) { dx = 1.0f; dy = 0.0f; dist = 1.0f; }

    /* 走位：离太远就靠近，离太近就后撤，距离合适就绕着打（比敌车转向慢，开起来更有分量） */
    if (dist > sp->keepDist + 70.0f)      { ax =  dx / dist; ay =  dy / dist; }
    else if (dist < sp->keepDist - 70.0f) { ax = -dx / dist; ay = -dy / dist; }
    else { ax = -dy / dist * e->strafe * 0.8f; ay = dx / dist * e->strafe * 0.8f; }

    if (e->blockT > 0.0f) {
        float rx = -ay * e->strafe, ry = ax * e->strafe;
        float l2;
        ax = ax * 0.25f + rx * 0.95f;
        ay = ay * 0.25f + ry * 0.95f;
        l2 = lenf(ax, ay);
        if (l2 > 0.001f) { ax /= l2; ay /= l2; }
    }

    k = clampf(dt * 3.8f, 0.0f, 1.0f);
    {
        float spdMax = sp->speed * tank_speed_mul(e) * 0.95f;
        e->vx = lerpf(e->vx, ax * spdMax, k);
        e->vy = lerpf(e->vy, ay * spdMax, k);
    }

    oldX = e->x; oldY = e->y;
    e->x += e->vx * dt;
    e->y += e->vy * dt;
    e->odo += lenf(e->vx, e->vy) * dt;
    resolve_walls(e);
    if (e->x - e->r < 0.0f)            { e->x = e->r;                  e->vx = -e->vx * 0.4f; }
    if (e->x + e->r > g_level->worldW) { e->x = g_level->worldW - e->r; e->vx = -e->vx * 0.4f; }
    if (e->y - e->r < 0.0f)            { e->y = e->r;                  e->vy = -e->vy * 0.4f; }
    if (e->y + e->r > g_level->worldH) { e->y = g_level->worldH - e->r; e->vy = -e->vy * 0.4f; }

    {
        float wantSpd = sp->speed * tank_speed_mul(e) * 0.95f;
        float moved = lenf(e->x - oldX, e->y - oldY) / (dt > 0.0001f ? dt : 0.0001f);
        if (wantSpd > 1.0f && moved < wantSpd * 0.45f) e->blockT = 0.55f;
        else if (e->blockT > 0.0f) e->blockT -= dt;
    }

    spd = lenf(e->vx, e->vy);
    if (spd > 18.0f)
        e->heading = angle_lerp(e->heading, atan2f(e->vy, e->vx), clampf(dt * 3.0f, 0.0f, 1.0f));

    /* 提前量瞄准：炮弹飞过去要时间，队友会往敌人行进方向提前带一点 */
    {
        float tt = clampf(dist / maxf(sp->bulletSpeed, 1.0f), 0.0f, 2.2f) * 0.75f;
        aimX = tgt->x + tgt->vx * tt;
        aimY = tgt->y + tgt->vy * tt;
    }
    want = atan2f(aimY - e->y, aimX - e->x);
    e->aim = angle_lerp(e->aim, want, clampf(dt * (mod_ok(e, MOD_TURRET) ? 3.4f : 0.7f), 0.0f, 1.0f));

    /* 扬尘 */
    if (spd > 55.0f) {
        e->dustAcc += dt * 7.0f;
        while (e->dustAcc > 1.0f) {
            float back = e->heading + PI_F + randf_range(-0.5f, 0.5f);
            e->dustAcc -= 1.0f;
            par_spawn_g(e->x + cosf(back) * e->r, e->y + sinf(back) * e->r,
                        cosf(back) * 22.0f, sinf(back) * 22.0f,
                        randf_range(0.3f, 0.7f), randf_range(2.0f, 4.0f),
                        RGB32(92, 84, 68), -20.0f);
        }
    } else {
        e->dustAcc = 0.0f;
    }

    /* 残血冒烟 */
    if (e->hp * 2 < e->maxHp) {
        e->smokeAcc += dt * 12.0f;
        while (e->smokeAcc > 1.0f) {
            e->smokeAcc -= 1.0f;
            par_spawn_g(e->x + randf_range(-6.0f, 6.0f), e->y + randf_range(-6.0f, 6.0f),
                        randf_range(-14.0f, 14.0f), randf_range(-40.0f, -14.0f),
                        randf_range(0.5f, 1.2f), randf_range(3.0f, 6.0f),
                        RGB32(58, 56, 56), -30.0f);
        }
    }

    /* 开火：火炮完好、在射程内、看得见、炮口对准（容差比敌人松一点） */
    if (e->cooldown <= 0.0f && mod_ok(e, MOD_GUN) && dist < sp->range * 0.95f &&
        los_clear(e->x, e->y, tgt->x, tgt->y)) {
        float diff = e->aim - want;
        while (diff >  PI_F) diff -= 2.0f * PI_F;
        while (diff < -PI_F) diff += 2.0f * PI_F;
        if (fabsf(diff) < 0.15f) {
            Entity *b = spawn(T_BULLET);
            if (b) {
                float ca = cosf(e->aim), sa = sinf(e->aim);
                b->x = e->x + ca * (e->r + 16.0f);
                b->y = e->y + sa * (e->r + 16.0f);
                b->vx = ca * sp->bulletSpeed * 0.95f;
                b->vy = sa * sp->bulletSpeed * 0.95f;
                b->r = 4.2f;
                b->life = 2.2f;
                b->team = 0;
                b->damage = sp->damage * 0.62f;
                b->shell = 1;
                b->ammo = AMMO_AP;
                b->color = RGB32(150, 220, 255);
                b->update = upd_bullet;
            }
            e->cooldown = sp->fireCd * 1.15f;
            e->muzzle = 0.07f;
            e->vx -= cosf(e->aim) * sp->damage * 0.25f;
            e->vy -= sinf(e->aim) * sp->damage * 0.25f;
            muzzle_fx(e->x + cosf(e->aim) * (e->r + 18.0f),
                      e->y + sinf(e->aim) * (e->r + 18.0f),
                      e->aim, g_shape[e->spec].barW * 0.16f);
            if (g_shake < 0.8f) g_shake = 0.8f;
        }
    }
}

/* ---------- 9.5 敌方刷新 ---------- */

static const int g_spawnOrder[16] = { 0, 1, 0, 1, 2, 1, 8, 3, 2, 9, 4, 1, 5, 10, 6, 7 };

static void spawn_enemy(void)
{
    /* 4.8：闯关关卡只出本关型号池里的车，并按关卡倍率加血 */
    int spec = g_camp ? camp_pick_spec()
                      : ((g_spawnSeq < 16) ? g_spawnOrder[g_spawnSeq] : (rand() % VEHICLE_COUNT));
    const TankSpec *sp = &g_specs[spec];
    Entity *t = spawn(T_TANK);
    float x = 0.0f, y = 0.0f;
    int hp;

    if (spec < 0 || spec >= VEHICLE_COUNT) spec = 1;
    g_spawnSeq++;
    if (!t) return;

    hp = (int)sp->hp;
    if (g_camp) {
        hp = (int)((float)sp->hp * (float)camp_max_hp_pct() / 100.0f);
        if (hp < 1) hp = 1;
    }
    find_spot(&x, &y, sp->radius, 420.0f);
    t->x = x;
    t->y = y;
    t->r = sp->radius;
    t->hp = hp;
    t->maxHp = hp;
    t->spec = spec;
    t->team = 1;
    t->strafe = (randf() < 0.5f) ? -1.0f : 1.0f;
    t->aim = atan2f(g_level->spawnY - y, g_level->spawnX - x);
    t->heading = t->aim;
    t->color = sp->body;
    t->update = upd_tank;
    modules_init(t, sp->hp);
}

/* ---------- 9.5b 4.5：AI 队友 ---------- */

static const int g_allySpecs[MAX_ALLIES] = { 1, 4, 2, 8, 10 };   /* 中/步战/重/T-34/59，按队友顺位轮换 */

static Entity *spawn_ally(int idx)
{
    int spec, k, tries, okSpot = 0;
    const TankSpec *sp;
    Entity *t;
    float bx, by, x = 0.0f, y = 0.0f;

    if (idx < 0 || idx >= MAX_ALLIES) return NULL;
    spec = g_allySpecs[idx];
    sp = &g_specs[spec];
    t = spawn(T_TANK);
    if (!t) return NULL;

    /* 在最近的活着的玩家旁边找块空地出生（不在墙里、不挤着别的车） */
    bx = g_level->spawnX; by = g_level->spawnY;
    for (k = 0; k < g_numPlayers; k++)
        if (g_players[k] && g_players[k]->active) { bx = g_players[k]->x; by = g_players[k]->y; break; }
    for (tries = 0; tries < 80 && !okSpot; tries++) {
        float ang = randf() * 2.0f * PI_F;
        float rad = 78.0f + 30.0f * (float)idx + randf() * 70.0f;
        float tx = bx + cosf(ang) * rad, ty = by + sinf(ang) * rad;
        int bad = 0, j;
        if (tx < sp->radius + 30.0f || ty < sp->radius + 30.0f ||
            tx > g_level->worldW - sp->radius - 30.0f || ty > g_level->worldH - sp->radius - 30.0f) continue;
        if (point_in_wall(tx, ty)) continue;
        for (j = 0; j < MAX_ENTITIES; j++) {
            Entity *o = &g_ent[j];
            if (!o->active || o == t || (o->type != T_TANK && o->type != T_PLAYER)) continue;
            if (lenf(o->x - tx, o->y - ty) < o->r + sp->radius + 26.0f) { bad = 1; break; }
        }
        if (!bad) { x = tx; y = ty; okSpot = 1; }
    }
    if (!okSpot) { x = bx - 60.0f - 44.0f * (float)idx; y = by + 62.0f; }

    t->x = x; t->y = y;
    t->r = sp->radius;
    t->hp = (int)sp->hp;
    t->maxHp = (int)sp->hp;
    t->spec = spec;
    t->team = 0;                 /* 和玩家一队 */
    t->ally = 1;
    t->pid = -1;
    t->strafe = (idx & 1) ? 1.0f : -1.0f;
    t->heading = (randf() < 0.5f) ? 0.0f : PI_F;
    t->aim = t->heading;
    t->color = ally_body_col(sp->body);
    t->update = upd_ally;
    modules_init(t, sp->hp);
    resolve_walls(t);
    g_allies[idx] = t;
    return t;
}

/* ---------- 9.6 重置 ---------- */

static void reset_game(void)
{
    int i, total;
    int pSpec[MAX_PLAYERS];
    float px[MAX_PLAYERS], py[MAX_PLAYERS];

    /* 4.7：新的一局，收益 / 结算 / 车库弹窗全部清零 */
    g_matchEarn = 0;
    g_matchKills = 0;
    g_payoutDone = 0;
    g_lastPayout = 0;
    g_shopDelay = -1.0f;
    g_garMsg[0] = '\0';
    g_levelIdx = (g_levelIdx < 0 || g_levelIdx >= LEVEL_COUNT) ? 0 : g_levelIdx;
    if (g_matchActive) g_levelIdx = g_matchMapSel;   /* 匹配模式：进图前选定的地图 */
    level_select(g_levelIdx);
    g_rng = 20260101u + (unsigned)g_levelIdx * 7919u;

    ents_clear();
    par_clear();
    ring_clear();
    float_clear();
    wreck_clear();
    build_world();

    g_score = 0;
    g_kills = 0;
    g_state = 0;
    g_flash = 0.0f;
    g_shake = 0.0f;
    g_shakeX = g_shakeY = 0.0f;
    g_enemyMax = MAX_ENEMIES;        /* 场上最多 2 辆，打死一辆才补一辆 */
    if (g_matchActive) g_enemyMax = g_matchTeam;   /* 匹配：3v3 / 5v5 同人数对面 */
    g_spawnSeq = 0;
    g_enemySpawnT = 0.0f;
    memset(g_allyDeadT, 0, sizeof(g_allyDeadT));
    memset(g_allies, 0, sizeof(g_allies));
    g_time = 0.0f;
    g_menu = 0;
    g_airPlayer = NULL;
    g_supPlane = NULL;
    g_airSupport = 0;
    g_supCd = 0.0f;
    g_spaaAim = 0.0f;
    g_airTier = 0;
    g_airSpawnT = 1.6f;
    g_patrolRespawnT = 0.0f;
    g_patrolAttackT = 0.0f;
    for (i = 0; i < MAX_PLAYERS; i++) {
        g_players[i] = NULL;
        g_pHp[i] = 0;
        g_pMaxHp[i] = 0;
        g_pNotice[i][0] = '\0';
        g_pNoticeT[i] = 0.0f;
        g_pNoticeCol[i] = COLOR_TEXT;
        g_pAmmo[i] = AMMO_AP;        /* 每局开局默认穿甲弹 AP */
    }
    g_player = NULL;

    /* ---------- 空战模式：玩家开飞机，天上刷敌机，地上刷敌方防空车 ---------- */
    if (g_gameMode == GM_AIR) {
        float cx = g_level->worldW * 0.5f, cy = g_level->worldH * 0.5f;
        g_numPlayers = 1;
        if (g_planeSel < 0 || g_planeSel >= PLANE_COUNT) g_planeSel = 3;
        g_airPlayer = spawn_plane(g_planeSel, 0, cx, cy, -0.5f);
        if (g_airPlayer) { g_airPlayer->throttle = 0.9f; g_airPlayer->pid = 0; }
        g_camX = clampf(cx - WIN_W * 0.5f, 0.0f, g_level->worldW - WIN_W);
        g_camY = clampf(cy - WIN_H * 0.5f, 0.0f, g_level->worldH - WIN_H);
        for (i = 0; i < MAX_AIR_ENEMIES; i++) spawn_air_enemy();
        spawn_spaa();
        spawn_spaa();
        return;
    }

    /* 单人：只有 P1（默认中型 MEDIUM）
     * 双人：P1 中型 MEDIUM，P2 步战车 IFV（两个人一起打 AI） */
    if (g_numPlayers < 1) g_numPlayers = 1;
    if (g_numPlayers > MAX_PLAYERS) g_numPlayers = MAX_PLAYERS;
    pSpec[0] = PLAYER_SPEC;
    pSpec[1] = IFV_SPEC;
    if (g_matchActive && g_matchVehSel >= 0 && g_matchVehSel < VEHICLE_COUNT && veh_owned(g_matchVehSel))
        pSpec[0] = g_matchVehSel;   /* 匹配模式：开战前选好的出战载具 */
    px[0] = g_level->spawnX;
    py[0] = g_level->spawnY;
    px[1] = g_level->spawnX + 46.0f;
    py[1] = g_level->spawnY + 40.0f;
    g_pDeadT[0] = g_pDeadT[1] = 0.0f;
    g_pSpecSel[0] = pSpec[0];
    g_pSpecSel[1] = pSpec[1];

    for (i = 0; i < g_numPlayers; i++) {
        Entity *p;
        int spec = pSpec[i];
        int mhp = (int)g_playerSpecs[spec].hp;

        p = spawn(T_PLAYER);
        if (!p) continue;
        p->pid = i;
        p->x = px[i];
        p->y = py[i];
        p->spec = spec;
        p->r = g_specs[spec].radius;
        g_pMaxHp[i] = mhp;
        g_pHp[i] = mhp;
        p->maxHp = mhp;
        p->hp = mhp;
        p->heading = 0.0f;
        p->aim = 0.0f;
        p->color = (i == 0) ? COLOR_PLAYER : COLOR_PLAYER2;
        p->update = upd_player;
        modules_init(p, (float)mhp);
        resolve_walls(p);
        px[i] = p->x; py[i] = p->y;
        g_players[i] = p;
    }
    g_player = g_players[0];

    /* 镜头直接怼到出生点，别从上一个地图滑过来 */
    g_camX = clampf(g_level->spawnX - WIN_W * 0.5f, 0.0f, g_level->worldW - WIN_W);
    g_camY = clampf(g_level->spawnY - WIN_H * 0.5f, 0.0f, g_level->worldH - WIN_H);

    total = g_enemyMax;
    for (i = 0; i < total; i++) spawn_enemy();

    /* 4.5：开局带 AI 队友（蓝色涂装，跟着一起打敌人）；匹配模式按队伍人数带 */
    {
        int allyN = g_matchActive ? g_matchAllyCount : MAX_ALLIES;
        if (g_allyEnabled) {
            for (i = 0; i < allyN && i < MAX_ALLIES; i++) spawn_ally(i);
        }
    }

    /* 陆战固定 2 架敌方巡逻机在天上绕圈（很少下来攻击；玩家叫支援机时会来拦截） */
    for (i = 0; i < MAX_PATROL_PLANES; i++) spawn_patrol_plane(i);
}

/* 玩家换车：按 1/2/3/4/5 切换 轻/中/重/狙/步战车（只切 P1）。
 * 当前血量百分比保留（不会靠换车回满血），新载具的 5 个模块完好
 * 4.6：pid 参数化，在线联机时主机也能替客户端（P2）换车 */
static void player_switch_vehicle_pid(int pid, int spec)
{
    Entity *p = (pid >= 0 && pid < MAX_PLAYERS) ? g_players[pid] : NULL;
    float ratio;
    char buf[48];

    if (!p || !p->active || p->type != T_PLAYER || g_state != 0) return;
    if (spec < 0 || spec >= VEHICLE_COUNT || spec == p->spec) return;
    /* 4.7：没买过的载具不让切，提示去车库 */
    if (!veh_owned(spec)) {
        snprintf(buf, sizeof(buf), "LOCKED - BUY IN GARAGE ($%d)", g_econ[spec].price);
        module_notice(p, buf, RGB32(255, 150, 110));
        return;
    }

    ratio = (g_pMaxHp[pid] > 0) ? (float)g_pHp[pid] / (float)g_pMaxHp[pid] : 1.0f;
    p->spec = spec;
    p->r = g_specs[spec].radius;
    g_pMaxHp[pid] = (int)g_playerSpecs[spec].hp;
    g_pHp[pid] = (int)((float)g_pMaxHp[pid] * ratio + 0.5f);
    if (g_pHp[pid] < 1) g_pHp[pid] = 1;
    if (g_pHp[pid] > g_pMaxHp[pid]) g_pHp[pid] = g_pMaxHp[pid];
    p->maxHp = g_pMaxHp[pid];
    p->hp = g_pHp[pid];
    p->cooldown = 0.25f;             /* 换车后炮闩稍等一下，免得瞬间连射 */
    p->vx *= 0.4f;
    p->vy *= 0.4f;
    modules_init(p, (float)g_pMaxHp[pid]);
    resolve_walls(p);

    snprintf(buf, sizeof(buf), "SWITCHED TO %s", g_specs[spec].name);
    module_notice(p, buf, COLOR_ACCENT);
}

static void player_switch_vehicle(int spec)
{
    player_switch_vehicle_pid(0, spec);
}

/* 复活规则：倒计时到点后把玩家在出生点重新放出来，沿用死前选好的载具 */
static void player_respawn(int pid)
{
    Entity *p;
    int spec = g_pSpecSel[pid];
    int mhp;
    if (pid < 0 || pid >= MAX_PLAYERS) return;
    if (spec < 0 || spec >= VEHICLE_COUNT) spec = PLAYER_SPEC;
    mhp = (int)g_playerSpecs[spec].hp;
    p = spawn(T_PLAYER);
    if (!p) return;
    p->pid = pid;
    p->x = g_level->spawnX + (pid ? 46.0f : 0.0f);
    p->y = g_level->spawnY + (pid ? 40.0f : 0.0f);
    p->spec = spec;
    p->r = g_specs[spec].radius;
    g_pMaxHp[pid] = mhp;
    g_pHp[pid] = mhp;
    p->maxHp = mhp;
    p->hp = mhp;
    p->heading = 0.0f;
    p->aim = 0.0f;
    p->color = (pid == 0) ? COLOR_PLAYER : COLOR_PLAYER2;
    p->update = upd_player;
    modules_init(p, (float)mhp);
    resolve_walls(p);
    g_players[pid] = p;
    if (pid == 0) g_player = p;
}

/* 4.9：16 种载具的换车键位 —— 1..9 对应前 9 种，0 = 虎式，- = 59 式，
 *      = = 突击炮，[ = 豹式，] = 坦歼，\ = ATGM 导弹车，, = BT-7。
 *      返回这一帧被按下的载具序号，没按返回 -1。（车库、战场、联机共用） */
static int vehicle_key_spec(void)
{
    int k;
    for (k = 0; k < 9; k++) if (key_pressed('1' + k)) return k;
    if (key_pressed('0'))           return 9;
    if (key_pressed(VK_OEM_MINUS))  return 10;
    if (key_pressed(VK_OEM_PLUS))   return 11;
    if (key_pressed(VK_OEM_4))       return 12;
    if (key_pressed(VK_OEM_6))       return 13;
    if (key_pressed(VK_OEM_5))       return 14;
    if (key_pressed(VK_OEM_COMMA))   return 15;
    return -1;
}

/* ======================= 9.7 飞机 / 防空车 / 空战 ======================== */

static void hud_notice(const char *txt, unsigned col, float t)
{
    snprintf(g_pNotice[0], sizeof(g_pNotice[0]), "%.47s", txt);
    g_pNoticeT[0] = t;
    g_pNoticeCol[0] = col;
}

/* 4.8：算一条 UTF-8 串的显示宽度（中文算 2 格，英文 1 格），给提示框画底板用 */
static int utf8_disp_w(const char *s)
{
    int n = 0;
    while (s && *s) {
        unsigned char ch = (unsigned char)*s;
        if (ch < 0x80)          { n += 1; s += 1; }
        else if ((ch & 0xE0) == 0xC0) { n += 1; s += 2; }
        else if ((ch & 0xF0) == 0xE0) { n += 2; s += 3; }
        else if ((ch & 0xF8) == 0xF0) { n += 2; s += 4; }
        else s += 1;
    }
    return n;
}

/* 找离 (x,y) 最近的玩家方飞机（空战模式的玩家机、或坦克局里叫出来的支援机） */
static Entity *nearest_player_plane(float x, float y)
{
    int i;
    Entity *best = NULL;
    float bd = 1e18f;
    for (i = 0; i < MAX_ENTITIES; i++) {
        Entity *e = &g_ent[i];
        float d;
        if (!e->active || e->type != T_PLANE || e->team != 0) continue;
        d = lenf(e->x - x, e->y - y);
        if (d < bd) { bd = d; best = e; }
    }
    return best;
}

static Entity *spawn_plane(int spec, int team, float x, float y, float heading)
{
    const PlaneSpec *ps = &g_planes[spec];
    Entity *e = spawn(T_PLANE);
    if (!e) return NULL;
    e->x = x; e->y = y;
    e->heading = heading; e->aim = heading;
    e->spec = spec;
    e->team = team;
    e->r = ps->radius;
    e->hp = (int)ps->hp;
    e->maxHp = (int)ps->hp;
    e->throttle = 0.85f;
    e->bank = 0.0f;
    e->pid = 0;
    e->aiLife = 3.0f;
    e->color = ps->body;
    e->update = (team == 0) ? upd_plane_player : upd_plane_enemy;
    return e;
}

/* 快飞出世界边界时自动把机头掰回地图中心，免得一眨眼就撞墙 */
static int plane_boundary_steer(Entity *e, float dt)
{
    float m = 110.0f;
    float cx = g_level->worldW * 0.5f, cy = g_level->worldH * 0.5f;
    if (e->x < m || e->x > g_level->worldW - m || e->y < m || e->y > g_level->worldH - m) {
        float want = atan2f(cy - e->y, cx - e->x);
        e->heading = angle_lerp(e->heading, want, clampf(dt * 2.6f, 0.0f, 1.0f));
        return 1;
    }
    return 0;
}

static void plane_move(Entity *e, float dt)
{
    const PlaneSpec *ps = &g_planes[e->spec];
    float sp = ps->speed * (0.45f + 0.55f * clampf(e->throttle, 0.0f, 1.0f));
    e->vx = cosf(e->heading) * sp;
    e->vy = sinf(e->heading) * sp;
    e->x += e->vx * dt;
    e->y += e->vy * dt;
    if (e->x < e->r) e->x = e->r;
    if (e->x > g_level->worldW - e->r) e->x = g_level->worldW - e->r;
    if (e->y < e->r) e->y = e->r;
    if (e->y > g_level->worldH - e->r) e->y = g_level->worldH - e->r;

    if (e->hurt > 0.0f) e->hurt -= dt;
    if (e->muzzle > 0.0f) e->muzzle -= dt;

    /* 尾烟：拖着一条淡淡的线，在空战里能看清谁在追谁 */
    e->smokeAcc += dt * 26.0f;
    while (e->smokeAcc > 1.0f) {
        float back = e->heading + PI_F + randf_range(-0.25f, 0.25f);
        e->smokeAcc -= 1.0f;
        par_spawn_g(e->x + cosf(back) * e->r, e->y + sinf(back) * e->r,
                    cosf(back) * 18.0f, sinf(back) * 18.0f,
                    randf_range(0.35f, 0.75f), randf_range(2.0f, 3.6f),
                    (e->team == 1) ? RGB32(72, 74, 82) : RGB32(205, 210, 220), -6.0f);
    }
}

static void plane_fire(Entity *e)
{
    const PlaneSpec *ps = &g_planes[e->spec];
    Entity *b = spawn(T_BULLET);
    float ca = cosf(e->heading), sa = sinf(e->heading);
    float side = (e->gunSide++ & 1) ? 1.0f : -1.0f;
    if (b) {
        float ox = -sa * side * 9.0f, oy = ca * side * 9.0f;
        b->x = e->x + ca * (e->r + 8.0f) + ox;
        b->y = e->y + sa * (e->r + 8.0f) + oy;
        b->vx = ca * ps->bulletSpeed + e->vx * 0.35f;
        b->vy = sa * ps->bulletSpeed + e->vy * 0.35f;
        b->r = 3.6f;
        b->life = 1.15f;
        b->team = e->team;
        b->damage = ps->damage;
        b->vsGround = ps->vsGround;
        b->dmgAir = ps->damage;          /* 空战对飞机用原始伤害 */
        if (e->team == 1) { b->damage *= 0.75f; b->dmgAir *= 0.75f; }   /* 敌机火力略收一点，玩家有还手空间 */
        b->airShot = 1;                  /* 机炮在天上打，树和楼房挡不住 */
        b->color = (e->team == 0) ? RGB32(255, 236, 150) : RGB32(255, 120, 96);
        b->update = upd_bullet;
    }
    e->cooldown = ps->fireCd;
    e->muzzle = 0.07f;
    muzzle_fx(e->x + ca * (e->r + 10.0f), e->y + sa * (e->r + 10.0f), e->heading, 0.55f);
}

/* 投一枚航空炸弹：顺着飞机速度往前飞一小段，引信烧完落地大爆炸（炸坦克 / 防空车） */
static void bomb_drop(Entity *e)
{
    const PlaneSpec *ps = &g_planes[e->spec];
    Entity *b = spawn(T_BULLET);
    if (!b) return;
    b->bomb = 1;
    b->airShot = 1;
    b->team = e->team;
    b->x = e->x - cosf(e->heading) * (e->r * 0.3f);
    b->y = e->y - sinf(e->heading) * (e->r * 0.3f);
    b->vx = e->vx * 1.02f;
    b->vy = e->vy * 1.02f;
    b->r = 5.0f;
    b->fuse = 0.55f;
    b->life = 10.0f;
    b->damage = ps->bombDmg;
    if (e->update == upd_plane_patrol) b->damage *= 0.28f;   /* 陆战巡逻机只是偶尔骚扰：炸弹威力调小、不炸弹药架（别把玩家一下秒了） */
    b->color = RGB32(255, 196, 110);
    b->update = upd_bomb;
}

/* 打一轮火箭弹：一次射 2~4 发，机翼两边交替挂弹，稍微散开一点角度 */
static void plane_fire_rockets(Entity *e)
{
    const PlaneSpec *ps = &g_planes[e->spec];
    int n = ps->rockets, i;
    float base = e->heading;
    if (n < 1) n = 1;
    for (i = 0; i < n; i++) {
        Entity *b = spawn(T_BULLET);
        float off = ((float)i - (float)(n - 1) * 0.5f) * 11.0f;   /* 左右机翼错开 */
        float a = base + ((float)i - (float)(n - 1) * 0.5f) * 0.02f;
        float ca, sa;
        if (!b) break;
        ca = cosf(a); sa = sinf(a);
        b->x = e->x + cosf(base) * (e->r * 0.5f) - sinf(base) * off;
        b->y = e->y + sinf(base) * (e->r * 0.5f) + cosf(base) * off;
        b->vx = ca * 640.0f + e->vx * 0.30f;
        b->vy = sa * 640.0f + e->vy * 0.30f;
        b->r = 4.5f;
        b->life = 1.35f;
        b->team = e->team;
        b->damage = ps->rocketDmg;
        b->vsGround = 1.0f;
        b->dmgAir = 0.0f;
        b->rocket = 1;
        b->airShot = 1;
        b->color = RGB32(255, 220, 150);
        b->update = upd_bullet;
    }
    e->rocketCd = 1.8f;
    e->muzzle = 0.08f;
    {
        float ca = cosf(base), sa = sinf(base);
        muzzle_fx(e->x + ca * (e->r + 8.0f), e->y + sa * (e->r + 8.0f), base, 0.9f);
    }
}

/* 玩家开的飞机（空战模式 / 坦克局里的空中支援都走这里）
 *   A/D 或 ←/→ 转向，W/S 或 ↑/↓ 油门，空格 / 鼠标左键 机炮，Q 投炸弹，E 打火箭弹 */
static void upd_plane_player(Entity *e, float dt)
{
    const PlaneSpec *ps = &g_planes[e->spec];
    int left  = key_down('A') || key_down(VK_LEFT);
    int right = key_down('D') || key_down(VK_RIGHT);
    int thrUp = key_down('W') || key_down(VK_UP);
    int thrDn = key_down('S') || key_down(VK_DOWN);
    int fire  = g_mouseDown || key_down(VK_SPACE);
    float turnIn = (right ? 1.0f : 0.0f) - (left ? 1.0f : 0.0f);
    float target = 0.85f;

    if (thrUp) target = 1.0f;
    if (thrDn) target = 0.40f;
    e->throttle = lerpf(e->throttle, target, clampf(dt * 3.0f, 0.0f, 1.0f));
    e->bank = lerpf(e->bank, turnIn, clampf(dt * 6.0f, 0.0f, 1.0f));
    if (!plane_boundary_steer(e, dt))
        e->heading += turnIn * ps->turn * (0.75f + 0.25f * e->throttle) * dt;
    e->aim = e->heading;
    plane_move(e, dt);

    if (e->cooldown > 0.0f) e->cooldown -= dt;
    if (e->bombCd > 0.0f)   e->bombCd -= dt;
    if (e->rocketCd > 0.0f) e->rocketCd -= dt;
    if (fire && e->cooldown <= 0.0f) plane_fire(e);
    if (key_pressed('Q') && e->bombCd <= 0.0f) {
        bomb_drop(e);
        e->bombCd = 2.4f;
    }
    if (key_pressed('E') && e->rocketCd <= 0.0f) plane_fire_rockets(e);
}

/* 敌机缠斗一段：追玩家飞机、带提前量扫射；离得太近又没对正就脱离，免得绕圈死锁 */
static float plane_dogfight(Entity *e, float dt, Entity *tgt, int *wantFire)
{
    const PlaneSpec *ps = &g_planes[e->spec];
    float dx = tgt->x - e->x, dy = tgt->y - e->y;
    float dist = lenf(dx, dy);
    float lead = dist / maxf(300.0f, ps->bulletSpeed) * 0.60f;
    float want = atan2f(tgt->y + tgt->vy * lead - e->y, tgt->x + tgt->vx * lead - e->x);
    float diff = want - e->heading;
    float absd;
    float turnIn = 0.0f;

    while (diff >  PI_F) diff -= 2.0f * PI_F;
    while (diff < -PI_F) diff += 2.0f * PI_F;
    absd = fabsf(diff);
    *wantFire = 0;

    if (e->aiState != 1 && dist < 150.0f && absd > 0.70f) {
        e->aiState = 1;                 /* 太近了咬不到：先直飞脱离 0.8 秒再回头 */
        e->auxCd = 0.8f;
    }
    if (e->aiState == 1) {
        e->auxCd -= dt;
        if (e->auxCd <= 0.0f) e->aiState = 0;
    } else {
        turnIn = clampf(diff * 1.7f, -0.80f, 0.80f);
        if (!plane_boundary_steer(e, dt))
            e->heading += turnIn * ps->turn * 0.82f * dt;   /* 敌机转弯比玩家稍钝，玩家能绕到它后面 */
        if (absd < 0.17f && dist < 430.0f && dist > 55.0f) *wantFire = 1;
    }
    return turnIn;
}

/* 空战模式的敌机 / 支援时的拦截机：追最近的一架玩家飞机；没目标就飞一会儿自己离场 */
static void upd_plane_enemy(Entity *e, float dt)
{
    const PlaneSpec *ps = &g_planes[e->spec];
    Entity *tgt = nearest_player_plane(e->x, e->y);
    float turnIn = 0.0f;
    int wantFire = 0;

    if (!e->active) return;
    if (e->cooldown > 0.0f) e->cooldown -= dt;
    e->throttle = lerpf(e->throttle, 0.86f, clampf(dt * 3.0f, 0.0f, 1.0f));

    if (tgt) {
        turnIn = plane_dogfight(e, dt, tgt, &wantFire);
        e->aiLife = 3.0f;
        if (wantFire && e->cooldown <= 0.0f) {
            e->heading += randf_range(-0.07f, 0.07f);   /* 一点散布：不是激光制导，玩家有活路 */
            plane_fire(e);
            e->cooldown = ps->fireCd * 3.4f;            /* 敌机射速比玩家慢：点射而不是泼水 */
            if (++e->gunSide % 3 == 0) {                /* 打 3 发就拉起脱离 1.3 秒，给玩家咬尾的机会 */
                e->aiState = 1;
                e->auxCd = 1.3f;
            }
        }
    } else {
        plane_boundary_steer(e, dt);
        e->aiLife -= dt;
        if (e->aiLife <= 0.0f) { kill(e); return; }
    }
    e->bank = lerpf(e->bank, turnIn, clampf(dt * 6.0f, 0.0f, 1.0f));
    e->aim = e->heading;
    plane_move(e, dt);
}

/* 陆战里固定在天上巡逻的 2 架敌方飞机 NPC：
 *   - 平时沿地图中间的大圈慢慢绕，几乎不管地面；
 *   - 每隔十几到二十几秒才下来打一次：对着最近的玩家坦克俯冲、丢一颗炸弹 / 扫一梭子，然后拉起继续绕圈；
 *   - 玩家按 F 开着支援机上天时，它们就变成护航拦截机，掉头来咬你；
 *   - 被打下来后过一会儿补回 2 架。 */
static void upd_plane_patrol(Entity *e, float dt)
{
    const PlaneSpec *ps = &g_planes[e->spec];
    Entity *foe = nearest_player_plane(e->x, e->y);
    Entity *tank = NULL;
    float turnIn = 0.0f;
    int wantFire = 0;

    if (!e->active) return;
    if (e->cooldown > 0.0f) e->cooldown -= dt;
    if (e->bombCd > 0.0f)   e->bombCd -= dt;
    g_patrolAttackT += dt;

    /* 1) 玩家在天上：当成拦截机去狗斗 */
    if (foe) {
        g_patrolAttackT += dt;
        e->throttle = lerpf(e->throttle, 0.86f, clampf(dt * 3.0f, 0.0f, 1.0f));
        turnIn = plane_dogfight(e, dt, foe, &wantFire);
        if (wantFire && e->cooldown <= 0.0f) {
            e->heading += randf_range(-0.06f, 0.06f);
            plane_fire(e);
            e->cooldown = ps->fireCd * 3.4f;
            if (++e->gunSide % 3 == 0) { e->aiState = 1; e->auxCd = 1.1f; }
        }
        e->bank = lerpf(e->bank, turnIn, clampf(dt * 6.0f, 0.0f, 1.0f));
        e->aim = e->heading;
        plane_move(e, dt);
        return;
    }

    /* 2) 打地面：倒计时到了才开始一次攻击航线（aiState 1 = 正在俯冲攻击） */
    e->auxCd -= dt;
    tank = nearest_player(e->x, e->y);
    if (e->aiState == 0 && tank && e->auxCd <= 0.0f) {
        e->aiState = 1;
        e->aiLife = 5.5f;               /* 一次攻击航线最多 5.5 秒，打不到就拉起回去巡逻 */
        if (g_gameMode == GM_TANK) {
            char b[64];
            snprintf(b, sizeof(b), "ENEMY %s INBOUND!", ps->name);
            if (g_numPlayers >= 2) module_notice(g_player ? g_player : tank, b, RGB32(255, 130, 100));
            else hud_notice(b, RGB32(255, 130, 100), 2.2f);
        }
    }

    if (e->aiState == 1 && tank) {
        float dx = tank->x - e->x, dy = tank->y - e->y;
        float dist = lenf(dx, dy);
        float want = atan2f(tank->y + tank->vy * 0.25f - e->y, tank->x + tank->vx * 0.25f - e->x);
        float diff = want - e->heading;
        while (diff >  PI_F) diff -= 2.0f * PI_F;
        while (diff < -PI_F) diff += 2.0f * PI_F;
        e->throttle = lerpf(e->throttle, 0.78f, clampf(dt * 3.0f, 0.0f, 1.0f));
        if (!plane_boundary_steer(e, dt))
            e->heading += clampf(diff * 1.6f, -0.75f, 0.75f) * ps->turn * 0.72f * dt;

        /* 够近、机头对得差不多：丢一颗炸弹（一趟只丢一颗，丢完就拉起回去巡逻） */
        if (dist < 210.0f && fabsf(diff) < 0.75f && e->bombCd <= 0.0f) {
            bomb_drop(e);
            e->bombCd = 2.0f;
            g_patrolAttackT = 0.0f;
            e->aiState = 0;                          /* 丢完这颗就结束攻击航线 */
            e->auxCd = randf_range(16.0f, 26.0f);    /* 很少攻击：下一趟等 16~26 秒 */
        }
        if (e->aiState == 1 && fabsf(diff) < 0.14f && dist < 360.0f && e->cooldown <= 0.0f) {
            e->heading += randf_range(-0.05f, 0.05f);
            plane_fire(e);
            e->cooldown = ps->fireCd * 3.4f;
        }
        e->aiLife -= dt;
        /* 飞过头了（离得远而且机头已经背对目标）也结束这一趟 */
        if (e->aiState == 1 && (e->aiLife <= 0.0f || (dist > 420.0f && fabsf(diff) > 2.0f))) {
            e->aiState = 0;
            e->auxCd = randf_range(16.0f, 26.0f);   /* 很少攻击：下一趟要等 16~26 秒 */
        }
    } else {
        /* 3) 巡逻：绕着地图中间的大椭圆慢慢飞 */
        float cx = g_level->worldW * 0.5f, cy = g_level->worldH * 0.5f;
        float ang = g_time * 0.16f + (float)e->pid * PI_F;
        float wx = cx + cosf(ang) * (g_level->worldW * 0.30f);
        float wy = cy + sinf(ang) * (g_level->worldH * 0.26f);
        float want = atan2f(wy - e->y, wx - e->x);
        float diff = want - e->heading;
        while (diff >  PI_F) diff -= 2.0f * PI_F;
        while (diff < -PI_F) diff += 2.0f * PI_F;
        e->throttle = lerpf(e->throttle, 0.62f, clampf(dt * 2.5f, 0.0f, 1.0f));
        if (!plane_boundary_steer(e, dt))
            e->heading += clampf(diff * 1.3f, -0.6f, 0.6f) * ps->turn * 0.72f * dt;
    }
    e->bank = lerpf(e->bank, turnIn, clampf(dt * 6.0f, 0.0f, 1.0f));
    e->aim = e->heading;
    plane_move(e, dt);
}

/* 生成 / 补刷一架陆战巡逻机（固定 2 架） */
static void spawn_patrol_plane(int idx)
{
    static const int specs[2] = { 1, 2 };     /* 一架 Bf109、一架零式 */
    float cx = g_level->worldW * 0.5f, cy = g_level->worldH * 0.5f;
    float ang = randf_range(0.0f, 2.0f * PI_F);
    float x = clampf(cx + cosf(ang) * g_level->worldW * 0.30f, 100.0f, g_level->worldW - 100.0f);
    float y = clampf(cy + sinf(ang) * g_level->worldH * 0.24f, 100.0f, g_level->worldH - 100.0f);
    Entity *e = spawn_plane(specs[idx & 1], 1, x, y, ang + PI_F * 0.5f);
    if (!e) return;
    e->pid = idx;                 /* 只用来错开两架飞机的巡逻相位 */
    e->update = upd_plane_patrol;
    e->aiState = 0;
    e->aiLife = 0.0f;
    e->auxCd = randf_range(10.0f, 18.0f);
    e->throttle = 0.62f;
}

/* 防空车：盯着天上的飞机打高射炮，三连发带提前量，炮弹会在空中开花
 * （4.3 削弱：射程 560、单发对空 7 伤害、开火间隔拉长一倍多、带散布，不再是看不见的秒杀） */
static void upd_spaa(Entity *e, float dt)
{
    const TankSpec *sp = &g_specs[e->spec];
    Entity *tgt;
    float dx, dy, dist, range;

    if (!e->active) return;
    if (e->hurt > 0.0f) e->hurt -= dt;
    if (e->cooldown > 0.0f) e->cooldown -= dt;
    if (e->muzzle > 0.0f) e->muzzle -= dt;
    e->vx *= 0.88f;
    e->vy *= 0.88f;
    e->x += e->vx * dt;
    e->y += e->vy * dt;

    if (g_state != 0) return;
    tgt = nearest_player_plane(e->x, e->y);
    if (!tgt) return;
    dx = tgt->x - e->x; dy = tgt->y - e->y;
    dist = lenf(dx, dy);
    e->aim = angle_lerp(e->aim, atan2f(dy, dx), clampf(dt * 2.5f, 0.0f, 1.0f));
    range = minf(sp->range, 520.0f);
    if (dist < range && e->cooldown <= 0.0f) {
        float t = dist / sp->bulletSpeed;
        float ang = atan2f(tgt->y + tgt->vy * t * 0.70f - e->y,
                           tgt->x + tgt->vx * t * 0.70f - e->x);
        float df = ang - e->aim;
        int burst;
        while (df >  PI_F) df -= 2.0f * PI_F;
        while (df < -PI_F) df += 2.0f * PI_F;
        if (fabsf(df) < 0.34f) {
            for (burst = 0; burst < 3; burst++) {
                Entity *b = spawn(T_BULLET);
                if (!b) break;
                {
                    float a = ang + randf_range(-0.11f, 0.11f);
                    float ca = cosf(a), sa = sinf(a);
                    b->x = e->x + ca * (e->r + 12.0f);
                    b->y = e->y + sa * (e->r + 12.0f);
                    b->vx = ca * sp->bulletSpeed;
                    b->vy = sa * sp->bulletSpeed;
                    b->r = 5.0f;
                    b->life = 1.15f;
                    b->team = 1;
                    b->damage = sp->damage * 0.6f;
                    b->dmgAir = 6.0f;
                    b->flak = 1;
                    b->airShot = 1;
                    b->color = RGB32(255, 150, 80);
                    b->update = upd_bullet;
                }
            }
            e->cooldown = sp->fireCd * randf_range(2.6f, 3.4f);
            e->muzzle = 0.07f;
            muzzle_fx(e->x + cosf(e->aim) * (e->r + 18.0f),
                      e->y + sinf(e->aim) * (e->r + 18.0f), e->aim, 0.85f);
            if (g_shake < 1.0f) g_shake = 1.0f;
        }
    }
}

static void spawn_spaa(void)
{
    const TankSpec *sp = &g_specs[SPAA_SPEC];
    Entity *t = spawn(T_TANK);
    float x = 0.0f, y = 0.0f;
    if (!t) return;
    find_spot(&x, &y, sp->radius, 420.0f);
    t->x = x; t->y = y;
    t->r = sp->radius;
    t->hp = (int)sp->hp;
    t->maxHp = (int)sp->hp;
    t->spec = SPAA_SPEC;
    t->team = 1;
    t->aim = randf_range(0.0f, 2.0f * PI_F);
    t->heading = t->aim;
    t->color = sp->body;
    t->update = upd_spaa;
    modules_init(t, sp->hp);
}

static void spawn_air_enemy(void)
{
    static const int order[6] = { 1, 2, 0, 3, 5, 4 };
    int spec = order[g_airTier % 6];
    Entity *ref = g_airPlayer ? g_airPlayer : (g_supPlane ? g_supPlane : NULL);
    float cx = g_level->worldW * 0.5f, cy = g_level->worldH * 0.5f;
    float ang, x, y;
    Entity *e;

    g_airTier++;
    if (ref && ref->active) { cx = ref->x; cy = ref->y; }
    ang = randf_range(0.0f, 2.0f * PI_F);
    x = clampf(cx + cosf(ang) * 440.0f, 90.0f, g_level->worldW - 90.0f);
    y = clampf(cy + sinf(ang) * 440.0f, 90.0f, g_level->worldH - 90.0f);
    e = spawn_plane(spec, 1, x, y, atan2f(cy - y, cx - x));
    if (e) { e->aiLife = 3.0f; e->throttle = 0.86f; }
}

static void destroy_plane(Entity *p)
{
    const PlaneSpec *ps;
    if (!p || !p->active) return;
    ps = &g_planes[p->spec];
    explode(p->x, p->y, ps->body, 44, 520.0f, 10.0f);
    explode(p->x, p->y, RGB32(255, 170, 80), 24, 380.0f, 5.0f);
    ring_spawn(p->x, p->y, 8.0f, 150.0f, 0.55f, RGB32(255, 200, 130), 4.0f);
    if (p->team == 1) {
        g_flash = 0.14f;
        g_score += ps->score;
        g_kills++;
        econ_bounty(PLANE_BOUNTY, p->x, p->y);     /* 4.7：打下一架敌机也进账 */
        float_text_spawn(p->x, p->y - 26.0f, RGB32(255, 232, 130), 1, "+%d", ps->score);
        kill(p);
    } else if (p == g_airPlayer) {
        g_flash = 0.22f;
        kill(p);
        g_airPlayer = NULL;
        match_end();
    } else if (p == g_supPlane) {
        g_flash = 0.22f;
        kill(p);
        g_supPlane = NULL;
        g_airSupport = 0;
        g_supCd = 15.0f;
        hud_notice("AIRCRAFT LOST - BACK IN TANK", RGB32(255, 120, 90), 2.5f);
    } else {
        kill(p);
    }
}

static void damage_plane(Entity *p, float dmg)
{
    if (!p || !p->active || g_state != 0) return;
    if (dmg < 1.0f) dmg = 1.0f;
    p->hp -= (int)dmg;
    p->hurt = 0.12f;
    if (p->team == 1)
        float_text_spawn(p->x + randf_range(-8.0f, 8.0f), p->y - 20.0f,
                         RGB32(255, 240, 200), 0, "-%d", (int)dmg);
    if (p->hp <= 0) destroy_plane(p);
}

/* 范围爆炸伤害（炸弹 / 火箭弹）：
 *   team = 0 → 炸敌方坦克（T_TANK）和半径内的敌方飞机；
 *   team = 1 → 炸玩家坦克和半径内的玩家飞机。
 * 离爆心越远伤害越低（中心 100%，边缘 40%）。 */
static void splash_damage_x(float x, float y, float radius, float dmg, int team, int moduleHit)
{
    int i;
    for (i = 0; i < MAX_ENTITIES; i++) {
        Entity *t = &g_ent[i];
        float d, k;
        if (!t->active) continue;
        d = lenf(t->x - x, t->y - y);
        if (d > radius + t->r) continue;
        k = 1.0f - 0.6f * clampf((d - t->r * 0.5f) / radius, 0.0f, 1.0f);
        if (team == 0) {
            if (t->type == T_TANK && t->team == 1) {
                impact_fx(t->x, t->y, RGB32(255, 200, 120), 1);
                damage_tank(t, dmg * k, x, y);
            } else if (t->type == T_PLANE && t->team == 1) {
                damage_plane(t, dmg * k * 0.55f);
            }
        } else {
            if (t->type == T_TANK && t->team == 0 && t->ally) {
                /* 4.5：敌方爆炸也会波及 AI 队友 */
                impact_fx(t->x, t->y, RGB32(255, 180, 120), 1);
                damage_tank(t, dmg * k, x, y);
            } else if (t->type == T_PLAYER) {
                if (moduleHit) {
                    damage_player(t, dmg * k, x, y);
                } else if (g_state == 0 && t->active) {
                    /* 只扣血、不走模块判定 */
                    int pid = (t->pid >= 0 && t->pid < MAX_PLAYERS) ? t->pid : 0;
                    g_pHp[pid] -= (int)(dmg * k);
                    if (g_pHp[pid] < 0) g_pHp[pid] = 0;
                    t->hp = g_pHp[pid];
                    t->hurt = 0.15f;
                    g_flash = 0.18f;
                    if (g_shake < 6.0f) g_shake = 6.0f;
                    if (g_pHp[pid] <= 0) player_die(t);
                }
            } else if (t->type == T_PLANE && t->team == 0) {
                damage_plane(t, dmg * k * 0.55f);
            }
        }
    }
}

static void splash_damage(float x, float y, float radius, float dmg, int team)
{
    splash_damage_x(x, y, radius, dmg, team, 1);
}

/* 坦克对局里按 F：起飞支援 / 返航回到坦克 */
static void air_support_toggle(void)
{
    if (g_gameMode != GM_TANK || g_state != 0) return;
    if (g_airSupport) {
        if (g_supPlane && g_supPlane->active) { g_supPlane->active = 0; g_entCount--; }
        g_supPlane = NULL;
        g_airSupport = 0;
        g_supCd = 8.0f;
        hud_notice("BACK IN TANK", COLOR_ACCENT, 2.0f);
        return;
    }
    if (!g_player || !g_player->active) return;
    if (g_supCd > 0.0f) {
        char b[48];
        snprintf(b, sizeof(b), "AIR SUPPORT READY IN %.0fs", g_supCd);
        hud_notice(b, RGB32(255, 214, 120), 1.5f);
        return;
    }
    {
        const PlaneSpec *ps = &g_planes[g_planeSel];
        float hx = clampf(g_player->x + cosf(g_player->aim) * 260.0f, 120.0f, g_level->worldW - 120.0f);
        float hy = clampf(g_player->y + sinf(g_player->aim) * 260.0f, 120.0f, g_level->worldH - 120.0f);
        Entity *e = spawn_plane(g_planeSel, 0, hx, hy, g_player->aim);
        char b[64];
        if (!e) return;
        e->throttle = 0.9f;
        g_supPlane = e;
        g_airSupport = 1;
        g_airTier = 0;
        g_airSpawnT = 2.0f;
        snprintf(b, sizeof(b), "AIR SUPPORT: %s (%d)", ps->name, ps->year);
        hud_notice(b, COLOR_ACCENT, 2.5f);
    }
}

/* 空战模式里按 1-6 换飞机（血量百分比保留，同坦克换车） */
static void player_switch_plane(int spec)
{
    Entity *p = g_airPlayer;
    float ratio;
    if (g_gameMode != GM_AIR) return;
    if (spec < 0 || spec >= PLANE_COUNT) return;
    g_planeSel = spec;
    if (!p || !p->active || g_state != 0 || p->spec == spec) return;
    ratio = (p->maxHp > 0) ? (float)p->hp / (float)p->maxHp : 1.0f;
    p->spec = spec;
    p->r = g_planes[spec].radius;
    p->maxHp = (int)g_planes[spec].hp;
    p->hp = (int)((float)p->maxHp * ratio + 0.5f);
    if (p->hp < 1) p->hp = 1;
    p->cooldown = 0.2f;
    {
        char b[64];
        snprintf(b, sizeof(b), "SWITCHED TO %s (%d)", g_planes[spec].name, g_planes[spec].year);
        hud_notice(b, COLOR_ACCENT, 2.0f);
    }
}

/* =========================== 10. 全局更新 ================================ */

static void camera_update(float dt)
{
    float tx, ty;
    int i, cnt = 0;
    float minx = 0.0f, maxx = 0.0f, miny = 0.0f, maxy = 0.0f;
    Entity *fly = NULL;
    if (!g_level) return;

    /* 空战模式 / 支援飞行：镜头跟着飞机走，并稍微往前带一点视野 */
    if (g_gameMode == GM_AIR) fly = g_airPlayer;
    else if (g_airSupport)    fly = g_supPlane;
    if (fly && fly->active) {
        tx = fly->x + fly->vx * 0.22f - WIN_W * 0.5f;
        ty = fly->y + fly->vy * 0.22f - WIN_H * 0.5f;
        tx = clampf(tx, 0.0f, maxf(0.0f, g_level->worldW - WIN_W));
        ty = clampf(ty, 0.0f, maxf(0.0f, g_level->worldH - WIN_H));
        g_camX = lerpf(g_camX, tx, clampf(dt * 6.0f, 0.0f, 1.0f));
        g_camY = lerpf(g_camY, ty, clampf(dt * 6.0f, 0.0f, 1.0f));
        return;
    }

    for (i = 0; i < MAX_PLAYERS; i++) {
        Entity *p = g_players[i];
        if (!p || !p->active || p->type != T_PLAYER) continue;
        if (cnt == 0) { minx = maxx = p->x; miny = maxy = p->y; }
        else {
            if (p->x < minx) minx = p->x;
            if (p->x > maxx) maxx = p->x;
            if (p->y < miny) miny = p->y;
            if (p->y > maxy) maxy = p->y;
        }
        cnt++;
    }

    if (cnt == 1) {
        tx = (minx + maxx) * 0.5f - WIN_W * 0.5f;
        ty = (miny + maxy) * 0.5f - WIN_H * 0.5f;
    } else if (cnt >= 2) {
        /* 双人：两人离得不算太远就取中点，保证同屏都看得见；太远就跟 P1 */
        if (maxx - minx <= WIN_W - 120.0f && maxy - miny <= WIN_H - 120.0f) {
            tx = (minx + maxx) * 0.5f - WIN_W * 0.5f;
            ty = (miny + maxy) * 0.5f - WIN_H * 0.5f;
        } else if (g_player && g_player->active) {
            tx = g_player->x - WIN_W * 0.5f;
            ty = g_player->y - WIN_H * 0.5f;
        } else {
            tx = (minx + maxx) * 0.5f - WIN_W * 0.5f;
            ty = (miny + maxy) * 0.5f - WIN_H * 0.5f;
        }
    } else {
        tx = g_level->worldW * 0.5f - WIN_W * 0.5f;
        ty = g_level->worldH * 0.5f - WIN_H * 0.5f;
    }
    tx = clampf(tx, 0.0f, maxf(0.0f, g_level->worldW - WIN_W));
    ty = clampf(ty, 0.0f, maxf(0.0f, g_level->worldH - WIN_H));

    g_camX = lerpf(g_camX, tx, clampf(dt * 9.0f, 0.0f, 1.0f));
    g_camY = lerpf(g_camY, ty, clampf(dt * 9.0f, 0.0f, 1.0f));
}

static void update_all(float dt)
{
    int i;

    g_time += dt;

    for (i = 0; i < MAX_ENTITIES; i++) {
        Entity *e = &g_ent[i];
        if (!e->active) continue;
        if (e->update) e->update(e, dt);
    }

    /* 4.4 车辆软碰撞：两辆车挤到一起会互相推开（用血量粗当质量，重车推轻车），并沿碰撞方向交换一点动量 */
    if (g_gameMode == GM_TANK && g_state == 0) {
        int j;
        for (i = 0; i < MAX_ENTITIES; i++) {
            Entity *a = &g_ent[i];
            if (!a->active || (a->type != T_TANK && a->type != T_PLAYER)) continue;
            for (j = i + 1; j < MAX_ENTITIES; j++) {
                Entity *b = &g_ent[j];
                float dx, dy, d, minD, push, ma, mb, nx, ny;
                if (!b->active || (b->type != T_TANK && b->type != T_PLAYER)) continue;
                dx = b->x - a->x; dy = b->y - a->y; d = lenf(dx, dy);
                minD = a->r + b->r;
                if (d >= minD) continue;
                if (d < 0.001f) { dx = 1.0f; dy = 0.0f; d = 1.0f; }
                nx = dx / d; ny = dy / d;
                push = minD - d;
                ma = (float)(a->maxHp > 0 ? a->maxHp : 100);
                mb = (float)(b->maxHp > 0 ? b->maxHp : 100);
                a->x -= nx * push * (mb / (ma + mb));
                a->y -= ny * push * (mb / (ma + mb));
                b->x += nx * push * (ma / (ma + mb));
                b->y += ny * push * (ma / (ma + mb));
                {
                    float rvn = (b->vx - a->vx) * nx + (b->vy - a->vy) * ny;
                    if (rvn < 0.0f) {
                        float imp = -rvn * 1.25f / (1.0f / ma + 1.0f / mb);
                        a->vx -= imp / ma * nx; a->vy -= imp / ma * ny;
                        b->vx += imp / mb * nx; b->vy += imp / mb * ny;
                    }
                }
            }
        }
    }

    par_update(dt);
    ring_update(dt);
    float_update(dt);

    /* 残骸冒烟 */
    for (i = 0; i < MAX_WRECKS; i++) {
        Wreck *w = &g_wreck[i];
        if (!w->active) continue;
        w->life -= dt;
        if (w->life <= 0.0f) { w->active = 0; continue; }
        if (w->life > 18.0f) {
            w->smokeAcc += dt * 10.0f;
            while (w->smokeAcc > 1.0f) {
                w->smokeAcc -= 1.0f;
                par_spawn_g(w->x + randf_range(-8.0f, 8.0f), w->y + randf_range(-8.0f, 8.0f),
                            randf_range(-16.0f, 16.0f), randf_range(-52.0f, -18.0f),
                            randf_range(0.8f, 1.8f), randf_range(4.0f, 8.0f),
                            RGB32(52, 50, 50), -26.0f);
            }
        }
    }

    if (g_flash > 0.0f) g_flash -= dt * 3.0f;
    if (g_flash < 0.0f) g_flash = 0.0f;
    for (i = 0; i < MAX_PLAYERS; i++)
        if (g_pNoticeT[i] > 0.0f) g_pNoticeT[i] -= dt;

    if (g_shake > 0.0f) {
        g_shake -= dt * 26.0f;
        if (g_shake < 0.0f) g_shake = 0.0f;
        g_shakeX = randf_range(-g_shake, g_shake);
        g_shakeY = randf_range(-g_shake, g_shake);
    } else {
        g_shakeX = g_shakeY = 0.0f;
    }

    /* 场上永远最多 MAX_ENEMIES(2) 辆：只有打死一辆、空出位置，才会补刷下一辆 */
    g_enemyMax = MAX_ENEMIES;
    if (g_supCd > 0.0f) g_supCd -= dt;
    if (g_airSpawnT > 0.0f) g_airSpawnT -= dt;

    if (g_gameMode == GM_AIR) {
        /* 空战模式：天上最多同时 MAX_AIR_ENEMIES 架敌机，地上常驻 2 辆防空车 */
        if (g_state == 0) {
            int planes = 0, aa = 0, j;
            for (i = 0; i < MAX_ENTITIES; i++) {
                Entity *e = &g_ent[i];
                if (!e->active) continue;
                if (e->type == T_PLANE && e->team == 1) planes++;
                if (e->type == T_TANK && e->spec == SPAA_SPEC) aa++;
            }
            if (g_airSpawnT <= 0.0f) {
                if (planes < MAX_AIR_ENEMIES) { spawn_air_enemy(); g_airSpawnT = 1.8f; }
                else if (aa < 2) { spawn_spaa(); g_airSpawnT = 6.0f; }
            }
            /* 防空车数量不够时即时补一辆（刚被打掉） */
            for (j = aa; j < 2; j++) spawn_spaa();
        }
    } else if (g_state == 0) {
        int alive = 0, patrol = 0, j;
        for (i = 0; i < MAX_ENTITIES; i++) {
            Entity *e = &g_ent[i];
            if (!e->active) continue;
            if (e->type == T_TANK && e->team == 1 && !e->ally) alive++;   /* 4.5：只数敌方，AI 队友不算 */
            if (e->type == T_PLANE && e->team == 1) patrol++;
        }
        /* 4.5 慢节奏：打死一辆敌车后，要等 ENEMY_RESPAWN_DELAY 秒才补刷下一辆（倒计时在击毁时开始） */
        /* 4.8：闯关关卡已经打够目标（或已经过关 / 失败）就不再补怪，让玩家清场 */
        if (g_enemySpawnT > 0.0f) g_enemySpawnT -= dt;
        /* 歼灭规则：打死不补；复活规则：按慢节奏延迟补刷；闯关关卡不补怪 */
        if (g_camp && g_campStage != 0) { /* 不刷新敌人 */ }
        else if (g_matchActive && g_matchRule == MATCH_RULE_ANNIHIL) { /* 歼灭：不重生 */ }
        else if (alive < g_enemyMax && g_enemySpawnT <= 0.0f) {
            spawn_enemy();
            g_enemySpawnT = ENEMY_RESPAWN_DELAY;
        }
        /* 4.5 AI 队友：每个队友格子的阵亡倒计时独立计算，到点后各自重新归队 */
        for (j = 0; j < MAX_ALLIES; j++) {
            if (g_allyDeadT[j] > 0.0f) g_allyDeadT[j] -= dt;
            if (g_allyDeadT[j] < 0.0f) g_allyDeadT[j] = 0.0f;
        }
        if (g_allyEnabled) {
            int noRespawn = (g_matchActive && g_matchRule == MATCH_RULE_ANNIHIL);  /* 歼灭：队友也不重生 */
            for (j = 0; j < MAX_ALLIES; j++) {
                Entity *a = g_allies[j];
                if (!a || !a->active) {
                    if (!noRespawn && g_allyDeadT[j] <= 0.0f) spawn_ally(j);
                }
            }
        }
        /* 玩家阵亡倒计时：复活规则到点重生，载具沿用死前选好的那辆 */
        for (j = 0; j < MAX_PLAYERS; j++) {
            if (g_pDeadT[j] > 0.0f) {
                g_pDeadT[j] -= dt;
                if (g_pDeadT[j] <= 0.0f) {
                    g_pDeadT[j] = 0.0f;
                    player_respawn(j);
                }
            }
        }
        /* 陆战固定 2 架敌方巡逻机：被打下来后隔一会儿补回 2 架（不会超过 2 架） */
        if (g_patrolRespawnT > 0.0f) g_patrolRespawnT -= dt;
        if (patrol < MAX_PATROL_PLANES && g_patrolRespawnT <= 0.0f) {
            spawn_patrol_plane(patrol);
            g_patrolRespawnT = 8.0f;
        }
    }

    camera_update(dt);
}

/* ======================= 10.5 在线联机（4.6 新增） ========================
 * 架构：主机权威（Host Authoritative）
 *   房主（主机）= P1，在自己电脑上跑完整的游戏逻辑；
 *   加入者（客户端）= P2，只把 WASD / 鼠标瞄准 / 开火 / 切弹种 / 换车 发给主机，
 *   主机每秒 30 次回发一张整张战场快照（全部实体、子弹、残骸、粒子、HUD 数据），
 *   客户端拿到快照直接画出来（不做本地模拟，所以两边战场永远一致，不会不同步）。
 * 传输：UDP（Winsock2，链接 -lws2_32），默认端口 47615。
 *   同一 WiFi / 局域网：主机在大厅广播房间信标，加入界面会自动发现。
 *   外网：房主在路由器上把 UDP 47615 映射到自己电脑，加入者手输房主公网 IP。
 * ========================================================================= */

#define NET_PORT            47615
#define NET_MAGIC           0x3436454Du    /* 'M''E''4''6' */
#define NET_VER             1u
#define NET_MAX_PACKET      60000
#define NET_MAX_SEND_ENTS   96
#define NET_MAX_SEND_PARS   420
#define NET_STATE_DT        (1.0f / 30.0f)
#define NET_FX_RESERVE      ((int)(sizeof(Ring) * MAX_RINGS + sizeof(FloatText) * MAX_FLOATS + sizeof(Wreck) * MAX_WRECKS) + 16)

enum { PKT_JOIN = 1, PKT_WELCOME, PKT_REJECT, PKT_BEACON, PKT_INPUT, PKT_STATE, PKT_BYE };

typedef struct { unsigned magic, type, seq; } NetHdr;
typedef struct { NetHdr h; unsigned ver; char name[16]; } NetJoinPkt;
typedef struct { NetHdr h; unsigned ver; int levelIdx; int yourPid; char hostName[16]; } NetWelcomePkt;
typedef struct { NetHdr h; char reason[64]; } NetRejectPkt;
typedef struct { NetHdr h; char text[64]; int inGame; int levelIdx; } NetBeaconPkt;
typedef struct { NetHdr h; unsigned seq; NetInputState in; } NetInputPkt;
typedef struct { NetHdr h; } NetByePkt;

typedef struct {
    int    idx;            /* 在 g_ent[] 里的下标 */
    Entity e;              /* e.update 槽里放的是函数编号，不传真实指针（防跨机地址不同） */
} NetEnt;

typedef struct {
    float    x, y, size, life, maxLife;
    unsigned color;
} NetPar;

typedef struct {
    float time;
    float camX, camY;
    float shakeX, shakeY, flash;
    int   score, kills, state, gameMode, numPlayers, levelIdx, planeSel;
    int   airSupport, airTier;
    float supCd, enemySpawnT, airSpawnT, patrolRespawnT;
    int   pHp[MAX_PLAYERS], pMaxHp[MAX_PLAYERS], pAmmo[MAX_PLAYERS];
    float pNoticeT[MAX_PLAYERS];
    unsigned pNoticeCol[MAX_PLAYERS];
    char  pNotice[MAX_PLAYERS][48];
    float allyDeadT[MAX_ALLIES];
    int   allyEnabled, enemyMax;
    int   playerIdx[MAX_PLAYERS];
    int   allyIdx[MAX_ALLIES];
    int   airPlayerIdx, supPlaneIdx;
    /* 4.7 经济联机同步：资金 / 已解锁载具 / 本局收益由房主下发，客户端只显示（车库联机时不开） */
    int   money, unlocked, matchEarn;
    unsigned ackInputSeq, ackAmmoSeq, ackSpecSeq, ackRestartSeq;
    int   entN, parN;
} NetStateHdr;

static SOCKET g_netSock = INVALID_SOCKET;
static struct sockaddr_in g_netPeerAddr;      /* 主机：客户端地址；客户端：主机地址 */
static int      g_netPeerKnown;
static int      g_netWsaReady;
static unsigned g_netSeqOut;
static unsigned g_netAckInSeq;                /* 主机：客户端最新输入序号（回给客户端算延迟） */
static unsigned g_netSeenAmmo, g_netSeenSpec, g_netSeenRestart;          /* 主机：已执行的客户端事件计数 */
static unsigned g_netCliAmmoSeq, g_netCliSpecSeq, g_netCliRestartSeq;    /* 客户端：本地事件累计计数 */
static int      g_netCliSpecVal;
static float    g_netCliRecvT;                /* 客户端：离上次收到主机快照过了多久 */
static float    g_netInputT;                  /* 主机：离上次收到客户端输入过了多久 */
static float    g_netSendAcc;
static unsigned g_netLastAckIn;               /* 客户端：最近一次主机确认的输入序号 */
static double   g_netSentTime[64];
static unsigned g_netSentSeq[64];
static int      g_netLog;
static int      g_netLogN;

/* 在线子菜单 / 建房大厅 / 加入界面用到的状态 */
static int    g_onlineSel;
static char   g_netHostErr[96];
static float  g_netHostBeaconT;
static int    g_netJoinState;                 /* 0 输入 IP，1 正在连接，2 连接失败 */
static float  g_netJoinT, g_netJoinSendT;
static char   g_netJoinMsg[160];
static struct sockaddr_in g_netJoinTarget;
static int    g_netAutoJoin;
static int    g_netDiscOk;                    /* 1 = 收到过局域网房间信标 */
static char   g_netDiscIp[32];
static int    g_netDiscInGame;
static int    g_netDiscIdx;
static unsigned char g_netSendBuf[NET_MAX_PACKET];

static void net_log(const char *tag, const char *fmt, ...)
{
    char path[300];
    const char *tmp;
    FILE *f;
    va_list ap;
    if (!g_netLog) return;
    tmp = getenv("TEMP");
    if (!tmp) tmp = ".";
    snprintf(path, sizeof(path), "%s\\minien_net_%s.log", tmp, tag);
    f = fopen(path, "a");
    if (!f) return;
    fprintf(f, "[%s] ", tag);
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fclose(f);
}

/* ---------- 10.5.1 实体回调函数编号（不传指针，跨机器安全） ---------- */
static const UpdateFn g_netFnTab[] = {
    NULL, upd_player, upd_tank, upd_ally, upd_bullet,
    upd_plane_player, upd_plane_enemy, upd_plane_patrol, upd_spaa, upd_bomb
};
#define NET_FN_COUNT ((int)(sizeof(g_netFnTab) / sizeof(g_netFnTab[0])))

typedef union { UpdateFn fn; unsigned char b[sizeof(UpdateFn)]; } NetFnBits;

/* 把一个“假指针”的编号写到实体回调槽里（只在快照副本上用，别拿去调） */
static unsigned char net_ent_get_fn(const Entity *e)
{
    NetFnBits u;
    u.fn = e->update;
    return u.b[0];
}

static unsigned char net_fn_to_id(UpdateFn f)
{
    int i;
    if (!f) return 0;
    for (i = 1; i < NET_FN_COUNT; i++)
        if (g_netFnTab[i] == f) return (unsigned char)i;
    return 0;
}

static UpdateFn net_id_to_fn(unsigned char id)
{
    return (id < NET_FN_COUNT) ? g_netFnTab[id] : NULL;
}

static int net_ent_index(const Entity *e)
{
    if (!e) return -1;
    if (e < &g_ent[0] || e >= &g_ent[MAX_ENTITIES]) return -1;
    return (int)(e - &g_ent[0]);
}

/* ---------- 10.5.2 Winsock 小工具 ---------- */
static int net_wsa_start(void)
{
    WSADATA wd;
    if (g_netWsaReady) return 1;
    if (WSAStartup(MAKEWORD(2, 2), &wd) != 0) return 0;
    g_netWsaReady = 1;
    return 1;
}

static void net_sock_close(void)
{
    if (g_netSock != INVALID_SOCKET) {
        closesocket(g_netSock);
        g_netSock = INVALID_SOCKET;
    }
}

static void net_sock_nonblock(SOCKET s, int broadcast)
{
    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
    if (broadcast) {
        BOOL b = TRUE;
        setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&b, sizeof(b));
    }
}

static int net_sock_sendto(SOCKET s, const void *buf, int len, const struct sockaddr_in *to)
{
    if (s == INVALID_SOCKET) return -1;
    return (int)sendto(s, (const char *)buf, len, 0, (const struct sockaddr *)to, sizeof(*to));
}

/* 解析 "1.2.3.4" 或 "1.2.3.4:端口" */
static int net_parse_ip(const char *str, struct sockaddr_in *out, unsigned short defPort)
{
    char host[64];
    const char *colon = strchr(str, ':');
    size_t n = colon ? (size_t)(colon - str) : strlen(str);
    if (n == 0 || n >= sizeof(host)) return 0;
    memcpy(host, str, n);
    host[n] = '\0';
    memset(out, 0, sizeof(*out));
    out->sin_family = AF_INET;
    out->sin_port = htons(colon ? (unsigned short)atoi(colon + 1) : defPort);
    return inet_pton(AF_INET, host, &out->sin_addr) == 1;
}

/* 本机局域网 IP 列表（建房大厅里显示给房主看，好告诉队友） */
static int net_local_ips(char ips[][32], int max)
{
    char host[256];
    struct addrinfo hints, *res = NULL, *p;
    int n = 0;
    if (gethostname(host, sizeof(host)) != 0) return 0;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, NULL, &hints, &res) != 0) return 0;
    for (p = res; p && n < max; p = p->ai_next) {
        char buf[32];
        const struct sockaddr_in *sa = (const struct sockaddr_in *)p->ai_addr;
        int k, dup = 0;
        if (!sa || !inet_ntop(AF_INET, &sa->sin_addr, buf, sizeof(buf))) continue;
        if (strncmp(buf, "127.", 4) == 0) continue;
        for (k = 0; k < n; k++) if (strcmp(ips[k], buf) == 0) dup = 1;
        if (!dup) {
            int blen = (int)strlen(buf);
            if (blen > 31) blen = 31;
            memcpy(ips[n], buf, (size_t)blen);
            ips[n][blen] = '\0';
            n++;
        }
    }
    freeaddrinfo(res);
    return n;
}

/* ---------- 10.5.3 快照打包（主机） / 还原（客户端） ---------- */
static int net_build_state(unsigned char *buf, int cap)
{
    NetStateHdr st;
    NetHdr h;
    NetEnt *ents;
    NetPar *pars;
    int i, off, nEnt = 0, nPar = 0;

    if (cap < (int)(sizeof(NetHdr) + sizeof(NetStateHdr)) + 16) return 0;
    memset(&st, 0, sizeof(st));
    st.time = g_time;
    st.camX = g_camX; st.camY = g_camY;
    st.shakeX = g_shakeX; st.shakeY = g_shakeY; st.flash = g_flash;
    st.score = g_score; st.kills = g_kills; st.state = g_state;
    st.money = g_money; st.unlocked = g_unlocked; st.matchEarn = g_matchEarn;
    st.gameMode = g_gameMode; st.numPlayers = g_numPlayers; st.levelIdx = g_levelIdx;
    st.planeSel = g_planeSel; st.airSupport = g_airSupport; st.airTier = g_airTier;
    st.supCd = g_supCd; st.enemySpawnT = g_enemySpawnT;
    st.airSpawnT = g_airSpawnT; st.patrolRespawnT = g_patrolRespawnT;
    for (i = 0; i < MAX_PLAYERS; i++) {
        st.pHp[i] = g_pHp[i]; st.pMaxHp[i] = g_pMaxHp[i]; st.pAmmo[i] = g_pAmmo[i];
        st.pNoticeT[i] = g_pNoticeT[i]; st.pNoticeCol[i] = g_pNoticeCol[i];
        memcpy(st.pNotice[i], g_pNotice[i], sizeof(st.pNotice[i]));
        st.pNotice[i][sizeof(st.pNotice[i]) - 1] = '\0';
        st.playerIdx[i] = net_ent_index(g_players[i]);
    }
    for (i = 0; i < MAX_ALLIES; i++) {
        st.allyDeadT[i] = g_allyDeadT[i];
        st.allyIdx[i] = net_ent_index(g_allies[i]);
    }
    st.airPlayerIdx = net_ent_index(g_airPlayer);
    st.supPlaneIdx  = net_ent_index(g_supPlane);
    st.allyEnabled = g_allyEnabled;
    st.enemyMax = g_enemyMax;
    st.ackInputSeq = g_netAckInSeq;
    st.ackAmmoSeq = g_netSeenAmmo;
    st.ackSpecSeq = g_netSeenSpec;
    st.ackRestartSeq = g_netSeenRestart;

    /* 实体段：按 8 字节对齐后放 NetEnt */
    off = (int)(sizeof(NetHdr) + sizeof(NetStateHdr));
    off = (off + 7) & ~7;
    ents = (NetEnt *)(void *)(buf + off);
    for (i = 0; i < MAX_ENTITIES && nEnt < NET_MAX_SEND_ENTS; i++) {
        const Entity *e = &g_ent[i];
        if (!e->active) continue;
        if (off + (nEnt + 1) * (int)sizeof(NetEnt) + NET_FX_RESERVE + (int)sizeof(NetPar) > cap) break;
        ents[nEnt].idx = i;
        ents[nEnt].e = *e;
        {
            NetFnBits u;
            memset(&u, 0, sizeof(u));
            u.b[0] = net_fn_to_id(e->update);
            ents[nEnt].e.update = u.fn;
        }
        nEnt++;
    }
    off += nEnt * (int)sizeof(NetEnt);

    /* 粒子段：只发还活着的，字段压成 24 字节一条 */
    pars = (NetPar *)(void *)(buf + off);
    for (i = 0; i < MAX_PARTICLES && nPar < NET_MAX_SEND_PARS; i++) {
        const Particle *p = &g_par[i];
        if (!p->active) continue;
        if (off + (nPar + 1) * (int)sizeof(NetPar) + NET_FX_RESERVE > cap) break;
        pars[nPar].x = p->x; pars[nPar].y = p->y;
        pars[nPar].size = p->size;
        pars[nPar].life = p->life; pars[nPar].maxLife = p->maxLife;
        pars[nPar].color = p->color;
        nPar++;
    }
    off += nPar * (int)sizeof(NetPar);

    /* 光环 / 飘字 / 残骸：数量很少，整块照抄 */
    if (off + NET_FX_RESERVE > cap) return 0;
    memcpy(buf + off, g_ring, sizeof(g_ring)); off += (int)sizeof(g_ring);
    memcpy(buf + off, g_flt,  sizeof(g_flt));  off += (int)sizeof(g_flt);
    memcpy(buf + off, g_wreck, sizeof(g_wreck)); off += (int)sizeof(g_wreck);

    st.entN = nEnt;
    st.parN = nPar;
    h.magic = NET_MAGIC; h.type = PKT_STATE; h.seq = ++g_netSeqOut;
    memcpy(buf, &h, sizeof(h));
    memcpy(buf + sizeof(NetHdr), &st, sizeof(st));
    return off;
}

static int net_apply_state(const unsigned char *buf, int len)
{
    NetHdr h;
    NetStateHdr st;
    int off, i;

    if (len < (int)(sizeof(NetHdr) + sizeof(NetStateHdr))) return 0;
    memcpy(&h, buf, sizeof(h));
    if (h.magic != NET_MAGIC || h.type != PKT_STATE) return 0;
    memcpy(&st, buf + sizeof(NetHdr), sizeof(st));

    /* 1) 地图编号变了就本地按同一份数据重铺地图（同一张地图生成结果完全一样） */
    if (!g_level || st.levelIdx != g_levelIdx) {
        if (st.levelIdx >= 0 && st.levelIdx < LEVEL_COUNT) g_levelIdx = st.levelIdx;
        level_select(g_levelIdx);
        g_rng = 20260101u + (unsigned)g_levelIdx * 7919u;
        build_world();
    }

    /* 2) 实体表整个重填 */
    memset(g_ent, 0, sizeof(g_ent));
    g_entCount = 0;
    off = (int)(sizeof(NetHdr) + sizeof(NetStateHdr));
    off = (off + 7) & ~7;
    if (st.entN < 0 || st.entN > MAX_ENTITIES || off + st.entN * (int)sizeof(NetEnt) > len) return 0;
    for (i = 0; i < st.entN; i++) {
        NetEnt ne;
        memcpy(&ne, buf + off, sizeof(ne));
        off += (int)sizeof(NetEnt);
        if (ne.idx < 0 || ne.idx >= MAX_ENTITIES) continue;
        {
            unsigned char fid = net_ent_get_fn(&ne.e);
            g_ent[ne.idx] = ne.e;
            g_ent[ne.idx].update = net_id_to_fn(fid);   /* 编号换回本机真实函数指针 */
        }
        if (g_ent[ne.idx].active) g_entCount++;
    }

    /* 3) 粒子 */
    memset(g_par, 0, sizeof(g_par));
    if (st.parN < 0 || st.parN > MAX_PARTICLES || off + st.parN * (int)sizeof(NetPar) > len) return 0;
    for (i = 0; i < st.parN; i++) {
        NetPar np;
        memcpy(&np, buf + off, sizeof(np));
        off += (int)sizeof(NetPar);
        g_par[i].active = 1;
        g_par[i].x = np.x; g_par[i].y = np.y;
        g_par[i].vx = 0.0f; g_par[i].vy = 0.0f;
        g_par[i].life = np.life; g_par[i].maxLife = np.maxLife;
        g_par[i].size = np.size; g_par[i].gravity = 0.0f;
        g_par[i].color = np.color;
    }

    /* 4) 光环 / 飘字 / 残骸 */
    if (off + (int)(sizeof(g_ring) + sizeof(g_flt) + sizeof(g_wreck)) > len) return 0;
    memcpy(g_ring, buf + off, sizeof(g_ring)); off += (int)sizeof(g_ring);
    memcpy(g_flt,  buf + off, sizeof(g_flt));  off += (int)sizeof(g_flt);
    memcpy(g_wreck, buf + off, sizeof(g_wreck)); off += (int)sizeof(g_wreck);

    /* 5) 指针按编号重建 */
    for (i = 0; i < MAX_PLAYERS; i++) {
        int idx = st.playerIdx[i];
        g_players[i] = (idx >= 0 && idx < MAX_ENTITIES) ? &g_ent[idx] : NULL;
    }
    g_player = g_players[0];
    for (i = 0; i < MAX_ALLIES; i++) {
        int idx = st.allyIdx[i];
        g_allies[i] = (idx >= 0 && idx < MAX_ENTITIES) ? &g_ent[idx] : NULL;
    }
    g_airPlayer = (st.airPlayerIdx >= 0 && st.airPlayerIdx < MAX_ENTITIES) ? &g_ent[st.airPlayerIdx] : NULL;
    g_supPlane  = (st.supPlaneIdx  >= 0 && st.supPlaneIdx  < MAX_ENTITIES) ? &g_ent[st.supPlaneIdx]  : NULL;

    /* 6) 标量 / HUD 数据 */
    g_time = st.time;
    g_camX = st.camX; g_camY = st.camY;
    g_shakeX = st.shakeX; g_shakeY = st.shakeY; g_flash = st.flash;
    g_score = st.score; g_kills = st.kills; g_state = st.state;
    /* 4.7：联机资金跟着房主走（客户端不写自己的存档） */
    g_money = st.money; g_unlocked = st.unlocked; g_matchEarn = st.matchEarn;
    unlock_all_apply();     /* 本机开了全解锁：同步过来也要补满，否则切不了车 */
    g_gameMode = st.gameMode; g_numPlayers = st.numPlayers;
    g_planeSel = st.planeSel; g_airSupport = st.airSupport; g_airTier = st.airTier;
    g_supCd = st.supCd; g_enemySpawnT = st.enemySpawnT;
    g_airSpawnT = st.airSpawnT; g_patrolRespawnT = st.patrolRespawnT;
    for (i = 0; i < MAX_PLAYERS; i++) {
        g_pHp[i] = st.pHp[i]; g_pMaxHp[i] = st.pMaxHp[i]; g_pAmmo[i] = st.pAmmo[i];
        g_pNoticeT[i] = st.pNoticeT[i]; g_pNoticeCol[i] = st.pNoticeCol[i];
        memcpy(g_pNotice[i], st.pNotice[i], sizeof(g_pNotice[i]));
        g_pNotice[i][sizeof(g_pNotice[i]) - 1] = '\0';
    }
    for (i = 0; i < MAX_ALLIES; i++) g_allyDeadT[i] = st.allyDeadT[i];
    g_allyEnabled = st.allyEnabled; g_enemyMax = st.enemyMax;
    g_netLastAckIn = st.ackInputSeq;
    return 1;
}

/* ---------- 10.5.4 主机（房主）端 ---------- */
static void net_send_state(void)
{
    int len;
    if (g_netSock == INVALID_SOCKET || !g_netPeerKnown) return;
    len = net_build_state(g_netSendBuf, NET_MAX_PACKET);
    if (len <= 0) return;
    net_sock_sendto(g_netSock, g_netSendBuf, len, &g_netPeerAddr);
    g_netLogN++;
    if (g_netLog && g_netLogN % 30 == 0) {
        NetStateHdr st;
        memcpy(&st, g_netSendBuf + sizeof(NetHdr), sizeof(st));
        net_log("host", "state seq=%u size=%d ents=%d pars=%d\n", g_netSeqOut, len, st.entN, st.parN);
    }
}

static void net_host_send_beacon(void)
{
    NetBeaconPkt b;
    struct sockaddr_in to;
    if (g_netSock == INVALID_SOCKET) return;
    memset(&b, 0, sizeof(b));
    b.h.magic = NET_MAGIC;
    b.h.type = PKT_BEACON;
    b.h.seq = ++g_netSeqOut;
    strncpy(b.text, "MiniEngine 4.8 room", sizeof(b.text) - 1);
    b.inGame = (g_menu == 0 && g_netMode == NET_HOST) ? 1 : 0;
    b.levelIdx = g_levelIdx;
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons(NET_PORT);
    to.sin_addr.s_addr = htonl(INADDR_BROADCAST);
    net_sock_sendto(g_netSock, &b, sizeof(b), &to);
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    net_sock_sendto(g_netSock, &b, sizeof(b), &to);
}

static int net_host_open(unsigned short port)
{
    struct sockaddr_in a;
    if (!net_wsa_start()) return 0;
    net_sock_close();
    g_netSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (g_netSock == INVALID_SOCKET) return 0;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(port);
    if (bind(g_netSock, (struct sockaddr *)&a, sizeof(a)) != 0) {
        net_sock_close();
        return 0;
    }
    net_sock_nonblock(g_netSock, 1);
    g_netPeerKnown = 0;
    g_netSeqOut = 0;
    return 1;
}

/* 主机把客户端输入包应用到自己这场游戏里（P2 的坦克） */
static void net_host_apply_input(unsigned seq, const NetInputState *in)
{
    g_netIn.ax = clampf(in->ax, -1.0f, 1.0f);
    g_netIn.ay = clampf(in->ay, -1.0f, 1.0f);
    g_netIn.fire = in->fire ? 1 : 0;
    if (g_level && in->aimX >= 0.0f && in->aimX <= g_level->worldW &&
                   in->aimY >= 0.0f && in->aimY <= g_level->worldH) {
        g_netIn.aimX = in->aimX;
        g_netIn.aimY = in->aimY;
    }
    g_netAckInSeq = seq;
    g_netInputT = 0.0f;
    if (in->ammoSeq != g_netSeenAmmo) {
        int am;
        g_netSeenAmmo = in->ammoSeq;
        am = (g_pAmmo[1] + 1) % AMMO_COUNT;
        g_pAmmo[1] = am;
        snprintf(g_pNotice[1], sizeof(g_pNotice[1]), "AMMO: %s", g_ammo[am].name);
        g_pNoticeT[1] = 1.3f;
        g_pNoticeCol[1] = g_ammo[am].color;
    }
    if (in->specSeq != g_netSeenSpec) {
        g_netSeenSpec = in->specSeq;
        player_switch_vehicle_pid(1, (int)in->specVal);
    }
    if (in->restartSeq != g_netSeenRestart) {
        g_netSeenRestart = in->restartSeq;
        reset_game();
    }
}

/* 每帧（逻辑步）调用：把客户端发来的输入包全收下来 */
static void net_host_poll_input(void)
{
    unsigned char buf[1024];
    struct sockaddr_in from;
    int fromLen, n;
    if (g_netSock == INVALID_SOCKET) return;
    for (;;) {
        NetHdr h;
        fromLen = (int)sizeof(from);
        n = (int)recvfrom(g_netSock, (char *)buf, (int)sizeof(buf), 0, (struct sockaddr *)&from, &fromLen);
        if (n <= 0) break;
        if (n < (int)sizeof(NetHdr)) continue;
        memcpy(&h, buf, sizeof(h));
        if (h.magic != NET_MAGIC) continue;
        if (!g_netPeerKnown) continue;
        if (from.sin_addr.s_addr != g_netPeerAddr.sin_addr.s_addr) continue;
        if (h.type == PKT_INPUT && n >= (int)sizeof(NetInputPkt)) {
            NetInputPkt pkt;
            memcpy(&pkt, buf, sizeof(pkt));
            net_host_apply_input(pkt.seq, &pkt.in);
        } else if (h.type == PKT_BYE) {
            g_netHasPeer = 0;
            g_netPeerLost = 1;
            g_netIn.ax = g_netIn.ay = 0.0f;
            g_netIn.fire = 0;
            snprintf(g_netLostMsg, sizeof(g_netLostMsg), "CLIENT LEFT - press M to return to menu");
            net_log("host", "client sent BYE\n");
        }
    }
}

/* 每个固定逻辑步后调用：攒到 1/30 秒就发一张快照；顺便检查客户端是不是掉线了 */
static void net_host_tick(float dt)
{
    if (g_netSock == INVALID_SOCKET) return;
    if (g_netHasPeer) {
        g_netInputT += dt;
        if (g_netInputT > 6.0f) {
            g_netHasPeer = 0;
            g_netPeerLost = 1;
            g_netIn.ax = g_netIn.ay = 0.0f;
            g_netIn.fire = 0;
            snprintf(g_netLostMsg, sizeof(g_netLostMsg), "CLIENT TIMEOUT - press M to return to menu");
            net_log("host", "client timeout\n");
        }
    }
    g_netSendAcc += dt;
    if (g_netSendAcc >= NET_STATE_DT) {
        g_netSendAcc = 0.0f;
        net_send_state();
    }
}

/* 建房大厅收到 JOIN：回 WELCOME，开一局双人游戏，自己当 P1 */
static void net_host_accept_client(const struct sockaddr_in *from)
{
    NetWelcomePkt w;
    char ip[32];
    g_netPeerAddr = *from;
    g_netPeerKnown = 1;
    g_netHasPeer = 1;
    g_netPeerLost = 0;
    g_netLostMsg[0] = '\0';
    g_netAckInSeq = 0;
    g_netSeenAmmo = g_netSeenSpec = g_netSeenRestart = 0;
    memset(&g_netIn, 0, sizeof(g_netIn));
    g_netInputT = 0.0f;
    g_netSendAcc = 0.0f;
    g_netLogN = 0;

    memset(&w, 0, sizeof(w));
    w.h.magic = NET_MAGIC;
    w.h.type = PKT_WELCOME;
    w.h.seq = ++g_netSeqOut;
    w.ver = NET_VER;
    w.levelIdx = g_levelIdx;
    w.yourPid = 1;
    strncpy(w.hostName, "HOST", sizeof(w.hostName) - 1);
    net_sock_sendto(g_netSock, &w, sizeof(w), &g_netPeerAddr);

    g_gameMode = GM_TANK;
    g_numPlayers = 2;
    g_menu = 0;
    reset_game();
    g_netMode = NET_HOST;
    net_send_state();
    if (inet_ntop(AF_INET, &from->sin_addr, ip, sizeof(ip))) {
        net_log("host", "client joined ip=%s port=%u -> level=%d\n", ip, (unsigned)ntohs(from->sin_port), g_levelIdx);
    }
}

static void net_host_begin(void)
{
    g_netHostErr[0] = '\0';
    if (!net_host_open(NET_PORT)) {
        snprintf(g_netHostErr, sizeof(g_netHostErr), "创建房间失败：端口 %d 被占用（可能已经开了一个游戏窗口）", NET_PORT);
        net_log("host", "host open failed\n");
        return;
    }
    g_netMode = NET_HOST;
    g_netHasPeer = 0;
    g_netPeerKnown = 0;
    g_netPeerLost = 0;
    g_netHostBeaconT = 0.0f;
    g_netTyping = 0;
    g_netSeqOut = 0;
    g_menu = 3;
    net_host_send_beacon();
    net_log("host", "room created port=%d\n", NET_PORT);
}

/* 建房大厅（g_menu==3）每帧调用 */
static void net_host_wait_update(float dt)
{
    unsigned char buf[1024];
    struct sockaddr_in from;
    int fromLen, n;
    if (g_netSock == INVALID_SOCKET) { g_menu = 2; return; }
    for (;;) {
        NetHdr h;
        fromLen = (int)sizeof(from);
        n = (int)recvfrom(g_netSock, (char *)buf, (int)sizeof(buf), 0, (struct sockaddr *)&from, &fromLen);
        if (n <= 0) break;
        if (n < (int)sizeof(NetHdr)) continue;
        memcpy(&h, buf, sizeof(h));
        if (h.magic != NET_MAGIC) continue;
        if (h.type == PKT_JOIN && n >= (int)sizeof(NetJoinPkt)) {
            NetJoinPkt j;
            memcpy(&j, buf, sizeof(j));
            if (j.ver != NET_VER) {
                NetRejectPkt r;
                memset(&r, 0, sizeof(r));
                r.h.magic = NET_MAGIC;
                r.h.type = PKT_REJECT;
                r.h.seq = ++g_netSeqOut;
                strncpy(r.reason, "VERSION MISMATCH", sizeof(r.reason) - 1);
                net_sock_sendto(g_netSock, &r, sizeof(r), &from);
                continue;
            }
            net_host_accept_client(&from);
            return;
        }
    }
    g_netHostBeaconT -= dt;
    if (g_netHostBeaconT <= 0.0f) {
        net_host_send_beacon();
        g_netHostBeaconT = 0.4f;
    }
}

/* 主机离开联机（按 M / 关窗口）：通知对方一声再关 socket */
static void net_bye_send(void)
{
    NetByePkt b;
    if (g_netSock == INVALID_SOCKET || !g_netPeerKnown) return;
    memset(&b, 0, sizeof(b));
    b.h.magic = NET_MAGIC;
    b.h.type = PKT_BYE;
    b.h.seq = ++g_netSeqOut;
    net_sock_sendto(g_netSock, &b, sizeof(b), &g_netPeerAddr);
}

static void net_host_leave(void)
{
    net_bye_send();
    net_sock_close();
    g_netMode = NET_OFF;
    g_netPeerKnown = 0;
    g_netHasPeer = 0;
    g_netPeerLost = 0;
    g_netLostMsg[0] = '\0';
    g_numPlayers = 1;
    g_menu = 1;
    g_menuSel = 0;
    net_log("host", "room closed\n");
}

/* ---------- 10.5.5 客户端（加入者 = P2） ---------- */
static void net_join_enter(void)
{
    struct sockaddr_in a;
    int bound = 0;
    g_netTyping = 1;
    g_netJoinEnter = 0;
    g_netJoinState = 0;
    g_netJoinMsg[0] = '\0';
    g_netJoinT = 0.0f;
    g_netJoinSendT = 0.0f;
    if (!net_wsa_start()) {
        strncpy(g_netJoinMsg, "Winsock 初始化失败", sizeof(g_netJoinMsg) - 1);
        g_menu = 4;
        return;
    }
    net_sock_close();
    g_netSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (g_netSock != INVALID_SOCKET) {
        /* 先试绑 47615 端口：这样能收到局域网广播的房间信标（自动发现）；
         * 同机双开时 47615 已被主机占用，就退而绑一个临时端口（手输 127.0.0.1 照样能连） */
        memset(&a, 0, sizeof(a));
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_ANY);
        a.sin_port = htons(NET_PORT);
        if (bind(g_netSock, (struct sockaddr *)&a, sizeof(a)) == 0) bound = 1;
        else {
            a.sin_port = htons(0);
            if (bind(g_netSock, (struct sockaddr *)&a, sizeof(a)) == 0) bound = 1;
        }
        if (!bound) { net_sock_close(); }
        else net_sock_nonblock(g_netSock, 1);    /* 非阻塞：收包循环收空了就退出，不卡界面 */
    }
    /* IP 输入框默认值：上次发现过局域网房间就填它，否则填本机回环方便测试 */
    if (g_netDiscOk) snprintf(g_netIpBuf, sizeof(g_netIpBuf), "%s", g_netDiscIp);
    else snprintf(g_netIpBuf, sizeof(g_netIpBuf), "127.0.0.1");
    g_netIpLen = (int)strlen(g_netIpBuf);
    g_menu = 4;
}

static void net_client_enter_game(const NetWelcomePkt *w)
{
    g_netTyping = 0;
    g_netJoinState = 0;
    g_netPeerLost = 0;
    g_netLostMsg[0] = '\0';
    g_netSeqOut = 0;
    g_netCliAmmoSeq = g_netCliSpecSeq = g_netCliRestartSeq = 0;
    g_netCliSpecVal = 1;
    g_netPing = 0.0f;
    g_netLastAckIn = 0;
    g_netCliRecvT = 0.0f;
    g_netLogN = 0;
    memset(g_netSentSeq, 0, sizeof(g_netSentSeq));
    memset(g_netSentTime, 0, sizeof(g_netSentTime));
    if (w->levelIdx >= 0 && w->levelIdx < LEVEL_COUNT) g_levelIdx = w->levelIdx;
    g_gameMode = GM_TANK;
    g_numPlayers = 2;
    g_netMode = NET_CLIENT;
    reset_game();                /* 本地先按同一张地图铺好，第一张快照马上覆盖状态 */
    g_menu = 0;
    net_log("client", "joined host level=%d\n", g_levelIdx);
}

/* 加入界面（g_menu==4）每帧调用：收信标/收 WELCOME/发 JOIN */
static void net_join_update(float dt)
{
    unsigned char buf[2048];
    struct sockaddr_in from;
    int fromLen, n;
    g_netTyping = 1;

    if (g_netSock != INVALID_SOCKET) {
        for (;;) {
            NetHdr h;
            fromLen = (int)sizeof(from);
            n = (int)recvfrom(g_netSock, (char *)buf, (int)sizeof(buf), 0, (struct sockaddr *)&from, &fromLen);
            if (n <= 0) break;
            if (n < (int)sizeof(NetHdr)) continue;
            memcpy(&h, buf, sizeof(h));
            if (h.magic != NET_MAGIC) continue;
            if (h.type == PKT_BEACON && n >= (int)sizeof(NetBeaconPkt)) {
                NetBeaconPkt b;
                char ip[32];
                memcpy(&b, buf, sizeof(b));
                if (inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip))) {
                    if (!g_netDiscOk || strcmp(ip, g_netDiscIp) != 0) {
                        g_netDiscOk = 1;
                        snprintf(g_netDiscIp, sizeof(g_netDiscIp), "%s", ip);
                        g_netDiscInGame = b.inGame;
                        g_netDiscIdx = b.levelIdx;
                    }
                }
            } else if (h.type == PKT_WELCOME && n >= (int)sizeof(NetWelcomePkt) && g_netJoinState == 1) {
                NetWelcomePkt w;
                memcpy(&w, buf, sizeof(w));
                if (w.ver == NET_VER) {
                    g_netPeerAddr = from;       /* 记住房主地址：之后输入包发给它、也只收它发来的快照 */
                    g_netPeerKnown = 1;
                    net_client_enter_game(&w);
                    return;
                }
            } else if (h.type == PKT_REJECT && n >= (int)sizeof(NetRejectPkt)) {
                NetRejectPkt r;
                memcpy(&r, buf, sizeof(r));
                g_netJoinState = 2;
                snprintf(g_netJoinMsg, sizeof(g_netJoinMsg), "被房主拒绝：%.90s", r.reason);
            }
        }
    }

    if (g_netJoinState == 2 && (g_netJoinEnter || key_pressed(VK_RETURN))) {
        /* 上次失败后按回车：清掉错误重新试一次 */
        g_netJoinState = 0;
        g_netJoinMsg[0] = '\0';
    }
    if (g_netJoinState == 0) {
        if (g_netAutoJoin) {
            g_netAutoJoin = 0;
            g_netJoinEnter = 1;
        }
        if (g_frCount > 0) {
            if (key_pressed(VK_UP)) {
                g_frSel = (g_frSel - 1 + g_frCount) % g_frCount;
                snprintf(g_netJoinMsg, sizeof(g_netJoinMsg), "选中好友：%s（%s）",
                         g_frName[g_frSel], g_frIp[g_frSel]);
            } else if (key_pressed(VK_DOWN)) {
                g_frSel = (g_frSel + 1) % g_frCount;
                snprintf(g_netJoinMsg, sizeof(g_netJoinMsg), "选中好友：%s（%s）",
                         g_frName[g_frSel], g_frIp[g_frSel]);
            }
        }
        if (key_pressed('F')) {
            if (friends_add(g_netIpBuf))
                snprintf(g_netJoinMsg, sizeof(g_netJoinMsg), "已把 %s 存为好友", g_netIpBuf);
            else
                snprintf(g_netJoinMsg, sizeof(g_netJoinMsg), "这个 IP 已在好友列表或列表已满");
        }
        if (key_pressed(VK_TAB) && g_netDiscOk) {
            snprintf(g_netIpBuf, sizeof(g_netIpBuf), "%s", g_netDiscIp);
            g_netIpLen = (int)strlen(g_netIpBuf);
            snprintf(g_netJoinMsg, sizeof(g_netJoinMsg), "已填入局域网发现的房间 IP，回车连接");
        }
        if (g_netJoinEnter || key_pressed(VK_RETURN)) {
            g_netJoinEnter = 0;
            if (g_frCount > 0 && strcmp(g_netIpBuf, g_frIp[g_frSel]) != 0) {
                /* 选中了好友但输入框还没换成他的 IP：先填，不连，再按一次回车才连接 */
                snprintf(g_netIpBuf, sizeof(g_netIpBuf), "%s", g_frIp[g_frSel]);
                g_netIpLen = (int)strlen(g_netIpBuf);
                snprintf(g_netJoinMsg, sizeof(g_netJoinMsg), "已填入好友 %s 的 IP，再回车连接", g_frName[g_frSel]);
            } else if (g_netSock == INVALID_SOCKET) {
                snprintf(g_netJoinMsg, sizeof(g_netJoinMsg), "网络不可用，无法连接");
            } else if (!net_parse_ip(g_netIpBuf, &g_netJoinTarget, NET_PORT)) {
                snprintf(g_netJoinMsg, sizeof(g_netJoinMsg), "IP 格式不对，应该像 192.168.1.5（或 1.2.3.4:47615）");
            } else {
                g_netJoinState = 1;
                g_netJoinT = 0.0f;
                g_netJoinSendT = 0.0f;
                snprintf(g_netJoinMsg, sizeof(g_netJoinMsg), "正在连接 %s ...", g_netIpBuf);
                net_log("client", "trying to join %s\n", g_netIpBuf);
            }
        }
    } else if (g_netJoinState == 1) {
        g_netJoinT += dt;
        g_netJoinSendT -= dt;
        if (g_netJoinSendT <= 0.0f && g_netSock != INVALID_SOCKET) {
            NetJoinPkt j;
            memset(&j, 0, sizeof(j));
            j.h.magic = NET_MAGIC;
            j.h.type = PKT_JOIN;
            j.h.seq = ++g_netSeqOut;
            j.ver = NET_VER;
            strncpy(j.name, "P2", sizeof(j.name) - 1);
            net_sock_sendto(g_netSock, &j, sizeof(j), &g_netJoinTarget);
            g_netJoinSendT = 0.25f;
        }
        if (g_netJoinT > 6.0f) {
            g_netJoinState = 2;
            snprintf(g_netJoinMsg, sizeof(g_netJoinMsg),
                     "连接超时：确认房主已点“创建房间”、IP 没输错、Windows 防火墙已允许本游戏");
            net_log("client", "join timeout\n");
        }
    }
    g_netJoinEnter = 0;
}

/* 客户端每帧调用：收快照并套用；发现主机掉线就弹提示 */
static void net_client_poll(float dt)
{
    unsigned char buf[NET_MAX_PACKET];
    struct sockaddr_in from;
    int fromLen, n;
    g_netCliRecvT += dt;
    if (g_netSock != INVALID_SOCKET) {
        for (;;) {
            NetHdr h;
            fromLen = (int)sizeof(from);
            n = (int)recvfrom(g_netSock, (char *)buf, (int)sizeof(buf), 0, (struct sockaddr *)&from, &fromLen);
            if (n <= 0) break;
            if (n < (int)sizeof(NetHdr)) continue;
            memcpy(&h, buf, sizeof(h));
            if (h.magic != NET_MAGIC) continue;
            if (from.sin_addr.s_addr != g_netPeerAddr.sin_addr.s_addr) continue;
            if (h.type == PKT_STATE) {
                if (net_apply_state(buf, n)) {
                    int slot = (int)(g_netLastAckIn & 63u);
                    g_netCliRecvT = 0.0f;
                    if (g_netLastAckIn != 0 && g_netSentSeq[slot] == g_netLastAckIn) {
                        double rtt = (now_sec() - g_netSentTime[slot]) * 1000.0;
                        if (rtt >= 0.0 && rtt < 3000.0) g_netPing = (float)rtt;
                    }
                    g_netLogN++;
                    if (g_netLog && g_netLogN % 30 == 0) {
                        NetStateHdr st;
                        memcpy(&st, buf + sizeof(NetHdr), sizeof(st));
                        net_log("client", "state seq=%u ents=%d pars=%d ping=%.1f hp1=%d\n",
                                h.seq, st.entN, st.parN, g_netPing, st.pHp[1]);
                    }
                }
            } else if (h.type == PKT_BYE) {
                g_netPeerLost = 1;
                snprintf(g_netLostMsg, sizeof(g_netLostMsg), "HOST LEFT - press M to return to menu");
                net_log("client", "host sent BYE\n");
            }
        }
    }
    if (g_netCliRecvT > 5.0f && !g_netPeerLost) {
        g_netPeerLost = 1;
        snprintf(g_netLostMsg, sizeof(g_netLostMsg), "CONNECTION LOST - press M to return to menu");
        net_log("client", "host timeout\n");
    }
}

/* 客户端每帧调用：把本地按键/鼠标打包发给主机 */
static void net_client_send_input(void)
{
    NetInputPkt p;
    int slot;
    if (g_netSock == INVALID_SOCKET) return;
    memset(&p, 0, sizeof(p));
    p.h.magic = NET_MAGIC;
    p.h.type = PKT_INPUT;
    p.seq = ++g_netSeqOut;
    p.h.seq = p.seq;
    p.in.ax = (float)(((key_down('D') || key_down(VK_RIGHT)) ? 1 : 0) - ((key_down('A') || key_down(VK_LEFT)) ? 1 : 0));
    p.in.ay = (float)(((key_down('S') || key_down(VK_DOWN)) ? 1 : 0) - ((key_down('W') || key_down(VK_UP)) ? 1 : 0));
    p.in.fire = (g_mouseDown || key_down(VK_SPACE)) ? 1 : 0;
    p.in.aimX = (float)g_mouseX + g_camX;
    p.in.aimY = (float)g_mouseY + g_camY;
    p.in.ammoSeq = g_netCliAmmoSeq;
    p.in.specSeq = g_netCliSpecSeq;
    p.in.specVal = (unsigned char)g_netCliSpecVal;
    p.in.restartSeq = g_netCliRestartSeq;
    net_sock_sendto(g_netSock, &p, sizeof(p), &g_netPeerAddr);
    slot = (int)(p.seq & 63u);
    g_netSentTime[slot] = now_sec();
    g_netSentSeq[slot] = p.seq;
}

static void net_client_leave(void)
{
    net_bye_send();
    net_sock_close();
    g_netMode = NET_OFF;
    g_netTyping = 0;
    g_netPeerLost = 0;
    g_netLostMsg[0] = '\0';
    g_numPlayers = 1;
    g_state = 0;
    g_menu = 1;
    g_menuSel = 0;
    progress_load();     /* 4.7：客户端联机时资金跟着房主走，退出后读回自己的存档 */
    net_log("client", "left game\n");
}

/* 从在线子菜单 / 大厅 / 加入界面按 ESC 返回上一级 */
static void net_back_to_online_menu(void)
{
    net_sock_close();
    g_netMode = NET_OFF;
    g_netTyping = 0;
    g_netPeerKnown = 0;
    g_netHasPeer = 0;
    g_menu = 2;
    g_onlineSel = 0;
}

static void net_shutdown(void)
{
    net_bye_send();
    net_sock_close();
    if (g_netWsaReady) { WSACleanup(); g_netWsaReady = 0; }
}

/* 命令行（可选，给快速联机 / 自动测试用）：
 *   game_engine.exe --host            启动直接建房
 *   game_engine.exe --join 1.2.3.4    启动直接加入该 IP
 *   --netlog                          把连接状态写到 %TEMP%\minien_net_host.log / minien_net_client.log */
static void net_parse_cmdline(const char *cmd)
{
    if (!cmd) return;
    if (strstr(cmd, "--netlog")) g_netLog = 1;
    if (strstr(cmd, "--host")) {
        net_host_begin();
    } else {
        const char *p = strstr(cmd, "--join");
        if (p) {
            char ip[40];
            int k = 0;
            p += 6;
            while (*p == ' ') p++;
            while (*p && *p != ' ' && *p != '"' && k < 39) ip[k++] = *p++;
            ip[k] = '\0';
            net_join_enter();
            if (k > 0) {
                snprintf(g_netIpBuf, sizeof(g_netIpBuf), "%s", ip);
                g_netIpLen = (int)strlen(g_netIpBuf);
            }
            g_netAutoJoin = 1;
        }
    }
}

/* =========================== 11. 渲染场景 ================================ */

static unsigned shade(unsigned c, float f)
{
    float r = (float)((c >> 16) & 0xFF) * f;
    float g = (float)((c >> 8) & 0xFF) * f;
    float b = (float)(c & 0xFF) * f;
    if (r > 255.0f) r = 255.0f;
    if (g > 255.0f) g = 255.0f;
    if (b > 255.0f) b = 255.0f;
    return RGB32((unsigned)r, (unsigned)g, (unsigned)b);
}

static int in_view(float x, float y, float pad)
{
    return x > g_camX - pad && x < g_camX + WIN_W + pad &&
           y > g_camY - pad && y < g_camY + WIN_H + pad;
}

static void fill_rect_blend(int x, int y, int w, int h, unsigned c, float a)
{
    int iy, ix;
    if (w <= 0 || h <= 0) return;
    for (iy = y; iy < y + h; iy++)
        for (ix = x; ix < x + w; ix++)
            blend_px(ix, iy, c, a);
}

/* ---------- 11.1 地面 ---------- */

static void draw_ground(void)
{
    int i, k;
    const Level *L = g_level;

    clear(L->floorCol);

    /* 地色调斑：三层同心椭圆，边缘过渡开，不会出现一圈生硬的圆 */
    for (i = 0; i < L->patchCount; i++) {
        const Patch *p = &L->patches[i];
        if (!in_view(p->x, p->y, p->r + 40.0f)) continue;
        fill_ellipse(TO_SX(p->x), TO_SY(p->y), p->r, p->r * 0.74f,
                     mix_col(L->floorCol, p->col, 0.22f));
        fill_ellipse(TO_SX(p->x) - p->r * 0.04f, TO_SY(p->y) - p->r * 0.03f,
                     p->r * 0.82f, p->r * 0.60f, mix_col(L->floorCol, p->col, 0.55f));
        fill_ellipse(TO_SX(p->x) - p->r * 0.08f, TO_SY(p->y) - p->r * 0.06f,
                     p->r * 0.62f, p->r * 0.44f, p->col);
    }

    /* 路 */
    for (i = 0; i < L->roadCount; i++) {
        const RectF *r = &L->roads[i];
        int x0 = (int)TO_SX(r->x), y0 = (int)TO_SY(r->y);
        int ww = (int)r->w, hh = (int)r->h;
        fill_rect(x0, y0, ww, hh, L->roadCol);
        if (r->w > r->h) {
            for (k = 20; k < ww - 30; k += 90)
                fill_rect(x0 + k, y0 + hh / 2 - 2, 44, 4, L->roadLine);
        } else {
            for (k = 20; k < hh - 30; k += 90)
                fill_rect(x0 + ww / 2 - 2, y0 + k, 4, 44, L->roadLine);
        }
    }

    /* 水 + 桥 */
    for (i = 0; i < L->waterCount; i++) {
        const RectF *r = &L->waters[i];
        int x0 = (int)TO_SX(r->x), y0 = (int)TO_SY(r->y);
        int ww = (int)r->w, hh = (int)r->h;
        int row, seg;
        fill_rect(x0, y0, ww, hh, L->waterCol);
        /* 波纹：一排排会横向漂的小短线 */
        for (row = 8; row < hh; row += 24) {
            float phase = g_time * 26.0f + (float)row * 0.7f;
            for (seg = -40; seg < ww; seg += 64) {
                int sx = x0 + seg + (int)(phase) % 64;
                int sy = y0 + row;
                fill_rect(sx, sy, 26, 2, shade(L->waterCol, 1.45f));
            }
        }
        /* 岸边压一圈深色 */
        fill_rect(x0, y0, ww, 4, shade(L->waterCol, 0.7f));
    }
    /* 相邻两段水之间就是桥：铺一块木板桥面 */
    for (i = 0; i + 1 < L->waterCount; i++) {
        const RectF *a = &L->waters[i], *b = &L->waters[i + 1];
        if (fabsf(a->x - b->x) > 1.0f || fabsf(a->w - b->w) > 1.0f) continue;
        {
            float gy0 = a->y + a->h, gy1 = b->y;
            int x0, y0, ww, hh, k;
            if (gy1 - gy0 < 20.0f) continue;
            x0 = (int)TO_SX(a->x); y0 = (int)TO_SY(gy0);
            ww = (int)a->w; hh = (int)(gy1 - gy0);
            fill_rect(x0, y0, ww, hh, RGB32(96, 82, 60));
            for (k = 0; k < hh; k += 10)
                fill_rect(x0, y0 + k, ww, 2, RGB32(72, 60, 42));
            fill_rect(x0, y0, 5, hh, RGB32(126, 110, 84));
            fill_rect(x0 + ww - 5, y0, 5, hh, RGB32(126, 110, 84));
        }
    }

    /* 草簇：三根会飘的小草 */
    for (i = 0; i < g_tuftCount; i++) {
        const Tuft *t = &g_tuft[i];
        float sx, sy, sway;
        if (!in_view(t->x, t->y, 20.0f)) continue;
        sx = TO_SX(t->x); sy = TO_SY(t->y);
        sway = sinf(g_time * 2.2f + t->phase) * 1.6f;
        line_f(sx, sy, sx + sway, sy - t->h, t->col);
        line_f(sx + 2.0f, sy, sx + 2.0f + sway * 0.7f, sy - t->h * 0.72f, t->col);
        line_f(sx - 2.0f, sy, sx - 2.0f + sway * 0.8f, sy - t->h * 0.62f, t->col);
    }
}

/* ---------- 11.2 场景物件 ---------- */

static void draw_building(const Wall *w)
{
    int x0 = (int)TO_SX(w->x), y0 = (int)TO_SY(w->y);
    int ww = (int)w->w, hh = (int)w->h;
    float v = 0.92f + fmodf(fabsf(w->x * 0.011f + w->y * 0.017f), 1.0f) * 0.20f;
    unsigned fill = shade(g_level->wallFill, v);
    unsigned edge = g_level->wallEdge;
    int i;

    /* 阴影：往右下偏，立刻有"立着"的感觉 */
    fill_rect_blend(x0 + 11, y0 + 13, ww, hh, RGB32(0, 0, 0), 0.36f);

    /* 外墙 */
    fill_rect(x0, y0, ww, hh, shade(fill, 0.55f));
    /* 屋顶：内缩一圈 */
    fill_rect(x0 + 5, y0 + 5, ww - 10, hh - 10, fill);
    /* 屋顶板缝：细网格，让大块屋顶不是一块死板 */
    for (i = x0 + 26; i < x0 + ww - 14; i += 26)
        fill_rect(i, y0 + 8, 1, hh - 16, shade(fill, 0.88f));
    for (i = y0 + 26; i < y0 + hh - 14; i += 26)
        fill_rect(x0 + 8, i, ww - 16, 1, shade(fill, 0.88f));
    /* 屋脊：一条对角线，弱一点，别抢戏 */
    line(x0 + 8, y0 + 8, x0 + ww - 9, y0 + hh - 9, shade(fill, 1.12f));
    /* 屋顶设备：通风口 / 水箱（位置由坐标定死，不闪） */
    for (i = 0; i < 3; i++) {
        int bx = x0 + 16 + (int)fmodf(fabsf(w->x * 0.37f + (float)i * 47.0f), (float)maxi(1, ww - 48));
        int by = y0 + 18 + (int)fmodf(fabsf(w->y * 0.53f + (float)i * 31.0f), (float)maxi(1, hh - 44));
        fill_rect(bx + 1, by + 2, 17, 12, shade(fill, 0.6f));
        fill_rect(bx, by, 17, 11, shade(fill, 0.78f));
        fill_rect(bx, by, 17, 2, shade(fill, 1.32f));
    }
    /* 顶沿高光 + 左侧受光边 */
    fill_rect(x0, y0, ww, 4, edge);
    fill_rect(x0, y0, 4, hh, shade(edge, 0.92f));
    rect_outline(x0 + 4, y0 + 4, ww - 8, hh - 8, shade(edge, 0.62f));
}

static void draw_tree(const Wall *w)
{
    float cx = TO_SX(w->x + w->w * 0.5f);
    float cy = TO_SY(w->y + w->h * 0.5f);
    float sway = sinf(g_time * 1.3f + w->x * 0.05f) * 2.6f;
    unsigned dark = RGB32(26, 56, 32), mid = RGB32(40, 84, 44), lit = RGB32(62, 116, 58);

    fill_ellipse_blend(cx + 6.0f, cy + 10.0f, 26.0f, 12.0f, RGB32(0, 0, 0), 0.32f);
    fill_rect((int)cx - 3, (int)cy - 4, 6, 12, RGB32(66, 50, 34));
    fill_ellipse(cx + sway, cy - 6.0f, 22.0f, 20.0f, dark);
    fill_ellipse(cx - 7.0f + sway, cy - 2.0f, 16.0f, 14.0f, mid);
    fill_ellipse(cx + 8.0f + sway, cy - 1.0f, 15.0f, 13.0f, mid);
    fill_ellipse(cx - 2.0f + sway, cy - 10.0f, 13.0f, 11.0f, lit);
}

static void draw_rock(const Wall *w)
{
    float cx = TO_SX(w->x + w->w * 0.5f);
    float cy = TO_SY(w->y + w->h * 0.5f);
    float rx = w->w * 0.5f, ry = w->h * 0.5f;

    fill_ellipse_blend(cx + 4.0f, cy + 6.0f, rx * 1.0f, ry * 0.55f, RGB32(0, 0, 0), 0.28f);
    fill_ellipse(cx, cy, rx, ry, RGB32(96, 100, 104));
    fill_ellipse(cx - rx * 0.22f, cy - ry * 0.25f, rx * 0.62f, ry * 0.55f, RGB32(126, 130, 134));
    fill_ellipse(cx + rx * 0.3f, cy + ry * 0.3f, rx * 0.4f, ry * 0.3f, RGB32(74, 78, 82));
}

static void draw_sandbag(const Wall *w)
{
    int x0 = (int)TO_SX(w->x), y0 = (int)TO_SY(w->y);
    int ww = (int)w->w, hh = (int)w->h;
    int row, col;
    fill_rect_blend(x0 + 6, y0 + 8, ww, hh, RGB32(0, 0, 0), 0.28f);
    for (row = 0; row < hh; row += 12) {
        for (col = 0; col < ww; col += 26) {
            int bx = x0 + col + ((row / 12) % 2 ? 12 : 0);
            unsigned c = ((col + row) % 3 == 0) ? RGB32(150, 138, 100) : RGB32(126, 116, 84);
            fill_ellipse((float)bx + 12.0f, (float)y0 + (float)row + 6.0f, 12.0f, 6.0f, c);
            fill_ellipse((float)bx + 12.0f, (float)y0 + (float)row + 4.5f, 9.0f, 3.5f, shade(c, 1.18f));
        }
    }
}

static void draw_walls(void)
{
    int i;
    int order[MAX_WALLS];
    int n = 0;

    /* 先铺一遍大阴影，再按 y 排序画，树和楼才有前后关系 */
    for (i = 0; i < g_wallCount; i++) {
        const Wall *w = &g_wall[i];
        if (!in_view(w->x + w->w * 0.5f, w->y + w->h * 0.5f, 90.0f)) continue;
        order[n++] = i;
    }
    for (i = 1; i < n; i++) {
        int v = order[i], j = i - 1;
        float kb = g_wall[v].y + g_wall[v].h;
        while (j >= 0 && (g_wall[order[j]].y + g_wall[order[j]].h) > kb) {
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = v;
    }

    for (i = 0; i < n; i++) {
        const Wall *w = &g_wall[order[i]];
        switch (w->kind) {
        case K_BUILDING: draw_building(w); break;
        case K_TREE:     draw_tree(w);     break;
        case K_ROCK:     draw_rock(w);     break;
        case K_SANDBAG:  draw_sandbag(w);  break;
        case K_WATER:    break;            /* 河在地面那一层已经画过（带波纹），这里不能再盖一层 */
        default: break;
        }
    }
}

/* ---------- 11.3 坦克外形 ---------- */
/* （TankShape 和 g_shape 已经挪到第 9 节，模块命中判定也要用） */

/* 把车体局部坐标转到屏幕坐标 */
static void tank_pt(const Entity *e, float ang, float lx, float ly, float *sx, float *sy)
{
    float ca = cosf(ang), sa = sinf(ang);
    float wx = e->x + lx * ca - ly * sa;
    float wy = e->y + lx * sa + ly * ca;
    *sx = TO_SX(wx) + g_shakeX;
    *sy = TO_SY(wy) + g_shakeY;
}

static void tank_poly(const Entity *e, float ang, const float *lx, const float *ly,
                      int n, unsigned c)
{
    float sx[16], sy[16];
    int i;
    if (n > 16) n = 16;
    for (i = 0; i < n; i++) tank_pt(e, ang, lx[i], ly[i], &sx[i], &sy[i]);
    poly_fill(sx, sy, n, c);
}

static void draw_tank_body(const Entity *e, const TankShape *sh, unsigned body, unsigned trim,
                           float tint)
{
    unsigned dark = shade(trim, 0.72f);
    unsigned hi = shade(body, 1.14f * tint);
    unsigned lo = shade(body, 0.80f * tint);
    float hw = sh->hw, hl = sh->hl;
    float lx[12], ly[12];
    float sx = TO_SX(e->x) + g_shakeX, sy = TO_SY(e->y) + g_shakeY;
    int k;
    int sp = e->spec;
    float ca = cosf(e->aim), sa = sinf(e->aim);

    /* --- 影子 --- */
    fill_ellipse_blend(sx + 5.0f, sy + 8.0f, hl * 1.02f, hw * 1.16f, RGB32(0, 0, 0), 0.34f);

    /* --- 两条履带：外框 + 内带 + 随里程滚动的履带齿 + 主动轮/诱导轮 --- */
    for (k = -1; k <= 1; k += 2) {
        float ty = (float)k * (hw + sh->trackW * 0.40f);
        float tw = sh->trackW;
        float seg = (hl * 1.9f) / 9.0f;
        float off = fmodf(e->odo * 0.55f, seg);
        int t;
        if (off < 0.0f) off += seg;

        lx[0] =  hl * 1.00f; ly[0] = ty - tw * 0.5f;
        lx[1] =  hl * 1.00f; ly[1] = ty + tw * 0.5f;
        lx[2] = -hl * 1.00f; ly[2] = ty + tw * 0.5f;
        lx[3] = -hl * 1.00f; ly[3] = ty - tw * 0.5f;
        tank_poly(e, e->heading, lx, ly, 4, RGB32(18, 18, 20));

        lx[0] =  hl * 0.95f; ly[0] = ty - tw * 0.32f;
        lx[1] =  hl * 0.95f; ly[1] = ty + tw * 0.32f;
        lx[2] = -hl * 0.95f; ly[2] = ty + tw * 0.32f;
        lx[3] = -hl * 0.95f; ly[3] = ty - tw * 0.32f;
        tank_poly(e, e->heading, lx, ly, 4, shade(trim, 0.66f));

        for (t = 0; t <= 9; t++) {
            float px = -hl * 0.95f + off + (float)t * seg;
            float x0, y0, x1, y1;
            if (px > hl * 0.95f) continue;
            tank_pt(e, e->heading, px, ty - tw * 0.45f, &x0, &y0);
            tank_pt(e, e->heading, px, ty + tw * 0.45f, &x1, &y1);
            line((int)x0, (int)y0, (int)x1, (int)y1, shade(trim, 1.02f));
        }
        /* 主动轮（前）+ 诱导轮（后） */
        {
            float x0, y0, x1, y1;
            tank_pt(e, e->heading, hl * 0.80f, ty, &x0, &y0);
            fill_ellipse(x0, y0, tw * 0.34f, tw * 0.34f, RGB32(24, 24, 26));
            fill_ellipse(x0, y0, tw * 0.15f, tw * 0.15f, hi);
            tank_pt(e, e->heading, -hl * 0.80f, ty, &x1, &y1);
            fill_ellipse(x1, y1, tw * 0.32f, tw * 0.32f, RGB32(24, 24, 26));
            fill_ellipse(x1, y1, tw * 0.14f, tw * 0.14f, lo);
        }
        /* HEAVY：侧裙板遮住履带外侧一半 */
        if (sp == 2) {
            lx[0] = hl * 0.93f; ly[0] = ty - tw * 0.55f;
            lx[1] = hl * 0.93f; ly[1] = ty + tw * 0.04f;
            lx[2] = -hl * 0.93f; ly[2] = ty + tw * 0.04f;
            lx[3] = -hl * 0.93f; ly[3] = ty - tw * 0.55f;
            tank_poly(e, e->heading, lx, ly, 4, shade(body, 0.70f * tint));
        }
    }

    /* --- 车体：按车型区分轮廓 --- */
    if (is_missile_spec(sp)) {
        /* 导弹车 / M113：方盒子车体，车头一块大斜装甲 */
        lx[0] = hl * 0.72f; ly[0] = -hw * 0.92f;
        lx[1] = hl * 1.00f; ly[1] = -hw * 0.55f;
        lx[2] = hl * 1.00f; ly[2] =  hw * 0.55f;
        lx[3] = hl * 0.72f; ly[3] =  hw * 0.92f;
        lx[4] = -hl * 0.98f; ly[4] = hw * 0.92f;
        lx[5] = -hl * 0.98f; ly[5] = -hw * 0.92f;
        tank_poly(e, e->heading, lx, ly, 6, dark);
        for (k = 0; k < 6; k++) { lx[k] *= 0.92f; ly[k] *= 0.90f; }
        tank_poly(e, e->heading, lx, ly, 6, body);
    } else if (sp == 2) {
        /* HEAVY：厚重方车体 + 前部斜甲 */
        lx[0] = hl * 0.86f; ly[0] = -hw * 0.72f;
        lx[1] = hl * 1.00f; ly[1] = -hw * 0.30f;
        lx[2] = hl * 1.00f; ly[2] =  hw * 0.30f;
        lx[3] = hl * 0.86f; ly[3] =  hw * 0.72f;
        lx[4] = -hl * 0.86f; ly[4] =  hw * 0.94f;
        lx[5] = -hl * 1.00f; ly[5] =  hw * 0.55f;
        lx[6] = -hl * 1.00f; ly[6] = -hw * 0.55f;
        lx[7] = -hl * 0.86f; ly[7] = -hw * 0.94f;
        tank_poly(e, e->heading, lx, ly, 8, dark);
        for (k = 0; k < 8; k++) { lx[k] *= 0.93f; ly[k] *= 0.91f; }
        tank_poly(e, e->heading, lx, ly, 8, body);
    } else if (sp == 4 || sp == 5) {
        /* IFV / BMPT：楔形车头 + 平直侧甲 */
        lx[0] = hl * 0.78f; ly[0] = -hw * 0.55f;
        lx[1] = hl * 1.00f; ly[1] = -hw * 0.22f;
        lx[2] = hl * 1.00f; ly[2] =  hw * 0.22f;
        lx[3] = hl * 0.78f; ly[3] =  hw * 0.55f;
        lx[4] = hl * 0.45f; ly[4] =  hw * 0.95f;
        lx[5] = -hl * 0.80f; ly[5] = hw * 0.95f;
        lx[6] = -hl * 0.98f; ly[6] = hw * 0.70f;
        lx[7] = -hl * 0.98f; ly[7] = -hw * 0.70f;
        lx[8] = -hl * 0.80f; ly[8] = -hw * 0.95f;
        lx[9] = hl * 0.45f; ly[9] = -hw * 0.95f;
        tank_poly(e, e->heading, lx, ly, 10, dark);
        for (k = 0; k < 10; k++) { lx[k] *= 0.92f; ly[k] *= 0.90f; }
        tank_poly(e, e->heading, lx, ly, 10, body);
    } else if (sp == 9) {
        /* 虎式 Tiger I：几乎纯方框的箱型车体（外板直角），首上没有斜角 */
        lx[0] =  hl * 1.00f; ly[0] = -hw * 0.86f;
        lx[1] =  hl * 1.00f; ly[1] =  hw * 0.86f;
        lx[2] = -hl * 1.00f; ly[2] =  hw * 0.90f;
        lx[3] = -hl * 1.00f; ly[3] = -hw * 0.90f;
        tank_poly(e, e->heading, lx, ly, 4, dark);
        lx[0] =  hl * 0.94f; ly[0] = -hw * 0.76f;
        lx[1] =  hl * 0.94f; ly[1] =  hw * 0.76f;
        lx[2] = -hl * 0.94f; ly[2] =  hw * 0.78f;
        lx[3] = -hl * 0.94f; ly[3] = -hw * 0.78f;
        tank_poly(e, e->heading, lx, ly, 4, body);
    } else if (sp == 8) {
        /* T-34/85：标志性的大倾角首上 + 圆润带翼子板的车体 */
        lx[0] =  hl * 1.02f; ly[0] =  0.0f;        /* 尖车头 */
        lx[1] =  hl * 0.70f; ly[1] =  hw * 0.80f;
        lx[2] =  hl * 0.18f; ly[2] =  hw * 1.00f;
        lx[3] = -hl * 0.86f; ly[3] =  hw * 0.92f;
        lx[4] = -hl * 1.00f; ly[4] =  hw * 0.44f;
        lx[5] = -hl * 1.00f; ly[5] = -hw * 0.44f;
        lx[6] = -hl * 0.86f; ly[6] = -hw * 0.92f;
        lx[7] =  hl * 0.18f; ly[7] = -hw * 1.00f;
        lx[8] =  hl * 0.70f; ly[8] = -hw * 0.80f;
        tank_poly(e, e->heading, lx, ly, 9, dark);
        for (k = 0; k < 9; k++) { lx[k] *= 0.91f; ly[k] *= 0.88f; }
        tank_poly(e, e->heading, lx, ly, 9, body);
    } else if (sp == 10) {
        /* 59 式：扁平圆弧车体 + 尖锐的楔形首上 */
        lx[0] =  hl * 1.04f; ly[0] =  0.0f;        /* 楔形鼻尖 */
        lx[1] =  hl * 0.60f; ly[1] =  hw * 0.90f;
        lx[2] = -hl * 0.55f; ly[2] =  hw * 0.98f;
        lx[3] = -hl * 0.98f; ly[3] =  hw * 0.60f;
        lx[4] = -hl * 0.98f; ly[4] = -hw * 0.60f;
        lx[5] = -hl * 0.55f; ly[5] = -hw * 0.98f;
        lx[6] =  hl * 0.60f; ly[6] = -hw * 0.90f;
        tank_poly(e, e->heading, lx, ly, 7, dark);
        for (k = 0; k < 7; k++) { lx[k] *= 0.92f; ly[k] *= 0.89f; }
        tank_poly(e, e->heading, lx, ly, 7, body);
    } else {
        /* 其余（轻型/中型/狙击/防空车）：前部收窄的八边形 */
        lx[0] =  hl * 0.96f; ly[0] = -hw * 0.52f;
        lx[1] =  hl * 1.02f; ly[1] =  0.0f;
        lx[2] =  hl * 0.96f; ly[2] =  hw * 0.52f;
        lx[3] = -hl * 0.62f; ly[3] =  hw * 1.0f;
        lx[4] = -hl * 1.00f; ly[4] =  hw * 0.66f;
        lx[5] = -hl * 1.00f; ly[5] = -hw * 0.66f;
        lx[6] = -hl * 0.62f; ly[6] = -hw * 1.0f;
        tank_poly(e, e->heading, lx, ly, 7, dark);
        for (k = 0; k < 7; k++) { lx[k] *= 0.92f; ly[k] *= 0.90f; }
        tank_poly(e, e->heading, lx, ly, 7, body);
    }

    /* 首上装甲高光 */
    lx[0] = hl * 0.92f; ly[0] = -hw * 0.44f;
    lx[1] = hl * 0.98f; ly[1] =  0.0f;
    lx[2] = hl * 0.92f; ly[2] =  hw * 0.44f;
    lx[3] = hl * 0.42f; ly[3] =  hw * 0.38f;
    lx[4] = hl * 0.42f; ly[4] = -hw * 0.38f;
    tank_poly(e, e->heading, lx, ly, 5, hi);

    /* 后部动力舱：暗一块 + 散热格栅 */
    lx[0] = -hl * 0.30f; ly[0] = -hw * 0.70f;
    lx[1] = -hl * 0.30f; ly[1] =  hw * 0.70f;
    lx[2] = -hl * 0.94f; ly[2] =  hw * 0.58f;
    lx[3] = -hl * 0.94f; ly[3] = -hw * 0.58f;
    tank_poly(e, e->heading, lx, ly, 4, lo);
    {
        int g;
        for (g = 0; g < 3; g++) {
            float x0, y0, x1, y1, gx = -hl * (0.42f + 0.15f * (float)g);
            tank_pt(e, e->heading, gx, -hw * 0.50f, &x0, &y0);
            tank_pt(e, e->heading, gx,  hw * 0.50f, &x1, &y1);
            line((int)x0, (int)y0, (int)x1, (int)y1, dark);
        }
    }

    /* 侧裙板线 */
    {
        float x0, y0, x1, y1;
        tank_pt(e, e->heading, -hl * 0.9f, -hw * 0.98f, &x0, &y0);
        tank_pt(e, e->heading,  hl * 0.9f, -hw * 0.98f, &x1, &y1);
        line((int)x0, (int)y0, (int)x1, (int)y1, shade(body, 1.28f * tint));
        tank_pt(e, e->heading, -hl * 0.9f,  hw * 0.98f, &x0, &y0);
        tank_pt(e, e->heading,  hl * 0.9f,  hw * 0.98f, &x1, &y1);
        line((int)x0, (int)y0, (int)x1, (int)y1, shade(body, 1.28f * tint));
    }

    /* 前灯 */
    {
        float x0, y0;
        tank_pt(e, e->heading, hl * 0.92f, -hw * 0.58f, &x0, &y0);
        fill_ellipse(x0, y0, 2.7f, 2.7f, RGB32(240, 234, 190));
        tank_pt(e, e->heading, hl * 0.92f,  hw * 0.58f, &x0, &y0);
        fill_ellipse(x0, y0, 2.7f, 2.7f, RGB32(240, 234, 190));
    }
    /* 尾部排气口 */
    {
        float x0, y0;
        tank_pt(e, e->heading, -hl * 0.98f, -hw * 0.40f, &x0, &y0);
        fill_ellipse(x0, y0, 3.2f, 3.2f, RGB32(20, 20, 22));
        tank_pt(e, e->heading, -hl * 0.98f,  hw * 0.40f, &x0, &y0);
        fill_ellipse(x0, y0, 3.2f, 3.2f, RGB32(20, 20, 22));
    }

    /* --- 各车型专属车体细节（4.4 全面重画） --- */
    if (sp == 0) {
        /* LIGHT：车头两块备用履带板、车体小、尾部天线 */
        float x0, y0;
        lx[0] = hl * 0.62f; ly[0] = -hw * 0.42f;
        lx[1] = hl * 0.80f; ly[1] = -hw * 0.42f;
        lx[2] = hl * 0.80f; ly[2] = -hw * 0.10f;
        lx[3] = hl * 0.62f; ly[3] = -hw * 0.10f;
        tank_poly(e, e->heading, lx, ly, 4, dark);
        lx[0] = hl * 0.62f; ly[0] =  hw * 0.10f;
        lx[1] = hl * 0.80f; ly[1] =  hw * 0.10f;
        lx[2] = hl * 0.80f; ly[2] =  hw * 0.42f;
        lx[3] = hl * 0.62f; ly[3] =  hw * 0.42f;
        tank_poly(e, e->heading, lx, ly, 4, dark);
        tank_pt(e, e->heading, -hl * 0.62f, -hw * 0.74f, &x0, &y0);
        line_f(x0, y0, x0 - hl * 0.42f, y0 - hl * 0.10f, RGB32(30, 30, 30));
    } else if (sp == 1) {
        /* MEDIUM：两侧翼子板储物箱 + 车尾备用油桶，一眼像中型主力坦克 */
        for (k = -1; k <= 1; k += 2) {
            float x0, y0, x1, y1;
            tank_pt(e, e->heading, -hl * 0.10f, (float)k * hw * 1.12f, &x0, &y0);
            tank_pt(e, e->heading,  hl * 0.36f, (float)k * hw * 1.12f, &x1, &y1);
            sline(x0, y0, x1, y1, 5.0f, RGB32(16, 16, 18));
            sline(x0, y0, x1, y1, 3.2f, lo);
            {
                float cx, cy;
                tank_pt(e, e->heading, -hl * 0.72f, (float)k * hw * 0.52f, &cx, &cy);
                fill_ellipse(cx, cy, 4.4f, 4.4f, RGB32(30, 30, 30));
                fill_ellipse(cx, cy, 3.4f, 3.4f, shade(body, 0.90f * tint));
            }
        }
    } else if (sp == 2) {
        /* HEAVY：车尾两只油桶 + 双排气管 + 车头装甲砖 */
        float cx, cy;
        tank_pt(e, e->heading, -hl * 0.92f, -hw * 0.12f, &cx, &cy);
        fill_ellipse(cx, cy, 6.0f, 6.0f, RGB32(20, 20, 22));
        fill_ellipse(cx, cy, 4.8f, 4.8f, shade(body, 0.95f * tint));
        tank_pt(e, e->heading, -hl * 0.92f,  hw * 0.12f, &cx, &cy);
        fill_ellipse(cx, cy, 6.0f, 6.0f, RGB32(20, 20, 22));
        fill_ellipse(cx, cy, 4.8f, 4.8f, shade(body, 0.95f * tint));
        tank_pt(e, e->heading, hl * 0.72f, -hw * 0.34f, &cx, &cy);
        fill_ellipse(cx, cy, 3.4f, 3.4f, RGB32(60, 60, 64));
        tank_pt(e, e->heading, hl * 0.72f,  hw * 0.34f, &cx, &cy);
        fill_ellipse(cx, cy, 3.4f, 3.4f, RGB32(60, 60, 64));
        /* 装甲砖：车体前部几块小方块 */
        {
            int b;
            for (b = -1; b <= 1; b++) {
                float bx = hl * 0.58f, by = (float)b * hw * 0.44f;
                tank_pt(e, e->heading, bx, by, &cx, &cy);
                fill_ellipse(cx, cy, 3.8f, 3.8f, dark);
                fill_ellipse(cx, cy, 2.6f, 2.6f, shade(body, 1.05f * tint));
            }
        }
    } else if (sp == 3) {
        /* SNIPER：伪装网条纹（几条深绿/棕色斜线）+ 车尾测距盒 */
        float cx, cy;
        tank_pt(e, e->heading, -hl * 0.52f, -hw * 0.30f, &cx, &cy);
        fill_ellipse(cx, cy, 4.2f, 4.2f, RGB32(52, 70, 44));
        tank_pt(e, e->heading, -hl * 0.52f,  hw * 0.34f, &cx, &cy);
        fill_ellipse(cx, cy, 3.4f, 3.4f, RGB32(84, 62, 38));
        lx[0] = hl * 0.30f; ly[0] = -hw * 0.70f;
        lx[1] = hl * 0.62f; ly[1] = -hw * 0.18f;
        tank_pt(e, e->heading, lx[0], ly[0], &lx[0], &ly[0]);
        tank_pt(e, e->heading, lx[1], ly[1], &lx[1], &ly[1]);
        line((int)lx[0], (int)ly[0], (int)lx[1], (int)ly[1], RGB32(60, 78, 48));
    } else if (sp == 4) {
        /* IFV：车尾载员舱门线 + 两侧射击孔 + 车头格栅 */
        float x0, y0, x1, y1;
        tank_pt(e, e->heading, -hl * 0.46f, -hw * 0.80f, &x0, &y0);
        tank_pt(e, e->heading, -hl * 0.46f,  hw * 0.80f, &x1, &y1);
        line((int)x0, (int)y0, (int)x1, (int)y1, dark);
        for (k = -1; k <= 1; k += 2) {
            int q;
            for (q = 0; q < 3; q++) {
                float cx, cy;
                tank_pt(e, e->heading, -hl * (0.62f + 0.10f * (float)q), (float)k * hw * 0.88f, &cx, &cy);
                fill_ellipse(cx, cy, 2.2f, 2.2f, RGB32(24, 24, 26));
            }
        }
        lx[0] = hl * 0.80f; ly[0] = -hw * 0.30f;
        lx[1] = hl * 0.96f; ly[1] = -hw * 0.18f;
        lx[2] = hl * 0.96f; ly[2] =  hw * 0.18f;
        lx[3] = hl * 0.80f; ly[3] =  hw * 0.30f;
        tank_poly(e, e->heading, lx, ly, 4, dark);
    } else if (sp == 5) {
        /* BMPT：车体正面反应装甲砖（两排）+ 车尾格栅条 */
        int b, r;
        for (r = 0; r < 2; r++) {
            for (b = -2; b <= 2; b++) {
                float cx, cy;
                tank_pt(e, e->heading, hl * (0.74f - 0.16f * (float)r), (float)b * hw * 0.36f, &cx, &cy);
                fill_ellipse(cx, cy, 3.7f, 3.7f, RGB32(26, 26, 28));
                fill_ellipse(cx, cy, 2.8f, 2.8f, shade(body, 1.12f * tint));
            }
        }
        for (b = -1; b <= 1; b++) {
            float x0, y0, x1, y1;
            tank_pt(e, e->heading, -hl * 0.84f, (float)b * hw * 0.28f, &x0, &y0);
            tank_pt(e, e->heading, -hl * 0.36f, (float)b * hw * 0.28f, &x1, &y1);
            line((int)x0, (int)y0, (int)x1, (int)y1, RGB32(80, 96, 70));
        }
    } else if (is_missile_spec(sp)) {
        /* 导弹车：车头防浪板 + 尾部载员舱跳板轮廓 + 侧面浮筒线 */
        float x0, y0, x1, y1;
        tank_pt(e, e->heading, hl * 0.88f, -hw * 0.52f, &x0, &y0);
        tank_pt(e, e->heading, hl * 1.04f,  0.0f, &x1, &y1);
        line((int)x0, (int)y0, (int)x1, (int)y1, RGB32(20, 20, 22));
        tank_pt(e, e->heading, -hl * 0.72f, -hw * 0.86f, &x0, &y0);
        tank_pt(e, e->heading, -hl * 0.72f,  hw * 0.86f, &x1, &y1);
        line((int)x0, (int)y0, (int)x1, (int)y1, dark);
        tank_pt(e, e->heading, -hl * 0.88f, -hw * 0.78f, &x0, &y0);
        tank_pt(e, e->heading, -hl * 0.88f,  hw * 0.78f, &x1, &y1);
        line((int)x0, (int)y0, (int)x1, (int)y1, shade(body, 1.22f * tint));
    } else if (sp == 7) {
        /* SPAA：车体四角驻锄（支撑脚）+ 后部发电机箱 */
        int q;
        for (q = 0; q < 4; q++) {
            float cx, cy, fx = ((q & 1) ? -1.0f : 1.0f), fy = ((q & 2) ? -1.0f : 1.0f);
            float ox = ((q & 1) ? -hl * 0.88f : hl * 0.72f) + fx * 7.0f;
            float oy = fy * (hw * 0.80f + 4.0f);
            tank_pt(e, e->heading, ox, oy, &cx, &cy);
            fill_ellipse(cx, cy, 2.8f, 2.8f, RGB32(180, 180, 188));
        }
        lx[0] = -hl * 0.80f; ly[0] = -hw * 0.30f;
        lx[1] = -hl * 0.42f; ly[1] = -hw * 0.30f;
        lx[2] = -hl * 0.42f; ly[2] =  hw * 0.30f;
        lx[3] = -hl * 0.80f; ly[3] =  hw * 0.30f;
        tank_poly(e, e->heading, lx, ly, 4, dark);
    } else if (sp == 8) {
        /* T-34/85：五对大直径路轮 + 首上倾斜装甲高光 + 驾驶员舱盖 */
        float x0, y0;
        for (k = 0; k < 5; k++) {
            float px = -hl * 0.70f + (float)k * hl * 0.36f;
            int   side;
            for (side = -1; side <= 1; side += 2) {
                tank_pt(e, e->heading, px, (float)side * hw * 1.10f, &x0, &y0);
                fill_ellipse(x0, y0, 6.0f, 6.0f, RGB32(24, 26, 24));
                fill_ellipse(x0, y0, 4.2f, 4.2f, shade(body, 0.72f * tint));
                fill_ellipse(x0, y0, 1.6f, 1.6f, RGB32(16, 16, 18));
            }
        }
        lx[0] = hl * 0.98f; ly[0] =  0.0f;
        lx[1] = hl * 0.62f; ly[1] =  hw * 0.72f;
        lx[2] = hl * 0.30f; ly[2] =  hw * 0.60f;
        lx[3] = hl * 0.70f; ly[3] = -hw * 0.30f;
        tank_poly(e, e->heading, lx, ly, 4, shade(body, 1.16f * tint));
        tank_pt(e, e->heading, hl * 0.34f, -hw * 0.40f, &x0, &y0);
        fill_ellipse(x0, y0, 4.6f, 3.6f, RGB32(28, 32, 28));
        fill_ellipse(x0, y0, 3.2f, 2.4f, shade(body, 0.86f * tint));
    } else if (sp == 9) {
        /* 虎式：双侧裙板 + 车头变速箱舱格（横条散热） + 驾驶员潜望镜 */
        float x0, y0;
        for (k = -1; k <= 1; k += 2) {
            lx[0] =  hl * 0.96f; ly[0] = (float)k * hw * 1.08f;
            lx[1] = -hl * 0.96f; ly[1] = (float)k * hw * 1.08f;
            lx[2] = -hl * 0.96f; ly[2] = (float)k * hw * 0.76f;
            lx[3] =  hl * 0.96f; ly[3] = (float)k * hw * 0.76f;
            tank_poly(e, e->heading, lx, ly, 4, shade(body, 0.58f * tint));
        }
        lx[0] = hl * 0.98f; ly[0] = -hw * 0.60f;
        lx[1] = hl * 0.74f; ly[1] = -hw * 0.60f;
        lx[2] = hl * 0.74f; ly[2] =  hw * 0.60f;
        lx[3] = hl * 0.98f; ly[3] =  hw * 0.60f;
        tank_poly(e, e->heading, lx, ly, 4, shade(body, 0.86f * tint));
        for (k = 0; k < 5; k++) {
            float py = -hw * 0.50f + (float)k * hw * 0.25f;
            tank_pt(e, e->heading, hl * 0.95f, py, &x0, &y0);
            sline(x0, y0, x0, y0, 2.2f, RGB32(26, 26, 28));
        }
        tank_pt(e, e->heading, hl * 0.60f, -hw * 0.34f, &x0, &y0);
        fill_ellipse(x0, y0, 3.0f, 3.0f, RGB32(20, 22, 24));
        fill_ellipse(x0, y0, 1.8f, 1.8f, RGB32(96, 128, 150));
    } else if (sp == 10) {
        /* 59 式：五对路轮 + 楔形首上高光 + 车尾两个副油箱 */
        float x0, y0;
        for (k = 0; k < 5; k++) {
            float px = -hl * 0.66f + (float)k * hl * 0.34f;
            int   side;
            for (side = -1; side <= 1; side += 2) {
                tank_pt(e, e->heading, px, (float)side * hw * 1.08f, &x0, &y0);
                fill_ellipse(x0, y0, 5.4f, 5.4f, RGB32(22, 24, 22));
                fill_ellipse(x0, y0, 3.6f, 3.6f, shade(body, 0.74f * tint));
            }
        }
        lx[0] =  hl * 1.02f; ly[0] =  0.0f;
        lx[1] =  hl * 0.56f; ly[1] =  hw * 0.84f;
        lx[2] =  hl * 0.30f; ly[2] =  hw * 0.66f;
        lx[3] =  hl * 0.76f; ly[3] = -hw * 0.28f;
        tank_poly(e, e->heading, lx, ly, 4, shade(body, 1.14f * tint));
        for (k = -1; k <= 1; k += 2) {
            tank_pt(e, e->heading, -hl * 0.92f, (float)k * hw * 0.50f, &x0, &y0);
            fill_ellipse(x0, y0, 5.6f, 3.6f, RGB32(34, 38, 34));
            fill_ellipse(x0, y0, 4.0f, 2.4f, shade(body, 0.80f * tint));
        }
    } else {
        /* 默认迷彩斑 */
        lx[0] = hl * 0.15f; ly[0] = -hw * 0.62f;
        lx[1] = hl * 0.55f; ly[1] = -hw * 0.18f;
        lx[2] = hl * 0.10f; ly[2] =  hw * 0.05f;
        tank_poly(e, e->heading, lx, ly, 3, lo);
    }

    /* --- 炮塔 --- */
    {
        float tx = sx, ty = sy;
        float r = sh->turret;
        float rr = r;

        if (sp == 0) rr = r * 0.92f;
        if (sp == 2) rr = r * 1.04f;
        if (sp == 5 || is_missile_spec(sp)) rr = r * 0.96f;

        /* 炮塔座圈 */
        fill_ellipse(tx, ty, rr * 1.16f, rr * 1.16f, shade(dark, 0.76f));
        /* 炮塔尾舱 */
        {
            float bl = (sp == 2) ? 1.65f : ((sp == 3) ? 0.95f : 1.38f);
            float bx = tx - ca * rr * bl, by = ty - sa * rr * bl;
            sline(tx - ca * rr * 0.2f, ty - sa * rr * 0.2f, bx, by, rr * ((sp == 2) ? 1.10f : 0.96f), lo);
        }
        /* 炮塔本体 */
        fill_ellipse(tx - ca * rr * 0.10f, ty - sa * rr * 0.10f, rr, rr, shade(body, 0.95f * tint));
        /* 炮盾 */
        fill_ellipse(tx + ca * rr * 0.52f, ty + sa * rr * 0.52f, rr * 0.52f, rr * 0.52f, hi);

        /* 车长塔 + 舱盖（各车型位置略不同） */
        {
            float cx = tx - ca * rr * 0.22f - sa * rr * ((sp == 3 || is_missile_spec(sp)) ? 0.50f : 0.38f);
            float cy = ty - sa * rr * 0.22f + ca * rr * ((sp == 3 || is_missile_spec(sp)) ? 0.50f : 0.38f);
            fill_ellipse(cx, cy, rr * 0.32f, rr * 0.32f, lo);
            fill_ellipse(cx, cy, rr * 0.16f, rr * 0.16f, shade(body, 1.14f * tint));
        }
        /* 装填手舱盖（重型/狙击/CM25 有） */
        if (sp == 2 || sp == 3 || is_missile_spec(sp)) {
            float cx = tx - ca * rr * 0.28f + sa * rr * 0.42f;
            float cy = ty - sa * rr * 0.28f - ca * rr * 0.42f;
            fill_ellipse(cx, cy, rr * 0.26f, rr * 0.26f, lo);
            fill_ellipse(cx, cy, rr * 0.12f, rr * 0.12f, shade(body, 1.08f * tint));
        }

        /* --- 主炮管：黑边 + 本体 + 高光 --- */
        {
            float bx = tx + ca * rr * 0.75f, by = ty + sa * rr * 0.75f;
            float ex = tx + ca * sh->barrel, ey = ty + sa * sh->barrel;
            float barW = sh->barW;
            if (sp == 0) barW = sh->barW * 0.86f;
            if (sp == 4) barW = sh->barW * 0.92f;
            sline(bx, by, ex, ey, barW + 2.6f, RGB32(12, 12, 14));
            sline(bx, by, ex, ey, barW, shade(body, 0.70f * tint));
            sline(bx, by, tx + ca * (sh->barrel - 9.0f), ty + sa * (sh->barrel - 9.0f),
                  barW * 0.42f, shade(body, 1.24f * tint));
            /* 炮口制退器：重型/狙击特别大，轻型是胡椒罐 */
            {
                float mx = tx + ca * (sh->barrel - 2.0f);
                float my = ty + sa * (sh->barrel - 2.0f);
                float mr = barW * ((sp == 2 || sp == 3) ? 1.05f : 0.80f) + 1.0f;
                fill_ellipse(mx, my, mr + 0.8f, mr + 0.8f, RGB32(12, 12, 14));
                fill_ellipse(mx, my, mr, mr, shade(body, 0.95f * tint));
                if (sp == 0) {
                    /* 胡椒罐：炮口一排小孔 */
                    float px = mx - sa * 2.0f, py = my + ca * 2.0f;
                    fill_ellipse(px, py, 1.2f, 1.2f, RGB32(14, 14, 16));
                    fill_ellipse(mx + sa * 2.0f, my - ca * 2.0f, 1.2f, 1.2f, RGB32(14, 14, 16));
                }
                if (sp == 2 || sp == 3) {
                    /* 大制退器：两侧开槽条 */
                    float px = mx - ca * 4.0f, py = my - sa * 4.0f;
                    sline(px - sa * mr * 0.75f, py + ca * mr * 0.75f, px + sa * mr * 0.75f, py - ca * mr * 0.75f,
                          1.6f, RGB32(14, 14, 16));
                }
            }
            /* 狙击：炮管缠伪装带 */
            if (sp == 3) {
                float mx = tx + ca * (sh->barrel * 0.62f), my = ty + sa * (sh->barrel * 0.62f);
                sline(mx - sa * barW * 0.9f, my + ca * barW * 0.9f, mx + sa * barW * 0.9f, my - ca * barW * 0.9f,
                      1.6f, RGB32(60, 78, 48));
            }
        }

        /* 炮口火光 */
        if (e->muzzle > 0.0f) {
            float mf = clampf(e->muzzle / 0.07f, 0.0f, 1.0f);
            float mx = tx + ca * (sh->barrel + 4.0f);
            float my = ty + sa * (sh->barrel + 4.0f);
            float fs = 0.80f + 0.20f * sinf(g_time * 90.0f + e->x);
            float gr = (13.0f + sh->barW * 1.6f) * fs * (0.55f + 0.45f * mf);
            int k3;
            fill_ellipse_blend(mx, my, gr * 1.55f, gr * 1.18f, RGB32(255, 150, 60), 0.40f * mf);
            fill_ellipse_blend(mx, my, gr, gr * 0.82f, RGB32(255, 214, 120), 0.85f * mf);
            fill_ellipse(mx, my, gr * 0.42f, gr * 0.36f, RGB32(255, 250, 225));
            for (k3 = 0; k3 < 3; k3++) {
                float a = e->aim + ((k3 == 0) ? 0.0f : (k3 == 1 ? 0.55f : -0.55f));
                float len = gr * ((k3 == 0) ? 2.15f : 1.25f);
                line_f(mx, my, mx + cosf(a) * len, my + sinf(a) * len,
                       (k3 == 0) ? RGB32(255, 250, 215) : RGB32(255, 205, 120));
            }
        }

        /* --- 各车型炮塔专属外挂（4.4 全面重画） --- */
        if (sp == 1) {
            /* MEDIUM：车长塔顶一挺高射机枪 */
            float cx = tx - ca * rr * 0.22f - sa * rr * 0.38f;
            float cy = ty - sa * rr * 0.22f + ca * rr * 0.38f;
            sline(cx, cy, cx + ca * 11.0f, cy + sa * 11.0f, 2.6f, RGB32(14, 14, 16));
            sline(cx, cy, cx + ca * 10.0f, cy + sa * 10.0f, 1.3f, RGB32(190, 190, 196));
        } else if (sp == 2) {
            /* HEAVY：炮塔侧面装甲块 + 尾部工具箱 */
            float cx = tx - ca * rr * 1.50f, cy = ty - sa * rr * 1.50f;
            sline(tx - ca * rr * 0.4f - sa * rr * 0.95f, ty - sa * rr * 0.4f + ca * rr * 0.95f,
                  cx - sa * rr * 0.60f, cy + ca * rr * 0.60f, 3.4f, dark);
            sline(tx - ca * rr * 0.4f + sa * rr * 0.95f, ty - sa * rr * 0.4f - ca * rr * 0.95f,
                  cx + sa * rr * 0.60f, cy - ca * rr * 0.60f, 3.4f, dark);
        } else if (sp == 4) {
            /* IFV：炮塔一侧反坦克导弹发射盒（红色弹头）+ 两侧烟雾弹发射器 */
            float bx = tx - sa * rr * 1.05f + ca * rr * 0.15f;
            float by = ty + ca * rr * 1.05f + sa * rr * 0.15f;
            sline(bx, by, bx + ca * 15.0f, by + sa * 15.0f, 5.2f, RGB32(14, 14, 16));
            sline(bx, by, bx + ca * 14.0f, by + sa * 14.0f, 3.8f, RGB32(92, 102, 70));
            fill_ellipse(bx + ca * 15.0f, by + sa * 15.0f, 2.3f, 2.3f, RGB32(208, 64, 52));
            {
                int q;
                for (q = -1; q <= 1; q += 2) {
                    float mx = tx + ca * rr * 0.10f - sa * (float)q * rr * 0.78f;
                    float my = ty + sa * rr * 0.10f + ca * (float)q * rr * 0.78f;
                    fill_ellipse(mx, my, 2.1f, 2.1f, RGB32(34, 34, 38));
                    fill_ellipse(mx, my, 1.2f, 1.2f, RGB32(150, 150, 156));
                }
            }
            /* 细机炮管（比默认更细） */
            sline(tx + ca * rr * 0.8f, ty + sa * rr * 0.8f, tx + ca * sh->barrel, ty + sa * sh->barrel,
                  1.4f, RGB32(14, 14, 16));
        } else if (sp == 5) {
            /* BMPT：双联 30mm 机炮 + 炮塔两侧 4 个导弹发射管 */
            float off = sh->barW * 2.0f + 1.4f;
            int q;
            sline(tx + ca * rr * 0.75f - sa * off, ty + sa * rr * 0.75f + ca * off,
                  tx + ca * sh->barrel - sa * off, ty + sa * sh->barrel + ca * off, 4.4f, RGB32(12, 12, 14));
            sline(tx + ca * rr * 0.75f - sa * off, ty + sa * rr * 0.75f + ca * off,
                  tx + ca * sh->barrel - sa * off, ty + sa * sh->barrel + ca * off, 2.8f, shade(body, 0.78f * tint));
            for (q = -1; q <= 1; q += 2) {
                int t2;
                for (t2 = -1; t2 <= 1; t2 += 2) {
                    float sx0 = tx - ca * rr * 0.30f - sa * (float)q * rr * 0.98f;
                    float sy0 = ty - sa * rr * 0.30f + ca * (float)q * rr * 0.98f;
                    float dx2 = ca * 0.55f - sa * (float)t2 * 0.30f;
                    float dy2 = sa * 0.55f + ca * (float)t2 * 0.30f;
                    float ex = sx0 + dx2 * rr * 1.25f, ey = sy0 + dy2 * rr * 1.25f;
                    sline(sx0, sy0, ex, ey, 4.6f, RGB32(12, 12, 14));
                    sline(sx0, sy0, ex, ey, 3.0f, RGB32(98, 106, 86));
                    fill_ellipse(ex, ey, 1.9f, 1.9f, RGB32(216, 70, 56));
                }
            }
        } else if (is_missile_spec(sp)) {
            /* 导弹车：车顶小指挥塔 + 双联导弹方盒发射器（红色弹头） */
            float bx = tx - ca * rr * 0.16f;
            float by = ty - sa * rr * 0.16f;
            float ex = bx + ca * (sh->barrel * 0.86f);
            float ey = by + sa * (sh->barrel * 0.86f);
            int t2;
            fill_ellipse(bx, by, rr * 0.66f, rr * 0.66f, lo);
            fill_ellipse(bx, by, rr * 0.40f, rr * 0.40f, shade(body, 1.08f * tint));
            for (t2 = -1; t2 <= 1; t2 += 2) {
                float ox = bx - sa * (float)t2 * 4.8f;
                float oy = by + ca * (float)t2 * 4.8f;
                sline(ox - sa * 3.6f, oy + ca * 3.6f, ex - sa * 3.6f, ey + ca * 3.6f, 2.0f, RGB32(12, 12, 14));
                sline(ox + sa * 3.6f, oy - ca * 3.6f, ex + sa * 3.6f, ey - ca * 3.6f, 2.0f, RGB32(12, 12, 14));
            }
            sline(bx, by, ex, ey, 10.4f, RGB32(12, 12, 14));
            sline(bx, by, ex, ey, 7.8f, RGB32(104, 112, 84));
            fill_ellipse(ex, ey - 0.0f, 4.4f + ca * 1.4f, 4.4f + sa * 1.4f, RGB32(206, 62, 52));
            fill_ellipse(ex, ey, 2.0f, 2.0f, RGB32(250, 230, 190));
        } else if (sp == 7) {
            /* SPAA：双联高炮 + 顶置旋转雷达 + 炮塔侧面雷达面板 */
            float off = sh->barW * 1.9f + 1.4f;
            sline(tx + ca * rr * 0.70f - sa * off, ty + sa * rr * 0.70f + ca * off,
                  tx + ca * sh->barrel - sa * off, ty + sa * sh->barrel + ca * off, 4.2f, RGB32(12, 12, 14));
            sline(tx + ca * rr * 0.70f - sa * off, ty + sa * rr * 0.70f + ca * off,
                  tx + ca * sh->barrel - sa * off, ty + sa * sh->barrel + ca * off, 2.8f, shade(body, 0.76f * tint));
            {
                float ra = g_time * 1.8f + e->x * 0.01f;
                float rx = tx - ca * rr * 0.90f;
                float ry = ty - sa * rr * 0.90f;
                sline(rx, ry, rx + cosf(ra) * rr * 0.95f, ry + sinf(ra) * rr * 0.95f, rr * 0.68f, shade(body, 0.66f * tint));
                sline(rx, ry, rx + cosf(ra) * rr * 0.95f, ry + sinf(ra) * rr * 0.95f, rr * 0.30f, shade(body, 1.18f * tint));
                fill_ellipse(rx, ry, 2.6f, 2.6f, RGB32(30, 36, 40));
            }
            {
                float dx = tx - ca * rr * 0.10f + sa * rr * 0.92f;
                float dy = ty - sa * rr * 0.10f - ca * rr * 0.92f;
                sline(dx - ca * rr * 0.42f, dy - sa * rr * 0.42f, dx + ca * rr * 0.42f, dy + sa * rr * 0.42f,
                      rr * 0.40f, dark);
                sline(dx - ca * rr * 0.34f, dy - sa * rr * 0.34f, dx + ca * rr * 0.34f, dy + sa * rr * 0.34f,
                      rr * 0.16f, RGB32(90, 120, 130));
            }
        }
    }

    /* 挨打闪白 */
    if (e->hurt > 0.0f) {
        float a = clampf(e->hurt / 0.14f, 0.0f, 1.0f) * 0.55f;
        fill_ellipse_blend(sx, sy, sh->hl * 0.95f, sh->hw * 1.1f, RGB32(255, 255, 255), a);
    }
}

/* 车身上有血量损失或模块受损时才显示血条和模块格；满血完好时隐藏，画面更干净 */
static int tank_has_damage(const Entity *e)
{
    int m;
    if (e->hp < e->maxHp) return 1;
    for (m = 0; m < MOD_COUNT; m++)
        if (e->modMax[m] > 0.0f && e->modHp[m] < e->modMax[m]) return 1;
    return 0;
}

static void draw_tank_hp(const Entity *e, const TankShape *sh)
{
    if (e->maxHp <= 0 || !tank_has_damage(e)) return;
    {
        float ratio = (float)e->hp / (float)e->maxHp;
        int w = (int)(sh->hw * 2.6f);
        int x = (int)(TO_SX(e->x) + g_shakeX) - w / 2;
        int y = (int)(TO_SY(e->y) + g_shakeY) - (int)sh->hl - 16;
        int m;
        fill_rect_blend(x - 1, y - 1, w + 2, 12, RGB32(0, 0, 0), 0.55f);
        fill_rect(x, y, (int)((float)w * ratio), 4,
                  (ratio > 0.4f) ? RGB32(120, 230, 140) : RGB32(255, 90, 90));
        /* 模块小格：绿=完好，黄=受损，红=已损坏 */
        {
            int pw = 5, gap = 2, total = MOD_COUNT * pw + (MOD_COUNT - 1) * gap;
            int px0 = x + (w - total) / 2;
            for (m = 0; m < MOD_COUNT; m++) {
                float r = (e->modMax[m] > 0.0f) ? e->modHp[m] / e->modMax[m] : 0.0f;
                unsigned c = (r <= 0.0f) ? RGB32(255, 70, 70)
                           : (r < 0.5f ? RGB32(255, 200, 80) : RGB32(90, 220, 140));
                if (e->modHurt[m] > 0.0f) c = RGB32(255, 255, 255);
                fill_rect(px0 + m * (pw + gap), y + 6, pw, 4, c);
            }
        }
    }
}

/* 敌方坦克头顶的模块提示：TRACKS DESTROYED! / AMMO RACK DETONATION! ... */
static void draw_tank_notice(const Entity *e)
{
    int w, x, y;
    if (e->noticeT <= 0.0f || e->notice[0] == '\0') return;
    if (!in_view(e->x, e->y, 120.0f)) return;
    w = (int)strlen(e->notice) * 8;
    x = (int)(TO_SX(e->x) + g_shakeX) - w / 2;
    y = (int)(TO_SY(e->y) + g_shakeY) - (int)g_shape[e->spec].hl - 38;
    fill_rect_blend(x - 4, y - 2, w + 8, 16, RGB32(0, 0, 0), 0.55f);
    draw_text(x, y, e->notice, e->noticeCol, -1);
}

static void draw_wrecks(void)
{
    int i;
    for (i = 0; i < MAX_WRECKS; i++) {
        Wreck *w = &g_wreck[i];
        const TankShape *sh;
        float fade;
        float sx, sy;
        if (!w->active) continue;
        if (!in_view(w->x, w->y, 80.0f)) continue;
        sh = &g_shape[w->spec];
        fade = clampf(w->life / 6.0f, 0.15f, 1.0f);
        sx = TO_SX(w->x) + g_shakeX;
        sy = TO_SY(w->y) + g_shakeY;

        fill_ellipse_blend(sx + 5.0f, sy + 8.0f, sh->hl, sh->hw * 1.15f, RGB32(0, 0, 0), 0.32f);
        {
            Entity tmp;
            memset(&tmp, 0, sizeof(tmp));    /* 造一个只用来画图的临时实体 */
            tmp.active = 1;
            tmp.x = w->x; tmp.y = w->y;
            tmp.heading = w->heading;
            tmp.aim = w->aim;
            tmp.hurt = 0.0f;
            tmp.muzzle = 0.0f;
            draw_tank_body(&tmp, sh, shade(RGB32(58, 54, 50), fade + 0.35f),
                           RGB32(28, 26, 24), 0.85f);
            /* 车体的炮塔会按 tmp.aim 画，这里正好是残骸的炮口朝向 */
        }
        /* 还在烧：跳动的小火苗 */
        if (w->life > 14.0f) {
            float flick = 0.6f + 0.4f * sinf(g_time * 14.0f + w->x);
            fill_ellipse_blend(sx + randf_range(-4.0f, 4.0f), sy + randf_range(-4.0f, 4.0f),
                               7.0f * flick, 6.0f * flick, RGB32(255, 150, 60), 0.55f);
        }
    }
}

static void draw_bullet(const Entity *e)
{
    float bx = TO_SX(e->x) + g_shakeX, by = TO_SY(e->y) + g_shakeY;

    /* 4.4 CM25 制导导弹：尾焰 + 光晕 + 弹体 + 尾翼 + 红色导引头 */
    if (e->missile) {
        float a = atan2f(e->vy, e->vx);
        float ca = cosf(a), sa = sinf(a);
        float sp = lenf(e->vx, e->vy);
        float fl = 10.0f + clampf(sp * 0.035f, 0.0f, 12.0f);
        fill_ellipse_blend(bx, by, 16.0f, 16.0f, RGB32(255, 170, 80), 0.22f);
        /* 尾焰：外橙、中黄、白芯三层 */
        line_f(bx - ca * 5.0f, by - sa * 5.0f, bx - ca * (5.0f + fl), by - sa * (5.0f + fl), RGB32(255, 120, 50));
        line_f(bx - ca * 5.0f, by - sa * 5.0f, bx - ca * (5.0f + fl * 0.62f), by - sa * (5.0f + fl * 0.62f), RGB32(255, 206, 110));
        line_f(bx - ca * 5.0f, by - sa * 5.0f, bx - ca * (5.0f + fl * 0.30f), by - sa * (5.0f + fl * 0.30f), RGB32(255, 250, 230));
        /* 尾翼 */
        line_f(bx - ca * 8.0f, by - sa * 8.0f, bx - ca * 11.0f - sa * 4.0f, by - sa * 11.0f + ca * 4.0f, RGB32(40, 44, 40));
        line_f(bx - ca * 8.0f, by - sa * 8.0f, bx - ca * 11.0f + sa * 4.0f, by - sa * 11.0f - ca * 4.0f, RGB32(40, 44, 40));
        /* 弹体：黑边 + 军绿本体 + 高光 */
        sline(bx - ca * 9.0f, by - sa * 9.0f, bx + ca * 8.0f, by + sa * 8.0f, 6.4f, RGB32(12, 12, 14));
        sline(bx - ca * 9.0f, by - sa * 9.0f, bx + ca * 8.0f, by + sa * 8.0f, 4.6f, RGB32(126, 136, 108));
        sline(bx - ca * 7.0f, by - sa * 7.0f, bx + ca * 5.0f, by + sa * 5.0f, 1.6f, RGB32(206, 212, 190));
        /* 导引头：红色尖头 + 亮芯 + 发动机尾火 */
        fill_ellipse(bx + ca * 9.0f, by + sa * 9.0f, 3.0f, 3.0f, RGB32(206, 60, 50));
        fill_ellipse(bx + ca * 10.2f, by + sa * 10.2f, 1.4f, 1.4f, RGB32(255, 236, 200));
        if (sp > 40.0f) {
            float ph = 0.7f + 0.3f * sinf(g_time * 60.0f + e->x * 0.3f);
            fill_ellipse(bx - ca * 9.5f, by - sa * 9.5f, 3.4f * ph, 3.0f * ph, RGB32(255, 244, 210));
        }
        return;
    }

    /* 航空炸弹：深色小炸弹 + 尾翼 + 地面影子（引信快烧完时中间红点一闪一闪） */
    if (e->bomb) {
        float a = (lenf(e->vx, e->vy) > 1.0f) ? atan2f(e->vy, e->vx) : 0.0f;
        float ca = cosf(a), sa = sinf(a);
        float hgt = clampf(e->fuse / 0.55f, 0.0f, 1.0f);
        float shx = bx + 8.0f + 12.0f * hgt, shy = by + 10.0f + 14.0f * hgt;
        fill_ellipse_blend(shx, shy, 8.0f, 5.0f, RGB32(0, 0, 0), 0.35f);
        fill_ellipse_blend(shx, shy, 22.0f, 14.0f, RGB32(255, 80, 60), 0.10f + 0.10f * (1.0f - hgt));
        line_f(bx - ca * 7, by - sa * 7, bx - ca * 11 - sa * 4.5f, by - sa * 11 + ca * 4.5f, RGB32(64, 68, 62));
        line_f(bx - ca * 7, by - sa * 7, bx - ca * 11 + sa * 4.5f, by - sa * 11 - ca * 4.5f, RGB32(64, 68, 62));
        fill_ellipse(bx, by, 5.6f, 4.4f, RGB32(46, 52, 48));
        fill_ellipse(bx + ca * 3.0f, by + sa * 3.0f, 2.8f, 2.8f, RGB32(128, 138, 118));
        if (e->fuse < 0.24f) fill_ellipse(bx, by, 2.4f, 2.4f, RGB32(255, 96, 70));
        return;
    }
    /* 航空火箭弹：亮尾巴 + 金属弹体 */
    if (e->rocket) {
        fill_ellipse_blend(bx, by, e->r * 2.8f, e->r * 2.8f, RGB32(255, 190, 110), 0.26f);
        line_f(bx, by, bx - e->vx * 0.050f, by - e->vy * 0.050f, RGB32(255, 140, 60));
        line_f(bx, by, bx - e->vx * 0.034f, by - e->vy * 0.034f, RGB32(255, 232, 176));
        fill_ellipse(bx, by, e->r + 1.6f, e->r + 1.6f, RGB32(112, 118, 126));
        fill_ellipse(bx + e->vx * 0.0035f, by + e->vy * 0.0035f, e->r * 0.85f, e->r * 0.85f, RGB32(232, 232, 238));
        return;
    }
    /* 外层光晕 */
    fill_ellipse_blend(bx, by, e->r * 2.6f, e->r * 2.6f, e->color, 0.22f);
    /* 曳光：三层逐渐变细的尾巴（外暗、中亮、芯最亮） */
    line_f(bx, by, bx - e->vx * 0.022f, by - e->vy * 0.022f, shade(e->color, 0.32f));
    line_f(bx, by, bx - e->vx * 0.014f, by - e->vy * 0.014f, shade(e->color, 0.60f));
    line_f(bx, by, bx - e->vx * 0.008f, by - e->vy * 0.008f, e->color);
    fill_ellipse(bx, by, e->r + 1.0f, e->r + 1.0f, RGB32(255, 236, 170));
    fill_ellipse(bx, by, e->r, e->r, RGB32(255, 252, 238));
}

/* ---------- 11.4 飞机绘制（俯视二战螺旋桨战机） ---------- */

static void frame_pt(float sx, float sy, float ca, float sa, float lx, float ly, float *ox, float *oy)
{
    *ox = sx + lx * ca - ly * sa;
    *oy = sy + lx * sa + ly * ca;
}

static void draw_plane(const Entity *e)
{
    const PlaneSpec *ps = &g_planes[e->spec];
    float sx = TO_SX(e->x) + g_shakeX, sy = TO_SY(e->y) + g_shakeY;
    float ca = cosf(e->heading), sa = sinf(e->heading);
    float hl = e->r * 1.5f;
    float hw = e->r * 0.24f;
    float span = e->r * 2.0f;
    float xs[8], ys[8];
    unsigned body = (e->team == 1) ? shade(ps->body, 0.82f) : ps->body;
    unsigned trim = ps->trim;
    unsigned dark = shade(trim, 0.60f);
    unsigned tip  = (e->team == 1) ? RGB32(214, 70, 58)
                                   : mix_col(trim, RGB32(255, 255, 255), 0.25f);
    float bankL = 1.0f + e->bank * 0.22f;      /* 左转右翼变短、左翼变长 */
    float bankR = 1.0f - e->bank * 0.22f;

    /* 影子：高空飞机投在地面的影子偏移大一点 */
    fill_ellipse_blend(sx + 16.0f, sy + 22.0f, span * 0.86f, span * 0.52f, RGB32(0, 0, 0), 0.22f);

    /* 主翼（左右两片，转弯时一边长一边短表现压坡度） */
    frame_pt(sx, sy, ca, sa,  hl * 0.30f, 0.0f, &xs[0], &ys[0]);
    frame_pt(sx, sy, ca, sa,  hl * 0.04f, span * 0.96f * bankL, &xs[1], &ys[1]);
    frame_pt(sx, sy, ca, sa, -hl * 0.20f, span * 0.92f * bankL, &xs[2], &ys[2]);
    frame_pt(sx, sy, ca, sa, -hl * 0.26f, 0.0f, &xs[3], &ys[3]);
    poly_fill(xs, ys, 4, dark);
    frame_pt(sx, sy, ca, sa,  hl * 0.26f, -span * 0.03f, &xs[0], &ys[0]);
    frame_pt(sx, sy, ca, sa,  hl * 0.0f,  -span * 0.90f * bankR, &xs[1], &ys[1]);
    frame_pt(sx, sy, ca, sa, -hl * 0.24f, -span * 0.86f * bankR, &xs[2], &ys[2]);
    frame_pt(sx, sy, ca, sa, -hl * 0.30f, -span * 0.03f, &xs[3], &ys[3]);
    poly_fill(xs, ys, 4, shade(body, 0.90f));
    /* 翼尖识别色条 */
    frame_pt(sx, sy, ca, sa,  hl * 0.08f, span * 0.94f * bankL, &xs[0], &ys[0]);
    frame_pt(sx, sy, ca, sa,  hl * 0.00f, span * 0.70f * bankL, &xs[1], &ys[1]);
    frame_pt(sx, sy, ca, sa, -hl * 0.07f, span * 0.70f * bankL, &xs[2], &ys[2]);
    frame_pt(sx, sy, ca, sa, -hl * 0.08f, span * 0.92f * bankL, &xs[3], &ys[3]);
    poly_fill(xs, ys, 4, tip);
    frame_pt(sx, sy, ca, sa,  hl * 0.04f, -span * 0.68f * bankR, &xs[0], &ys[0]);
    frame_pt(sx, sy, ca, sa,  hl * 0.00f, -span * 0.90f * bankR, &xs[1], &ys[1]);
    frame_pt(sx, sy, ca, sa, -hl * 0.12f, -span * 0.88f * bankR, &xs[2], &ys[2]);
    frame_pt(sx, sy, ca, sa, -hl * 0.12f, -span * 0.68f * bankR, &xs[3], &ys[3]);
    poly_fill(xs, ys, 4, tip);

    /* 尾翼 */
    frame_pt(sx, sy, ca, sa, -hl * 0.70f, span * 0.36f, &xs[0], &ys[0]);
    frame_pt(sx, sy, ca, sa, -hl * 0.98f, span * 0.34f, &xs[1], &ys[1]);
    frame_pt(sx, sy, ca, sa, -hl * 1.00f, 0.0f, &xs[2], &ys[2]);
    frame_pt(sx, sy, ca, sa, -hl * 0.70f, 0.0f, &xs[3], &ys[3]);
    poly_fill(xs, ys, 4, dark);
    frame_pt(sx, sy, ca, sa, -hl * 0.70f, 0.0f, &xs[0], &ys[0]);
    frame_pt(sx, sy, ca, sa, -hl * 1.00f, 0.0f, &xs[1], &ys[1]);
    frame_pt(sx, sy, ca, sa, -hl * 0.98f, -span * 0.34f, &xs[2], &ys[2]);
    frame_pt(sx, sy, ca, sa, -hl * 0.70f, -span * 0.36f, &xs[3], &ys[3]);
    poly_fill(xs, ys, 4, shade(body, 0.84f));

    /* 机身 */
    frame_pt(sx, sy, ca, sa,  hl * 1.00f, 0.0f, &xs[0], &ys[0]);
    frame_pt(sx, sy, ca, sa,  hl * 0.58f, -hw, &xs[1], &ys[1]);
    frame_pt(sx, sy, ca, sa, -hl * 0.82f, -hw * 0.78f, &xs[2], &ys[2]);
    frame_pt(sx, sy, ca, sa, -hl * 1.00f, -hw * 0.20f, &xs[3], &ys[3]);
    frame_pt(sx, sy, ca, sa, -hl * 1.00f,  hw * 0.20f, &xs[4], &ys[4]);
    frame_pt(sx, sy, ca, sa, -hl * 0.82f,  hw * 0.78f, &xs[5], &ys[5]);
    frame_pt(sx, sy, ca, sa,  hl * 0.58f,  hw, &xs[6], &ys[6]);
    poly_fill(xs, ys, 7, dark);
    frame_pt(sx, sy, ca, sa,  hl * 0.92f, 0.0f, &xs[0], &ys[0]);
    frame_pt(sx, sy, ca, sa,  hl * 0.54f, -hw * 0.72f, &xs[1], &ys[1]);
    frame_pt(sx, sy, ca, sa, -hl * 0.80f, -hw * 0.52f, &xs[2], &ys[2]);
    frame_pt(sx, sy, ca, sa, -hl * 0.94f, 0.0f, &xs[3], &ys[3]);
    frame_pt(sx, sy, ca, sa, -hl * 0.80f,  hw * 0.52f, &xs[4], &ys[4]);
    frame_pt(sx, sy, ca, sa,  hl * 0.54f,  hw * 0.72f, &xs[5], &ys[5]);
    poly_fill(xs, ys, 6, body);

    /* 座舱盖 */
    {
        float gx, gy;
        frame_pt(sx, sy, ca, sa, hl * 0.16f, 0.0f, &gx, &gy);
        fill_ellipse(gx, gy, hl * 0.20f, hw * 0.62f, RGB32(120, 190, 220));
        fill_ellipse(gx - ca * 2.0f, gy - sa * 2.0f, hl * 0.10f, hw * 0.34f, RGB32(210, 240, 250));
    }
    /* 机头螺旋桨：一圈模糊圆盘 + 两根飞速旋转的桨叶 */
    {
        float nx, ny, pa;
        int k;
        frame_pt(sx, sy, ca, sa, hl * 1.02f + 3.0f, 0.0f, &nx, &ny);
        fill_ellipse_blend(nx, ny, e->r * 0.82f, e->r * 0.82f, RGB32(220, 225, 235), 0.18f);
        pa = g_time * 46.0f + e->x * 0.05f;
        for (k = 0; k < 2; k++) {
            float a = pa + (float)k * PI_F * 0.5f;
            float dx = cosf(a) * e->r * 0.95f, dy = sinf(a) * e->r * 0.95f;
            line_f(nx - dx, ny - dy, nx + dx, ny + dy, RGB32(150, 156, 168));
        }
        fill_ellipse(nx, ny, 2.6f, 2.6f, RGB32(230, 230, 235));
    }

    /* 挨打闪白 */
    if (e->hurt > 0.0f) {
        float a = clampf(e->hurt / 0.12f, 0.0f, 1.0f) * 0.55f;
        fill_ellipse_blend(sx, sy, span * 0.95f, span * 0.62f, RGB32(255, 255, 255), a);
    }

    /* 血条 + 名字：敌机一直显示，玩家机受伤才显示 */
    if (e->maxHp > 0 && (e->team == 1 || e->hp < e->maxHp)) {
        float ratio = (float)e->hp / (float)e->maxHp;
        int w = 46;
        int bx = (int)sx - w / 2;
        int by = (int)sy - (int)e->r - 26;
        int nw = (int)strlen(ps->name) * 7;
        char lbl[40];
        fill_rect_blend(bx - 1, by - 1, w + 2, 7, RGB32(0, 0, 0), 0.55f);
        fill_rect(bx, by, (int)((float)w * clampf(ratio, 0.0f, 1.0f)), 4,
                  (e->team == 1) ? RGB32(255, 110, 90) : RGB32(120, 230, 140));
        fill_rect(bx + (int)((float)w * clampf(ratio, 0.0f, 1.0f)), by, 1, 4, RGB32(0, 0, 0));
        rect_outline(bx - 1, by - 1, w + 2, 6, RGB32(40, 44, 52));
        sprintf(lbl, "%s", ps->name);
        draw_text((int)sx - nw / 2, by - 15, lbl, (e->team == 1) ? RGB32(255, 150, 130) : COLOR_ACCENT, -1);
    }

    /* 陆战巡逻机正在俯冲攻击：外面套一圈一闪一闪的红色警戒光环，提醒玩家躲炸弹 */
    if (e->team == 1 && e->update == upd_plane_patrol && e->aiState == 1) {
        float pul = 0.5f + 0.5f * sinf(g_time * 12.0f);
        fill_ellipse_blend(sx, sy, e->r * 2.9f, e->r * 2.9f, RGB32(255, 70, 50), 0.10f + 0.12f * pul);
        draw_text((int)sx - 30, (int)sy + (int)e->r + 14, "ATTACK RUN", RGB32(255, 130, 100), -1);
    }
}

/* 冲击波 / 水波光环：只涂圆环那一圈像素，按寿命淡出 */
static void draw_rings(void)
{
    int i;
    for (i = 0; i < MAX_RINGS; i++) {
        Ring *g = &g_ring[i];
        float lifeR, r, a, w, cx, cy, ro, ri, ro2, ri2;
        int y, y0, y1;
        if (!g->active) continue;
        if (!in_view(g->x, g->y, 320.0f)) continue;
        lifeR = clampf(g->life / g->maxLife, 0.0f, 1.0f);
        r = lerpf(g->r0, g->r1, 1.0f - lifeR * lifeR);    /* 先快后慢地扩张 */
        a = lifeR * 0.85f;
        w = g->width * (0.45f + 0.55f * lifeR);
        cx = TO_SX(g->x) + g_shakeX;
        cy = TO_SY(g->y) + g_shakeY;
        ro = r + w * 0.5f;
        ri = r - w * 0.5f;
        if (ri < 0.0f) ri = 0.0f;
        ro2 = ro * ro;
        ri2 = ri * ri;
        y0 = (int)(cy - ro);
        y1 = (int)(cy + ro) + 1;
        if (y0 < 0) y0 = 0;
        if (y1 > WIN_H) y1 = WIN_H;
        for (y = y0; y < y1; y++) {
            float dy = (float)y + 0.5f - cy;
            float dyo = ro2 - dy * dy;
            float xo, xi = 0.0f;
            int xa, xb, x;
            if (dyo <= 0.0f) continue;
            xo = sqrtf(dyo);
            if (dy * dy < ri2) xi = sqrtf(ri2 - dy * dy);
            xa = (int)(cx - xo); xb = (int)(cx - xi);
            for (x = xa; x <= xb; x++) blend_px(x, y, g->color, a);
            xa = (int)(cx + xi); xb = (int)(cx + xo);
            for (x = xa; x <= xb; x++) blend_px(x, y, g->color, a);
        }
    }
}

/* 飘字：伤害数字 / 击杀加分，带阴影，快消失时闪一下 */
static void draw_floats(void)
{
    int i;
    for (i = 0; i < MAX_FLOATS; i++) {
        FloatText *f = &g_flt[i];
        float k, sx, sy;
        int w, font;
        if (!f->active || f->text[0] == '\0') continue;
        if (!in_view(f->x, f->y, 90.0f)) continue;
        k = clampf(f->life / f->maxLife, 0.0f, 1.0f);
        if (k < 0.30f && (((int)(g_time * 30.0f)) & 1)) continue;
        sx = TO_SX(f->x) + g_shakeX;
        sy = TO_SY(f->y) + g_shakeY;
        font = f->big ? 0 : -1;
        w = (int)strlen(f->text) * (f->big ? 10 : 7);
        draw_text((int)sx - w / 2 + 1, (int)sy + 1, f->text, RGB32(0, 0, 0), font);
        draw_text((int)sx - w / 2, (int)sy, f->text, f->color, font);
    }
}

static void draw_particles(void)
{
    int i;
    for (i = 0; i < MAX_PARTICLES; i++) {
        Particle *p = &g_par[i];
        float a;
        if (!p->active) continue;
        a = p->life / p->maxLife;
        if (!in_view(p->x, p->y, 30.0f)) continue;
        fill_ellipse_blend(TO_SX(p->x) + g_shakeX, TO_SY(p->y) + g_shakeY,
                           p->size * (0.4f + a * 0.6f), p->size * (0.4f + a * 0.6f),
                           p->color, a * 0.8f);
    }
}

/* ---------- 11.4 HUD ---------- */

static void hud_bar(int y, int h, float a)
{
    int iy, ix;
    if (y < 0) y = 0;
    if (y + h > WIN_H) h = WIN_H - y;
    for (iy = y; iy < y + h; iy++)
        for (ix = 0; ix < WIN_W; ix++)
            blend_px(ix, iy, RGB32(6, 8, 12), a);
}

static void draw_minimap(void)
{
    int mw = 214, mh = 148;
    int mx = WIN_W - mw - 18, my = 88;
    float s = minf((float)mw / g_level->worldW, (float)mh / g_level->worldH);
    int i;

    fill_rect_blend(mx - 5, my - 5, mw + 10, mh + 10, RGB32(8, 10, 14), 0.72f);
    fill_rect(mx, my, mw, mh, shade(g_level->floorCol, 1.25f));

    for (i = 0; i < g_wallCount; i++) {
        const Wall *w = &g_wall[i];
        int bx = mx + (int)(w->x * s), by = my + (int)(w->y * s);
        int bw = (int)(w->w * s), bh = (int)(w->h * s);
        unsigned c;
        if (bw < 1) bw = 1;
        if (bh < 1) bh = 1;
        switch (w->kind) {
        case K_BUILDING: c = RGB32(120, 126, 142); break;
        case K_TREE:     c = RGB32(44, 78, 48);    break;
        case K_ROCK:     c = RGB32(96, 100, 104);  break;
        case K_WATER:    c = RGB32(44, 92, 132);   break;
        default:         c = RGB32(140, 130, 96);  break;
        }
        fill_rect(bx, by, bw, bh, c);
    }

    /* 视野框 */
    fill_rect(mx + (int)(g_camX * s), my + (int)(g_camY * s),
              maxf(2.0f, WIN_W * s), 1, RGB32(240, 240, 240));
    fill_rect(mx + (int)(g_camX * s), my + (int)((g_camY + WIN_H) * s),
              maxf(2.0f, WIN_W * s), 1, RGB32(240, 240, 240));

    for (i = 0; i < MAX_ENTITIES; i++) {
        Entity *e = &g_ent[i];
        if (!e->active) continue;
        if (e->type == T_TANK) {
            int c = (int)e->x * (int)s, r = (int)e->y * (int)s;
            fill_rect(mx + c - 2, my + r - 2, 4, 4, e->color);
        } else if (e->type == T_PLAYER) {
            fill_rect(mx + (int)(e->x * s) - 3, my + (int)(e->y * s) - 3, 6, 6, e->color);
        } else if (e->type == T_PLANE) {
            fill_rect(mx + (int)(e->x * s) - 3, my + (int)(e->y * s) - 3, 6, 6,
                      (e->team == 1) ? RGB32(255, 96, 84) : RGB32(255, 240, 140));
        }
    }

    rect_outline(mx - 5, my - 5, mw + 10, mh + 10, RGB32(78, 88, 104));
    draw_text(mx - 2, my - 19, "RADAR", COLOR_DIM, -1);
}

/* 一个玩家的模块状态面板：5 个模块各一条耐久条
 * compact = 0：单人模式，宽条 + REPAIR x.xs
 * compact = 1：双人模式，紧凑版（每个玩家一块，并排放得下） */
static void draw_module_panel_at(const Entity *p, int x0, int y0, int compact)
{
    static const char *shortName[MOD_COUNT] = { "ENGINE", "TRACKS", "GUN", "TURRET", "AMMO" };
    int m;
    int step = compact ? 80 : 104;
    int bw   = compact ? 72 : 92;
    int bh   = compact ? 5 : 6;
    int by   = y0 + (compact ? 24 : 25);
    if (!p || !p->active) return;

    for (m = 0; m < MOD_COUNT; m++) {
        int x = x0 + m * step;
        float ratio = (p->modMax[m] > 0.0f) ? p->modHp[m] / p->modMax[m] : 0.0f;
        unsigned fill, txt;
        if (ratio <= 0.0f)     { fill = RGB32(255, 70, 70);  txt = RGB32(255, 120, 110); }
        else if (ratio < 0.5f) { fill = RGB32(255, 190, 80); txt = RGB32(255, 214, 120); }
        else                   { fill = RGB32(80, 200, 140); txt = COLOR_DIM; }
        if (p->modHurt[m] > 0.0f) fill = RGB32(255, 255, 255);

        draw_text(x, y0, compact ? shortName[m] : g_modNames[m], txt, -1);
        fill_rect(x, by, bw, bh, RGB32(24, 28, 36));
        fill_rect(x, by, (int)((float)bw * clampf(ratio, 0.0f, 1.0f)), bh, fill);
        rect_outline(x, by, bw, bh, RGB32(90, 100, 116));
        if (ratio <= 0.0f && p->repairT[m] > 0.0f) {
            char buf[24];
            if (compact) sprintf(buf, "FIX %.1fs", p->repairT[m]);
            else         sprintf(buf, "REPAIR %.1fs", p->repairT[m]);
            draw_text(x, by + bh + 3, buf, RGB32(255, 150, 110), -1);
        }
    }
}

/* ---------- 空战模式 HUD ---------- */
/* 4.7：HUD 资金显示。位置放在右上角小地图下面（那一块没人用，模块栏在 y=66 会撞字） */
static void hud_funds(void)
{
    char b[96];
    snprintf(b, sizeof(b), "FUNDS $%d", g_money);
    draw_text(WIN_W - 232, 248, b, RGB32(255, 214, 100), -1);
    if (g_matchEarn > 0) {
        snprintf(b, sizeof(b), "THIS MATCH +$%d", g_matchEarn);
        draw_text(WIN_W - 232, 266, b, RGB32(130, 240, 160), -1);
    }
}

/* 4.8：闯关关卡的目标进度，画在小地图下面、资金上面那一块空白 */
static void hud_campaign(void)
{
    const CampLevel *c;
    char b[96];
    float pul, bwp;
    int x0 = WIN_W - 196, y0 = 302, bw = 176;   /* 放在雷达下面，谁也不盖谁 */

    if (!g_camp || g_campLvIdx < 0 || g_campLvIdx >= CAMP_STAGES) return;
    c = &g_campLv[g_campLvIdx];

    snprintf(b, sizeof(b), "STAGE %d/%d", g_campLvIdx + 1, CAMP_STAGES);
    draw_text(x0, y0, b, RGB32(150, 235, 255), -1);
    draw_utf8_w(x0, y0 + 16, c->name, RGB32(210, 230, 245), -1);
    snprintf(b, sizeof(b), "TARGET %d / %d", g_campKills, c->quota);
    draw_text(x0, y0 + 34, b, RGB32(255, 214, 100), -1);

    pul = 0.5f + 0.5f * sinf((float)GetTickCount() * 0.003f);
    fill_rect(x0, y0 + 56, bw, 6, RGB32(26, 32, 42));
    bwp = (float)g_campKills / (float)(c->quota > 0 ? c->quota : 1);
    if (bwp > 1.0f) bwp = 1.0f;
    fill_rect(x0, y0 + 56, (int)(bw * bwp), 6, RGB32((int)(120 + 80 * pul), 220, 140));
    rect_outline(x0, y0 + 56, bw, 6, RGB32(70, 90, 100));

    /* 过关 / 失败大横幅 */
    if (g_campBanner > 0.0f) {
        unsigned col = (g_campStage == 1) ? RGB32(255, 220, 110) : RGB32(255, 120, 110);
        fill_rect_blend(0, WIN_H / 2 - 96, WIN_W, 96, RGB32(6, 10, 16), 0.72f);
        draw_text_c(WIN_W / 2, WIN_H / 2 - 86,
                    (g_campStage == 1) ? "STAGE CLEAR" : "STAGE FAILED", col, 1);
        if (g_campStage == 1)
            snprintf(b, sizeof(b), "BONUS +$%d   NEXT STAGE UNLOCKED", c->reward);
        else
            snprintf(b, sizeof(b), "DESTROYED %d / %d   -   CASH KEPT, PRESS R", g_campKills, c->quota);
        draw_text_c(WIN_W / 2, WIN_H / 2 - 40, b, RGB32(190, 215, 230), -1);
    }
}

/* 4.7：GAME OVER 面板上的结算信息（买坦克的入口也写在这里） */
static void hud_gameover(void)
{
    char b[128];
    snprintf(b, sizeof(b), "CASH EARNED $%d   TARGETS %d   FUNDS $%d", g_matchEarn, g_matchKills, g_money);
    draw_text(WIN_W / 2 - 210, WIN_H / 2 + 68, b, RGB32(255, 214, 100), 0);
    draw_text_w_c(WIN_W / 2, WIN_H / 2 + 96, L"按 B 打开车库买坦克（停一会儿也会自动打开）", RGB32(150, 220, 200), -1);
}

static void draw_hud_air(void)
{
    char buf[160];
    int i;
    Entity *p = (g_airPlayer && g_airPlayer->active) ? g_airPlayer : NULL;
    const PlaneSpec *ps = p ? &g_planes[p->spec] : &g_planes[g_planeSel];
    float hr = p ? (float)p->hp / (float)p->maxHp : 0.0f;

    hud_bar(0, 114, 0.55f);
    hud_bar(WIN_H - 40, 40, 0.55f);

    /* 飞机血量条 */
    fill_rect(20, 20, 262, 16, RGB32(26, 30, 40));
    fill_rect(21, 21, (int)(260.0f * clampf(hr, 0.0f, 1.0f)), 14,
              (hr > 0.5f) ? RGB32(90, 220, 140)
                          : (hr > 0.25f ? RGB32(250, 200, 90) : RGB32(255, 90, 90)));
    rect_outline(20, 20, 262, 16, COLOR_DIM);
    sprintf(buf, "%d/%d", p ? p->hp : 0, p ? p->maxHp : (int)ps->hp);
    draw_text(292, 18, buf, COLOR_TEXT, 0);

    sprintf(buf, "SCORE %d", g_score);
    draw_text(392, 18, buf, COLOR_TEXT, 0);
    sprintf(buf, "KILL %d", g_kills);
    draw_text(524, 18, buf, COLOR_DIM, 0);

    sprintf(buf, "MAP %d/%d  %s", g_levelIdx + 1, LEVEL_COUNT, g_level->name);
    draw_text(20, 42, buf, COLOR_ACCENT, 0);
    sprintf(buf, "PLANE %s (%d)  [1-6] SWITCH", ps->name, ps->year);
    draw_text(250, 42, buf, COLOR_TEXT, 0);
    draw_text(WIN_W - 316, 18, "A/D TURN  W/S SPD  Q BOMB  E RKT", COLOR_DIM, 0);
    sprintf(buf, "%d x %d", (int)g_level->worldW, (int)g_level->worldH);
    draw_text(WIN_W - 316, 42, buf, COLOR_DIM, -1);
    hud_funds();

    if (g_pNoticeT[0] > 0.0f && g_pNotice[0][0]) {
        int w = utf8_disp_w(g_pNotice[0]) * 8;   /* 4.8：中文公告也不再是乱码 */
        fill_rect_blend(WIN_W / 2 - w / 2 - 8, 120, w + 16, 20, RGB32(0, 0, 0), 0.45f);
        draw_utf8_w(WIN_W / 2 - w / 2, 123, g_pNotice[0], g_pNoticeCol[0], 0);
    }

    /* 6 架飞机名单（当前这架高亮） */
    {
        int y0 = WIN_H - 40 - 24 - PLANE_COUNT * 18;
        fill_rect_blend(12, y0 - 8, 330, PLANE_COUNT * 18 + 12, RGB32(8, 12, 18), 0.45f);
        for (i = 0; i < PLANE_COUNT; i++) {
            int sel = (p && p->spec == i) || (!p && g_planeSel == i);
            sprintf(buf, "%d %-8s %d   HP %d   SPD %.0f", i + 1, g_planes[i].name,
                    g_planes[i].year, (int)g_planes[i].hp, g_planes[i].speed);
            draw_text(20, y0 + i * 18, buf, sel ? COLOR_ACCENT : RGB32(140, 152, 170), -1);
        }
    }

    if (g_debug) {
        int planes = 0, en = 0, bul = 0, par = 0;
        for (i = 0; i < MAX_ENTITIES; i++) {
            if (!g_ent[i].active) continue;
            if (g_ent[i].type == T_PLANE) { planes++; if (g_ent[i].team == 1) en++; }
            else if (g_ent[i].type == T_BULLET) bul++;
        }
        for (i = 0; i < MAX_PARTICLES; i++) if (g_par[i].active) par++;
        sprintf(buf, "FPS %.1f  PLANE %d  ENEMY %d  BULLET %d  PARTICLE %d  CAM %.0f,%.0f",
                g_fps, planes, en, bul, par, g_camX, g_camY);
        draw_text(20, WIN_H - 30, buf, COLOR_ACCENT, -1);
    } else {
        sprintf(buf, "FPS %.1f  [TAB] map  [R] reset  [1-6] plane  [M] menu  [ESC] quit", g_fps);
        draw_text(20, WIN_H - 30, buf, COLOR_DIM, 0);
        /* 炸弹 / 火箭弹状态（有冷却时变灰显示剩余秒数） */
        if (p) {
            char wb[48];
            if (p->bombCd > 0.0f) snprintf(wb, sizeof(wb), "[Q] BOMB %.1fs", p->bombCd);
            else                  snprintf(wb, sizeof(wb), "[Q] BOMB READY");
            draw_text(608, WIN_H - 30, wb, (p->bombCd > 0.0f) ? COLOR_DIM : RGB32(255, 220, 120), 0);
            if (p->rocketCd > 0.0f) snprintf(wb, sizeof(wb), "[E] ROCKETS %.1fs", p->rocketCd);
            else                    snprintf(wb, sizeof(wb), "[E] ROCKETS READY");
            draw_text(760, WIN_H - 30, wb, (p->rocketCd > 0.0f) ? COLOR_DIM : RGB32(255, 220, 120), 0);
        }
    }

    /* 屏幕外的敌机：在屏幕边缘画一个红色箭头指向它，免得玩家到处找敌人 */
    for (i = 0; i < MAX_ENTITIES; i++) {
        Entity *e = &g_ent[i];
        float sx, sy, dx, dy;
        if (!e->active || e->type != T_PLANE || e->team != 1) continue;
        sx = TO_SX(e->x); sy = TO_SY(e->y);
        if (sx > 16.0f && sx < WIN_W - 16.0f && sy > 40.0f && sy < WIN_H - 60.0f) continue;
        dx = sx - WIN_W * 0.5f; dy = sy - WIN_H * 0.5f;
        {
            float l = lenf(dx, dy);
            if (l < 1.0f) l = 1.0f;
            dx /= l; dy /= l;
        }
        sx = clampf(sx, 22.0f, WIN_W - 22.0f);
        sy = clampf(sy, 46.0f, WIN_H - 64.0f);
        {
            float pul = 0.55f + 0.45f * sinf(g_time * 9.0f + (float)i);
            float xs[4], ys[4];
            xs[0] = sx + dx * 12.0f; ys[0] = sy + dy * 12.0f;
            xs[1] = sx - dy * 7.0f;  ys[1] = sy + dx * 7.0f;
            xs[2] = sx - dx * 5.0f;  ys[2] = sy - dy * 5.0f;
            xs[3] = sx + dy * 7.0f;  ys[3] = sy - dx * 7.0f;
            fill_ellipse_blend(sx, sy, 17.0f, 17.0f, RGB32(255, 70, 50), 0.22f * pul);
            poly_fill(xs, ys, 4, RGB32(255, 96, 80));
        }
    }

    draw_minimap();
    hud_campaign();   /* 4.8：放在小地图之后画，免得被雷达面板盖住 */

    if (g_state == 1) {
        fill_rect_blend(0, 0, WIN_W, WIN_H, RGB32(0, 0, 0), 0.62f);
        draw_text(WIN_W / 2 - 104, WIN_H / 2 - 60, "GAME OVER", RGB32(255, 90, 90), 1);
        sprintf(buf, "SCORE %d   KILL %d", g_score, g_kills);
        draw_text(WIN_W / 2 - 90, WIN_H / 2 + 6, buf, COLOR_TEXT, 0);
        draw_text(WIN_W / 2 - 250, WIN_H / 2 + 42,
                  "press R restart  /  M menu  /  TAB map  /  B garage  /  F11 fullscreen", COLOR_DIM, 0);
        hud_gameover();
    }
}

/* 4.8：切换高清倍率 / 全屏之后的顶部提示条（战场和菜单都画） */
static void hud_res_notice(void)
{
    int w;
    char txt[96];
    if (g_scaleNotice <= 0.0f || !g_scaleText[0]) return;
    snprintf(txt, sizeof(txt), "%s  -  %s", g_scaleText,
             g_fullscreen ? "FULLSCREEN" : "WINDOW");
    w = (int)strlen(txt) * 9 + 44;
    fill_rect_blend(WIN_W / 2 - w / 2, 20, w, 34, RGB32(10, 26, 34), 0.82f);
    rect_outline(WIN_W / 2 - w / 2, 20, w, 34, RGB32(150, 235, 255));
    draw_text_c(WIN_W / 2, 30, txt, RGB32(200, 248, 255), 0);
}

static void draw_hud(void)
{
    char buf[160];
    int i;
    Entity *p = (g_player && g_player->active) ? g_player : NULL;

    if (g_gameMode == GM_AIR) { draw_hud_air(); return; }

    hud_bar(0, 114, 0.55f);
    hud_bar(WIN_H - 40, 40, 0.55f);

    if (g_numPlayers >= 2) {
        /* ================= 双人 HUD：左右两套血条 + 模块面板 ================= */
        int k;
        for (k = 0; k < MAX_PLAYERS; k++) {
            Entity *pl = g_players[k];
            int alive = (pl && pl->active);
            int x0 = (k == 0) ? 20 : 440;
            int cx = (k == 0) ? 225 : 640;
            float hr = (g_pMaxHp[k] > 0) ? (float)g_pHp[k] / (float)g_pMaxHp[k] : 0.0f;
            unsigned pcol = (k == 0) ? COLOR_PLAYER : COLOR_PLAYER2;

            fill_rect(x0, 20, 120, 15, RGB32(26, 30, 40));
            fill_rect(x0 + 1, 21, (int)(118.0f * clampf(hr, 0.0f, 1.0f)), 13,
                      (hr > 0.5f) ? RGB32(90, 220, 140)
                                  : (hr > 0.25f ? RGB32(250, 200, 90) : RGB32(255, 90, 90)));
            rect_outline(x0, 20, 120, 15, pcol);

            sprintf(buf, "P%d %d/%d", k + 1, g_pHp[k], g_pMaxHp[k]);
            draw_text(x0 + 126, 19, buf, alive ? COLOR_TEXT : COLOR_DIM, 0);

            if (alive && pl) {
                int am = (g_pAmmo[k] >= 0 && g_pAmmo[k] < AMMO_COUNT) ? g_pAmmo[k] : AMMO_AP;
                sprintf(buf, "%s", g_specs[pl->spec].name);
                draw_text(x0 + 226, 19, buf, pcol, 0);
                sprintf(buf, "AMMO:%s", g_ammo[am].name);
                draw_text(x0 + 300, 19, buf, g_ammo[am].color, 0);
            } else {
                draw_text(x0 + 226, 19, "DOWN", RGB32(255, 110, 90), 0);
            }

            draw_module_panel_at(pl, x0, 60, 1);

            if (g_pNoticeT[k] > 0.0f && g_pNotice[k][0]) {
                int w = (int)strlen(g_pNotice[k]) * 6;
                fill_rect_blend(cx - w / 2 - 6, 120, w + 12, 18, RGB32(0, 0, 0), 0.45f);
                draw_text(cx - w / 2, 123, g_pNotice[k], g_pNoticeCol[k], -1);
            }
        }

        sprintf(buf, "SCORE %d", g_score);
        draw_text(892, 18, buf, COLOR_TEXT, 0);
        sprintf(buf, "KILL %d", g_kills);
        draw_text(1002, 18, buf, COLOR_DIM, 0);

        sprintf(buf, "MAP %d/%d  %s", g_levelIdx + 1, LEVEL_COUNT, g_level->name);
        draw_text(20, 42, buf, COLOR_ACCENT, 0);

        /* 4.5：AI 队友状态（双人局也照样带 2 个队友） */
        {
            char ab[120];
            int used = 0;
            ab[0] = '\0';
            for (i = 0; i < MAX_ALLIES; i++) {
                Entity *a = g_allies[i];
                if (a && a->active)
                    used += snprintf(ab + used, sizeof(ab) - (size_t)used, "ALLY%d %s %d/%d   ",
                                     i + 1, g_specs[a->spec].name, a->hp, a->maxHp);
                else if (a || g_allyDeadT[i] > 0.0f)
                    used += snprintf(ab + used, sizeof(ab) - (size_t)used, "ALLY%d DOWN %.0fs   ",
                                     i + 1, g_allyDeadT[i] > 0.0f ? g_allyDeadT[i] : 0.0f);
                else
                    used += snprintf(ab + used, sizeof(ab) - (size_t)used, "ALLY%d --   ", i + 1);
            }
            draw_text(20, 146, ab, RGB32(130, 200, 255), 0);
        }

        if (g_netMode == NET_HOST) {
            sprintf(buf, "ONLINE HOST  P1 YOU / P2 NET");
            draw_text(660, 42, buf, RGB32(120, 240, 160), 0);
        } else if (g_netMode == NET_CLIENT) {
            sprintf(buf, "ONLINE P2  PING %.0fms", g_netPing);
            draw_text(660, 42, buf, RGB32(120, 240, 160), 0);
        } else {
            draw_text(WIN_W - 300, 42, "P1 WASD+MOUSE  |  P2 ARROWS+ENTER", COLOR_DIM, 0);
        }
        hud_funds();

        if (g_debug) {
            int tanks = 0, bul = 0, par = 0;
            for (i = 0; i < MAX_ENTITIES; i++) {
                if (!g_ent[i].active) continue;
                if (g_ent[i].type == T_TANK && g_ent[i].team == 1) tanks++;
                else if (g_ent[i].type == T_BULLET) bul++;
            }
            for (i = 0; i < MAX_PARTICLES; i++) if (g_par[i].active) par++;
            sprintf(buf, "FPS %.1f  TANK %d/%d  BULLET %d  PARTICLE %d  WALL %d  TUFT %d  CAM %.0f,%.0f",
                    g_fps, tanks, g_enemyMax, bul, par, g_wallCount, g_tuftCount, g_camX, g_camY);
            draw_text(20, WIN_H - 30, buf, COLOR_ACCENT, -1);
        } else {
            if (g_netMode == NET_HOST)
                sprintf(buf, "FPS %.1f   ONLINE HOST   [TAB] map   [R] reset   [1-9/0/-] P1 vehicle   [X] ammo   [F] air support   [M] leave room   [F1] debug", g_fps);
            else if (g_netMode == NET_CLIENT)
                sprintf(buf, "FPS %.1f   ONLINE P2   [WASD] move   [MOUSE] aim/fire   [1-9/0/-] vehicle   [X] ammo   [R] restart   [M] leave   [F1] debug", g_fps);
            else
                sprintf(buf, "FPS %.1f   [TAB] map   [R] reset   [1-9/0/-] P1 vehicle   [X]/[.] ammo   [F] P1 air support   [M] menu   [F1] debug   [ESC] quit", g_fps);
            draw_text(20, WIN_H - 30, buf, COLOR_DIM, 0);
        }

        draw_minimap();
    hud_campaign();   /* 4.8：放在小地图之后画，免得被雷达面板盖住 */

        /* 准星（归 P1 鼠标用） */
        {
            int mx = g_mouseX, my = g_mouseY;
            line(mx - 11, my, mx - 4, my, COLOR_ACCENT);
            line(mx + 4, my, mx + 11, my, COLOR_ACCENT);
            line(mx, my - 11, mx, my - 4, COLOR_ACCENT);
            line(mx, my + 4, mx, my + 11, COLOR_ACCENT);
        }

        if (g_state == 1) {
            fill_rect_blend(0, 0, WIN_W, WIN_H, RGB32(0, 0, 0), 0.62f);
            draw_text(WIN_W / 2 - 104, WIN_H / 2 - 60, "GAME OVER", RGB32(255, 90, 90), 1);
            sprintf(buf, "SCORE %d   KILL %d", g_score, g_kills);
            draw_text(WIN_W / 2 - 90, WIN_H / 2 + 6, buf, COLOR_TEXT, 0);
            draw_text(WIN_W / 2 - 196, WIN_H / 2 + 42,
                      "press R to restart  /  M to menu  /  TAB to change map", COLOR_DIM, 0);
        }
        return;
    }

    /* ================= 单人 HUD ================= */

    /* 玩家血条 */
    fill_rect(20, 20, 262, 16, RGB32(26, 30, 40));
    {
        float hr = (g_pMaxHp[0] > 0) ? (float)g_pHp[0] / (float)g_pMaxHp[0] : 0.0f;
        fill_rect(21, 21, (int)(260.0f * clampf(hr, 0.0f, 1.0f)), 14,
                  (hr > 0.5f) ? RGB32(90, 220, 140)
                              : (hr > 0.25f ? RGB32(250, 200, 90) : RGB32(255, 90, 90)));
    }
    rect_outline(20, 20, 262, 16, COLOR_DIM);

    sprintf(buf, "%d/%d", g_pHp[0], g_pMaxHp[0]);
    draw_text(292, 18, buf, COLOR_TEXT, 0);

    if (g_pDeadT[0] > 0.0f) {
        sprintf(buf, "重生中 %.1f 秒（出战载具保留）", g_pDeadT[0]);
        draw_text(20, 62, buf, RGB32(255, 232, 130), 0);
    }

    sprintf(buf, "SCORE %d", g_score);
    draw_text(392, 18, buf, COLOR_TEXT, 0);

    sprintf(buf, "KILL %d", g_kills);
    draw_text(524, 18, buf, COLOR_DIM, 0);

    sprintf(buf, "MAP %d/%d  %s", g_levelIdx + 1, LEVEL_COUNT, g_level->name);
    draw_text(20, 42, buf, COLOR_ACCENT, 0);

    sprintf(buf, "TANK %s (%d/%d)  [1-%d] SWITCH",
            g_specs[p ? p->spec : PLAYER_SPEC].name, (p ? p->spec : PLAYER_SPEC) + 1,
            VEHICLE_COUNT, VEHICLE_COUNT);
    draw_text(250, 42, buf, COLOR_TEXT, 0);

    sprintf(buf, "%d x %d", (int)g_level->worldW, (int)g_level->worldH);
    draw_text(WIN_W - 316, 42, buf, COLOR_DIM, -1);

    draw_text(WIN_W - 316, 18, "WASD MOVE - MOUSE AIM - FIRE", COLOR_DIM, 0);
    hud_funds();

    /* 玩家 5 个模块的耐久面板 */
    draw_module_panel_at(p, 20, 60, 0);

    /* 空中支援状态面板（挪到模块面板下方，避免和右上角地图尺寸文字重叠） */
    {
        const PlaneSpec *aps = &g_planes[g_planeSel];
        int ax0 = 20, ay0 = 140;
        int flying = (g_airSupport && g_supPlane && g_supPlane->active);
        fill_rect_blend(ax0 - 6, ay0 - 22, 340, flying ? 62 : 50, RGB32(10, 14, 20), 0.45f);
        if (flying) {
            float phr = (float)g_supPlane->hp / (float)g_supPlane->maxHp;
            sprintf(buf, "AIR SUPPORT  %s (%d)  %d/%d", aps->name, aps->year,
                    g_supPlane->hp, g_supPlane->maxHp);
            draw_text(ax0, ay0 - 20, buf, COLOR_ACCENT, 0);
            fill_rect(ax0, ay0, 180, 10, RGB32(26, 30, 40));
            fill_rect(ax0 + 1, ay0 + 1, (int)(178.0f * clampf(phr, 0.0f, 1.0f)), 8,
                      (phr > 0.5f) ? RGB32(90, 220, 140) : RGB32(255, 110, 90));
            rect_outline(ax0, ay0, 180, 10, COLOR_DIM);
            draw_text(ax0 + 190, ay0 - 8, "[F] RETURN", RGB32(255, 214, 120), 0);
            draw_text(ax0, ay0 + 18, "[Q] BOMB  [E] ROCKETS  - hit ground targets!", RGB32(255, 220, 120), 0);
        } else {
            sprintf(buf, "[F] AIR SUPPORT: %s (%d)", aps->name, aps->year);
            draw_text(ax0, ay0 - 20, buf, COLOR_TEXT, 0);
            if (g_supCd > 0.0f) {
                sprintf(buf, "READY IN %.1fs", g_supCd);
                draw_text(ax0, ay0, buf, RGB32(255, 214, 120), 0);
            } else {
                draw_text(ax0, ay0, "READY - press F to take off", COLOR_ACCENT, 0);
            }
        }
    }

    /* 4.5：弹种 + AI 队友状态面板（放在空中支援面板下面） */
    {
        int ax0 = 20, ay0 = 232;
        int am = (g_pAmmo[0] >= 0 && g_pAmmo[0] < AMMO_COUNT) ? g_pAmmo[0] : AMMO_AP;
        fill_rect_blend(ax0 - 6, ay0 - 22, 404, 76, RGB32(10, 14, 20), 0.45f);
        sprintf(buf, "AMMO [X]: %s (%d/%d)  %s", g_ammo[am].name, am + 1, AMMO_COUNT, g_ammo[am].desc);
        draw_text(ax0, ay0 - 20, buf, g_ammo[am].color, 0);
        for (i = 0; i < MAX_ALLIES; i++) {
            Entity *a = g_allies[i];
            int yy = ay0 + (i == 0 ? 0 : 18);
            if (a && a->active) {
                sprintf(buf, "ALLY %d: %s  %d/%d", i + 1, g_specs[a->spec].name, a->hp, a->maxHp);
                draw_text(ax0, yy, buf, RGB32(130, 200, 255), 0);
            } else if (a || g_allyDeadT[i] > 0.0f) {
                sprintf(buf, "ALLY %d: DOWN - back in %.0fs", i + 1,
                        g_allyDeadT[i] > 0.0f ? g_allyDeadT[i] : 0.0f);
                draw_text(ax0, yy, buf, RGB32(255, 140, 120), 0);
            } else {
                sprintf(buf, "ALLY %d: --", i + 1);
                draw_text(ax0, yy, buf, COLOR_DIM, 0);
            }
        }
    }

    /* 玩家最近一条模块提示（比如 TRACKS DESTROYED!） */
    if (g_pNoticeT[0] > 0.0f && g_pNotice[0][0]) {
        int w = utf8_disp_w(g_pNotice[0]) * 8;   /* 4.8：中文公告也不再是乱码 */
        fill_rect_blend(WIN_W / 2 - w / 2 - 8, 120, w + 16, 20, RGB32(0, 0, 0), 0.45f);
        draw_utf8_w(WIN_W / 2 - w / 2, 123, g_pNotice[0], g_pNoticeCol[0], 0);
    }

    if (g_debug) {
        int tanks = 0, bul = 0, par = 0;
        for (i = 0; i < MAX_ENTITIES; i++) {
            if (!g_ent[i].active) continue;
            if (g_ent[i].type == T_TANK && g_ent[i].team == 1) tanks++;
            else if (g_ent[i].type == T_BULLET) bul++;
        }
        for (i = 0; i < MAX_PARTICLES; i++) if (g_par[i].active) par++;
        sprintf(buf, "FPS %.1f  TANK %d/%d  BULLET %d  PARTICLE %d  WALL %d  TUFT %d  CAM %.0f,%.0f",
                g_fps, tanks, g_enemyMax, bul, par, g_wallCount, g_tuftCount, g_camX, g_camY);
        draw_text(20, WIN_H - 30, buf, COLOR_ACCENT, -1);
        sprintf(buf, "FB %dx%d  scale x%d  logic %dx%d  present %dx%d",
                g_fbW, g_fbH, g_rsScale, WIN_W, WIN_H, g_rsW, g_rsH);
        draw_text(20, WIN_H - 14, buf, COLOR_DIM, -1);
    } else {
        sprintf(buf, "FPS %.1f   [TAB] map   [R] reset   [1-9/0/-] vehicle   [X] ammo   [F] air support   [F10] HD x%d   [F11] full   [M] menu   [F1] debug",
                g_fps, g_rsScale);
        draw_text(20, WIN_H - 30, buf, COLOR_DIM, 0);
    }

    draw_minimap();
    hud_campaign();   /* 4.8：放在小地图之后画，免得被雷达面板盖住 */

    /* 准星 */
    {
        int mx = g_mouseX, my = g_mouseY;
        line(mx - 11, my, mx - 4, my, COLOR_ACCENT);
        line(mx + 4, my, mx + 11, my, COLOR_ACCENT);
        line(mx, my - 11, mx, my - 4, COLOR_ACCENT);
        line(mx, my + 4, mx, my + 11, COLOR_ACCENT);
    }

    if (g_state == 1) {
        fill_rect_blend(0, 0, WIN_W, WIN_H, RGB32(0, 0, 0), 0.62f);
        draw_text(WIN_W / 2 - 104, WIN_H / 2 - 60, "GAME OVER", RGB32(255, 90, 90), 1);
        sprintf(buf, "SCORE %d   KILL %d", g_score, g_kills);
        draw_text(WIN_W / 2 - 90, WIN_H / 2 + 6, buf, COLOR_TEXT, 0);
        draw_text(WIN_W / 2 - 250, WIN_H / 2 + 42,
                  "press R restart  /  M menu  /  TAB map  /  B garage  /  F11 fullscreen", COLOR_DIM, 0);
        hud_gameover();
    }
}

static void render(void)
{
    int i;

    draw_ground();
    draw_walls();
    draw_wrecks();
    draw_rings();
    draw_particles();

    for (i = 0; i < MAX_ENTITIES; i++) {
        Entity *e = &g_ent[i];
        if (!e->active || e->type != T_TANK) continue;
        if (!in_view(e->x, e->y, 80.0f)) continue;
        /* 4.5：AI 队友用掺了亮蓝色的涂装，和敌人一眼区分 */
        {
            unsigned bcol = e->ally ? ally_body_col(g_specs[e->spec].body) : g_specs[e->spec].body;
            unsigned tcol = e->ally ? ally_trim_col(g_specs[e->spec].trim) : g_specs[e->spec].trim;
            draw_tank_body(e, &g_shape[e->spec], bcol, tcol, 1.0f);
        }
        draw_tank_hp(e, &g_shape[e->spec]);
        draw_tank_notice(e);
    }
    for (i = 0; i < MAX_ENTITIES; i++) {
        Entity *e = &g_ent[i];
        if (!e->active || e->type != T_BULLET) continue;
        draw_bullet(e);
    }
    /* 飞机：先画敌机，再画玩家机，保证自己那架在最上层 */
    for (i = 0; i < MAX_ENTITIES; i++) {
        Entity *e = &g_ent[i];
        if (!e->active || e->type != T_PLANE || e->team != 1) continue;
        if (!in_view(e->x, e->y, 160.0f)) continue;
        draw_plane(e);
    }
    for (i = 0; i < MAX_ENTITIES; i++) {
        Entity *e = &g_ent[i];
        if (!e->active || e->type != T_PLANE || e->team != 0) continue;
        if (!in_view(e->x, e->y, 160.0f)) continue;
        draw_plane(e);
    }
    for (i = 0; i < MAX_PLAYERS; i++) {
        Entity *pl = g_players[i];
        unsigned trim;
        if (!pl || !pl->active || pl->type != T_PLAYER) continue;
        trim = (i == 0) ? RGB32(16, 50, 76) : RGB32(86, 44, 14);
        draw_tank_body(pl, &g_shape[pl->spec], pl->color, trim, 1.0f);
        draw_tank_hp(pl, &g_shape[pl->spec]);
    }

    draw_floats();

    /* 残血警告：有活着的玩家血量低于 25% 时，屏幕四周泛红、随心跳一明一暗 */
    if (g_state == 0) {
        float worst = 1.0f;
        int k;
        for (k = 0; k < MAX_PLAYERS; k++) {
            Entity *pl = g_players[k];
            float hr;
            if (!pl || !pl->active || pl->type != T_PLAYER) continue;
            hr = (g_pMaxHp[k] > 0) ? (float)g_pHp[k] / (float)g_pMaxHp[k] : 1.0f;
            if (hr < worst) worst = hr;
        }
        if (g_airPlayer && g_airPlayer->active && g_airPlayer->maxHp > 0) {
            float hr = (float)g_airPlayer->hp / (float)g_airPlayer->maxHp;
            if (hr < worst) worst = hr;
        }
        if (g_airSupport && g_supPlane && g_supPlane->active && g_supPlane->maxHp > 0) {
            float hr = (float)g_supPlane->hp / (float)g_supPlane->maxHp;
            if (hr < 0.25f) {           /* 支援机残血也闪红框提示快没油了 */
                if (hr < worst) worst = hr;
            }
        }
        if (worst < 0.25f) {
            float pulse = 0.55f + 0.45f * sinf(g_time * 7.0f);
            float al = ((0.25f - worst) / 0.25f * 0.55f + 0.30f) * pulse * 0.55f;
            int t, layers = 10, th = 3;
            for (t = 0; t < layers; t++) {
                float aa = al * (1.0f - (float)t / (float)layers);
                int off = t * th;
                fill_rect_blend(off, 0, th, WIN_H, RGB32(255, 30, 30), aa);
                fill_rect_blend(WIN_W - off - th, 0, th, WIN_H, RGB32(255, 30, 30), aa);
                fill_rect_blend(0, off, WIN_W, th, RGB32(255, 30, 30), aa);
                fill_rect_blend(0, WIN_H - off - th, WIN_W, th, RGB32(255, 30, 30), aa);
            }
        }
    }

    if (g_flash > 0.0f) {
        int y;
        for (y = 0; y < WIN_H; y++)
            for (i = 0; i < WIN_W; i++)
                blend_px(i, y, RGB32(255, 255, 255), g_flash * 0.22f);
    }

    draw_hud();
    hud_res_notice();          /* 4.8：倍率 / 全屏切换提示（含空战模式） */

    /* 4.6 在线联机：对方掉线 / 离开时的红色提示条 */
    if (g_netPeerLost && g_netLostMsg[0]) {
        int w = (int)strlen(g_netLostMsg) * 8 + 48;
        fill_rect_blend(WIN_W / 2 - w / 2, 160, w, 44, RGB32(30, 6, 6), 0.84f);
        rect_outline(WIN_W / 2 - w / 2, 160, w, 44, RGB32(255, 90, 90));
        draw_text(WIN_W / 2 - (w - 48) / 2, 174, g_netLostMsg, RGB32(255, 196, 186), 0);
    }
}

/* ==================== 4.8 闯关模式（CAMPAIGN / 战役推进） ====================
 * 规则：一共 8 关，一关比一关硬（敌人血量、伤害、型号池递进）。每关要击毁指定数量
 *      的目标才算过关；场上一开始最多 2 辆敌车，打掉才补（沿用主模式的节奏）。
 *      过关发一笔奖金并解锁下一关，进度写进 progress.sav（第三行 "C <掩码>"）。
 *      打输了钱照样保留（击毁赏金 + 局末工资照发），按 R 重打本关。
 *      （关卡类型 g_campLv 表定义在第 9 节经济系统旁边，HUD / 选关都要用） */

static int camp_max_hp_pct(void)  /* 当前关卡的敌人血量倍率 */
{
    if (!g_camp || g_campLvIdx < 0 || g_campLvIdx >= CAMP_STAGES) return 100;
    return g_campLv[g_campLvIdx].hpMul;
}

static float camp_dmg_pct(void)   /* 当前关卡的敌人伤害倍率（小数） */
{
    if (!g_camp || g_campLvIdx < 0 || g_campLvIdx >= CAMP_STAGES) return 1.0f;
    return (float)g_campLv[g_campLvIdx].dmgMul / 100.0f;
}

/* 已通关几关（主菜单那行 "CAMPAIGN x/8 CLEARED" 用） */
static int camp_cleared_count(void)
{
    int i, n = 0;
    for (i = 0; i < CAMP_STAGES; i++) if ((g_campCleared >> i) & 1) n++;
    return n;
}

/* 第 lv 关能不能打：第一关永远能，其余要上一关通关 */
static int camp_unlocked(int lv)
{
    if (lv <= 0) return 1;
    if (lv >= CAMP_STAGES) return 0;
    return ((g_campCleared >> (lv - 1)) & 1) ? 1 : 0;
}

/* 打开选关界面 */
static void camp_open_select(void)
{
    int i;
    g_menu = MENU_CAMP;
    g_campSel = 0;
    for (i = 0; i < CAMP_STAGES; i++) {           /* 默认定位到第一关没通的 */
        if (!((g_campCleared >> i) & 1)) { g_campSel = i; break; }
        g_campSel = CAMP_STAGES - 1;
    }
}

/* 开始打第 lv 关 */
static void camp_start(int lv)
{
    const CampLevel *c;
    char buf[128];

    if (lv < 0 || lv >= CAMP_STAGES) lv = 0;
    if (lv > 0 && !((g_campCleared >> (lv - 1)) & 1)) lv = 0;   /* 没解锁就打第一关 */
    c = &g_campLv[lv];

    g_camp = 1;
    g_campLvIdx = lv;
    g_campKills = 0;
    g_campStage = 0;
    g_campBanner = 0.0f;
    g_gameMode = GM_TANK;
    g_netMode = NET_OFF;
    g_numPlayers = 1;
    g_menu = 0;
    g_menuSel = 0;
    g_levelIdx = c->map;
    g_allyEnabled = c->allies ? 1 : 0;   /* 关卡里带 2 个 AI 队友一起打 */
    reset_game();

    snprintf(buf, sizeof(buf), "STAGE %d/%d  %s  -  DESTROY %d TARGETS",
             lv + 1, CAMP_STAGES, c->name, c->quota);
    hud_notice(buf, RGB32(150, 235, 255), 3.2f);
}

/* 过关：发奖金、标记解锁、弹横幅，稍后自动开车库 */
static void camp_clear(void)
{
    const CampLevel *c = &g_campLv[g_campLvIdx];
    char buf[128];

    if (g_campStage != 0) return;
    g_campStage = 1;
    g_campBanner = 3.4f;
    g_campCleared |= (1 << g_campLvIdx);
    econ_add(c->reward);
    progress_save();

    snprintf(buf, sizeof(buf), "STAGE %d CLEAR  +$%d", g_campLvIdx + 1, c->reward);
    hud_notice(buf, RGB32(255, 220, 110), 3.4f);
    if (g_player) {
        snprintf(buf, sizeof(buf), "过关！奖金 +$%d", c->reward);
        module_notice(g_player, buf, RGB32(255, 220, 110));
    }
    g_shopDelay = 2.6f;               /* 局末同款：横幅过后自动进车库 */
    g_garReturn = 0;                  /* 车库关掉后回选关界面 */
}

/* 闯关中被打死：钱保留，可重打本关 */
static void camp_fail(void)
{
    if (g_campStage != 0) return;
    g_campStage = 2;
    g_campBanner = 3.2f;
    progress_save();
}

/* 击毁一个目标后调用（在赏金结算处挂钩） */
static void camp_on_kill(void)
{
    if (!g_camp || g_campStage != 0) return;
    g_campKills++;
    if (g_campKills >= g_campLv[g_campLvIdx].quota) camp_clear();
}

/* 闯关关卡里敌人只能出本关型号池中的车 */
static int camp_pick_spec(void)
{
    const CampLevel *c = &g_campLv[g_campLvIdx];
    int k = rand() % (c->poolN > 0 ? c->poolN : 1);
    if (c->pool[k] < 0 || c->pool[k] >= VEHICLE_COUNT) return 1;
    return c->pool[k];
}

static void camp_tick(float dt)
{
    if (g_campBanner > 0.0f) g_campBanner -= dt;
    if (g_camp && g_campStage == 0 && g_state == 1) camp_fail();
}

/* ---------- 4.8 选关界面（g_menu == MENU_CAMP） ---------- */
#define CS_BX    150
#define CS_BW    820
#define CS_Y0    172
#define CS_STEP  52

static void render_camp_select(void)
{
    int i;
    char b[128];
    float pul = 0.5f + 0.5f * sinf((float)GetTickCount() * 0.004f);

    menu_backdrop();
    rect_outline(120, 54, WIN_W - 240, WIN_H - 108, RGB32(110, 200, 240));
    rect_outline(126, 60, WIN_W - 252, WIN_H - 120, RGB32(40, 80, 110));

    draw_text_w_c(WIN_W / 2, 86, L"闯关模式  CAMPAIGN  ·  8 关一路打上去", RGB32(235, 244, 255), 1);
    draw_text_w(150, 118, L"每关要击毁规定数量的目标才算过；过关发奖金并解锁下一关，进度自动存档",
                COLOR_ACCENT, -1);
    snprintf(b, sizeof(b), "FUNDS $%d", g_money);
    draw_text(790, 112, b, RGB32(255, 220, 110), -1);
    snprintf(b, sizeof(b), "CLEARED %d / %d", camp_cleared_count(), CAMP_STAGES);
    draw_text(790, 132, b, RGB32(150, 235, 175), -1);

    for (i = 0; i < CAMP_STAGES; i++) {
        const CampLevel *c = &g_campLv[i];
        int y = CS_Y0 + i * CS_STEP;
        int lock = !camp_unlocked(i);
        int done = (g_campCleared >> i) & 1;
        unsigned edge = (g_campSel == i) ? RGB32(150, 235, 255) : RGB32(58, 68, 84);
        unsigned bgc  = (g_campSel == i) ? RGB32(24, 48, 66) : (lock ? RGB32(16, 18, 26) : RGB32(18, 24, 34));

        fill_rect(CS_BX, y, CS_BW, CS_STEP - 12, bgc);
        if (g_campSel == i) {
            fill_rect(CS_BX, y, 8, CS_STEP - 12, RGB32(150, 235, 255));
            rect_outline(CS_BX - 3, y - 3, CS_BW + 6, CS_STEP - 6,
                         RGB32((int)(60 + 90 * pul), 190, 220));
        }
        rect_outline(CS_BX, y, CS_BW, CS_STEP - 12, edge);

        snprintf(b, sizeof(b), "%d", i + 1);
        draw_text(CS_BX + 20, y + 8, b, lock ? RGB32(90, 100, 115) : RGB32(150, 235, 255), -1);
        draw_utf8_w(CS_BX + 46, y + 7, c->name,
                    lock ? RGB32(96, 106, 122) : (done ? RGB32(150, 235, 175) : COLOR_TEXT), 0);
        snprintf(b, sizeof(b), "MAP %d", c->map + 1);
        draw_text(CS_BX + 250, y + 9, b, COLOR_DIM, -1);
        snprintf(b, sizeof(b), "GOAL %d", c->quota);
        draw_text(CS_BX + 320, y + 9, b, RGB32(255, 200, 120), -1);
        snprintf(b, sizeof(b), "HP %d%%", c->hpMul);
        draw_text(CS_BX + 430, y + 9, b, RGB32(170, 190, 210), -1);
        snprintf(b, sizeof(b), "DMG %d%%", c->dmgMul);
        draw_text(CS_BX + 530, y + 9, b, RGB32(170, 190, 210), -1);
        snprintf(b, sizeof(b), "+$%d", c->reward);
        draw_text(CS_BX + 640, y + 9, b, RGB32(130, 240, 160), -1);
        if (done)      draw_text_w(CS_BX + 726, y + 8, L"已通关", RGB32(120, 235, 160), -1);
        else if (lock) draw_text_w(CS_BX + 726, y + 8, L"未解锁", RGB32(120, 110, 120), -1);
        else           draw_text_w(CS_BX + 726, y + 8, L"可挑战", RGB32(150, 235, 255), -1);
    }

    draw_text_w_c(WIN_W / 2, 596, L"W / S 或 ↑ / ↓ 选关      ENTER 或 鼠标点击 开始      1-8 直选      M / ESC 回主菜单", COLOR_DIM, -1);
    draw_text_w_c(WIN_W / 2, 622, L"关卡里场上仍然最多 2 辆敌车（打死才补），并带 2 个 AI 队友一起打",
                  RGB32(120, 150, 150), -1);
    hud_res_notice();
}

static void handle_camp_input(void)
{
    static int lastMX = -1, lastMY = -1;
    int hover = -1, moved = 0, i;

    if (g_campSel < 0 || g_campSel >= CAMP_STAGES) g_campSel = 0;
    if (key_pressed(VK_UP) || key_pressed('W'))    g_campSel = (g_campSel + CAMP_STAGES - 1) % CAMP_STAGES;
    if (key_pressed(VK_DOWN) || key_pressed('S'))  g_campSel = (g_campSel + 1) % CAMP_STAGES;
    for (i = 0; i < 9 && i < CAMP_STAGES; i++) if (key_pressed('1' + i)) g_campSel = i;

    if (g_mouseX >= CS_BX && g_mouseX <= CS_BX + CS_BW) {
        for (i = 0; i < CAMP_STAGES; i++) {
            int by = CS_Y0 + i * CS_STEP;
            if (g_mouseY >= by && g_mouseY <= by + CS_STEP - 12) hover = i;
        }
    }
    if (lastMX < 0) { lastMX = g_mouseX; lastMY = g_mouseY; }
    else if (g_mouseX != lastMX || g_mouseY != lastMY) {
        moved = 1; lastMX = g_mouseX; lastMY = g_mouseY;
    }
    if (moved && hover >= 0) g_campSel = hover;

    if (key_pressed(VK_RETURN) || key_pressed(VK_SPACE) || (mouse_pressed() && hover >= 0)) {
        int pick = (mouse_pressed() && hover >= 0) ? hover : g_campSel;
        if (!camp_unlocked(pick)) hud_notice("LOCKED - CLEAR THE PREVIOUS STAGE", RGB32(255, 150, 140), 2.0f);
        else camp_start(pick);
        return;
    }
    if (key_pressed('M') || key_pressed(VK_ESCAPE)) {
        g_menu = 1;
        g_menuSel = 4;
    }
}

/* ---------- 4.8 主菜单 ---------- */

/* 把 UTF-8 字符串转成宽字符画出来（在线界面 / 车库里动态拼接的中文提示用） */
static void draw_utf8_w(int x, int y, const char *s, unsigned col, int big)
{
    wchar_t wbuf[256];
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, wbuf, 255);
    if (n > 0) draw_text_w(x, y, wbuf, col, big);
}

static void draw_utf8_w_c(int cx, int y, const char *s, unsigned col, int big)
{
    wchar_t wbuf[256];
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, wbuf, 255);
    if (n > 0) draw_text_w_c(cx, y, wbuf, col, big);
}

/* 菜单通用的暗色背景（用当前地图地面压暗当底图） */
static void menu_backdrop(void)
{
    int x, y;
    draw_ground();
    for (y = 0; y < WIN_H; y++)
        for (x = 0; x < WIN_W; x++)
            blend_px(x, y, RGB32(8, 12, 18), 0.72f);
}

/* 菜单按钮（选中发光 + 左侧高亮条）；返回 sel 方便调用处写 */
static void menu_button(int x, int y, int w, int h, int sel, const wchar_t *label, float pul)
{
    unsigned edge = sel ? RGB32(110, 240, 215) : RGB32(70, 82, 100);
    unsigned bgc  = sel ? RGB32(26, 62, 70) : RGB32(20, 26, 36);
    fill_rect(x, y, w, h, bgc);
    if (sel) fill_rect(x, y, 10, h, RGB32(110, 240, 215));
    rect_outline(x, y, w, h, edge);
    if (sel) {
        int a = (int)(40.0f + 60.0f * pul);
        rect_outline(x - 3, y - 3, w + 6, h + 6, RGB32(a, 200, a + 60 > 255 ? 255 : a + 60));
    }
    draw_text_w(x + 34, y + (h - 24) / 2, label, sel ? RGB32(255, 255, 255) : COLOR_TEXT, 0);
}

/* ---------------- 4.9 匹配模式：战前选择 + 排队 ---------------- */

/* 出战车在已拥有的载具里前后循环 */
static void match_cycle_vehicle(int dir)
{
    int n = VEHICLE_COUNT, k;
    for (k = 0; k < n; k++) {
        g_matchVehSel = (g_matchVehSel + dir + n) % n;
        if (veh_owned(g_matchVehSel)) return;
    }
}

/* 开局：fallback=1 表示排队超时回落单机；否则按匹配规则抽队伍和规则 */
static void match_start_battle(int fallback)
{
    g_camp = 0; g_campStage = 0; g_campBanner = 0.0f;
    g_campLvIdx = 0; g_campKills = 0;
    g_matchActive = !fallback;
    g_gameMode = GM_TANK;
    g_numPlayers = 1;
    g_allyEnabled = 1;
    if (!fallback) {
        g_matchTeam = (rand() % 2) ? 3 : 5;          /* 随机 3v3 / 5v5 */
        g_matchRule = rand() % 2;                     /* 随机 歼灭 / 复活 */
        g_matchAllyCount = g_matchTeam - 1;
    }
    reset_game();
}

static void match_queue_update(float dt)
{
    if (!g_matchQueued) return;
    g_matchQueueT -= dt;
    g_matchFillT += dt;
    if (g_matchFillT >= MATCH_FAKE_SEC) { match_start_battle(0); return; }
    if (g_matchQueueT <= 0.0f) match_start_battle(1);   /* 超过 180 秒 -> 自动进单机 */
}

static void render_match(void)
{
    int k;
    static const wchar_t *rowLabel[4] = { L"地图", L"出战载具", L"战斗规则", L"队伍规模" };

    menu_backdrop();
    rect_outline(140, 60, WIN_W - 280, WIN_H - 104, RGB32(80, 220, 200));
    rect_outline(146, 66, WIN_W - 292, WIN_H - 116, RGB32(40, 92, 92));

    draw_text_w_c(WIN_W / 2, 92, L"匹配模式  MATCHMAKING", RGB32(235, 244, 255), 1);
    draw_text_c(WIN_W / 2, 132, "3v3 / 5v5  RANDOM  -  ANNIHILATION / RESPAWN  -  QUEUE TIMEOUT 180s -> SINGLE", COLOR_ACCENT, 0);

    for (k = 0; k < 4; k++) {
        int ry = 190 + k * 62;
        int sel = (g_matchRow == k);
        unsigned edge = sel ? RGB32(110, 240, 215) : RGB32(70, 82, 100);
        unsigned bgc  = sel ? RGB32(26, 62, 70) : RGB32(20, 26, 36);
        fill_rect(MENU_BX, ry, MENU_BW, 50, bgc);
        rect_outline(MENU_BX, ry, MENU_BW, 50, edge);
        draw_text_w(MENU_BX + 24, ry + 14, rowLabel[k], sel ? RGB32(255, 255, 255) : COLOR_TEXT, 0);

        if (k == 0) {
            draw_text(MENU_BX + 250, ry + 14, g_levels[g_matchMapSel].name, COLOR_TEXT, 0);
        } else if (k == 1) {
            char vbuf[80];
            snprintf(vbuf, sizeof(vbuf), "%s  %s", g_econ[g_matchVehSel].cn, g_specs[g_matchVehSel].name);
            draw_utf8_w(MENU_BX + 250, ry + 14, vbuf, COLOR_TEXT, 0);
        } else if (k == 2) {
            draw_text_w(MENU_BX + 250, ry + 14, L"随机：歼灭 / 复活", RGB32(190, 204, 222), 0);
        } else {
            draw_text_w(MENU_BX + 250, ry + 14, L"随机：3v3 / 5v5", RGB32(190, 204, 222), 0);
        }
    }

    if (g_matchQueued) {
        int remain = (int)ceilf(g_matchQueueT);
        draw_text_w_c(WIN_W / 2, 470, L"正在寻找对局…", RGB32(150, 235, 255), 1);
        {
            char qb[64];
            snprintf(qb, sizeof(qb), "排队剩余 %d 秒（超时自动进单机）", remain);
            draw_text_c(WIN_W / 2, 500, qb, RGB32(190, 204, 222), -1);
        }
        draw_text_w_c(WIN_W / 2, 560, L"无真人匹配服务器，本局由 AI 填满队友和对手", RGB32(120, 150, 150), -1);
    } else {
        draw_text_w_c(WIN_W / 2, 470, L"ENTER 开始匹配", RGB32(110, 240, 215), 1);
    }
    draw_text_w_c(WIN_W / 2, 610, L"W / S 选择行    A / D 切换    ENTER 匹配    ESC 返回", COLOR_DIM, -1);
    hud_res_notice();
}

static void handle_match_input(void)
{
    int maxRow = 4;
    if (key_pressed('W') || key_pressed(VK_UP))   g_matchRow = (g_matchRow + maxRow - 1) % maxRow;
    if (key_pressed('S') || key_pressed(VK_DOWN)) g_matchRow = (g_matchRow + 1) % maxRow;

    if (!g_matchQueued) {
        if (key_pressed('A') || key_pressed(VK_LEFT)) {
            if (g_matchRow == 0) g_matchMapSel = (g_matchMapSel + LEVEL_COUNT - 1) % LEVEL_COUNT;
            else if (g_matchRow == 1) match_cycle_vehicle(-1);
        }
        if (key_pressed('D') || key_pressed(VK_RIGHT)) {
            if (g_matchRow == 0) g_matchMapSel = (g_matchMapSel + 1) % LEVEL_COUNT;
            else if (g_matchRow == 1) match_cycle_vehicle(1);
        }
        if (key_pressed(VK_RETURN) || key_pressed(VK_SPACE)) {
            g_matchQueued = 1;
            g_matchQueueT = MATCH_QUEUE_SEC;
            g_matchFillT = 0.0f;
        }
    }
    if (key_pressed(VK_ESCAPE)) {
        g_matchQueued = 0;
        g_menu = 1;
        g_menuSel = 6;
    }
}

/* 主界面：中文标题 + 4 个大按钮（单机 / 双人 / 空战 / 在线联机） */
static void render_menu(void)
{
    int k;
    float pul = 0.5f + 0.5f * sinf((float)GetTickCount() * 0.004f);

    menu_backdrop();

    /* 装饰框 */
    rect_outline(140, 60, WIN_W - 280, WIN_H - 104, RGB32(80, 220, 200));
    rect_outline(146, 66, WIN_W - 292, WIN_H - 116, RGB32(40, 92, 92));

    /* 标题（中文走宽字符字体，不然 UTF-8 会乱码） */
    draw_text_w_c(WIN_W / 2, 92, L"嗯...我也不知道起什么名字好", RGB32(235, 244, 255), 1);
    draw_text_c(WIN_W / 2, 144, "MiniEngine 4.8  -  CAMPAIGN (8 STAGES) + 11 VEHICLES + HD FULLSCREEN (F10/F11)", COLOR_ACCENT, 0);

    /* 六个选项按钮：单机 / 双人 / 空战 / 在线联机 / 闯关 / 车库 */
    for (k = 0; k < MENU_ITEM_COUNT; k++) {
        int by = MENU_Y1 + k * MENU_STEP;
        const wchar_t *label = (k == 0) ? L"单机模式    SINGLE PLAYER"
                              : (k == 1 ? L"双人模式    TWO PLAYERS"
                              : (k == 2 ? L"空战模式    AIR COMBAT (6 WWII planes)"
                              : (k == 3 ? L"在线联机    ONLINE CO-OP (2 PCs, HOST / JOIN)"
                              : (k == 4 ? L"闯关模式    CAMPAIGN  -  8 STAGES"
                              : (k == 5 ? L"车库商店    GARAGE  -  BUY TANKS WITH CASH"
                                        : L"匹配模式    MATCHMAKING  3v3 / 5v5")))));
        menu_button(MENU_BX, by, MENU_BW, MENU_BH, g_menuSel == k, label, pul);
    }

    /* 当前选中项的说明 */
    {
        const wchar_t *cur;
        if (g_menuSel == 0)      cur = L"单机模式：一个人开坦克 + 2 个 AI 队友；X 切弹种（AP/HEAT/HE），斜着打会跳弹，节奏更慢。";
        else if (g_menuSel == 1) cur = L"双人模式：两个人一起打 AI，P1 蓝色中型坦克，P2 橙色步战车（P1 按 X、P2 按 . 切弹种）。";
        else if (g_menuSel == 2) cur = L"空战模式：6 架 1940 年代战机狗斗，按 1-6 换飞机，地上还有敌方防空车打你。";
        else if (g_menuSel == 3) cur = L"在线联机：两台电脑联机合作打 AI——一方创建房间当房主(P1)，另一方输入房主 IP 加入(P2)。";
        else if (g_menuSel == 4) cur = L"闯关模式：8 关一路打上去，每关要击毁规定数量的目标；过关发奖金并解锁下一关，进度自动存档。";
        else if (g_menuSel == 5) cur = L"车库商店：击毁敌人立刻进账，一局结束还发工资；钱可以买重型 / BMPT / CM25 / T-34 / 虎式 / 59 式。";
        else                     cur = L"匹配模式：进图前选地图和出战车，随机排 3v3 或 5v5，分歼灭（死不重生）和复活；排队 180 秒没匹配上自动进单机。";
        draw_text_w_c(WIN_W / 2, 566, cur, RGB32(190, 204, 222), -1);
    }

    /* 资金 + 已解锁数量（4.7 经济系统） */
    {
        char funds[128];
        int i, owned = 0;
        for (i = 0; i < VEHICLE_COUNT; i++) if (veh_owned(i)) owned++;
        snprintf(funds, sizeof(funds), "FUNDS $%d   VEHICLES %d / %d   CAMPAIGN %d / %d CLEARED",
                 g_money, owned, VEHICLE_COUNT, camp_cleared_count(), CAMP_STAGES);
        draw_text_c(WIN_W / 2, 590, funds, RGB32(255, 220, 110), -1);
    }

    draw_text_w_c(WIN_W / 2, 610, L"W / S 或 ↑ / ↓ 选择      ENTER 或 鼠标左键 开始      1-7 直选      ESC 退出", COLOR_DIM, -1);
    draw_text_w_c(WIN_W / 2, 628, L"游戏中：M 主界面  B 车库  F11 全屏  F10 高清倍率；换车键 1-9 / 0(虎式) / -(59式)", RGB32(120, 150, 150), -1);
    hud_res_notice();
}

/* ---------- 11.5.1 在线联机：子菜单（创建房间 / 加入房间 / 返回） ---------- */
static void render_online_menu(void)
{
    int k;
    float pul = 0.5f + 0.5f * sinf((float)GetTickCount() * 0.004f);

    menu_backdrop();
    rect_outline(140, 60, WIN_W - 280, WIN_H - 122, RGB32(80, 220, 200));
    rect_outline(146, 66, WIN_W - 292, WIN_H - 134, RGB32(40, 92, 92));

    draw_text_w_c(WIN_W / 2, 100, L"在线联机    ONLINE CO-OP", RGB32(235, 244, 255), 1);
    draw_text_c(WIN_W / 2, 162, "UDP 47615  -  HOST (this PC = P1)  /  JOIN (friend's PC = P2, WASD + MOUSE)", COLOR_ACCENT, 0);

    for (k = 0; k < 3; k++) {
        int by = OM_Y1 + k * 82;
        const wchar_t *label = (k == 0) ? L"创建房间    HOST  （我当房主 = 蓝色 P1）"
                              : (k == 1 ? L"加入房间    JOIN  （输入房主 IP = 橙色 P2）"
                                        : L"返回主菜单  BACK");
        menu_button(OM_BX, by, OM_BW, OM_BH, g_onlineSel == k, label, pul);
    }

    {
        const wchar_t *cur = (g_onlineSel == 0)
            ? L"创建房间：这台电脑当房主（蓝色 P1），把界面显示的 IP 告诉队友，队友加入后一起打 AI。"
            : (g_onlineSel == 1
                ? L"加入房间：输入房主 IP 回车连接；你是橙色 P2（WASD 移动 + 鼠标瞄准开火，X 切弹种，1-9/0/- 换车）。"
                : L"返回主菜单。");
        draw_text_w_c(WIN_W / 2, 548, cur, RGB32(190, 204, 222), -1);
    }
    if (g_netHostErr[0]) draw_utf8_w_c(WIN_W / 2, 578, g_netHostErr, RGB32(255, 120, 110), -1);
    draw_text_w_c(WIN_W / 2, 612, L"W / S 或 ↑ / ↓ 选择      ENTER 或 鼠标左键 确认      1 / 2 直选      ESC 返回", COLOR_DIM, -1);
}

static void choose_online_option(int sel)
{
    if (sel == 0) {
        net_host_begin();                     /* 成功会自己跳到 g_menu = 3（大厅） */
    } else if (sel == 1) {
        net_join_enter();                     /* 会跳到 g_menu = 4（输入 IP） */
    } else {
        g_menu = 1;
        g_menuSel = 3;
    }
}

static void handle_online_menu_input(void)
{
    static int lastMX = -1, lastMY = -1;
    int hover = -1, moved = 0;
    int k;

    if (key_pressed(VK_ESCAPE)) { g_menu = 1; g_menuSel = 3; return; }
    if (g_onlineSel < 0 || g_onlineSel > 2) g_onlineSel = 0;
    if (key_pressed('W') || key_pressed(VK_UP))   g_onlineSel = (g_onlineSel + 2) % 3;
    if (key_pressed('S') || key_pressed(VK_DOWN)) g_onlineSel = (g_onlineSel + 1) % 3;

    if (g_mouseX >= OM_BX && g_mouseX <= OM_BX + OM_BW) {
        for (k = 0; k < 3; k++) {
            int by = OM_Y1 + k * 82;
            if (g_mouseY >= by && g_mouseY <= by + OM_BH) hover = k;
        }
    }
    if (lastMX < 0) {
        lastMX = g_mouseX; lastMY = g_mouseY;
    } else if (g_mouseX != lastMX || g_mouseY != lastMY) {
        moved = 1;
        lastMX = g_mouseX; lastMY = g_mouseY;
    }
    if (moved && hover >= 0) g_onlineSel = hover;

    {
        int clickOk = mouse_pressed() && hover >= 0;
        if (key_pressed(VK_RETURN) || key_pressed(VK_SPACE) || clickOk ||
            key_pressed('1') || key_pressed('2')) {
            int sel = g_onlineSel;
            if (key_pressed('1')) sel = 0;
            if (key_pressed('2')) sel = 1;
            if (clickOk) sel = hover;
            choose_online_option(sel);
        }
    }
}

/* ---------- 11.5.2 在线联机：建房大厅（等待队友加入） ---------- */
static void render_host_wait(void)
{
    char ips[6][32];
    int n, i;
    float t = (float)GetTickCount() * 0.004f;
    int dots = ((int)(t * 1.6f)) % 4;

    menu_backdrop();
    rect_outline(140, 60, WIN_W - 280, WIN_H - 122, RGB32(80, 220, 200));
    rect_outline(146, 66, WIN_W - 292, WIN_H - 134, RGB32(40, 92, 92));

    draw_text_w_c(WIN_W / 2, 96, L"房间已创建 · 等待队友加入", RGB32(235, 244, 255), 1);
    draw_text_c(WIN_W / 2, 158, "ROOM OPEN  -  MiniEngine 4.8 Online Co-op  -  UDP port 47615", COLOR_ACCENT, 0);

    draw_text_w(WIN_W / 2 - 400, 214, L"你的 IP 地址（把这个告诉队友）：", RGB32(190, 204, 222), -1);
    n = net_local_ips(ips, 6);
    if (n <= 0) {
        draw_text(WIN_W / 2 - 380, 244, "127.0.0.1  (no LAN/WiFi detected, use 127.0.0.1 on this PC)", RGB32(255, 214, 120), 0);
    } else {
        for (i = 0; i < n && i < 3; i++) {
            char line[128];
            snprintf(line, sizeof(line), "%.31s : 47615", ips[i]);
            draw_text(WIN_W / 2 - 360 + i * 230, 244, line, RGB32(255, 232, 130), 0);
        }
    }

    draw_text_w(WIN_W / 2 - 400, 310, L"队友怎么加入：", RGB32(190, 204, 222), -1);
    draw_text_w(WIN_W / 2 - 380, 340, L"1. 在另一台电脑打开游戏 → 在线联机 → 加入房间", COLOR_TEXT, -1);
    draw_text_w(WIN_W / 2 - 380, 366, L"2. 输入上面任意一个 IP 按回车（同一 WiFi 下按 TAB 会自动填入）", COLOR_TEXT, -1);
    draw_text_w(WIN_W / 2 - 380, 392, L"3. 你是蓝色 P1（房主）；队友加入后是橙色 P2 步战车，两人一起打 AI", COLOR_TEXT, -1);

    /* 等待文字后面的省略号一帧一帧变长 */
    {
        const wchar_t *waiting = (dots == 0) ? L"等待玩家加入"
                               : (dots == 1 ? L"等待玩家加入."
                               : (dots == 2 ? L"等待玩家加入.."
                                            : L"等待玩家加入..."));
        draw_text_w_c(WIN_W / 2, 460, waiting, RGB32(110, 240, 215), 1);
    }
    draw_text_w_c(WIN_W / 2, 560, L"提示：如果队友连不上，请在弹出的 Windows 防火墙窗口里点“允许访问”", RGB32(160, 176, 196), -1);
    draw_text_w_c(WIN_W / 2, 610, L"ESC 取消房间并返回", COLOR_DIM, -1);
}

/* ---------- 11.5.3 在线联机：加入房间（输入 IP） ---------- */
static void render_join_screen(void)
{
    int bx = WIN_W / 2 - 230, by = 246;
    int blink = ((int)(GetTickCount() / 450)) & 1;
    float pul = 0.5f + 0.5f * sinf((float)GetTickCount() * 0.004f);

    menu_backdrop();
    rect_outline(140, 60, WIN_W - 280, WIN_H - 122, RGB32(80, 220, 200));
    rect_outline(146, 66, WIN_W - 292, WIN_H - 134, RGB32(40, 92, 92));

    draw_text_w_c(WIN_W / 2, 96, L"加入房间    JOIN A ROOM", RGB32(235, 244, 255), 1);
    draw_text_c(WIN_W / 2, 158, "MiniEngine 4.8 Online Co-op  -  you will be P2 (orange IFV, WASD + MOUSE)", COLOR_ACCENT, 0);

    draw_text_w(bx, by - 32, L"房主 IP 地址（直接用键盘输入，退格删除）：", RGB32(190, 204, 222), -1);

    fill_rect(bx, by, 460, 56, RGB32(14, 20, 28));
    rect_outline(bx, by, 460, 56, RGB32(110, 240, 215));
    if ((pul > 0.4f)) rect_outline(bx - 3, by - 3, 466, 62, RGB32(50, 110, 110));
    {
        int tw = (int)strlen(g_netIpBuf) * 10;
        draw_text(bx + 16, by + 14, g_netIpBuf, RGB32(255, 255, 255), 0);
        if (blink && g_netJoinState != 1) fill_rect(bx + 18 + tw, by + 14, 3, 26, RGB32(110, 240, 215));
    }
    draw_text_w(bx, by + 66, L"例如 192.168.1.5（房主大厅里显示的 IP）", RGB32(130, 148, 168), -1);

    if (g_netDiscOk) {
        char line[96];
        snprintf(line, sizeof(line), "LAN ROOM FOUND: %s : 47615%s   -   press TAB to use it",
                 g_netDiscIp, g_netDiscInGame ? "  (in game)" : "");
        draw_text_c(WIN_W / 2, 380, line, RGB32(255, 232, 130), 0);
    } else {
        draw_text_w_c(WIN_W / 2, 380, L"同一 WiFi 下会自动发现局域网房间（没发现就手动输入 IP）", RGB32(130, 148, 168), -1);
    }

    if (g_netJoinMsg[0]) {
        unsigned mc = (g_netJoinState == 2) ? RGB32(255, 120, 110) : RGB32(110, 240, 215);
        draw_utf8_w_c(WIN_W / 2, 430, g_netJoinMsg, mc, 0);
    } else {
        draw_text_w_c(WIN_W / 2, 430, L"输入房主 IP 后按 ENTER 连接", RGB32(190, 204, 222), 0);
    }

    if (g_frCount > 0) {
        int i;
        draw_text_w(bx, 456, L"好友列表（↑↓选择，回车填入）：", RGB32(190, 204, 222), -1);
        for (i = 0; i < g_frCount && i < 5; i++) {
            int ry = 482 + i * 22;
            int sel = (i == g_frSel);
            char row[96];
            snprintf(row, sizeof(row), "%.31s   %.39s", g_frName[i], g_frIp[i]);
            if (sel) fill_rect(bx - 4, ry - 5, 468, 22, RGB32(30, 60, 66));
            draw_utf8_w(bx + 10, ry, row, sel ? RGB32(255, 255, 255) : RGB32(160, 178, 198), 0);
        }
    }

    draw_text_w_c(WIN_W / 2, 560, L"ENTER 连接/填好友 IP      ↑↓ 选好友      F 把当前 IP 存为好友      TAB 填入发现的房间      ESC 返回", COLOR_DIM, -1);
    draw_text_w_c(WIN_W / 2, 590, L"你是橙色 P2：WASD 移动 + 鼠标瞄准开火，X 切弹种，1-9/0/- 换车，R 申请重开，M 退出联机", RGB32(150, 170, 190), -1);
    draw_text_w_c(WIN_W / 2, 616, L"外网联机：房主要把 UDP 47615 端口映射到他的电脑；好友只存在本机 friends.txt", RGB32(150, 170, 190), -1);
}

/* =========================== 12. 帧驱动 ================================== */

/* =========================== 12. 帧驱动 ================================== */

/* ---------- 11.6 车库 / 商店（4.7 新增：击毁赚钱 → 局末买坦克） ---------- */

/* 打开车库。fromMatch=1 表示是中途开的（关车库要回到这局），0 = 主菜单 / 局末 */
static void garage_open(int fromMatch)
{
    g_garReturn = fromMatch ? 1 : 0;
    g_garSel = 0;
    g_shopDelay = -1.0f;
    g_netTyping = 0;
    g_menu = 5;
}

static void render_shop(void)
{
    int i, first, last;
    char money[48], earn[48], hd[48];
    float pul = 0.5f + 0.5f * sinf((float)GetTickCount() * 0.004f);

    if (g_garPage < 0) g_garPage = 0;
    if (g_garPage >= garage_pages()) g_garPage = garage_pages() - 1;

    menu_backdrop();
    rect_outline(90, 54, WIN_W - 180, WIN_H - 108, RGB32(80, 220, 200));
    rect_outline(96, 60, WIN_W - 192, WIN_H - 120, RGB32(40, 92, 92));

    if (g_unlockAll)
        draw_text_w_c(WIN_W / 2, 76, L"车库  GARAGE  ·  本机已全解锁（11/11）", RGB32(150, 245, 190), 1);
    else
        draw_text_w_c(WIN_W / 2, 76, L"车库  GARAGE  ·  用钱买坦克", RGB32(235, 244, 255), 1);
    draw_text(120, 138, g_unlockAll
              ? "ALL VEHICLES UNLOCKED BY unlock_all.txt (LOCAL BUILD ONLY)"
              : "KILL ENEMIES = CASH  -  MATCH END = WAGE  -  BUY VEHICLES HERE",
              g_unlockAll ? RGB32(150, 245, 190) : COLOR_ACCENT, 0);

    /* 右上角：当前资金 + 本局收益（放在表头上面，别和表头挤一行） */
    snprintf(money, sizeof(money), "$ %d", g_money);
    draw_text(WIN_W - 300, 86, "FUNDS", COLOR_DIM, -1);
    draw_text(WIN_W - 300, 102, money, RGB32(255, 220, 110), 1);
    snprintf(earn, sizeof(earn), "this match +$%d", g_matchEarn);
    draw_text(WIN_W - 300, 140, earn, RGB32(130, 240, 160), -1);

    /* 表头（中文一律走宽字符，draw_text 是 ASCII 字体会乱码） */
    draw_text_w(120, GAR_ROW0 - 24, L"载具", RGB32(150, 170, 190), -1);
    draw_text_w(430, GAR_ROW0 - 24, L"血量 / 速度 / 单发 / 装填", RGB32(150, 170, 190), -1);
    draw_text_w(700, GAR_ROW0 - 24, L"击毁赏金", RGB32(150, 170, 190), -1);
    draw_text_w(855, GAR_ROW0 - 24, L"价格 / 状态", RGB32(150, 170, 190), -1);
    snprintf(hd, sizeof(hd), "%d 辆载具  -  第 %d / %d 页", VEHICLE_COUNT, g_garPage + 1, garage_pages());
    draw_utf8_w(GAR_BX, 158, hd, COLOR_ACCENT, 0);

    first = g_garPage * GAR_PAGE_ROWS;
    last  = first + GAR_PAGE_ROWS;
    if (last > VEHICLE_COUNT) last = VEHICLE_COUNT;

    for (i = first; i < last; i++) {
        int y = GAR_ROW0 + (i - first) * GAR_STEP;
        int owned = veh_owned(i);
        int afford = (g_money >= g_econ[i].price);
        unsigned edge = (g_garSel == i) ? RGB32(110, 240, 215) : RGB32(58, 68, 84);
        unsigned bgc  = (g_garSel == i) ? RGB32(24, 58, 66) : RGB32(18, 24, 34);
        char stat[96];

        fill_rect(GAR_BX, y, GAR_BW, GAR_STEP - 12, bgc);
        if (g_garSel == i) {
            fill_rect(GAR_BX, y, 8, GAR_STEP - 12, RGB32(110, 240, 215));
            rect_outline(GAR_BX - 3, y - 3, GAR_BW + 6, GAR_STEP - 6, RGB32((int)(60 + 90 * pul), 200, 170));
        }
        rect_outline(GAR_BX, y, GAR_BW, GAR_STEP - 12, edge);

        /* 名字：编号 + 中文 + 英文 */
        {
            char nm[64];
            snprintf(nm, sizeof(nm), "%d) %s  %s", i + 1, g_econ[i].cn, g_specs[i].name);
            draw_utf8_w(GAR_BX + 22, y + 10, nm, owned ? COLOR_TEXT : RGB32(170, 180, 200), 0);
        }
        if (i >= 8) draw_utf8_w(GAR_BX + 22, y + 32, "4.8 经典坦克", RGB32(150, 200, 230), -1);
        snprintf(stat, sizeof(stat), "%d / %d / %d / %.2fs",
                 (int)g_playerSpecs[i].hp, (int)g_playerSpecs[i].speed,
                 (int)g_playerSpecs[i].damage, g_playerSpecs[i].fireCd);
        draw_text(430, y + 16, stat, COLOR_DIM, 0);
        snprintf(stat, sizeof(stat), "+$%d", g_econ[i].bounty);
        draw_text(700, y + 16, stat, RGB32(130, 240, 160), 0);

        if (owned) {
            draw_text_w(855, y + 16, L"已拥有", RGB32(120, 235, 160), 0);
        } else {
            char pr[48];
            snprintf(pr, sizeof(pr), "$%d", g_econ[i].price);
            draw_text(855, y + 16, pr, afford ? RGB32(255, 220, 110) : RGB32(255, 110, 100), 0);
            if (!afford) {
                snprintf(pr, sizeof(pr), "还差$%d", g_econ[i].price - g_money);
                draw_utf8_w(955, y + 18, pr, RGB32(255, 150, 140), -1);
            } else {
                draw_text_w(955, y + 18, L"可购买", RGB32(110, 240, 215), -1);
            }
        }
    }

    /* 翻页指示 */
    if (garage_pages() > 1) {
        snprintf(hd, sizeof(hd), "<  %d / %d  >", g_garPage + 1, garage_pages());
        draw_text(WIN_W / 2 - 34, 582, hd, RGB32(160, 190, 210), 0);
    }

    /* 提示行 */
    if (g_garMsg[0]) draw_utf8_w_c(WIN_W / 2, 594, g_garMsg, RGB32(255, 232, 140), -1);
    else if (g_lastPayout > 0) {
        char pb[64];
        snprintf(pb, sizeof(pb), "上一局结算工资 +$%d（击毁 %d 个目标）", g_lastPayout, g_matchKills);
        draw_utf8_w_c(WIN_W / 2, 594, pb, RGB32(130, 240, 160), -1);
    } else {
        draw_text_w_c(WIN_W / 2, 594, L"打一辆敌人立刻进账；一局结束再发一笔工资（出场费 + 每杀追加 + 存活时间）",
                      RGB32(170, 190, 210), -1);
    }
    draw_text_w_c(WIN_W / 2, 612, L"W / S 或 ↑ / ↓ 选择      ← / → 翻页      ENTER 购买      B 关闭车库      M / ESC 回主菜单", COLOR_DIM, -1);
    draw_text_w_c(WIN_W / 2, 628,
                  (g_garReturn && g_state == 0)
                      ? L"买好之后按对应数字键（1-9 / 0 / -）直接上车（战场已暂停，B 继续打）"
                      : L"钱不够就多打几局：轻型 / 中型 / 步战车是出厂自带，不用买",
                  RGB32(120, 150, 150), -1);
}

/* 车库输入：↑/↓ 选，ENTER 买，B 关闭，M/ESC 回主菜单，鼠标点行 = 选中 + 买 */
static void handle_shop_input(void)
{
    static int lastMX = -1, lastMY = -1;
    int hover = -1, moved = 0, k;

    if (g_garSel < 0 || g_garSel >= VEHICLE_COUNT) g_garSel = 0;
    if (key_pressed(VK_UP) || key_pressed('W'))   g_garSel = (g_garSel + VEHICLE_COUNT - 1) % VEHICLE_COUNT;
    if (key_pressed(VK_DOWN) || key_pressed('S')) g_garSel = (g_garSel + 1) % VEHICLE_COUNT;
    {
        int vs = vehicle_key_spec();          /* 4.8：1-9 / 0 / - 直选第几辆 */
        if (vs >= 0) g_garSel = vs;
    }

    /* 4.8：← / →（或 A / D）翻页；页码始终跟着选中行走 */
    if (key_pressed(VK_LEFT) || key_pressed('A')) {
        g_garPage = (g_garPage + garage_pages() - 1) % garage_pages();
        g_garSel = g_garPage * GAR_PAGE_ROWS;
    }
    if (key_pressed(VK_RIGHT) || key_pressed('D')) {
        g_garPage = (g_garPage + 1) % garage_pages();
        g_garSel = g_garPage * GAR_PAGE_ROWS;
        if (g_garSel >= VEHICLE_COUNT) g_garSel = VEHICLE_COUNT - 1;
    }
    g_garPage = g_garSel / GAR_PAGE_ROWS;

    if (g_mouseX >= GAR_BX && g_mouseX <= GAR_BX + GAR_BW) {
        int first = g_garPage * GAR_PAGE_ROWS;
        int last  = first + GAR_PAGE_ROWS;
        if (last > VEHICLE_COUNT) last = VEHICLE_COUNT;
        for (k = first; k < last; k++) {
            int by = GAR_ROW0 + (k - first) * GAR_STEP;
            if (g_mouseY >= by && g_mouseY <= by + GAR_STEP - 6) hover = k;
        }
    }
    if (lastMX < 0) { lastMX = g_mouseX; lastMY = g_mouseY; }
    else if (g_mouseX != lastMX || g_mouseY != lastMY) {
        moved = 1; lastMX = g_mouseX; lastMY = g_mouseY;
    }
    if (moved && hover >= 0) g_garSel = hover;

    if (key_pressed(VK_RETURN) || key_pressed(VK_SPACE) || (mouse_pressed() && hover >= 0)) {
        int pick = (mouse_pressed() && hover >= 0) ? hover : g_garSel;
        g_garSel = pick;
        if (garage_buy(pick)) {
            /* 中途来买（战场已暂停）：买完直接把 P1 换成新车，按 B 回去就能开 */
            if (g_garReturn && g_state == 0 && g_player && g_player->active)
                player_switch_vehicle_pid(0, pick);
        }
    }
    if (key_pressed('B')) {
        /* 4.8：过关后从车库出来回选关界面；否则按原路（战场 / 主菜单） */
        if (g_camp && g_campStage == 1) g_menu = MENU_CAMP;
        else g_menu = g_garReturn ? 0 : 1;
        if (!g_garReturn && !(g_camp && g_campStage == 1)) g_menuSel = MENU_ITEM_COUNT - 1;
        progress_save();
    }
    if (key_pressed('M') || key_pressed(VK_ESCAPE)) {
        progress_save();
        g_menu = (g_camp && g_campStage == 1) ? MENU_CAMP : 1;
        g_menuSel = (g_camp && g_campStage == 1) ? 4 : MENU_ITEM_COUNT - 1;
        if (g_garReturn) { g_garReturn = 0; g_state = 0; }
    }
}

/* 主菜单里按下确认：根据选项开始游戏
 *   0 单机坦克 / 1 双人坦克 / 2 空战模式 / 3 在线联机（进子菜单）
 *   4 闯关模式（进选关界面） / 5 车库商店 */
static void start_game_mode(int sel)
{
    if (sel < 0 || sel > MENU_ITEM_COUNT - 1) sel = 0;
    g_menuSel = sel;
    if (sel == 3) {
        /* 4.6 在线联机：先进在线子菜单选“创建房间 / 加入房间” */
        g_menu = 2;
        g_onlineSel = 0;
        g_netHostErr[0] = '\0';
        return;
    }
    if (sel == 4) {
        /* 4.8 闯关模式：进选关界面 */
        camp_open_select();
        return;
    }
    if (sel == 5) {
        /* 4.7 车库：从主菜单进来，关车库回主菜单 */
        g_garMsg[0] = '\0';
        garage_open(0);
        return;
    }
    if (sel == 6) {
        /* 4.9 匹配模式：战前选图 / 选车 / 规则 / 队伍，再排队 */
        g_menu = MENU_MATCH;
        g_matchQueued = 0;
        g_matchQueueT = MATCH_QUEUE_SEC;
        g_matchFillT = 0.0f;
        return;
    }
    /* 从菜单进普通模式：关掉闯关状态，免得关卡参数串味 */
    g_camp = 0;
    g_campStage = 0;
    g_campBanner = 0.0f;
    g_campLvIdx = 0;
    g_campKills = 0;
    if (g_menuSel == 2) {
        g_gameMode = GM_AIR;
        g_numPlayers = 1;
    } else {
        g_gameMode = GM_TANK;
        g_numPlayers = g_menuSel + 1;
    }
    reset_game();                /* reset_game 会把 g_menu 清 0，直接进入游戏 */
}

/* 主菜单输入（每显示帧处理一次）：
 *   W / S 或 ↑ / ↓ 在 4 个选项里循环选，ENTER / 空格 / 鼠标左键 确认，1 / 2 / 3 / 4 直选 */
static void handle_menu_input(void)
{
    static int lastMX = -1, lastMY = -1;
    int hover = -1;
    int moved = 0;
    int k;

    if (g_menuSel < 0 || g_menuSel > MENU_ITEM_COUNT - 1) g_menuSel = 0;
    if (key_pressed('W') || key_pressed(VK_UP))   g_menuSel = (g_menuSel + MENU_ITEM_COUNT - 1) % MENU_ITEM_COUNT;
    if (key_pressed('S') || key_pressed(VK_DOWN)) g_menuSel = (g_menuSel + 1) % MENU_ITEM_COUNT;

    if (g_mouseX >= MENU_BX && g_mouseX <= MENU_BX + MENU_BW) {
        for (k = 0; k < MENU_ITEM_COUNT; k++) {
            int by = MENU_Y1 + k * MENU_STEP;
            if (g_mouseY >= by && g_mouseY <= by + MENU_BH) hover = k;
        }
    }
    /* 只有鼠标真的动了才用悬停改选项，免得鼠标停在按钮上时键盘选不动 */
    if (lastMX < 0) {
        lastMX = g_mouseX; lastMY = g_mouseY;
    } else if (g_mouseX != lastMX || g_mouseY != lastMY) {
        moved = 1;
        lastMX = g_mouseX; lastMY = g_mouseY;
    }
    if (moved && hover >= 0) g_menuSel = hover;

    {
        int clickOk = mouse_pressed() && hover >= 0;
        int hot = -1;
        /* 4.8：主菜单 6 项，数字键 1-6 直选（按 MENU_ITEM_COUNT 自动扩） */
        for (k = 0; k < MENU_ITEM_COUNT && k < 9; k++) if (key_pressed('1' + k)) hot = k;
        if (key_pressed(VK_RETURN) || key_pressed(VK_SPACE) || clickOk || hot >= 0) {
            int sel = (hot >= 0) ? hot : g_menuSel;
            if (clickOk) sel = hover;
            start_game_mode(sel);
        }
    }
}

/* 热键必须每显示帧处理一次（逻辑步不一定每帧都走） */
static void handle_hotkeys(void)
{
    if (g_menu) return;
    /* 4.6 在线联机（客户端 = 橙色 P2）：本地不模拟战场，只把“按键请求”记下来发给主机 */
    if (g_netMode == NET_CLIENT) {
        if (key_pressed(VK_F1)) g_debug = !g_debug;
        if (key_pressed('X')) g_netCliAmmoSeq++;
        {
            int vs = vehicle_key_spec();      /* 4.8：11 种载具（1-9 / 0 / -） */
            if (vs >= 0) { g_netCliSpecVal = vs; g_netCliSpecSeq++; }
        }
        if (key_pressed('R')) g_netCliRestartSeq++;
        if (key_pressed('M')) net_client_leave();
        return;
    }
    if (key_pressed('R')) {
        /* 4.8：闯关里 R = 重打本关（击毁进度、敌人倍率全部按关卡表重置） */
        if (g_camp) camp_start(g_campLvIdx);
        else reset_game();
    }
    /* 4.7：B 键随时打开车库买坦克（战场会暂停）；联机模式不给开，免得卡对方 */
    if (key_pressed('B') && g_netMode == NET_OFF && g_gameMode == GM_TANK)
        garage_open(g_state == 0 ? 1 : 0);
    if (key_pressed(VK_F1)) g_debug = !g_debug;
    if (key_pressed(VK_TAB)) {
        /* 4.8：闯关关卡的地图是固定的，不能 TAB 乱切 */
        if (g_camp) hud_notice("CAMPAIGN MAP IS FIXED - PRESS M TO PICK A STAGE",
                               RGB32(255, 200, 120), 1.8f);
        else {
            g_levelIdx = (g_levelIdx + 1) % LEVEL_COUNT;
            reset_game();
        }
    }
    if (g_gameMode == GM_AIR) {
        /* 空战模式：1-6 换飞机（6 架二战飞机） */
        if (key_pressed('1')) player_switch_plane(0);
        if (key_pressed('2')) player_switch_plane(1);
        if (key_pressed('3')) player_switch_plane(2);
        if (key_pressed('4')) player_switch_plane(3);
        if (key_pressed('5')) player_switch_plane(4);
        if (key_pressed('6')) player_switch_plane(5);
    } else {
        /* 4.8：1-9 / 0 / - 共 11 种载具可切 */
        {
            int vs = vehicle_key_spec();
            if (vs >= 0) player_switch_vehicle(vs);
        }
        /* 4.5 弹种切换：P1 按 X 循环 AP → HEAT → HE；双人时 P2 按 .（句号键）循环 */
        if (key_pressed('X')) {
            int pid = 0;
            int am = (g_pAmmo[pid] + 1) % AMMO_COUNT;
            g_pAmmo[pid] = am;
            {
                char b2[64];
                snprintf(b2, sizeof(b2), "AMMO: %s", g_ammo[am].name);
                if (pid == 0) hud_notice(b2, g_ammo[am].color, 1.3f);
            }
        }
        if (key_pressed(VK_OEM_PERIOD)) {
            int pid = 1;
            if (g_numPlayers >= 2) {
                int am = (g_pAmmo[pid] + 1) % AMMO_COUNT;
                g_pAmmo[pid] = am;
                snprintf(g_pNotice[1], sizeof(g_pNotice[1]), "AMMO: %s", g_ammo[am].name);
                g_pNoticeT[1] = 1.3f;
                g_pNoticeCol[1] = g_ammo[am].color;
            }
        }
        /* F：坦克对局中途起飞支援机 / 返航回到坦克 */
        if (key_pressed('F')) air_support_toggle();
    }
    /* M：随时回主菜单（再选单机 / 双人 / 空战 / 在线联机）；联机时先给对方发 BYE 关掉房间 */
    if (key_pressed('M')) {
        if (g_netMode == NET_HOST) {
            net_host_leave();
        } else if (g_camp) {
            /* 4.8：闯关里按 M 回选关界面（本关作废，钱保留） */
            progress_save();
            g_camp = 0;
            g_campStage = 0;
            g_campBanner = 0.0f;
            g_menu = MENU_CAMP;
            g_campSel = g_campLvIdx;
        } else {
            g_menu = 1;
            g_menuSel = 0;
            g_state = 0;
        }
    }
}

static void engine_frame(float dt)
{
    if (g_menu) return;
    camp_tick(dt);                 /* 4.8：闯关横幅倒计时 / 失败判定 */
    if (g_state == 0) update_all(dt);
    else {
        g_time += dt;
        par_update(dt);
        ring_update(dt);
        float_update(dt);
        camera_update(dt);
        /* 4.7：局末停 2.6 秒让玩家看清 GAME OVER，然后自动弹车库（买坦克） */
        if (g_shopDelay > 0.0f) {
            g_shopDelay -= dt;
            if (g_shopDelay <= 0.0f) { g_shopDelay = -1.0f; garage_open(0); }
        }
    }
    render();
}

/* =========================== 13. 自检 ==================================== */

#ifdef SELFTEST

static void save_bmp(const char *path)
{
    FILE *f = fopen(path, "wb");
    unsigned char hdr[54];
    int rowBytes = g_fbW * 4;                 /* 4.8：按真实后缓冲尺寸出图 */
    int imgSize  = rowBytes * g_fbH;
    if (!f) return;

    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    *(int *)(hdr + 2)  = 54 + imgSize;
    *(int *)(hdr + 10) = 54;
    *(int *)(hdr + 14) = 40;
    *(int *)(hdr + 18) = g_fbW;
    *(int *)(hdr + 22) = -g_fbH;
    *(short *)(hdr + 26) = 1;
    *(short *)(hdr + 28) = 32;
    *(int *)(hdr + 34) = imgSize;

    fwrite(hdr, 1, sizeof(hdr), f);
    fwrite(g_fb, 1, (size_t)imgSize, f);
    fclose(f);
}

static int check_invariants(const char *tag)
{
    int i, bad = 0, oob = 0, nan = 0;
    for (i = 0; i < MAX_ENTITIES; i++) {
        Entity *e = &g_ent[i];
        if (!e->active) continue;
        if (e->type == T_BULLET) continue;
        if (e->x != e->x || e->y != e->y) nan++;
        if (e->type != T_PLANE && point_in_wall(e->x, e->y)) bad++;   /* 飞机在天上，不跟墙碰撞 */
        if (e->x < e->r - 0.5f || e->x > g_level->worldW - e->r + 0.5f ||
            e->y < e->r - 0.5f || e->y > g_level->worldH - e->r + 0.5f) oob++;
    }
    printf("  [%s] 卡在墙里: %d   跑出世界: %d   NaN: %d   (都必须为 0)\n", tag, bad, oob, nan);
    return (bad == 0 && oob == 0 && nan == 0);
}

static void run_frames(int frames, int aimAndFire)
{
    int i;
    for (i = 0; i < frames; i++) {
        if (aimAndFire && g_player && g_player->active) {
            Entity *aim = NULL;
            int k;
            float best = 1e9f;
            for (k = 0; k < MAX_ENTITIES; k++) {
                Entity *t = &g_ent[k];
                float d;
                if (!t->active || t->type != T_TANK || t->team != 1) continue;
                d = lenf(t->x - g_player->x, t->y - g_player->y);
                if (d < best) { best = d; aim = t; }
            }
            if (aim) {
                g_mouseX = (int)(aim->x - g_camX);
                g_mouseY = (int)(aim->y - g_camY);
            }
            if (i % 8 == 0) { g_mouseDown = 1; g_mousePrev = 0; }
            else            { g_mousePrev = g_mouseDown; g_mouseDown = 0; }
        }
        g_fps = 60.0f;
        handle_hotkeys();
        engine_frame(FIXED_DT);
    }
}

int main(void)
{
    WNDCLASSA wc;
    HWND hwnd;
    int ok = 1;
    int lv;

    SetProcessDPIAware();
    memset(&wc, 0, sizeof(wc));
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = GetModuleHandleA(NULL);
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "MiniEngineSelfTest";
    if (!RegisterClassA(&wc)) { printf("RegisterClass failed\n"); return 1; }

    hwnd = CreateWindowExA(0, wc.lpszClassName, "selftest", WS_POPUP,
                           0, 0, WIN_W, WIN_H, NULL, NULL, wc.hInstance, NULL);
    if (!hwnd) { printf("CreateWindow failed\n"); return 1; }
    g_hwnd = hwnd;

    if (!render_init(hwnd)) { printf("render init failed\n"); return 1; }

    srand(2026);
    g_qpcFreqInv = 1.0;
    g_allyEnabled = 0;      /* 4.5：旧用例（1~10 节）照 4.4 场景跑，AI 队友放到第 11 节单独测试 */
    /* 4.7：车库锁车会挡住老用例的换车测试，1~12 节先把 8 种载具全部解锁，
     *      锁车 / 买车的行为放到第 13 节单独测 */
    g_unlocked = (1u << VEHICLE_COUNT) - 1u;
    g_money = 300;
    g_mouseX = WIN_W / 2;
    g_mouseY = WIN_H / 2;

    for (lv = 0; lv < LEVEL_COUNT; lv++) {
        char name[64];
        g_levelIdx = lv;
        reset_game();
        printf("SELFTEST map %d : %s  (world %.0f x %.0f, walls %d, tufts %d)\n",
               lv + 1, g_level->name, g_level->worldW, g_level->worldH, g_wallCount, g_tuftCount);
        ok = check_invariants("reset") && ok;
        run_frames(420, 1);
        printf("  score=%d kills=%d hp=%d entities=%d\n", g_score, g_kills, g_pHp[0], g_entCount);
        ok = check_invariants("run") && ok;
        /* 截图前把闪白/震屏清掉，不然整屏都偏白、也没法统计背景像素 */
        g_flash = 0.0f;
        g_shake = 0.0f;
        g_shakeX = g_shakeY = 0.0f;
        render();
        sprintf(name, "selftest_map%d.bmp", lv + 1);
        save_bmp(name);
        {
            int k, nonBg = 0;
            for (k = 0; k < g_fbW * g_fbH; k++) if (g_fb[k] != g_level->floorCol) nonBg++;
            printf("  非背景像素: %d (%.1f%%)\n", nonBg,
                   100.0 * (double)nonBg / (double)(g_fbW * g_fbH));
        }
    }

    /* 反复切地图，检查泄漏 */
    {
        int k;
        for (k = 0; k < 18; k++) {
            g_levelIdx = (g_levelIdx + 1) % LEVEL_COUNT;
            reset_game();
            run_frames(5, 0);
        }
        printf("切地图 18 次后: entities=%d walls=%d tufts=%d (应 <= %d/%d/%d)\n",
               g_entCount, g_wallCount, g_tuftCount, MAX_ENTITIES, MAX_WALLS, MAX_TUFT);
        if (g_entCount > MAX_ENTITIES || g_wallCount > MAX_WALLS || g_tuftCount > MAX_TUFT) ok = 0;
        ok = check_invariants("switch") && ok;
    }

    /* 摄像机夹取检查：镜头绝不能露出世界外面 */
    {
        int k, camBad = 0;
        for (k = 0; k < 60; k++) {
            g_mouseX = (k * 37) % WIN_W;
            g_mouseY = (k * 53) % WIN_H;
            engine_frame(FIXED_DT);
            if (g_camX < -0.5f || g_camY < -0.5f) camBad++;
            if (g_camX > g_level->worldW - WIN_W + 0.5f) camBad++;
            if (g_camY > g_level->worldH - WIN_H + 0.5f) camBad++;
        }
        printf("摄像机越界次数: %d (必须为 0)\n", camBad);
        if (camBad) ok = 0;
    }

    /* ---- 4.0 新机制专项自检：模块化 + 弹药架殉爆 + 只刷 2 辆 + 换车 ---- */
    {
        int k, alive, maxAlive = 0, spec;
        Entity *t = NULL;

        g_levelIdx = 0;
        reset_game();

        /* (1) 开局正好 2 辆敌车 */
        alive = 0;
        for (k = 0; k < MAX_ENTITIES; k++)
            if (g_ent[k].active && g_ent[k].type == T_TANK && g_ent[k].team == 1) alive++;
        printf("开局敌车数量: %d (必须 = %d)\n", alive, MAX_ENEMIES);
        if (alive != MAX_ENEMIES) ok = 0;

        /* (2) 打爆一辆的弹药架：必须殉爆秒杀；之后补刷回 2 辆，全程不超过 2 辆 */
        for (k = 0; k < MAX_ENTITIES; k++)
            if (g_ent[k].active && g_ent[k].type == T_TANK && g_ent[k].team == 1) { t = &g_ent[k]; break; }
        if (!t) { ok = 0; printf("找不到敌车!\n"); }
        else {
            int killsBefore = g_kills;
            float scoreBefore = (float)g_score;
            module_break(t, MOD_AMMO);
            printf("弹药架殉爆: 目标存活=%d 击杀+%d 分数+%.0f\n",
                   t->active, g_kills - killsBefore, (float)g_score - scoreBefore);
            if (t->active || g_kills != killsBefore + 1) ok = 0;
        }
        /* 玩家在这 600 帧里不会死：血量临时拉满，只测刷怪数量 */
        g_pHp[0] = 100000; g_pMaxHp[0] = 100000;
        if (g_player) { g_player->hp = 100000; g_player->maxHp = 100000; }
        for (k = 0; k < 600; k++) {
            int j, a = 0;
            engine_frame(FIXED_DT);
            for (j = 0; j < MAX_ENTITIES; j++)
                if (g_ent[j].active && g_ent[j].type == T_TANK && g_ent[j].team == 1) a++;
            if (a > maxAlive) maxAlive = a;
        }
        alive = 0;
        for (k = 0; k < MAX_ENTITIES; k++)
            if (g_ent[k].active && g_ent[k].type == T_TANK && g_ent[k].team == 1) alive++;
        printf("殉爆后 600 帧: 最大同时敌车=%d (必须 <= %d), 当前敌车=%d (必须 = %d)\n",
               maxAlive, MAX_ENEMIES, alive, MAX_ENEMIES);
        if (maxAlive > MAX_ENEMIES || alive != MAX_ENEMIES) ok = 0;

        /* (3) 普通模块损坏效果：履带/发动机减速、火炮损坏、7 秒后抢修 */
        reset_game();
        t = NULL;
        for (k = 0; k < MAX_ENTITIES; k++)
            if (g_ent[k].active && g_ent[k].type == T_TANK && g_ent[k].team == 1) { t = &g_ent[k]; break; }
        if (t) {
            t->modHp[MOD_TRACKS] = 0.0f; t->repairT[MOD_TRACKS] = MOD_REPAIR_TIME;
            t->modHp[MOD_ENGINE] = 0.0f; t->repairT[MOD_ENGINE] = MOD_REPAIR_TIME;
            printf("履带+发动机损坏后速度倍率: %.2f (应 = 0.18)\n", tank_speed_mul(t));
            if (fabsf(tank_speed_mul(t) - 0.18f) > 0.001f) ok = 0;
            t->modHp[MOD_TRACKS] = t->modMax[MOD_TRACKS];
            t->modHp[MOD_ENGINE] = t->modMax[MOD_ENGINE];
            t->modHp[MOD_GUN] = 0.0f; t->repairT[MOD_GUN] = MOD_REPAIR_TIME;
            if (mod_ok(t, MOD_GUN)) ok = 0;
            modules_update(t, MOD_REPAIR_TIME + 0.1f);
            printf("火炮损坏 %.0fs 后抢修: 耐久 %.1f/%.1f (应恢复到一半)\n",
                   MOD_REPAIR_TIME, t->modHp[MOD_GUN], t->modMax[MOD_GUN]);
            if (t->modHp[MOD_GUN] < t->modMax[MOD_GUN] * 0.49f) ok = 0;
        } else ok = 0;

        /* (4) 玩家换车：5 种载具都能切，血量百分比保留，外形半径跟着换 */
        reset_game();
        if (g_player) {
            g_pHp[0] = g_pMaxHp[0] / 2;
            g_player->hp = g_pHp[0];
            for (spec = 0; spec < VEHICLE_COUNT; spec++) {
                float ratioBefore = (float)g_pHp[0] / (float)g_pMaxHp[0];
                if (g_player->spec == spec) continue;    /* 当前就是这辆，不用切 */
                player_switch_vehicle(spec);
                printf("切到载具 %d %s: hp=%d/%d spec=%d r=%.0f\n",
                       spec + 1, g_specs[spec].name, g_pHp[0], g_pMaxHp[0],
                       g_player->spec, g_player->r);
                if (g_player->spec != spec) ok = 0;
                if (g_pMaxHp[0] != (int)g_playerSpecs[spec].hp) ok = 0;
                if (fabsf((float)g_pHp[0] / (float)g_pMaxHp[0] - ratioBefore) > 0.03f) ok = 0;
                if (g_player->r != g_specs[spec].radius) ok = 0;
            }
        } else ok = 0;

        /* (5) 拍一张带模块损伤状态的验证图（看 HUD 面板和头顶提示） */
        reset_game();
        if (g_player) {
            g_player->modHp[MOD_TRACKS] = 0.0f;
            g_player->repairT[MOD_TRACKS] = 4.2f;
            g_player->modHp[MOD_GUN] = g_player->modMax[MOD_GUN] * 0.2f;
            g_player->modHp[MOD_AMMO] = g_player->modMax[MOD_AMMO] * 0.6f;
            module_notice(g_player, "TRACKS DESTROYED!", RGB32(255, 110, 90));
            g_pNoticeT[0] = 1.5f;
        }
        for (k = 0; k < MAX_ENTITIES; k++) {
            Entity *en = &g_ent[k];
            if (en->active && en->type == T_TANK && en->team == 1) {
                en->modHp[MOD_ENGINE] = en->modMax[MOD_ENGINE] * 0.4f;
                en->modHp[MOD_TURRET] = 0.0f;
                en->repairT[MOD_TURRET] = 5.0f;
                snprintf(en->notice, sizeof(en->notice), "TURRET DESTROYED!");
                en->noticeT = 1.5f;
                en->noticeCol = RGB32(255, 110, 90);
                break;
            }
        }
        g_flash = 0.0f;
        g_shake = 0.0f;
        g_shakeX = g_shakeY = 0.0f;
        render();
        save_bmp("selftest_modules.bmp");

        reset_game();

        /* (6) 主菜单 / 步战车 / 双人模式 */
        {
            Entity *m1 = NULL, *m2 = NULL;
            int j, nP = 0, p2Bullet = 0;
            float ax0, ay0, ax1, ay1;

            /* 6.1 主菜单截图：选中"双人模式" */
            g_numPlayers = 1;
            g_levelIdx = 0;
            reset_game();
            g_menu = 1;
            g_menuSel = 1;
            render_menu();
            save_bmp("selftest_menu.bmp");

            /* 6.2 主菜单键盘：↑ 选单机，ENTER 开始；再回菜单 ↓ 选双人，ENTER 开始 */
            memset(g_key, 0, sizeof(g_key));
            memset(g_keyPrev, 0, sizeof(g_keyPrev));
            g_key[VK_UP] = 1; g_keyPrev[VK_UP] = 0;
            handle_menu_input();
            printf("主菜单按↑: 选中=%d (应 = 0 单机)\n", g_menuSel);
            if (g_menuSel != 0) ok = 0;

            memset(g_key, 0, sizeof(g_key));
            memset(g_keyPrev, 0, sizeof(g_keyPrev));
            g_key[VK_RETURN] = 1; g_keyPrev[VK_RETURN] = 0;
            handle_menu_input();
            nP = 0;
            for (j = 0; j < MAX_ENTITIES; j++)
                if (g_ent[j].active && g_ent[j].type == T_PLAYER) nP++;
            printf("菜单选单机 ENTER: menu=%d numPlayers=%d 场上玩家=%d (应 = 0/1/1)\n",
                   g_menu, g_numPlayers, nP);
            if (g_menu != 0 || g_numPlayers != 1 || nP != 1) ok = 0;

            g_menu = 1; g_menuSel = 0;
            memset(g_key, 0, sizeof(g_key));
            memset(g_keyPrev, 0, sizeof(g_keyPrev));
            g_key[VK_DOWN] = 1; g_keyPrev[VK_DOWN] = 0;
            handle_menu_input();
            if (g_menuSel != 1) { printf("主菜单按↓没选到双人!\n"); ok = 0; }
            memset(g_key, 0, sizeof(g_key));
            memset(g_keyPrev, 0, sizeof(g_keyPrev));
            g_key[VK_RETURN] = 1; g_keyPrev[VK_RETURN] = 0;
            handle_menu_input();
            nP = 0; m1 = NULL; m2 = NULL;
            for (j = 0; j < MAX_ENTITIES; j++) {
                if (g_ent[j].active && g_ent[j].type == T_PLAYER) {
                    if (g_ent[j].pid == 0) m1 = &g_ent[j];
                    else if (g_ent[j].pid == 1) m2 = &g_ent[j];
                    nP++;
                }
            }
            printf("菜单选双人 ENTER: menu=%d numPlayers=%d 场上玩家=%d (应 = 0/2/2)\n",
                   g_menu, g_numPlayers, nP);
            if (g_menu != 0 || g_numPlayers != 2 || nP != 2) ok = 0;
            if (!m1 || !m2) { ok = 0; printf("双人玩家没生成出来!\n"); }
            else {
                printf("P1 载具=%s  P2 载具=%s (P2 应是 IFV)\n",
                       g_specs[m1->spec].name, g_specs[m2->spec].name);
                if (m2->spec != IFV_SPEC) ok = 0;
                if (m1->pid != 0 || m2->pid != 1) ok = 0;
            }

            /* 6.3 双人按键各管各的：按住 → 只有 P2 往右跑；按住 ENTER 只有 P2 开火 */
            if (m1 && m2) {
                memset(g_key, 0, sizeof(g_key));
                memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_mouseDown = 0; g_mousePrev = 0;
                g_pHp[0] = 2000; g_pMaxHp[0] = 2000;
                g_pHp[1] = 2000; g_pMaxHp[1] = 2000;
                m1->hp = 2000; m2->hp = 2000;
                ax0 = m1->x; ay0 = m1->y; ax1 = m2->x; ay1 = m2->y;
                g_key[VK_RIGHT] = 1; g_keyPrev[VK_RIGHT] = 0;
                for (j = 0; j < 30; j++) {
                    g_keyPrev[VK_RIGHT] = g_key[VK_RIGHT];
                    engine_frame(FIXED_DT);
                }
                printf("按住→ 30帧: P1 位移 %.1f, P2 位移 %.1f (P1 应≈0，P2 应>5)\n",
                       lenf(m1->x - ax0, m1->y - ay0), lenf(m2->x - ax1, m2->y - ay1));
                if (lenf(m2->x - ax1, m2->y - ay1) < 5.0f) ok = 0;
                if (lenf(m1->x - ax0, m1->y - ay0) > 0.5f) ok = 0;

                memset(g_key, 0, sizeof(g_key));
                memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_key[VK_RETURN] = 1; g_keyPrev[VK_RETURN] = 0;
                for (j = 0; j < 12; j++) {
                    g_keyPrev[VK_RETURN] = g_key[VK_RETURN];
                    engine_frame(FIXED_DT);
                    if (j == 0) {
                        int q;
                        for (q = 0; q < MAX_ENTITIES; q++)
                            if (g_ent[q].active && g_ent[q].type == T_BULLET && g_ent[q].team == 0) p2Bullet++;
                    }
                }
                printf("按住 ENTER: P2 开火 team0 子弹=%d (必须 > 0)\n", p2Bullet);
                if (p2Bullet <= 0) ok = 0;
            }

            /* 6.4 双人 HUD 截图 */
            if (m1 && m2) {
                memset(g_key, 0, sizeof(g_key));
                memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_mouseDown = 0; g_mousePrev = 0;
                g_pHp[0] = 160; g_pMaxHp[0] = 200; m1->hp = 160; m1->maxHp = 200;
                g_pHp[1] = 110; g_pMaxHp[1] = 150; m2->hp = 110; m2->maxHp = 150;
                m1->modHp[MOD_TRACKS] = 0.0f; m1->repairT[MOD_TRACKS] = 4.2f;
                m2->modHp[MOD_TURRET] = 0.0f; m2->repairT[MOD_TURRET] = 5.0f;
                m2->modHp[MOD_GUN] = m2->modMax[MOD_GUN] * 0.3f;
                module_notice(m1, "TRACKS DESTROYED!", RGB32(255, 110, 90));
                module_notice(m2, "TURRET DESTROYED!", RGB32(255, 110, 90));
                g_pNoticeT[0] = 1.5f; g_pNoticeT[1] = 1.5f;
                g_flash = 0.0f; g_shake = 0.0f; g_shakeX = g_shakeY = 0.0f;
                render();
                save_bmp("selftest_2p.bmp");
                printf("双人状态[2p] "); ok = check_invariants("2p") && ok;
            }

            /* 测试完恢复单人状态 */
            memset(g_key, 0, sizeof(g_key));
            memset(g_keyPrev, 0, sizeof(g_keyPrev));
            g_numPlayers = 1;
            g_menu = 0;
            reset_game();
        }

        /* (7) 4.1 特效：冲击波光环 / 飘字 / 炮口火光 / 爆炸 / 残血红屏 */
        {
            int k, nr = 0, nf = 0, np2 = 0;
            Entity *pl = NULL;

            g_numPlayers = 1;
            g_levelIdx = 0;
            reset_game();
            pl = g_player;

            /* 7.1 重置后特效池必须是干净的 */
            for (k = 0; k < MAX_RINGS; k++) if (g_ring[k].active) nr++;
            for (k = 0; k < MAX_FLOATS; k++) if (g_flt[k].active) nf++;
            printf("重置后特效池: ring=%d float=%d (应为 0/0)\n", nr, nf);
            if (nr || nf) ok = 0;

            /* 7.2 爆炸 / 开火炮口 / 命中 / 飘字都要能生成 */
            if (pl && pl->active) {
                float ex = pl->x + 150.0f, ey = pl->y - 40.0f;
                explode(ex, ey, RGB32(206, 158, 76), 34, 440.0f, 8.0f);
                muzzle_fx(pl->x + 60.0f, pl->y, 0.0f, 0.9f);
                impact_fx(pl->x - 90.0f, pl->y + 60.0f, RGB32(255, 200, 110), 0);
                float_text_spawn(ex, ey - 30.0f, RGB32(255, 232, 130), 1, "+%d", 100);
                float_text_spawn(pl->x - 90.0f, pl->y + 40.0f, RGB32(255, 240, 200), 0, "-%d", 20);
                g_pHp[0] = (int)(g_pMaxHp[0] * 0.15f);    /* 残血：触发红屏警告 */
                pl->hp = g_pHp[0];
            }
            nr = 0; nf = 0;
            for (k = 0; k < MAX_RINGS; k++) if (g_ring[k].active) nr++;
            for (k = 0; k < MAX_FLOATS; k++) if (g_flt[k].active) nf++;
            for (k = 0; k < MAX_PARTICLES; k++) if (g_par[k].active) np2++;
            printf("生成特效后: ring=%d (应>0) float=%d (应=2) particle=%d (应>0)\n", nr, nf, np2);
            if (nr <= 0 || nf != 2 || np2 <= 0) ok = 0;

            /* 7.3 跑 10 帧让光环扩散、粒子飞散，再补一个炮口火光，然后截图看效果 */
            for (k = 0; k < 10; k++) engine_frame(FIXED_DT);
            if (pl && pl->active) {
                pl->muzzle = 0.065f;
                pl->aim = -0.55f;
                muzzle_fx(pl->x + cosf(pl->aim) * (pl->r + 18.0f),
                          pl->y + sinf(pl->aim) * (pl->r + 18.0f), pl->aim, 0.9f);
            }
            g_flash = 0.0f; g_shake = 0.0f; g_shakeX = g_shakeY = 0.0f;
            render();
            save_bmp("selftest_fx.bmp");

            /* 7.4 寿命到了必须自动清空，不能越攒越多 */
            ring_update(3.0f);
            float_update(3.0f);
            for (k = 0; k < MAX_PARTICLES; k++) g_par[k].active = 0;
            nr = 0; nf = 0;
            for (k = 0; k < MAX_RINGS; k++) if (g_ring[k].active) nr++;
            for (k = 0; k < MAX_FLOATS; k++) if (g_flt[k].active) nf++;
            printf("3 秒后光环/飘字剩余: ring=%d float=%d (应为 0/0)\n", nr, nf);
            if (nr || nf) ok = 0;

            /* 7.5 reset 必须把残留特效清干净 */
            ring_spawn(0.0f, 0.0f, 1.0f, 20.0f, 5.0f, RGB32(255, 255, 255), 2.0f);
            float_text_spawn(0.0f, 0.0f, RGB32(255, 255, 255), 0, "x");
            reset_game();
            nr = 0; nf = 0;
            for (k = 0; k < MAX_RINGS; k++) if (g_ring[k].active) nr++;
            for (k = 0; k < MAX_FLOATS; k++) if (g_flt[k].active) nf++;
            printf("特效残留后 reset: ring=%d float=%d (应为 0/0)\n", nr, nf);
            if (nr || nf) ok = 0;
        }

        /* (8) 4.2 新增：BMPT / CM25 / 防空车、放大 + 两张新图、6 架飞机、空战模式、坦克局空中支援 */
        {
            int k, j;
            Entity *plane = NULL;

            /* 8.1 地图数量与尺寸（4.7：9 张图，世界放大到 8060 x 5580） */
            printf("地图总数: %d (应为 9)  世界尺寸: %.0f x %.0f (应 >= 8000 x 5500)\n",
                   LEVEL_COUNT, g_levels[0].worldW * LEVEL_SCALE, g_levels[0].worldH * LEVEL_SCALE);
            if (LEVEL_COUNT != 9) ok = 0;
            if (g_levels[0].worldW * LEVEL_SCALE < 8000.0f || g_levels[0].worldH * LEVEL_SCALE < 5500.0f) ok = 0;

            /* 8.2 三型新载具（BMPT / CM25 / 防空车） */
            g_gameMode = GM_TANK;
            g_numPlayers = 1;
            g_levelIdx = 0;
            reset_game();
            for (k = 0; k < 3; k++) {
                int spec = BMPT_SPEC + k;
                player_switch_vehicle(spec);
                printf("新载具 %d %s: hp=%d/%d r=%.0f\n", spec + 1, g_specs[spec].name,
                       g_pHp[0], g_pMaxHp[0], g_player ? g_player->r : 0.0f);
                if (!g_player || g_player->spec != spec) ok = 0;
                if (g_player && g_player->r != g_specs[spec].radius) ok = 0;
            }

            /* 8.3 主菜单按 3 进入空战模式 */
            memset(g_key, 0, sizeof(g_key));
            memset(g_keyPrev, 0, sizeof(g_keyPrev));
            g_menu = 1; g_menuSel = 0;
            g_key['3'] = 1; g_keyPrev['3'] = 0;
            handle_menu_input();
            {
                int en = 0, aa = 0, pl = 0;
                for (k = 0; k < MAX_ENTITIES; k++) {
                    Entity *e = &g_ent[k];
                    if (!e->active) continue;
                    if (e->type == T_PLANE && e->team == 1) en++;
                    if (e->type == T_PLANE && e->team == 0) pl++;
                    if (e->type == T_TANK && e->spec == SPAA_SPEC) aa++;
                }
                printf("菜单按3进空战: menu=%d mode=%d 玩家机=%d 敌机=%d 防空车=%d (应 0/1/1/3/2)\n",
                       g_menu, g_gameMode, pl, en, aa);
                if (g_menu != 0 || g_gameMode != GM_AIR || pl != 1 || en != MAX_AIR_ENEMIES || aa != 2) ok = 0;
                if (!g_airPlayer || !g_airPlayer->active) ok = 0;
            }

            /* 8.4 6 架飞机：年份都在 1940 年代附近、1-6 都能换、血量百分比保留 */
            for (k = 0; k < PLANE_COUNT; k++) {
                printf("飞机 %d %-8s %d  hp=%.0f spd=%.0f\n", k + 1, g_planes[k].name,
                       g_planes[k].year, g_planes[k].hp, g_planes[k].speed);
                if (g_planes[k].year < 1935 || g_planes[k].year > 1946) ok = 0;
            }
            if (PLANE_COUNT != 6) ok = 0;
            if (g_airPlayer) {
                float ratio0, ratio1;
                g_airPlayer->hp = g_airPlayer->maxHp / 2;
                ratio0 = (float)g_airPlayer->hp / (float)g_airPlayer->maxHp;
                for (k = 0; k < PLANE_COUNT; k++) {
                    if (g_airPlayer->spec == k) continue;
                    player_switch_plane(k);
                    ratio1 = (float)g_airPlayer->hp / (float)g_airPlayer->maxHp;
                    printf("  切飞机 %d -> %s (%d): hp=%d/%d spec=%d\n", k + 1, g_planes[k].name,
                           g_planes[k].year, g_airPlayer->hp, g_airPlayer->maxHp, g_airPlayer->spec);
                    if (g_airPlayer->spec != k || g_airPlayer->maxHp != (int)g_planes[k].hp) ok = 0;
                    if (fabsf(ratio1 - ratio0) > 0.03f) ok = 0;
                }
            } else ok = 0;

            /* 8.5 飞行操控：按住 D 机头右转，按住空格能开火打出 team0 子弹 */
            reset_game();
            plane = g_airPlayer;
            if (plane && plane->active) {
                float h0 = plane->heading;
                int fireBul = 0;
                plane->hp = plane->maxHp = 500;
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_mouseDown = 0; g_mousePrev = 0;
                g_key['D'] = 1; g_keyPrev['D'] = 0;
                for (j = 0; j < 30; j++) { g_keyPrev['D'] = g_key['D']; engine_frame(FIXED_DT); }
                printf("按住D 0.5s: 机头转了 %.2f rad (应 > 0.3)\n", plane->heading - h0);
                if (plane->heading - h0 < 0.3f) ok = 0;

                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_key[VK_SPACE] = 1; g_keyPrev[VK_SPACE] = 0;
                for (j = 0; j < 8; j++) {
                    int q;
                    g_keyPrev[VK_SPACE] = g_key[VK_SPACE];
                    engine_frame(FIXED_DT);
                    for (q = 0; q < MAX_ENTITIES; q++)
                        if (g_ent[q].active && g_ent[q].type == T_BULLET && g_ent[q].team == 0) fireBul++;
                }
                printf("空中按住空格: 打出 team0 子弹=%d (必须 > 0)\n", fireBul);
                if (fireBul <= 0) ok = 0;
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
            } else { ok = 0; printf("空战模式没有玩家飞机!\n"); }

            /* 8.6 击落敌机：加分、记击杀、过一会儿会补刷 */
            {
                Entity *foe = NULL;
                int kills0 = g_kills, score0 = g_score, enNow = 0;
                for (k = 0; k < MAX_ENTITIES; k++)
                    if (g_ent[k].active && g_ent[k].type == T_PLANE && g_ent[k].team == 1) { foe = &g_ent[k]; break; }
                if (foe) {
                    int sc = g_planes[foe->spec].score;
                    destroy_plane(foe);
                    printf("击落敌机 %s: 击杀+%d 分数+%d (应 1/%d)\n", g_planes[foe->spec].name,
                           g_kills - kills0, g_score - score0, sc);
                    if (g_kills != kills0 + 1 || g_score != score0 + sc) ok = 0;
                } else { ok = 0; printf("空战模式找不到敌机!\n"); }
                for (j = 0; j < 240 && enNow == 0; j++) {
                    engine_frame(FIXED_DT);
                    for (k = 0; k < MAX_ENTITIES; k++)
                        if (g_ent[k].active && g_ent[k].type == T_PLANE && g_ent[k].team == 1) enNow++;
                }
                printf("击落后 4 秒内补刷敌机: %d (必须 > 0)\n", enNow);
                if (enNow <= 0) ok = 0;
            }

            /* 8.7 防空车会打飞机：把玩家机挪到防空车射程内，必须打出 flak 炮弹 */
            reset_game();
            plane = g_airPlayer;
            if (plane) {
                Entity *aaT = NULL;
                int flakSeen = 0;
                plane->hp = plane->maxHp = 500;
                for (k = 0; k < MAX_ENTITIES; k++)
                    if (g_ent[k].active && g_ent[k].type == T_TANK && g_ent[k].spec == SPAA_SPEC) { aaT = &g_ent[k]; break; }
                if (aaT) {
                    plane->x = clampf(aaT->x + 260.0f, 60.0f, g_level->worldW - 60.0f);
                    plane->y = aaT->y;
                    plane->heading = PI_F * 0.5f;
                    g_camX = clampf(plane->x - WIN_W * 0.5f, 0.0f, g_level->worldW - WIN_W);
                    g_camY = clampf(plane->y - WIN_H * 0.5f, 0.0f, g_level->worldH - WIN_H);
                    for (j = 0; j < 150 && !flakSeen; j++) {
                        int q;
                        engine_frame(FIXED_DT);
                        for (q = 0; q < MAX_ENTITIES; q++)
                            if (g_ent[q].active && g_ent[q].type == T_BULLET && g_ent[q].flak) { flakSeen = 1; break; }
                    }
                    printf("防空车对空开火: flak 炮弹=%s (必须打出)\n", flakSeen ? "YES" : "NO");
                    if (!flakSeen) ok = 0;
                } else { ok = 0; printf("空战模式找不到防空车!\n"); }
            }

            /* 8.8 空战截图：摆好敌机、防空车、开火效果 */
            g_planeSel = 3;
            reset_game();
            plane = g_airPlayer;
            if (plane) {
                Entity *foe = NULL, *aaT = NULL;
                plane->hp = plane->maxHp = (int)g_planes[plane->spec].hp;
                plane->heading = -0.35f; plane->aim = plane->heading;
                for (k = 0; k < MAX_ENTITIES; k++) {
                    Entity *e = &g_ent[k];
                    if (!e->active) continue;
                    if (e->type == T_PLANE && e->team == 1 && !foe) foe = e;
                    else if (e->type == T_TANK && e->spec == SPAA_SPEC && !aaT) aaT = e;
                }
                if (foe) { foe->x = plane->x + 260.0f; foe->y = plane->y - 120.0f; foe->heading = 2.3f; foe->aiLife = 3.0f; }
                if (aaT) { aaT->x = plane->x - 200.0f; aaT->y = plane->y + 190.0f; aaT->aim = atan2f(plane->y - aaT->y, plane->x - aaT->x); }
                g_pNoticeT[0] = 1.6f;
                snprintf(g_pNotice[0], sizeof(g_pNotice[0]), "AIR COMBAT - P-51 (1942)");
                g_pNoticeCol[0] = COLOR_ACCENT;
                g_flash = 0.0f; g_shake = 0.0f; g_shakeX = g_shakeY = 0.0f;
                plane->muzzle = 0.065f; plane->cooldown = 0.02f;
                g_mouseDown = 1; g_mousePrev = 0;
                engine_frame(FIXED_DT);
                g_mouseDown = 0; g_mousePrev = 0;
                g_flash = 0.0f; g_shake = 0.0f; g_shakeX = g_shakeY = 0.0f;
                g_camX = clampf(plane->x - WIN_W * 0.5f + 40.0f, 0.0f, g_level->worldW - WIN_W);
                g_camY = clampf(plane->y - WIN_H * 0.5f - 20.0f, 0.0f, g_level->worldH - WIN_H);
                render();
                save_bmp("selftest_air.bmp");
                printf("空战状态[air] "); ok = check_invariants("air") && ok;
            }

            /* 8.9 坦克对局中途按 F 起飞支援：地面敌人停火；IL-2 对地扫射能伤到敌车；再按 F 回坦克 */
            g_gameMode = GM_TANK;
            g_numPlayers = 1;
            g_levelIdx = 0;
            g_planeSel = 4;
            reset_game();
            if (g_player) {
                Entity *sup = NULL, *tgtT = NULL;
                int k0, s0, tankHit = 0, supportBul = 0;
                g_player->hp = 500; g_player->maxHp = 500; g_pHp[0] = 500; g_pMaxHp[0] = 500;
                air_support_toggle();
                sup = g_supPlane;
                printf("按F呼叫支援: airSupport=%d 支援机=%s\n", g_airSupport, sup ? g_planes[sup->spec].name : "none");
                if (!g_airSupport || !sup || sup->spec != 4) ok = 0;
                if (nearest_player(g_player->x, g_player->y) != NULL) { ok = 0; printf("支援时地面坦克还在被瞄准!\n"); }
                for (k = 0; k < MAX_ENTITIES; k++)
                    if (g_ent[k].active && g_ent[k].type == T_TANK && g_ent[k].team == 1 && g_ent[k].spec != SPAA_SPEC) { tgtT = &g_ent[k]; break; }
                if (sup && tgtT) {
                    sup->x = g_player->x; sup->y = g_player->y - 300.0f;
                    sup->heading = 0.0f; sup->aim = 0.0f; sup->throttle = 0.4f; sup->hp = sup->maxHp = 500;
                    tgtT->x = sup->x + 170.0f; tgtT->y = sup->y;
                    tgtT->hp = tgtT->maxHp = 400; tgtT->vx = tgtT->vy = 0.0f;
                    tgtT->update = NULL;      /* 测试时让它站住不动，保证打得中 */
                    k0 = tgtT->hp;
                    s0 = g_score;
                    memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                    g_key[VK_SPACE] = 1; g_keyPrev[VK_SPACE] = 0;
                    for (j = 0; j < 45 && tgtT->active; j++) {
                        int q;
                        g_keyPrev[VK_SPACE] = g_key[VK_SPACE];
                        engine_frame(FIXED_DT);
                        for (q = 0; q < MAX_ENTITIES; q++)
                            if (g_ent[q].active && g_ent[q].type == T_BULLET && g_ent[q].team == 0) supportBul++;
                    }
                    tankHit = (k0 - tgtT->hp) + (tgtT->active ? 0 : k0);
                    printf("支援机 IL-2 扫射地面: 打出 team0 子弹=%d 敌车掉血/击毁=%d 分数+%d (必须 > 0)\n",
                           supportBul, tankHit, g_score - s0);
                    if (supportBul <= 0 || tankHit <= 0) ok = 0;
                } else { ok = 0; printf("支援测试找不到目标!\n"); }
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));

                /* 支援画面截图 */
                if (g_supPlane && g_supPlane->active) {
                    Entity *v = NULL;
                    for (k = 0; k < MAX_ENTITIES; k++)
                        if (g_ent[k].active && g_ent[k].type == T_TANK && g_ent[k].team == 1) { v = &g_ent[k]; break; }
                    g_supPlane->x = g_player->x + 190.0f; g_supPlane->y = g_player->y - 150.0f;
                    g_supPlane->heading = -0.4f; g_supPlane->aim = -0.4f; g_supPlane->throttle = 0.4f; g_supPlane->muzzle = 0.06f;
                    if (v) { v->x = g_player->x + 330.0f; v->y = g_player->y - 60.0f; v->update = NULL; }
                    g_flash = 0.0f; g_shake = 0.0f; g_shakeX = g_shakeY = 0.0f;
                    g_camX = clampf(g_player->x - WIN_W * 0.5f + 120.0f, 0.0f, g_level->worldW - WIN_W);
                    g_camY = clampf(g_player->y - WIN_H * 0.5f - 40.0f, 0.0f, g_level->worldH - WIN_H);
                    render();
                    save_bmp("selftest_support.bmp");
                }
                /* 再按 F 返航 */
                air_support_toggle();
                printf("再按F返航: airSupport=%d 支援机=%s 冷却=%.0fs (应 0/none/8)\n",
                       g_airSupport, g_supPlane ? "still" : "none", g_supCd);
                if (g_airSupport || g_supPlane || g_supCd <= 0.0f) ok = 0;
                if (nearest_player(g_player->x, g_player->y) == NULL) { ok = 0; printf("返航后地面坦克没恢复可被瞄准!\n"); }
                engine_frame(FIXED_DT);
            }
            g_planeSel = 3;
            g_gameMode = GM_TANK;
            g_numPlayers = 1;
            memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
            reset_game();
        }

        /* (9) 4.3：空战手感重调 + 炸弹/火箭弹 + 陆战固定巡逻机（2 架、很少攻击） */
        {
            int k, j;

            /* 9.1 转弯半径检查：速度 / 转向 必须够小，不然两架飞机绕圈死锁打不到人 */
            for (k = 0; k < PLANE_COUNT; k++) {
                float tr = g_planes[k].speed / g_planes[k].turn;
                printf("飞机 %-8s 转弯半径 %.0f px (必须 40~110)\n", g_planes[k].name, tr);
                if (tr < 40.0f || tr > 110.0f) ok = 0;
            }

            /* 9.2 空战真能打：用一个“普通玩家水平”的自动驾驶打 20 秒（会转向、对准就开火、贴脸投弹），
             *     3 个种子至少 2 个能活到 20 秒并且打下至少 1 架敌机 */
            {
                int pass = 0, a;
                for (a = 0; a < 3; a++) {
                    int kills0, alive20 = 0;
                    srand(4000 + a * 77);
                    g_gameMode = GM_AIR; g_numPlayers = 1; g_levelIdx = a; g_planeSel = 3;
                    g_menu = 0;
                    reset_game();
                    kills0 = g_kills;
                    for (j = 0; j < 20 * 60 && g_airPlayer; j++) {
                        Entity *t = NULL;
                        float bd = 1e9f, diff;
                        memcpy(g_keyPrev, g_key, sizeof(g_key));
                        memset(g_key, 0, sizeof(g_key));
                        for (k = 0; k < MAX_ENTITIES; k++) {
                            Entity *e = &g_ent[k];
                            if (e->active && e->type == T_PLANE && e->team == 1) {
                                float d = lenf(e->x - g_airPlayer->x, e->y - g_airPlayer->y);
                                if (d < bd) { bd = d; t = e; }
                            }
                        }
                        if (g_airPlayer && t) {
                            float want = atan2f(t->y + t->vy * 0.10f - g_airPlayer->y,
                                                t->x + t->vx * 0.10f - g_airPlayer->x);
                            diff = want - g_airPlayer->heading;
                            while (diff >  PI_F) diff -= 2.0f * PI_F;
                            while (diff < -PI_F) diff += 2.0f * PI_F;
                            if (diff > 0.06f) g_key['D'] = 1;
                            else if (diff < -0.06f) g_key['A'] = 1;
                            if (fabsf(diff) < 0.22f && bd < 380.0f) g_key[VK_SPACE] = 1;
                            g_key['W'] = 1;
                            if (bd < 110.0f && g_airPlayer->bombCd <= 0.0f) g_key['Q'] = 1;
                            if (j % 200 == 0 && bd < 300.0f) g_key['E'] = 1;
                        }
                        g_mouseDown = 0;
                        engine_frame(FIXED_DT);
                        if (!g_airPlayer || g_state) break;
                        if (j == 20 * 60 - 1) alive20 = 1;
                    }
                    printf("  空战试打 #%d (地图 %d): 20秒时%s  击杀 %d  分数 %d\n",
                           a + 1, a + 1, alive20 ? "还活着" : "被击落", g_kills - kills0, g_score);
                    if (alive20 && g_kills - kills0 >= 1) pass++;
                }
                printf("空战试打通过轮数: %d/3 (必须 >= 2)\n", pass);
                if (pass < 2) ok = 0;
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
            }

            /* 9.3 飞机机炮从树/楼房上方飞过：airShot 子弹不会被地面墙挡住；普通坦克炮弹照样会被挡 */
            {
                int airAlive = -1, wallX = -1, wallY = -1;
                srand(2026);
                g_gameMode = GM_AIR; g_numPlayers = 1; g_levelIdx = 0; g_planeSel = 3; g_menu = 0;
                reset_game();
                for (k = 0; k < g_wallCount; k++) {
                    if (g_wall[k].kind == K_TREE || g_wall[k].kind == K_BUILDING) {
                        wallX = (int)(g_wall[k].x + g_wall[k].w * 0.5f);
                        wallY = (int)(g_wall[k].y + g_wall[k].h * 0.5f);
                        break;
                    }
                }
                if (wallX > 0 && g_airPlayer) {
                    Entity *b = spawn(T_BULLET);
                    if (b) {
                        b->x = wallX - 30.0f; b->y = wallY;
                        b->vx = 600.0f; b->vy = 0.0f;
                        b->r = 3.6f; b->life = 1.0f; b->team = 0; b->damage = 6.0f;
                        b->airShot = 1; b->color = RGB32(255, 236, 150); b->update = upd_bullet;
                        for (j = 0; j < 12; j++) engine_frame(FIXED_DT);
                        airAlive = b->active;
                        printf("飞机机炮飞过树/楼房上方: %s (必须还活着)\n", b->active ? "YES" : "NO");
                        if (!b->active) ok = 0;
                    }
                }
                (void)airAlive;
            }

            /* 9.4 炸弹：空战里俯冲到防空车头顶按 Q，防空车必须掉血或被炸毁 */
            {
                Entity *aa = NULL;
                int hp0;
                srand(2026);
                g_gameMode = GM_AIR; g_numPlayers = 1; g_levelIdx = 0; g_planeSel = 3; g_menu = 0;
                reset_game();
                for (k = 0; k < MAX_ENTITIES; k++)
                    if (g_ent[k].active && g_ent[k].type == T_TANK && g_ent[k].spec == SPAA_SPEC) { aa = &g_ent[k]; break; }
                if (aa && g_airPlayer) {
                    g_airPlayer->x = clampf(aa->x - 150.0f, 60.0f, g_level->worldW - 60.0f);
                    g_airPlayer->y = aa->y;
                    g_airPlayer->heading = 0.0f; g_airPlayer->aim = 0.0f; g_airPlayer->throttle = 0.85f;
                    g_airPlayer->hp = g_airPlayer->maxHp = 999;
                    g_airPlayer->vx = 250.0f; g_airPlayer->vy = 0.0f;
                    hp0 = aa->hp;
                    memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                    aa->pid = 4321;          /* 打个记号：被打掉后这个槽会被新防空车复用，靠它区分是不是同一辆 */
                    g_key['Q'] = 1; g_keyPrev['Q'] = 0;
                    engine_frame(FIXED_DT);            /* 这一帧按 Q：掉一颗 */
                    g_key['Q'] = 0; g_keyPrev['Q'] = 0; /* 松手，不再按 */
                    for (j = 1; j < 75 && g_state == 0; j++) engine_frame(FIXED_DT);
                    {
                        int gone = (!aa->active || aa->pid != 4321);
                        int dmgDone = gone ? hp0 : hp0 - aa->hp;
                        printf("空战俯冲投弹(Q): 防空车掉血/击毁=%d (必须 > 0)\n", dmgDone);
                        if (dmgDone <= 0) ok = 0;
                    }
                } else { ok = 0; printf("炸弹测试找不到防空车!\n"); }
            }

            /* 9.5 火箭弹：按 E 齐射，命中防空车必须掉血 */
            {
                Entity *aa = NULL;
                int hp0;
                srand(2026);
                g_gameMode = GM_AIR; g_numPlayers = 1; g_levelIdx = 0; g_planeSel = 3; g_menu = 0;
                reset_game();
                for (k = 0; k < MAX_ENTITIES; k++)
                    if (g_ent[k].active && g_ent[k].type == T_TANK && g_ent[k].spec == SPAA_SPEC) { aa = &g_ent[k]; break; }
                if (aa && g_airPlayer) {
                    g_airPlayer->x = clampf(aa->x - 230.0f, 60.0f, g_level->worldW - 60.0f);
                    g_airPlayer->y = aa->y;
                    g_airPlayer->heading = 0.0f; g_airPlayer->aim = 0.0f; g_airPlayer->throttle = 0.85f;
                    g_airPlayer->hp = g_airPlayer->maxHp = 999;
                    g_airPlayer->vx = 200.0f; g_airPlayer->vy = 0.0f;
                    hp0 = aa->hp;
                    aa->pid = 4321;
                    memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                    g_key['E'] = 1; g_keyPrev['E'] = 0;
                    engine_frame(FIXED_DT);            /* 这一帧按 E：齐射 */
                    g_key['E'] = 0; g_keyPrev['E'] = 0; /* 松手 */
                    for (j = 1; j < 50 && g_state == 0; j++) engine_frame(FIXED_DT);
                    {
                        int gone = (!aa->active || aa->pid != 4321);
                        int dmgDone = gone ? hp0 : hp0 - aa->hp;
                        printf("空战火箭弹齐射(E): 防空车掉血/击毁=%d (必须 > 0)\n", dmgDone);
                        if (dmgDone <= 0) ok = 0;
                    }
                } else { ok = 0; printf("火箭弹测试找不到防空车!\n"); }
            }

            /* 9.6 陆战固定巡逻机：开局正好 2 架；平时不丢炸弹；逼它进入攻击后丢 1 颗就回去巡逻（冷却 >= 15 秒 = 很少攻击）；
             *     玩家叫支援机时它们变成拦截机；被打下来后能补回 2 架 */
            {
                int patrol = 0, bombs = 0, dropT = -1;
                Entity *pl1 = NULL, *sup = NULL, *pt = NULL;
                srand(2026);
                g_gameMode = GM_TANK; g_numPlayers = 1; g_levelIdx = 0; g_planeSel = 3; g_menu = 0;
                reset_game();
                for (k = 0; k < MAX_ENTITIES; k++) {
                    Entity *e = &g_ent[k];
                    if (e->active && e->type == T_PLANE && e->team == 1) {
                        patrol++;
                        if (!pl1) pl1 = e;
                        if (!pt && e->update == upd_plane_patrol) pt = e;
                    }
                }
                printf("陆战开局巡逻机数量: %d (应为 %d)\n", patrol, MAX_PATROL_PLANES);
                if (patrol != MAX_PATROL_PLANES) ok = 0;
                if (!pt) { ok = 0; printf("巡逻机没挂巡逻 AI!\n"); }

                /* 安静 6 秒：不应该有炸弹 */
                g_player->hp = 999; g_player->maxHp = 999; g_pHp[0] = 999; g_pMaxHp[0] = 999;
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                for (j = 0; j < 6 * 60; j++) {
                    int q;
                    engine_frame(FIXED_DT);
                    for (q = 0; q < MAX_ENTITIES; q++)
                        if (g_ent[q].active && g_ent[q].type == T_BULLET && g_ent[q].bomb) bombs++;
                }
                printf("陆战开局 6 秒内巡逻机投弹: %d (应为 0，很少攻击)\n", bombs);
                if (bombs != 0) ok = 0;

                /* 强制一次攻击：把两架巡逻机挪到玩家附近并清空倒计时，8 秒内必须丢出 1 颗，丢完回去巡逻且冷却 >= 15 秒 */
                bombs = 0;
                if (pt && g_player) {
                    int q, nP = 0;
                    for (k = 0; k < MAX_ENTITIES; k++) {
                        Entity *e = &g_ent[k];
                        if (!e->active || e->team != 1 || e->update != upd_plane_patrol) continue;
                        e->x = clampf(g_player->x - 320.0f + nP * 80.0f, 100.0f, g_level->worldW - 100.0f);
                        e->y = g_player->y + (nP ? 40.0f : -40.0f);
                        e->heading = atan2f(g_player->y - e->y, g_player->x - e->x);
                        e->auxCd = 0.02f; e->aiState = 0; e->aiLife = 0.0f; e->bombCd = 0.0f; e->cooldown = 0.5f;
                        nP++;
                    }
                    for (j = 0; j < 8 * 60 && bombs == 0; j++) {
                        engine_frame(FIXED_DT);
                        for (q = 0; q < MAX_ENTITIES; q++)
                            if (g_ent[q].active && g_ent[q].type == T_BULLET && g_ent[q].bomb && g_ent[q].fuse > 0.50f) { bombs++; dropT = j; break; }
                    }
                    printf("强制巡逻机攻击: 8 秒内投出炸弹=%d (必须 = 1)  第 %.1f 秒投下\n", bombs, dropT / 60.0f);
                    if (bombs != 1) ok = 0;
                    /* 投完弹后那架飞机应该已经回到巡逻状态，并且下次攻击冷却 >= 15 秒 */
                    {
                        Entity *dropper = NULL;
                        for (k = 0; k < MAX_ENTITIES; k++)
                            if (g_ent[k].active && g_ent[k].team == 1 && g_ent[k].update == upd_plane_patrol) { dropper = &g_ent[k]; if (dropper->aiState == 0 && dropper->auxCd > 14.0f) break; }
                        printf("投弹后巡逻机状态: aiState=%d 下次攻击冷却=%.1fs (应 0 且 >= 15s)\n",
                               dropper ? dropper->aiState : -1, dropper ? dropper->auxCd : -1.0f);
                        if (!dropper || dropper->aiState != 0 || dropper->auxCd < 14.0f) ok = 0;
                    }
                }

                /* 支援机上天：巡逻机变拦截机，数量仍固定 2 架，会朝玩家飞机开火 */
                air_support_toggle();
                sup = g_supPlane;
                if (sup) {
                    int foeBul = 0, still2 = 0;
                    for (j = 0; j < 5 * 60; j++) {
                        int q;
                        engine_frame(FIXED_DT);
                        for (q = 0; q < MAX_ENTITIES; q++)
                            if (g_ent[q].active && g_ent[q].type == T_BULLET && g_ent[q].team == 1 && !g_ent[q].flak) foeBul++;
                    }
                    for (k = 0; k < MAX_ENTITIES; k++)
                        if (g_ent[k].active && g_ent[k].type == T_PLANE && g_ent[k].team == 1) still2++;
                    printf("支援机上天 5 秒: 巡逻机数量=%d (应仍为 2)  对空子弹帧计数=%d (应 > 0，会来拦截)\n", still2, foeBul);
                    if (still2 != MAX_PATROL_PLANES || foeBul <= 0) ok = 0;
                    air_support_toggle();
                } else { ok = 0; printf("支援机没起飞!\n"); }

                /* 打下来一架：加分，8~10 秒内补回 2 架，而且不会超过 2 架 */
                {
                    Entity *vic = NULL;
                    int before = g_kills, back = 0, over = 0;
                    for (k = 0; k < MAX_ENTITIES; k++)
                        if (g_ent[k].active && g_ent[k].type == T_PLANE && g_ent[k].team == 1) { vic = &g_ent[k]; break; }
                    if (vic) destroy_plane(vic);
                    if (g_kills != before + 1) ok = 0;
                    for (j = 0; j < 12 * 60 && !back; j++) {
                        int cnt = 0, q;
                        engine_frame(FIXED_DT);
                        for (q = 0; q < MAX_ENTITIES; q++)
                            if (g_ent[q].active && g_ent[q].type == T_PLANE && g_ent[q].team == 1) cnt++;
                        if (cnt > MAX_PATROL_PLANES) over = 1;
                        if (cnt == MAX_PATROL_PLANES) back = 1;
                    }
                    printf("击落 1 架巡逻机: 击杀+1=%d  12秒内补回2架=%s  全程超过2架=%s\n",
                           (g_kills - before) == 1, back ? "YES" : "NO", over ? "YES" : "NO");
                    if (!back || over) ok = 0;
                }

                /* 9.7 新的空战截图：P-51 开火 + 火箭弹齐射 + 炸弹刚扔下 + 屏幕外敌机指示箭头 */
                srand(2026);
                g_planeSel = 3; g_gameMode = GM_AIR; g_numPlayers = 1; g_levelIdx = 0; g_menu = 0;
                reset_game();
                if (g_airPlayer) {
                    Entity *foe1 = NULL, *foe2 = NULL, *foe3 = NULL, *aaT = NULL;
                    int fidx = 0;
                    g_airPlayer->hp = g_airPlayer->maxHp = (int)g_planes[g_airPlayer->spec].hp;
                    g_airPlayer->heading = -0.25f; g_airPlayer->aim = g_airPlayer->heading;
                    g_airPlayer->throttle = 0.9f;
                    for (k = 0; k < MAX_ENTITIES; k++) {
                        Entity *e = &g_ent[k];
                        if (!e->active) continue;
                        if (e->type == T_PLANE && e->team == 1) {
                            if (fidx == 0) foe1 = e; else if (fidx == 1) foe2 = e; else if (fidx == 2) foe3 = e;
                            fidx++;
                        } else if (e->type == T_TANK && e->spec == SPAA_SPEC && !aaT) aaT = e;
                    }
                    if (foe1) { foe1->x = g_airPlayer->x + 250.0f; foe1->y = g_airPlayer->y - 110.0f; foe1->heading = 2.3f; foe1->aiLife = 3.0f; foe1->hp = (int)(foe1->maxHp * 0.55f); }
                    if (foe2) { foe2->x = g_airPlayer->x + 900.0f; foe2->y = g_airPlayer->y + 420.0f; }   /* 屏幕外：显示指示箭头 */
                    if (foe3) { foe3->x = g_airPlayer->x - 820.0f; foe3->y = g_airPlayer->y - 360.0f; }
                    if (aaT) { aaT->x = g_airPlayer->x - 190.0f; aaT->y = g_airPlayer->y + 185.0f; aaT->aim = atan2f(g_airPlayer->y - aaT->y, g_airPlayer->x - aaT->x); }
                    g_pNoticeT[0] = 1.6f;
                    snprintf(g_pNotice[0], sizeof(g_pNotice[0]), "AIR COMBAT - P-51 (1942)");
                    g_pNoticeCol[0] = COLOR_ACCENT;
                    g_flash = 0.0f; g_shake = 0.0f; g_shakeX = g_shakeY = 0.0f;
                    g_airPlayer->muzzle = 0.065f; g_airPlayer->cooldown = 0.02f;
                    g_mouseDown = 1; g_mousePrev = 0;
                    engine_frame(FIXED_DT);
                    g_mouseDown = 0; g_mousePrev = 0;
                    g_airPlayer->rocketCd = 0.0f;
                    plane_fire_rockets(g_airPlayer);       /* 火箭弹刚射出去 */
                    bomb_drop(g_airPlayer);                /* 炸弹刚扔下去（还没落地） */
                    for (k = 0; k < 5; k++) engine_frame(FIXED_DT);   /* 让火箭弹/炸弹往前飞一小段，画面上看得见 */
                    g_flash = 0.0f; g_shake = 0.0f; g_shakeX = g_shakeY = 0.0f;
                    g_camX = clampf(g_airPlayer->x - WIN_W * 0.5f + 50.0f, 0.0f, g_level->worldW - WIN_W);
                    g_camY = clampf(g_airPlayer->y - WIN_H * 0.5f - 15.0f, 0.0f, g_level->worldH - WIN_H);
                    render();
                    save_bmp("selftest_air.bmp");
                    printf("空战状态[air] "); ok = check_invariants("air") && ok;
                }

                /* 9.8 新的支援截图：IL-2 投弹 + 巡逻机 ATTACK RUN 光环 */
                srand(2026);
                g_planeSel = 4; g_gameMode = GM_TANK; g_numPlayers = 1; g_levelIdx = 0; g_menu = 0;
                reset_game();
                if (g_player) {
                    Entity *v = NULL, *pat = NULL;
                    g_player->hp = 500; g_player->maxHp = 500; g_pHp[0] = 500; g_pMaxHp[0] = 500;
                    air_support_toggle();
                    if (g_supPlane) {
                        for (k = 0; k < MAX_ENTITIES; k++)
                            if (g_ent[k].active && g_ent[k].type == T_TANK && g_ent[k].team == 1) { v = &g_ent[k]; break; }
                        for (k = 0; k < MAX_ENTITIES; k++)
                            if (g_ent[k].active && g_ent[k].type == T_PLANE && g_ent[k].team == 1) { pat = &g_ent[k]; break; }
                        g_supPlane->x = g_player->x + 170.0f; g_supPlane->y = g_player->y - 160.0f;
                        g_supPlane->heading = 0.35f; g_supPlane->aim = 0.35f; g_supPlane->throttle = 0.5f;
                        g_supPlane->muzzle = 0.06f; g_supPlane->vx = 120.0f; g_supPlane->vy = 40.0f;
                        if (v) { v->x = g_player->x + 430.0f; v->y = g_player->y - 80.0f; v->update = NULL; }
                        if (pat) {
                            pat->x = g_player->x - 210.0f; pat->y = g_player->y - 200.0f;
                            pat->heading = 0.2f; pat->aiState = 1; pat->aiLife = 5.0f; pat->auxCd = 4.0f;
                            pat->update = upd_plane_patrol;
                        }
                        bomb_drop(g_supPlane);
                        engine_frame(FIXED_DT);
                        g_flash = 0.0f; g_shake = 0.0f; g_shakeX = g_shakeY = 0.0f;
                        g_camX = clampf(g_player->x - WIN_W * 0.5f + 110.0f, 0.0f, g_level->worldW - WIN_W);
                        g_camY = clampf(g_player->y - WIN_H * 0.5f - 50.0f, 0.0f, g_level->worldH - WIN_H);
                        render();
                        save_bmp("selftest_support.bmp");
                        air_support_toggle();
                    }
                }
                g_planeSel = 3; g_gameMode = GM_TANK; g_numPlayers = 1; g_levelIdx = 0; g_menu = 0;
                srand(2026);
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                reset_game();
            }
        }
    }

/* ============================================================
         * 10. 4.4 自检：更大的地图 / 全武器威力上调 / CM25 慢速制导导弹 /
         *     履带惯性物理（滑行、侧滑、后坐力、空气阻力）/ 8 种载具新外观
         * ============================================================ */
        printf("\n===== 10. 4.4 新内容自检 =====\n");
        {
            int i10, f10;
            float ox10, oy10;
            Entity *pl10;

            srand(2026);
            g_planeSel = 3; g_gameMode = GM_TANK; g_numPlayers = 1; g_levelIdx = 0; g_menu = 0;
            memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
            g_mouseDown = 0; g_mousePrev = 0;
            reset_game();
            pl10 = g_player;

            /* 10.1 地图尺寸 + 障碍数量 */
            {
                int wOk = (g_level->worldW >= 4900.0f && g_level->worldH >= 3400.0f &&
                           g_wallCount <= MAX_WALLS && g_tuftCount <= MAX_TUFT);
                printf("10.1 地图[%s]: %.0fx%.0f (4.3 是 2600x1800，要求 >=4900x3400) | 障碍 %d/%d  草丛 %d/%d\n",
                       g_level->name, g_level->worldW, g_level->worldH,
                       g_wallCount, MAX_WALLS, g_tuftCount, MAX_TUFT);
                printf("  %s\n", wOk ? "[PASS] 地图尺寸与障碍数量达标" : "[FAIL] 地图尺寸不达标");
                if (!wOk) ok = 0;
            }

            /* 10.2 全武器威力上调（玩家 8 车 / 敌方 8 车 / 6 架飞机的机炮、炸弹、火箭） */
            {
                /* 4.8：补齐 T-34/85、虎式、59 式（下标 8 / 9 / 10） */
                static const float needP[VEHICLE_COUNT]   = { 13.0f, 26.0f, 50.0f, 72.0f, 10.0f, 18.0f, 165.0f, 8.0f,
                                                              30.0f, 60.0f, 40.0f };
                static const float needE[VEHICLE_COUNT]   = { 9.0f, 17.0f, 33.0f, 42.0f, 7.0f, 12.0f, 68.0f, 5.5f,
                                                              16.0f, 34.0f, 25.0f };
                static const float needGun[PLANE_COUNT]   = { 6.5f, 7.5f, 5.0f, 7.5f, 9.0f, 7.5f };
                static const float needBomb[PLANE_COUNT]  = { 135.0f, 130.0f, 120.0f, 165.0f, 200.0f, 175.0f };
                static const float needRk[PLANE_COUNT]    = { 70.0f, 65.0f, 60.0f, 75.0f, 105.0f, 80.0f };
                int wOk = 1, q;
                for (q = 0; q < VEHICLE_COUNT; q++) {
                    if (g_playerSpecs[q].damage < needP[q] - 0.01f) wOk = 0;
                    if (g_specs[q].damage < needE[q] - 0.01f) wOk = 0;
                }
                for (q = 0; q < PLANE_COUNT; q++) {
                    if (g_planes[q].damage < needGun[q] - 0.01f) wOk = 0;
                    if (g_planes[q].bombDmg < needBomb[q] - 0.01f) wOk = 0;
                    if (g_planes[q].rocketDmg < needRk[q] - 0.01f) wOk = 0;
                }
                printf("10.2 玩家伤害: 轻%.0f 中%.0f 重%.0f 狙%.0f 步战%.0f BMPT%.0f CM25 %.0f 防空%.0f\n",
                       g_playerSpecs[0].damage, g_playerSpecs[1].damage, g_playerSpecs[2].damage,
                       g_playerSpecs[3].damage, g_playerSpecs[4].damage, g_playerSpecs[5].damage,
                       g_playerSpecs[6].damage, g_playerSpecs[7].damage);
                printf("     敌方伤害: 轻%.0f 中%.0f 重%.0f 狙%.0f 步战%.0f BMPT%.0f CM25 %.0f 防空%.1f\n",
                       g_specs[0].damage, g_specs[1].damage, g_specs[2].damage, g_specs[3].damage,
                       g_specs[4].damage, g_specs[5].damage, g_specs[6].damage, g_specs[7].damage);
                printf("     飞机(机炮/炸弹/火箭): ");
                for (q = 0; q < PLANE_COUNT; q++)
                    printf("%s %.1f/%.0f/%.0f  ", g_planes[q].name, g_planes[q].damage,
                           g_planes[q].bombDmg, g_planes[q].rocketDmg);
                printf("\n");
                printf("  %s\n", wOk ? "[PASS] 全部武器威力高于 4.3 数值表" : "[FAIL] 有武器伤害没达到 4.4 数值");
                if (!wOk) ok = 0;

                /* CM25 导弹速度：玩家 230、敌方 215，都明显慢于 4.3（原 520/400） */
                {
                    int sOk = (g_playerSpecs[CM25_SPEC].bulletSpeed <= 260.0f &&
                               g_specs[CM25_SPEC].bulletSpeed <= 260.0f &&
                               g_playerSpecs[CM25_SPEC].bulletSpeed < 300.0f);
                    printf("10.2b CM25 导弹初速: 玩家 %.0f 敌方 %.0f (上限 260，4.3 是 400+)  %s\n",
                           g_playerSpecs[CM25_SPEC].bulletSpeed, g_specs[CM25_SPEC].bulletSpeed,
                           sOk ? "[PASS]" : "[FAIL]");
                    if (!sOk) ok = 0;
                }
            }

            /* 10.3 CM25 导弹端到端：故意打偏 → 准星牵着拐弯 → 命中大爆炸 + 高伤害 */
            {
                Entity *dummy = NULL, *msl = NULL;
                float hpBefore = 0.0f, sp0 = 0.0f, maxSp = 0.0f, ang0 = 0.0f, angMax = 0.0f;
                int frames = 0, hit = 0, turnedOk = 0, accelOk = 0, capOk = 0, dmgOk = 0;
                int gy, gx, s;
                ox10 = -1.0f; oy10 = -1.0f;
                /* 找一条横向 560 像素内没有任何障碍物的空跑道（导弹走这条线不会被树/楼挡住） */
                for (gy = 200; gy < (int)g_level->worldH - 200 && ox10 < 0.0f; gy += 60) {
                    for (gx = 200; gx < (int)g_level->worldW - 760 && ox10 < 0.0f; gx += 60) {
                        int good = 1;
                        for (s = 0; s <= 560; s += 14) {
                            float fx = (float)gx + (float)s, fy = (float)gy;
                            if (point_in_wall(fx, fy) || point_in_wall(fx, fy + 34.0f) || point_in_wall(fx, fy - 34.0f)) { good = 0; break; }
                        }
                        if (good) { ox10 = (float)gx; oy10 = (float)gy; }
                    }
                }
                if (ox10 < 0.0f) { printf("  [FAIL] 地图上找不到 560 像素的空跑道\n"); ok = 0; }

                player_switch_vehicle(CM25_SPEC);
                pl10 = g_player;
                printf("10.3 换了 CM25: 玩家车型=%d 伤害=%.0f 初速=%.0f 冷却=%.2fs\n",
                       pl10 ? pl10->spec : -1, g_playerSpecs[CM25_SPEC].damage,
                       g_playerSpecs[CM25_SPEC].bulletSpeed, g_playerSpecs[CM25_SPEC].fireCd);

                /* 冻结所有 AI，只留一辆敌车当固定靶 */
                for (i10 = 0; i10 < MAX_ENTITIES; i10++) {
                    Entity *e = &g_ent[i10];
                    if (!e->active || e == pl10) continue;
                    if (e->type == T_TANK && e->team == 1 && !e->ally && !dummy) dummy = e;
                    else e->active = 0;
                }
                if (ox10 >= 0.0f && dummy && pl10) {
                    dummy->update = NULL; dummy->vx = dummy->vy = 0.0f;
                    dummy->type = T_TANK; dummy->active = 1; dummy->team = 1;
                    dummy->x = ox10 + 300.0f; dummy->y = oy10 + 40.0f;
                    dummy->r = g_specs[dummy->spec].radius;
                    dummy->hp = dummy->maxHp = 4000;
                    dummy->hurt = 0.0f;
                    hpBefore = (float)dummy->hp;

                    pl10->x = ox10; pl10->y = oy10;
                    pl10->r = g_specs[pl10->spec].radius;
                    pl10->vx = pl10->vy = 0.0f; pl10->heading = 0.0f; pl10->aim = 0.0f;
                    pl10->cooldown = 0.0f;
                    pl10->modHp[MOD_GUN] = pl10->modMax[MOD_GUN];
                    pl10->modHp[MOD_AMMO] = pl10->modMax[MOD_AMMO];
                    g_camX = clampf(ox10 - 380.0f, 0.0f, g_level->worldW - WIN_W);
                    g_camY = clampf(oy10 - 350.0f, 0.0f, g_level->worldH - WIN_H);

                    /* 第一枪故意瞄偏：鼠标点在靶子左上方向（和靶子方向差 0.7 弧度以上） */
                    g_mouseX = (int)(ox10 + 120.0f - g_camX);
                    g_mouseY = (int)(oy10 - 150.0f - g_camY);
                    g_mouseDown = 1; g_mousePrev = 0;
                    engine_frame(FIXED_DT);
                    g_mouseDown = 0; g_mousePrev = 0;

                    for (i10 = 0; i10 < MAX_ENTITIES; i10++) {
                        Entity *e = &g_ent[i10];
                        if (e->active && e->type == T_BULLET && e->missile && e->team == 0) { msl = e; break; }
                    }
                    if (msl) {
                        ang0 = atan2f(msl->vy, msl->vx);
                        angMax = ang0;
                        sp0 = lenf(msl->vx, msl->vy);
                        maxSp = sp0;
                    }
                    /* 之后每一帧准星都钉在靶子身上：导弹应该被准星牵着拐过去 */
                    for (f10 = 0; f10 < 480 && msl; f10++) {
                        Entity *cur = NULL;
                        if (!msl->active) break;
                        g_mouseX = (int)(dummy->x - g_camX);
                        g_mouseY = (int)(dummy->y - g_camY);
                        g_mouseDown = 0; g_mousePrev = 0;
                        engine_frame(FIXED_DT);
                        frames++;
                        for (i10 = 0; i10 < MAX_ENTITIES; i10++) {
                            Entity *e = &g_ent[i10];
                            if (e->active && e->type == T_BULLET && e->missile && e->team == 0) { cur = e; break; }
                        }
                        if (!cur) break;
                        {
                            float sp = lenf(cur->vx, cur->vy);
                            float an = atan2f(cur->vy, cur->vx);
                            float d0 = fabsf(angMax - ang0), d1 = fabsf(an - ang0);
                            if (sp > maxSp) maxSp = sp;
                            if (d1 > d0) angMax = an;
                        }
                    }
                    hit = (dummy->hp < dummy->maxHp) ? 1 : 0;
                    turnedOk = (fabsf(angMax - ang0) > 0.30f);
                    accelOk = (sp0 > 0.0f && maxSp > sp0 + 2.0f);
                    capOk = (maxSp <= g_playerSpecs[CM25_SPEC].bulletSpeed * 1.45f * 1.02f);
                    dmgOk = (hit && hpBefore - (float)dummy->hp >= 140.0f);
                    printf("      发射出导弹=%s 初速%.0f → 最高速%.0f (封顶%.0f) 转向角%.2f→%.2f rad 飞了%d帧\n",
                           msl ? "YES" : "NO", sp0, maxSp, g_playerSpecs[CM25_SPEC].bulletSpeed * 1.45f,
                           ang0, angMax, frames);
                    printf("      靶车血量 %.0f → %.0f (掉 %.0f)  %s %s %s %s\n",
                           hpBefore, (float)dummy->hp, hpBefore - (float)dummy->hp,
                           turnedOk ? "[拐弯PASS]" : "[拐弯FAIL]",
                           accelOk ? "[加速PASS]" : "[加速FAIL]",
                           capOk ? "[限速PASS]" : "[限速FAIL]",
                           dmgOk ? "[威力PASS]" : "[威力FAIL]");
                    if (!msl || !turnedOk || !accelOk || !capOk || !dmgOk) ok = 0;
                }
            }

            /* 10.4 履带惯性物理：加速 → 松手滑行减速 / 转向时车体先转、速度还带着惯性侧滑 / 开炮后坐力 / 子弹空气阻力 */
            {
                float spA, spB, vxBefore, sp0b, spBul;
                Entity *bul = NULL;
                static Wall wkeep[MAX_WALLS];   /* 4.7：惯性测试临时搬走的障碍存这里，测完还原 */
                int wkn = 0, wk;
                srand(2026);
                g_planeSel = 3; g_gameMode = GM_TANK; g_numPlayers = 1; g_levelIdx = 0; g_menu = 0;
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_mouseDown = 0; g_mousePrev = 0;
                reset_game();
                pl10 = g_player;
                for (i10 = 0; i10 < MAX_ENTITIES; i10++) {
                    Entity *e = &g_ent[i10];
                    if (!e->active || e == pl10) continue;
                    e->update = NULL; e->vx = e->vy = 0.0f;
                    e->x = g_level->worldW - 40.0f; e->y = g_level->worldH - 40.0f;   /* 全部挪到地图右下角停着，别挡在测试跑道上 */
                }
                /* 把玩家放到 10.3 找到的空跑道起点，朝右 */
                if (ox10 >= 0.0f && pl10) {
                    pl10->x = ox10; pl10->y = oy10; pl10->vx = pl10->vy = 0.0f;
                    pl10->heading = 0.0f; pl10->aim = 0.0f; pl10->cooldown = 0.0f;
                    pl10->modHp[MOD_ENGINE] = pl10->modMax[MOD_ENGINE];
                    pl10->modHp[MOD_TRACKS] = pl10->modMax[MOD_TRACKS];
                    pl10->modHp[MOD_GUN] = pl10->modMax[MOD_GUN];
                    g_camX = clampf(ox10 - 380.0f, 0.0f, g_level->worldW - WIN_W);
                    g_camY = clampf(oy10 - 350.0f, 0.0f, g_level->worldH - WIN_H);
                    g_mouseX = (int)(pl10->x + 200.0f - g_camX);
                    g_mouseY = (int)(pl10->y - g_camY);
                    /* 4.7：地图放大 + 树石变密以后，跑道上也会长出障碍，滑行会被树挡停。
                     * 这一段只测物理惯性：先把测试点周围 2600x1520 的障碍临时搬走，
                     * 并把敌车上限设为 0（免得刷一辆车停在跑道上撞停玩家），测完在下面还原。 */
                    {
                        int wNew = 0;
                        for (wk = 0; wk < g_wallCount; wk++) wkeep[wk] = g_wall[wk];
                        wkn = g_wallCount;
                        for (wk = 0; wk < wkn; wk++) {
                            float cxw = wkeep[wk].x + wkeep[wk].w * 0.5f;
                            float cyw = wkeep[wk].y + wkeep[wk].h * 0.5f;
                            if (fabsf(cxw - ox10) < 1300.0f && fabsf(cyw - oy10) < 760.0f) continue;
                            g_wall[wNew++] = wkeep[wk];
                        }
                        g_wallCount = wNew;
                        g_enemyMax = 0;
                    }

                    /* A) 按住 D 1.2 秒加速 */
                    g_key['D'] = 1; g_keyPrev['D'] = 0;
                    for (f10 = 0; f10 < 72; f10++) { g_keyPrev['D'] = g_key['D']; engine_frame(FIXED_DT); }
                    spA = lenf(pl10->vx, pl10->vy);
                    /* B) 松手 0.5 秒：滑行减速（不是急刹） */
                    g_key['D'] = 0; g_key['A'] = 0; g_key['W'] = 0; g_key['S'] = 0;
                    for (f10 = 0; f10 < 30; f10++) engine_frame(FIXED_DT);
                    spB = lenf(pl10->vx, pl10->vy);
                    printf("10.4a 滑行制动: 油门1.2s后 %.0f px/s → 松手0.5s后 %.0f px/s (留 %.0f%%，不是瞬间停死)\n",
                           spA, spB, spA > 1.0f ? spB / spA * 100.0f : 0.0f);
                    if (!(spA > 60.0f && spB < spA * 0.68f && spB > spA * 0.15f)) { printf("  [FAIL] 滑行减速不正常\n"); ok = 0; }
                    else printf("  [PASS] 有惯性滑行，松手逐渐减速\n");

                    /* C) 还在往右滑时按 W 掉头：车体先转、车还带着向右的惯性（侧滑/履带抓地） */
                    {
                        float vxB, hdB, vxC, hdC;
                        g_key['W'] = 1; g_keyPrev['W'] = 0;
                        for (f10 = 0; f10 < 10; f10++) engine_frame(FIXED_DT);
                        hdB = pl10->heading; vxB = pl10->vx;
                        for (f10 = 0; f10 < 40; f10++) engine_frame(FIXED_DT);
                        hdC = pl10->heading; vxC = pl10->vx;
                        printf("10.4b 转向惯性: 按W 10帧 车头 %.2f rad、vx 还 %.0f | 50帧 车头 %.2f rad、vx %.0f\n",
                               hdB, vxB, hdC, vxC);
                        if (!(hdB < -0.10f && vxB > 30.0f && hdC < -0.9f)) { printf("  [FAIL] 转向惯性/侧滑不正常\n"); ok = 0; }
                        else printf("  [PASS] 车体转向有过程，速度不会瞬间跟着车头掉头（侧滑抓地）\n");
                        g_key['W'] = 0;
                    }

                    /* D) 开炮后坐力 + 子弹空气阻力 */
                    pl10->vx = pl10->vy = 0.0f; pl10->heading = 0.0f; pl10->aim = 0.0f; pl10->cooldown = 0.0f;
                    pl10->x = ox10; pl10->y = oy10;
                    g_key['D'] = 0; g_key['W'] = 0;
                    g_mouseX = (int)(pl10->x + 220.0f - g_camX);
                    g_mouseY = (int)(pl10->y - g_camY);
                    vxBefore = pl10->vx;
                    g_mouseDown = 1; g_mousePrev = 0;
                    engine_frame(FIXED_DT);
                    g_mouseDown = 0; g_mousePrev = 0;
                    printf("10.4c 后坐力: 开炮前 vx=%.1f → 开炮后 vx=%.1f (往后退了 %.1f)\n",
                           vxBefore, pl10->vx, vxBefore - pl10->vx);
                    if (!(pl10->vx < vxBefore - 5.0f)) { printf("  [FAIL] 没有后坐力\n"); ok = 0; }
                    else printf("  [PASS] 开炮把车往后顶了一下\n");

                    for (i10 = 0; i10 < MAX_ENTITIES; i10++) {
                        Entity *e = &g_ent[i10];
                        if (e->active && e->type == T_BULLET && e->team == 0 && !e->missile) { bul = e; break; }
                    }
                    if (bul) {
                        sp0b = lenf(bul->vx, bul->vy);
                        spBul = sp0b;
                        for (f10 = 0; f10 < 24 && bul->active; f10++) {
                            engine_frame(FIXED_DT);
                            if (bul->active) spBul = lenf(bul->vx, bul->vy);
                        }
                        printf("10.4d 子弹空气阻力: 初速 %.0f → 飞 0.4 秒后 %.0f (掉了 %.0f%%) 子弹还活着=%s\n",
                               sp0b, spBul, sp0b > 1.0f ? (1.0f - spBul / sp0b) * 100.0f : 0.0f,
                               bul->active ? "YES" : "NO");
                        if (!(bul->active && spBul < sp0b * 0.90f && spBul > sp0b * 0.60f)) {
                            printf("  [FAIL] 子弹空气阻力不正常\n"); ok = 0;
                        } else {
                            printf("  [PASS] 子弹一路减速（越远越慢，要多给提前量）\n");
                        }
                    } else {
                        printf("  [FAIL] 没找到刚发射的子弹\n"); ok = 0;
                    }

                    /* 还原被临时搬走的障碍和敌车上限 */
                    for (wk = 0; wk < wkn; wk++) g_wall[wk] = wkeep[wk];
                    g_wallCount = wkn;
                    g_enemyMax = MAX_ENEMIES;
                }
            }

            /* 10.5 八种载具外观列队截图（4.4 每种车都重画了：履带随里程滚动、炮塔和车体细节各不相同） */
            {
                int i11, col, row;
                srand(2026);
                g_planeSel = 3; g_gameMode = GM_TANK; g_numPlayers = 1; g_levelIdx = 0; g_menu = 0;
                reset_game();
                for (i11 = 0; i11 < MAX_ENTITIES; i11++) g_ent[i11].active = 0;
                for (i11 = 0; i11 < MAX_PLAYERS; i11++) g_players[i11] = NULL;
                g_player = NULL;
                g_camX = 0.0f; g_camY = 0.0f;
                g_shake = 0.0f; g_shakeX = g_shakeY = 0.0f;
                draw_ground();
                draw_walls();
                for (i11 = 0; i11 < VEHICLE_COUNT; i11++) {
                    Entity t11;
                    float cx, cy;
                    memset(&t11, 0, sizeof(t11));
                    col = i11 % 6; row = i11 / 6;          /* 4.8：11 种排成 6 + 5 两行 */
                    cx = 108.0f + (float)col * 182.0f;
                    cy = 250.0f + (float)row * 250.0f;
                    t11.active = 1; t11.type = T_TANK; t11.spec = i11; t11.team = 1;
                    t11.x = g_camX + cx; t11.y = g_camY + cy;
                    t11.heading = -0.42f; t11.aim = 0.38f;
                    t11.odo = 30.0f + (float)i11 * 23.0f;
                    draw_tank_body(&t11, &g_shape[i11], g_specs[i11].body, g_specs[i11].trim, 1.0f);
                    draw_text_c((int)cx, (int)cy + (int)g_shape[i11].hl + 26, g_specs[i11].name, COLOR_TEXT, 0);
                }
                draw_text_c(WIN_W / 2, 22, "MiniEngine 4.8  -  11 VEHICLES", COLOR_ACCENT, 1);
                draw_text_c(WIN_W / 2, WIN_H - 30,
                            "LIGHT / MEDIUM / HEAVY / SNIPER / IFV / BMPT / CM25 / SPAA / T-34-85 / TIGER / TYPE59",
                            COLOR_DIM, 0);
                save_bmp("selftest_vehicles.bmp");
                printf("10.5 %d 种载具列队截图已保存: selftest_vehicles.bmp\n", VEHICLE_COUNT);
            }

            g_planeSel = 3; g_gameMode = GM_TANK; g_numPlayers = 1; g_levelIdx = 0; g_menu = 0;
            srand(2026);
            memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
            g_mouseDown = 0; g_mousePrev = 0;
            reset_game();
        }

        /* ============================================================
         * 11. 4.5 自检：超大地图 / 坦克炮威力暴涨 / 跳弹机制 / 三种弹种切换 /
         *     AI 队友（会打人、会阵亡重生）/ 整体慢节奏（降速、拉长装填、刷新延迟）
         * ============================================================ */
        printf("\n===== 11. 4.5 新内容自检 =====\n");
        {
            int i11, f11;

            /* 11.1 九张地图全部再放大一档：8060x5580 */
            {
                int allOk = 1, keep = g_levelIdx;
                for (lv = 0; lv < LEVEL_COUNT; lv++) {
                    g_levelIdx = lv;
                    reset_game();
                    printf("11.1 地图%d %-13s %.0fx%.0f | 障碍 %d/%d  草丛 %d/%d\n",
                           lv + 1, g_level->name, g_level->worldW, g_level->worldH,
                           g_wallCount, MAX_WALLS, g_tuftCount, MAX_TUFT);
                    if (g_level->worldW < 8000.0f || g_level->worldH < 5500.0f ||
                        g_wallCount > MAX_WALLS || g_tuftCount > MAX_TUFT) allOk = 0;
                }
                g_levelIdx = keep;
                printf("  %s\n", allOk ? "[PASS] 9 张地图全部 >= 8000x5500，障碍不超上限" : "[FAIL] 地图尺寸不达标");
                if (!allOk) ok = 0;
            }

            /* 11.2 每一辆坦克炮威力都大幅提高 + 节奏慢很多（速度大降、装填拉长、敌车刷新延迟、队友重生慢） */
            {
                /* 4.9：数组按 VEHICLE_COUNT=16 补齐（11 STUG / 12 LEOPARD / 13 JAGDPZ / 14 ATGM导弹车 / 15 BT-7） */
                static const float needP[VEHICLE_COUNT] = { 25.0f, 50.0f, 95.0f, 130.0f, 17.0f, 32.0f, 300.0f, 14.0f,
                                                            60.0f, 115.0f, 75.0f, 72.0f, 88.0f, 140.0f,  90.0f, 22.0f };
                static const float needE[VEHICLE_COUNT] = { 16.0f, 30.0f, 60.0f, 78.0f, 12.0f, 22.0f, 120.0f, 7.5f,
                                                            30.0f, 65.0f, 45.0f, 42.0f, 55.0f, 70.0f,  60.0f, 15.0f };
                static const float capSpdP[VEHICLE_COUNT] = { 185.0f, 140.0f, 85.0f, 110.0f, 165.0f, 110.0f, 120.0f, 170.0f,
                                                              150.0f, 80.0f, 125.0f, 125.0f, 145.0f, 105.0f, 120.0f, 195.0f };
                static const float capSpdE[VEHICLE_COUNT] = { 60.0f, 110.0f, 82.0f, 110.0f, 160.0f, 105.0f, 120.0f, 150.0f,
                                                              115.0f, 75.0f, 100.0f,  50.0f,  62.0f,  48.0f, 115.0f,  70.0f };
                static const float capCdP[VEHICLE_COUNT]  = { 1.00f, 0.85f, 2.00f, 2.90f, 0.35f, 0.38f, 5.00f, 0.25f,
                                                              1.30f, 2.30f, 1.70f, 2.00f, 1.70f, 3.00f, 5.00f, 0.85f };
                int q, dmgBad = 0, paceBad = 0;
                for (q = 0; q < VEHICLE_COUNT; q++) {
                    if (g_playerSpecs[q].damage < needP[q] - 0.01f) dmgBad = 1;
                    if (g_specs[q].damage < needE[q] - 0.01f) dmgBad = 1;
                    if (g_playerSpecs[q].speed > capSpdP[q] + 0.01f) paceBad = 1;
                    if (g_specs[q].speed > capSpdE[q] + 0.01f) paceBad = 1;
                    if (g_playerSpecs[q].fireCd > capCdP[q] + 0.001f) paceBad = 1;
                }
                if (ENEMY_RESPAWN_DELAY < 3.0f) paceBad = 1;
                if (ALLY_RESPAWN_TIME < 10.0f) paceBad = 1;
                printf("11.2 坦克炮威力: 玩家 轻%.0f 中%.0f 重%.0f 狙%.0f 步战%.0f BMPT%.0f CM25 %.0f 防空%.0f | 敌方 轻%.0f 中%.0f 重%.0f 狙%.0f 步战%.0f BMPT%.0f CM25 %.0f 防空%.1f\n",
                       g_playerSpecs[0].damage, g_playerSpecs[1].damage, g_playerSpecs[2].damage,
                       g_playerSpecs[3].damage, g_playerSpecs[4].damage, g_playerSpecs[5].damage,
                       g_playerSpecs[6].damage, g_playerSpecs[7].damage,
                       g_specs[0].damage, g_specs[1].damage, g_specs[2].damage, g_specs[3].damage,
                       g_specs[4].damage, g_specs[5].damage, g_specs[6].damage, g_specs[7].damage);
                printf("     玩家速度/装填: 中%.0f px/s %.2fs 重%.0f px/s %.2fs 狙%.0f px/s %.2fs (4.4 是 190/0.35、110/0.90、150/1.40)\n",
                       g_playerSpecs[1].speed, g_playerSpecs[1].fireCd,
                       g_playerSpecs[2].speed, g_playerSpecs[2].fireCd,
                       g_playerSpecs[3].speed, g_playerSpecs[3].fireCd);
                printf("     慢节奏: 敌车补刷延迟 %.1fs, AI 队友重生 %.0fs  %s %s\n",
                       ENEMY_RESPAWN_DELAY, ALLY_RESPAWN_TIME,
                       dmgBad ? "[威力FAIL]" : "[威力PASS]",
                       paceBad ? "[节奏FAIL]" : "[节奏PASS]");
                if (dmgBad || paceBad) ok = 0;
            }

            /* 11.3 弹种切换：P1 按 X 循环 AP → HEAT → HE → AP；双人模式 P2 按 . 也循环 */
            {
                int k, seqOk = 1, p2ok = 1;
                srand(2026);
                g_planeSel = 3; g_gameMode = GM_TANK; g_numPlayers = 2; g_levelIdx = 0; g_menu = 0;
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_mouseDown = 0; g_mousePrev = 0;
                reset_game();
                if (g_pAmmo[0] != AMMO_AP || g_pAmmo[1] != AMMO_AP) seqOk = 0;
                for (k = 0; k < 3; k++) {
                    g_key['X'] = 1; g_keyPrev['X'] = 0;
                    handle_hotkeys();
                    g_key['X'] = 0; g_keyPrev['X'] = 0;
                    printf("11.3 P1 按 X #%d → 弹种 %s (伤害×%.2f 初速×%.2f 跳弹阈值 %.2f)\n",
                           k + 1, g_ammo[g_pAmmo[0]].name, g_ammo[g_pAmmo[0]].dmgMul,
                           g_ammo[g_pAmmo[0]].spdMul, g_ammo[g_pAmmo[0]].ricoCos);
                    if (g_pAmmo[0] != (AMMO_AP + 1 + k) % AMMO_COUNT) seqOk = 0;
                }
                if (g_pAmmo[0] != AMMO_AP) seqOk = 0;
                for (k = 0; k < 2; k++) {
                    g_key[VK_OEM_PERIOD] = 1; g_keyPrev[VK_OEM_PERIOD] = 0;
                    handle_hotkeys();
                    g_key[VK_OEM_PERIOD] = 0; g_keyPrev[VK_OEM_PERIOD] = 0;
                    if (g_pAmmo[1] != (AMMO_AP + 1 + k) % AMMO_COUNT) p2ok = 0;
                }
                printf("      双人 P2 按 . 两次 → 弹种 %s  P1循环=%s P2循环=%s\n",
                       g_ammo[g_pAmmo[1]].name, seqOk ? "OK" : "FAIL", p2ok ? "OK" : "FAIL");
                if (!seqOk || !p2ok) ok = 0;
            }

            /* 11.4 弹种效果（实弹检查伤害/初速/存活时间/颜色）+ 跳弹机制（AP 斜擦侧面被弹开、HEAT 同角度照样打穿、HE 绝不跳、AP 正面命中不跳） */
            {
                float ox = -1.0f, oy = -1.0f;
                int gy, gx, s;
                Entity *pl, *dummy = NULL;
                srand(2026);
                g_planeSel = 3; g_gameMode = GM_TANK; g_numPlayers = 1; g_levelIdx = 0; g_menu = 0;
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_mouseDown = 0; g_mousePrev = 0;
                reset_game();
                pl = g_player;

                /* 找一条 560 像素没有障碍的空跑道 */
                for (gy = 200; gy < (int)g_level->worldH - 200 && ox < 0.0f; gy += 60) {
                    for (gx = 200; gx < (int)g_level->worldW - 760 && ox < 0.0f; gx += 60) {
                        int good = 1;
                        for (s = 0; s <= 560; s += 14) {
                            float fx = (float)gx + (float)s, fy = (float)gy;
                            if (point_in_wall(fx, fy) || point_in_wall(fx, fy + 34.0f) || point_in_wall(fx, fy - 34.0f)) { good = 0; break; }
                        }
                        if (good) { ox = (float)gx; oy = (float)gy; }
                    }
                }
                /* 冻结所有人，只留一个敌方固定靶车 */
                for (i11 = 0; i11 < MAX_ENTITIES; i11++) {
                    Entity *e = &g_ent[i11];
                    if (!e->active || e == pl) continue;
                    if (e->type == T_TANK && e->team == 1 && !e->ally && !dummy) dummy = e;
                    else kill(e);
                }
                if (ox < 0.0f || !dummy || !pl) { printf("  [FAIL] 找不到测试跑道/靶车\n"); ok = 0; }
                else {
                    dummy->update = NULL; dummy->vx = dummy->vy = 0.0f;
                    dummy->x = ox + 300.0f; dummy->y = oy;
                    dummy->r = g_specs[dummy->spec].radius;
                    dummy->hp = dummy->maxHp = 4000;    /* 满血，方便看掉血 */
                    dummy->modHp[0] = dummy->modHp[1] = dummy->modHp[2] = dummy->modHp[3] = dummy->modHp[4] = 99999.0f;
                    dummy->heading = 0.0f; dummy->aim = PI_F;
                    pl->x = ox; pl->y = oy; pl->vx = pl->vy = 0.0f;
                    pl->heading = 0.0f; pl->aim = 0.0f;
                    g_camX = clampf(ox - 380.0f, 0.0f, g_level->worldW - WIN_W);
                    g_camY = clampf(oy - 350.0f, 0.0f, g_level->worldH - WIN_H);

                    /* A) 三种弹种实弹检查（默认中型 MEDIUM，基础伤害 50、初速 900） */
                    {
                        float base = g_playerSpecs[pl->spec].damage;
                        float bsp = g_playerSpecs[pl->spec].bulletSpeed;
                        int t, fireOk = 1;
                        printf("11.4a 弹种实弹（%s 基础伤害 %.0f 初速 %.0f）:\n", g_specs[pl->spec].name, base, bsp);
                        for (t = 0; t < AMMO_COUNT; t++) {
                            Entity *b = NULL;
                            float wantDmg = base * g_ammo[t].dmgMul;
                            float wantSpd = bsp * g_ammo[t].spdMul;
                            float sp;
                            g_pAmmo[0] = t;
                            pl->x = ox; pl->y = oy; pl->vx = pl->vy = 0.0f;
                            pl->heading = 0.0f; pl->aim = 0.0f; pl->cooldown = 0.0f;
                            g_mouseX = (int)(dummy->x - g_camX);
                            g_mouseY = (int)(dummy->y - g_camY);
                            g_mouseDown = 1; g_mousePrev = 0;
                            engine_frame(FIXED_DT);
                            g_mouseDown = 0; g_mousePrev = 0;
                            for (i11 = 0; i11 < MAX_ENTITIES; i11++) {
                                Entity *e = &g_ent[i11];
                                if (e->active && e->type == T_BULLET && e->team == 0 && e->shell) { b = e; break; }
                            }
                            if (!b) { fireOk = 0; printf("      %s: 没打出炮弹 [FAIL]\n", g_ammo[t].name); continue; }
                            sp = lenf(b->vx, b->vy);
                            printf("      %s: shell=%d 伤害 %.1f(应 %.1f) 初速 %.0f(应 %.0f) 寿命 %.2fs 颜色=%06X(应 %06X) %s\n",
                                   g_ammo[t].name, b->shell, b->damage, wantDmg, sp, wantSpd, b->life,
                                   b->color, g_ammo[t].color,
                                   (b->ammo == t && fabsf(b->damage - wantDmg) < 0.05f &&
                                    fabsf(sp - wantSpd) < wantSpd * 0.03f &&
                                    b->life > (t == AMMO_AP ? 1.55f : 1.93f) && b->color == g_ammo[t].color) ? "[PASS]" : "[FAIL]");
                            if (!(b->ammo == t && fabsf(b->damage - wantDmg) < 0.05f &&
                                  fabsf(sp - wantSpd) < wantSpd * 0.03f &&
                                  b->life > (t == AMMO_AP ? 1.55f : 1.93f) && b->color == g_ammo[t].color)) fireOk = 0;
                            kill(b);
                        }
                        /* 给靶车回满血，准备跳弹测试 */
                        dummy->hp = dummy->maxHp = 4000;
                        dummy->modHp[0] = dummy->modHp[1] = dummy->modHp[2] = dummy->modHp[3] = dummy->modHp[4] = 99999.0f;
                        if (!fireOk) ok = 0;
                    }

                    /* B) 跳弹机制：手动造一颗炮弹贴着靶车侧面斜擦过去 */
                    {
                        float ca, sa, ang;
                        int hpBefore, hpAfter;
                        Entity *b;
                        ca = cosf(dummy->heading); sa = sinf(dummy->heading);
                        (void)ca; (void)sa;

                        /* B1: AP 斜擦侧面（炮弹方向和侧面夹角只有约 0.18 rad → 余弦 0.18 < 0.42）→ 跳弹！ */
                        dummy->hp = dummy->maxHp = 4000;
                        hpBefore = dummy->hp;
                        ang = 0.18f;
                        b = spawn(T_BULLET);
                        if (b) {
                            b->type = T_BULLET; b->active = 1;
                            b->x = dummy->x - 10.0f; b->y = dummy->y - 24.0f;
                            b->vx = cosf(ang) * 800.0f; b->vy = sinf(ang) * 800.0f;
                            b->r = 4.0f; b->life = 1.6f; b->team = 0; b->damage = 50.0f;
                            b->shell = 1; b->ammo = AMMO_AP; b->color = g_ammo[AMMO_AP].color;
                            b->update = upd_bullet;
                        }
                        engine_frame(FIXED_DT);
                        hpAfter = dummy->hp;
                        printf("11.4b 跳弹[AP 斜擦侧面 0.18rad]: 炮弹还活着=%s 跳弹次数=%d 靶车掉血=%d (应活着/1次/0)\n",
                               (b && b->active) ? "YES" : "NO", b ? b->rico : -1, hpBefore - hpAfter);
                        if (!b || !b->active || b->rico != 1 || hpAfter != hpBefore) { printf("  [FAIL] AP 该跳弹却没跳\n"); ok = 0; }
                        else printf("  [PASS] AP 被装甲弹开（RICOCHET! 火花 + 飘字）\n");
                        if (b && b->active) kill(b);

                        /* B2: HEAT 同样角度 → 几乎不跳（0.18 >= 0.12）→ 打穿掉血 */
                        dummy->hp = dummy->maxHp = 4000;
                        hpBefore = dummy->hp;
                        b = spawn(T_BULLET);
                        if (b) {
                            b->type = T_BULLET; b->active = 1;
                            b->x = dummy->x - 10.0f; b->y = dummy->y - 24.0f;
                            b->vx = cosf(ang) * 680.0f; b->vy = sinf(ang) * 680.0f;
                            b->r = 4.6f; b->life = 2.0f; b->team = 0; b->damage = 50.0f * g_ammo[AMMO_HEAT].dmgMul;
                            b->shell = 1; b->ammo = AMMO_HEAT; b->color = g_ammo[AMMO_HEAT].color;
                            b->update = upd_bullet;
                        }
                        engine_frame(FIXED_DT);
                        hpAfter = dummy->hp;
                        printf("      跳弹[HEAT 同角度]: 跳弹次数=%d 靶车掉血=%d (应 0 次 / > 60，含破甲溅射)\n",
                               b ? b->rico : -1, hpBefore - hpAfter);
                        if (!b || b->rico != 0 || hpBefore - hpAfter < 60) { printf("  [FAIL] HEAT 应该不跳弹并打穿\n"); ok = 0; }
                        else printf("  [PASS] HEAT 几乎不跳弹，同角度照样打穿\n");

                        /* B3: HE 同角度 → 绝不跳弹，且高爆溅射范围大 */
                        dummy->hp = dummy->maxHp = 4000;
                        dummy->modHp[0] = dummy->modHp[1] = dummy->modHp[2] = dummy->modHp[3] = dummy->modHp[4] = 99999.0f;
                        hpBefore = dummy->hp;
                        b = spawn(T_BULLET);
                        if (b) {
                            b->type = T_BULLET; b->active = 1;
                            b->x = dummy->x - 10.0f; b->y = dummy->y - 24.0f;
                            b->vx = cosf(ang) * 600.0f; b->vy = sinf(ang) * 600.0f;
                            b->r = 5.8f; b->life = 2.0f; b->team = 0; b->damage = 50.0f * g_ammo[AMMO_HE].dmgMul;
                            b->shell = 1; b->ammo = AMMO_HE; b->color = g_ammo[AMMO_HE].color;
                            b->update = upd_bullet;
                        }
                        engine_frame(FIXED_DT);
                        hpAfter = dummy->hp;
                        printf("      跳弹[HE 同角度]: 跳弹次数=%d 靶车掉血=%d (应 0 次 / > 30，带大范围溅射)\n",
                               b ? b->rico : -1, hpBefore - hpAfter);
                        if (!b || b->rico != 0 || hpBefore - hpAfter < 30) { printf("  [FAIL] HE 应该不跳弹并爆炸\n"); ok = 0; }
                        else printf("  [PASS] HE 绝不跳弹，命中直接大爆炸\n");

                        /* B4: AP 正面垂直命中 → 入射角 0°（余弦 1.0）→ 不跳弹，全额伤害 */
                        dummy->hp = dummy->maxHp = 4000;
                        dummy->modHp[0] = dummy->modHp[1] = dummy->modHp[2] = dummy->modHp[3] = dummy->modHp[4] = 99999.0f;
                        hpBefore = dummy->hp;
                        b = spawn(T_BULLET);
                        if (b) {
                            b->type = T_BULLET; b->active = 1;
                            b->x = dummy->x - 30.0f; b->y = dummy->y;
                            b->vx = 800.0f; b->vy = 0.0f;
                            b->r = 4.0f; b->life = 1.6f; b->team = 0; b->damage = 50.0f;
                            b->shell = 1; b->ammo = AMMO_AP; b->color = g_ammo[AMMO_AP].color;
                            b->update = upd_bullet;
                        }
                        engine_frame(FIXED_DT);
                        hpAfter = dummy->hp;
                        printf("      跳弹[AP 正面 0°]: 跳弹次数=%d 靶车掉血=%d (应 0 次 / = 50)\n",
                               b ? b->rico : -1, hpBefore - hpAfter);
                        if (!b || b->rico != 0 || hpBefore - hpAfter != 50) { printf("  [FAIL] AP 正面应该直接打穿\n"); ok = 0; }
                        else printf("  [PASS] AP 正对着打不跳弹，正常穿甲\n");
                    }
                }
            }

            /* 11.5 慢节奏刷新：打死一辆敌车后不会立刻补，要等 ENEMY_RESPAWN_DELAY 秒才补下一辆 */
            {
                int i12, alive;
                g_allyEnabled = 0;
                srand(2026);
                g_planeSel = 3; g_gameMode = GM_TANK; g_numPlayers = 1; g_levelIdx = 0; g_menu = 0;
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                reset_game();
                if (g_player) {
                    int mm;
                    g_pHp[0] = 99999; g_pMaxHp[0] = 99999; g_player->hp = g_player->maxHp = 99999;
                    for (mm = 0; mm < MOD_COUNT; mm++) g_player->modHp[mm] = 1e9f;   /* 防止挨炮打爆弹药架导致提前 GAME OVER */
                }
                for (i12 = 0; i12 < MAX_ENTITIES; i12++)
                    if (g_ent[i12].active && g_ent[i12].type == T_TANK && g_ent[i12].team == 1) { module_break(&g_ent[i12], MOD_AMMO); break; }
                /* 1 秒后：只补了 0 辆（还在等） */
                for (f11 = 0; f11 < 60; f11++) engine_frame(FIXED_DT);
                alive = 0;
                for (i12 = 0; i12 < MAX_ENTITIES; i12++)
                    if (g_ent[i12].active && g_ent[i12].type == T_TANK && g_ent[i12].team == 1) alive++;
                printf("11.5 慢节奏补刷: 击毁 1 辆后 1.0s 场上敌车=%d (应 = 1，还在等 %.1fs 延迟)\n", alive, ENEMY_RESPAWN_DELAY);
                if (alive != 1) ok = 0;
                /* 再等 4 秒：延迟结束，补回第 2 辆 */
                for (f11 = 0; f11 < 240; f11++) engine_frame(FIXED_DT);
                alive = 0;
                for (i12 = 0; i12 < MAX_ENTITIES; i12++)
                    if (g_ent[i12].active && g_ent[i12].type == T_TANK && g_ent[i12].team == 1) alive++;
                printf("      再等 4.0s: 场上敌车=%d (应 = 2)  %s\n", alive, alive == 2 ? "[PASS]" : "[FAIL]");
                if (alive != 2) ok = 0;
            }

            /* 11.6 AI 队友：开局 2 个蓝色队友会自己打敌人；被打爆不加分；ALLY_RESPAWN_TIME 秒后重生 */
            {
                int i12, allyCnt = 0, enemyCnt = 0, shotSeen = 0, hurtSeen = 0;
                int maxE = 0, maxA = 0, kills0, score0, respawnOk = 0;
                Entity *al, *en = NULL;
                g_allyEnabled = 1;
                srand(2026);
                g_planeSel = 3; g_gameMode = GM_TANK; g_numPlayers = 1; g_levelIdx = 0; g_menu = 0;
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_mouseDown = 0; g_mousePrev = 0;
                reset_game();
                if (g_player) {
                    int mm;
                    g_pHp[0] = 99999; g_pMaxHp[0] = 99999; g_player->hp = g_player->maxHp = 99999;
                    for (mm = 0; mm < MOD_COUNT; mm++) g_player->modHp[mm] = 1e9f;
                }
                for (i12 = 0; i12 < MAX_ENTITIES; i12++) {
                    Entity *e = &g_ent[i12];
                    if (!e->active || e->type != T_TANK) continue;
                    if (e->ally && e->team == 0) allyCnt++;
                    if (e->team == 1) { enemyCnt++; if (!en) en = e; }
                }
                printf("11.6 AI 队友: 开局队友=%d/%d 敌车=%d/%d  %s\n", allyCnt, MAX_ALLIES, enemyCnt, MAX_ENEMIES,
                       (allyCnt == MAX_ALLIES && enemyCnt == MAX_ENEMIES) ? "[PASS]" : "[FAIL]");
                if (allyCnt != MAX_ALLIES || enemyCnt != MAX_ENEMIES) ok = 0;

                /* 把一辆敌车挪到 1 号队友正前方 380 像素处并定住，看队友能不能自己瞄准开火打掉血 */
                al = g_allies[0];
                if (al && al->active && en) {
                    int tr, placed = 0;
                    for (tr = 0; tr < 48 && !placed; tr++) {
                        float a2 = (float)tr * (2.0f * PI_F / 48.0f);
                        float tx = al->x + cosf(a2) * 380.0f, ty = al->y + sinf(a2) * 380.0f;
                        if (tx < 60.0f || ty < 60.0f || tx > g_level->worldW - 60.0f || ty > g_level->worldH - 60.0f) continue;
                        if (point_in_wall(tx, ty)) continue;
                        if (!los_clear(al->x, al->y, tx, ty)) continue;     /* 中间不能隔着楼/河，不然队友看不见不开火 */
                        en->x = tx; en->y = ty; en->vx = en->vy = 0.0f; en->update = NULL;
                        placed = 1;
                    }
                    en->hp = en->maxHp;          /* 满血开始记录 */
                    if (!placed) { printf("  [FAIL] 队友周围找不到能开火的空地\n"); ok = 0; }
                    for (f11 = 0; f11 < 900; f11++) {     /* 15 秒 */
                        int j, ec = 0, ac = 0;
                        engine_frame(FIXED_DT);
                        for (j = 0; j < MAX_ENTITIES; j++) {
                            Entity *e = &g_ent[j];
                            if (!e->active) continue;
                            if (e->type == T_BULLET && e->team == 0 && e->shell && e->color == RGB32(150, 220, 255)) shotSeen = 1;
                            if (e->type != T_TANK) continue;
                            if (e->ally && e->team == 0) ac++;
                            if (e->team == 1) ec++;
                        }
                        if (ec > maxE) maxE = ec;
                        if (ac > maxA) maxA = ac;
                        if (!en->active || en->hp < en->maxHp) hurtSeen = 1;
                    }
                    printf("      队友打了 15 秒: 队友开火=%s 敌车被打掉血/击毁=%s 同时最多敌车=%d(<=2) 最多队友=%d(<=2)\n",
                           shotSeen ? "YES" : "NO", hurtSeen ? "YES" : "NO", maxE, maxA);
                    if (!shotSeen || !hurtSeen || maxE > MAX_ENEMIES || maxA > MAX_ALLIES) { printf("  [FAIL] AI 队友没起作用\n"); ok = 0; }
                    else printf("  [PASS] AI 队友会自己找敌人开火、能打伤敌车，且敌车始终不超过 2 辆\n");
                } else { printf("  [FAIL] 找不到队友/敌车\n"); ok = 0; }

                /* 测试阵亡重生：先把所有敌车定住挪到角落，再打爆 1 号队友 */
                for (i12 = 0; i12 < MAX_ENTITIES; i12++) {
                    Entity *e = &g_ent[i12];
                    if (!e->active || e->type != T_TANK || e->team != 1) continue;
                    e->update = NULL; e->vx = e->vy = 0.0f;
                    e->x = g_level->worldW - 70.0f; e->y = g_level->worldH - 70.0f;
                }
                kills0 = g_kills; score0 = g_score;
                al = g_allies[0];
                if (al && al->active) {
                    module_break(al, MOD_AMMO);
                    printf("      1 号队友弹药架殉爆: 存活=%d 击杀+%d 分数+%d (应 0/0/0，队友阵亡不记分)\n",
                           al->active, g_kills - kills0, g_score - score0);
                    if (al->active || g_kills != kills0 || g_score != score0) ok = 0;
                    if (g_player) {
                        int mm;
                        g_pHp[0] = 99999; g_pMaxHp[0] = 99999; g_player->hp = g_player->maxHp = 99999;
                        for (mm = 0; mm < MOD_COUNT; mm++) g_player->modHp[mm] = 1e9f;
                    }
                    for (f11 = 0; f11 < (int)((ALLY_RESPAWN_TIME + 1.5f) * 60.0f); f11++) engine_frame(FIXED_DT);
                    allyCnt = 0;
                    for (i12 = 0; i12 < MAX_ENTITIES; i12++)
                        if (g_ent[i12].active && g_ent[i12].type == T_TANK && g_ent[i12].ally && g_ent[i12].team == 0) allyCnt++;
                    respawnOk = (allyCnt == MAX_ALLIES && g_allies[0] && g_allies[0]->active);
                    printf("      等了 %.0fs 后: 队友=%d/%d 1号重生=%s  %s\n", ALLY_RESPAWN_TIME + 1.5f,
                           allyCnt, MAX_ALLIES, (g_allies[0] && g_allies[0]->active) ? "YES" : "NO",
                           respawnOk ? "[PASS]" : "[FAIL]");
                    if (!respawnOk) ok = 0;
                } else { printf("  [FAIL] 1 号队友不在场上\n"); ok = 0; }
            }

            /* 11.7 截图：AI 队友 + 弹种/队友面板 + 跳弹火花与 RICOCHET! 飘字 */
            {
                float ox = -1.0f, oy = -1.0f;
                int gy, gx, s, i12;
                Entity *en = NULL, *pl;
                srand(2026);
                g_allyEnabled = 1;
                g_planeSel = 3; g_gameMode = GM_TANK; g_numPlayers = 1; g_levelIdx = 0; g_menu = 0;
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_mouseDown = 0; g_mousePrev = 0;
                reset_game();
                pl = g_player;
                /* 截图用跑道：上下都留足空间，保证镜头不贴边、车摆出来在画面正中间 */
                for (gy = 440; gy < (int)g_level->worldH - 460 && ox < 0.0f; gy += 60) {
                    for (gx = 200; gx < (int)g_level->worldW - 760 && ox < 0.0f; gx += 60) {
                        int good = 1;
                        for (s = 0; s <= 560; s += 14) {
                            float fx = (float)gx + (float)s, fy = (float)gy;
                            if (point_in_wall(fx, fy) || point_in_wall(fx, fy + 34.0f) || point_in_wall(fx, fy - 34.0f)) { good = 0; break; }
                        }
                        if (good) { ox = (float)gx; oy = (float)gy; }
                    }
                }
                for (i12 = 0; i12 < MAX_ENTITIES; i12++) {
                    Entity *e = &g_ent[i12];
                    if (!e->active || e == pl) continue;
                    if (e->ally && e->type == T_TANK) continue;
                    if (e->type == T_TANK && e->team == 1 && !en) { en = e; continue; }
                    kill(e);
                }
                if (ox >= 0.0f && pl && en && g_allies[0] && g_allies[1]) {
                    Entity *a0 = g_allies[0], *a1 = g_allies[1];
                    pl->x = ox + 10.0f; pl->y = oy; pl->vx = pl->vy = 0.0f;
                    pl->heading = 0.0f; pl->aim = -0.04f;
                    g_pHp[0] = pl->hp = (int)(g_playerSpecs[pl->spec].hp * 0.82f);
                    g_pMaxHp[0] = pl->maxHp = (int)g_playerSpecs[pl->spec].hp;
                    g_pAmmo[0] = AMMO_HEAT;
                    a0->x = ox + 108.0f; a0->y = oy; a0->vx = a0->vy = 0.0f;
                    a0->heading = 0.0f; a0->aim = 0.05f; a0->odo = 96.0f;
                    a0->hp = (int)(a0->maxHp * 0.68f); a0->update = NULL;
                    a1->x = ox + 190.0f; a1->y = oy; a1->vx = a1->vy = 0.0f;
                    a1->heading = 0.0f; a1->aim = 0.0f; a1->odo = 152.0f; a1->update = NULL;
                    en->x = ox + 335.0f; en->y = oy; en->vx = en->vy = 0.0f;
                    en->heading = 0.12f; en->aim = PI_F + 0.08f; en->odo = 64.0f;
                    en->hp = (int)(en->maxHp * 0.62f); en->update = NULL;
                    g_flash = 0.0f; g_shake = 0.0f; g_shakeX = g_shakeY = 0.0f;
                    float_clear();
                    burst(en->x - 16.0f, en->y + 4.0f, 14, RGB32(255, 238, 180), 320.0f);
                    ring_spawn(en->x - 10.0f, en->y, 2.0f, 36.0f, 0.60f, RGB32(255, 230, 160), 2.4f);
                    float_text_spawn(en->x - 14.0f, en->y - 46.0f, RGB32(255, 226, 150), 0, "RICOCHET!");
                    g_time = 0.0f;
                    g_camX = clampf(ox - 110.0f, 0.0f, g_level->worldW - WIN_W);
                    g_camY = clampf(oy - 350.0f, 0.0f, g_level->worldH - WIN_H);
                    render();
                    save_bmp("selftest_ally.bmp");
                    printf("11.7 4.5 截图已保存: selftest_ally.bmp (AI 队友蓝涂装 + 切弹种 + 跳弹火花)\n");
                } else {
                    printf("11.7 [WARN] 截图条件不满足，跳过\n");
                }
            }

            /* ================= 12. 4.6 在线联机自检 ================= */
            {
                /* 12.1 主菜单 5 项 + 在线子菜单（4.7 多了车库一项，↑ 从 0 会绕到 4） */
                g_netMode = NET_OFF; g_netTyping = 0; g_netPeerLost = 0; g_netLostMsg[0] = '\0';
                g_allyEnabled = 0;
                srand(2026);
                g_planeSel = 3; g_gameMode = GM_TANK; g_numPlayers = 1; g_levelIdx = 0; g_menu = 0;
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_mouseDown = 0; g_mousePrev = 0;
                reset_game();
                g_menu = 1; g_menuSel = 0;
                g_mouseX = 8; g_mouseY = 690;   /* 4.7：鼠标挪到按钮外，免得悬停抢走键盘选择 */
                /* 新顺序：0 单机 1 双人 2 空战 3 在线 4 闯关 5 车库 6 匹配；↑ 向后绕圈 */
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_key[VK_UP] = 1; g_keyPrev[VK_UP] = 0;      /* 0 -> 6 匹配 */
                handle_menu_input();
                if (g_menuSel != 6) { printf("12.1 [FAIL] ↑ 没绕到匹配项（选中=%d 应=6）\n", g_menuSel); ok = 0; }
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_key[VK_UP] = 1; g_keyPrev[VK_UP] = 0;      /* 6 -> 5 车库 */
                handle_menu_input();
                if (g_menuSel != 5) { printf("12.1 [FAIL] ↑ 没到车库项（选中=%d 应=5）\n", g_menuSel); ok = 0; }
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_key[VK_UP] = 1; g_keyPrev[VK_UP] = 0;      /* 5 -> 4 闯关模式 */
                handle_menu_input();
                if (g_menuSel != 4) { printf("12.1 [FAIL] ↑ 没到闯关模式（选中=%d 应=4）\n", g_menuSel); ok = 0; }
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_key[VK_UP] = 1; g_keyPrev[VK_UP] = 0;      /* 4 -> 3 在线联机 */
                handle_menu_input();
                if (g_menuSel != 3) { printf("12.1 [FAIL] 再按↑ 没回到在线联机（选中=%d）\n", g_menuSel); ok = 0; }
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_key[VK_RETURN] = 1; g_keyPrev[VK_RETURN] = 0;
                handle_menu_input();
                printf("     在线联机 ENTER: menu=%d (应 = 2 在线子菜单)  选中=%d\n", g_menu, g_menuSel);
                if (g_menu != 2) ok = 0;
                g_onlineSel = 0;
                render_online_menu();
                save_bmp("selftest_online.bmp");
                printf("     在线子菜单截图: selftest_online.bmp\n");
                /* 建房大厅界面截图（此时还没开 socket，只画界面） */
                g_menu = 3;
                render_host_wait();
                save_bmp("selftest_online_host.bmp");
                printf("     建房大厅截图: selftest_online_host.bmp\n");
                g_menu = 2;
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_key[VK_ESCAPE] = 1; g_keyPrev[VK_ESCAPE] = 0;
                handle_online_menu_input();
                printf("     在线子菜单按 ESC: menu=%d (应 = 1 主菜单)\n", g_menu);
                if (g_menu != 1) ok = 0;

                /* 12.2 主机快照：打包 → 故意把本地改成别的状态 → 还原，必须一模一样 */
                {
                    static unsigned char sbuf[NET_MAX_PACKET];
                    int len, i, nAct0 = 0, nAct1 = 0, same = 1, p2pid;
                    float sumX0 = 0.0f, sumY0 = 0.0f, sumX1 = 0.0f, sumY1 = 0.0f;
                    int hp10, sc0;
                    Entity *p2;
                    g_gameMode = GM_TANK; g_numPlayers = 2; g_levelIdx = 0; g_menu = 0;
                    g_netMode = NET_OFF;
                    memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                    reset_game();
                    for (i = 0; i < 60; i++) engine_frame(FIXED_DT);
                    for (i = 0; i < MAX_ENTITIES; i++) {
                        if (!g_ent[i].active) continue;
                        nAct0++; sumX0 += g_ent[i].x; sumY0 += g_ent[i].y;
                    }
                    hp10 = g_pHp[1]; sc0 = g_score;
                    len = net_build_state(sbuf, NET_MAX_PACKET);
                    printf("12.2 快照打包: %d 字节 (上限 %d)  场上实体=%d\n", len, NET_MAX_PACKET, nAct0);
                    if (len <= 0 || len > NET_MAX_PACKET) { printf("  [FAIL] 快照打包失败\n"); ok = 0; }
                    /* 故意把本地搞成另一个状态：换到第 3 张地图、重开一局单人、实体坐标全挪走 */
                    g_levelIdx = 2; g_numPlayers = 1; g_score = 9999;
                    reset_game();
                    for (i = 0; i < MAX_ENTITIES; i++) g_ent[i].x += 123.0f;
                    g_netMode = NET_CLIENT;
                    if (!net_apply_state(sbuf, len)) { printf("  [FAIL] 快照还原失败\n"); ok = 0; }
                    g_netMode = NET_OFF;
                    for (i = 0; i < MAX_ENTITIES; i++) {
                        if (!g_ent[i].active) continue;
                        nAct1++; sumX1 += g_ent[i].x; sumY1 += g_ent[i].y;
                    }
                    p2 = g_players[1];
                    p2pid = (p2 && p2->active) ? p2->pid : -1;
                    if (nAct0 != nAct1 || fabsf(sumX0 - sumX1) > 0.05f || fabsf(sumY0 - sumY1) > 0.05f) same = 0;
                    if (g_pHp[1] != hp10 || g_score != sc0 || g_levelIdx != 0) same = 0;
                    if (!p2 || !p2->active || p2->pid != 1 || p2->update != upd_player) same = 0;
                    printf("      还原后: 地图=%d(应0) 实体=%d/%d 坐标和差=%.3f/%.3f 分数=%d(应%d) P2编号=%d P2回调=%s  %s\n",
                           g_levelIdx, nAct1, nAct0, fabsf(sumX0 - sumX1), fabsf(sumY0 - sumY1), g_score, sc0, p2pid,
                           (p2 && p2->update == upd_player) ? "upd_player" : "?",
                           (same && g_levelIdx == 0) ? "[PASS]" : "[FAIL]");
                    if (!same || g_levelIdx != 0) ok = 0;
                }

                /* 12.3 主机端应用客户端输入：P2 会走、会开火、会切弹种、会换车、能申请重开 */
                {
                    NetInputState in;
                    Entity *p2;
                    float x0, y0;
                    int i, bullets = 0, movedOk = 0;
                    g_gameMode = GM_TANK; g_numPlayers = 2; g_levelIdx = 0; g_menu = 0;
                    g_netMode = NET_HOST; g_netPeerKnown = 1; g_netHasPeer = 1; g_netPeerLost = 0;
                    g_netAckInSeq = 0; g_netSeenAmmo = g_netSeenSpec = g_netSeenRestart = 0;
                    memset(&g_netIn, 0, sizeof(g_netIn));
                    memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                    g_mouseDown = 0; g_mousePrev = 0;
                    reset_game();
                    p2 = g_players[1];
                    if (p2) {
                        g_pHp[1] = g_pMaxHp[1] = 99999; p2->hp = p2->maxHp = 99999;
                        g_pHp[0] = g_pMaxHp[0] = 99999; if (g_player) g_player->hp = g_player->maxHp = 99999;
                        x0 = p2->x; y0 = p2->y;
                        memset(&in, 0, sizeof(in));
                        in.ax = 1.0f; in.ay = 0.0f; in.fire = 1;
                        in.aimX = p2->x + 300.0f; in.aimY = p2->y;
                        net_host_apply_input(1, &in);
                        for (i = 0; i < 45; i++) engine_frame(FIXED_DT);
                        for (i = 0; i < MAX_ENTITIES; i++)
                            if (g_ent[i].active && g_ent[i].type == T_BULLET && g_ent[i].team == 0) bullets++;
                        movedOk = (lenf(p2->x - x0, p2->y - y0) > 5.0f);
                        printf("12.3 客户端输入: P2 右移 %.1f px(应>5) P2 打出炮弹=%d(应>0，P1没按键)  %s\n",
                               lenf(p2->x - x0, p2->y - y0), bullets, (movedOk && bullets > 0) ? "[PASS]" : "[FAIL]");
                        if (!movedOk || bullets <= 0) ok = 0;

                        memset(&in, 0, sizeof(in));
                        in.aimX = p2->x + 300.0f; in.aimY = p2->y;
                        in.ammoSeq = 1;
                        net_host_apply_input(2, &in);
                        printf("      客户端按 X 切弹种: g_pAmmo[1]=%d (应=1 HEAT)  %s\n", g_pAmmo[1],
                               g_pAmmo[1] == AMMO_HEAT ? "[PASS]" : "[FAIL]");
                        if (g_pAmmo[1] != AMMO_HEAT) ok = 0;

                        in.specSeq = 1; in.specVal = 2;         /* 按 3 → HEAVY */
                        net_host_apply_input(3, &in);
                        printf("      客户端按 3 换车: P2 车型=%s (应 HEAVY)  %s\n",
                               g_players[1] ? g_specs[g_players[1]->spec].name : "?",
                               (g_players[1] && g_players[1]->spec == 2) ? "[PASS]" : "[FAIL]");
                        if (!g_players[1] || g_players[1]->spec != 2) ok = 0;

                        g_score = 777;
                        in.restartSeq = 1;
                        net_host_apply_input(4, &in);
                        printf("      客户端按 R 申请重开: 分数=%d (应=0) 场上玩家=%d(应2)  %s\n",
                               g_score, (g_players[0] && g_players[1] && g_players[0]->active && g_players[1]->active) ? 2 : 0,
                               (g_score == 0 && g_players[0] && g_players[1] && g_players[1]->active) ? "[PASS]" : "[FAIL]");
                        if (g_score != 0 || !g_players[1] || !g_players[1]->active) ok = 0;
                    } else { printf("  [FAIL] 主机端没有 P2\n"); ok = 0; }
                    g_netMode = NET_OFF; g_netPeerKnown = 0; g_netHasPeer = 0;
                }

                /* 12.4 真实 UDP 回环：两个 socket 互发 JOIN / STATE 包，验证 Winsock 链接 + 协议格式 */
                {
                    SOCKET sh = INVALID_SOCKET, sc = INVALID_SOCKET;
                    struct sockaddr_in a, c;
                    int alen, clen, r = 0, slen = 0;
                    unsigned char sbuf[NET_MAX_PACKET];
                    if (net_wsa_start()) {
                        sh = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
                        sc = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
                        memset(&a, 0, sizeof(a));
                        a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons((unsigned short)(NET_PORT + 1));
                        memset(&c, 0, sizeof(c));
                        c.sin_family = AF_INET; c.sin_addr.s_addr = htonl(INADDR_LOOPBACK); c.sin_port = 0;
                        if (sh != INVALID_SOCKET && sc != INVALID_SOCKET &&
                            bind(sh, (struct sockaddr *)&a, sizeof(a)) == 0 &&
                            bind(sc, (struct sockaddr *)&c, sizeof(c)) == 0) {
                            NetJoinPkt j;
                            DWORD tv = 900;
                            int okJoin = 0, okState = 0;
                            setsockopt(sh, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv));
                            setsockopt(sc, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv));
                            memset(&j, 0, sizeof(j));
                            j.h.magic = NET_MAGIC; j.h.type = PKT_JOIN; j.h.seq = 7; j.ver = NET_VER;
                            strncpy(j.name, "P2", sizeof(j.name) - 1);
                            sendto(sc, (const char *)&j, sizeof(j), 0, (struct sockaddr *)&a, sizeof(a));
                            memset(sbuf, 0, sizeof(NetJoinPkt));
                            alen = (int)sizeof(a);
                            r = recvfrom(sh, (char *)sbuf, (int)sizeof(sbuf), 0, (struct sockaddr *)&a, &alen);
                            if (r >= (int)sizeof(NetJoinPkt)) {
                                NetJoinPkt rj;
                                memcpy(&rj, sbuf, sizeof(rj));
                                okJoin = (rj.h.magic == NET_MAGIC && rj.h.type == PKT_JOIN && rj.h.seq == 7 && rj.ver == NET_VER);
                            }
                            /* 上面 recvfrom 把 a 改成了客户端的地址，正好当“回包目标” */
                            g_gameMode = GM_TANK; g_numPlayers = 2; g_levelIdx = 0; g_menu = 0;
                            g_netMode = NET_OFF;
                            reset_game();
                            slen = net_build_state(sbuf, NET_MAX_PACKET);
                            r = (int)sendto(sh, (const char *)sbuf, slen, 0, (struct sockaddr *)&a, sizeof(a));
                            memset(sbuf, 0, sizeof(sbuf));
                            clen = (int)sizeof(c);
                            r = (int)recvfrom(sc, (char *)sbuf, (int)sizeof(sbuf), 0, (struct sockaddr *)&c, &clen);
                            if (r > 0) {
                                g_netMode = NET_CLIENT;
                                okState = net_apply_state(sbuf, r);
                                g_netMode = NET_OFF;
                            }
                            printf("12.4 UDP 回环: JOIN 往返=%s  STATE %d 字节 收=%d 字节 还原=%s  %s\n",
                                   okJoin ? "OK" : "FAIL", slen, r, okState ? "OK" : "FAIL",
                                   (okJoin && okState) ? "[PASS]" : "[FAIL]");
                            if (!okJoin || !okState) ok = 0;
                        } else {
                            printf("12.4 [FAIL] 本机 UDP 测试端口打不开\n");
                            ok = 0;
                        }
                        if (sh != INVALID_SOCKET) closesocket(sh);
                        if (sc != INVALID_SOCKET) closesocket(sc);
                    } else {
                        printf("12.4 [FAIL] WSAStartup 失败\n");
                        ok = 0;
                    }
                }

                /* 12.5 截图：联机对局画面（客户端 P2 视角：ONLINE P2 + PING xxms） */
                {
                    static unsigned char sbuf[NET_MAX_PACKET];
                    int i, len;
                    Entity *p2;
                    g_gameMode = GM_TANK; g_numPlayers = 2; g_levelIdx = 0; g_menu = 0;
                    g_allyEnabled = 1; g_netMode = NET_HOST; g_netPeerKnown = 1; g_netHasPeer = 1; g_netPeerLost = 0;
                    g_netAckInSeq = 0; g_netSeenAmmo = g_netSeenSpec = g_netSeenRestart = 0;
                    memset(&g_netIn, 0, sizeof(g_netIn));
                    memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                    g_mouseDown = 0; g_mousePrev = 0;
                    srand(2026);
                    reset_game();
                    p2 = g_players[1];
                    if (p2) {
                        g_pHp[1] = g_pMaxHp[1] = 99999; p2->hp = p2->maxHp = 99999;
                        g_pHp[0] = g_pMaxHp[0] = 99999; if (g_player) g_player->hp = g_player->maxHp = 99999;
                        g_netIn.ax = 1.0f; g_netIn.fire = 1;
                        g_netIn.aimX = p2->x + 260.0f; g_netIn.aimY = p2->y - 40.0f;
                        for (i = 0; i < 50; i++) { g_netIn.aimX = p2->x + 260.0f; g_netIn.aimY = p2->y - 40.0f; engine_frame(FIXED_DT); }
                    }
                    len = net_build_state(sbuf, NET_MAX_PACKET);
                    g_netMode = NET_CLIENT;
                    g_netPing = 18.0f;
                    if (len > 0) net_apply_state(sbuf, len);
                    g_mouseX = WIN_W / 2 + 90; g_mouseY = WIN_H / 2 - 70;
                    g_flash = 0.0f; g_shake = 0.0f; g_shakeX = g_shakeY = 0.0f;
                    render();
                    save_bmp("selftest_online_game.bmp");
                    printf("12.5 联机对局截图: selftest_online_game.bmp (客户端 P2 视角 + ONLINE P2 + PING)\n");
                    g_netMode = NET_OFF; g_netPeerLost = 0;
                }

                /* 12.6 其余在线函数冒烟：没开 socket 时调用也必须安全返回，加入界面能正常画 */
                g_netSock = INVALID_SOCKET;
                g_netMode = NET_OFF; g_netPeerLost = 0; g_netJoinState = 0;
                g_menu = 1;
                net_host_poll_input();
                net_host_tick(FIXED_DT * 2.0f);
                net_join_update(0.016f);
                net_client_poll(0.016f);
                net_client_send_input();
                render_join_screen();
                net_back_to_online_menu();
                net_host_wait_update(0.016f);
                net_parse_cmdline("");
                net_shutdown();
                printf("12.6 在线函数冒烟（无 socket 调用各函数 + 画加入界面）: menu=%d (应=2)  %s\n",
                       g_menu, g_menu == 2 ? "[PASS]" : "[FAIL]");
                if (g_menu != 2) ok = 0;
                g_netMode = NET_OFF; g_netTyping = 0; g_menu = 1;
            }

            /* ================= 13. 4.7 经济 / 车库 / 全屏 / 新地图自检 ================= */
            {
                int i, m0, need;
                int unlockAll = (1 << VEHICLE_COUNT) - 1;
                char pth[MAX_PATH];

                /* 13.1 经济初值（先删掉旧存档，保证从默认值开始） */
                g_netMode = NET_OFF; g_netTyping = 0;
                g_allyEnabled = 0;
                srand(2026);
                g_planeSel = 3; g_gameMode = GM_TANK; g_numPlayers = 1; g_levelIdx = 0; g_menu = 0;
                memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                g_mouseDown = 0; g_mousePrev = 0;
                g_mouseX = 8; g_mouseY = 690;   /* 放到按钮外的空白处，免得鼠标悬停抢走键盘选择 */
                progress_name(pth, (int)sizeof(pth));
                DeleteFileA(pth);
                g_money = 300; g_unlocked = (1 << 0) | (1 << 1) | (1 << 4);
                g_matchEarn = 0; g_matchKills = 0; g_payoutDone = 0; g_lastPayout = 0;
                g_shopDelay = -1.0f; g_garMsg[0] = '\0';
                progress_load();             /* 没有存档 -> 应保持默认（也顺便让这个函数被真正调用） */
                {
                    int n = 0;
                    for (i = 0; i < VEHICLE_COUNT; i++) if (veh_owned(i)) n++;
                    printf("13.1 起步资金 $%d 已解锁 %d/%d (应 300 / 3)  存档文件 %s  %s\n",
                           g_money, n, VEHICLE_COUNT, g_moneySaved ? "可读" : "无",
                           (g_money == 300 && n == 3) ? "[PASS]" : "[FAIL]");
                    if (g_money != 300 || n != 3) ok = 0;
                }

                /* 13.2 没买过的载具不让切 */
                reset_game();
                if (g_player) { g_pHp[0] = g_pMaxHp[0] = 999999; g_player->hp = g_player->maxHp = 999999; }
                m0 = g_player ? g_player->spec : -1;
                player_switch_vehicle(5);            /* BMPT 没买 -> 应被拒 */
                printf("13.2 未购买切 BMPT: spec=%d (应仍=%d)  提示=%s  %s\n",
                       g_player ? g_player->spec : -1, m0, g_pNotice[0],
                       (g_player && g_player->spec == m0) ? "[PASS]" : "[FAIL]");
                if (g_player && g_player->spec != m0) ok = 0;

                /* 13.3 击毁敌车立刻进账 */
                {
                    int before = g_money;
                    int bounty = 0;
                    for (i = 0; i < MAX_ENTITIES; i++) {
                        Entity *e = &g_ent[i];
                        if (e->active && e->type == T_TANK && e->team == 1) {
                            bounty = g_econ[e->spec].bounty;
                            destroy_tank_scored(e, 0);
                            break;
                        }
                    }
                    printf("13.3 击毁一辆敌车: $%d -> $%d (应 +%d)  本局计数 kills=%d earn=%d  %s\n",
                           before, g_money, bounty, g_matchKills, g_matchEarn,
                           (g_money == before + bounty && g_matchKills == 1) ? "[PASS]" : "[FAIL]");
                    if (bounty <= 0 || g_money != before + bounty || g_matchKills != 1) ok = 0;
                }

                /* 13.4 局末结算（match_end 只发一次，并弹出车库倒计时） */
                {
                    int before = g_money;
                    g_time = 20.0f;                 /* 存活 20 秒 -> 工资里 +40 */
                    g_state = 0; g_payoutDone = 0;
                    match_end();
                    need = MATCH_APPEAR + MATCH_PER_KILL * g_matchKills + (int)(MATCH_PER_SEC * 20.0f);
                    printf("13.4 局末结算: $%d -> $%d (应 +%d)  state=%d 自动进车库倒计时=%.1fs  %s\n",
                           before, g_money, need, g_state, g_shopDelay,
                           (g_money == before + need && g_state == 1 && g_shopDelay > 0.0f) ? "[PASS]" : "[FAIL]");
                    if (g_money != before + need || g_state != 1 || g_shopDelay <= 0.0f) ok = 0;
                    m0 = g_money;
                    match_payout();                 /* 重复调用不该再发钱 */
                    if (g_money != m0) { printf("13.4b [FAIL] 结算重复发钱!\n"); ok = 0; }
                    else printf("13.4b 结算幂等（再调一次不加钱）: [PASS]\n");
                }

                /* 13.5 存档写 / 读往返 */
                {
                    FILE *fp;
                    g_money = 4321;
                    g_unlocked |= (1 << 6);         /* CM25 */
                    progress_save();
                    fp = fopen(pth, "r");
                    printf("13.5 存档文件: %s  %s\n", pth, fp ? "[PASS]" : "[FAIL]");
                    if (fp) fclose(fp); else ok = 0;
                    g_money = 0; g_unlocked = 0;
                    progress_load();
                    printf("     读回: $%d (应=4321) 已解锁 CM25=%d 基础三辆=%d%d%d  %s\n",
                           g_money, veh_owned(6), veh_owned(0), veh_owned(1), veh_owned(4),
                           (g_money == 4321 && veh_owned(6) && veh_owned(0) && veh_owned(1) && veh_owned(4))
                               ? "[PASS]" : "[FAIL]");
                    if (g_money != 4321 || !veh_owned(6) || !veh_owned(0) || !veh_owned(1) || !veh_owned(4)) ok = 0;
                }

                /* 13.6 车库购买：钱不够 / 钱够 */
                {
                    int before2, n0;
                    g_menu = 1; g_menuSel = 5; g_state = 1; g_shopDelay = -1.0f;   /* 5 = 车库 */
                    memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                    g_key[VK_RETURN] = 1; g_keyPrev[VK_RETURN] = 0;
                    handle_menu_input();
                    printf("13.6 主菜单 ENTER 车库: menu=%d (应=5)  %s\n", g_menu, g_menu == 5 ? "[PASS]" : "[FAIL]");
                    if (g_menu != 5) ok = 0;

                    g_money = 100; g_unlocked = (1 << 0) | (1 << 1) | (1 << 4);
                    g_garSel = 5;                              /* BMPT 4200，钱不够 */
                    before2 = g_money;
                    memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                    g_key[VK_RETURN] = 1; g_keyPrev[VK_RETURN] = 0;
                    handle_shop_input();
                    printf("     钱不够买 BMPT: $%d 拥有=%d 提示=%s  %s\n",
                           g_money, veh_owned(5), g_garMsg,
                           (g_money == before2 && !veh_owned(5)) ? "[PASS]" : "[FAIL]");
                    if (g_money != before2 || veh_owned(5)) ok = 0;

                    g_money = 9000; g_garSel = 5;
                    memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                    g_key[VK_RETURN] = 1; g_keyPrev[VK_RETURN] = 0;
                    handle_shop_input();
                    n0 = veh_owned(5);
                    printf("     有钱买 BMPT: $9000 -> $%d (应 4800) 拥有=%d 提示=%s  %s\n",
                           g_money, n0, g_garMsg, (n0 && g_money == 4800) ? "[PASS]" : "[FAIL]");
                    if (!n0 || g_money != 4800) ok = 0;

                    render_shop();
                    save_bmp("selftest_garage.bmp");
                    printf("     车库截图: selftest_garage.bmp\n");

                    memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                    g_key[VK_ESCAPE] = 1; g_keyPrev[VK_ESCAPE] = 0;
                    handle_shop_input();
                    printf("     车库 ESC 回主菜单: menu=%d (应=1)  %s\n", g_menu, g_menu == 1 ? "[PASS]" : "[FAIL]");
                    if (g_menu != 1) ok = 0;
                }

                /* 13.7 局末自动弹车库（engine_frame 的倒计时） */
                {
                    int frames;
                    g_money = 9000; g_unlocked = unlockAll;
                    reset_game();
                    if (g_player) { g_pHp[0] = g_pMaxHp[0] = 999999; g_player->hp = g_player->maxHp = 999999; }
                    g_state = 1;
                    g_shopDelay = 0.5f;
                    for (frames = 0; frames < 60 && g_menu != 5; frames++) engine_frame(FIXED_DT);
                    printf("13.7 局末倒计时到点自动进车库: menu=%d (应=5) 跑了 %d 帧  %s\n",
                           g_menu, frames, g_menu == 5 ? "[PASS]" : "[FAIL]");
                    if (g_menu != 5) ok = 0;
                    g_menu = 0; g_shopDelay = -1.0f;
                }

                /* 13.8 全屏切换 + 鼠标坐标换算 */
                {
                    int lx = -1, ly = -1;
                    g_fullscreen = 0; g_rsW = WIN_W; g_rsH = WIN_H;
                    fullscreen_set(1);
                    printf("13.8 全屏: 状态=%d 客户区=%dx%d (应=1920x1080)  %s\n",
                           g_fullscreen, g_rsW, g_rsH,
                           (g_fullscreen && g_rsW == 1920 && g_rsH == 1080) ? "[PASS]" : "[FAIL]");
                    if (!g_fullscreen || g_rsW != 1920 || g_rsH != 1080) ok = 0;
                    mouse_to_logic(960, 540, &lx, &ly);           /* 全屏正中 -> 逻辑正中 */
                    printf("     屏幕 960,540 -> 逻辑 %d,%d (应=%d,%d)  %s\n",
                           lx, ly, WIN_W / 2, WIN_H / 2,
                           (lx == WIN_W / 2 && ly == WIN_H / 2) ? "[PASS]" : "[FAIL]");
                    if (lx != WIN_W / 2 || ly != WIN_H / 2) ok = 0;
                    mouse_to_logic(3840, 2160, &lx, &ly);         /* 越界要被夹住 */
                    if (lx != WIN_W - 1 || ly != WIN_H - 1) { printf("13.8b [FAIL] 越界裁剪\n"); ok = 0; }
                    fullscreen_set(0);
                    printf("     退出全屏: 状态=%d 客户区=%dx%d (应=0 / %dx%d)  %s\n",
                           g_fullscreen, g_rsW, g_rsH, WIN_W, WIN_H,
                           (!g_fullscreen && g_rsW == WIN_W && g_rsH == WIN_H) ? "[PASS]" : "[FAIL]");
                    if (g_fullscreen || g_rsW != WIN_W || g_rsH != WIN_H) ok = 0;
                }

                /* 13.9 九张地图（含 4 张新图）尺寸 / 障碍上限 / 跑帧不变量 */
                {
                    int allOk = 1, keep = g_levelIdx, lv2;
                    for (lv2 = 0; lv2 < LEVEL_COUNT; lv2++) {
                        int j, bad = 0, enemies = 0;
                        g_levelIdx = lv2;
                        reset_game();
                        if (g_player) { g_pHp[0] = g_pMaxHp[0] = 999999; g_player->hp = g_player->maxHp = 999999; }
                        for (j = 0; j < 90; j++) {
                            engine_frame(FIXED_DT);
                            if (g_wallCount > MAX_WALLS || g_tuftCount > MAX_TUFT) bad = 1;
                        }
                        for (j = 0; j < MAX_ENTITIES; j++)
                            if (g_ent[j].active && g_ent[j].type == T_TANK && g_ent[j].team == 1) enemies++;
                        printf("13.9 地图%d %-13s %.0fx%.0f | 障碍 %d/%d 草丛 %d/%d | 场上敌车 %d (上限 2)\n",
                               lv2 + 1, g_level->name, g_level->worldW, g_level->worldH,
                               g_wallCount, MAX_WALLS, g_tuftCount, MAX_TUFT, enemies);
                        if (g_level->worldW < 8000.0f || g_level->worldH < 5500.0f || bad ||
                            enemies > 2 || !g_player || !g_player->active) allOk = 0;
                        if (lv2 == 5) {                 /* 新图：红岩峡谷截图 */
                            g_flash = 0.0f; g_shake = 0.0f; g_shakeX = g_shakeY = 0.0f;
                            render();
                            save_bmp("selftest_map_canyon.bmp");
                        }
                    }
                    g_levelIdx = keep;
                    printf("  %s\n", allOk ? "[PASS] 9 张地图 >= 8000x5500，障碍不超上限，跑帧正常"
                                           : "[FAIL] 地图检查未通过");
                    if (!allOk) ok = 0;
                    if (LEVEL_COUNT != 9) { printf("     [FAIL] 地图数量不是 9\n"); ok = 0; }
                }

                /* 13.10 联机快照里的资金 / 解锁位往返（房主 -> 客户端） */
                {
                    static unsigned char nbuf[NET_MAX_PACKET];
                    int len, mback = g_money, uback = g_unlocked;
                    g_money = 777; g_unlocked = (1 << 2) | (1 << 7);
                    g_state = 0;
                    len = net_build_state(nbuf, (int)sizeof(nbuf));
                    g_money = 1; g_unlocked = 0;
                    if (len > 0) net_apply_state(nbuf, len);
                    printf("13.10 快照同步资金: 客户端 $%d (应=777)  CM25拥有=%d(应0)  防空车拥有=%d(应1)  %s\n",
                           g_money, veh_owned(6), veh_owned(7),
                           (g_money == 777 && !veh_owned(6) && veh_owned(7)) ? "[PASS]" : "[FAIL]");
                    if (g_money != 777 || veh_owned(6) || !veh_owned(7)) ok = 0;
                    g_money = mback; g_unlocked = uback;
                    g_netMode = NET_OFF;
                }

                DeleteFileA(pth);          /* 自检产生的存档清掉，别污染仓库 */
                printf("13 节结束：资金 %d 解锁位 0x%x\n", g_money, (unsigned)g_unlocked);
            }

            /* ================= 14. 4.8 自检：高清倍率 / 3 种经典坦克 / 闯关模式 ================= */
            printf("\n===== 14. 4.8 新内容自检 =====\n");
            {
                int i14, f14;
                int scOk = 1, tankOk = 1, campOk = 1;
                int moneyBefore;
                char campPath[MAX_PATH];

                g_netMode = NET_OFF; g_netTyping = 0; g_camp = 0; g_campStage = 0;
                g_campCleared = 0; g_campLvIdx = 0; g_campKills = 0; g_campBanner = 0.0f;
                g_allyEnabled = 1;
                g_unlocked = (1u << VEHICLE_COUNT) - 1u;
                g_money = 1000;
                srand(2026);

                /* 14.1 渲染倍率：1x/2x/3x 后缓冲尺寸与图元落点 */
                {
                    int tryS[4] = { 1, 2, 3, 4 };
                    for (i14 = 0; i14 < 4; i14++) {
                        int s = tryS[i14];
                        if (!render_alloc(s)) { scOk = 0; continue; }
                        clear(RGB32(10, 20, 30));
                        fill_rect(100, 100, 50, 40, RGB32(255, 0, 0));
                        if (g_fbW != WIN_W * s || g_fbH != WIN_H * s) scOk = 0;
                        /* 逻辑 (110,110) 应该在设备 (110*s, 110*s) 上是红色 */
                        if (g_fb[(110 * s) * g_fbW + (110 * s)] != RGB32(255, 0, 0)) scOk = 0;
                        if (g_fb[(300 * s) * g_fbW + (300 * s)] != RGB32(10, 20, 30)) scOk = 0;
                        printf("14.1 倍率 x%d -> 后缓冲 %dx%d 采样(110,110)=%06x (2x 时 %s)\n",
                               s, g_fbW, g_fbH, g_fb[(110 * s) * g_fbW + (110 * s)],
                               (s == 2) ? "应为红" : "");
                    }
                    printf("     高分辨率图元对齐 %s\n", scOk ? "[PASS]" : "[FAIL]");
                    if (!scOk) ok = 0;
                    /* 掉帧自动降档：3x + 低帧率 -> 自动降到 2x，并且不再立刻继续降 */
                    if (render_alloc(3)) {
                        int before14 = g_rsScale;
                        g_scaleUser = 0; g_scaleSlow = 0.0f; g_scaleLock = 0.0f;
                        g_fps = 8.0f;
                        render_fps_guard(3.0f, 8.0f);
                        printf("     掉帧保护：x%d + FPS8 跑 3 秒 -> x%d（应 %d） 提示=%s  %s\n",
                               before14, g_rsScale, before14 - 1, g_scaleText,
                               (g_rsScale == before14 - 1) ? "[PASS]" : "[FAIL]");
                        if (g_rsScale != before14 - 1) ok = 0;
                        render_fps_guard(3.0f, 8.0f);      /* 冷却期内不应连着降两档 */
                        if (g_rsScale != before14 - 1) {
                            printf("     [FAIL] 冷却没生效，连降了两档\n"); ok = 0;
                        }
                        /* 手动锁定后不再自动降（等价于玩家按 F10 强制 x3） */
                        g_scaleUser = 3; g_scaleLock = 0.0f; g_scaleSlow = 0.0f; g_fps = 5.0f;
                        render_apply();
                        render_fps_guard(6.0f, 5.0f);
                        printf("     F10 锁 x3 后掉帧也不自动降档 -> x%d  %s\n",
                               g_rsScale, (g_rsScale == 3) ? "[PASS]" : "[FAIL]");
                        if (g_rsScale != 3) ok = 0;
                        g_scaleUser = 0; g_fps = 60.0f;
                    } else {
                        printf("     [FAIL] 降档流程里 render_alloc 失败\n"); ok = 0;
                    }
                    /* 出图前清掉降档提示，免得截图里挡着界面 */
                    g_scaleNotice = 0.0f; g_scaleText[0] = 0;
                    /* 14.1b 真高分辨率出图：2x（2240x1400）画主菜单与战场，验证字体/UI 不糊 */
                    if (render_alloc(2)) {
                        int hdOk = 1, k14;
                        g_rsW = WIN_W * 2; g_rsH = WIN_H * 2;      /* 当作 2560 宽屏全屏 */
                        g_camp = 0; g_menu = 1; g_menuSel = 4;
                        g_mouseX = 8; g_mouseY = 690;
                        render_menu();
                        save_bmp("selftest_menu_hd.bmp");
                        printf("     2x 主菜单截图: %dx%d  文件字节 %s\n",
                               g_fbW, g_fbH, "selftest_menu_hd.bmp");
                        g_menu = 0;
                        g_levelIdx = 5; g_numPlayers = 1; g_allyEnabled = 1;
                        srand(2026);
                        reset_game();
                        if (g_player) { g_pHp[0] = g_pMaxHp[0] = 999999; g_player->hp = g_player->maxHp = 999999; }
                        for (k14 = 0; k14 < 90; k14++) engine_frame(FIXED_DT);
                        g_flash = 0.0f; g_shake = 0.0f; g_shakeX = g_shakeY = 0.0f;
                        render();
                        save_bmp("selftest_battle_hd.bmp");
                        if (g_fbW != WIN_W * 2 || g_fbH != WIN_H * 2) hdOk = 0;
                        printf("     2x 战场截图: %dx%d（= 1120x700 的 2 倍真像素）  %s\n",
                               g_fbW, g_fbH, hdOk ? "[PASS]" : "[FAIL]");
                        if (!hdOk) ok = 0;
                        g_rsW = WIN_W; g_rsH = WIN_H;
                    }
                    g_scaleNotice = 0.0f; g_scaleText[0] = 0; g_scaleSlow = 0.0f;
                    if (!render_alloc(1)) ok = 0;      /* 放回 1x 继续后面的用例 */
                }

                /* 14.2 三种经典坦克：数据表齐全、能切换、外观各不同 */
                {
                    const char *nm[3];
                    int uniq = 1;
                    for (i14 = 0; i14 < 3; i14++) {
                        int sp = 8 + i14;
                        if (!g_econ[sp].cn || !g_econ[sp].cn[0]) tankOk = 0;
                        if (g_playerSpecs[sp].hp <= 0 || g_specs[sp].hp <= 0) tankOk = 0;
                        if (g_playerSpecs[sp].damage <= 0 || g_specs[sp].damage <= 0) tankOk = 0;
                        if (g_econ[sp].price <= 0 || g_econ[sp].bounty <= 0) tankOk = 0;
                    }
                    if (!strcmp(g_specs[8].name, g_specs[9].name) ||
                        !strcmp(g_specs[9].name, g_specs[10].name) ||
                        !strcmp(g_specs[8].name, g_specs[10].name)) uniq = 0;
                    nm[0] = g_specs[8].name; nm[1] = g_specs[9].name; nm[2] = g_specs[10].name;
                    g_gameMode = GM_TANK; g_numPlayers = 1; g_levelIdx = 0; g_menu = 0;
                    reset_game();
                    for (i14 = 0; i14 < 3; i14++) {
                        if (g_player) { g_pHp[0] = g_pMaxHp[0] = 999999; g_player->hp = g_player->maxHp = 999999; }
                        player_switch_vehicle(8 + i14);
                        if (!g_player || g_player->spec != 8 + i14) tankOk = 0;
                        if (g_pMaxHp[0] != (int)g_playerSpecs[8 + i14].hp) tankOk = 0;
                    }
                    printf("14.2 经典坦克 %s / %s / %s：玩家血 %.0f/%.0f/%.0f 伤 %.0f/%.0f/%.0f，价格 $%d/$%d/$%d  %s\n",
                           nm[0], nm[1], nm[2],
                           g_playerSpecs[8].hp, g_playerSpecs[9].hp, g_playerSpecs[10].hp,
                           g_playerSpecs[8].damage, g_playerSpecs[9].damage, g_playerSpecs[10].damage,
                           g_econ[8].price, g_econ[9].price, g_econ[10].price,
                           (tankOk && uniq) ? "[PASS]" : "[FAIL]");
                    if (!tankOk || !uniq) ok = 0;
                }

                /* 14.3 T-34 倾斜装甲：同样角度的 AP 弹，打 T-34 要能跳弹 */
                {
                    int spec2[2] = { T34_SPEC, 1 };
                    int jump[2] = { 0, 0 };
                    for (i14 = 0; i14 < 2; i14++) {
                        Entity *e, *b;
                        float dx, dy;
                        reset_game();
                        e = spawn(T_TANK);
                        if (!e) { ok = 0; break; }
                        e->spec = spec2[i14];
                        e->r = g_specs[spec2[i14]].radius;
                        e->hp = e->maxHp = 99999;
                        e->team = 1;
                        e->x = (g_player ? g_player->x : 600.0f) + 520.0f;
                        e->y = (g_player ? g_player->y : 500.0f);
                        e->heading = 0.0f;
                        e->update = NULL;
                        b = spawn(T_BULLET);
                        if (!b) { ok = 0; break; }
                        /* 一颗几乎贴着侧面掠过去的 AP 弹（方向与侧面夹角很小 -> 应该被弹开） */
                        b->team = 0; b->shell = 1; b->rico = 0; b->ammo = AMMO_AP;
                        b->r = 3.0f; b->damage = 40.0f; b->life = 3.0f;
                        b->x = e->x - 20.0f; b->y = e->y - e->r - 1.0f;
                        b->vx = 300.0f; b->vy = 40.0f;
                        for (f14 = 0; f14 < 60; f14++) {
                            dx = b->x - e->x; dy = b->y - e->y;
                            if (sqrtf(dx * dx + dy * dy) < b->r + e->r + 3.0f)
                                try_ricochet(b, e);
                            if (b->rico > jump[i14]) jump[i14] = b->rico;
                            upd_bullet(b, FIXED_DT);
                            if (!b->active) break;
                        }
                        printf("14.3 %-8s 掠射 AP：跳弹 %d 次，车体掉血 %d  %s\n",
                               g_specs[spec2[i14]].name, jump[i14], 99999 - e->hp,
                               jump[i14] > 0 ? "弹开了" : "打穿了");
                    }
                    if (jump[0] <= 0) {
                        printf("     [FAIL] T-34 倾斜装甲没能跳弹\n");
                        ok = 0;
                    } else {
                        printf("     跳弹 [PASS]（T-34 倾斜装甲弹开 %d 次）\n", jump[0]);
                    }
                }

                /* 14.4 闯关：选关界面截图 + 锁定关系 */
                {
                    g_menu = MENU_CAMP; g_campSel = 0;
                    render_camp_select();
                    save_bmp("selftest_camp.bmp");
                    memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                    g_menu = MENU_CAMP; g_campSel = 0;
                    g_mouseX = 8; g_mouseY = 690;
                    g_key['1' + 3] = 1; g_keyPrev['1' + 3] = 0;      /* 直选第 4 关（未解锁） */
                    handle_camp_input();
                    printf("14.4 选关界面截图 selftest_camp.bmp；未解锁第 4 关选中=%d 已通关掩码=0x%x  %s\n",
                           g_campSel, (unsigned)g_campCleared,
                           (g_campSel == 3 && g_menu == MENU_CAMP) ? "[PASS]" : "[FAIL]");
                    if (g_campSel != 3 || g_menu != MENU_CAMP) ok = 0;
                    memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                    g_key[VK_RETURN] = 1; g_keyPrev[VK_RETURN] = 0;  /* 锁着的关不让进 */
                    handle_camp_input();
                    printf("     锁定关按 ENTER：menu=%d (应仍=%d 选关)  %s\n",
                           g_menu, MENU_CAMP, (g_menu == MENU_CAMP) ? "[PASS]" : "[FAIL]");
                    if (g_menu != MENU_CAMP) ok = 0;
                }

                /* 14.5 打第 1 关：击毁配额 -> 过关发奖金 + 解锁 + 存档 */
                {
                    const CampLevel *c = &g_campLv[0];
                    moneyBefore = g_money;
                    g_menu = 0;
                    camp_start(0);
                    printf("14.5 camp_start(0): menu=%d 地图=%d(应=%d) 关内击毁=%d 目标=%d 敌人血量倍率=%d%% 伤害倍率=%.2f  %s\n",
                           g_menu, g_levelIdx, c->map, g_campKills, c->quota,
                           camp_max_hp_pct(), camp_dmg_pct(),
                           (g_menu == 0 && g_camp && g_levelIdx == c->map) ? "[PASS]" : "[FAIL]");
                    if (!g_camp || g_menu != 0 || g_levelIdx != c->map) campOk = 0;
                    /* 关卡进行中截图（右上角 STAGE / TARGET / 进度条） */
                    if (g_player) { g_pHp[0] = g_pMaxHp[0] = 999999; g_player->hp = g_player->maxHp = 999999; }
                    for (f14 = 0; f14 < 60; f14++) engine_frame(FIXED_DT);
                    g_flash = 0.0f; g_shake = 0.0f; g_shakeX = g_shakeY = 0.0f;
                    render();
                    save_bmp("selftest_camp_ingame.bmp");
                    /* 场上敌车必须来自本关型号池（第 1 关只有轻/中） */
                    {
                        int q, badPool = 0, seen = 0;
                        for (q = 0; q < MAX_ENTITIES; q++) {
                            Entity *e = &g_ent[q];
                            int k;
                            if (!e->active || e->type != T_TANK || e->team != 1 || e->ally) continue;
                            seen++;
                            {
                                int inPool = 0;
                                for (k = 0; k < c->poolN; k++) if (c->pool[k] == e->spec) inPool = 1;
                                if (!inPool) badPool = 1;
                            }
                            if (e->maxHp != (int)((float)g_specs[e->spec].hp * (float)c->hpMul / 100.0f)) badPool = 1;
                        }
                        printf("     场上敌车 %d 辆全部来自本关型号池且血量按 %d%% 加成  %s\n",
                               seen, c->hpMul, badPool ? "[FAIL]" : "[PASS]");
                        if (badPool || seen == 0) campOk = 0;
                    }
                    /* 打到配额 */
                    if (g_player) { g_pHp[0] = g_pMaxHp[0] = 999999; g_player->hp = g_player->maxHp = 999999; }
                    for (i14 = 0; i14 < c->quota; i14++) {
                        int q;
                        Entity *en = NULL;
                        for (q = 0; q < MAX_ENTITIES; q++) {
                            Entity *e = &g_ent[q];
                            if (e->active && e->type == T_TANK && e->team == 1 && !e->ally) { en = e; break; }
                        }
                        if (!en) { engine_frame(FIXED_DT); i14--; continue; }   /* 等下一辆刷出来 */
                        module_break(en, MOD_AMMO);   /* 打爆弹药架殉爆，走真实击杀结算 */
                        engine_frame(FIXED_DT);
                        if (i14 == 0 && g_player) { g_pHp[0] = g_pMaxHp[0] = 999999; g_player->hp = g_player->maxHp = 999999; }
                    }
                    for (i14 = 0; i14 < 20 && g_campStage == 0; i14++) engine_frame(FIXED_DT);
                    printf("     击毁 %d/%d -> stage=%d 资金 $%d(应 +%d 过关奖) 已通关掩码=0x%x(应 bit0)  %s\n",
                           g_campKills, c->quota, g_campStage, g_money, c->reward,
                           (unsigned)g_campCleared,
                           (g_campStage == 1 && g_money >= moneyBefore + c->reward &&
                            (g_campCleared & 1)) ? "[PASS]" : "[FAIL]");
                    if (g_campStage != 1 || g_money < moneyBefore + c->reward || !(g_campCleared & 1)) campOk = 0;
                    /* 过关横幅截图 */
                    g_flash = 0.0f; g_shake = 0.0f; g_shakeX = g_shakeY = 0.0f;
                    render();
                    save_bmp("selftest_camp_clear.bmp");
                    /* 存档写入 C 行 */
                    progress_name(campPath, (int)sizeof(campPath));
                    progress_save();
                    g_campCleared = 0;
                    progress_load();
                    printf("     progress.sav 里的 C 行读回：掩码=0x%x (应=1)  %s\n",
                           (unsigned)g_campCleared, (g_campCleared & 1) ? "[PASS]" : "[FAIL]");
                    if (!(g_campCleared & 1)) campOk = 0;
                    /* 解锁后第 2 关可选 */
                    g_menu = MENU_CAMP; g_campSel = 0;
                    render_camp_select();
                    save_bmp("selftest_camp2.bmp");
                    printf("14.6 过关后解锁：camp_unlocked(0)=%d (1)=%d (2)=%d  %s\n",
                           camp_unlocked(0), camp_unlocked(1), camp_unlocked(2),
                           (camp_unlocked(0) && camp_unlocked(1) && !camp_unlocked(2)) ? "[PASS]" : "[FAIL]");
                    if (!camp_unlocked(0) || !camp_unlocked(1) || camp_unlocked(2)) campOk = 0;
                    /* 14.7 闯关里被打死 = 失败，钱保留，R 重打本关 */
                    {
                        int keep = g_money;
                        g_menu = 0;
                        camp_start(0);
                        if (g_player) { g_pHp[0] = 1; g_player->hp = 1; }
                        damage_player(g_player, 999.0f, g_player->x, g_player->y);
                        engine_frame(FIXED_DT);
                        printf("14.7 闯关阵亡：state=%d stage=%d 资金 $%d(应>=%d) 已通关掩码=0x%x(不应变)  %s\n",
                               g_state, g_campStage, g_money, keep, (unsigned)g_campCleared,
                               (g_state == 1 && g_campStage == 2) ? "[PASS]" : "[FAIL]");
                        if (g_state != 1 || g_campStage != 2) campOk = 0;
                        memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                        g_key['R'] = 1; g_keyPrev['R'] = 0;
                        handle_hotkeys();
                        printf("     按 R 重打：camp=%d 本关击毁=%d(应0) stage=%d(应0) state=%d(应0)  %s\n",
                               g_camp, g_campKills, g_campStage, g_state,
                               (g_camp && g_campKills == 0 && g_campStage == 0 && g_state == 0) ? "[PASS]" : "[FAIL]");
                        if (!g_camp || g_campKills != 0 || g_campStage != 0 || g_state != 0) campOk = 0;
                        /* M 回选关 */
                        memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                        g_key['M'] = 1; g_keyPrev['M'] = 0;
                        handle_hotkeys();
                        printf("     按 M：menu=%d (应=%d 选关)  %s\n",
                               g_menu, MENU_CAMP, (g_menu == MENU_CAMP) ? "[PASS]" : "[FAIL]");
                        if (g_menu != MENU_CAMP) campOk = 0;
                    }
                    /* 14.8 本机全解锁开关（exe 同目录的 unlock_all.txt） */
                    {
                        int f0, f1, f2, allOn, allOff, ownAll = 1, vi8;
                        FILE *pf = fopen("unlock_probe.tmp", "wb");
                        if (pf) fclose(pf);
                        f0 = unlock_all_file("unlock_probe.tmp");     /* 文件在 -> 1 */
                        remove("unlock_probe.tmp");
                        f1 = unlock_all_file("unlock_probe.tmp");     /* 删掉 -> 0 */
                        f2 = unlock_all_file("unlock_all.txt");       /* 本机这张盘上有没有 */
                        g_unlocked = (1u << 0) | (1u << 1) | (1u << 4);
                        g_unlockAll = 1;
                        unlock_all_apply();
                        allOn = (g_unlocked == ((1u << VEHICLE_COUNT) - 1u));
                        for (vi8 = 0; vi8 < VEHICLE_COUNT; vi8++) if (!veh_owned(vi8)) ownAll = 0;
                        g_unlockAll = 0;
                        g_unlocked = (1u << 0);
                        unlock_all_apply();
                        allOff = (g_unlocked == (1u << 0));           /* 关着就不动存档结果 */
                        printf("14.8 全解锁开关：建文件探测=%d(应1) 删掉后=%d(应0) 本机 unlock_all.txt=%d\n",
                               f0, f1, f2);
                        printf("     开关开 -> %d 辆全部 veh_owned=%s 开关关 -> 解锁位不被改动=%s  %s\n",
                               VEHICLE_COUNT, ownAll ? "是" : "否", allOff ? "是" : "否",
                               (f0 && !f1 && allOn && ownAll && allOff) ? "[PASS]" : "[FAIL]");
                        if (!f0 || f1 || !allOn || !ownAll || !allOff) campOk = 0;
                        /* 开着开关画一张车库图，界面上能直接看出全解锁 */
                        g_unlockAll = 1;
                        g_unlocked = (1u << VEHICLE_COUNT) - 1u;
                        g_money = 4800; g_garPage = 1; g_garSel = 6; g_garMsg[0] = 0;
                        g_mouseX = 8; g_mouseY = 690;
                        render_shop();
                        save_bmp("selftest_garage_unlock.bmp");
                        g_unlockAll = 0; g_garPage = 0;
                        g_unlocked = (1u << VEHICLE_COUNT) - 1u;   /* 收尾用例仍按全解锁 */
                    }
                    /* 15.1 本地好友名录：加好友、去重、选中、存档回读 */
                    {
                        int fOk = 1;
                        g_frCount = 0; g_frSel = 0; g_frLoaded = 1;
                        if (!friends_add("192.168.1.20")) fOk = 0;
                        if (friends_add("192.168.1.20")) fOk = 0;   /* 重复 IP 应返回 0 */
                        friends_add("10.0.0.7");
                        if (g_frCount != 2) fOk = 0;
                        if (g_frSel != 1) fOk = 0;
                        friends_save();
                        g_frLoaded = 0; g_frCount = 0; g_frSel = 0;
                        friends_load();                              /* 从 friends.txt 回读 */
                        if (g_frCount != 2) fOk = 0;
                        if (strcmp(g_frIp[0], "192.168.1.20") != 0) fOk = 0;
                        DeleteFileA("friends.txt");
                        printf("15.1 好友名录：条数=%d(应2) 回读选中=%d(应0) 回读 IP=%s  %s\n",
                               g_frCount, g_frSel, g_frCount > 0 ? g_frIp[0] : "-",
                               fOk ? "[PASS]" : "[FAIL]");
                        if (!fOk) ok = 0;
                    }
                    /* 15.2 复活规则：玩家阵亡倒计时后重生，出战载具保留 */
                    {
                        int rOk = 1, t;
                        int spec;
                        g_matchActive = 1;
                        g_matchRule = MATCH_RULE_RESPAWN;
                        g_numPlayers = 1; g_levelIdx = 0;
                        memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
                        reset_game();
                        spec = g_player->spec;
                        g_pHp[0] = 1; g_player->hp = 1;
                        damage_player(g_player, 999.0f, g_player->x, g_player->y);
                        if (g_pDeadT[0] <= 0.0f) rOk = 0;                 /* 应进入倒计时 */
                        if (g_player && g_player->active) rOk = 0;
                        for (t = 0; t < (int)(PLAYER_RESPAWN_TIME / FIXED_DT) + 2; t++) engine_frame(FIXED_DT);
                        if (!g_player || !g_player->active) rOk = 0;
                        else {
                            if (g_player->spec != spec) rOk = 0;
                            if (g_pHp[0] <= 0) rOk = 0;
                        }
                        printf("15.2 玩家重生：存活=%d 载具=%d(应%d) HP=%d  %s\n",
                               (g_player && g_player->active), g_player ? g_player->spec : -1, spec,
                               g_pHp[0], rOk ? "[PASS]" : "[FAIL]");
                        if (!rOk) ok = 0;
                        g_matchActive = 0;
                    }
                    DeleteFileA(campPath);
                    if (!campOk) ok = 0;
                    printf("14 节闯关小结：%s\n", campOk ? "[PASS]" : "[FAIL]");
                    /* 恢复：闯关状态清掉，回到普通单机，免得影响后面的收尾 */
                    g_camp = 0; g_campStage = 0; g_campBanner = 0.0f; g_campCleared = 0;
                    g_menu = 0; g_levelIdx = 0; g_allyEnabled = 1;
                    reset_game();
                }
            }

            /* 收尾：把状态恢复成干净的游戏初始态 */
            g_allyEnabled = 0;
            g_planeSel = 3; g_gameMode = GM_TANK; g_numPlayers = 1; g_levelIdx = 0; g_menu = 0;
            g_fullscreen = 0; g_rsW = WIN_W; g_rsH = WIN_H;
            g_shopDelay = -1.0f;
            srand(2026);
            memset(g_key, 0, sizeof(g_key)); memset(g_keyPrev, 0, sizeof(g_keyPrev));
            g_mouseDown = 0; g_mousePrev = 0;
            reset_game();
        }

    printf("%s\n", ok ? "SELFTEST OK" : "SELFTEST FAILED");

    render_shutdown();
    DestroyWindow(hwnd);
    return ok ? 0 : 1;
}

#else  /* ======================= 正常游戏入口 ================================ */

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow)
{
    WNDCLASSA wc;
    MSG msg;
    double prev, acc = 0.0;
    LARGE_INTEGER freq;

    (void)hPrev;

    SetProcessDPIAware();
    timeBeginPeriod(1);

    QueryPerformanceFrequency(&freq);
    g_qpcFreqInv = 1.0 / (double)freq.QuadPart;

    memset(&wc, 0, sizeof(wc));
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = "MiniEngine3";
    if (!RegisterClassA(&wc)) return 1;

    {
        DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
        RECT rc = { 0, 0, WIN_W, WIN_H };
        AdjustWindowRect(&rc, style, FALSE);
        g_hwnd = CreateWindowExA(0, wc.lpszClassName,
                                 "MiniEngine 4.8 - garage shop, cash from kills, fullscreen, 9 maps, online co-op",
                                 style, CW_USEDEFAULT, CW_USEDEFAULT,
                                 rc.right - rc.left, rc.bottom - rc.top,
                                 NULL, NULL, hInst, NULL);
    }
    if (!g_hwnd) return 1;
    GetWindowRect(g_hwnd, &g_winRect);      /* 4.7：记住窗口态尺寸，退全屏时还原 */
    /* 窗口标题用宽字符设置，中文不会乱码 */
    SetWindowTextW(g_hwnd, L"嗯...我也不知道起什么名字好");

    if (!render_init(g_hwnd)) return 1;

    ShowWindow(g_hwnd, nShow);
    UpdateWindow(g_hwnd);
    SetForegroundWindow(g_hwnd);

    srand((unsigned)time(NULL));
    /* 本机专属：同目录有 unlock_all.txt 就全部载具解锁（GitHub 版本没这个文件） */
    g_unlockAll = unlock_all_file("unlock_all.txt");
    progress_load();             /* 4.7：读回上次的资金和已买载具 */
    friends_load();              /* 本地好友名录（friends.txt） */
    g_levelIdx = 0;
    g_numPlayers = 1;
    reset_game();
    g_menu = 1;                  /* 启动先进主菜单：单机 / 双人 / 空战 / 在线联机 */
    g_menuSel = 0;
    net_parse_cmdline(lpCmd);    /* 可选：--host / --join IP / --netlog 直接联机 */

    prev = now_sec();

    while (g_running) {
        double nowT;
        float frameDt;
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { g_running = 0; break; }
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (!g_running) break;

        input_poll();

        /* 4.7：F11 全屏 / 窗口切换；全屏时 ESC 先退回窗口，不会一下就把程序关掉 */
        if (key_pressed(VK_F11)) {
            fullscreen_set(!g_fullscreen);
            {
                char nb[72];
                snprintf(nb, sizeof(nb), "RENDER x%d  (%dx%d)", g_rsScale, g_fbW, g_fbH);
                g_scaleNotice = 2.2f;
                memcpy(g_scaleText, nb, sizeof(g_scaleText));
            }
        }
        /* 4.8：F10 切高清渲染倍率：自动 -> 1x -> 2x -> 3x -> 4x -> 自动 */
        if (key_pressed(VK_F10)) {
            int s;
            g_scaleUser = (g_scaleUser >= 4) ? 0 : g_scaleUser + 1;
            s = render_apply();
            snprintf(g_scaleText, sizeof(g_scaleText), "RENDER x%d  (%dx%d)", s, g_fbW, g_fbH);
            g_scaleNotice = 2.2f;
            hud_notice(g_scaleText, RGB32(150, 235, 255), 2.2f);
        }
        if (g_scaleNotice > 0.0f) g_scaleNotice -= 0.016f;
        render_fps_guard(0.016f, g_fps);   /* 4.8：自动模式下的掉帧降档保护 */
        if (g_fullscreen && key_pressed(VK_ESCAPE)) {
            fullscreen_set(0);
            g_keyPrev[VK_ESCAPE] = 1;      /* 吃掉这次 ESC，避免同帧又触发退出 */
        }

        nowT = now_sec();
        frameDt = (float)(nowT - prev);
        if (frameDt < 0.0f) frameDt = 0.0f;
        if (frameDt > 0.25f) frameDt = 0.25f;

        /* ESC：主菜单 / 游戏里退出；在线子菜单 / 大厅 / 加入界面里 ESC 是返回上一级（各自处理） */
        if (key_pressed(VK_ESCAPE) && g_menu <= 1) break;

        if (g_menu) {
            /* 菜单类界面：实时响应，不跑游戏逻辑 */
            if (g_menu == 2) {
                handle_online_menu_input();
                render_online_menu();
            } else if (g_menu == 3) {
                if (key_pressed(VK_ESCAPE)) net_back_to_online_menu();
                else {
                    net_host_wait_update(frameDt);
                    if (g_menu == 3) render_host_wait();
                }
            } else if (g_menu == 4) {
                if (key_pressed(VK_ESCAPE)) net_back_to_online_menu();
                else {
                    net_join_update(frameDt);
                    if (g_menu == 4) render_join_screen();
                }
            } else if (g_menu == 5) {
                /* 4.7 车库 / 商店 */
                handle_shop_input();
                render_shop();
            } else if (g_menu == MENU_CAMP) {
                /* 4.8 闯关选关 */
                handle_camp_input();
                render_camp_select();
            } else if (g_menu == MENU_MATCH) {
                /* 4.9 匹配模式：战前选择 + 排队 */
                handle_match_input();
                match_queue_update(frameDt);
                if (g_menu == MENU_MATCH) render_match();
            } else {
                handle_menu_input();
                render_menu();
            }
            acc = 0.0;
            prev = now_sec();
        } else {
            handle_hotkeys();

            if (g_netMode == NET_CLIENT) {
                /* 在线联机（客户端 = P2）：收主机快照画出来，同时把本地键鼠发给主机；自己不跑模拟 */
                net_client_poll(frameDt);
                net_client_send_input();
                g_fps = lerpf(g_fps, (frameDt > 0.0f) ? (1.0f / frameDt) : 60.0f, 0.15f);
                render();
                acc = 0.0;
                prev = nowT;
            } else {
                double t = nowT;
                float  dt = frameDt;
                int    steps = 0;
                prev = t;
                g_fps = lerpf(g_fps, (dt > 0.0f) ? (1.0f / dt) : 60.0f, 0.15f);

                acc += dt;
                while (acc >= FIXED_DT && steps < MAX_STEPS_PER_FRAME) {
                    if (g_netMode == NET_HOST) net_host_poll_input();
                    engine_frame(FIXED_DT);
                    if (g_netMode == NET_HOST) net_host_tick(FIXED_DT);
                    acc -= FIXED_DT;
                    steps++;
                }
                if (steps == MAX_STEPS_PER_FRAME) acc = 0.0f;
                if (steps == 0) render();
            }
        }

        present();

        {
            double t2 = now_sec();
            while (t2 - prev < 1.0 / 144.0) {
                Sleep(1);
                t2 = now_sec();
            }
        }
    }

    net_shutdown();
    render_shutdown();
    if (g_hwnd) DestroyWindow(g_hwnd);
    timeEndPeriod(1);
    return 0;
}

#endif
