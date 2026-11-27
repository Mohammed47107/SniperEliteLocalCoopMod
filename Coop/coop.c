/*
 * SniperElite.Coop.asi  -  Coop local en pantalla dividida para Sniper Elite (2005, PC Steam)
 *
 * Reactiva el modo cooperativo de consola que sigue dentro del ejecutable de PC:
 *   1. Al cargar una mision desde "Single Player Game", pasa el modo de partida de 1 a 2
 *      (2 = coop en pantalla dividida). El juego crea a los dos jugadores por si solo.
 *   2. Da al jugador 2 su propio bloque de controles apuntando al joystick nativo
 *      (que XInputPad alimenta con el mando). El jugador 1 sigue con teclado y raton.
 *   3. Genera, a partir de los archivos del propio usuario, las texturas de mira de
 *      pantalla dividida que la version de PC no incluye (mausermp/naganmp/springmp).
 *
 * No se distribuye ningun archivo del juego. Solo funciona con el SniperElite.exe de Steam:
 * antes de tocar nada se comprueban los bytes de cada funcion.
 *
 * Compilar (MinGW 32 bits):  gcc -O2 -shared -s -o SniperElite.Coop.asi coop.c -static-libgcc
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "scopegen.h"

#define COOP_VERSION "1.1.3"

/* ---- Direcciones del exe de Steam ---- */
#define ADDR_MODE_CURRENT   0x7e33b0   /* modo de partida actual (1 = un jugador, 2 = coop) */
#define ADDR_MODE_COPY      0x7e39f8   /* copia del modo (0x7e3960 + 0x98) */
#define ADDR_FILE_LOADER    0x440070   /* cargador general de archivos: char f(const char *nombre) */
#define ADDR_GET_CONTROLS   0x628940   /* bloque de controles del jugador local N: DWORD *f(int N) */
#define NUM_SLOTS           54

/* ---- Configuracion ---- */
static char g_dir[MAX_PATH], g_ini[MAX_PATH];
static int  g_enabled = 1, g_toggleKey = VK_F9, g_log = 0;
static int  g_p2Pad = 1;
static int  g_autoAim = 1;      /* 0 = PC, 1 = Lock Target fuerza fijado, 2 = siempre */
static float g_scopeRatio = 0.51f, g_scopeZoom = 1.6f;
static int  g_scopeAtlas = 128;
static int  g_axis[4] = {25, 24, 4, 3};   /* camara Y, camara X, mover Y, mover X (indices del motor) */

static FILE *g_logf;
static void logf_(const char *fmt, ...)
{
    va_list ap;
    if (!g_log) return;
    if (!g_logf) {
        char p[MAX_PATH];
        snprintf(p, sizeof p, "%sSniperElite.Coop.log", g_dir);
        g_logf = fopen(p, "w");
        if (!g_logf) return;
    }
    va_start(ap, fmt); vfprintf(g_logf, fmt, ap); va_end(ap);
    fputc('\n', g_logf); fflush(g_logf);
}

static char *strip_val(char *v)
{
    char *c = strchr(v, ';'), *e;
    if (c) *c = 0;
    e = v + strlen(v);
    while (e > v && (e[-1] == ' ' || e[-1] == '\t')) *--e = 0;
    while (*v == ' ' || *v == '\t') v++;
    return v;
}

static void ini_str(const char *sec, const char *key, const char *def, char *out, int n)
{
    char tmp[128];
    GetPrivateProfileStringA(sec, key, def, tmp, sizeof tmp, g_ini);
    lstrcpynA(out, strip_val(tmp), n);
}

static float ini_float(const char *sec, const char *key, float def)
{
    char d[32], v[64];
    snprintf(d, sizeof d, "%g", def);
    ini_str(sec, key, d, v, sizeof v);
    return (float)atof(v);
}

/* ---- Botones del joystick nativo (indice del motor = 0x1c1 + n, ver XInputPad) ---- */
static const char *g_btnNames[] = {
    "A", "B", "X", "Y", "LB", "RB", "Back", "Start", "L3", "R3", "LT", "RT",
    "Arriba", "Abajo", "Izquierda", "Derecha", NULL
};
static DWORD parse_button(const char *s)
{
    int i;
    for (i = 0; g_btnNames[i]; i++) if (!_stricmp(s, g_btnNames[i])) return 0x1c1 + i;
    return 0;   /* "Ninguno" o desconocido */
}

