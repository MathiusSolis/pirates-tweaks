/*
 * PiratesTweaks for LEGO Pirates of the Caribbean: The Video Game (PC, Steam, LEGOPirates.exe 1.1.0.0).
 *
 * Wide screens (16:9 up to 32:9): the HUD, menus, counters and on-screen effects are drawn with the world camera,
 * whose field of view narrows as the screen gets wider, so on wide screens they were too large, cut off, overlapping
 * or misplaced. Stutter: the frame limiter dropped to 60 fps while an area was being preloaded. Option: camera field
 * of view multiplier (zoom out).
 *
 * In-game menu "Pirates Tweaks" (F1 on the title screen and in the pause menu): FOV, aspect ratio and resolution,
 * saved to the INI. See the MENU section below.
 *
 * How it is built: every fix was first tested live on the running game (the Python scripts in tools/research). The
 * code caves those scripts write into the zero-filled end of .text (0xA31400..0xA32000) and the hook bytes were dumped from the game
 * into caves.h (tools/research/dump_caves.py). This mod writes the same bytes, and a thread keeps the correction
 * factors (float slots inside that block) up to date: they are recomputed when the world camera changes. See
 * docs/RESEARCH.md.
 *
 * The executable is protected by SteamStub: the code is decrypted after start-up, so the mod waits until the
 * original bytes appear at every hook site and patches nothing if they never match.
 */
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>

#include "caves.h"

#define VERSION "1.1"

/* Game data */
#define CAM_FOV        0x00E06F20u  /* world camera vertical field of view (radians), live */
#define CAM_ASPECT     0x00E06F28u  /* world camera aspect = 1 / screen ratio as the game uses it */
#define FOV_MUL_SITE1  0x007F8D9Bu  /* fmul qword [0xA727B0] (0.5) in the gameplay camera fov formula */
#define FOV_MUL_SITE2  0x007F9EB5u
#define GAME_HALF      0x00A727B0u  /* the game's double 0.5 */
#define CAM_APPLY      0x00493BE0u  /* FUN_00493be0: copy a camera (ecx) into another ([esp+4]) */
#define WORLD_CAMERA   0x00E06EE0u  /* destination of the world camera (fov at +0x40, aspect at +0x48) */
#define RATIO_GETTER   0x00416980u  /* screen ratio used by the whole game */
#define BASE_RATIO     (16.0 / 9.0)
#define MAX_RATIO      (32.0 / 9.0)

/* Factor slots inside the cave block (see docs/RESEARCH.md, "Live patch layout") */
#define F_ARROWS       0xA317B0u    /* aim arrows size: KF^2 */
#define F_CURSOR_X     0xA317B8u    /* aim cursor: ratio/(16/9) * KF */
#define F_CURSOR_Y     0xA317BCu    /* aim cursor: KF */
#define F_AIM_X        0xA317C0u    /* auto-aim marker record: Kx */
#define F_AIM_Y        0xA317C4u    /* auto-aim marker record: Ky */
#define F_PROMPT       0xA317C8u    /* button prompts: 1 (they follow the camera) */
#define F_FOV_HALF     0xA317D0u    /* double: 0.5 * FOV multiplier */
#define F_KX           0xA318F0u    /* flying effects (studs...): Kx */
#define F_KY           0xA318F4u    /* flying effects: Ky */
#define F_SHIFT        0xA319ECu    /* HUD corner groups: outward shift, camera units */
#define F_SIZE         0xA319F0u    /* HUD 3D: size * Ky */
#define F_POS          0xA319F4u    /* HUD 3D: position * Ky */
#define F_TEXT_X       0xA319F8u    /* HUD texts: x * (16/9)/ratio */
#define F_TEXT_SIZE    0xA319FCu    /* HUD texts: size (1) */
#define F_TEXT_SHIFT_P 0xA31A70u    /* HUD texts: outward shift, player 2 side */
#define F_TEXT_SHIFT_N 0xA31A74u    /* HUD texts: outward shift, player 1 side (negative) */
#define F_TEXT_Y       0xA31A78u    /* HUD texts: y (1) */
#define F_PANEL_X      0xA31BF0u    /* chapter panel icons: x * Kx */
#define F_PANEL_SIZE   0xA31BF4u    /* chapter panel icons: size * Ky */
#define F_PANEL_Y      0xA31BF8u    /* chapter panel icons: y * Ky * 0.949 */
#define F_PANEL_DXP    0xA31CE0u    /* chapter panel: right icon offset */
#define F_PANEL_DXN    0xA31CE4u    /* chapter panel: left icon offset */
#define F_HUB_WIDTH    0xA31CF0u    /* hub counter: text width * ratio/(16/9) */
#define F_PROMPT_ICON  0xA31CF8u    /* button prompt icon x, y (1, 1) */
#define F_BUYKEY_X     0xA31FF0u    /* key under a character to buy: 1/Kx */
#define F_BUYKEY_Y     0xA31FF4u    /* key under a character to buy: 1/Ky */

static FILE *g_log;
static double g_fov_mul = 1.0;
static int g_fix_stutter = 1;   /* FixStutter: frame limiter fix (0x477904 je -> jmp) */
static int g_ws_state = -1;   /* last state logged: 0 nothing to fix, 1 on, 2 not supported */
static float g_ratio_override; /* AspectRatio from the INI (0 = auto) */
static float g_last_aspect, g_last_fov;

static void UpdateFactors(float aspect, float fov);
static void SyncResolutionToIni(void);

/* Called by CamStub whenever the game applies a camera to the world camera (0xE06EE0): recompute only on change. */
void __cdecl OnCamera(const float *src)
{
    float fov = src[0x40 / 4], aspect = src[0x48 / 4];

    if (fov == g_last_fov && aspect == g_last_aspect)
        return;
    g_last_fov = fov;
    g_last_aspect = aspect;
    UpdateFactors(aspect, fov);
    SyncResolutionToIni();
}

static void Log(const char *fmt, ...)
{
    va_list ap;

    if (!g_log)
        return;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}

static void SetF(unsigned int addr, double v) { *(volatile float *)addr = (float)v; }

static void Neutral(void)
{
    SetF(F_ARROWS, 1); SetF(F_CURSOR_X, 1); SetF(F_CURSOR_Y, 1); SetF(F_AIM_X, 1); SetF(F_AIM_Y, 1);
    SetF(F_KX, 1); SetF(F_KY, 1); SetF(F_SHIFT, 0); SetF(F_SIZE, 1); SetF(F_POS, 1); SetF(F_TEXT_X, 1);
    SetF(F_TEXT_SHIFT_P, 0); SetF(F_TEXT_SHIFT_N, 0); SetF(F_PANEL_X, 1); SetF(F_PANEL_SIZE, 1); SetF(F_PANEL_Y, 1);
    SetF(F_PANEL_DXP, 0); SetF(F_PANEL_DXN, 0); SetF(F_HUB_WIDTH, 1); SetF(F_BUYKEY_X, 1); SetF(F_BUYKEY_Y, 1);
}

