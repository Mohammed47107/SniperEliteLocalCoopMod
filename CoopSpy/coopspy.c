/*
 * SniperElite.CoopSpy.asi  -  herramienta de investigacion (no es parte del mod final)
 * Registra como el juego fija el modo de partida, para estudiar el coop oculto.
 * Hooks (exe de Steam):
 *   0x60cbd0  copia completa de Snipe_Game_Mode (0x630 bytes) a 0x7e3318
 *   0x60d390  SetGameMode(datos, bloque_del_modo)
 *   0x60d340  SetGameModeType(modo)
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <tlhelp32.h>
#include <stdlib.h>
#include "scopegen.h"

static FILE *g_log;
static char g_dir[MAX_PATH];
static void logf_(const char *fmt, ...)
{
    va_list ap;
    if (!g_log) {
        char p[MAX_PATH];
        snprintf(p, sizeof p, "%sSniperElite.CoopSpy.log", g_dir);
        g_log = fopen(p, "w");
        if (!g_log) return;
    }
    va_start(ap, fmt); vfprintf(g_log, fmt, ap); va_end(ap);
    fputc('\n', g_log); fflush(g_log);
}

static void dump(const char *tag, const void *p, int n)
{
    const DWORD *d = (const DWORD *)p;
    char line[256];
    int i, k;
    if (!p || IsBadReadPtr(p, n * 4)) { logf_("  %s: (no legible)", tag); return; }
    for (i = 0; i < n; i += 8) {
        int len = snprintf(line, sizeof line, "  %s+%03x:", tag, i * 4);
        for (k = i; k < i + 8 && k < n; k++) len += snprintf(line + len, sizeof line - len, " %08lx", d[k]);
        logf_("%s", line);
    }
}

/* Detour simple: copia 'len' bytes de instrucciones completas al trampolin */
static void *detour(DWORD addr, void *hook, int len, const BYTE *expect)
{
    BYTE *src = (BYTE *)addr, *tr;
    DWORD old;
    if (IsBadReadPtr(src, len) || memcmp(src, expect, len)) { logf_("ERROR: bytes inesperados en %08lx, no se engancha", addr); return NULL; }
    tr = VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    memcpy(tr, src, len);
    tr[len] = 0xE9; *(DWORD *)(tr + len + 1) = (DWORD)(src + len) - (DWORD)(tr + len + 5);
    VirtualProtect(src, len, PAGE_EXECUTE_READWRITE, &old);
    src[0] = 0xE9; *(DWORD *)(src + 1) = (DWORD)hook - (DWORD)(src + 5);
    memset(src + 5, 0x90, len - 5);
    VirtualProtect(src, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), src, len);
    return tr;
}

/* Texturas de mira para pantalla dividida (mausermp/naganmp/springmp) no existen en PC:
 * se sustituyen por las de pantalla completa (mauserpc/naganpc/springpc). */
static char g_scopeCache[3][MAX_PATH];
static int scope_redirect(const char *in, char *out, int outsz)
{
    static const char *names[] = {"mausermp", "naganmp", "springmp"};
    int i;
    char low[MAX_PATH];
    const char *hit;
    if (!in) return 0;
    lstrcpynA(low, in, sizeof low);
    CharLowerA(low);
    for (i = 0; i < 3; i++) {
        hit = strstr(low, names[i]);
        if (hit) {
            int pos = (int)(hit - low) + (int)strlen(names[i]) - 2;   /* posicion de "mp" */
            if (g_scopeCache[i][0]) { lstrcpynA(out, g_scopeCache[i], outsz); return 1; }
            lstrcpynA(out, in, outsz);
            out[pos] = 'p'; out[pos + 1] = 'c';
            return 1;
        }
    }
    return 0;
}

typedef char (__cdecl *PFNENT)(const char *);
static PFNENT oLoadEnt;
static int g_forceCoop_fwd, g_forceMode_fwd;
static char g_redirect_fwd[64];
static int g_route_fwd;   /* 0 = via LAN (Deathmatch), 1 = via Single Player */