/* Acciones del jugador 2: nombre en el .ini, posiciones del bloque de controles, boton por defecto
 * (distribucion de PS2). Las posiciones se averiguaron con el menu "Redefine Controls". */
typedef struct { const char *key; int slots[3]; const char *def; const char *desc; } P2Action;
static const P2Action g_p2Actions[] = {
    {"Disparar",        {18, -1, -1}, "RB",        "R1: disparar"},
    {"Mira",            {16, 36, -1}, "RT",        "R2: mira de francotirador"},
    {"Prismaticos",     {17, -1, -1}, "LT",        "L2: prismaticos"},
    {"FijarObjetivo",   {14, -1, -1}, "LB",        "L1: fijar objetivo"},
    {"Accion",          { 8, 35, -1}, "Y",         "Triangulo: accion / bajar arma"},
    {"Postura",         {10, -1, -1}, "B",         "Circulo: cambio de postura"},
    {"UsarObjeto",      {11, -1, -1}, "A",         "Cruz: usar objeto"},
    {"TomarObjeto",     {37, -1, -1}, "X",         "Cuadrado: tomar / soltar objeto"},
    {"VaciarPulmon",    {39, -1, -1}, "X",         "Cuadrado: vaciar pulmon"},
    {"Recargar",        {19, -1, -1}, "R3",        "R3: recargar"},
    {"ApuntarGranada",  {28, 53, -1}, "L3",        "L3: apuntar granada"},
    {"Mapa",            {20, -1, -1}, "Back",      "Select: mapa / informe"},
    {"Pausa",           {21, -1, -1}, "Start",     "Start: pausa"},
    {"ArmaSiguiente",   {13, -1, -1}, "Arriba",    "cruceta arriba: arma siguiente"},
    {"ArmaAnterior",    {12, -1, -1}, "Abajo",     "cruceta abajo: arma anterior"},
    {"ZoomMas",         {22, -1, -1}, "Arriba",    "cruceta arriba en la mira: zoom +"},
    {"ZoomMenos",       {23, -1, -1}, "Abajo",     "cruceta abajo en la mira: zoom -"},
    {"Inventario",      { 9, -1, -1}, "Izquierda", "abre el inventario (lo usa la macro de cruceta izq/der de XInputPad)"},
    {"MenuObjetoAnterior",  {40, -1, -1}, "Abajo",  "dentro del inventario: objeto anterior (macro)"},
    {"MenuObjetoSiguiente", {41, -1, -1}, "Arriba", "dentro del inventario: objeto siguiente (macro)"},
    {NULL, {0}, NULL, NULL}
};
static DWORD g_p2Buttons[32];

static void write_default_ini(void)
{
    FILE *f = fopen(g_ini, "w");
    int i;
    if (!f) return;
    fprintf(f,
        "; Sniper Elite - Coop local en pantalla dividida (SniperElite.Coop.asi v" COOP_VERSION ")\n"
        "; Uso: con el coop activado, cualquier mision que empieces o cargues desde\n"
        ";      \"Single Player Game\" se juega en pantalla dividida para dos jugadores.\n"
        ";      Jugador 1 = teclado y raton (tus controles normales). Jugador 2 = mando.\n\n"
        "[Coop]\n"
        "Activado=1          ; 1 = las misiones se juegan en coop, 0 = un jugador normal\n"
        "TeclaAlternar=F9    ; tecla para activar/desactivar el coop desde el menu (se aplica en la siguiente mision)\n"
        "Log=0               ; 1 = escribir SniperElite.Coop.log para diagnosticar problemas\n\n"
        "[Jugador2]\n"
        "ControlesMando=1    ; 1 = el jugador 2 usa el mando (0 = comparte los controles del jugador 1)\n"
        "; Botones: A B X Y LB RB LT RT L3 R3 Back Start Arriba Abajo Izquierda Derecha Ninguno\n");
    for (i = 0; g_p2Actions[i].key; i++)
        fprintf(f, "%s=%s%*s; %s\n", g_p2Actions[i].key, g_p2Actions[i].def,
                (int)(14 - strlen(g_p2Actions[i].key) - strlen(g_p2Actions[i].def)) > 0 ?
                (int)(14 - strlen(g_p2Actions[i].key) - strlen(g_p2Actions[i].def)) : 1, "", g_p2Actions[i].desc);
    fprintf(f,
        "\n[Autoapuntado]\n"
        "Modo=1              ; 0 = como en PC (sin fijar), 1 = Lock Target (Q / L1) fija el objetivo, 2 = autoapuntado siempre activo\n"
        "\n[Miras]\n"
        "; Miras de pantalla dividida, generadas desde tus archivos en scripts\\CoopCache\n"
        "Zoom=1.6            ; tamano del visor (mas alto = mas grande, como en PS2)\n"
        "Proporcion=0.51     ; si el visor se ve mas alto que ancho, subelo; si se ve mas ancho, bajalo\n"
        "FilasAtlas=128      ; no tocar\n\n"
        "[Avanzado]\n"
        "; Ejes analogicos del joystick para el jugador 2 (indices del motor)\n"
        "CamaraY=25\nCamaraX=24\nMoverY=4\nMoverX=3\n");
    fclose(f);
}