/* Recompute every factor from a camera (aspect = 1/ratio, vertical fov). The ratio is the camera's own (so the
 * game's aspect option and the AspectRatio setting are respected). Wider than 32:9 or narrower than 16:9: neutral,
 * the game draws as it always did. */
static void UpdateFactors(float aspect, float fov)
{
    double r, fov_game, ky, kx, kf, s, sx, tx;
    int state;

    if (!(aspect > 0.05f && aspect < 2.0f) || !(fov > 0.05f && fov < 3.0f))
        return;
    r = 1.0 / aspect;
    state = r > MAX_RATIO + 0.01 ? 2 : (r > BASE_RATIO + 0.01 ? 1 : 0);
    if (state != g_ws_state) {
        g_ws_state = state;
        Log("Screen ratio %.4f: %s", r, state == 1 ? "wide-screen fixes on" :
            state == 2 ? "wider than 32:9, not supported: wide-screen fixes off" : "16:9 or narrower: nothing to fix");
    }
    if (state == 2 || r < BASE_RATIO - 0.01) {
        Neutral();
        return;
    }
    fov_game = (1.0 / r + 0.75) * 0.5;                       /* the game's own fov for this shape */
    ky = tan(fov * 0.5) / tan(0.65625 * 0.5);                /* world camera vs the 16:9 HUD */
    kx = ky * r / BASE_RATIO;
    kf = tan(fov * 0.5) / tan(fov_game * 0.5);               /* FOV option (1 when off) */
    s = 0.748 * (1.0 - BASE_RATIO / r);                      /* HUD spread, screen units (0 at 16:9) */
    if (s < 0) s = 0;
    sx = 1.0 / (tan(fov * 0.5) * r);
    tx = BASE_RATIO / r;
    if (tx > 1) tx = 1;

    SetF(F_KX, kx); SetF(F_KY, ky);
    SetF(F_AIM_X, kx); SetF(F_AIM_Y, ky);
    SetF(F_ARROWS, kf * kf);
    SetF(F_CURSOR_X, r / BASE_RATIO * kf); SetF(F_CURSOR_Y, kf);
    SetF(F_SIZE, ky); SetF(F_POS, ky);
    SetF(F_SHIFT, s * 1.455 / sx);
    SetF(F_TEXT_X, tx);
    SetF(F_TEXT_SHIFT_P, s * 0.886); SetF(F_TEXT_SHIFT_N, -s * 0.866);
    SetF(F_PANEL_X, kx); SetF(F_PANEL_SIZE, ky);
    SetF(F_PANEL_Y, ky * (state == 1 ? 0.949 : 1.0));
    SetF(F_PANEL_DXP, -0.02 * (1.0 - tx)); SetF(F_PANEL_DXN, 0);
    SetF(F_HUB_WIDTH, r / BASE_RATIO);
    SetF(F_BUYKEY_X, 1.0 / kx); SetF(F_BUYKEY_Y, 1.0 / ky);
}

static int Write(uintptr_t addr, const void *bytes, size_t len)
{
    DWORD old;

    if (!VirtualProtect((void *)addr, len, PAGE_EXECUTE_READWRITE, &old))
        return 0;
    memcpy((void *)addr, bytes, len);
    VirtualProtect((void *)addr, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)addr, len);
    return 1;
}

/* "auto" -> 0; "w:h" -> w/h; a number -> that ratio. */
static float ParseRatio(const char *v)
{
    double a, b;

    if (sscanf(v, "%lf:%lf", &a, &b) == 2 && a > 0 && b > 0)
        return (float)(a / b);
    if (sscanf(v, "%lf", &a) == 1 && a > 0.5 && a < 10)
        return (float)a;
    return 0;
}

static int g_res_w, g_res_h;   /* Resolution from the INI, 0 = auto */
static int g_run_w, g_run_h;   /* resolution the game was started with (pcconfig after ApplyStartupConfig) */
static char g_ini[MAX_PATH];
static int g_menu_key = DIK_F1;   /* MenuKey from the INI (DirectInput scan code) */

/* "F1".."F12", "A".."Z", "0".."9", Insert, Delete, Home, End, PageUp, PageDown, Tab, Backspace, or a hex scan code
 * such as 0x3B. Unknown: 0. */
static int ParseKey(const char *v)
{
    static const struct { const char *name; int dik; } named[] = {
        {"insert", DIK_INSERT}, {"delete", DIK_DELETE}, {"home", DIK_HOME}, {"end", DIK_END},
        {"pageup", DIK_PRIOR}, {"pagedown", DIK_NEXT}, {"tab", DIK_TAB}, {"backspace", DIK_BACK},
        {"pause", DIK_PAUSE}, {"scrolllock", DIK_SCROLL}};
    static const int fkeys[12] = {DIK_F1, DIK_F2, DIK_F3, DIK_F4, DIK_F5, DIK_F6, DIK_F7, DIK_F8, DIK_F9, DIK_F10,
                                  DIK_F11, DIK_F12};
    static const char row1[] = "qwertyuiop", row2[] = "asdfghjkl", row3[] = "zxcvbnm";
    char k[32];
    size_t i;
    int n;

    for (i = 0; v[i] && v[i] != ' ' && v[i] != ';' && i < sizeof k - 1; i++)
        k[i] = (char)tolower((unsigned char)v[i]);
    k[i] = 0;
    if ((k[0] == 'f') && sscanf(k + 1, "%d", &n) == 1 && n >= 1 && n <= 12 && k[1])
        return fkeys[n - 1];
    if (!strncmp(k, "0x", 2) && sscanf(k + 2, "%x", (unsigned *)&n) == 1 && n > 0 && n < 256)
        return n;
    for (i = 0; i < sizeof named / sizeof named[0]; i++)
        if (!strcmp(k, named[i].name))
            return named[i].dik;
    if (k[0] && !k[1]) {
        const char *p;
        if (k[0] >= '1' && k[0] <= '9') return DIK_1 + (k[0] - '1');
        if (k[0] == '0') return DIK_0;
        if ((p = strchr(row1, k[0]))) return DIK_Q + (int)(p - row1);
        if ((p = strchr(row2, k[0]))) return DIK_A + (int)(p - row2);
        if ((p = strchr(row3, k[0]))) return DIK_Z + (int)(p - row3);
    }
    return 0;
}