/* 0x440070: carga del archivo de entidades (<mapa>.ent) del servidor */
static char __cdecl hkLoadEnt(const char *name)
{
    char nn[MAX_PATH], sn[MAX_PATH];
    char r;
    logf_("[%lu] carga archivo: %s (modo actual %lu)", GetTickCount(), name ? name : "(null)", *(DWORD *)0x7e33b0);
    if (scope_redirect(name, sn, sizeof sn)) { logf_("[%lu] >>> mira: %s -> %s", GetTickCount(), name, sn); name = sn; }
    /* RUTA UN JUGADOR: al empezar a cargar una mision de campana en modo 1, pasar a modo coop */
    if (name && g_route_fwd == 1 && g_forceCoop_fwd && *(DWORD *)0x7e33b0 == 1 &&
        strstr(name, "nvironment") && (strstr(name, "level") || strstr(name, "Level"))) {
        *(DWORD *)0x7e33b0 = (DWORD)g_forceMode_fwd;   /* modo actual */
        *(DWORD *)0x7e39f8 = (DWORD)g_forceMode_fwd;   /* copia */
        logf_("[%lu] >>> EXPERIMENTO (ruta un jugador): modo 1 -> %d al cargar %s", GetTickCount(), g_forceMode_fwd, name);
    }
    if (name && g_route_fwd == 0 && g_redirect_fwd[0] && g_forceCoop_fwd && *(DWORD *)0x7e33b0 == (DWORD)g_forceMode_fwd) {
        const char *m = strstr(name, "mp_");
        if (!m) m = strstr(name, "MP_");
        const char *ext = m ? strrchr(m, '.') : NULL;
        if (m && ext) {   /* conservar la extension: mp_01a.pc -> level01a.pc, mp_01a.ent -> level01a.ent */
            snprintf(nn, sizeof nn, "%.*s%s%s", (int)(m - name), name, g_redirect_fwd, ext);
            logf_("[%lu] >>> EXPERIMENTO: archivo %s -> %s", GetTickCount(), name, nn);
            name = nn;
        }
    }
    r = oLoadEnt(name);
    if (name && strstr(name, "nvironment")) logf_("[%lu] carga resultado=%d", GetTickCount(), r);
    return r;
}

typedef void (__cdecl *PFN1)(void *);
typedef void (__cdecl *PFN2)(void *, void *);
typedef void (__cdecl *PFNI)(int);
static PFN1 oCopyAll; static PFN2 oSetMode; static PFNI oSetType;

static void __cdecl hkCopyAll(void *p)
{
    logf_("[%lu] CopiaCompleta(modo=%ld) llamada desde %p", GetTickCount(),
          p && !IsBadReadPtr(p, 0x9c) ? *(LONG *)((BYTE *)p + 0x98) : -1, __builtin_return_address(0));
    dump("datos", p, 48);
    oCopyAll(p);
}
static void __cdecl hkSetMode(void *p, void *blk)
{
    logf_("[%lu] SetGameMode(modo=%ld, bloque=%p) llamada desde %p", GetTickCount(),
          p && !IsBadReadPtr(p, 0x9c) ? *(LONG *)((BYTE *)p + 0x98) : -1, blk, __builtin_return_address(0));
    dump("datos", p, 40);
    dump("bloque", blk, 64);
    oSetMode(p, blk);
}
static void __cdecl hkSetType(int m)
{
    logf_("[%lu] SetGameModeType(%d) llamada desde %p", GetTickCount(), m, __builtin_return_address(0));
    oSetType(m);
}

/* Vigilante: revisa cada 50 ms las variables del modo y registra los cambios */
static int g_forceCoop = 1, g_forceMode = 2;

