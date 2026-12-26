/*
 * PiratesTweaks for LEGO Pirates of the Caribbean: The Video Game (PC, Steam, LEGOPirates.exe 1.1.0.0).
 *
 * Wide screens (16:9 up to 32:9): the HUD, menus, counters and on-screen effects are drawn with the world camera,
 * whose field of view narrows as the screen gets wider, so on wide screens they were too large, cut off, overlapping
 * or misplaced. Stutter: the frame limiter dropped to 60 fps while an area was being preloaded. Option: camera field
 * of view multiplier (zoom out).
 *
 * Native pause-menu entry "Pirates Tweaks": a page of the game's own menu system with the stutter fix, aspect
 * ratio, resolution and FOV, saved to the INI. See the MENU section below.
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

#include "caves.h"

#define VERSION "1.1"

/* Game data */
#define CAM_FOV        0x00E06F20u  /* world camera vertical field of view (radians), live */
#define CAM_ASPECT     0x00E06F28u  /* world camera aspect = 1 / screen ratio as the game uses it */
#define CAM_APPLY      0x00493BE0u  /* FUN_00493be0: copy a camera (ecx) into another ([esp+4]) */
#define WORLD_CAMERA   0x00E06EE0u  /* destination of the world camera (fov at +0x40, aspect at +0x48) */
#define RATIO_GETTER   0x00416980u  /* screen ratio used by the whole game */
#define BASE_RATIO     (16.0 / 9.0)
#define MAX_RATIO      (32.0 / 9.0)

/* Factor slots inside the cave block (see docs/RESEARCH.md, "Live patch layout") */
#define FOV_MUL_SITE1  0x007F8D9Bu  /* fmul qword [0xA727B0] (0.5) in the gameplay camera fov formula */
#define FOV_MUL_SITE2  0x007F9EB5u
#define GAME_HALF      0x00A727B0u  /* the game's double 0.5 */
#define F_FOV_HALF     0xA317D0u    /* double: 0.5 * WorldFOV, read by the gameplay camera formula */
#define F_ARROWS       0xA317B0u    /* aim arrows size: KF^2 */
#define F_CURSOR_X     0xA317B8u    /* aim cursor: ratio/(16/9) * KF */
#define F_CURSOR_Y     0xA317BCu    /* aim cursor: KF */
#define F_AIM_X        0xA317C0u    /* auto-aim marker record: Kx */
#define F_AIM_Y        0xA317C4u    /* auto-aim marker record: Ky */
#define F_PROMPT       0xA317C8u    /* button prompts: 1 (they follow the camera) */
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
static double g_fov_mul = 1.0;     /* WorldFOV: gameplay */
static double g_fov_cut = 1.0;     /* CutsceneFOV */
static double g_fov_title = 1.0;   /* TitleFOV: title screen and main menu */
static double SceneFovMul(void);
static int g_fix_stutter = 1;   /* FixStutter: frame limiter fix (0x477904 je -> jmp) */
static int g_ws_state = -1;   /* last state logged: 0 nothing to fix, 1 on, 2 not supported */
static float g_ratio_override; /* AspectRatio from the INI (0 = auto) */
static float g_last_aspect, g_last_fov;
static int g_log_cameras;   /* [Debug] LogCameras */
static int g_scene_fov_on;  /* projection hook installed: the FOV multiplier is applied to the scene cameras */
static int SceneCamScaled(const float *cam);
static void Log(const char *fmt, ...);

static void UpdateFactors(float aspect, float fov);
static void SyncResolutionToIni(void);
float g_tile_k = 1.0f;    /* hidden character tile: 1 / Ky of the game's own fov (screen shape only) */
float g_arrow_k = 1.0f;   /* its arrow (text): sqrt(ratio / (16/9)) */

/* Called by CamStub after the game copies a camera into the world camera (0xE06EE0). The FOV multiplier is applied
 * when the projection is built (CamFovStub), so the copy holds the game's own fov: for a scene camera the world
 * camera gets the multiplied one too, since the game projects prompts, studs and the aim marker with it. Then the
 * factors are recomputed, only on change. */