static void ReadIni(const char *ini)
{
    char buf[64];

    GetPrivateProfileStringA("PiratesTweaks", "FOV", "1.0", buf, sizeof buf, ini);
    g_fov_mul = atof(buf);
    if (!(g_fov_mul >= 0.5 && g_fov_mul <= 2.0)) {
        Log("FOV = %s out of range (0.5..2.0), using 1.0", buf);
        g_fov_mul = 1.0;
    }
    GetPrivateProfileStringA("PiratesTweaks", "AspectRatio", "auto", buf, sizeof buf, ini);
    g_ratio_override = ParseRatio(buf);
    if (g_ratio_override && (g_ratio_override < 16.0 / 9.0 - 0.01 || g_ratio_override > 32.0 / 9.0 + 0.01)) {
        Log("AspectRatio = %s is outside 16:9..32:9, using auto", buf);
        g_ratio_override = 0;
    }
    GetPrivateProfileStringA("PiratesTweaks", "FixStutter", "on", buf, sizeof buf, ini);
    g_fix_stutter = !(buf[0] == '0' || !_strnicmp(buf, "off", 3) || !_strnicmp(buf, "no", 2) || !_strnicmp(buf, "false", 5));
    GetPrivateProfileStringA("PiratesTweaks", "MenuKey", "F1", buf, sizeof buf, ini);
    g_menu_key = ParseKey(buf);
    if (!g_menu_key) {
        Log("MenuKey = %s not recognised, using F1", buf);
        g_menu_key = DIK_F1;
    }
    GetPrivateProfileStringA("PiratesTweaks", "Resolution", "auto", buf, sizeof buf, ini);
    if (sscanf(buf, "%dx%d", &g_res_w, &g_res_h) != 2 && sscanf(buf, "%dX%d", &g_res_w, &g_res_h) != 2)
        g_res_w = g_res_h = 0;
}

/* Resolution: the game reads ScreenWidth/ScreenHeight from %APPDATA%\DisneyInteractiveStudios\LEGOPirates\
 * pcconfig.txt at start-up, after this DLL is loaded. Rewrite them there:
 *  - Resolution = WxH: only if it fits the current desktop and the system offers that mode (on Linux/Proton: the
 *    launch script adds it); otherwise the game's own setting is kept for this run (the INI is not touched).
 *  - auto: the game's own setting, unless it no longer fits the desktop (e.g. external monitor unplugged): then the
 *    desktop resolution.
 * With an AspectRatio override the game's aspect option is set to "screen" (3) as well. */
static int ModeOffered(int w, int h)
{
    DEVMODEA dm;
    DWORD i;

    memset(&dm, 0, sizeof dm);
    dm.dmSize = sizeof dm;
    for (i = 0; EnumDisplaySettingsA(NULL, i, &dm); i++)
        if ((int)dm.dmPelsWidth == w && (int)dm.dmPelsHeight == h)
            return 1;
    return 0;
}

static void SetConfigLine(char *text, size_t cap, const char *key, int value)
{
    char *p = strstr(text, key), *eol, line[96];
    size_t klen = strlen(key);

    if (!p || (p != text && p[-1] != '\n'))
        return;
    eol = strchr(p, '\n');
    if (!eol) eol = p + strlen(p);
    snprintf(line, sizeof line, "%-28s%d", key, value);
    if (strlen(text) - (size_t)(eol - p) + strlen(line) + 1 > cap)
        return;
    memmove(p + strlen(line), eol, strlen(eol) + 1);
    memcpy(p, line, strlen(line));
    (void)klen;
}

static void ApplyStartupConfig(void)
{
    char path[MAX_PATH], text[8192], *p;
    DEVMODEA cur;
    FILE *f;
    size_t len;
    int cw = 0, ch = 0, w = 0, h = 0, dw, dh;

    if (!GetEnvironmentVariableA("APPDATA", path, sizeof path) ||
        strlen(path) + 48 >= sizeof path)
        return;
    strcat(path, "\\DisneyInteractiveStudios\\LEGOPirates\\pcconfig.txt");
    f = fopen(path, "rb");
    if (!f) {
        Log("pcconfig.txt not found (first start?): Resolution/AspectRatio apply from the next start");
        return;
    }
    len = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[len] = 0;
    if ((p = strstr(text, "ScreenWidth"))) cw = atoi(p + 11);
    if ((p = strstr(text, "ScreenHeight"))) ch = atoi(p + 12);
    memset(&cur, 0, sizeof cur);
    cur.dmSize = sizeof cur;
    if (!EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &cur))
        return;
    dw = (int)cur.dmPelsWidth;
    dh = (int)cur.dmPelsHeight;
    if (g_res_w) {
        if (g_res_w > dw || g_res_h > dh)
            Log("Resolution %dx%d does not fit the desktop (%dx%d): using the game's setting this time", g_res_w, g_res_h, dw, dh);
        else if (!ModeOffered(g_res_w, g_res_h))
            Log("Resolution %dx%d is not offered by the system (Linux/Proton: start the game with "
                "PiratesTweaks-launch.sh): using the game's setting this time", g_res_w, g_res_h);
        else
            w = g_res_w, h = g_res_h;
    }
    if (!w && cw && ch && (cw > dw || ch > dh || !ModeOffered(cw, ch))) {
        w = dw, h = dh;
        Log("The game's resolution %dx%d does not fit the desktop (%dx%d) or is not offered: using %dx%d",
            cw, ch, dw, dh, w, h);
    }
    if (w && (w != cw || h != ch)) {
        SetConfigLine(text, sizeof text, "ScreenWidth", w);
        SetConfigLine(text, sizeof text, "ScreenHeight", h);
    }
    if (g_ratio_override)
        SetConfigLine(text, sizeof text, "AspectRatio", 3);
    if ((w && (w != cw || h != ch)) || g_ratio_override) {
        f = fopen(path, "wb");
        if (f) {
            fwrite(text, 1, strlen(text), f);
            fclose(f);
        }
    }
    g_run_w = w ? w : cw;
    g_run_h = w ? h : ch;
    Log("Resolution: %dx%d (%s), desktop %dx%d", g_run_w, g_run_h, g_res_w ? "INI" : "game setting", dw, dh);
}

/* Hook at CAM_APPLY: when the destination is the world camera, OnCamera(source); then the displaced prologue. */
extern void CamStub(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    ".globl _CamStub\n"
    "_CamStub:\n"
    "    cmp dword ptr [esp+4], 0xE06EE0\n"
    "    jne 1f\n"
    "    pushad\n"
    "    push ecx\n"
    "    call _OnCamera\n"
    "    add esp, 4\n"
    "    popad\n"
    "1:  push ebp\n"
    "    mov ebp, esp\n"
    "    and esp, 0xFFFFFFF0\n"
    "    push 0x493BE6\n"
    "    ret\n"
    ".att_syntax\n");


/* ---------------------------------------------------------------------------------------------------------------
 * AspectRatio at run time: the game's ratio getter (0x416980, thiscall, no arguments) is replaced by
 * "fld dword [g_forced_ratio]; ret" when a ratio is forced, and restored for auto.
 * ------------------------------------------------------------------------------------------------------------- */
static float g_forced_ratio;