/* Vuelca las asignaciones de controles (54 entradas) del perfil de cada jugador local */
typedef void *(__cdecl *PFN_GETPROF)(DWORD);
static void dump_player_bindings(void)
{
    static const char *names[54] = {
        "?0","?1","?2","?3","Forwards","Backwards","StrafeL","StrafeR","Action","Inventory",
        "Posture","UseItem","PrevItem","NextItem","LockTarget","?15","Sniping","Binocular","Fire","Reload",
        "Map","?21","ZoomIn","ZoomOut","Walk","SpeedUp","SlowDown","?27","?28","?29",
        "?30","?31","?32","?33","?34","ActionLower","?36","TakeDrop","?38","EmptyLung",
        "?40","?41","MoveCamera","Chat","TeamChat","PrivChat","?46","Pistol","Rifle","MG",
        "Heavy","StickGren","FragGren","?53"};
    DWORD *h = *(DWORD **)0x7e2e58;
    int p, i;
    char line[600];
    if (!h || IsBadReadPtr(h, 8)) { logf_("sin handles de jugador"); return; }
    for (p = 0; p < 2; p++) {
        BYTE *prof = (BYTE *)((PFN_GETPROF)0x613000)(h[p]);
        DWORD *b;
        int len = 0;
        logf_("Jugador %d: handle=%08lx perfil=%p", p + 1, h[p], prof);
        if (!prof || IsBadReadPtr(prof + 0xd4c, 54 * 4)) continue;
        b = (DWORD *)(prof + 0xd4c);
        for (i = 0; i < 54; i++) {
            len += snprintf(line + len, sizeof line - len, " %s=%lx", names[i], b[i]);
            if (i % 9 == 8 || i == 53) { logf_("  J%d:%s", p + 1, line); len = 0; }
        }
    }
}
static char g_redirect[64];

static DWORD g_dumpAt;

/* ---- Puntos de ruptura de hardware: quien lee los controles de cada jugador ---- */
static volatile LONG g_bpHits;
static DWORD g_bpAddr[2];
static DWORD g_bpSeen[64]; static int g_bpSeenN;
static DWORD g_bpUntil;

static LONG CALLBACK bp_handler(EXCEPTION_POINTERS *e)
{
    if (e->ExceptionRecord->ExceptionCode == EXCEPTION_SINGLE_STEP) {
        DWORD dr6 = e->ContextRecord->Dr6, eip = (DWORD)e->ExceptionRecord->ExceptionAddress;
        int which = (dr6 & 1) ? 1 : (dr6 & 2) ? 2 : 0, i, known = 0;
        if (!which) return EXCEPTION_CONTINUE_SEARCH;
        for (i = 0; i < g_bpSeenN; i++) if (g_bpSeen[i] == (eip | (which << 30))) known = 1;
        if (!known && g_bpSeenN < 64) {
            g_bpSeen[g_bpSeenN++] = eip | (which << 30);
            logf_("[%lu] LECTURA de controles del J%d (Forwards) desde codigo %08lx", GetTickCount(), which, eip);
        }
        InterlockedIncrement(&g_bpHits);
        e->ContextRecord->Dr6 = 0;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static void set_hw_bp_all_threads(int enable)
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te;
    DWORD me = GetCurrentThreadId(), pid = GetCurrentProcessId();
    int n = 0;
    te.dwSize = sizeof te;
    if (snap == INVALID_HANDLE_VALUE) return;
    if (Thread32First(snap, &te)) do {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
        {
            HANDLE th = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
            CONTEXT c;
            if (!th) continue;
            SuspendThread(th);
            memset(&c, 0, sizeof c);
            c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(th, &c)) {
                if (enable) {
                    c.Dr0 = g_bpAddr[0]; c.Dr1 = g_bpAddr[1];
                    /* L0, L1; RW=11 (lectura/escritura), LEN=11 (4 bytes) */
                    c.Dr7 = 1 | 4 | (3u << 16) | (3u << 18) | (3u << 20) | (3u << 22);
                } else {
                    c.Dr0 = c.Dr1 = 0; c.Dr7 = 0;
                }
                if (SetThreadContext(th, &c)) n++;
            }
            ResumeThread(th);
            CloseHandle(th);
        }
    } while (Thread32Next(snap, &te));
    CloseHandle(snap);
    logf_("[%lu] puntos de ruptura %s en %d hilos (J1=%08lx J2=%08lx)", GetTickCount(),
          enable ? "ACTIVADOS" : "desactivados", n, g_bpAddr[0], g_bpAddr[1]);
}