void __cdecl OnCamera(const float *src)
{
    float fov = src[0x40 / 4], aspect = src[0x48 / 4];

    if (g_log_cameras) {   /* debug: is the world camera recognised as a scene camera? */
        static const float *last_src;
        static int last_scene = -1;
        int scene = SceneCamScaled(src);
        if (src != last_src || scene != last_scene)
            Log("world camera from %p: %s", (const void *)src, scene ? "scene camera" : "not a scene camera");
        last_src = src, last_scene = scene;
    }
    if (SceneCamScaled(src) && SceneFovMul() != 1.0) {
        fov = (float)(fov * SceneFovMul());
        *(volatile float *)CAM_FOV = fov;
    }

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
    g_tile_k = 1.0f; g_arrow_k = 1.0f;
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
    g_tile_k = (float)(tan(0.65625 * 0.5) / tan(fov_game * 0.5));
    g_arrow_k = (float)sqrt(r / BASE_RATIO);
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

/* "auto" -> 0; "w:h" -> w/h ("21:9" is the marketing name of 64:27); a number -> that ratio. */
static float ParseRatio(const char *v)
{
    double a, b;

    if (!strcmp(v, "21:9"))
        return 64.0f / 27.0f;
    if (sscanf(v, "%lf:%lf", &a, &b) == 2 && a > 0 && b > 0)
        return (float)(a / b);
    if (sscanf(v, "%lf", &a) == 1 && a > 0.5 && a < 10)
        return (float)a;
    return 0;
}

static int g_res_w, g_res_h;   /* Resolution from the INI, 0 = auto */
static int g_run_w, g_run_h;   /* resolution the game was started with (pcconfig after ApplyStartupConfig) */
static char g_ini[MAX_PATH];

/* AspectRatio choices: auto, the three presets and, when the INI holds any other valid value, that value as written
 * (kept in the list so that changing the option and coming back does not lose it). */
#define ASPECT_PRESETS 4
static const char *const k_aspects[ASPECT_PRESETS] = {"auto", "16:9", "21:9", "32:9"};
static const float k_aspect_val[ASPECT_PRESETS] = {0, 16.0f / 9.0f, 64.0f / 27.0f, 32.0f / 9.0f};
static char g_aspect_custom[64];
static float g_aspect_custom_val;
static int g_aspect_sel;   /* index into k_aspects, or ASPECT_PRESETS = the custom value */

/* a FOV multiplier from the INI: 0.5 .. max, else 1.0 (the menu offers 1.00 .. 1.50 for gameplay, 1.00 .. 3.00 for
 * cutscenes and the title screen: past that the view is no longer a picture, only a stretched blur) */
static double ReadFov(const char *ini, const char *key, double max)
{
    char buf[64];
    double v;

    GetPrivateProfileStringA("PiratesTweaks", key, "1.0", buf, sizeof buf, ini);
    v = atof(buf);
    if (!(v >= 0.5 && v <= max + 0.001)) {
        Log("%s = %s out of range (0.5..%.1f), using 1.0", key, buf, max);
        v = 1.0;
    }
    return v;
}

static void ReadIni(const char *ini)
{
    char buf[64];

    g_fov_mul = ReadFov(ini, "WorldFOV", 2.0);
    g_fov_cut = ReadFov(ini, "CutsceneFOV", 3.0);
    g_fov_title = ReadFov(ini, "TitleFOV", 3.0);
    GetPrivateProfileStringA("PiratesTweaks", "AspectRatio", "auto", buf, sizeof buf, ini);
    buf[strcspn(buf, " \t;")] = 0;
    g_ratio_override = ParseRatio(buf);
    if (g_ratio_override && (g_ratio_override < 16.0 / 9.0 - 0.01 || g_ratio_override > 32.0 / 9.0 + 0.01)) {
        Log("AspectRatio = %s is outside 16:9..32:9, using auto", buf);
        g_ratio_override = 0;
    }
    g_aspect_sel = 0;
    if (g_ratio_override) {
        for (g_aspect_sel = 1; g_aspect_sel < ASPECT_PRESETS && strcmp(buf, k_aspects[g_aspect_sel]); g_aspect_sel++)
            ;
        if (g_aspect_sel == ASPECT_PRESETS) {
            strcpy(g_aspect_custom, buf);
            g_aspect_custom_val = g_ratio_override;
        }
    }
    GetPrivateProfileStringA("PiratesTweaks", "FixStutter", "on", buf, sizeof buf, ini);
    g_fix_stutter = !(buf[0] == '0' || !_strnicmp(buf, "off", 3) || !_strnicmp(buf, "no", 2) || !_strnicmp(buf, "false", 5));
    GetPrivateProfileStringA("PiratesTweaks", "Resolution", "auto", buf, sizeof buf, ini);
    if (sscanf(buf, "%dx%d", &g_res_w, &g_res_h) != 2 && sscanf(buf, "%dX%d", &g_res_w, &g_res_h) != 2)
        g_res_w = g_res_h = 0;
    GetPrivateProfileStringA("Debug", "LogCameras", "off", buf, sizeof buf, ini);
    g_log_cameras = buf[0] == '1' || !_strnicmp(buf, "on", 2) || !_strnicmp(buf, "yes", 3) || !_strnicmp(buf, "true", 4);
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

/* Hook at CAM_APPLY (thiscall: ecx = source, [esp+4] = destination, ret 4). For the world camera: run the copy,
 * then OnCamera(source). Otherwise straight to the displaced prologue. */
extern void CamStub(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    ".globl _CamStub\n"
    "_CamStub:\n"
    "    cmp dword ptr [esp+4], 0xE06EE0\n"
    "    jne 2f\n"
    "    push ecx\n"
    "    push 0xE06EE0\n"
    "    call 2f\n"
    "    pop ecx\n"
    "    pushad\n"
    "    push ecx\n"
    "    call _OnCamera\n"
    "    add esp, 4\n"
    "    popad\n"
    "    ret 4\n"
    "2:  push ebp\n"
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
 * MENU "Pirates Tweaks": native rows in the game's own pause menu, following the method SagaTweaks uses for LEGO
 * Star Wars: The Complete Saga (https://github.com/rootBrz/SagaTweaks, src/menus.c, GPL-3.0): a row in the pause
 * page that opens an extra page of the game's menu system, so navigation, highlight, sounds, gamepad and mouse
 * handling are the game's own. Pause menu only (the title screen uses another, widget-based system).
 *
 * The game's menu system:
 * - page table 0xDFF220, entries {id, open, draw, update, close, saved rows, flags} (28 bytes), count at 0xDFF1D0,
 *   room for 128 entries. The game copies its pages into it at start-up, so ours is appended when it is first opened.
 * - 0x5A5D30(id, row, call_open) opens a page, 0x5A5E40() closes the top one.
 * - a page's draw function prints one row per call of 0x7E0B60(menu, text), which counts them for the cursor.
 * - the pause page is id 2: draw 0x9351A0, update 0x934F20. Its last row (leave the level / quit, only in some areas)
 *   starts at 0x935323: our row is drawn there, just before it (or at the end where that row does not exist).
 * ------------------------------------------------------------------------------------------------------------- */
#define PAGE_TABLE       0x00DFF220u
#define PAGE_COUNT       0x00DFF1D0u
#define MENU_DEPTH       0x00DFF1C8u   /* number of open pages */
#define PAGE_CAPACITY    128
#define OUR_PAGE_ID      0x406         /* not used by the game */
#define PAUSE_PAGE_ID    2
#define PAUSE_DRAW       0x009351A0u
#define PAUSE_UPDATE     0x00934F20u
#define PAUSE_LAST_ROW   0x00935323u   /* cmp dword [0xF6D258], 2: before the pause page's last row */
#define MENU_ROW         0x007E0B60u   /* (menu, text): draws and counts one row; cdecl */
#define MENU_PUSH        0x005A5D30u   /* (id, row, call_open); cdecl */
#define MENU_POP         0x005A5E40u   /* (); cdecl */
#define SOUND_PENDING    0x00DFF1C4u
#define SOUND_SELECT     0x00DFF1D8u
#define SOUND_CANCEL     0x00DFF1DCu

/* offsets in the menu object */
#define MENU_ROW_NOW     0x34          /* dword: cursor row, as the update functions read it */
#define MENU_LEFT        0x5C
#define MENU_RIGHT       0x60
#define MENU_SELECT      0x64
#define MENU_BACK        0x68
#define MENU_DRAW_ROW    0x8C          /* dword: index of the row being drawn */
#define MENU_FIELD(menu, off) (*(volatile int *)((menu) + (off)))

struct page {
    int id;
    void *open, *draw, *update, *close;
    short saved_row, saved_cursor;     /* -1: the page does not remember the cursor */
    unsigned char wrap, hint1, hint2, pad;   /* flags, as the stock option pages: 0, 1, 1 */
};

#define GAME_CALL __attribute__((force_align_arg_pointer))   /* called by the game: stack not 16-byte aligned */

static int g_res_restart;      /* the chosen resolution applies at the next start */
static int g_pause_row = -1;   /* index of our row in the pause page, set each time it is drawn */
static int g_res_list[16][2], g_res_count;   /* [0] = auto */

/* ---------------------------------------------------------------------------------------------------------------
 * Resolution at run time. The display object (0xF45F10) holds the mode list the system offers ([0xF4652C], count
 * [0xF46528], 16-byte entries {width, height, refresh, format}), the mode in use ([0xF46530]) and the video menu's
 * selection ([0xF46574]). The video menu applies a resolution with FUN_00535a10(display) (fastcall), which takes the
 * selected mode, sets the size and resets the device: the Tweaks page does the same.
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
        g_res_restart = 0;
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
    /* thiscall with one argument, as the game's video menu calls it (push 1; mov ecx,0xF45F10; call 0x535A10 at
     * 0x5A9561): the function returns with ret 4. Called without it, the stack was left 4 bytes off and the game
     * crashed after the change. */
    ((void (__thiscall *)(void *, int))APPLY_MODE)((void *)DISPLAY, 1);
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

/* ---- the page's options: each change is applied at once where possible and saved to the INI ---- */
enum { ROW_STUTTER, ROW_ASPECT, ROW_RESOLUTION, ROW_FOV, ROW_FOV_CUT, ROW_FOV_TITLE, ROW_BACK, ROW_COUNT };

#define FOV_MIN   1.0
#define FOV_STEP  0.05

static void Save(const char *key, const char *value)
{
    if (g_ini[0] && !WritePrivateProfileStringA("PiratesTweaks", key, value, g_ini))
        Log("Could not save %s to the INI", key);
    Log("Menu: %s = %s", key, value);
}

static const char *AspectName(void)
{
    return g_aspect_sel < ASPECT_PRESETS ? k_aspects[g_aspect_sel] : g_aspect_custom;
}

static void StepAspect(int step)
{
    int n = ASPECT_PRESETS + (g_aspect_custom[0] != 0);

    g_aspect_sel = (g_aspect_sel + step + n) % n;
    g_ratio_override = g_aspect_sel < ASPECT_PRESETS ? k_aspect_val[g_aspect_sel] : g_aspect_custom_val;
    SetAspectOverride(g_ratio_override);
    Save("AspectRatio", AspectName());
}

static void StepResolution(int step)
{
    char buf[32];
    int i, sel = 0, w, h, cw, ch;

    for (i = 1; i < g_res_count; i++)
        if (g_res_list[i][0] == g_res_w && g_res_list[i][1] == g_res_h)
            sel = i;
    sel = (sel + step + g_res_count) % g_res_count;
    w = g_res_list[sel][0], h = g_res_list[sel][1];
    g_res_w = w, g_res_h = h;
    g_res_restart = 0;
    if (!sel)
        strcpy(buf, "auto");
    else {
        snprintf(buf, sizeof buf, "%dx%d", w, h);
        GameResolution(&cw, &ch);   /* in use now (the video menu may have changed it since start-up) */
        if (!cw) cw = g_run_w, ch = g_run_h;
        if ((w != cw || h != ch) && !ApplyResolutionNow(w, h)) {
            g_res_restart = 1;
            Log("Resolution %s cannot be applied now: restart the game", buf);
        }
    }
    Save("Resolution", buf);
}

/* from 1.00 in steps of 0.05 up to max (1.50 gameplay, 3.00 cutscenes and title screen), wrapping; a value from the
 * INI outside the grid goes to its next grid value */
static void StepFov(double *mul, const char *key, double max, int step)
{
    char buf[16];
    double k = (*mul - FOV_MIN) / FOV_STEP;
    int steps = (int)((max - FOV_MIN) / FOV_STEP + 0.5) + 1;
    int n = step > 0 ? (int)floor(k + 0.001) + 1 : (int)ceil(k - 0.001) - 1;

    if (n < 0 || n >= steps)    /* past an end: wrap */
        n = step > 0 ? 0 : steps - 1;
    *mul = FOV_MIN + n * FOV_STEP;
    if (mul == &g_fov_mul)
        *(volatile double *)F_FOV_HALF = 0.5 * g_fov_mul;
    g_last_fov = -1.0f;   /* the next camera copy recomputes the HUD factors with the new value */
    snprintf(buf, sizeof buf, "%.2f", *mul);
    Save(key, buf);
}

static void StepOption(int row, int step)
{
    switch (row) {
    case ROW_STUTTER:
        g_fix_stutter = !g_fix_stutter;
        ApplyStutterFix();
        Save("FixStutter", g_fix_stutter ? "on" : "off");
        break;
    case ROW_ASPECT:
        StepAspect(step);
        break;
    case ROW_RESOLUTION:
        StepResolution(step);
        break;
    case ROW_FOV:
        StepFov(&g_fov_mul, "WorldFOV", 1.5, step);
        break;
    case ROW_FOV_CUT:
        StepFov(&g_fov_cut, "CutsceneFOV", 3.0, step);
        break;
    case ROW_FOV_TITLE:
        StepFov(&g_fov_title, "TitleFOV", 3.0, step);
        break;
    }
}

static void RowText(int row, char *out, size_t size)
{
    int w, h;

    switch (row) {
    case ROW_STUTTER:
        snprintf(out, size, "Fix stutter: %s", g_fix_stutter ? "On" : "Off");
        break;
    case ROW_ASPECT:
        snprintf(out, size, "Aspect ratio: %s", g_aspect_sel ? AspectName() : "Auto");
        break;
    case ROW_RESOLUTION:
        if (g_res_w)
            snprintf(out, size, "Resolution: %dx%d%s", g_res_w, g_res_h, g_res_restart ? " (restart to apply)" : "");
        else {
            GameResolution(&w, &h);
            if (w)
                snprintf(out, size, "Resolution: Auto (%dx%d)", w, h);
            else
                snprintf(out, size, "Resolution: Auto");
        }
        break;
    case ROW_FOV:
        snprintf(out, size, "World FOV: %.2f", g_fov_mul);
        break;
    case ROW_FOV_CUT:
        snprintf(out, size, "Cutscene FOV: %.2f", g_fov_cut);
        break;
    case ROW_FOV_TITLE:
        snprintf(out, size, "Title screen FOV: %.2f", g_fov_title);
        break;
    default:
        snprintf(out, size, "Back");
        break;
    }
}

/* ---- the game's side ---- */
static void DrawRow(int menu, const char *text)
{
    ((void (__cdecl *)(int, const char *))MENU_ROW)(menu, text);
}

static void PlaySound_(unsigned int which)
{
    *(volatile int *)SOUND_PENDING = *(volatile int *)which;
}

static void FrontEndPageClosed(void);

static void ClosePage(void)
{
    ((void (__cdecl *)(void))MENU_POP)();
    FrontEndPageClosed();
}

static int g_fe_open;   /* our page was opened from the title screen menu */
#define IN_FRONTEND     0x00F7DE60u   /* 1 on the title screen and main menu, 0 in the hub and levels */
#define ROW_COLOUR_R    0x00F57704u   /* colour of the rows that are not selected, set each frame by 0x40C0F0 */
#define ROW_COLOUR_G    0x00DFF206u
#define ROW_COLOUR_B    0x00DFF207u
#define TITLE_ROW_R     0x3C          /* the title screen menus' light blue, measured on screen */
#define TITLE_ROW_G     0xBC
#define TITLE_ROW_B     0xFF
#define TITLE_PAGE_DROP 0.32f         /* screen units (the screen is 2 high): below the logo on the title screen */

static int __cdecl GAME_CALL PageDraw(int menu)
{
    char text[96];
    int row;

    if (g_fe_open == 1) { Log("Title menu: our page is drawn"); g_fe_open = 2; }
    /* The game centres the rows on the screen (y of the first row at +0x98, screen units -1..1, up positive): right
     * for the pause menu, but on the title screen that covers the game's logo, so there they start below it. */
    if (*(volatile int *)IN_FRONTEND == 1) {
        unsigned char r = *(volatile unsigned char *)ROW_COLOUR_R, g = *(volatile unsigned char *)ROW_COLOUR_G,
                      b = *(volatile unsigned char *)ROW_COLOUR_B;
        *(float *)(menu + 0x98) -= TITLE_PAGE_DROP;
        /* The game cycles the colour of the rows that are not selected (0x40C0F0, every frame). The title screen
         * menus have a fixed light blue: use it while our rows are drawn there. */
        *(volatile unsigned char *)ROW_COLOUR_R = TITLE_ROW_R;
        *(volatile unsigned char *)ROW_COLOUR_G = TITLE_ROW_G;
        *(volatile unsigned char *)ROW_COLOUR_B = TITLE_ROW_B;
        for (row = 0; row < ROW_COUNT; row++) {
            RowText(row, text, sizeof text);
            DrawRow(menu, text);
        }
        *(volatile unsigned char *)ROW_COLOUR_R = r;
        *(volatile unsigned char *)ROW_COLOUR_G = g;
        *(volatile unsigned char *)ROW_COLOUR_B = b;
        return 0;
    }

    for (row = 0; row < ROW_COUNT; row++) {
        RowText(row, text, sizeof text);
        DrawRow(menu, text);
    }
    return 0;
}

static int __cdecl GAME_CALL PageUpdate(int menu)
{
    static int logged;
    int row = MENU_FIELD(menu, MENU_ROW_NOW);

    if (g_fe_open && !logged) { Log("Title menu: our page is updated"); logged = 1; }
    int select = MENU_FIELD(menu, MENU_SELECT);
    int step = MENU_FIELD(menu, MENU_RIGHT) || select ? 1 : MENU_FIELD(menu, MENU_LEFT) ? -1 : 0;

    if (MENU_FIELD(menu, MENU_BACK)) {
        PlaySound_(SOUND_CANCEL);
        ClosePage();
    } else if (row == ROW_BACK) {
        if (select) {
            PlaySound_(SOUND_CANCEL);   /* the game's "back" sound, as for the back button */
            ClosePage();
        }
    } else if (row >= 0 && row < ROW_BACK && step) {
        StepOption(row, step);
        PlaySound_(SOUND_SELECT);
    }
    return 0;
}

/* Append our page to the game's table (again, should the game have rebuilt it). 0 if the table is not as expected. */
static int RegisterPage(void)
{
    struct page *t = (struct page *)PAGE_TABLE;
    int n = *(volatile int *)PAGE_COUNT, i, pause = 0;

    if (n < 1 || n > PAGE_CAPACITY)
        return 0;
    for (i = 0; i < n; i++) {
        if (t[i].id == OUR_PAGE_ID)
            return t[i].draw == (void *)PageDraw;
        if (t[i].id == PAUSE_PAGE_ID)
            pause = t[i].draw == (void *)PAUSE_DRAW && t[i].update == (void *)PAUSE_UPDATE;
    }
    if (!pause || n == PAGE_CAPACITY)
        return 0;
    memset(&t[n], 0, sizeof t[n]);
    t[n].id = OUR_PAGE_ID;
    t[n].draw = (void *)PageDraw;
    t[n].update = (void *)PageUpdate;
    t[n].saved_row = t[n].saved_cursor = -1;
    t[n].hint1 = t[n].hint2 = 1;
    *(volatile int *)PAGE_COUNT = n + 1;
    Log("Menu: page added to the game's menu table (entry %d)", n);
    return 1;
}

/* The page's "select" and "back" button hints (table entry +0x19/+0x1A, drawn bottom right by 0x5AE9D0): shown in the
 * pause menu like the game's own pages, hidden on the title screen, whose menus show their own hint. */
static void SetPageHints(int on)
{
    struct page *t = (struct page *)PAGE_TABLE;
    int n = *(volatile int *)PAGE_COUNT, i;

    for (i = 0; i < n && i < PAGE_CAPACITY; i++)
        if (t[i].id == OUR_PAGE_ID)
            t[i].hint1 = t[i].hint2 = (unsigned char)on;
}

/* from PauseDrawStub, just before the pause page's last row */
void __cdecl GAME_CALL OnPauseDraw(int menu)
{
    g_pause_row = MENU_FIELD(menu, MENU_DRAW_ROW);
    DrawRow(menu, "Pirates Tweaks");
}

extern void PauseDrawStub(void);
extern int __cdecl PauseUpdateOrig(int menu);
__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    /* 0x935323: cmp dword ptr [0xF6D258], 2 (7 bytes displaced); esi = the menu */
    ".globl _PauseDrawStub\n"
    "_PauseDrawStub:\n"
    "    pushad\n"
    "    push esi\n"
    "    call _OnPauseDraw\n"
    "    add esp, 4\n"
    "    popad\n"
    "    cmp dword ptr ds:0xF6D258, 2\n"
    "    push 0x93532A\n"
    "    ret\n"
    /* the game's pause update: its first 5 bytes (push esi; mov esi, [esp+8]), then the rest of it */
    ".globl _PauseUpdateOrig\n"
    "_PauseUpdateOrig:\n"
    "    push esi\n"
    "    mov esi, [esp+8]\n"
    "    push 0x934F25\n"
    "    ret\n"
    ".att_syntax\n");

/* Replaces the pause update: our row opens our page; the rows after it are one lower for the game's own code. */
static int __cdecl GAME_CALL PauseUpdate(int menu)
{
    int row = MENU_FIELD(menu, MENU_ROW_NOW), result;

    if (g_pause_row < 0 || row < g_pause_row)
        return PauseUpdateOrig(menu);
    if (row == g_pause_row) {
        if (MENU_FIELD(menu, MENU_SELECT) && !MENU_FIELD(menu, MENU_BACK)) {
            if (RegisterPage()) {
                SetPageHints(1);
                PlaySound_(SOUND_SELECT);
                ((void (__cdecl *)(int, int, int))MENU_PUSH)(OUR_PAGE_ID, 0, -1);
            } else
                Log("Menu: the game's page table is not as expected, page not opened");
        }
        return 0;
    }
    MENU_FIELD(menu, MENU_ROW_NOW) = row - 1;
    result = PauseUpdateOrig(menu);
    MENU_FIELD(menu, MENU_ROW_NOW) = row;
    return result;
}

static int HookJmp(unsigned int site, size_t len, const void *to)
{
    unsigned char code[16];
    int rel = (int)((uintptr_t)to - (site + 5));

    memset(code, 0x90, len);
    code[0] = 0xE9;
    memcpy(code + 1, &rel, 4);
    return Write(site, code, len);
}

/* Every address the menu patches or calls is checked first: if any differs, the menu is left alone. */
static void MenuInstall(void)
{
    static const struct { unsigned int addr; unsigned char len, bytes[9]; } check[] = {
        {PAUSE_UPDATE,   9, {0x56, 0x8B, 0x74, 0x24, 0x08, 0x83, 0x7E, 0x64, 0x00}},
        {PAUSE_LAST_ROW, 9, {0x83, 0x3D, 0x58, 0xD2, 0xF6, 0x00, 0x02, 0x74, 0x22}},
        {MENU_ROW,       7, {0xA1, 0x14, 0x7A, 0xF6, 0x00, 0x83, 0xB8}},
        {MENU_PUSH,      8, {0x53, 0x55, 0x56, 0x57, 0x6A, 0x01, 0x33, 0xF6}},
        {MENU_POP,       8, {0x53, 0x57, 0x8B, 0x3D, 0xC8, 0xF1, 0xDF, 0x00}},
    };
    size_t i;

    for (i = 0; i < sizeof check / sizeof check[0]; i++)
        if (memcmp((void *)check[i].addr, check[i].bytes, check[i].len)) {
            Log("Menu: code not as expected at 0x%X (another version or mod?): no menu, the INI still applies",
                check[i].addr);
            return;
        }
    BuildResolutionList();
    /* update first: without our row drawn it passes everything on to the game */
    if (HookJmp(PAUSE_UPDATE, 5, (const void *)PauseUpdate) && HookJmp(PAUSE_LAST_ROW, 7, (const void *)PauseDrawStub))
        Log("Menu: \"Pirates Tweaks\" row added to the pause menu");
    else
        Log("Menu: could not patch the pause menu");
}

/* ---------------------------------------------------------------------------------------------------------------
 * Title screen menu entry. The front end does not use the page system: its screens are GUIMenu widgets built from
 * .gix data. Every GUIMenu event goes through one vtable slot (0xBC649C -> 0x5C61B0, thiscall(menu, event, data),
 * ret 8), so one hook covers every front-end menu. On event 5 (show) the game lays the entries out; before that we
 * clone the "Options" entry of the "MainMenu" menu with the game's own copy constructor and append it, so the game
 * places, draws and navigates it like its own. Any number of mods can add entries this way: each chains the slot,
 * uses its own entry name and looks it up by name (the menus are rebuilt, so no pointers are kept). See docs/MENUS.md.
 * ------------------------------------------------------------------------------------------------------------- */
#define GUIMENU_EVENT_SLOT 0x00BC649Cu   /* GUIMenu vtable slot: event handler */
#define GUIMENU_EVENT      0x005C61B0u
#define GUI_FIND_ENTRY     0x005ABC20u   /* thiscall(menu, name) -> entry or 0, ret 4 */
#define GUI_ALLOC          0x005A5840u   /* cdecl(size) */
#define GUI_ENTRY_COPY     0x005C1420u   /* thiscall(memory, source entry): copy constructor */
#define GUI_SET_STRING     0x00678BA0u   /* thiscall(string, text), ret 4 */
#define GUI_LIST_ADD       0x0067A9D0u   /* thiscall(menu + 0x78, entry, after), ret 8: after 0 = append */
#define GUI_CUR_ENTRY      0x005B7370u   /* thiscall(menu, -1) -> entry under the cursor, ret 4 */
#define GUI_FIND_WIDGET    0x005B0780u   /* thiscall(widget, name) -> child widget, ret 4 */
#define GUI_EV_SHOW        5
#define GUI_EV_SELECT      0x11
#define OUR_ENTRY_NAME     "PiratesTweaks.Menu"
#define OUR_ENTRY_LABEL    "Pirates Tweaks"

typedef int (__thiscall *gui_event_fn)(void *menu, int event, int data);
static gui_event_fn g_gui_event_prev;
static unsigned int g_fe_menu;
   /* GUIMenu whose input we turned off while our page is open */

static const char *GuiName(unsigned int obj)   /* CString at +0xC: chars at [+0x10] + 2 */
{
    unsigned int p = *(unsigned int *)(obj + 0x10);
    return p ? (const char *)(p + 2) : "";
}

static unsigned int GuiFind(unsigned int menu, const char *name)
{
    return ((unsigned int (__thiscall *)(unsigned int, const char *))GUI_FIND_ENTRY)(menu, name);
}

static void GuiSetString(unsigned int str, const char *text)
{
    ((void (__thiscall *)(unsigned int, const char *))GUI_SET_STRING)(str, text);
}

static void AddTitleEntry(unsigned int menu)
{
    unsigned int src = GuiFind(menu, "Options"), e;

    if (!src || GuiFind(menu, OUR_ENTRY_NAME))
        return;
    e = ((unsigned int (__cdecl *)(int))GUI_ALLOC)(0xC0);
    if (!e)
        return;
    ((void (__thiscall *)(unsigned int, unsigned int))GUI_ENTRY_COPY)(e, src);
    *(unsigned int *)(e + 0xA0) = 0;   /* owned object: shallow-copied by the copy, freed by the destructor */
    GuiSetString(e + 0x0C, OUR_ENTRY_NAME);
    GuiSetString(e + 0x78, OUR_ENTRY_LABEL);
    GuiSetString(e + 0x80, "");        /* page to go to on select: none, we handle it */
    *(unsigned int *)(e + 0x58) = 0xFFFFFFFFu;   /* every platform */
    ((void (__thiscall *)(unsigned int, unsigned int, unsigned int))GUI_LIST_ADD)(menu + 0x78, e, src);
    Log("Title menu: entry added (menu %08X, entry %08X)", menu, e);
}

/* After the layout: the label is a localisation key, and ours is not in the game's tables (it would show " "). */
static void SetTitleEntryText(unsigned int menu)
{
    static const char label[] = OUR_ENTRY_LABEL;
    unsigned int e = GuiFind(menu, OUR_ENTRY_NAME), vis, text;

    if (!e || !(vis = *(unsigned int *)(e + 0x8C)))
        return;
    text = ((unsigned int (__thiscall *)(unsigned int, const char *))GUI_FIND_WIDGET)(vis, "Text");
    if (text)
        *(const char **)(text + 0xF8) = label;
    else
        Log("Title menu: text widget of our entry not found");
}

static void FrontEndPageClosed(void)
{
    if (g_fe_menu && *(volatile int *)MENU_DEPTH == 0) {
        unsigned int *f = (unsigned int *)(g_fe_menu + 0xE4);
        *f = (*f & ~0x400u) | 0x200u;   /* input back on, as the game does at 0x670151 */
        g_fe_menu = 0;
        g_fe_open = 0;
        Log("Title menu: our page closed, menu input back on");
    }
}

static int __thiscall GAME_CALL GuiMenuEvent(void *menu_, int event, int data)
{
    unsigned int menu = (unsigned int)menu_;
    int main = (event == GUI_EV_SHOW || event == GUI_EV_SELECT) && !strcmp(GuiName(menu), "MainMenu"), r;

    /* While our page is open the title menu keeps receiving the navigation events (0xB..0x14: up/down/left/right and
     * the others the game passes on at 0x5C2FF0), so its cursor would follow ours: they stop here. */
    if (g_fe_menu && menu == g_fe_menu && event >= 0x0B && event <= 0x14)
        return 1;
    if (main && event == GUI_EV_SHOW)
        AddTitleEntry(menu);
    if (main && event == GUI_EV_SELECT) {
        unsigned int cur = ((unsigned int (__thiscall *)(unsigned int, int))GUI_CUR_ENTRY)(menu, -1);
        if (cur && !strcmp(GuiName(cur), OUR_ENTRY_NAME)) {
            Log("Title menu: our entry selected");
            if (RegisterPage()) {
                SetPageHints(0);
                *(unsigned int *)(menu + 0xE4) &= ~0x600u;   /* the title menu stops taking input, as at 0x660BFF */
                g_fe_menu = menu;
                g_fe_open = 1;
                PlaySound_(SOUND_SELECT);
                ((void (__cdecl *)(int, int, int))MENU_PUSH)(OUR_PAGE_ID, 0, -1);
            } else
                Log("Menu: the game's page table is not as expected, page not opened");
            /* the game's own select handling plays the title menu's select sound; for an entry it does not know
             * (and with no page to go to) it does nothing else */
        }
    }
    r = g_gui_event_prev(menu_, event, data);
    if (main && event == GUI_EV_SHOW)
        SetTitleEntryText(menu);
    return r;
}

static void TitleMenuInstall(void)
{
    unsigned int prev = *(volatile unsigned int *)GUIMENU_EVENT_SLOT;
    void *ours = (void *)GuiMenuEvent;
    static const unsigned char head[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0};

    if (prev != GUIMENU_EVENT || memcmp((void *)GUIMENU_EVENT, head, sizeof head)) {
        /* another mod chained it first: keep its handler as the one to call */
        if (IsBadReadPtr((void *)prev, 1)) {
            Log("Title menu: menu code not as expected, no entry on the title screen");
            return;
        }
        Log("Title menu: menu event handler already hooked (%08X), chaining it", prev);
    }
    g_gui_event_prev = (gui_event_fn)prev;
    if (Write(GUIMENU_EVENT_SLOT, &ours, 4))
        Log("Title menu: \"" OUR_ENTRY_LABEL "\" entry added to the title screen menu");
}

/* ---------------------------------------------------------------------------------------------------------------
 * FOV for every scene camera (title screen, cutscenes, gameplay). Every camera is applied by 0x496ED0, the only
 * caller of 0x495F40, which builds the projection; at 0x495F66 it loads the fov and multiplies it by a constant 1.0
 * (esi = camera, ebp = the builder's frame). The hook replaces that 1.0 by the FOV multiplier for the cameras that
 * draw the 3D scene, found by who applies them (docs/RESEARCH.md): the menus and texts are also drawn with cameras
 * and keep their size, and the loading screen is left alone.
 * [Debug] LogCameras also logs which cameras go through there, once per second (diagnostic only).
 * ------------------------------------------------------------------------------------------------------------- */
#define PROJ_FOV_LOAD   0x00495F66u   /* fld dword [esi+0x40]; fmul dword [0xC96684] (9 bytes) */
#define BEGIN_CAM_RET   0x00467FABu   /* return address inside 0x467F90(camera, flag), a shared "apply camera" */
#define GAME_OBJECT     0x00F6CE1Cu   /* +0x20E4: loading screen object, non-zero while it shows */
#define IN_CUTSCENE     0x00E59380u   /* 1 while a cutscene plays, 0 in gameplay (found by memory diff) */
#define CAM_SEEN_MAX    256

/* Scene cameras: the caller of 0x496ED0, or the caller of 0x467F90 when the camera comes through it. The first seven
 * draw the title screen scene (tested one by one); all of them draw gameplay and cutscenes. */
static const unsigned int k_scene_cams[] = {
    0x825D8C, 0x68E94C, 0x498D97, 0x499D44, 0x760399, 0x49A434, 0x8AD2BC,
    0x8B9E17, 0x8B9E4C, 0x689625, 0x689EB4, 0x693C24,
};

float g_cam_mul_now = 1.0f;          /* read by CamFovStub instead of the game's constant 1.0 */
static const float *volatile g_scaled_cams[8];   /* last scene cameras that got the multiplier */
static volatile LONG g_scaled_next;

/* the multiplier for the scene cameras now: title screen, cutscene or gameplay */
/* WorldFOV is applied in the gameplay camera's own fov formula (as since the first versions), so every part of the
 * game that reads that camera sees it: drawing, what the camera sees, level of detail, the seagulls' resting places.
 * Applying it only at the projection left those parts on the old value (resting seagulls jumped). The title screen
 * and cutscene cameras do not use that formula: they get their multiplier at the projection. */
static double SceneFovMul(void)
{
    if (*(volatile int *)IN_FRONTEND == 1)
        return g_fov_title;
    if (*(volatile int *)IN_CUTSCENE == 1)
        return g_fov_cut;
    return 1.0;   /* gameplay: already in the camera (WorldFOV, formula) */
}

static int SceneCamScaled(const float *cam)
{
    int i;

    for (i = 0; i < 8; i++)
        if (g_scaled_cams[i] == cam)
            return 1;
    return 0;
}

struct cam_seen {
    unsigned int caller, parent;      /* who called 0x496ED0; who called 0x467F90 (0 if not through it) */
    int fov100, aspect100, f44_100, loading;
    const float *cam;                 /* last camera object with this combination */
    float v[5];                       /* +0x40 .. +0x50 when first seen */
    int arg;                          /* argument of 0x496ED0 when first seen */
    volatile LONG count;              /* calls since the last report */
};

static struct cam_seen g_cams[CAM_SEEN_MAX];
static volatile LONG g_cam_n, g_cam_lock, g_cam_missed;

static void LogCameraUse(const float *cam, unsigned int caller, unsigned int parent, int loading, unsigned int arg)
{
    int fov100 = (int)(cam[0x40 / 4] * 100.0f + 0.5f), aspect100 = (int)(cam[0x48 / 4] * 100.0f + 0.5f);
    int f44_100 = (int)(cam[0x44 / 4] * 100.0f + 0.5f), i, n;
    struct cam_seen *c;

    if (InterlockedExchange(&g_cam_lock, 1)) {
        InterlockedIncrement(&g_cam_missed);
        return;
    }
    n = g_cam_n;
    for (i = 0; i < n; i++) {
        c = &g_cams[i];
        if (c->caller == caller && c->parent == parent && c->fov100 == fov100 && c->aspect100 == aspect100 &&
            c->f44_100 == f44_100 && c->loading == loading)
            break;
    }
    if (i == n) {
        if (n == CAM_SEEN_MAX) {
            InterlockedIncrement(&g_cam_missed);
            InterlockedExchange(&g_cam_lock, 0);
            return;
        }
        c = &g_cams[i];   /* i == n */
        c->caller = caller, c->parent = parent, c->loading = loading;
        c->fov100 = fov100, c->aspect100 = aspect100, c->f44_100 = f44_100;
        for (n = 0; n < 5; n++)
            c->v[n] = cam[0x40 / 4 + n];
        c->arg = arg & 0xFF;
        c->count = 0;
    }
    c = &g_cams[i];
    c->cam = cam;
    InterlockedIncrement(&c->count);
    if (i == g_cam_n)
        InterlockedIncrement(&g_cam_n);   /* publish the new entry once it is complete */
    InterlockedExchange(&g_cam_lock, 0);
}

/* from CamFovStub: cam = esi, frame = ebp of 0x495F40. frame[3] is 0x496ED0's return address, frame[4] its argument;
 * through 0x467F90, frame[7] is that function's return address. */
void __cdecl __attribute__((force_align_arg_pointer)) OnCameraUse(const float *cam, const unsigned int *frame)
{
    unsigned int caller = frame[3], parent = caller == BEGIN_CAM_RET ? frame[7] : 0, who = parent ? parent : caller;
    unsigned int game = *(volatile unsigned int *)GAME_OBJECT;
    int loading = game && *(volatile unsigned int *)(game + 0x20E4) != 0;
    size_t i;

    g_cam_mul_now = 1.0f;
    if (!loading)
        for (i = 0; i < sizeof k_scene_cams / sizeof k_scene_cams[0]; i++)
            if (k_scene_cams[i] == who) {
                g_cam_mul_now = (float)SceneFovMul();
                if (!SceneCamScaled(cam))
                    g_scaled_cams[InterlockedIncrement(&g_scaled_next) & 7] = cam;
                break;
            }
    if (g_log_cameras)
        LogCameraUse(cam, caller, parent, loading, frame[4]);
}

static DWORD WINAPI CamLogThread(LPVOID unused)
{
    int shown = 0, i, n;
    unsigned int second;
    (void)unused;

    for (second = 1;; second++) {
        static int last_state = -1;
        int state = *(volatile int *)IN_FRONTEND == 1 ? 2 : *(volatile int *)IN_CUTSCENE == 1;
        Sleep(1000);
        if (state != last_state)
            Log("cam t=%u state: %s", second, state == 2 ? "title screen" : state ? "cutscene" : "gameplay");
        last_state = state;
        n = g_cam_n;
        for (; shown < n; shown++) {
            const struct cam_seen *c = &g_cams[shown];
            Log("cam new #%d caller=%06X parent=%06X loading=%d arg=%d ptr=%p fov=%.5f +44=%.5f aspect=%.5f "
                "+4C=%.5f +50=%.5f", shown, c->caller, c->parent, c->loading, c->arg, (const void *)c->cam,
                c->v[0], c->v[1], c->v[2], c->v[3], c->v[4]);
        }
        for (i = 0; i < n; i++) {
            long count = InterlockedExchange(&g_cams[i].count, 0);
            if (count)
                Log("cam t=%u #%d x%ld ptr=%p", second, i, count, (const void *)g_cams[i].cam);
        }
        if (g_cam_missed)
            Log("cam t=%u missed %ld calls (table full or busy)", second, (long)InterlockedExchange(&g_cam_missed, 0));
    }
    return 0;   /* not reached */
}

/* Saves flags, registers and the whole FPU state around OnCameraUse, then the displaced fld/fmul. */
extern void CamFovStub(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    ".globl _CamFovStub\n"
    "_CamFovStub:\n"
    "    pushfd\n"
    "    pushad\n"
    "    sub esp, 108\n"
    "    fnsave [esp]\n"
    "    cld\n"
    "    push ebp\n"
    "    push esi\n"
    "    call _OnCameraUse\n"
    "    add esp, 8\n"
    "    frstor [esp]\n"
    "    add esp, 108\n"
    "    popad\n"
    "    popfd\n"
    "    fld dword ptr [esi+0x40]\n"
    "    fmul dword ptr [_g_cam_mul_now]\n"
    "    push 0x495F6F\n"
    "    ret\n"
    ".att_syntax\n");

/* 0x496D10 (thiscall, esi = camera) also reads the fov, at 0x496D33 (fld [esi+0x40]; fmul [0.5]), to work out what
 * the camera sees. Without the multiplier there, the game thought less was visible than shown: the resting seagulls,
 * moved when the game thinks they cannot be seen, jumped in view. Same multiplier as the projection. */
#define CAM_VIEW_FOV    0x00496D33u   /* fld dword [esi+0x40]; lea eax, [esp+0xC] (7 bytes) */

float __cdecl __attribute__((force_align_arg_pointer)) CamViewMul(const float *cam)
{
    return SceneCamScaled(cam) ? (float)SceneFovMul() : 1.0f;
}

extern void CamViewStub(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    ".globl _CamViewStub\n"
    "_CamViewStub:\n"
    "    push ecx\n"
    "    push edx\n"
    "    push esi\n"
    "    call _CamViewMul\n"
    "    add esp, 4\n"
    "    pop edx\n"
    "    pop ecx\n"
    "    fmul dword ptr [esi+0x40]\n"
    "    lea eax, [esp+0x0C]\n"
    "    push 0x496D3A\n"
    "    ret\n"
    ".att_syntax\n");

static void SceneFovInstall(void)
{
    static const unsigned char orig[9] = {0xD9, 0x46, 0x40, 0xD8, 0x0D, 0x84, 0x66, 0xC9, 0x00};

    if (memcmp((void *)PROJ_FOV_LOAD, orig, sizeof orig) || !HookJmp(PROJ_FOV_LOAD, sizeof orig,
                                                                     (const void *)CamFovStub)) {
        Log("Camera code not as expected at 0x%X, FOV option off", PROJ_FOV_LOAD);
        return;
    }
    g_scene_fov_on = 1;
    {
        static const unsigned char view[7] = {0xD9, 0x46, 0x40, 0x8D, 0x44, 0x24, 0x0C};
        if (memcmp((void *)CAM_VIEW_FOV, view, sizeof view) || !HookJmp(CAM_VIEW_FOV, 7, (const void *)CamViewStub))
            Log("Camera view code not as expected at 0x%X: resting seagulls may jump with the FOV", CAM_VIEW_FOV);
    }
    Log("Camera field of view: gameplay x%.2f, cutscenes x%.2f, title screen x%.2f", g_fov_mul, g_fov_cut,
        g_fov_title);
    if (g_log_cameras) {
        CloseHandle(CreateThread(NULL, 0, CamLogThread, NULL, 0, NULL));
        Log("LogCameras: camera log on (debug)");
    }
}

/* ---------------------------------------------------------------------------------------------------------------
 * Compass item wheel (Jack's compass: choose what to search for). It is laid out by the same function as the story
 * mode character wheel, FUN_00897050, whose hook (cave 0xA31A00) places the centre like a corner portrait (Ky and the
 * outward shift): right for the story wheel at the portrait, but the compass moves its wheel next to the character, so
 * it ended far to the side. The compass draws it with `call 0x897DA0` at 0x80D4B9 (thiscall, ret 0x44); a flag is set
 * around that call, and while it is set the layout keeps the game's centre; the radii get the same Kx/Ky as the story
 * wheel, so the wheel keeps its 16:9 shape and size, and the two icons in its middle (ship wheel, pointer) get size
 * x Ky like the HUD.
 * ------------------------------------------------------------------------------------------------------------- */
#define WHEEL_LAYOUT     0x00897050u   /* hooked by the cave: jmp 0xA31A00 + 2 nops */
#define WHEEL_LAYOUT_CAVE 0x00A31A00u
#define COMPASS_WHEEL_CALL 0x0080D4B9u /* call 0x897DA0 */
#define COMPASS_WHEEL    0x00897DA0u
int g_in_compass_wheel;
unsigned int g_compass_ret;

#define HUD_3D_DRAW      0x006CE180u   /* FUN_006ce180 (x, y, z, sx, sy, sz, ...), cdecl */
static const unsigned int k_compass_icon_calls[] = {0x80D350, 0x80D74B};   /* ship wheel and pointer in the middle */

extern void CompassWheelStub(void), WheelLayoutStub(void), CompassIconStub(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    /* called instead of 0x897DA0: the game's 17 stack arguments stay where the callee expects them */
    ".globl _CompassWheelStub\n"
    "_CompassWheelStub:\n"
    "    mov dword ptr [_g_in_compass_wheel], 1\n"
    "    pop dword ptr [_g_compass_ret]\n"
    "    push offset 1f\n"
    "    push 0x897DA0\n"
    "    ret\n"
    "1:  mov dword ptr [_g_in_compass_wheel], 0\n"
    "    jmp dword ptr [_g_compass_ret]\n"
    /* 0x897050: the compass keeps the game's centre (displaced bytes, resume at 0x897057); else the cave */
    ".globl _WheelLayoutStub\n"
    "_WheelLayoutStub:\n"
    "    cmp dword ptr [_g_in_compass_wheel], 0\n"
    "    je 2f\n"
    "    fld dword ptr [esp+0x14]\n"      /* radius x (the game divides it by the screen ratio): x Kx */
    "    fmul dword ptr ds:0xA318F0\n"
    "    fstp dword ptr [esp+0x14]\n"
    "    fld dword ptr [esp+0x18]\n"      /* radius y: x Ky */
    "    fmul dword ptr ds:0xA318F4\n"
    "    fstp dword ptr [esp+0x18]\n"
    "    mov eax, [esp+8]\n"
    "    sub esp, 0x3C\n"
    "    push 0x897057\n"
    "    ret\n"
    "2:  push 0xA31A00\n"
    "    ret\n"
    /* the wheel's centre icons, drawn with 0x6CE180 like the HUD: size x Ky (sx, sy, sz at [esp+0x10..0x18]) */
    ".globl _CompassIconStub\n"
    "_CompassIconStub:\n"
    "    fld dword ptr [esp+0x10]\n"
    "    fmul dword ptr ds:0xA318F4\n"
    "    fstp dword ptr [esp+0x10]\n"
    "    fld dword ptr [esp+0x14]\n"
    "    fmul dword ptr ds:0xA318F4\n"
    "    fstp dword ptr [esp+0x14]\n"
    "    fld dword ptr [esp+0x18]\n"
    "    fmul dword ptr ds:0xA318F4\n"
    "    fstp dword ptr [esp+0x18]\n"
    "    push 0x6CE180\n"
    "    ret\n"
    ".att_syntax\n");

static void CompassWheelInstall(void)
{
    static const unsigned char call[5] = {0xE8, 0xE2, 0xA8, 0x08, 0x00};
    static const unsigned char cave_jmp[5] = {0xE9, 0xAB, 0xA9, 0x19, 0x00};   /* jmp 0xA31A00, written by the sites */
    unsigned char code[5] = {0xE8};
    int rel = (int)((uintptr_t)CompassWheelStub - (COMPASS_WHEEL_CALL + 5));
    size_t i;

    if (memcmp((void *)COMPASS_WHEEL_CALL, call, 5) || memcmp((void *)WHEEL_LAYOUT, cave_jmp, 5)) {
        Log("Compass wheel: code not as expected, not fixed");
        return;
    }
    memcpy(code + 1, &rel, 4);
    if (!HookJmp(WHEEL_LAYOUT, 7, (const void *)WheelLayoutStub) || !Write(COMPASS_WHEEL_CALL, code, 5))
        return;
    for (i = 0; i < sizeof k_compass_icon_calls / sizeof k_compass_icon_calls[0]; i++) {
        unsigned int a = k_compass_icon_calls[i];
        if (*(unsigned char *)a != 0xE8 || a + 5 + *(int *)(a + 1) != HUD_3D_DRAW)
            continue;
        rel = (int)((uintptr_t)CompassIconStub - (a + 5));
        memcpy(code + 1, &rel, 4);
        Write(a, code, 5);
    }
    Log("Compass wheel: kept next to the character, 16:9 size");
}

/* ---------------------------------------------------------------------------------------------------------------
 * "Find these" row (story levels: the characters or objects to find, top centre). FUN_007CDB80 draws one entry: its
 * ring (FUN_007cc030 -> 6ce180) and the character's head (6d97b0), at x [esp+0xC], y [esp+0x10] with sizes [esp+0x14]
 * and [esp+0x18]. The game lays the row out for the 16:9 HUD with x already divided by the screen ratio, like the
 * character select grid, so on wide screens the entries were too high, cut at the top and on top of each other:
 * x x Kx, y and sizes x Ky, at the function's entry (its only caller is 0x7CF249).
 * ------------------------------------------------------------------------------------------------------------- */
#define FIND_ENTRY_DRAW  0x007CDB80u   /* push ebp; mov ebp, esp; and esp, -16 (6 bytes) */

extern void FindEntryStub(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    ".globl _FindEntryStub\n"
    "_FindEntryStub:\n"
    "    fld dword ptr [esp+0x0C]\n"
    "    fmul dword ptr ds:0xA318F0\n"   /* Kx */
    "    fstp dword ptr [esp+0x0C]\n"
    "    fld dword ptr [esp+0x10]\n"
    "    fmul dword ptr ds:0xA318F4\n"   /* Ky */
    "    fstp dword ptr [esp+0x10]\n"
    "    fld dword ptr [esp+0x14]\n"
    "    fmul dword ptr ds:0xA318F4\n"
    "    fstp dword ptr [esp+0x14]\n"
    "    fld dword ptr [esp+0x18]\n"
    "    fmul dword ptr ds:0xA318F4\n"
    "    fstp dword ptr [esp+0x18]\n"
    "    push ebp\n"
    "    mov ebp, esp\n"
    "    and esp, 0xFFFFFFF0\n"
    "    push 0x7CDB86\n"
    "    ret\n"
    ".att_syntax\n");

static void FindRowInstall(void)
{
    static const unsigned char head[6] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0};

    if (memcmp((void *)FIND_ENTRY_DRAW, head, sizeof head) || !HookJmp(FIND_ENTRY_DRAW, 6, (const void *)FindEntryStub))
        Log("\"Find these\" row: code not as expected, not fixed");
}

/* ---------------------------------------------------------------------------------------------------------------
 * Dock: counters floating over an area (bottles / minikits "1/10" from 0x7E4721, gold bricks "17/24" from 0x6F9A24),
 * drawn as text with FUN_005a8510 at the position of the area's effect record. That record is corrected for the floating
 * portraits (Kx/Ky), so the text needs the inverse, as the key under a character to buy: x and y x F_BUYKEY_X/Y.
 * ------------------------------------------------------------------------------------------------------------- */
#define TEXT_DRAW_3D     0x005A8510u
static const unsigned int k_area_text_calls[] = {0x7E4721, 0x6F9A24};   /* bottles; gold bricks */

extern void AreaTextStub(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    ".globl _AreaTextStub\n"
    "_AreaTextStub:\n"
    "    fld dword ptr [esp+0x08]\n"
    "    fmul dword ptr ds:0xA31FF0\n"   /* F_BUYKEY_X */
    "    fstp dword ptr [esp+0x08]\n"
    "    fld dword ptr [esp+0x0C]\n"
    "    fmul dword ptr ds:0xA31FF4\n"   /* F_BUYKEY_Y */
    "    fstp dword ptr [esp+0x0C]\n"
    "    push 0x5A8510\n"
    "    ret\n"
    ".att_syntax\n");

static void AreaTextInstall(void)
{
    size_t i;

    for (i = 0; i < sizeof k_area_text_calls / sizeof k_area_text_calls[0]; i++) {
        unsigned int a = k_area_text_calls[i];
        unsigned char code[5] = {0xE8};
        int rel = (int)((uintptr_t)AreaTextStub - (a + 5));
        if (*(unsigned char *)a != 0xE8 || a + 5 + *(int *)(a + 1) != TEXT_DRAW_3D) {
            Log("Dock area counters: code not as expected at 0x%X, not fixed", a);
            continue;
        }
        memcpy(code + 1, &rel, 4);
        Write(a, code, 5);
    }
}

/* ---------------------------------------------------------------------------------------------------------------
 * Hidden character tile: when a character is hidden behind scenery, FUN_007bf320 draws an arrow over it (text,
 * FUN_005a8510 from 0x7BF398) and the character's tile above the arrow (7c4350 from 0x7BF4E8) at the same x, with
 * the tile's height offset and size from one value. The arrow is in screen units, the tile is a HUD 3D element, so on
 * wide screens the tile drifted away from the arrow as the camera moved, and it shrank with the FOV. Tile: x x Kx,
 * y = y0 x Ky + offset x KF x g_tile_k (y0 = the arrow's y at [edi+4]), size x KF x g_tile_k; arrow size x
 * g_arrow_k. Compared with 1920x1080 captures at 32:9, FOV 1.0 and 1.4.
 * ------------------------------------------------------------------------------------------------------------- */
#define HIDDEN_TILE_CALL  0x007BF4E8u   /* call 0x7C4350 */
#define HIDDEN_ARROW_CALL 0x007BF398u   /* call 0x5A8510 */

extern void HiddenTileStub(void), HiddenArrowStub(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    ".globl _HiddenTileStub\n"
    "_HiddenTileStub:\n"
    "    fld dword ptr [esp+0x0C]\n"          /* x x Kx */
    "    fmul dword ptr ds:0xA318F0\n"
    "    fstp dword ptr [esp+0x0C]\n"
    "    fld dword ptr [esp+0x10]\n"          /* offset = y - y0 */
    "    fsub dword ptr [edi+4]\n"
    "    fmul dword ptr ds:0xA317BC\n"        /* x KF */
    "    fmul dword ptr [_g_tile_k]\n"
    "    fld dword ptr [edi+4]\n"             /* + y0 x Ky */
    "    fmul dword ptr ds:0xA318F4\n"
    "    faddp st(1), st\n"
    "    fstp dword ptr [esp+0x10]\n"
    "    fld dword ptr [esp+0x18]\n"          /* size x KF x tile_k */
    "    fmul dword ptr ds:0xA317BC\n"
    "    fmul dword ptr [_g_tile_k]\n"
    "    fstp dword ptr [esp+0x18]\n"
    "    push 0x7C4350\n"
    "    ret\n"
    ".globl _HiddenArrowStub\n"
    "_HiddenArrowStub:\n"
    "    fld dword ptr [esp+0x14]\n"
    "    fmul dword ptr [_g_arrow_k]\n"
    "    fstp dword ptr [esp+0x14]\n"
    "    fld dword ptr [esp+0x18]\n"
    "    fmul dword ptr [_g_arrow_k]\n"
    "    fstp dword ptr [esp+0x18]\n"
    "    fld dword ptr [esp+0x1C]\n"
    "    fmul dword ptr [_g_arrow_k]\n"
    "    fstp dword ptr [esp+0x1C]\n"
    "    push 0x5A8510\n"
    "    ret\n"
    ".att_syntax\n");

static int HookCall(unsigned int site, unsigned int target, const void *to)
{
    unsigned char code[5] = {0xE8};
    int rel = (int)((uintptr_t)to - (site + 5));

    if (*(unsigned char *)site != 0xE8 || site + 5 + *(int *)(site + 1) != target)
        return 0;
    memcpy(code + 1, &rel, 4);
    return Write(site, code, 5);
}

static void HiddenTileInstall(void)
{
    if (!HookCall(HIDDEN_TILE_CALL, 0x7C4350, (const void *)HiddenTileStub) ||
        !HookCall(HIDDEN_ARROW_CALL, 0x5A8510, (const void *)HiddenArrowStub))
        Log("Hidden character tile: code not as expected, not fixed");
}

/* ---------------------------------------------------------------------------------------------------------------
 * Chapter results screen ("Total studs"): at the top it shows each player's group (portrait, coin, stud counter)
 * with its own code, which the HUD hooks do not cover, so on wide screens the portrait was cut at the top, the coin
 * higher and the counter under the portrait. They get the HUD corrections (factor slots of the cave):
 *  - portrait (7c4350 from 0x816F55) and coin (6ce180 from 0x40C7EF): x = Ky x + copysign(shift, x), y and size x Ky;
 *  - counter: FUN_00814ff0 draws it with 5af6b0 from 0x81505A, but that function also draws many menu texts, so the
 *    correction (x x (16/9)/ratio +- text shift, y x 1) applies only while a flag set around its call for the
 *    players' counters (0x40C8EA) is on. Its other call from that screen (0x40CA93, text 0x5C) is the centred "Total
 *    studs" title, which stays as it is.
 * ------------------------------------------------------------------------------------------------------------- */
int g_in_results_text;
unsigned int g_results_ret;

extern void ResultsPortraitStub(void), ResultsCoinStub(void), ResultsTextWrap(void), ResultsTextStub(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    /* x = x * pos + copysign(shift, x) at [esp+OFF] */
    ".macro HUDX off\n"
    "    fld dword ptr [esp+\\off]\n"
    "    fmul dword ptr ds:0xA319F4\n"
    "    fld dword ptr ds:0xA319EC\n"
    "    test byte ptr [esp+\\off+3], 0x80\n"
    "    jz 9f\n"
    "    fchs\n"
    "9:  faddp st(1), st\n"
    "    fstp dword ptr [esp+\\off]\n"
    ".endm\n"
    ".macro SCALE off, k\n"
    "    fld dword ptr [esp+\\off]\n"
    "    fmul dword ptr ds:\\k\n"
    "    fstp dword ptr [esp+\\off]\n"
    ".endm\n"
    ".globl _ResultsPortraitStub\n"
    "_ResultsPortraitStub:\n"
    "    HUDX 0x0C\n"
    "    SCALE 0x10, 0xA319F4\n"
    "    SCALE 0x18, 0xA319F0\n"
    "    push 0x7C4350\n"
    "    ret\n"
    ".globl _ResultsCoinStub\n"
    "_ResultsCoinStub:\n"
    "    HUDX 0x04\n"
    "    SCALE 0x08, 0xA319F4\n"
    "    SCALE 0x10, 0xA319F0\n"
    "    SCALE 0x14, 0xA319F0\n"
    "    SCALE 0x18, 0xA319F0\n"
    "    push 0x6CE180\n"
    "    ret\n"
    ".globl _ResultsTextWrap\n"
    "_ResultsTextWrap:\n"
    "    mov dword ptr [_g_in_results_text], 1\n"
    "    pop dword ptr [_g_results_ret]\n"
    "    push offset 1f\n"
    "    push 0x814FF0\n"
    "    ret\n"
    "1:  mov dword ptr [_g_in_results_text], 0\n"
    "    jmp dword ptr [_g_results_ret]\n"
    ".globl _ResultsTextStub\n"
    "_ResultsTextStub:\n"
    "    cmp dword ptr [_g_in_results_text], 0\n"
    "    je 3f\n"
    "    fld dword ptr [esp+0x08]\n"
    "    fmul dword ptr ds:0xA319F8\n"         /* x (16/9)/ratio */
    "    test byte ptr [esp+0x0B], 0x80\n"
    "    jz 2f\n"
    "    fadd dword ptr ds:0xA31A74\n"         /* player 1 side shift (negative) */
    "    jmp 4f\n"
    "2:  fadd dword ptr ds:0xA31A70\n"         /* player 2 side shift */
    "4:  fstp dword ptr [esp+0x08]\n"
    "    SCALE 0x0C, 0xA31A78\n"
    "3:  push 0x5AF6B0\n"
    "    ret\n"
    ".att_syntax\n");

static void ResultsInstall(void)
{
    int ok = HookCall(0x816F55, 0x7C4350, (const void *)ResultsPortraitStub)
           & HookCall(0x40C7EF, 0x6CE180, (const void *)ResultsCoinStub)
           & HookCall(0x81505A, 0x5AF6B0, (const void *)ResultsTextStub)
           & HookCall(0x40C8EA, 0x814FF0, (const void *)ResultsTextWrap);
    if (!ok)
        Log("Results screen: code not as expected, not fully fixed");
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

    {   /* WorldFOV: both "* 0.5" of the gameplay camera fov formula read our double 0.5 * WorldFOV */
        static const unsigned char fmul_m64[2] = {0xDC, 0x0D};
        unsigned int target = F_FOV_HALF, fsite[2] = {FOV_MUL_SITE1, FOV_MUL_SITE2};
        for (i = 0; i < 2; i++)
            if (memcmp((void *)fsite[i], fmul_m64, 2) || *(unsigned int *)(fsite[i] + 2) != GAME_HALF)
                break;
        if (i < 2)
            Log("Camera code not as expected at 0x%X, WorldFOV off", fsite[i]);
        else {
            Write(fsite[0] + 2, &target, 4);
            Write(fsite[1] + 2, &target, 4);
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
    TitleMenuInstall();
    SceneFovInstall();
    CompassWheelInstall();
    FindRowInstall();
    AreaTextInstall();
    HiddenTileInstall();
    ResultsInstall();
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