static void SetAspectOverride(float ratio)
{
    static const unsigned char orig[7] = {0x56, 0x8B, 0xF1, 0x83, 0xBE, 0x60, 0x01};
    unsigned char code[7] = {0xD9, 0x05, 0, 0, 0, 0, 0xC3};
    void *pr = &g_forced_ratio;
    static int ok = -1;

    if (ok < 0) {
        ok = !memcmp((void *)RATIO_GETTER, orig, sizeof orig);
        if (!ok)
            Log("Ratio getter not as expected, AspectRatio not available");
    }
    if (!ok)
        return;
    g_forced_ratio = ratio;
    memcpy(code + 2, &pr, 4);
    Write(RATIO_GETTER, ratio ? code : orig, sizeof code);
    if (ratio)
        Log("Aspect ratio forced to %.4f", ratio);
}

/* ---------------------------------------------------------------------------------------------------------------
 * MENU "Pirates Tweaks"
 * - Opened with MenuKey (INI, default F1) in the title-screen menus (front-end layer draw FUN_005afa00; not the
 *   "press a key" screen, not Load game / New game and their dialogs: the game's menu behind breaks) and in game, paused or not (HUD function FUN_009467c0). Nothing is shown while it is
 *   closed; Accept/Cancel return to the game's menu where it was.
 * - Drawing: the game's own text function FUN_005af6b0 with the arguments the pause menu uses (font scale 0.6,
 *   light blue items, white selection). While the menu is open, the game's menu items (FUN_005b4420) and the
 *   title layers are not drawn.
 * - Input: DirectInput. The keyboard device's GetDeviceState/GetDeviceData (shared vtable) are hooked: the mod reads
 *   the keys there and, while the menu is open, the game gets "no key pressed".
 * - Accept: FOV, aspect ratio and the stutter fix apply at once, everything is saved to the INI; a new resolution applies at the next
 *   start (notice shown).
 * ------------------------------------------------------------------------------------------------------------- */
#define MENU_DEPTH     0x00DFF1C8u
#define GAME_TEXT      0x005AF6B0u
#define TITLE_LAYERS   0x005AFA00u
#define HUD_FUNC       0x009467C0u
#define MENU_ITEM_TEXT 0x005B4420u

typedef void (__cdecl *text_fn)(const char *, float, float, float, float, float, float, int, int, int, int, float,
                                int, int, int, int, int);

static volatile int g_menu_open, g_title_frame;
volatile int g_title_texts;      /* front-end menu texts drawn since the last layer pass (TitleTextStub) */
static int g_title_cross, g_title_back;   /* button hints seen in those texts: [[cross]] (select), [[circle]] (back) */

/* every front-end text: the main menu shows the select hint and no back hint (every submenu has "[[circle]]") */
void __cdecl OnTitleText(const char *t)
{
    g_title_texts++;
    if (t && !IsBadReadPtr(t, 1)) {
        if (strstr(t, "[[cross]]") || strstr(t, "[[padleft]]")) g_title_cross = 1;   /* select / adjust hint */
        if (strstr(t, "[[circle]]")) g_title_back = 1;
    }
}

static int g_title_items;   /* title: main menu visible */
/* last front-end frame, last in-game HUD pass, last time the dock's stud counter was drawn */
static volatile DWORD g_title_tick, g_hud_tick, g_dock_tick;
volatile int g_dock_seen;   /* the dock's stud counter (FUN_006eb4d0, dock only) was drawn (DockStub) */
volatile int g_pause_texts;      /* pause-style menu item texts (FUN_005b4420) drawn since the last HUD pass */
static int g_sel;
static float g_menu_fov;
static int g_menu_aspect, g_menu_res, g_menu_stutter;
static DWORD g_notice_until;
static const char *g_notice;

static const char *const k_aspects[] = {"auto", "16:9", "21:9", "32:9"};
static const float k_aspect_val[] = {0, 16.0f / 9.0f, 64.0f / 27.0f, 32.0f / 9.0f};
static int g_res_list[16][2], g_res_count;   /* [0] = auto */

static void HookWindowProc(void);

/* ---------------------------------------------------------------------------------------------------------------
 * Resolution at run time. The display object (0xF45F10) holds the mode list the system offers ([0xF4652C], count
 * [0xF46528], 16-byte entries {width, height, refresh, format}), the mode in use ([0xF46530]) and the video menu's
 * selection ([0xF46574]). The video menu applies a resolution with FUN_00535a10(display) (fastcall), which takes the
 * selected mode, sets the size and resets the device: the Tweaks menu does the same.
 * ------------------------------------------------------------------------------------------------------------- */
#define DISPLAY        0x00F45F10u
#define MODE_LIST      0x00F4652Cu
#define MODE_COUNT     0x00F46528u
#define MODE_IN_USE    0x00F46530u
#define MODE_SELECTED  0x00F46574u
#define APPLY_MODE     0x00535A10u

static int GameMode(int i, int *w, int *h, int *hz)
{
    const int *e;
    int n = *(volatile int *)MODE_COUNT;
    if (i < 0 || i >= n || n > 512 || !*(volatile unsigned *)MODE_LIST)
        return 0;
    e = (const int *)(*(volatile unsigned *)MODE_LIST + (unsigned)i * 16);
    *w = e[0], *h = e[1], *hz = e[2];
    return 1;
}

/* the resolution the game is using now (0 if unknown) */
static void GameResolution(int *w, int *h)
{
    int hz;
    if (!GameMode(*(volatile int *)MODE_IN_USE, w, h, &hz))
        *w = *h = 0;
}

/* The game's video menu changed the resolution (seen when the camera changes): the INI follows, so a restart does
 * not bring the old one back. A wide mode is written as WxH, any other as auto. Our own changes are skipped. */
static int g_seen_w, g_seen_h;
static int ResolutionIsWide(int w, int h) { return h > 0 && (double)w / h > 16.0 / 9.0 + 0.01; }

static void SyncResolutionToIni(void)
{
    char buf[32];
    int w, h;

    GameResolution(&w, &h);
    if (!w || (w == g_seen_w && h == g_seen_h))
        return;
    if (g_seen_w && (w != g_res_w || h != g_res_h) && g_ini[0]) {
        if (ResolutionIsWide(w, h)) {
            snprintf(buf, sizeof buf, "%dx%d", w, h);
            g_res_w = w, g_res_h = h;
        } else {
            strcpy(buf, "auto");
            g_res_w = g_res_h = 0;
        }
        WritePrivateProfileStringA("PiratesTweaks", "Resolution", buf, g_ini);
        Log("Resolution changed in the game's menu: %dx%d (INI Resolution = %s)", w, h, buf);
    }
    g_seen_w = w, g_seen_h = h;
}

/* switch to w x h now if the system offers it (same refresh rate as now if possible); 1 if applied */
static int ApplyResolutionNow(int w, int h)
{
    int i, n = *(volatile int *)MODE_COUNT, cw, ch, chz, mw, mh, mhz, best = -1;

    if (!GameMode(*(volatile int *)MODE_IN_USE, &cw, &ch, &chz))
        return 0;
    for (i = 0; i < n && GameMode(i, &mw, &mh, &mhz); i++)
        if (mw == w && mh == h && (best < 0 || mhz == chz))
            best = i;
    if (best < 0)
        return 0;
    *(volatile int *)MODE_SELECTED = best;
    ((void (__fastcall *)(void *))APPLY_MODE)((void *)DISPLAY);
    g_seen_w = w, g_seen_h = h;
    Log("Resolution applied now: %dx%d", w, h);
    return 1;
}