static void start_binding_watch(void)
{
    DWORD *h = *(DWORD **)0x7e2e58;
    BYTE *p1, *p2;
    static int once;
    if (once || !h || IsBadReadPtr(h, 8)) return;
    once = 1;
    p1 = (BYTE *)((PFN_GETPROF)0x613000)(h[0]);
    p2 = (BYTE *)((PFN_GETPROF)0x613000)(h[1]);
    if (!p1 || !p2) return;
    g_bpAddr[0] = (DWORD)(p1 + 0xd4c + 4 * 4);   /* Forwards del J1 */
    g_bpAddr[1] = (DWORD)(p2 + 0xd4c + 4 * 4);   /* Forwards del J2 */
    AddVectoredExceptionHandler(1, bp_handler);
    set_hw_bp_all_threads(1);
    g_bpUntil = GetTickCount() + 30000;
}
static int g_j2joy = 1;

/* EXPERIMENTO: reasignar los controles del jugador 2 al joystick (distribucion de PS2).
 * Botones del joystick que entrega XInputPad (NativeJoystick=1): indice del motor 0x1c1 + n
 * n: 0 A, 1 B, 2 X, 3 Y, 4 LB, 5 RB, 6 Back, 7 Start, 8 L3, 9 R3, 10 LT, 11 RT,
 *    12 cruceta arriba, 13 abajo, 14 izquierda, 15 derecha
 * Ejes analogicos del motor: 3 = stick izq X, 4 = stick izq Y, 24/25 = stick der X/Y, 5/6 = sliders */
#define JB(n) (0x1c1 + (n))
static int g_j2Look[2] = {25, 24}, g_j2Move[2] = {4, 3};
static void remap_block_joystick(DWORD *b)
{
    int i;
    for (i = 0; i < 54; i++) b[i] = 0;
    b[0] = g_j2Look[0]; b[1] = g_j2Look[1];   /* camara (J1: 2/1 = raton Y/X) */
    b[2] = g_j2Move[0]; b[3] = g_j2Move[1];   /* movimiento analogico (ocultos) */
    b[8]  = JB(3);  b[35] = JB(3); /* Triangulo: accion / bajar arma */
    b[10] = JB(1);                 /* Circulo: postura */
    b[11] = JB(0);                 /* Cruz: usar objeto */
    b[37] = JB(2);  b[39] = JB(2); /* Cuadrado: tomar objetos / vaciar pulmon */
    b[14] = JB(4);                 /* L1: fijar objetivo */
    b[18] = JB(5);                 /* R1: disparar */
    b[17] = JB(10);                /* L2: prismaticos */
    b[16] = JB(11); b[36] = JB(11);/* R2: mira */
    b[19] = JB(9);                 /* R3: recargar */
    b[20] = JB(6);                 /* Select: mapa */
    b[21] = JB(7);                 /* Start: pausa (oculto, en J1 = Esc) */
    b[13] = JB(12); b[12] = JB(13);/* cruceta arriba/abajo: arma siguiente/anterior */
    b[22] = JB(12); b[23] = JB(13);/* y zoom +/- en la mira */
    b[40] = JB(14); b[41] = JB(15);/* cruceta izq/der: objetos (ocultos 40/41 = . y , en J1) */
    b[28] = JB(8);  b[53] = JB(8); /* ocultos con clic derecho en J1 (apuntar granada): L3, para no pisar los prismaticos */
}

/* 0x628940(jugador_local): devuelve el bloque de controles de ese jugador.
 * En PC siempre devuelve el mismo bloque global (0x818bf0). Para el J2 devolvemos uno propio. */
typedef DWORD *(__cdecl *PFN_GETCTRL)(int);
static PFN_GETCTRL oGetCtrl;
static DWORD g_p2Block[64];
static DWORD *__cdecl hkGetCtrl(int idx)
{
    DWORD *r = oGetCtrl(idx);
    logf_("[%lu] bloque de controles pedido para jugador local %d -> %p", GetTickCount(), idx, r);
    if (idx == 1 && g_j2joy && r) {
        memcpy(g_p2Block, r, 54 * 4);
        remap_block_joystick(g_p2Block);
        logf_(">>> EXPERIMENTO: el J2 recibe su propio bloque de controles (joystick) %p", g_p2Block);
        return g_p2Block;
    }
    return r;
}