static int parse_vk(const char *s)
{
    if ((s[0] == 'F' || s[0] == 'f') && atoi(s + 1) >= 1 && atoi(s + 1) <= 12) return VK_F1 + atoi(s + 1) - 1;
    if (!_stricmp(s, "Ninguna") || !*s) return 0;
    if (strlen(s) == 1) return (unsigned char)toupper((unsigned char)s[0]);
    return VK_F9;
}

static void load_config(void)
{
    char v[64];
    int i;
    snprintf(g_ini, sizeof g_ini, "%sSniperElite.Coop.ini", g_dir);
    if (GetFileAttributesA(g_ini) == INVALID_FILE_ATTRIBUTES) write_default_ini();
    g_enabled = GetPrivateProfileIntA("Coop", "Activado", 1, g_ini);
    g_log     = GetPrivateProfileIntA("Coop", "Log", 0, g_ini);
    ini_str("Coop", "TeclaAlternar", "F9", v, sizeof v);
    g_toggleKey = parse_vk(v);
    g_p2Pad   = GetPrivateProfileIntA("Jugador2", "ControlesMando", 1, g_ini);
    g_autoAim = GetPrivateProfileIntA("Autoapuntado", "Modo", 1, g_ini);
    for (i = 0; g_p2Actions[i].key; i++) {
        ini_str("Jugador2", g_p2Actions[i].key, g_p2Actions[i].def, v, sizeof v);
        g_p2Buttons[i] = parse_button(v);
    }
    g_scopeZoom  = ini_float("Miras", "Zoom", 1.6f);
    g_scopeRatio = ini_float("Miras", "Proporcion", 0.51f);
    g_scopeAtlas = GetPrivateProfileIntA("Miras", "FilasAtlas", 128, g_ini);
    g_axis[0] = GetPrivateProfileIntA("Avanzado", "CamaraY", 25, g_ini);
    g_axis[1] = GetPrivateProfileIntA("Avanzado", "CamaraX", 24, g_ini);
    g_axis[2] = GetPrivateProfileIntA("Avanzado", "MoverY", 4, g_ini);
    g_axis[3] = GetPrivateProfileIntA("Avanzado", "MoverX", 3, g_ini);
    if (g_scopeZoom < 0.5f || g_scopeZoom > 4.0f) g_scopeZoom = 1.6f;
    if (g_scopeRatio < 0.1f || g_scopeRatio > 2.0f) g_scopeRatio = 0.51f;
}

/* ---- Enganche de funciones (detour con comprobacion de bytes) ---- */
static void *detour(DWORD addr, void *hook, int len, const BYTE *expect)
{
    BYTE *src = (BYTE *)addr, *tr;
    DWORD old;
    if (IsBadReadPtr(src, len) || memcmp(src, expect, len)) { logf_("ERROR: bytes inesperados en %08lx (otra version del exe?)", addr); return NULL; }
    tr = VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) return NULL;
    memcpy(tr, src, len);
    tr[len] = 0xE9; *(DWORD *)(tr + len + 1) = (DWORD)(src + len) - (DWORD)(tr + len + 5);
    VirtualProtect(src, len, PAGE_EXECUTE_READWRITE, &old);
    src[0] = 0xE9; *(DWORD *)(src + 1) = (DWORD)hook - (DWORD)(src + 5);
    memset(src + 5, 0x90, len - 5);
    VirtualProtect(src, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), src, len);
    return tr;
}