/* Stutter fix: the frame limiter keeps its target while an area is preloaded (0x477904: je -> jmp). */
static void ApplyStutterFix(void)
{
    unsigned char b = g_fix_stutter ? 0xEB : 0x74;
    if (*(volatile unsigned char *)0x477904 == 0x74 || *(volatile unsigned char *)0x477904 == 0xEB)
        Write(0x477904, &b, 1);
}

static void BuildResolutionList(void)
{
    static const int cand[][2] = {{2560, 720}, {2560, 1080}, {3440, 1440}, {3840, 1080}, {3840, 1600},
                                  {5120, 1440}, {5120, 2160}, {6880, 2880}, {7680, 2160}};
    DEVMODEA cur;
    size_t i;
    int dw = 1 << 30, dh = 1 << 30;

    memset(&cur, 0, sizeof cur);
    cur.dmSize = sizeof cur;
    if (EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &cur))
        dw = (int)cur.dmPelsWidth, dh = (int)cur.dmPelsHeight;
    g_res_count = 1;
    for (i = 0; i < sizeof cand / sizeof cand[0] && g_res_count < 15; i++)
        if (cand[i][0] <= dw && cand[i][1] <= dh) {
            g_res_list[g_res_count][0] = cand[i][0];
            g_res_list[g_res_count][1] = cand[i][1];
            g_res_count++;
        }
    if (g_res_w) {   /* the INI value, if not in the list */
        int found = 0;
        for (i = 1; i < (size_t)g_res_count; i++)
            found |= g_res_list[i][0] == g_res_w && g_res_list[i][1] == g_res_h;
        if (!found && g_res_count < 16) {
            g_res_list[g_res_count][0] = g_res_w;
            g_res_list[g_res_count][1] = g_res_h;
            g_res_count++;
        }
    }
}

static void MenuOpen(void)
{
    int i;

    g_menu_fov = (float)g_fov_mul;
    g_menu_aspect = 0;
    for (i = 1; i < 4; i++)
        if (g_ratio_override && fabsf(g_ratio_override - k_aspect_val[i]) < 0.01f)
            g_menu_aspect = i;
    g_menu_res = 0;
    g_menu_stutter = g_fix_stutter;
    for (i = 1; i < g_res_count; i++)
        if (g_res_list[i][0] == g_res_w && g_res_list[i][1] == g_res_h)
            g_menu_res = i;
    {   /* the video menu may have changed it: show the resolution actually in use */
        int gw, gh, found = 0;
        GameResolution(&gw, &gh);
        for (i = 1; i < g_res_count; i++)
            if (g_res_list[i][0] == gw && g_res_list[i][1] == gh)
                g_menu_res = i, found = 1;
        if (gw && !found)
            g_menu_res = 0;   /* a mode outside our wide list is in use: shown as "auto (WxH)" */
    }
    g_sel = 0;
    HookWindowProc();
    g_menu_open = 1;
}

static void MenuAccept(void)
{
    char buf[32];
    int nw = g_res_list[g_menu_res][0], nh = g_res_list[g_menu_res][1];

    g_fov_mul = g_menu_fov;
    *(volatile double *)F_FOV_HALF = 0.5 * g_fov_mul;
    snprintf(buf, sizeof buf, "%.2f", g_fov_mul);
    WritePrivateProfileStringA("PiratesTweaks", "FOV", buf, g_ini);

    g_ratio_override = k_aspect_val[g_menu_aspect];
    SetAspectOverride(g_ratio_override);
    WritePrivateProfileStringA("PiratesTweaks", "AspectRatio", k_aspects[g_menu_aspect], g_ini);

    if (g_menu_res == 0)
        strcpy(buf, "auto");
    else
        snprintf(buf, sizeof buf, "%dx%d", nw, nh);
    {   /* a restart is needed only if the resolution changes from the one the game was started with (under Proton
         * the "desktop" mode is not the game's) */
        int cw, ch, tw = nw, th = nh;
        GameResolution(&cw, &ch);   /* in use now (the video menu may have changed it since start-up) */
        if (!cw) cw = g_run_w, ch = g_run_h;
        if (g_menu_res && (tw != cw || th != ch) && !ApplyResolutionNow(tw, th)) {
            g_notice = "Restart the game to apply the new resolution";
            g_notice_until = GetTickCount() + 8000;
        }
    }
    g_fix_stutter = g_menu_stutter;
    ApplyStutterFix();
    WritePrivateProfileStringA("PiratesTweaks", "FixStutter", g_fix_stutter ? "on" : "off", g_ini);

    g_res_w = nw;
    g_res_h = nh;
    WritePrivateProfileStringA("PiratesTweaks", "Resolution", buf, g_ini);
    Log("Menu: FOV %.2f, AspectRatio %s, Resolution %s (saved)", g_fov_mul, k_aspects[g_menu_aspect], buf);
    g_menu_open = 0;
}

/* keys: edge-triggered from the keyboard state the game reads */
static unsigned char g_keys_prev[256];

static void MenuKeys(const unsigned char *k)
{
#define PRESSED(c) ((k[c] & 0x80) && !(g_keys_prev[c] & 0x80))
    /* any title-screen menu (not "press a key"), or in game: paused or not */
    int allowed = (g_title_frame && GetTickCount() - g_title_tick < 250) || GetTickCount() - g_hud_tick < 250;

    if (!g_menu_open) {
        if (allowed && PRESSED(g_menu_key))
            MenuOpen();
    } else {
        int dir = PRESSED(DIK_RIGHT) ? 1 : PRESSED(DIK_LEFT) ? -1 : 0;
        if (PRESSED(DIK_ESCAPE) || PRESSED(g_menu_key))
            g_menu_open = 0;
        else if (PRESSED(DIK_UP))
            g_sel = (g_sel + 5) % 6;
        else if (PRESSED(DIK_DOWN))
            g_sel = (g_sel + 1) % 6;
        else if (dir && g_sel == 0) {
            g_menu_fov += 0.05f * dir;
            if (g_menu_fov < 1.0f) g_menu_fov = 1.0f;
            if (g_menu_fov > 1.5f) g_menu_fov = 1.5f;
        } else if (dir && g_sel == 1)
            g_menu_aspect = (g_menu_aspect + 4 + dir) % 4;
        else if (dir && g_sel == 2)
            g_menu_res = (g_menu_res + g_res_count + dir) % g_res_count;
        else if (dir && g_sel == 3)
            g_menu_stutter = !g_menu_stutter;
        else if (PRESSED(DIK_RETURN) || PRESSED(DIK_NUMPADENTER)) {
            if (g_sel == 4)
                MenuAccept();
            else if (g_sel == 5)
                g_menu_open = 0;
        }
    }
    memcpy(g_keys_prev, k, 256);
#undef PRESSED
}

