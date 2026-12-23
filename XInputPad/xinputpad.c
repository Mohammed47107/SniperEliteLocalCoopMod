/*
 * SniperElite.XInputPad.asi
 * Soporte de mando XInput (Xbox / x360ce / DS4 via Steam/DS4Windows) para Sniper Elite (2005, PC).
 *
 * Como funciona (v1):
 *   El juego lee teclado y raton por DirectInput 8. Interceptamos DirectInput8Create (IAT del exe),
 *   luego IDirectInput8::CreateDevice para reconocer los dispositivos teclado/raton del sistema, y
 *   despues GetDeviceState / GetDeviceData de esos dispositivos. Ahi "mezclamos" el estado del mando:
 *     - stick izquierdo  -> teclas de movimiento
 *     - stick derecho    -> movimiento de raton (analogico, con curva)
 *     - botones/gatillos -> teclas o botones de raton (configurable en el .ini)
 *   El teclado y raton reales siguen funcionando a la vez.
 *
 * Compilar (MinGW 32 bits):
 *   gcc -O2 -shared -s -o SniperElite.XInputPad.asi xinputpad.c -static-libgcc
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* ------------------------------------------------------------------ */
/* Tipos minimos de DirectInput / XInput (sin depender de cabeceras)   */
/* ------------------------------------------------------------------ */
typedef struct {
    DWORD dwOfs;
    DWORD dwData;
    DWORD dwTimeStamp;
    DWORD dwSequence;
    UINT_PTR uAppData; /* solo existe en DX8 (cbObjectData == 20) */
} DIOBJDATA8;

typedef struct {
    WORD  wButtons;
    BYTE  bLeftTrigger;
    BYTE  bRightTrigger;
    SHORT sThumbLX, sThumbLY, sThumbRX, sThumbRY;
} XPAD;
typedef struct { DWORD dwPacketNumber; XPAD Gamepad; } XSTATE;
typedef struct { WORD wLeftMotorSpeed, wRightMotorSpeed; } XVIBRATION;
typedef DWORD (WINAPI *PFN_XInputGetState)(DWORD, XSTATE *);
typedef DWORD (WINAPI *PFN_XInputSetState)(DWORD, XVIBRATION *);

#define XB_DPAD_UP    0x0001
#define XB_DPAD_DOWN  0x0002
#define XB_DPAD_LEFT  0x0004
#define XB_DPAD_RIGHT 0x0008
#define XB_START      0x0010
#define XB_BACK       0x0020
#define XB_LTHUMB     0x0040
#define XB_RTHUMB     0x0080
#define XB_LSHOULDER  0x0100
#define XB_RSHOULDER  0x0200
#define XB_A          0x1000
#define XB_B          0x2000
#define XB_X          0x4000
#define XB_Y          0x8000

static const GUID GUID_SysMouse_    = {0x6F1D2B60,0xD5A0,0x11CF,{0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00}};
static const GUID GUID_SysKeyboard_ = {0x6F1D2B61,0xD5A0,0x11CF,{0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00}};

typedef HRESULT (WINAPI *PFN_DirectInput8Create)(HINSTANCE, DWORD, const GUID *, LPVOID *, void *);
typedef HRESULT (WINAPI *PFN_CreateDevice)(void *self, const GUID *, void **dev, void *);
typedef HRESULT (WINAPI *PFN_GetDeviceState)(void *self, DWORD cb, void *data);
typedef HRESULT (WINAPI *PFN_GetDeviceData)(void *self, DWORD cbObj, DIOBJDATA8 *rgdod, DWORD *pdwInOut, DWORD flags);

#define DIGDD_PEEK 0x00000001

/* ------------------------------------------------------------------ */
/* Acciones: cada entrada del mando se asigna a una tecla DIK o a un   */
/* "boton virtual" de raton.                                           */
/* ------------------------------------------------------------------ */
enum {
    ACT_NONE = 0,
    /* 1..255 = codigos DIK del teclado */
    ACT_LMB = 0x100, ACT_RMB, ACT_MMB, ACT_MB4, ACT_MB5,
    ACT_WHEELUP, ACT_WHEELDOWN,
    ACT_ITEMPREV, ACT_ITEMNEXT     /* abrir inventario + navegar, como la cruceta de PS2 */
};

typedef struct { const char *name; int code; } KeyName;
static const KeyName g_keyNames[] = {
    {"NONE",0},
    {"ESCAPE",0x01},{"ESC",0x01},{"1",0x02},{"2",0x03},{"3",0x04},{"4",0x05},{"5",0x06},{"6",0x07},
    {"7",0x08},{"8",0x09},{"9",0x0A},{"0",0x0B},{"MINUS",0x0C},{"EQUALS",0x0D},{"BACKSPACE",0x0E},
    {"TAB",0x0F},{"Q",0x10},{"W",0x11},{"E",0x12},{"R",0x13},{"T",0x14},{"Y",0x15},{"U",0x16},
    {"I",0x17},{"O",0x18},{"P",0x19},{"LBRACKET",0x1A},{"RBRACKET",0x1B},{"RETURN",0x1C},{"ENTER",0x1C},
    {"LCTRL",0x1D},{"A",0x1E},{"S",0x1F},{"D",0x20},{"F",0x21},{"G",0x22},{"H",0x23},{"J",0x24},
    {"K",0x25},{"L",0x26},{"SEMICOLON",0x27},{"APOSTROPHE",0x28},{"GRAVE",0x29},{"LSHIFT",0x2A},
    {"BACKSLASH",0x2B},{"Z",0x2C},{"X",0x2D},{"C",0x2E},{"V",0x2F},{"B",0x30},{"N",0x31},{"M",0x32},
    {"COMMA",0x33},{"PERIOD",0x34},{"SLASH",0x35},{"RSHIFT",0x36},{"NUMPADSTAR",0x37},{"LALT",0x38},
    {"SPACE",0x39},{"CAPSLOCK",0x3A},{"F1",0x3B},{"F2",0x3C},{"F3",0x3D},{"F4",0x3E},{"F5",0x3F},
    {"F6",0x40},{"F7",0x41},{"F8",0x42},{"F9",0x43},{"F10",0x44},{"NUMLOCK",0x45},{"SCROLL",0x46},
    {"NUMPAD7",0x47},{"NUMPAD8",0x48},{"NUMPAD9",0x49},{"NUMPADMINUS",0x4A},{"NUMPAD4",0x4B},
    {"NUMPAD5",0x4C},{"NUMPAD6",0x4D},{"NUMPADPLUS",0x4E},{"NUMPAD1",0x4F},{"NUMPAD2",0x50},
    {"NUMPAD3",0x51},{"NUMPAD0",0x52},{"NUMPADPERIOD",0x53},{"F11",0x57},{"F12",0x58},
    {"NUMPADENTER",0x9C},{"RCTRL",0x9D},{"NUMPADSLASH",0xB5},{"RALT",0xB8},{"PAUSE",0xC5},
    {"HOME",0xC7},{"UP",0xC8},{"PGUP",0xC9},{"LEFT",0xCB},{"RIGHT",0xCD},{"END",0xCF},{"DOWN",0xD0},
    {"PGDN",0xD1},{"INSERT",0xD2},{"DELETE",0xD3},
    {"LMB",ACT_LMB},{"RMB",ACT_RMB},{"MMB",ACT_MMB},{"MOUSE4",ACT_MB4},{"MOUSE5",ACT_MB5},
    {"WHEELUP",ACT_WHEELUP},{"WHEELDOWN",ACT_WHEELDOWN},
    {"ITEMPREV",ACT_ITEMPREV},{"ITEMNEXT",ACT_ITEMNEXT},
    {NULL,0}
};