/* ---- Miras de pantalla dividida ---- */
static char g_scopeCache[3][MAX_PATH];

static void build_scopes(void)
{
    static const char *nm[3] = {"mauser", "nagan", "spring"};
    char game[MAX_PATH], cache[MAX_PATH], src[MAX_PATH], *sl;
    int k;
    lstrcpynA(game, g_dir, sizeof game);           /* ...\scripts\  ->  carpeta del juego */
    game[strlen(game) - 1] = 0;
    if ((sl = strrchr(game, '\\'))) sl[1] = 0;
    snprintf(cache, sizeof cache, "%sCoopCache", g_dir);
    CreateDirectoryA(cache, NULL);
    for (k = 0; k < 3; k++) {
        snprintf(src, sizeof src, "%sGraphics\\HUD\\%spc.dds", game, nm[k]);
        snprintf(g_scopeCache[k], MAX_PATH, "%s\\%smp_%d_%d_%d.dds", cache, nm[k],
                 (int)(g_scopeRatio * 1000 + 0.5f), (int)(g_scopeZoom * 100 + 0.5f), g_scopeAtlas);
        if (make_squeezed_scope(src, g_scopeCache[k], g_scopeRatio, g_scopeAtlas, g_scopeZoom))
            logf_("mira %s: %s", nm[k], g_scopeCache[k]);
        else { logf_("mira %s: no se pudo generar", nm[k]); g_scopeCache[k][0] = 0; }
    }
}

/* El juego pide xxxmp (mira de pantalla dividida, inexistente en PC): devolver la generada,
 * o si no se pudo generar, la de pantalla completa xxxpc. */
static int scope_redirect(const char *in, char *out, int outsz)
{
    static const char *names[3] = {"mausermp", "naganmp", "springmp"};
    char low[MAX_PATH];
    const char *hit;
    int i;
    if (!in) return 0;
    lstrcpynA(low, in, sizeof low);
    CharLowerA(low);
    for (i = 0; i < 3; i++) {
        if (!(hit = strstr(low, names[i]))) continue;
        if (g_scopeCache[i][0]) { lstrcpynA(out, g_scopeCache[i], outsz); return 1; }
        lstrcpynA(out, in, outsz);
        i = (int)(hit - low) + (int)strlen(names[i]) - 2;
        out[i] = 'p'; out[i + 1] = 'c';
        return 1;
    }
    return 0;
}

/* ---- Cargador de archivos: activar el coop y redirigir miras ---- */
typedef char (__cdecl *PFN_LOAD)(const char *);
static PFN_LOAD oLoad;
static volatile int g_enabledNow;

static char __cdecl hkLoad(const char *name)
{
    char alt[MAX_PATH];
    if (name) {
        int isLevel = strstr(name, "nvironment") && (strstr(name, "level") || strstr(name, "Level"));
        int isMenu  = strstr(name, "nvironment") && (strstr(name, "frontend") || strstr(name, "FrontEnd"));
        DWORD *mode = (DWORD *)ADDR_MODE_CURRENT, *copy = (DWORD *)ADDR_MODE_COPY;
        if (isLevel && g_enabledNow && *mode == 1) {
            *mode = 2; *copy = 2;
            logf_("coop activado al cargar %s", name);
        } else if (isLevel && !g_enabledNow && *mode == 2) {
            *mode = 1; *copy = 1;
            logf_("coop desactivado: %s en un jugador", name);
        } else if (isMenu && *mode == 2) {
            *mode = 1; *copy = 1;   /* volver al menu: restaurar un jugador */
            logf_("vuelta al menu: modo un jugador");
        }
        if (scope_redirect(name, alt, sizeof alt)) { logf_("mira: %s -> %s", name, alt); name = alt; }
    }
    return oLoad(name);
}

/* ---- Controles del jugador 2 ---- */
typedef DWORD *(__cdecl *PFN_GETCTRL)(int);
static PFN_GETCTRL oGetCtrl;
static DWORD g_p2Block[64];