typedef HRESULT (__stdcall *get_state_fn)(void *, DWORD, LPVOID);
typedef HRESULT (__stdcall *get_data_fn)(void *, DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD);
static get_state_fn g_get_state;
static get_data_fn g_get_data;
static void *volatile g_keyboard;
static unsigned char g_held[256];   /* DIK codes held when the menu closed (hidden from the game until released) */

/* keyboard devices, identified once per device object (the game may use more than one) */
static int IsKeyboard(void *dev)
{
    static void *known[8];
    static int kind[8], n;
    DIDEVICEINSTANCEA info;
    int i;

    for (i = 0; i < n; i++)
        if (known[i] == dev)
            return kind[i];
    memset(&info, 0, sizeof info);
    info.dwSize = sizeof info;
    i = SUCCEEDED(IDirectInputDevice8_GetDeviceInfo((IDirectInputDevice8A *)dev, &info)) &&
        GET_DIDEVICE_TYPE(info.dwDevType) == DI8DEVTYPE_KEYBOARD;
    if (n < 8) {
        known[n] = dev;
        kind[n++] = i;
    }
    return i;
}

static HRESULT __stdcall HookGetDeviceState(void *self, DWORD cb, LPVOID data)
{
    HRESULT hr = g_get_state(self, cb, data);

    if (SUCCEEDED(hr) && cb == 256 && data) {
        unsigned char *held = g_held;      /* keys still held since the menu closed: hidden until released */
        unsigned char *k = (unsigned char *)data;
        int was_open = g_menu_open, i;

        g_keyboard = self;
        MenuKeys(k);
        if (was_open || g_menu_open) {
            for (i = 0; i < 256; i++)
                held[i] = k[i] & 0x80;   /* e.g. Enter on Accept: the game must not see it as a new press */
            memset(data, 0, 256);
        } else {
            for (i = 0; i < 256; i++) {
                if (!(k[i] & 0x80))
                    held[i] = 0;
                else if (held[i])
                    k[i] = 0;
            }
        }
    }
    return hr;
}

static HRESULT __stdcall HookGetDeviceData(void *self, DWORD cb, LPDIDEVICEOBJECTDATA od, LPDWORD n, DWORD fl)
{
    HRESULT hr = g_get_data(self, cb, od, n, fl);

    if (SUCCEEDED(hr) && n && *n && od && (self == g_keyboard || IsKeyboard(self))) {
        DWORD i, j = 0;
        for (i = 0; i < *n; i++) {
            LPDIDEVICEOBJECTDATA e = (LPDIDEVICEOBJECTDATA)((char *)od + i * cb);
            DWORD key = e->dwOfs & 0xFF;
            if (g_menu_open || g_held[key])
                continue;                       /* hidden from the game */
            if (j != i)
                memcpy((char *)od + j * cb, e, cb);
            j++;
        }
        *n = j;
    }
    return hr;
}

/* Window messages: the game may also read keys from WM_KEYDOWN/WM_CHAR. Hidden while the menu is open and for keys
 * still held since it closed. */
static WNDPROC g_wndproc;
static volatile int g_vk_block;   /* keys pressed while the menu was open: their messages are dropped until key-up */
static unsigned char g_vk_held[256];

static LRESULT CALLBACK MenuWndProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_KEYDOWN || m == WM_SYSKEYDOWN || m == WM_CHAR || m == WM_KEYUP || m == WM_SYSKEYUP) {
        unsigned vk = (unsigned)wp & 0xFF;
        if (m == WM_CHAR)
            vk = MapVirtualKeyA((UINT)((lp >> 16) & 0xFF), MAPVK_VSC_TO_VK) & 0xFF;
        if (g_menu_open) {
            if (m != WM_KEYUP && m != WM_SYSKEYUP)
                g_vk_held[vk] = 1;
            return 0;
        }
        if (g_vk_held[vk]) {
            if (m == WM_KEYUP || m == WM_SYSKEYUP)
                g_vk_held[vk] = 0;
            return 0;
        }
    }
    return CallWindowProcA(g_wndproc, w, m, wp, lp);
}

static BOOL CALLBACK FindGameWindow(HWND w, LPARAM out)
{
    DWORD pid;
    GetWindowThreadProcessId(w, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(w) && !GetWindow(w, GW_OWNER)) {
        *(HWND *)out = w;
        return FALSE;
    }
    return TRUE;
}

static void HookWindowProc(void)
{
    HWND w = NULL;
    if (g_wndproc)
        return;
    EnumWindows(FindGameWindow, (LPARAM)&w);
    if (w)
        g_wndproc = (WNDPROC)SetWindowLongPtrA(w, GWLP_WNDPROC, (LONG_PTR)MenuWndProc);
}

static void InstallInputHook(void)
{
    IDirectInput8A *di = NULL;
    IDirectInputDevice8A *kb = NULL;
    void **vt;
    DWORD old;

    if (FAILED(DirectInput8Create(GetModuleHandleA(NULL), DIRECTINPUT_VERSION, &IID_IDirectInput8A, (void **)&di, NULL)) ||
        FAILED(IDirectInput8_CreateDevice(di, &GUID_SysKeyboard, &kb, NULL))) {
        Log("DirectInput not available: menu off");
        if (di) IDirectInput8_Release(di);
        return;
    }
    vt = *(void ***)kb;
    if (VirtualProtect(&vt[9], 2 * sizeof(void *), PAGE_EXECUTE_READWRITE, &old)) {
        g_get_state = (get_state_fn)vt[9];
        g_get_data = (get_data_fn)vt[10];
        vt[9] = (void *)HookGetDeviceState;
        vt[10] = (void *)HookGetDeviceData;
        VirtualProtect(&vt[9], 2 * sizeof(void *), old, &old);
    }
    IDirectInputDevice8_Release(kb);
    IDirectInput8_Release(di);
}

static void TextRGB(const char *s, float x, float y, float scale, int r, int g, int b)
{
    ((text_fn)GAME_TEXT)(s, x, y, 1.0f, scale, scale, scale, 0, r, g, b, 1.25f, 1, 0, 0, 0x80, 0);
}

static void TextAt(const char *s, float x, float y, int selected, float scale)
{
    ((text_fn)GAME_TEXT)(s, x, y, 1.0f, scale, scale, scale, 0, selected ? 0xFF : 0x1F, selected ? 0xFF : 0xBE,
                         0xFF, 1.25f, 1, 0, 0, 0x80, 0);
}

static void Text(const char *s, float y, int selected, float scale) { TextAt(s, 0.0f, y, selected, scale); }

/* line spacing of the game's menu items: 0.1067 at scale 0.6 */
#define LINE 0.1067f

/* Closed: nothing, except the restart notice for a few seconds after Accept. Open: the menu, centred (base =
 * vertical offset). */