/* Entradas del mando */
enum {
    IN_A, IN_B, IN_X, IN_Y, IN_LB, IN_RB, IN_LT, IN_RT, IN_BACK, IN_START, IN_L3, IN_R3,
    IN_DUP, IN_DDOWN, IN_DLEFT, IN_DRIGHT,
    IN_LS_UP, IN_LS_DOWN, IN_LS_LEFT, IN_LS_RIGHT,
    IN_COUNT
};
static const char *g_inNames[IN_COUNT] = {
    "A","B","X","Y","LB","RB","LT","RT","Back","Start","L3","R3",
    "DPadUp","DPadDown","DPadLeft","DPadRight",
    "LStickUp","LStickDown","LStickLeft","LStickRight"
};
#define MAX_PER_INPUT 3
static int g_map[IN_COUNT][MAX_PER_INPUT];
static int g_mapMod[IN_COUNT][MAX_PER_INPUT]; /* asignacion alternativa con el modificador pulsado */
#define MOD_OPTIC 100
static int g_modIn = MOD_OPTIC;                /* OPTIC = se activa al entrar en mira/prismaticos */
static int g_invAct = 0x17;                    /* tecla de inventario (I) */
static int g_invHoldMs = 1500, g_invDelayMs = 80, g_tapMs = 60;
static int g_optic;                            /* 0 = nada, 1 = mira, 2 = prismaticos */

/* Ajustes */
static float g_lookSpeedX = 1400.0f;   /* "pixeles" de raton por segundo a fondo */
static float g_lookSpeedY = 1000.0f;
static float g_lookCurve  = 2.0f;
static float g_deadzoneR  = 0.20f;
static float g_moveThresh = 0.40f;
static float g_trigThresh = 0.30f;
static int   g_invertY    = 0;
static int   g_padIndex   = -1;        /* -1 = primer mando conectado */
static int   g_wheelRepeatMs = 20;      /* 0 = un paso por pulsacion */
#define CONFIG_VERSION 6
static int   g_log        = 1;
static float g_walkThresh = 0.75f;
static int   g_emulate    = 1;      /* 1 = el mando simula teclado/raton (un jugador) */
static int   g_nativeJoy  = 0;      /* 1 = rellenar el joystick nativo del juego con XInput */

/* Coop: si SniperElite.Coop.asi indica que la partida es coop, el mando pasa a ser el
 * jugador 2 (joystick nativo) y deja de simular teclado/raton del jugador 1. */
typedef int (*PFN_COOPACTIVE)(void);
static int coop_active(void)
{
    static PFN_COOPACTIVE fn;
    static int looked;
    if (!looked) {
        HMODULE m = GetModuleHandleA("SniperElite.Coop.asi");
        looked = 1;
        if (m) fn = (PFN_COOPACTIVE)GetProcAddress(m, "CoopIsActive");
    }
    return fn ? fn() : 0;
}
static int dpad_raw(void);             /* mando.h: la cruceta izquierda/derecha llega tal cual, sin macro */
static int items_handled(void);        /* mando.h: la ruleta de objetos sigue las reglas de consola */
/* ruleta del jugador n: 1 = abierta, 2 = objeto elegido en la mano. Cerrarla con la tecla en ese caso guardaria el
 * objeto, asi que solo se cierra si sigue abierta */
static int items_state(int n)
{
    BYTE **l = *(BYTE ***)0x7adb10;
    if (*(int *)0x7adb14 <= n || !l || !l[n]) return 0;
    return l[n][0x159] ? 2 : l[n][0x158] ? 1 : 0;
}
static int eff_emulate(void)   { return coop_active() ? 0 : g_emulate; }
static int eff_nativejoy(void) { return coop_active() ? 1 : g_nativeJoy; }

/* ------------------------------------------------------------------ */
static char g_dir[MAX_PATH];
static FILE *g_logf;
static void logf_(const char *fmt, ...)
{
    va_list ap;
    if (!g_log) return;
    if (!g_logf) {
        char p[MAX_PATH];
        snprintf(p, sizeof p, "%sSniperElite.XInputPad.log", g_dir);
        g_logf = fopen(p, "w");
        if (!g_logf) return;
    }
    va_start(ap, fmt);
    vfprintf(g_logf, fmt, ap);
    va_end(ap);
    fputc('\n', g_logf);
    fflush(g_logf);
}

static int parse_action(const char *s)
{
    int i;
    while (*s == ' ' || *s == '	') s++;
    if (!*s) return ACT_NONE;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) return (int)strtol(s, NULL, 16) & 0xFF;
    for (i = 0; g_keyNames[i].name; i++)
        if (!_stricmp(g_keyNames[i].name, s)) return g_keyNames[i].code;
    logf_("[ini] nombre de tecla desconocido: '%s'", s);
    return ACT_NONE;
}

/* "LSHIFT+W" -> hasta 3 acciones */
static void parse_binding(int *dst, const char *val)
{
    char buf[128], *tok;
    int n = 0;
    memset(dst, 0, sizeof(int) * MAX_PER_INPUT);
    lstrcpynA(buf, val, sizeof buf);
    for (tok = strtok(buf, "+,"); tok && n < MAX_PER_INPUT; tok = strtok(NULL, "+,")) {
        int a = parse_action(tok);
        if (a) dst[n++] = a;
    }
}

/* Distribucion de PS2 traducida a las teclas por defecto de la version de PC */
static const char *g_defaults[IN_COUNT] = {
    /* A  (Cruz)      Usar objeto            */ "X",
    /* B  (Circulo)   Cambio de postura      */ "Z",
    /* X  (Cuadrado)  Tomar objetos (en mira: vaciar pulmon) */ "G",
    /* Y  (Triangulo) Accion + bajar arma    */ "E+C",
    /* LB (L1)        Fijar objetivo         */ "Q",
    /* RB (R1)        Disparar               */ "LMB",
    /* LT (L2)        Prismaticos            */ "B",
    /* RT (R2)        Mira de francotirador  */ "SPACE",
    /* Back (Select)  Mapa / informe         */ "TAB",
    /* Start          Pausa                  */ "ESCAPE",
    /* L3             (libre)                */ "NONE",
    /* R3             Recargar               */ "R",
    /* DPad arriba/abajo: arma siguiente/anterior ; izq/der: inventario (pendiente) */
    "PERIOD", "COMMA", "ITEMPREV", "ITEMNEXT",
    /* Stick izquierdo */ "W", "S", "A", "D"
};

/* En modo mira/prismaticos: cruceta arriba/abajo = zoom (rueda), Cuadrado = vaciar pulmon */
static const char *g_defaultsMod[IN_COUNT] = {
    "", "", "F", "", "", "", "", "", "", "", "", "",
    "WHEELUP", "WHEELDOWN", "", "",
    "", "", "", ""
};

/* Quita comentarios ";" y espacios del final de un valor del .ini */
static char *strip_val(char *v)
{
    char *c = strchr(v, ';'), *e;
    if (c) *c = 0;
    e = v + strlen(v);
    while (e > v && (e[-1] == ' ' || e[-1] == '	')) *--e = 0;
    while (*v == ' ' || *v == '	') v++;
    return v;
}

static float ini_float(const char *ini, const char *sec, const char *key, float def)
{
    char b[64], d[64];
    snprintf(d, sizeof d, "%g", def);
    GetPrivateProfileStringA(sec, key, d, b, sizeof b, ini);
    return (float)atof(b);
}