static DWORD WINAPI watcher(LPVOID arg)
{
    struct { const char *name; DWORD addr; int idx; } v[] = {
        {"modo_actual(0x7e33b0)",        0x7e33b0, 0},
        {"modo_copia(0x7e3960+98)",      0x7e39f8, 0},
        {"modo_guardado(0x7ad430+98)",   0x7ad4c8, 0},
        {"opciones_servidor.modo",       0x7c39f0, 1},
        {"opciones_servidor.flag_ed",    0x7c39ed, 2},
        {"opciones_servidor.flag_ee",    0x7c39ee, 2},
        {"opciones_servidor.flag_4fd0",  0x7c4fd0, 2},
        {"indice_opciones(0x7b84a0)",    0x7b84a0, 0},
        {"juego_en_red?(0x818a00)",      0x818a00, 0},
    };
    DWORD last[16];
    int i, n = sizeof v / sizeof v[0], first = 1;
    (void)arg;
    for (;;) {
        DWORD base = 0;
        if (!IsBadReadPtr((void *)0x7b84a0, 4)) base = *(DWORD *)0x7b84a0 * 0x167c;
        for (i = 0; i < n; i++) {
            DWORD a = v[i].addr + (v[i].idx ? base : 0), val;
            if (IsBadReadPtr((void *)a, 4)) continue;
            val = v[i].idx == 2 ? *(BYTE *)a : *(DWORD *)a;
            if (first || val != last[i]) logf_("[%lu] %s = %lu (0x%lx)", GetTickCount(), v[i].name, val, val);
            /* EXPERIMENTO: al pulsar Start Game en LAN con Deathmatch, cambiar el modo a coop */
            if (g_forceCoop && i == 3 && val == 8) {
                BYTE lan = *(BYTE *)(0x7c39ee + base);
                if (lan) {   /* modo Deathmatch + LAN activo, en cualquier orden */
                    *(DWORD *)a = (DWORD)g_forceMode;
                    val = (DWORD)g_forceMode;
                    logf_("[%lu] >>> EXPERIMENTO: modo de servidor 8 -> %d", GetTickCount(), g_forceMode);
                }
            }
            if (i == 0 && val == 2 && last[i] != 2) g_dumpAt = GetTickCount() + 4000;
            last[i] = val;
        }
        first = 0;
        if (g_dumpAt && GetTickCount() > g_dumpAt) {
            g_dumpAt = 0;
            dump_player_bindings();

            /* start_binding_watch(); (desactivado: ya sabemos quien lee los controles) */
        }
        if (g_bpUntil && GetTickCount() > g_bpUntil) {
            g_bpUntil = 0;
            set_hw_bp_all_threads(0);
            logf_("vigilancia de controles terminada: %ld lecturas, %d sitios distintos", g_bpHits, g_bpSeenN);
        }
        Sleep(50);
    }
    return 0;
}