static void MenuDraw(float base, float notice_x, float notice_y)
{
    char line[64];

    if (!g_menu_open) {
        if (g_notice && GetTickCount() < g_notice_until)
            TextRGB(g_notice, notice_x, notice_y, 0.5f, 0xFF, 0x40, 0x40);   /* restart notice: red */
        return;
    }
    Text("Pirates Tweaks", base + 3.4f * LINE, 1, 0.75f);   /* title, set apart from the options */
    snprintf(line, sizeof line, "FOV   < %.2f >", g_menu_fov);
    Text(line, base + 1.8f * LINE, g_sel == 0, 0.6f);
    snprintf(line, sizeof line, "Aspect ratio   < %s >", k_aspects[g_menu_aspect]);
    Text(line, base + 0.6f * LINE, g_sel == 1, 0.6f);
    if (g_menu_res == 0) {
        int gw, gh;
        GameResolution(&gw, &gh);
        if (gw)
            snprintf(line, sizeof line, "Resolution   < auto (%dx%d) >", gw, gh);
        else
            snprintf(line, sizeof line, "Resolution   < auto >");
    }
    else
        snprintf(line, sizeof line, "Resolution   < %dx%d >", g_res_list[g_menu_res][0], g_res_list[g_menu_res][1]);
    Text(line, base - 0.6f * LINE, g_sel == 2, 0.6f);
    Text(g_menu_stutter ? "Stutter fix   < on >" : "Stutter fix   < off >", base - 1.8f * LINE, g_sel == 3, 0.6f);
    Text("Accept", base - 3.4f * LINE, g_sel == 4, 0.6f);   /* actions, a gap below the options */
    Text("Cancel", base - 4.6f * LINE, g_sel == 5, 0.6f);
}

/* Title screen: FUN_005afa00 (thiscall, 1 arg) draws the front-end layers; it runs every frame on the title screen. */
void __cdecl OnTitleLayers(void)
{
    /* called twice per frame, the texts follow the second call: keep the last non-zero count */
    if (g_title_texts) {
        /* Allowed: the title-screen menus, which show a select [[cross]] or adjust [[padleft]] hint (the "press a
         * key" screen does not). Not on Load game / New game and their dialogs (their save-slot list makes them draw
         * 12+ texts) nor in short dialogs such as "Quit to desktop?" (a back hint [[circle]] with 6 texts or fewer;
         * the main menu has 5 texts and no back hint, Options 9 or more). */
        g_title_items = g_title_cross && g_title_texts < 12 && !(g_title_back && g_title_texts <= 6);
        g_title_texts = g_title_cross = g_title_back = 0;
    }
    /* in the dock/levels the front-end also draws some HUD texts with a [[cross]] hint: the title menu only counts
     * when the in-game HUD is not running */
    g_title_frame = g_title_items && GetTickCount() - g_hud_tick > 500;
    g_title_tick = GetTickCount();
    if (g_title_frame)
        MenuDraw(-0.30f, -0.24f, -0.80f);   /* menu below the logo; restart notice on the button-hint row */
}

/* HUD function: runs every frame in game, also while paused, once per player view (twice per frame in the dock):
 * draw only in the first pass of a frame (passes of one frame are microseconds apart). */
void __cdecl OnHud(void)
{
    static LARGE_INTEGER last;
    LARGE_INTEGER now, freq;
    int dock;

    g_hud_tick = GetTickCount();
    if (g_dock_seen) {
        g_dock_seen = 0;
        g_dock_tick = g_hud_tick;
    }
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&freq);
    if ((now.QuadPart - last.QuadPart) * 1000 < freq.QuadPart * 2) {   /* < 2 ms: same frame */
        last = now;
        return;
    }
    last = now;
    g_pause_texts = 0;
    /* dock: raised (it shows the 100% bar and panels below the centre); levels: centred */
    dock = GetTickCount() - g_dock_tick < 500;
    MenuDraw(dock ? 0.15f : -0.07f, -0.35f, -0.32f);   /* a little lower since the Stutter fix line */
}

extern void TitleStub(void), HudStub(void), MenuItemStub(void), TitleTextStub(void), DockStub(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    /* 0x5AFA00: push -1; push 0xA127B8 (7 bytes displaced); thiscall, 1 stack argument */
    ".globl _TitleStub\n"
    "_TitleStub:\n"
    "    pushad\n"
    "    call _OnTitleLayers\n"
    "    popad\n"
    "    push -1\n"
    "    push 0xA127B8\n"
    "    push 0x5AFA07\n"
    "    ret\n"
    /* 0x9467C0: push ebp; mov ebp, esp; and esp, -16 (6 bytes displaced) */
    ".globl _HudStub\n"
    "_HudStub:\n"
    "    pushad\n"
    "    call _OnHud\n"
    "    popad\n"
    "    push ebp\n"
    "    mov ebp, esp\n"
    "    and esp, 0xFFFFFFF0\n"
    "    push 0x9467C6\n"
    "    ret\n"
    /* 0x5B4420 (cdecl): game menu item text; skipped while our menu is open. 8 bytes displaced. */
    ".globl _MenuItemStub\n"
    "_MenuItemStub:\n"
    "    inc dword ptr [_g_pause_texts]\n"
    "    cmp dword ptr [_g_menu_open], 0\n"
    "    jz 1f\n"
    "    ret\n"
    "1:  mov eax, [esp+0x40]\n"
    "    fld dword ptr [esp+0x30]\n"
    "    push 0x5B4428\n"
    "    ret\n"
    /* call site 0x5B0CCF (front-end widget text -> FUN_005af6b0, cdecl): skipped while our menu is open */
    ".globl _TitleTextStub\n"
    "_TitleTextStub:\n"
    "    pushad\n"
    "    push dword ptr [esp+0x24]\n"   /* the text (first argument) */
    "    call _OnTitleText\n"
    "    add esp, 4\n"
    "    popad\n"
    "    cmp dword ptr [_g_menu_open], 0\n"
    "    jz 1f\n"
    "    ret\n"
    "1:  push 0x5AF6B0\n"
    "    ret\n"
    /* 0x6EB4D0 (dock stud counter): sub esp, 0x34 (3 bytes) + mov eax, [0xE37DD0] (5 bytes) displaced */
    ".globl _DockStub\n"
    "_DockStub:\n"
    "    inc dword ptr [_g_dock_seen]\n"
    "    sub esp, 0x34\n"
    "    mov eax, dword ptr ds:0xE37DD0\n"
    "    push 0x6EB4D8\n"
    "    ret\n"
    ".att_syntax\n");

static void HookJmp(unsigned int site, const unsigned char *orig, size_t len, void *to, const char *what)
{
    unsigned char code[16];
    int rel = (int)((uintptr_t)to - (site + 5));

    if (memcmp((void *)site, orig, len)) {
        Log("Menu: %s not as expected at 0x%X, menu off", what, site);
        return;
    }
    memset(code, 0x90, len);
    code[0] = 0xE9;
    memcpy(code + 1, &rel, 4);
    Write(site, code, len);
}