static void write_default_ini(const char *ini)
{
    FILE *f = fopen(ini, "w");
    int i;
    if (!f) return;
    fprintf(f,
        "; Sniper Elite - XInputPad\n"
        "; Valores de tecla: nombres DIK (W, SPACE, LSHIFT, LCTRL, UP, F1, NUMPAD0...),\n"
        "; LMB / RMB / MMB / MOUSE4 / MOUSE5 / WHEELUP / WHEELDOWN, o codigo hex (0x39).\n"
        "; Se pueden combinar hasta 3 con '+', por ejemplo: LSHIFT+W\n"
        "; Ajusta estas teclas para que coincidan con tus controles en el juego.\n\n"
        "[Settings]\n"
        "ConfigVersion=%d       ; no tocar\n"
        "LookSpeedX=1400       ; velocidad horizontal de la camara (stick derecho)\n"
        "LookSpeedY=1000        ; velocidad vertical\n"
        "LookCurve=2.0          ; 1 = lineal, 2 = mas precision cerca del centro\n"
        "RightDeadzone=0.20     ; zona muerta del stick derecho (0-1)\n"
        "MoveThreshold=0.40     ; cuanto inclinar el stick izquierdo para moverse (0-1)\n"
        "TriggerThreshold=0.30  ; cuanto apretar los gatillos (0-1)\n"
        "InvertY=0\n"
        "PadIndex=-1            ; -1 = primer mando conectado, 0-3 = mando concreto\n"
        "WheelRepeatMs=20       ; >0 repite la rueda (zoom) mientras mantienes el boton\n"
        "Modifier=OPTIC         ; OPTIC = en mira/prismaticos se usa [ButtonsModifier] (o un boton: RT, LB...)\n"
        "InventoryKey=I         ; tecla de Inventory en tus controles (I por defecto)\n"
        "InventoryHoldMs=1500   ; el inventario se cierra solo tras este tiempo sin usar la cruceta\n"
        "InventoryDelayMs=80    ; espera entre abrir el inventario y moverse en el\n"
        "WalkThreshold=0.75     ; stick izquierdo poco inclinado = caminar con sigilo (0 = desactivado)\n"
        "NativeJoystick=0       ; 0 = el juego ve el joystick en reposo, 1 = experimental (XInput), 2 = mando tal cual\n"
        "Log=1\n\n"
        "; Distribucion de PS2 con las teclas por defecto de PC\n"
        "[Buttons]\n", CONFIG_VERSION);
    for (i = 0; i < IN_COUNT; i++) fprintf(f, "%s=%s\n", g_inNames[i], g_defaults[i]);
    fprintf(f, "\n; Mientras mantienes el boton Modifier, estas entradas reemplazan a las de [Buttons]\n[ButtonsModifier]\n");
    for (i = 0; i < IN_COUNT; i++) if (g_defaultsMod[i][0]) fprintf(f, "%s=%s\n", g_inNames[i], g_defaultsMod[i]);
    fclose(f);
}

static void load_config(void)
{
    char ini[MAX_PATH], v[128];
    int i;
    snprintf(ini, sizeof ini, "%sSniperElite.XInputPad.ini", g_dir);
    if (GetFileAttributesA(ini) == INVALID_FILE_ATTRIBUTES) write_default_ini(ini);
    else if (GetPrivateProfileIntA("Settings", "ConfigVersion", 0, ini) < CONFIG_VERSION) {
        char bak[MAX_PATH];
        snprintf(bak, sizeof bak, "%s.bak", ini);
        CopyFileA(ini, bak, FALSE);
        write_default_ini(ini);
    }

    g_log        = GetPrivateProfileIntA("Settings", "Log", 1, ini);
    g_lookSpeedX = ini_float(ini, "Settings", "LookSpeedX", g_lookSpeedX);
    g_lookSpeedY = ini_float(ini, "Settings", "LookSpeedY", g_lookSpeedY);
    g_lookCurve  = ini_float(ini, "Settings", "LookCurve", g_lookCurve);
    g_deadzoneR  = ini_float(ini, "Settings", "RightDeadzone", g_deadzoneR);
    g_moveThresh = ini_float(ini, "Settings", "MoveThreshold", g_moveThresh);
    g_trigThresh = ini_float(ini, "Settings", "TriggerThreshold", g_trigThresh);
    g_invertY    = GetPrivateProfileIntA("Settings", "InvertY", 0, ini);
    g_padIndex   = GetPrivateProfileIntA("Settings", "PadIndex", -1, ini);
    g_wheelRepeatMs = GetPrivateProfileIntA("Settings", "WheelRepeatMs", 20, ini);
    g_walkThresh = ini_float(ini, "Settings", "WalkThreshold", g_walkThresh);
    g_nativeJoy  = GetPrivateProfileIntA("Settings", "NativeJoystick", 0, ini);
    g_emulate    = GetPrivateProfileIntA("Settings", "EmulateKeyboardMouse", 1, ini);
    if (g_lookCurve < 0.5f) g_lookCurve = 0.5f;

    for (i = 0; i < IN_COUNT; i++) {
        GetPrivateProfileStringA("Buttons", g_inNames[i], g_defaults[i], v, sizeof v, ini); memmove(v, strip_val(v), strlen(strip_val(v)) + 1);
        parse_binding(g_map[i], v);
        GetPrivateProfileStringA("ButtonsModifier", g_inNames[i], g_defaultsMod[i], v, sizeof v, ini); memmove(v, strip_val(v), strlen(strip_val(v)) + 1);
        parse_binding(g_mapMod[i], v);
    }
    GetPrivateProfileStringA("Settings", "Modifier", "RT", v, sizeof v, ini); memmove(v, strip_val(v), strlen(strip_val(v)) + 1);
    g_modIn = -1;
    if (!_stricmp(v, "OPTIC")) g_modIn = MOD_OPTIC;
    for (i = 0; i < IN_COUNT; i++) if (!_stricmp(v, g_inNames[i])) g_modIn = i;
    GetPrivateProfileStringA("Settings", "InventoryKey", "I", v, sizeof v, ini); memmove(v, strip_val(v), strlen(strip_val(v)) + 1);
    g_invAct = parse_action(v);
    g_invHoldMs  = GetPrivateProfileIntA("Settings", "InventoryHoldMs", 1500, ini);
    g_invDelayMs = GetPrivateProfileIntA("Settings", "InventoryDelayMs", 80, ini);
}

/* ------------------------------------------------------------------ */
/* Lectura del mando                                                   */
/* ------------------------------------------------------------------ */
static PFN_XInputGetState pXInputGetState;
static CRITICAL_SECTION g_cs;

typedef struct {
    BYTE  keys[256];      /* teclas que el mando mantiene pulsadas (0x80) */
    BYTE  mbtn[5];        /* botones de raton */
    int   wheelSteps;     /* pasos de rueda pendientes (+arriba / -abajo), consumidos por canal */
    float lookX, lookY;   /* velocidad de raton deseada (unidades/seg) */
    int   connected;
} PadFrame;

static PadFrame g_frame;
static int g_lastRX, g_lastRY;
static DWORD    g_wheelSeq;     /* contador global de pasos de rueda emitidos */
static int      g_wheelSeqDir[64];
static LARGE_INTEGER g_qpf;

