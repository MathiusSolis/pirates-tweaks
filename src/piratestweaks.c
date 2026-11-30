/*
 * PiratesTweaks for LEGO Pirates of the Caribbean: The Video Game (PC, Steam, LEGOPirates.exe 1.1.0.0).
 *
 * Flying studs: a collected stud flies to the HUD counter from a start point computed with the world camera
 * (FUN_007e3590, esi = flying-effect record of 0xE0 bytes: +0x58 start x, +0x5C start y in camera units, +0x70 start
 * size). The HUD is drawn in a 16:9 space with the engine's 16:9 field of view (0.65625), while the world camera
 * changes its field of view with the screen shape (16:9 0.65625, 21:9 0.5859, 32:9 0.5156). On any screen wider
 * than 16:9 the stud therefore jumped before flying. At the end of that function (0x7E3698, reached on every path)
 * the start point and size are corrected:
 *   Ky = tan(fov_world / 2) / tan(0.65625 / 2)        start y *= Ky
 *   Kx = Ky * ratio / (16 / 9)                        start x *= Kx, start size *= Kx
 * The factors are computed for every stud from the live camera ([0xE06F20] field of view) and screen ratio
 * ([0xF46540]); right after a resolution change the camera copies are briefly stale, so nothing is cached.
 *
 * The executable is protected by SteamStub: the code is decrypted after start-up, so the mod waits until the
 * original bytes appear at the hook site and patches nothing if they never match.
 */
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#define SITE_STUD     0x007E3698u   /* test byte [esi+0x90], 2 (7 bytes), then jne */
#define RATIO_ADDR    0x00F46540u   /* screen width / height */
#define FOV_ADDR      0x00E06F20u   /* world camera field of view (radians) */
#define HUD_FOV       0.65625f      /* engine 16:9 field of view, used for the HUD */
#define BASE_RATIO    (16.0f / 9.0f)

static const unsigned char k_orig_stud[7] = {0xF6, 0x86, 0x90, 0x00, 0x00, 0x00, 0x02};

static FILE *g_log;
static volatile LONG g_logged;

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

/* Called from StudStub with the flying-effect record. */
void __cdecl FixStudStart(float *rec)
{
    float ratio = *(volatile float *)RATIO_ADDR;
    float fov = *(volatile float *)FOV_ADDR;
    float ky, kx;

    if (!(ratio > 0.5f && ratio < 10.0f) || !(fov > 0.05f && fov < 3.0f))
        return;
    ky = tanf(fov * 0.5f) / tanf(HUD_FOV * 0.5f);
    kx = ky * ratio / BASE_RATIO;
    rec[0x58 / 4] *= kx;   /* start x */
    rec[0x5C / 4] *= ky;   /* start y */
    rec[0x70 / 4] *= kx;   /* start size */
    if (InterlockedIncrement(&g_logged) <= 3)
        Log("Stud: ratio %.4f, world fov %.4f -> Kx %.4f, Ky %.4f", ratio, fov, kx, ky);
}

extern void StudStub(void);

/* esi = record. Registers and flags are restored; the displaced `test` runs last, its flags feed the jne. */
__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    ".globl _StudStub\n"
    "_StudStub:\n"
    "    pushad\n"
    "    push esi\n"
    "    call _FixStudStart\n"
    "    add esp, 4\n"
    "    popad\n"
    "    test byte ptr [esi+0x90], 2\n"
    "    push 0x7E369F\n"
    "    ret\n"
    ".att_syntax\n");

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

static DWORD WINAPI Install(LPVOID unused)
{
    unsigned char jmp[7];
    int rel, i;
    (void)unused;

    /* SteamStub decrypts .text after the DLL is loaded: wait for the original bytes. */
    for (i = 0; i < 1200; i++) {
        if (!IsBadReadPtr((void *)SITE_STUD, 16) && !memcmp((void *)SITE_STUD, k_orig_stud, sizeof k_orig_stud))
            break;
        Sleep(50);
    }
    if (i == 1200) {
        Log("Expected code not found, not patching (not the Steam LEGOPirates.exe 1.1.0.0?)");
        return 0;
    }
    rel = (int)((uintptr_t)StudStub - (SITE_STUD + 5));
    jmp[0] = 0xE9;
    memcpy(jmp + 1, &rel, 4);
    jmp[5] = jmp[6] = 0x90;
    if (!Write(SITE_STUD, jmp, sizeof jmp)) {
        Log("VirtualProtect failed, not patched");
        return 0;
    }
    Log("Installed: flying stud fix");
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        char path[MAX_PATH];
        char *dot;

        DisableThreadLibraryCalls(inst);
        GetModuleFileNameA(inst, path, MAX_PATH);
        dot = strrchr(path, '.');
        if (dot) *dot = 0;
        strncat(path, ".log", MAX_PATH - strlen(path) - 1);
        g_log = fopen(path, "w");
        Log("PiratesTweaks 0.1");
        CloseHandle(CreateThread(NULL, 0, Install, NULL, 0, NULL));
    }
    return TRUE;
}