static void MenuInstall(void)
{
    static const unsigned char o_title[7] = {0x6A, 0xFF, 0x68, 0xB8, 0x27, 0xA1, 0x00};
    static const unsigned char o_hud[6] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0};
    static const unsigned char o_item[8] = {0x8B, 0x44, 0x24, 0x40, 0xD9, 0x44, 0x24, 0x30};

    BuildResolutionList();
    InstallInputHook();
    if (!g_get_state)
        return;
    HookJmp(TITLE_LAYERS, o_title, sizeof o_title, (void *)TitleStub, "title screen draw");
    HookJmp(HUD_FUNC, o_hud, sizeof o_hud, (void *)HudStub, "HUD draw");
    HookJmp(MENU_ITEM_TEXT, o_item, sizeof o_item, (void *)MenuItemStub, "menu item draw");
    {
        static const unsigned char o_dock[8] = {0x83, 0xEC, 0x34, 0xA1, 0xD0, 0x7D, 0xE3, 0x00};
        HookJmp(0x6EB4D0, o_dock, sizeof o_dock, (void *)DockStub, "dock counter");
    }
    {   /* title screen texts: redirect the call at 0x5B0CCF */
        static const unsigned char o_call[5] = {0xE8, 0xDC, 0xE9, 0xFF, 0xFF};
        unsigned char code[5] = {0xE8, 0, 0, 0, 0};
        int rel = (int)((uintptr_t)TitleTextStub - (0x5B0CCF + 5));
        memcpy(code + 1, &rel, 4);
        if (!memcmp((void *)0x5B0CCF, o_call, 5))
            Write(0x5B0CCF, code, 5);
        else
            Log("Menu: title text call not as expected, the game's title menu stays visible");
    }
    Log("Menu: Pirates Tweaks (key 0x%02X): title main menu, in game, pause", g_menu_key);
}

static int SiteIsOriginal(const struct site *s)
{
    return !IsBadReadPtr((void *)s->addr, s->len) && !memcmp((void *)s->addr, s->orig, s->len);
}

static DWORD WINAPI Install(LPVOID unused)
{
    size_t i, n = sizeof k_sites / sizeof k_sites[0];
    DWORD old;
    int tries;
    (void)unused;

    /* SteamStub decrypts .text after the DLL is loaded: wait until every site holds the expected original bytes. */
    for (tries = 0; tries < 1200; tries++) {
        for (i = 0; i < n && SiteIsOriginal(&k_sites[i]); i++)
            ;
        if (i == n)
            break;
        Sleep(50);
    }
    if (tries == 1200) {
        Log("Expected code not found at 0x%X (%s): not the Steam LEGOPirates.exe 1.1.0.0? Nothing patched.",
            k_sites[i].addr, k_sites[i].what);
        return 0;
    }
    for (i = 0; i < CAVE_HI - CAVE_LO; i++)
        if (((volatile unsigned char *)CAVE_LO)[i]) {
            Log("The end of .text (0x%X) is not empty: another mod uses it? Nothing patched.", CAVE_LO + (unsigned)i);
            return 0;
        }

    /* The cave block also holds the factor slots: it stays writable (they change with the camera). */
    if (!VirtualProtect((void *)CAVE_LO, CAVE_HI - CAVE_LO, PAGE_EXECUTE_READWRITE, &old)) {
        Log("VirtualProtect failed, nothing patched");
        return 0;
    }
    memcpy((void *)CAVE_LO, k_cave, sizeof k_cave);
    *(volatile double *)F_FOV_HALF = 0.5 * g_fov_mul;
    SetF(F_PROMPT, 1); SetF(F_TEXT_SIZE, 1); SetF(F_TEXT_Y, 1);
    SetF(F_PROMPT_ICON, 1); SetF(F_PROMPT_ICON + 4, 1);
    Neutral();
    UpdateFactors(*(volatile float *)CAM_ASPECT, *(volatile float *)CAM_FOV);
    FlushInstructionCache(GetCurrentProcess(), (void *)CAVE_LO, CAVE_HI - CAVE_LO);

    for (i = 0; i < n; i++)
        if (!Write(k_sites[i].addr, k_sites[i].hook, k_sites[i].len)) {
            Log("Could not patch 0x%X (%s)", k_sites[i].addr, k_sites[i].what);
            return 0;
        }

    {   /* camera fov formula: both "* 0.5" read our double 0.5 * FOV (also changed by the menu) */
        static const unsigned char fmul_m64[2] = {0xDC, 0x0D};
        unsigned int target = F_FOV_HALF;
        unsigned int fsite[2] = {FOV_MUL_SITE1, FOV_MUL_SITE2};
        for (i = 0; i < 2; i++)
            if (memcmp((void *)fsite[i], fmul_m64, 2) || *(unsigned int *)(fsite[i] + 2) != GAME_HALF)
                break;
        if (i < 2)
            Log("Camera code not as expected at 0x%X, FOV option off", fsite[i]);
        else {
            Write(fsite[0] + 2, &target, 4);
            Write(fsite[1] + 2, &target, 4);
            if (g_fov_mul != 1.0)
                Log("Camera field of view x%.2f", g_fov_mul);
        }
    }
    SetAspectOverride(g_ratio_override);
    {   /* factors follow the camera: recomputed when the world camera changes (no polling) */
        static const unsigned char orig[6] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0};
        unsigned char jmp[6] = {0xE9, 0, 0, 0, 0, 0x90};
        int rel = (int)((uintptr_t)CamStub - (CAM_APPLY + 5));
        memcpy(jmp + 1, &rel, 4);
        if (memcmp((void *)CAM_APPLY, orig, sizeof orig) || !Write(CAM_APPLY, jmp, sizeof jmp))
            Log("Camera hook not installed: factors are only set once");
    }
    ApplyStutterFix();
    if (!g_fix_stutter)
        Log("Stutter fix off (FixStutter = off)");
    MenuInstall();
    Log("Installed: wide-screen HUD, menus and effects (16:9..32:9), stutter fix (frame limiter)");
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        char path[MAX_PATH], ini[MAX_PATH];
        char *dot;

        DisableThreadLibraryCalls(inst);
        GetModuleFileNameA(inst, path, MAX_PATH);
        dot = strrchr(path, '.');
        if (dot) *dot = 0;
        if ((size_t)snprintf(ini, sizeof ini, "%s.ini", path) >= sizeof ini) ini[0] = 0;
        strcpy(g_ini, ini);
        strncat(path, ".log", MAX_PATH - strlen(path) - 1);
        g_log = fopen(path, "w");
        Log("PiratesTweaks " VERSION);
        ReadIni(ini);
        ApplyStartupConfig();
        CloseHandle(CreateThread(NULL, 0, Install, NULL, 0, NULL));
    }
    return TRUE;
}
