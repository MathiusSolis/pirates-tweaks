/*
 * PiratesTweaks for LEGO Pirates of the Caribbean: The Video Game (PC, Steam, LEGOPirates.exe 1.1.0.0).
 *
 * Wide screens (16:9 up to 32:9): the HUD, menus, counters and on-screen effects are drawn with the world camera,
 * whose field of view narrows as the screen gets wider, so on wide screens they were too large, cut off, overlapping
 * or misplaced. Stutter: the frame limiter dropped to 60 fps while an area was being preloaded. Option: camera field
 * of view multiplier (zoom out).
 *
 * How it is built: every fix was first tested live on the running game (the Python scripts in tools/research). The code caves those
 * scripts write into the zero-filled end of .text (0xA31400..0xA32000) and the hook bytes were dumped from the game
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

#include "caves.h"

#define VERSION "1.0"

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
static int g_ws_state = -1;   /* last state logged: 0 nothing to fix, 1 on, 2 not supported */
static float g_ratio_override; /* AspectRatio from the INI (0 = auto) */
static float g_last_aspect, g_last_fov;

static void UpdateFactors(float aspect, float fov);

/* Called by CamStub whenever the game applies a camera to the world camera (0xE06EE0): recompute only on change. */
void __cdecl OnCamera(const float *src)
{
    float fov = src[0x40 / 4], aspect = src[0x48 / 4];

    if (fov == g_last_fov && aspect == g_last_aspect)
        return;
    g_last_fov = fov;
    g_last_aspect = aspect;
    UpdateFactors(aspect, fov);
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
    if (!w && cw && ch && (cw > dw || ch > dh)) {
        w = dw, h = dh;
        Log("The game's resolution %dx%d does not fit the desktop (%dx%d): using %dx%d", cw, ch, dw, dh, w, h);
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
    Log("Resolution: %dx%d (%s), desktop %dx%d", w ? w : cw, w ? h : ch, g_res_w ? "INI" : "game setting", dw, dh);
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

    if (g_fov_mul != 1.0) {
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
            Log("Camera field of view x%.2f", g_fov_mul);
        }
    }
    if (g_ratio_override) {
        static const unsigned char orig[7] = {0x56, 0x8B, 0xF1, 0x83, 0xBE, 0x60, 0x01};
        static float ratio;
        unsigned char code[7] = {0xD9, 0x05, 0, 0, 0, 0, 0xC3};   /* fld dword [ratio]; ret */
        void *pr = &ratio;
        ratio = g_ratio_override;
        memcpy(code + 2, &pr, 4);
        if (!memcmp((void *)RATIO_GETTER, orig, sizeof orig) && Write(RATIO_GETTER, code, sizeof code))
            Log("Aspect ratio forced to %.4f", ratio);
        else
            Log("Ratio getter not as expected, AspectRatio not applied");
    }
    {   /* factors follow the camera: recomputed when the world camera changes (no polling) */
        static const unsigned char orig[6] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0};
        unsigned char jmp[6] = {0xE9, 0, 0, 0, 0, 0x90};
        int rel = (int)((uintptr_t)CamStub - (CAM_APPLY + 5));
        memcpy(jmp + 1, &rel, 4);
        if (memcmp((void *)CAM_APPLY, orig, sizeof orig) || !Write(CAM_APPLY, jmp, sizeof jmp))
            Log("Camera hook not installed: factors are only set once");
    }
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
        strncat(path, ".log", MAX_PATH - strlen(path) - 1);
        g_log = fopen(path, "w");
        Log("PiratesTweaks " VERSION);
        ReadIni(ini);
        ApplyStartupConfig();
        CloseHandle(CreateThread(NULL, 0, Install, NULL, 0, NULL));
    }
    return TRUE;
}