typedef HANDLE (WINAPI *PFN_CF)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static PFN_CF oCreateFileA;
static HANDLE WINAPI hkCreateFileA(LPCSTR n, DWORD a, DWORD sh, LPSECURITY_ATTRIBUTES sa, DWORD cd, DWORD fl, HANDLE t)
{
    char sn[MAX_PATH];
    if (n && (strstr(n, "HUD") || strstr(n, "hud"))) logf_("[%lu] abre HUD: %s", GetTickCount(), n);
    if (scope_redirect(n, sn, sizeof sn)) { logf_("[%lu] >>> mira (archivo): %s -> %s", GetTickCount(), n, sn); n = sn; }
    /* EXPERIMENTO: en modo coop, cambiar el mapa multijugador por la mision de campana */
    if (n && g_redirect[0] && g_forceCoop && *(DWORD *)0x7e33b0 == (DWORD)g_forceMode) {
        const char *m = strstr(n, "mp_");
        const char *ext;
        if (!m) m = strstr(n, "MP_");
        ext = m ? strrchr(m, '.') : NULL;
        /* .pc = geometria/recursos del nivel, .ent = entidades (enemigos, objetivos, puntos de inicio) */
        if (ext && (!_stricmp(ext, ".pc") || !_stricmp(ext, ".ent"))) {
            char nn[MAX_PATH];
            snprintf(nn, sizeof nn, "%.*s%s%s", (int)(m - n), n, g_redirect, ext);
            logf_("[%lu] >>> EXPERIMENTO: %s -> %s", GetTickCount(), n, nn);
            return oCreateFileA(nn, a, sh, sa, cd, fl, t);
        }
    }
    if (n && (strstr(n, "nvironment") || strstr(n, "NVIRONMENT") || strstr(n, ".ent") || strstr(n, ".pc") || strstr(n, "Chars")))
        logf_("[%lu] abre archivo: %s", GetTickCount(), n);
    return oCreateFileA(n, a, sh, sa, cd, fl, t);
}