static DWORD *__cdecl hkGetCtrl(int idx)
{
    DWORD *r = oGetCtrl(idx);
    int i, k;
    if (idx != 1 || !r || !g_p2Pad || *(DWORD *)ADDR_MODE_CURRENT != 2) return r;
    for (i = 0; i < NUM_SLOTS; i++) g_p2Block[i] = 0;   /* nada de teclado/raton para el J2 */
    g_p2Block[0] = g_axis[0]; g_p2Block[1] = g_axis[1];
    g_p2Block[2] = g_axis[2]; g_p2Block[3] = g_axis[3];
    for (i = 0; g_p2Actions[i].key; i++)
        for (k = 0; k < 3 && g_p2Actions[i].slots[k] >= 0; k++)
            g_p2Block[g_p2Actions[i].slots[k]] = g_p2Buttons[i];
    logf_("jugador 2: controles de mando asignados");
    return g_p2Block;
}

/* ---- Autoapuntado de consola ----
 * 0x570aa0 (thiscall, arg = orden del jugador): aplica la orden de cada frame.
 * Bits de cmd+0x0c: 0x08 = fijar objetivo (mantener), 0x20 = cambiar objetivo,
 * 0x4000 = modo autoapuntado (pone el sistema en modo 1, el unico en que "fijar" funciona).
 * En PC nunca se envia 0x4000, asi que "Lock Target" (Q / L1) no hacia nada. */
/* Que jugador local (0/1) controla esta entidad: se busca un puntero a ella dentro de los
 * objetos de jugador local (array en 0x7adb10, n en 0x7adb14, 0x2a4 bytes cada uno). -1 = desconocido */
static int player_of_entity(void *ent)
{
    static void *cacheEnt[4]; static int cacheIdx[4]; static int n;
    DWORD **arr = *(DWORD ***)0x7adb10;
    int cnt = *(int *)0x7adb14, i, j;
    for (i = 0; i < n; i++) if (cacheEnt[i] == ent) return cacheIdx[i];
    if (!arr || cnt <= 0 || cnt > 4 || IsBadReadPtr(arr, cnt * 4)) return -1;
    if (g_log && n < 4 && !IsBadReadPtr(ent, 0x300)) {   /* diagnostico: valores compartidos */
        static void *logged[8]; static int nl; int q, seen = 0;
        for (q = 0; q < nl; q++) if (logged[q] == ent) seen = 1;
        if (!seen && nl < 8) {
            logged[nl++] = ent;
            for (i = 0; i < cnt; i++) {
                DWORD *obj = arr[i]; int e;
                if (!obj || IsBadReadPtr(obj, 0x2a4)) continue;
                for (j = 0; j < 0x2a4 / 4; j++) {
                    DWORD v = obj[j];
                    if (v < 0x100 || v == 0xffffffff) continue;
                    for (e = 0; e < 0x300 / 4; e++)
                        if (((DWORD *)ent)[e] == v)
                            logf_("  enlace? entidad %p +0x%x == local%d +0x%x = %08lx", ent, e * 4, i, j * 4, v);
                }
            }
        }
    }
    for (i = 0; i < cnt; i++) {
        DWORD *obj = arr[i];
        if (!obj || IsBadReadPtr(obj, 0x2a4)) continue;
        for (j = 0; j < 0x2a4 / 4; j++) if (obj[j] == (DWORD)ent) {
            logf_("entidad %p = jugador local %d (offset 0x%x)", ent, i, j * 4);
            if (n < 4) { cacheEnt[n] = ent; cacheIdx[n] = i; n++; }
            return i;
        }
    }
    return -1;
}

typedef void (__fastcall *PFN_APPLYCMD)(void *self, void *unused, BYTE *cmd);
static PFN_APPLYCMD oApplyCmd;

static void __fastcall hkApplyCmd(void *self, void *unused, BYTE *cmd)
{
    if (cmd && !IsBadWritePtr(cmd + 0x0c, 4)) {
        DWORD *flags = (DWORD *)(cmd + 0x0c);
        int k = player_of_entity(self);
        static DWORD lastFlags[3];
        if (g_log && *flags != lastFlags[k + 1]) {
            logf_("orden J%d (%p): flags %08lx  cmd: %08lx %08lx %08lx %08lx %08lx", k + 1, self, *flags,
                  ((DWORD *)cmd)[0], ((DWORD *)cmd)[1], ((DWORD *)cmd)[2], ((DWORD *)cmd)[4], ((DWORD *)cmd)[5]);
            lastFlags[k + 1] = *flags;
        }
        if (g_autoAim == 1 && (*flags & 0x08)) *flags |= 0x4000;   /* L1/Q: forzar fijado */
        else if (g_autoAim == 2) *flags |= 0x4000;                 /* siempre en modo autoapuntado */
    }
    oApplyCmd(self, unused, cmd);
}