static void load_xinput(void)
{
    static const char *dlls[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll", NULL};
    int i;
    for (i = 0; dlls[i]; i++) {
        HMODULE h = LoadLibraryA(dlls[i]);
        if (h) {
            pXInputGetState = (PFN_XInputGetState)GetProcAddress(h, "XInputGetState");
            if (pXInputGetState) { logf_("XInput cargado: %s", dlls[i]); return; }
        }
    }
    logf_("ERROR: no se pudo cargar XInput");
}

static float stick_norm(SHORT v) { return v < 0 ? v / 32768.0f : v / 32767.0f; }

/* Inventario: la tecla de inventario es un interruptor (abre/cierra).
 * Cruceta izq/der: si esta cerrado lo abre y se mueve; si esta abierto solo se mueve.
 * Se cierra solo tras InventoryHoldMs sin usar la cruceta. */
static DWORD g_invLastUse, g_invTapAt, g_invToggleAt;
static int g_invTapKey, g_invOpen;

static void apply_action(PadFrame *f, int act, int down, int edge, DWORD now)
{
    if (act == ACT_ITEMPREV || act == ACT_ITEMNEXT) {
        if (edge && !items_handled()) {
            if (items_state(0)) { g_invOpen = 1; g_invTapAt = now; }
            else if (!g_invOpen) { g_invOpen = 1; g_invToggleAt = now; g_invTapAt = now + g_invDelayMs; }
            else g_invTapAt = now;
            g_invTapKey = act == ACT_ITEMPREV ? 0x33 /* , */ : 0x34 /* . */;
            g_invLastUse = now;
        }
        return;
    }
    static DWORD lastWheel[2];
    if (!act) return;
    if (act < 0x100) { if (down) f->keys[act] = 0x80; return; }
    switch (act) {
    case ACT_LMB: case ACT_RMB: case ACT_MMB: case ACT_MB4: case ACT_MB5:
        if (down) f->mbtn[act - ACT_LMB] = 0x80;
        break;
    case ACT_WHEELUP: case ACT_WHEELDOWN: {
        int dir = act == ACT_WHEELUP ? 1 : -1, k = act == ACT_WHEELUP ? 0 : 1;
        int fire = edge;
        if (!fire && down && g_wheelRepeatMs > 0 && now - lastWheel[k] >= (DWORD)g_wheelRepeatMs) fire = 1;
        if (fire) {
            g_wheelSeqDir[g_wheelSeq & 63] = dir;
            g_wheelSeq++;
            lastWheel[k] = now;
        }
        break;
    }
    }
}

/* El juego lee el teclado por mensajes de Windows (no DirectInput), asi que las
 * teclas del mando se envian con SendInput, solo si la ventana activa es la del juego. */
static volatile int g_lastPad = 1;             /* lo ultimo que se uso: 1 = mando, 0 = teclado o raton */
static BYTE g_sent[256];                       /* teclas que mantiene pulsadas el mando (SendInput) */
static DWORD g_sentAt[256];

/* v0.9: ultimo aparato usado, para que los avisos muestren teclas o botones */
static void real_mouse(LONG dx, LONG dy) { if (labs(dx) + labs(dy) > 8) g_lastPad = 0; }
static void check_real_keys(const BYTE *keys, DWORD now)
{
    static DWORD next;
    int i;
    if (!g_lastPad || (LONG)(now - next) < 0) return;
    next = now + 50;
    for (i = 1; i < 0x59; i++) {
        UINT vk;
        if (keys[i] || g_sent[i] || now - g_sentAt[i] < 250) continue;
        vk = MapVirtualKeyA(i, 1);
        if (vk && (GetAsyncKeyState(vk) & 0x8000)) { g_lastPad = 0; return; }
    }
}

static DWORD now_ms(void);
static void send_keys(const BYTE *keys)
{
    BYTE *sent = g_sent;
    DWORD pid = 0;
    HWND fg = GetForegroundWindow();
    int i, n = 0;
    INPUT in[32];
    int focused = fg && (GetWindowThreadProcessId(fg, &pid), pid == GetCurrentProcessId());
    for (i = 1; i < 256 && n < 32; i++) {
        BYTE want = focused ? keys[i] : 0;
        if (want == sent[i]) continue;
        memset(&in[n], 0, sizeof in[n]);
        in[n].type = INPUT_KEYBOARD;
        in[n].ki.wScan = (WORD)(i & 0x7F);
        in[n].ki.dwFlags = KEYEVENTF_SCANCODE | (i & 0x80 ? KEYEVENTF_EXTENDEDKEY : 0) | (want ? 0 : KEYEVENTF_KEYUP);
        sent[i] = want;
        g_sentAt[i] = now_ms();
        n++;
    }
    if (n) SendInput(n, in, sizeof(INPUT));
}

static DWORD now_ms(void)
{
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (DWORD)(t.QuadPart * 1000 / g_qpf.QuadPart);
}

/* Lee el mando como mucho una vez por milisegundo y reconstruye g_frame */
static void poll_pad(void)
{
    static DWORD lastPoll, prevMask, prevMaskInv;
    static int loggedConn = -1;
    DWORD now = now_ms();
    XSTATE st;
    DWORD mask = 0, r = 1;
    int i, j, idx = -1;
    PadFrame f;

    if (now == lastPoll) return;
    lastPoll = now;
    if (!pXInputGetState) return;

    if (g_padIndex >= 0 && g_padIndex < 4) {
        r = pXInputGetState(g_padIndex, &st); idx = g_padIndex;
    } else {
        for (i = 0; i < 4; i++) { r = pXInputGetState(i, &st); if (r == 0) { idx = i; break; } }
    }

    memset(&f, 0, sizeof f);
    if (r == 0) {
        XPAD *p = &st.Gamepad;
        float lx = stick_norm(p->sThumbLX), ly = stick_norm(p->sThumbLY);
        g_lastRX = p->sThumbRX; g_lastRY = p->sThumbRY;
        float rx = stick_norm(p->sThumbRX), ry = stick_norm(p->sThumbRY);
        float mag;
        f.connected = 1;

        if (p->wButtons & XB_A) mask |= 1u << IN_A;
        if (p->wButtons & XB_B) mask |= 1u << IN_B;
        if (p->wButtons & XB_X) mask |= 1u << IN_X;
        if (p->wButtons & XB_Y) mask |= 1u << IN_Y;
        if (p->wButtons & XB_LSHOULDER) mask |= 1u << IN_LB;
        if (p->wButtons & XB_RSHOULDER) mask |= 1u << IN_RB;
        if (p->bLeftTrigger  > g_trigThresh * 255) mask |= 1u << IN_LT;
        if (p->bRightTrigger > g_trigThresh * 255) mask |= 1u << IN_RT;
        if (p->wButtons & XB_BACK)   mask |= 1u << IN_BACK;
        if (p->wButtons & XB_START)  mask |= 1u << IN_START;
        if (p->wButtons & XB_LTHUMB) mask |= 1u << IN_L3;
        if (p->wButtons & XB_RTHUMB) mask |= 1u << IN_R3;
        if (p->wButtons & XB_DPAD_UP)    mask |= 1u << IN_DUP;
        if (p->wButtons & XB_DPAD_DOWN)  mask |= 1u << IN_DDOWN;
        if (p->wButtons & XB_DPAD_LEFT)  mask |= 1u << IN_DLEFT;
        if (p->wButtons & XB_DPAD_RIGHT) mask |= 1u << IN_DRIGHT;
        if (ly >  g_moveThresh) mask |= 1u << IN_LS_UP;
        if (ly < -g_moveThresh) mask |= 1u << IN_LS_DOWN;
        if (lx < -g_moveThresh) mask |= 1u << IN_LS_LEFT;
        if (lx >  g_moveThresh) mask |= 1u << IN_LS_RIGHT;
        {
            float lm = sqrtf(lx * lx + ly * ly);
            if (g_walkThresh > 0 && lm > g_moveThresh && lm < g_walkThresh) f.keys[0x2A] = 0x80; /* LSHIFT = Walk */
        }

        /* stick derecho: zona muerta radial + curva */
        mag = sqrtf(rx * rx + ry * ry);
        if (mag > g_deadzoneR) {
            float m = (mag > 1.0f ? 1.0f : mag);
            float scaled = (m - g_deadzoneR) / (1.0f - g_deadzoneR);
            float k = powf(scaled, g_lookCurve) / mag;
            f.lookX = rx * k * g_lookSpeedX;
            f.lookY = -ry * k * g_lookSpeedY * (g_invertY ? -1.0f : 1.0f);
            if (!(f.lookX == f.lookX) || !(f.lookY == f.lookY)) f.lookX = f.lookY = 0;
        }
    }

    if (g_modIn == MOD_OPTIC) {
        int prevOptic = g_optic;
        if ((mask & ~prevMask) & (1u << IN_RT)) g_optic = g_optic == 1 ? 0 : 1;
        if ((mask & ~prevMask) & (1u << IN_LT)) g_optic = g_optic == 2 ? 0 : 2;
        if ((mask & ~prevMask) & ((1u << IN_START) | (1u << IN_BACK))) g_optic = 0;
        if (g_optic != prevOptic) logf_("modo optico: %s", g_optic == 1 ? "mira" : g_optic == 2 ? "prismaticos" : "ninguno");
    }

    if (mask || f.lookX != 0 || f.lookY != 0) g_lastPad = 1;
    if (!eff_emulate()) mask = 0;   /* modo coop: sin acciones de teclado/raton */
    for (i = 0; i < IN_COUNT; i++) {
        int down = (mask >> i) & 1;
        int edge = down && !((prevMask >> i) & 1);
        int modActive = g_modIn == MOD_OPTIC ? g_optic != 0 : (g_modIn >= 0 && ((mask >> g_modIn) & 1));
        int modOn = modActive && i != g_modIn && g_mapMod[i][0];
        const int *m = modOn ? g_mapMod[i] : g_map[i];
        for (j = 0; j < MAX_PER_INPUT; j++) apply_action(&f, m[j], down, edge, now);
    }
    prevMask = mask;

    /* Inventario estilo PS2: mantener la tecla de inventario y "tocar" , o . */
    if (g_invOpen) {
        if ((mask & ~prevMaskInv) & ((1u << IN_DUP) | (1u << IN_DDOWN))) g_invLastUse = now;   /* navegar con arriba/abajo */
        if ((mask & ~prevMaskInv) & ((1u << IN_START) | (1u << IN_BACK))) g_invOpen = 0;       /* menus: olvidar estado */
        else if (!g_invTapKey && now - g_invLastUse > (DWORD)g_invHoldMs) { g_invOpen = 0; if (items_state(0) == 1) g_invToggleAt = now; }
    }
    prevMaskInv = mask;
    if (g_invToggleAt) {
        if (now - g_invToggleAt < (DWORD)g_tapMs) apply_action(&f, g_invAct, 1, 0, now);
        else g_invToggleAt = 0;
    }
    if (g_invTapKey && now >= g_invTapAt) {
        if (now < g_invTapAt + (DWORD)g_tapMs) f.keys[g_invTapKey] = 0x80;
        else g_invTapKey = 0;
    }

    if (loggedConn != f.connected) {
        loggedConn = f.connected;
        logf_(f.connected ? "Mando conectado (indice %d)" : "Ningun mando XInput conectado", idx);
    }

    if (!eff_emulate()) {   /* modo coop: el mando solo alimenta el joystick nativo (jugador 2) */
        memset(f.keys, 0, sizeof f.keys);
        memset(f.mbtn, 0, sizeof f.mbtn);
        f.lookX = f.lookY = 0;
    }
    EnterCriticalSection(&g_cs);
    g_frame = f;
    LeaveCriticalSection(&g_cs);
    if (eff_emulate()) check_real_keys(f.keys, now);
    send_keys(f.keys);
}

/* ---- v0.9: que boton del mando hace de esta tecla ----
 * Codigos del motor: letras y simbolos en ASCII, 0x100 + VK las demas teclas, 0x1a9.. raton, 0x1ae/0x1af rueda. */
static DWORD act_code(int act)
{
    UINT vk, ch;
    switch (act) {
    case ACT_LMB: return 0x1a9; case ACT_RMB: return 0x1aa; case ACT_MMB: return 0x1ab;
    case ACT_MB4: return 0x1ac; case ACT_MB5: return 0x1ad;
    case ACT_WHEELUP: return 0x1ae; case ACT_WHEELDOWN: return 0x1af;
    }
    if (act <= 0 || act > 0xff) return 0;
    if (act == 0x2A) return 0x1a0;             /* LSHIFT */
    vk = MapVirtualKeyA(act & 0x7f, 1);
    if (!vk) return 0;
    if (vk == VK_TAB || vk == VK_RETURN || vk == VK_ESCAPE || vk == VK_SPACE || vk == VK_BACK) return vk;
    if (vk >= 'A' && vk <= 'Z') return vk + 32;
    if (vk >= '0' && vk <= '9') return vk;
    ch = MapVirtualKeyA(vk, 2) & 0x7fff;
    if (vk >= 0xba && ch > 0x20 && ch < 0x100) return ch;
    return 0x100 + vk;
}
static int pad_emulating(void) { return g_frame.connected && eff_emulate(); }
/* 1 = un jugador y lo ultimo que se uso fue el mando (en coop local, siempre 0: el mando es del jugador 2) */
static int pad_in_use(void) { return pad_emulating() && g_lastPad; }
/* -1 = ninguno, o el mando no hace de teclado (coop local); si no, numero de boton del motor (0 = A ... 15 = derecha).
 * always = 0: solo si lo ultimo que se uso fue el mando */
static int pad_button_for_key(DWORD code, int always)
{
    static const signed char btn[IN_DRIGHT + 1] = {0, 1, 2, 3, 4, 5, 10, 11, 6, 7, 8, 9, 12, 13, 14, 15};
    int pass, i, j;
    if (!code || !g_frame.connected || !eff_emulate()) return -1;
    if (!always && !g_lastPad) return -1;
    for (pass = g_modIn == MOD_OPTIC && g_optic ? 0 : 1; pass < 2; pass++)
        for (i = 0; i <= IN_DRIGHT; i++) {
            const int *m = pass ? g_map[i] : g_mapMod[i];
            for (j = 0; j < MAX_PER_INPUT; j++) if (m[j] && act_code(m[j]) == code) return btn[i];
        }
    /* lo que solo existe con la mira (zoom, vaciar pulmon) y el inventario */
    for (i = 0; i <= IN_DRIGHT; i++) for (j = 0; j < MAX_PER_INPUT; j++)
        if (g_mapMod[i][j] && act_code(g_mapMod[i][j]) == code) return btn[i];
    if (act_code(g_invAct) == code) return 14;
    return -1;
}

/* ------------------------------------------------------------------ */
/* Estado por "canal" (dispositivo + metodo de lectura)                */
/* ------------------------------------------------------------------ */
typedef struct {
    void *dev;
    int   method;            /* 0 = GetDeviceState, 1 = GetDeviceData */
    BYTE  lastKeys[256];
    BYTE  lastBtn[5];
    LARGE_INTEGER lastT;
    float accX, accY;
    DWORD wheelSeen;
    int   used;
} Channel;

static Channel g_ch[8];
static int g_badMouseLogs;

static Channel *get_channel(void *dev, int method)
{
    int i;
    for (i = 0; i < 8; i++)
        if (g_ch[i].used && g_ch[i].dev == dev && g_ch[i].method == method) return &g_ch[i];
    for (i = 0; i < 8; i++)
        if (!g_ch[i].used) {
            memset(&g_ch[i], 0, sizeof g_ch[i]);
            g_ch[i].used = 1; g_ch[i].dev = dev; g_ch[i].method = method;
            QueryPerformanceCounter(&g_ch[i].lastT);
            g_ch[i].wheelSeen = g_wheelSeq;
            return &g_ch[i];
        }
    return NULL;
}

/* Cuanto mover el raton en este canal desde la ultima lectura */
static void channel_mouse_delta(Channel *c, const PadFrame *f, LONG *dx, LONG *dy, LONG *dz)
{
    LARGE_INTEGER t;
    float dt;
    int wz = 0;
    QueryPerformanceCounter(&t);
    dt = (float)(t.QuadPart - c->lastT.QuadPart) / (float)g_qpf.QuadPart;
    c->lastT = t;
    if (dt > 0.1f) dt = 0.1f;
    if (dt < 0) dt = 0;
    if (!(dt == dt)) dt = 0;                       /* NaN */
    c->accX += f->lookX * dt;
    c->accY += f->lookY * dt;
    /* Proteccion: un valor no numerico o enorme bloqueaba un eje del raton */
    if (!(c->accX == c->accX) || c->accX > 2000.0f || c->accX < -2000.0f ||
        !(c->accY == c->accY) || c->accY > 2000.0f || c->accY < -2000.0f) {
        if (g_badMouseLogs < 20) {
            g_badMouseLogs++;
            logf_("AVISO raton: acc=(%g,%g) look=(%g,%g) dt=%g stickR=(%d,%d) speed=(%g,%g) curva=%g dz=%g",
                  c->accX, c->accY, f->lookX, f->lookY, dt, g_lastRX, g_lastRY,
                  g_lookSpeedX, g_lookSpeedY, g_lookCurve, g_deadzoneR);
        }
        c->accX = c->accY = 0;
    }
    *dx = (LONG)c->accX; c->accX -= *dx;
    *dy = (LONG)c->accY; c->accY -= *dy;
    while (c->wheelSeen != g_wheelSeq) {
        wz += g_wheelSeqDir[c->wheelSeen & 63] * 120;
        c->wheelSeen++;
    }
    *dz = wz;
}

/* ------------------------------------------------------------------ */
/* Hooks de DirectInput                                                */
/* ------------------------------------------------------------------ */
static PFN_DirectInput8Create oDirectInput8Create;
static PFN_CreateDevice   oCreateDevice;
static PFN_GetDeviceState oGetDeviceState;
static PFN_GetDeviceData  oGetDeviceData;
static void *g_kbd, *g_mouse, *g_joy;
static DWORD g_logStateKbd, g_logStateMouse, g_logDataKbd, g_logDataMouse, g_logJoy;

static void patch_ptr(void **slot, void *val)
{
    DWORD old;
    VirtualProtect(slot, sizeof(void *), PAGE_EXECUTE_READWRITE, &old);
    *slot = val;
    VirtualProtect(slot, sizeof(void *), old, &old);
}

/* ------------------------------------------------------------------ */
/* Sistema de entrada del motor (direcciones de SniperElite.exe Steam)  */
/*   0x481a70  SetDigitalBindings(tabla, n) -> 0x78a63c / 0x78a648       */
/*   0x481ad0  SetAnalogBindings(tabla, n)  -> 0x78a630 / 0x78a644       */
/*   0x7685e8  tabla digital de entradas (0x215 bytes)                  */
/*   0x768808  tabla analogica (float por indice)                       */
/*   Joystick: botones -> indices 0x1c1..0x1d0, ejes -> 3..6 y 23..26   */
/* ------------------------------------------------------------------ */
static int g_engineOk = -1;
static int g_logMouseLines;

static int engine_check(void)
{
    static const BYTE sigDig[] = {0x8b,0x44,0x24,0x04,0xa3,0x3c,0xa6,0x78,0x00};
    static const BYTE sigAna[] = {0x8b,0x44,0x24,0x04,0xa3,0x30,0xa6,0x78,0x00};
    if (g_engineOk < 0) {
        g_engineOk = !IsBadReadPtr((void *)0x481a70, 16) &&
                     !memcmp((void *)0x481a70, sigDig, sizeof sigDig) &&
                     !memcmp((void *)0x481ad0, sigAna, sizeof sigAna);
        logf_(g_engineOk ? "Version del exe reconocida (Steam)" : "AVISO: version del exe desconocida, sin funciones del motor");
    }
    return g_engineOk;
}

/* Vuelca las tablas de asignaciones cada vez que el juego las cambia */
static void dump_bindings(void)
{
    static void *lastDig, *lastAna;
    static int lastDigN, lastAnaN;
    DWORD *dig, *ana;
    int nd, na, i;
    if (!g_log || !engine_check()) return;
    dig = *(DWORD **)0x78a63c; nd = *(int *)0x78a648;
    ana = *(DWORD **)0x78a630; na = *(int *)0x78a644;
    if ((void *)dig == lastDig && nd == lastDigN && (void *)ana == lastAna && na == lastAnaN) return;
    lastDig = dig; lastDigN = nd; lastAna = ana; lastAnaN = na;
    logf_("=== Asignaciones: digitales %p (%d), analogicas %p (%d)", dig, nd, ana, na);
    if (dig && nd > 0 && nd < 1024 && !IsBadReadPtr(dig, nd * 8))
        for (i = 0; i < nd; i++)
            logf_("  D[%3d] entrada=0x%03lx tipo=0x%lx", i, dig[i * 2], dig[i * 2 + 1]);
    if (ana && na > 0 && na < 1024 && !IsBadReadPtr(ana, na * 12))
        for (i = 0; i < na; i++)
            logf_("  A[%3d] eje=%lu  0x%08lx 0x%08lx", i, ana[i * 3], ana[i * 3 + 1], ana[i * 3 + 2]);
}

/* Registra que acciones digitales se activan (para identificar cada una) */
static void log_active_actions(void)
{
    static BYTE prev[1024];
    DWORD *dig;
    int nd, i;
    const BYTE *tbl = (const BYTE *)0x7685e8;
    if (!g_log || !engine_check()) return;
    dig = *(DWORD **)0x78a63c; nd = *(int *)0x78a648;
    if (!dig || nd <= 0 || nd > 1024) return;
    for (i = 0; i < nd; i++) {
        DWORD in = dig[i * 2];
        BYTE on = in < 0x215 && tbl[in];
        if (on && !prev[i]) logf_("  accion D[%d] pulsada (entrada 0x%03lx)", i, in);
        prev[i] = on;
    }
}

/* Rellena el estado del joystick DirectInput con el mando XInput */
static void fill_joystate(BYTE *data, DWORD cb)
{
    XSTATE st;
    LONG *ax = (LONG *)data;
    BYTE *btn = data + 48;
    DWORD *pov = (DWORD *)(data + 32);
    int i, idx = g_padIndex >= 0 ? g_padIndex : -1;
    XPAD *p;
    WORD b;
    if (!pXInputGetState) return;
    if (idx < 0) { for (i = 0; i < 4; i++) if (pXInputGetState(i, &st) == 0) { idx = i; break; } }
    else if (pXInputGetState(idx, &st) != 0) idx = -1;
    if (idx < 0) return;
    p = &st.Gamepad; b = p->wButtons;

    memset(data, 0, cb);
    ax[0] = (LONG)(stick_norm(p->sThumbLX) * 1000);          /* lX  -> eje 3   */
    ax[1] = (LONG)(-stick_norm(p->sThumbLY) * 1000);         /* lY  -> eje 4   */
    ax[2] = (LONG)((p->bRightTrigger - p->bLeftTrigger) * 1000 / 255); /* lZ -> eje 23 */
    ax[3] = (LONG)(stick_norm(p->sThumbRX) * 1000);          /* lRx -> eje 24  */
    ax[4] = (LONG)(-stick_norm(p->sThumbRY) * 1000);         /* lRy -> eje 25  */
    ax[6] = ax[3];                                           /* slider0 -> eje 5 */
    ax[7] = ax[4];                                           /* slider1 -> eje 6 */
    for (i = 0; i < 4; i++) pov[i] = 0xFFFFFFFF;
    {
        int up = b & XB_DPAD_UP, dn = b & XB_DPAD_DOWN, lf = b & XB_DPAD_LEFT, rt = b & XB_DPAD_RIGHT;
        if (up && rt) pov[0] = 4500; else if (rt && dn) pov[0] = 13500;
        else if (dn && lf) pov[0] = 22500; else if (lf && up) pov[0] = 31500;
        else if (up) pov[0] = 0; else if (rt) pov[0] = 9000;
        else if (dn) pov[0] = 18000; else if (lf) pov[0] = 27000;
    }
    /* Botones 0-15 (indices del motor 0x1c1..0x1d0) */
    if (b & XB_A)         btn[0]  = 0x80;
    if (b & XB_B)         btn[1]  = 0x80;
    if (b & XB_X)         btn[2]  = 0x80;
    if (b & XB_Y)         btn[3]  = 0x80;
    if (b & XB_LSHOULDER) btn[4]  = 0x80;
    if (b & XB_RSHOULDER) btn[5]  = 0x80;
    if (b & XB_BACK)      btn[6]  = 0x80;
    if (b & XB_START)     btn[7]  = 0x80;
    if (b & XB_LTHUMB)    btn[8]  = 0x80;
    if (b & XB_RTHUMB)    btn[9]  = 0x80;
    if (p->bLeftTrigger  > g_trigThresh * 255) btn[10] = 0x80;
    if (p->bRightTrigger > g_trigThresh * 255) btn[11] = 0x80;
    if (b & XB_DPAD_UP)    btn[12] = 0x80;
    if (b & XB_DPAD_DOWN)  btn[13] = 0x80;
    /* Cruceta izq/der: inventario estilo PS2 para el jugador 2 (coop).
     * El juego necesita "abrir inventario" (boton 14, ligado a Inventory) y luego
     * objeto anterior/siguiente (botones 12/13, los mismos de cambiar arma).
     * Se generan pulsaciones cortas; el inventario se cierra solo tras InventoryHoldMs. */
    {
        static DWORD invUntil, tapAt, toggleAt; static int tapBtn = -1, open, prevL, prevR;
        DWORD now = now_ms();
        int l = (b & XB_DPAD_LEFT) != 0, r = (b & XB_DPAD_RIGHT) != 0;
        int optic = dpad_raw();
        if (optic) {
            tapBtn = -1; toggleAt = 0; open = 0;
            if (l) btn[14] = 0x80;
            if (r) btn[15] = 0x80;
        }
        if (!optic && ((l && !prevL) || (r && !prevR))) {
            if (items_state(1)) { open = 1; tapAt = now; }
            else if (!open) { open = 1; toggleAt = now; tapAt = now + g_invDelayMs; }
            else tapAt = now;
            tapBtn = l ? 12 : 13;
            invUntil = tapAt + g_invHoldMs;
        }
        prevL = l; prevR = r;
        if (open && tapBtn < 0 && now > invUntil) { open = 0; if (items_state(1) == 1) toggleAt = now; }
        if (toggleAt && now - toggleAt < (DWORD)g_tapMs) btn[14] = 0x80; else toggleAt = 0;
        if (tapBtn >= 0 && now >= tapAt) {
            if (now < tapAt + (DWORD)g_tapMs) btn[tapBtn] = 0x80; else tapBtn = -1;
        }
    }
}

/* Joystick "en reposo": evita que el juego lea el mando dos veces
 * (una por su soporte nativo y otra por la emulacion de teclado/raton) */
static void neutral_joystate(BYTE *data, DWORD cb)
{
    DWORD *pov = (DWORD *)(data + 32);
    int i;
    memset(data, 0, cb);
    for (i = 0; i < 4; i++) pov[i] = 0xFFFFFFFF;
}

/* Registro del movimiento de raton (real + inyectado), una linea por segundo */
static void log_mouse(LONG rx, LONG ry, LONG ix, LONG iy)
{
    static DWORD t0, n;
    static LONG srx, sry, six, siy;
    DWORD now = GetTickCount();
    if (!g_log) return;
    srx += rx; sry += ry; six += ix; siy += iy; n++;
    if (!t0) t0 = now;
    if (now - t0 >= 1000) {
        if ((srx || sry || six || siy) && g_logMouseLines < 300) {
            g_logMouseLines++;
            logf_("raton 1s: real(%ld,%ld) mando(%ld,%ld) lecturas=%lu", srx, sry, six, siy, n);
        }
        t0 = now; n = 0; srx = sry = six = siy = 0;
    }
}

static HRESULT WINAPI hkJoyGetDeviceState(void *self, DWORD cb, void *data);
static PFN_GetDeviceState oJoyGetDeviceState;
static HRESULT WINAPI hkGetDeviceState(void *self, DWORD cb, void *data)
{
    HRESULT hr = oGetDeviceState(self, cb, data);
    PadFrame f;
    Channel *c;
    if (self == g_joy && g_joy) {
        if (!g_logJoy++) logf_("Joystick leido por el juego via GetDeviceState (cb=%lu, hr=0x%lx)", cb, hr);
        if (data && cb >= 80) {
            int nj = eff_nativejoy();
            if (nj == 1) { fill_joystate((BYTE *)data, cb); hr = 0; }
            else if (nj == 0) { neutral_joystate((BYTE *)data, cb); hr = 0; }
        }
        dump_bindings();
        log_active_actions();
        return hr;
    }
    if (FAILED(hr) || !data || (self != g_kbd && self != g_mouse)) return hr;

    poll_pad();
    if (self == g_mouse) { dump_bindings(); log_active_actions(); }
    EnterCriticalSection(&g_cs);
    f = g_frame;
    c = get_channel(self, 0);
    LeaveCriticalSection(&g_cs);
    if (!c) return hr;

    if (self == g_kbd) {
        if (!g_logStateKbd++) logf_("Teclado leido via GetDeviceState (cb=%lu)", cb);
        if (cb >= 256) {
            BYTE *k = (BYTE *)data; int i;
            for (i = 0; i < 256; i++) k[i] |= f.keys[i];
        }
    } else {
        LONG dx, dy, dz;
        if (!g_logStateMouse++) logf_("Raton leido via GetDeviceState (cb=%lu)", cb);
        if (cb >= 16) {
            LONG *m = (LONG *)data;
            BYTE *b = (BYTE *)data + 12;
            int i, nb = cb >= 20 ? 8 : 4;
            channel_mouse_delta(c, &f, &dx, &dy, &dz);
            log_mouse(m[0], m[1], dx, dy);
            real_mouse(m[0], m[1]);
            for (i = 0; i < 5 && i < nb; i++) if (b[i] & 0x80) g_lastPad = 0;
            m[0] += dx; m[1] += dy; m[2] += dz;
            for (i = 0; i < 5 && i < nb; i++) b[i] |= f.mbtn[i];
        }
    }
    return hr;
}

static void push_evt(BYTE *base, DWORD stride, DWORD *n, DWORD cap, DWORD ofs, DWORD val, DWORD *seq)
{
    DIOBJDATA8 *e;
    if (*n >= cap) return;
    e = (DIOBJDATA8 *)(base + (*n) * stride);
    memset(e, 0, stride);
    e->dwOfs = ofs;
    e->dwData = val;
    e->dwTimeStamp = GetTickCount();
    e->dwSequence = (*seq)++;
    (*n)++;
}

static HRESULT WINAPI hkGetDeviceData(void *self, DWORD cbObj, DIOBJDATA8 *rgdod, DWORD *pdwInOut, DWORD flags)
{
    static DWORD seq = 0x40000000;
    DWORD cap = pdwInOut ? *pdwInOut : 0;
    HRESULT hr = oGetDeviceData(self, cbObj, rgdod, pdwInOut, flags);
    PadFrame f;
    Channel *c;
    DWORD n;
    BYTE *base = (BYTE *)rgdod;

    if (FAILED(hr) || !rgdod || !pdwInOut || (flags & DIGDD_PEEK) || cbObj < 16 ||
        (self != g_kbd && self != g_mouse)) return hr;

    poll_pad();
    EnterCriticalSection(&g_cs);
    f = g_frame;
    c = get_channel(self, 1);
    LeaveCriticalSection(&g_cs);
    if (!c) return hr;
    n = *pdwInOut;

    if (self == g_kbd) {
        int i;
        if (!g_logDataKbd++) logf_("Teclado leido via GetDeviceData (cbObj=%lu, cap=%lu)", cbObj, cap);
        for (i = 1; i < 256; i++) {
            if (f.keys[i] != c->lastKeys[i] && n < cap) {
                push_evt(base, cbObj, &n, cap, (DWORD)i, f.keys[i] ? 0x80 : 0, &seq);
                c->lastKeys[i] = f.keys[i];
            }
        }
    } else {
        LONG dx, dy, dz;
        int i;
        if (!g_logDataMouse++) logf_("Raton leido via GetDeviceData (cbObj=%lu, cap=%lu)", cbObj, cap);
        channel_mouse_delta(c, &f, &dx, &dy, &dz);
        {
            DWORD k; LONG rx = 0, ry = 0;
            for (k = 0; k < n; k++) {
                DIOBJDATA8 *e = (DIOBJDATA8 *)(base + k * cbObj);
                if (e->dwOfs == 0) rx += (LONG)e->dwData; else if (e->dwOfs == 4) ry += (LONG)e->dwData;
            }
            log_mouse(rx, ry, dx, dy);
            real_mouse(rx, ry);
            for (k = 0; k < n; k++) {
                DIOBJDATA8 *e = (DIOBJDATA8 *)(base + k * cbObj);
                if (e->dwOfs >= 12 && (e->dwData & 0x80)) g_lastPad = 0;
            }
        }
        if (dx) push_evt(base, cbObj, &n, cap, 0, (DWORD)dx, &seq);
        if (dy) push_evt(base, cbObj, &n, cap, 4, (DWORD)dy, &seq);
        if (dz) push_evt(base, cbObj, &n, cap, 8, (DWORD)dz, &seq);
        for (i = 0; i < 5; i++) {
            if (f.mbtn[i] != c->lastBtn[i] && n < cap) {
                push_evt(base, cbObj, &n, cap, 12 + i, f.mbtn[i] ? 0x80 : 0, &seq);
                c->lastBtn[i] = f.mbtn[i];
            }
        }
    }
    *pdwInOut = n;
    return hr;
}

/* El joystick usa otra clase de DirectInput (otra vtable): hook propio */
static HRESULT WINAPI hkJoyGetDeviceState(void *self, DWORD cb, void *data)
{
    HRESULT hr = oJoyGetDeviceState(self, cb, data);
    if (self == g_joy) {
        if (!g_logJoy++) logf_("Joystick leido por el juego via GetDeviceState (cb=%lu, hr=0x%lx)", cb, hr);
        if (data && cb >= 80) {
            int nj = eff_nativejoy();
            if (nj == 1) { fill_joystate((BYTE *)data, cb); hr = 0; }
            else if (nj == 0) { neutral_joystate((BYTE *)data, cb); hr = 0; }
        }
        dump_bindings();
        log_active_actions();
    }
    return hr;
}

static HRESULT WINAPI hkCreateDevice(void *self, const GUID * guid, void **dev, void * outer)
{
    HRESULT hr = oCreateDevice(self, guid, dev, outer);
    if (SUCCEEDED(hr) && dev && *dev) {
        void **vt = *(void ***)*dev;
        int isKbd = !memcmp(guid, &GUID_SysKeyboard_, sizeof(GUID));
        int isMouse = !memcmp(guid, &GUID_SysMouse_, sizeof(GUID));
        logf_("CreateDevice: %s -> %p", isKbd ? "teclado" : isMouse ? "raton" : "otro (joystick?)", *dev);
        if (isKbd) g_kbd = *dev;
        else if (isMouse) g_mouse = *dev;
        else g_joy = *dev;
        if (vt[9] != (void *)hkGetDeviceState) {
            if (!oGetDeviceState) {
                oGetDeviceState = (PFN_GetDeviceState)vt[9];
                oGetDeviceData  = (PFN_GetDeviceData)vt[10];
            }
            if (vt[9] == (void *)oGetDeviceState) {
                patch_ptr(&vt[9], (void *)hkGetDeviceState);
                patch_ptr(&vt[10], (void *)hkGetDeviceData);
                logf_("Hooks de GetDeviceState/GetDeviceData instalados (vtable %p)", vt);
            } else if (!isKbd && !isMouse && !oJoyGetDeviceState && vt[9] != (void *)hkJoyGetDeviceState) {
                oJoyGetDeviceState = (PFN_GetDeviceState)vt[9];
                patch_ptr(&vt[9], (void *)hkJoyGetDeviceState);
                logf_("Hook del joystick instalado (vtable propia %p)", vt);
            }
        }
    }
    return hr;
}

static HRESULT WINAPI hkDirectInput8Create(HINSTANCE inst, DWORD ver, const GUID * riid, LPVOID *out, void * outer)
{
    HRESULT hr = oDirectInput8Create(inst, ver, riid, out, outer);
    logf_("DirectInput8Create(ver=0x%lx) -> 0x%lx", ver, hr);
    if (SUCCEEDED(hr) && out && *out && !oCreateDevice) {
        void **vt = *(void ***)*out;
        oCreateDevice = (PFN_CreateDevice)vt[3];
        patch_ptr(&vt[3], (void *)hkCreateDevice);
    }
    return hr;
}

/* Reemplaza DINPUT8.dll!DirectInput8Create en la tabla de importaciones del exe */
static int hook_iat(void)
{
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    IMAGE_DATA_DIRECTORY *dir = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *imp;
    if (!dir->VirtualAddress) return 0;
    for (imp = (IMAGE_IMPORT_DESCRIPTOR *)(base + dir->VirtualAddress); imp->Name; imp++) {
        IMAGE_THUNK_DATA *nameT, *addrT;
        if (_stricmp((char *)(base + imp->Name), "dinput8.dll")) continue;
        nameT = (IMAGE_THUNK_DATA *)(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        addrT = (IMAGE_THUNK_DATA *)(base + imp->FirstThunk);
        for (; nameT->u1.AddressOfData; nameT++, addrT++) {
            IMAGE_IMPORT_BY_NAME *ibn;
            if (IMAGE_SNAP_BY_ORDINAL(nameT->u1.Ordinal)) continue;
            ibn = (IMAGE_IMPORT_BY_NAME *)(base + nameT->u1.AddressOfData);
            if (!strcmp((char *)ibn->Name, "DirectInput8Create")) {
                oDirectInput8Create = (PFN_DirectInput8Create)addrT->u1.Function;
                patch_ptr((void **)&addrT->u1.Function, (void *)hkDirectInput8Create);
                return 1;
            }
        }
    }
    return 0;
}

#include "mando.h"

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r)
{
    (void)r;
    if (reason == DLL_PROCESS_ATTACH) {
        char *slash;
        DisableThreadLibraryCalls(h);
        GetModuleFileNameA(h, g_dir, sizeof g_dir);
        slash = strrchr(g_dir, '\\');
        if (slash) slash[1] = 0;
        InitializeCriticalSection(&g_cs);
        QueryPerformanceFrequency(&g_qpf);
        load_config();
        {
            char ini[MAX_PATH];
            snprintf(ini, sizeof ini, "%sSniperElite.XInputPad.ini", g_dir);
            load_mando(ini);
        }
        logf_("SniperElite.XInputPad v1.0 cargado");
        logf_("Ajustes: LookSpeed=(%g,%g) curva=%g zonaMuertaDer=%g mover=%g caminar=%g gatillo=%g",
              g_lookSpeedX, g_lookSpeedY, g_lookCurve, g_deadzoneR, g_moveThresh, g_walkThresh, g_trigThresh);
        load_xinput();
        logf_(hook_iat() ? "Hook de DirectInput8Create instalado" : "ERROR: no se encontro DirectInput8Create en el exe");
        if (engine_check()) install_mando();
    }
    return TRUE;
}