static void hook_iat_createfile(void)
{
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_IMPORT_DESCRIPTOR *imp = (IMAGE_IMPORT_DESCRIPTOR *)(base + nt->OptionalHeader.DataDirectory[1].VirtualAddress);
    for (; imp->Name; imp++) {
        IMAGE_THUNK_DATA *nm, *ad;
        if (_stricmp((char *)(base + imp->Name), "kernel32.dll")) continue;
        nm = (IMAGE_THUNK_DATA *)(base + imp->OriginalFirstThunk);
        ad = (IMAGE_THUNK_DATA *)(base + imp->FirstThunk);
        for (; nm->u1.AddressOfData; nm++, ad++) {
            if (IMAGE_SNAP_BY_ORDINAL(nm->u1.Ordinal)) continue;
            if (!strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(base + nm->u1.AddressOfData))->Name, "CreateFileA")) {
                DWORD old;
                oCreateFileA = (PFN_CF)ad->u1.Function;
                VirtualProtect(&ad->u1.Function, 4, PAGE_READWRITE, &old);
                ad->u1.Function = (DWORD)hkCreateFileA;
                VirtualProtect(&ad->u1.Function, 4, old, &old);
                logf_("Hook CreateFileA instalado");
                return;
            }
        }
    }
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r)
{
    static const BYTE e1[] = {0x56,0x8b,0x74,0x24,0x08};
    static const BYTE e2[] = {0x8b,0x44,0x24,0x04,0x56};
    static const BYTE e3[] = {0x8b,0x44,0x24,0x04,0xa3,0xb0,0x33,0x7e,0x00};
    (void)r;
    if (reason == DLL_PROCESS_ATTACH) {
        char *s;
        DisableThreadLibraryCalls(h);
        GetModuleFileNameA(h, g_dir, sizeof g_dir);
        if ((s = strrchr(g_dir, 92))) s[1] = 0;
        logf_("CoopSpy v0.14 cargado");
        oCopyAll = (PFN1)detour(0x60cbd0, hkCopyAll, 5, e1);
        oSetMode = (PFN2)detour(0x60d390, hkSetMode, 5, e2);
        oSetType = (PFNI)detour(0x60d340, hkSetType, 9, e3);
        logf_("Hooks: copia=%p setmode=%p settype=%p", oCopyAll, oSetMode, oSetType);
        {
            char ini[MAX_PATH];
            snprintf(ini, sizeof ini, "%sSniperElite.CoopSpy.ini", g_dir);
            g_forceCoop = GetPrivateProfileIntA("Experimento", "ForzarCoop", 1, ini);
            g_forceMode = GetPrivateProfileIntA("Experimento", "Modo", 2, ini);
            GetPrivateProfileStringA("Experimento", "Nivel", "level01a", g_redirect, sizeof g_redirect, ini);
            { char *c = strchr(g_redirect, ';'); if (c) *c = 0; c = g_redirect + strlen(g_redirect); while (c > g_redirect && c[-1] == ' ') *--c = 0; }
            logf_("Experimento ForzarCoop=%d Modo=%d Nivel=%s", g_forceCoop, g_forceMode, g_redirect);
        }
        g_forceCoop_fwd = g_forceCoop; g_forceMode_fwd = g_forceMode;
        {
            char ini[MAX_PATH];
            snprintf(ini, sizeof ini, "%sSniperElite.CoopSpy.ini", g_dir);
            g_route_fwd = GetPrivateProfileIntA("Experimento", "Ruta", 1, ini);
            g_j2joy = GetPrivateProfileIntA("Experimento", "J2Joystick", 1, ini);
            g_j2Look[0] = GetPrivateProfileIntA("Experimento", "J2CamaraY", 25, ini);
            g_j2Look[1] = GetPrivateProfileIntA("Experimento", "J2CamaraX", 24, ini);
            g_j2Move[0] = GetPrivateProfileIntA("Experimento", "J2MoverY", 4, ini);
            g_j2Move[1] = GetPrivateProfileIntA("Experimento", "J2MoverX", 3, ini);
            logf_("Ruta=%d (%s)", g_route_fwd, g_route_fwd ? "un jugador" : "LAN Deathmatch");
            if (g_route_fwd == 1) g_forceCoop = 0;   /* desactiva el truco de la LAN */
        }
        lstrcpynA(g_redirect_fwd, g_redirect, sizeof g_redirect_fwd);
        {
            static const BYTE e4[] = {0x8b,0x15,0x40,0x70,0x75,0x00};
            static const BYTE e5[] = {0x8a,0x0d,0xc8,0x8c,0x81,0x00};
            oLoadEnt = (PFNENT)detour(0x440070, hkLoadEnt, 6, e4);
            oGetCtrl = (PFN_GETCTRL)detour(0x628940, hkGetCtrl, 6, e5);
            logf_("Hook bloque de controles: %p", oGetCtrl);
            logf_("Hook carga de entidades: %p", oLoadEnt);
        }
        /* Generar miras de pantalla dividida a partir de las de pantalla completa del usuario */
        {
            static const char *nm[3] = {"mauser", "nagan", "spring"};
            char ini[MAX_PATH], game[MAX_PATH], cache[MAX_PATH], src[MAX_PATH], val[32], *sl;
            float sq, zm;
            int k, atlas;
            snprintf(ini, sizeof ini, "%sSniperElite.CoopSpy.ini", g_dir);
            GetPrivateProfileStringA("Experimento", "MiraEstrechar", "0.51", val, sizeof val, ini);
            sq = (float)atof(val);
            GetPrivateProfileStringA("Experimento", "MiraZoom", "1.6", val, sizeof val, ini);
            zm = (float)atof(val);
            if (zm < 0.5f || zm > 4.0f) zm = 1.0f;
            atlas = GetPrivateProfileIntA("Experimento", "MiraFilasAtlas", 128, ini);
            if (sq > 0.05f && sq < 1.0f) {
                lstrcpynA(game, g_dir, sizeof game);
                game[strlen(game) - 1] = 0;
                if ((sl = strrchr(game, 92))) sl[1] = 0;
                snprintf(cache, sizeof cache, "%sCoopCache", g_dir);
                CreateDirectoryA(cache, NULL);
                for (k = 0; k < 3; k++) {
                    snprintf(src, sizeof src, "%sGraphics\\HUD\\%spc.dds", game, nm[k]);
                    snprintf(g_scopeCache[k], MAX_PATH, "%s\\%smp_%d.dds", cache, nm[k], (int)(sq * 1000 + 0.5f) * 100000 + (int)(zm * 100 + 0.5f) * 1000 + atlas);
                    if (!make_squeezed_scope(src, g_scopeCache[k], sq, atlas, zm)) { logf_("mira %s: no se pudo generar", nm[k]); g_scopeCache[k][0] = 0; }
                    else logf_("mira %s lista: %s", nm[k], g_scopeCache[k]);
                }
            }
        }
        hook_iat_createfile();
        CreateThread(NULL, 0, watcher, NULL, 0, NULL);
    }
    return TRUE;
}