/* ---- CreateFileA del exe: algunas texturas se abren directamente ---- */
typedef HANDLE (WINAPI *PFN_CF)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static PFN_CF oCreateFileA;
static HANDLE WINAPI hkCreateFileA(LPCSTR n, DWORD a, DWORD sh, LPSECURITY_ATTRIBUTES sa, DWORD cd, DWORD fl, HANDLE t)
{
    char alt[MAX_PATH];
    if (scope_redirect(n, alt, sizeof alt)) { logf_("mira (archivo): %s -> %s", n, alt); n = alt; }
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
            DWORD old;
            if (IMAGE_SNAP_BY_ORDINAL(nm->u1.Ordinal)) continue;
            if (strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(base + nm->u1.AddressOfData))->Name, "CreateFileA")) continue;
            oCreateFileA = (PFN_CF)ad->u1.Function;
            VirtualProtect(&ad->u1.Function, 4, PAGE_READWRITE, &old);
            ad->u1.Function = (DWORD)hkCreateFileA;
            VirtualProtect(&ad->u1.Function, 4, old, &old);
            return;
        }
    }
}

/* ---- Tecla para activar/desactivar el coop ---- */
static DWORD WINAPI key_thread(LPVOID p)
{
    int was = 0;
    (void)p;
    for (;;) {
        DWORD pid = 0;
        HWND fg = GetForegroundWindow();
        int down = g_toggleKey && (GetAsyncKeyState(g_toggleKey) & 0x8000);
        if (fg) GetWindowThreadProcessId(fg, &pid);
        if (down && !was && pid == GetCurrentProcessId()) {
            g_enabledNow = !g_enabledNow;
            MessageBeep(g_enabledNow ? MB_OK : MB_ICONHAND);   /* sonido distinto para activar / desactivar */
            logf_("coop %s con la tecla (se aplica en la siguiente mision)", g_enabledNow ? "ACTIVADO" : "DESACTIVADO");
        }
        was = down;
        Sleep(30);
    }
    return 0;
}

/* Para otros plugins (XInputPad): 1 si la partida actual es coop */
__declspec(dllexport) int CoopIsActive(void)
{
    return !IsBadReadPtr((void *)ADDR_MODE_CURRENT, 4) && *(DWORD *)ADDR_MODE_CURRENT == 2;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r)
{
    static const BYTE eLoad[] = {0x8b, 0x15, 0x40, 0x70, 0x75, 0x00};
    static const BYTE eCtrl[] = {0x8a, 0x0d, 0xc8, 0x8c, 0x81, 0x00};
    (void)r;
    if (reason == DLL_PROCESS_ATTACH) {
        char *sl;
        DisableThreadLibraryCalls(h);
        GetModuleFileNameA(h, g_dir, sizeof g_dir);
        if ((sl = strrchr(g_dir, '\\'))) sl[1] = 0;
        load_config();
        g_enabledNow = g_enabled;
        logf_("SniperElite.Coop v" COOP_VERSION " (coop %s)", g_enabled ? "activado" : "desactivado");
        oLoad = (PFN_LOAD)detour(ADDR_FILE_LOADER, hkLoad, 6, eLoad);
        if (!oLoad) return TRUE;   /* exe no reconocido: no hacer nada mas */
        oGetCtrl = (PFN_GETCTRL)detour(ADDR_GET_CONTROLS, hkGetCtrl, 6, eCtrl);
        if (g_autoAim) {
            static const BYTE eCmd[] = {0x83, 0xec, 0x5c, 0x55, 0x8b, 0x6c, 0x24, 0x64};
            oApplyCmd = (PFN_APPLYCMD)detour(0x570aa0, (void *)hkApplyCmd, 8, eCmd);
        }
        build_scopes();
        hook_iat_createfile();
        CreateThread(NULL, 0, key_thread, NULL, 0, NULL);
        logf_("listo");
    }
    return TRUE;
}
