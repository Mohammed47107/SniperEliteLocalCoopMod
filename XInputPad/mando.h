/* Mejoras del mando dentro del motor del juego (SniperElite.exe de Steam). Lo incluye xinputpad.c.
 *   - menus, mapa, briefing y cinematicas con el mando
 *   - cruceta segun el contexto, ruleta de objetos y granadas como en la version de consola
 *   - vibracion
 *   - iconos de los botones en los avisos */
#define G32(a)        (*(volatile DWORD *)(a))
#define G8(a)         (*(volatile BYTE *)(a))
#define VT(o, i)      ((*(void ***)(o))[i])
#define A_DEVICE      0x7a3454   /* IDirect3DDevice8 */
#define A_LOCALS      0x7adb10   /* jugadores locales (array de punteros) */
#define A_NLOCALS     0x7adb14
#define A_MENU        0x7adb1a   /* menu en partida (pausa, mapa) */
typedef ULONG (WINAPI *PFN_RELEASE)(void *);

/* [Mando] del .ini */
static int g_leanFix = 1, g_leanInv, g_padMenus = 1, g_padNade = 1;
static int g_itemsMs = 2500;           /* RuletaMs: cierre automatico de la ruleta; 0 = nunca */
static int g_itemsPS2 = 1, g_itemsOk;  /* ObjetosComoPS2; enganche puesto */
static int g_icons = 1;                /* Iconos: 0 = no, 1 = PlayStation, 2 = Xbox */
static int g_icons1 = 1;               /* IconosUnJugador: 0 = nunca, 1 = si se usa el mando, 2 = siempre */
static int g_rumble = 100, g_padIdx = -1;   /* Vibracion en %; mando encontrado */

static const char MANDO_INI[] =
    "\n[Mando]\n"
    "Iconos=1              ; botones en los avisos del juego: 1 = PlayStation, 2 = Xbox, 0 = desactivado\n"
    "IconosUnJugador=1     ; en un jugador: 1 = iconos si usas el mando y teclas si usas el teclado, 2 = siempre iconos, 0 = nunca\n"
    "Vibracion=100         ; fuerza de la vibracion en % (0 = sin vibracion)\n"
    "MenusConMando=1       ; menus y mapa con el mando: cruceta o stick, A = aceptar, B = volver, Start = saltar cinematicas\n"
    "ObjetosComoPS2=1      ; ruleta de objetos con la cruceta: izquierda/derecha abren y eligen, arriba/abajo cierran (0 = macro antigua)\n"
    "RuletaMs=2500         ; la ruleta se cierra sola tras este tiempo sin tocarla, si no eliges nada (0 = no se cierra)\n"
    "CrucetaPorContexto=1  ; en la mira: arriba/abajo = zoom, izquierda/derecha = inclinarse\n"
    "InclinarInvertido=0   ; 1 = si se inclina hacia el lado contrario\n"
    "GranadasConAccion=1   ; con una granada en la mano, el boton de accion (Y / Triangulo) es el segundo lanzamiento\n";
static void load_mando(const char *ini)
{
    char v[8];
    GetPrivateProfileStringA("Mando", "Iconos", "", v, sizeof v, ini);
    if (!v[0]) {                             /* .ini de una version anterior: se anade la seccion, sin tocar lo demas */
        FILE *f = fopen(ini, "a");
        if (f) { fputs(MANDO_INI, f); fclose(f); }
    }
    g_leanFix  = GetPrivateProfileIntA("Mando", "CrucetaPorContexto", 1, ini);
    g_leanInv  = GetPrivateProfileIntA("Mando", "InclinarInvertido", 0, ini);
    g_padNade  = GetPrivateProfileIntA("Mando", "GranadasConAccion", 1, ini);
    g_itemsPS2 = GetPrivateProfileIntA("Mando", "ObjetosComoPS2", 1, ini);
    g_itemsMs  = GetPrivateProfileIntA("Mando", "RuletaMs", 2500, ini);
    g_padMenus = GetPrivateProfileIntA("Mando", "MenusConMando", 1, ini);
    g_rumble   = GetPrivateProfileIntA("Mando", "Vibracion", 100, ini);
    g_icons    = GetPrivateProfileIntA("Mando", "Iconos", 1, ini);
    g_icons1   = GetPrivateProfileIntA("Mando", "IconosUnJugador", 1, ini);
    if (g_icons < 0 || g_icons > 2) g_icons = 1;
    if (g_rumble < 0) g_rumble = 0;
    if (g_rumble > 200) g_rumble = 200;
}

/* ---- Cruceta del jugador 2 segun lo que hace ----
 * Dentro de la mira o los prismaticos (vista 0 o 1), 0x56a78e lee las ranuras 40 y 41 de los controles como
 * "inclinarse" (0x5ea5f0). En el mando estaban en arriba/abajo, que ahi tambien es el zoom (22 y 23).
 * Ahora: en la mira, arriba/abajo = zoom e izquierda/derecha = inclinarse; fuera, arriba/abajo = arma e
 * izquierda/derecha = objeto.
 * Botones del motor: 0x1cf = cruceta izquierda, 0x1d0 = derecha. */
#define BTN_LEFT  0x1cf
#define BTN_RIGHT 0x1d0
static BYTE *local2(void)
{
    void **l = (void **)G32(A_LOCALS);
    return G32(0x7e33b0) == 2 && G32(A_NLOCALS) == 2 && l ? (BYTE *)l[1] : NULL;
}
static int p2_optic(void)
{
    BYTE *p = local2(), *cam = p ? *(BYTE **)(p + 0x64) : NULL;
    return cam && *(DWORD *)(cam + 4) <= 1;
}
/* menu navegable (portada, pausa, avisos). El mapa y la pantalla de objetivos van aparte (0x4ae290) */
static int menu_open(void) { return !G8(0x7adb2d) || (G8(A_MENU) && G8(0x7b84b8)); }
static int map_open(void)  { return G8(0x7adb2d) && G8(A_MENU) && !G8(0x7b84b8) && G32(0x757520) == 2; }
static int briefing(void)  { return G32(0x7ad3f4) == 5; }     /* fase "briefing" de la partida (0x49f2f0) */
static int cutscene(void)  { return G8(0x768be4); }
/* 1 = la cruceta izquierda/derecha del jugador 2 llega tal cual, sin la macro del inventario */
static int dpad_raw(void)
{
    return (g_itemsPS2 && g_itemsOk) || (g_leanFix && p2_optic()) || (g_padMenus && (menu_open() || map_open() || briefing()));
}
/* controles propios del jugador 2 en el mando (los pone el coop); NULL si comparte los del jugador 1 */
static DWORD *p2_controls(void)
{
    BYTE *p = local2();
    DWORD *c = p ? *(DWORD **)(p + 0x30) : NULL;
    return c && c != (DWORD *)0x818bf0 && c[18] >= 0x1c1 && c[18] <= 0x1d0 ? c : NULL;
}
/* ---- Quien lleva el mando ----
 * Las mejoras del mando (vibracion, inclinarse, granadas) valen solo para el jugador que devuelve pad_player():
 *  - coop local: el jugador 2 si tiene controles de mando; el jugador 1 nunca
 *  - un jugador: el unico que hay, y solo mientras lo ultimo que se uso fue el mando
 *  - si no, NULL: nadie */
typedef struct { DWORD packet; WORD btn; BYTE lt, rt; SHORT lx, ly, rx, ry; } XST;
static int read_pad(XST *st);
static BYTE *solo_pad_player(void)
{
    BYTE **l = (BYTE **)G32(A_LOCALS);
    if (G32(A_NLOCALS) != 1 || !l || !l[0] || !*(DWORD **)(l[0] + 0x30)) return NULL;
    return pad_in_use() ? l[0] : NULL;
}
static BYTE *pad_player(void)
{
    if (G32(A_NLOCALS) > 1) return p2_controls() ? local2() : NULL;
    return solo_pad_player();
}
static int key_down(DWORD k) { return ((char (__cdecl *)(DWORD))0x622230)(k) != 0; }
typedef void (__fastcall *PFN_LEAN)(void *, void *, DWORD, DWORD);
static void __fastcall hkLean(void *self, void *unused, DWORD a41, DWORD a40)
{
    DWORD *c = *(DWORD **)((BYTE *)self - 0x190 + 0x30);
    if (c && c == p2_controls() && (BYTE *)self - 0x190 == local2()) {
        int l = key_down(BTN_LEFT), r = key_down(BTN_RIGHT);
        a40 = g_leanInv ? l : r;             /* ranura 40 = '.' en el teclado, 41 = ',' */
        a41 = g_leanInv ? r : l;
        ((PFN_LEAN)0x5ea5f0)(self, unused, a41, a40);
        return;
    }
    if (g_leanFix && c && (BYTE *)self - 0x190 == solo_pad_player()) {
        XST st;                              /* un jugador con el mando: izquierda/derecha = inclinarse */
        if (read_pad(&st)) {
            int l = (st.btn & 4) != 0, r = (st.btn & 8) != 0;
            if (st.btn & 3) a40 = a41 = 0;   /* arriba/abajo son el zoom, aunque su tecla sea la misma */
            if (g_leanInv ? l : r) a40 = 1;
            if (g_leanInv ? r : l) a41 = 1;
        }
    }
    if (c && c[40] && (c[40] == c[22] || c[40] == c[23])) a40 = 0;
    if (c && c[41] && (c[41] == c[22] || c[41] == c[23])) a41 = 0;
    ((PFN_LEAN)0x5ea5f0)(self, unused, a41, a40);
}

/* cambio temporal de una ranura de controles del jugador 2 (el coop puede volver a llenar el bloque) */
typedef struct { int slot; DWORD val, saved; int on; } OVR;
static void override(DWORD *c, OVR *o, int on, DWORD val)
{
    if (on) {
        if (!o->on || c[o->slot] != o->val) { o->saved = c[o->slot]; o->on = 1; }
        o->val = val; c[o->slot] = val;
    } else if (o->on) {
        if (c[o->slot] == o->val) c[o->slot] = o->saved;
        o->on = 0;
    }
}

/* Granadas, piedras y demas arrojables: en PC hay dos lanzamientos, clic izquierdo (ranura 18) y derecho (53).
 * En PS2 eran R1 y Triangulo, el boton de accion. Con un arrojable en la mano, el boton de accion pasa a ser
 * el segundo lanzamiento, salvo si el juego ofrece una accion ahi mismo (puerta, companero...). Lo que valga
 * al pulsar se mantiene hasta soltar. */
static int throwable(BYTE *p)                 /* el jugador tiene en la mano algo que se lanza */
{
    BYTE *ws = *(BYTE **)(p + 0x34);
    int hand, item;
    if (!ws) return 0;
    hand = ((int (__thiscall *)(void *, int))0x513f90)(ws + 0x5c, 2);
    item = ((int (__thiscall *)(void *, int))0x513f90)(ws + 0x5c, 1);
    return ((char (__cdecl *)(int))0x511cb0)(hand) || item == 0x12;
}
/* un jugador con el mando: Triangulo llega como las teclas de accion y bajar el arma (XInputPad). Al lanzar se quitan
 * de la lectura y se pulsa el segundo lanzamiento. No se tocan los controles guardados del jugador. */
static void solo_throw(void)
{
    static int throwing, active; static DWORD until; static BYTE *last;
    BYTE *p = solo_pad_player(), *cam;
    DWORD *c, now = GetTickCount(); XST st; int y, k;
    static const BYTE mute[2] = {8, 35};
    if (p != last) { last = p; throwing = active = 0; until = now; }
    if (!g_padNade || !p || G8(A_MENU) || !G8(0x7adb2d) || !read_pad(&st)) { throwing = active = 0; until = now; return; }
    c = *(DWORD **)(p + 0x30); cam = *(BYTE **)(p + 0x64);
    y = (st.btn & 0x8000) != 0;
    if (!y) {
        int nade = throwable(p) && !(cam && *(DWORD *)(cam + 4) <= 1);
        BYTE *a = *(BYTE **)(p + 0x6c);
        throwing = nade && !(a && a[6]);     /* si el juego ofrece una accion ahi, manda la accion */
        active = 0;
    } else if (throwing) { active = 1; until = now + 200; }
    if (active && throwable(p) && c[53] && c[53] < 0x215) G8(0x7685e8 + c[53]) = 1;
    if (active || (LONG)(until - now) > 0)   /* la tecla simulada llega y se suelta algo despues que el boton */
        for (k = 0; k < 2; k++) if (c[mute[k]] && c[mute[k]] < 0x215) G8(0x7685e8 + c[mute[k]]) = 0;
}
static void update_p2_controls(void)
{
    static OVR next = {40}, prev = {41}, inv = {9}, act = {8}, low = {35}, alt = {53};
    static DWORD *last;
    static int throwing;
    DWORD *c = p2_controls(), btn;
    BYTE *p = local2(), *ws;
    int nade = 0, avail = 0;
    if (c != last) { next.on = prev.on = inv.on = act.on = low.on = alt.on = throwing = 0; last = c; }
    if (!c) return;
    if (g_itemsPS2 && g_itemsOk) {           /* ruleta de objetos como en PS2: ver hkInvKey */
        override(c, &inv, 1, 0);
        override(c, &next, 1, BTN_RIGHT);
        override(c, &prev, 1, BTN_LEFT);
    } else override(c, &inv, g_leanFix && p2_optic() && (inv.on || c[9] == BTN_LEFT), 0);  /* izquierda: inclinarse, no inventario */
    ws = *(BYTE **)(p + 0x34);
    if (g_padNade && ws && !p2_optic()) nade = throwable(p);
    if (*(BYTE **)(p + 0x6c)) avail = (*(BYTE **)(p + 0x6c))[6];
    btn = act.on ? act.saved : c[8];
    if (btn < 0x1c1 || btn > 0x1d0) nade = 0;
    if (!nade) throwing = 0;
    else if (!G8(0x7685e8 + btn)) throwing = !avail;
    override(c, &alt, throwing, btn);
    override(c, &act, throwing, 0);
    override(c, &low, throwing, 0);
}

/* ---- Menus con el mando ----
 * Los menus conservan la navegacion de consola (0x4d6d30), pero en PC solo la activan flechas, Enter y Esc
 * (tabla 0x75ea38). Tras leer teclado, raton y mando (0x40ac10), se anaden esas teclas segun el mando. */
static int read_pad(XST *st)
{
    static DWORD next;
    int i;
    if (!pXInputGetState) return 0;
    if (g_padIndex >= 0 && g_padIndex < 4) { g_padIdx = pXInputGetState(g_padIndex, (XSTATE *)st) == 0 ? g_padIndex : -1; return g_padIdx >= 0; }
    if (g_padIdx >= 0 && pXInputGetState(g_padIdx, (XSTATE *)st) == 0) return 1;
    g_padIdx = -1;
    if ((LONG)(GetTickCount() - next) < 0) return 0;      /* buscar mandos desconectados es lento */
    for (i = 0; i < 4; i++) if (pXInputGetState(i, (XSTATE *)st) == 0) { g_padIdx = i; return 1; }
    next = GetTickCount() + 2000;
    return 0;
}
/* Cinematicas: 0x4a272d las salta con la ranura 36 de los controles de cualquiera de los jugadores */
static void skip_cutscene(void)
{
    BYTE **l = (BYTE **)G32(A_LOCALS);
    int i, n = (int)G32(A_NLOCALS);
    for (i = 0; l && i < n && i < 4; i++) {
        DWORD *c = l[i] ? *(DWORD **)(l[i] + 0x30) : NULL;
        if (c && c[36] && c[36] < 0x215) G8(0x7685e8 + c[36]) = 1;
    }
}
static void menu_keys(void)
{
    /* arriba, abajo, izquierda, derecha, A = Enter, B = Esc */
    static const WORD key[6] = {0x126, 0x128, 0x125, 0x127, 0x0d, 0x1b};
    static DWORD at[6]; static BYTE prev[6], prevStart;
    XST st; BYTE now[6], start = 0; DWORD t = GetTickCount();
    int i, brief = briefing(), open = menu_open() || brief;
    memset(now, 0, sizeof now);
    if (read_pad(&st)) {
        now[0] = (st.btn & 1) || st.ly > 19000;  now[1] = (st.btn & 2) || st.ly < -19000;
        now[2] = (st.btn & 4) || st.lx < -19000; now[3] = (st.btn & 8) || st.lx > 19000;
        now[4] = (st.btn & 0x1000) != 0;         now[5] = (st.btn & 0x2000) != 0;
        start = (st.btn & 0x10) != 0;
    }
    for (i = 0; i < 6; i++) {
        int hit = 0;
        if (now[i] && !prev[i]) { hit = 1; at[i] = t + 400; }
        else if (now[i] && i < 4 && (LONG)(t - at[i]) >= 0) { hit = 1; at[i] = t + 130; }   /* repetir al mantener */
        prev[i] = now[i];
        if (brief && i < 2) hit = now[i];        /* el texto del briefing se mueve mientras se mantiene */
        if (brief && i == 5) hit = 0;
        if (hit && open) G8(0x7685e8 + key[i]) = 1;
    }
    if (start && !prevStart) {
        if (brief) G8(0x7685e8 + 0x0d) = 1;      /* briefing: Start vale como A (Enter) */
        else if (cutscene()) skip_cutscene();
    }
    prevStart = start;
}
/* Mapa y objetivos: 0x4ae290 lee dos tablas de 22 botones, una por mando (0x7b71c8 y 0x7b7220) */
static void map_controls(void)
{
    volatile DWORD *m = (volatile DWORD *)0x7b7220;
    if (!map_open() || !p2_controls()) return;
    m[0] = BTN_RIGHT; m[2] = BTN_LEFT;   /* cruceta: pestana siguiente / anterior */
    m[6] = 0x1c2;                    /* B: cerrar (tambien el boton de mapa) */
    m[8] = 0x1cb; m[10] = 0x1cc;     /* LT / RT: alejar / acercar */
    m[13] = 0x1cd; m[15] = 0x1ce;    /* cruceta: subir / bajar el texto */
    m[18] = 3; m[19] = 4;            /* stick izquierdo: mover el mapa */
    m[20] = 0x1c9; m[21] = 0x1ca;    /* L3 / R3: centrar en el objetivo / en el jugador */
}
static void rumble_tick(void);
static void __cdecl after_input(void)        /* final de 0x40ac10, cada vez que el juego lee los controles */
{
    if (g_padMenus) { menu_keys(); map_controls(); }
    update_p2_controls();
    solo_throw();
    if (g_rumble > 0) rumble_tick();
}

/* ---- Ruleta de objetos ----
 * Gestor de objetos en local+0x154: +4 = ruleta abierta, +5 = objeto elegido en la mano, +0xc = segundos que quedan.
 * 0x62a360 decide si se ha pedido abrir o cerrar. En PC es una tecla que alterna, y con un objeto ya en la mano lo
 * guarda y vuelve al arma: por eso no servia cerrar la ruleta "pulsandola" al cabo de un rato. Con el mando se usan
 * las reglas de la version de consola: izquierda/derecha abren y pasan objetos, arriba/abajo cierran, se cierra sola si
 * no se usa (RuletaMs; en PS2 eran 5 s) y el tiempo nunca quita el objeto de la mano. *keep = 1: cerrar conservando el objeto. */
typedef int (__fastcall *PFN_INVKEY)(BYTE *, void *, BYTE *);
static int key_edge(DWORD k) { return k && k < 0x215 && G8(0x7685e8 + k) && !G8(0x7683d0 + k); }
/* n = jugador; held = cruceta izquierda o derecha pulsada */
static int inv_rules(int n, BYTE *self, int side, int held, int updown, BYTE *keep)
{
    static DWORD used[2]; static int logs;
    BYTE *m = self + 0x154, *ws = *(BYTE **)(self + 0x34);
    DWORD now = GetTickCount();
    if (!m[4] || side || held) used[n] = now;
    if (side && !m[4] && !m[5]) return 1;                     /* abrir; el juego pasa de objeto en el mismo fotograma */
    if (updown && (m[4] || m[5])) return 1;                   /* cerrar o volver al arma */
    if (g_itemsMs > 0 && m[4] && now - used[n] >= (DWORD)g_itemsMs) {
        /* con un objeto aun en la mano (se eligio antes de volver a abrirla) se cierra conservandolo; si no, como arriba/abajo */
        int type = ws ? ((int (__thiscall *)(void *))0x517ff0)(ws) : 0;
        *keep = ((int (__cdecl *)(int))0x511240)(type) == 1;
        used[n] = now;
        if (logs < 10) { logs++; logf_("ruleta: jugador %d, cierre automatico (en la mano %d, objeto %d, contador del juego %.1f)", n + 1, type, *keep, *(float *)(m + 0xc)); }
        return 1;
    }
    return 0;
}
static int __fastcall hkInvKey(BYTE *self, void *unused, BYTE *keep)
{
    static BYTE pl, pr, byPad; static DWORD udAt;
    BYTE *m = self + 0x154, **l = (BYTE **)G32(A_LOCALS);
    DWORD *c = *(DWORD **)(self + 0x30);
    int r = ((PFN_INVKEY)0x62a360)(self, unused, keep) & 0xff;
    if (r || !c) return r;
    if (self == local2() && c == p2_controls())
        return inv_rules(1, self, key_edge(BTN_LEFT) || key_edge(BTN_RIGHT), G8(0x7685e8 + BTN_LEFT) || G8(0x7685e8 + BTN_RIGHT),
                         key_edge(c[12]) || key_edge(c[13]), keep);
    if (l && G32(A_NLOCALS) == 1 && self == l[0] && pad_emulating()) {
        XST st; int L = 0, R = 0, side, ud; DWORD now = GetTickCount();
        if (read_pad(&st)) { L = (st.btn & 4) != 0; R = (st.btn & 8) != 0; if (st.btn & 3) udAt = now; }
        side = (L && !pl) || (R && !pr);
        pl = L; pr = R;
        if (!m[4] && !m[5]) byPad = 0;
        if (side) byPad = 1;
        /* arriba/abajo llegan como tecla (la misma que pasa objetos); se distinguen porque se ha pulsado la cruceta */
        ud = now - udAt < 200 && (key_edge(c[12]) || key_edge(c[13]) || key_edge(c[40]) || key_edge(c[41]));
        r = side || ud || byPad ? inv_rules(0, self, side, L || R, ud, keep) : 0;
        /* pasar de objeto: la tecla del juego se pulsa aqui, solo con la ruleta abierta o un objeto en la mano */
        if ((side && r) || (!r && (m[4] || m[5]))) {
            if (R && c[40] && c[40] < 0x215) G8(0x7685e8 + c[40]) = 1;
            if (L && c[41] && c[41] < 0x215) G8(0x7685e8 + c[41]) = 1;
        }
        return r;
    }
    return 0;
}
/* 1 = la ruleta se maneja aqui, sin la macro antigua */
static int items_handled(void) { return g_itemsPS2 && g_itemsOk; }

static float *entity_pos(BYTE *e)
{
    BYTE *b = e + *(int *)(*(BYTE **)(e + 4) + 8) + 4;
    return ((float *(__thiscall *)(void *))VT(b, 1))(b);
}

/* ---- Vibracion del mando (del jugador que lo lleva, pad_player) ----
 * El juego no conserva nada de la vibracion de PS2, asi que se deduce de lo que pasa en la partida:
 *  - disparo: bajan las balas del cargador del arma en la mano (como las lee el HUD, 0x5055e0) con el boton pulsado
 *  - dano: baja la salud del personaje
 *  - explosion: 0x526382 la crea en una posicion con un radio; cuanto mas cerca, mas fuerte
 * El hilo del juego solo apunta los efectos; un hilo aparte mueve los motores, para que siempre se apaguen a tiempo
 * aunque el juego se quede cargando. */
typedef struct { float lo, hi; DWORD t0, len; int fade; } RUM;     /* lo = motor grave, hi = agudo (0..1) */
static RUM g_rum[8];
static CRITICAL_SECTION g_rumCs;
static volatile int g_rumOn;            /* 1 = el jugador del mando esta jugando (ni pausa ni cinematica) */
static float g_p2Pos[3];
static int g_rumLogs;
typedef struct { WORD lo, hi; } XVIB;

static void rumble(float lo, float hi, DWORD len, int fade)
{
    int i, best = 0;
    DWORD now = GetTickCount();
    if (!g_rumOn) return;
    EnterCriticalSection(&g_rumCs);
    for (i = 0; i < 8; i++) {
        if (now - g_rum[i].t0 >= g_rum[i].len) { best = i; break; }
        if (g_rum[i].t0 < g_rum[best].t0) best = i;
    }
    g_rum[best].lo = lo; g_rum[best].hi = hi; g_rum[best].t0 = now; g_rum[best].len = len; g_rum[best].fade = fade;
    LeaveCriticalSection(&g_rumCs);
}
static DWORD WINAPI rumble_thread(LPVOID arg)
{
    DWORD (WINAPI *set)(DWORD, XVIB *) = arg;
    XVIB last = {0, 0};
    int lastIdx = -1;
    for (;;) {
        float lo = 0.f, hi = 0.f, k = g_rumble / 100.f;
        XVIB v; int i, idx = g_padIdx;
        DWORD now = GetTickCount();
        Sleep(10);
        EnterCriticalSection(&g_rumCs);
        for (i = 0; i < 8; i++) {
            DWORD e = now - g_rum[i].t0;
            float f = 1.f;
            if ((LONG)e < 0) e = 0;
            if (!g_rumOn) g_rum[i].len = 0;
            if (e >= g_rum[i].len) continue;
            if (g_rum[i].fade) f = 1.f - (float)e / g_rum[i].len;
            if (g_rum[i].lo * f > lo) lo = g_rum[i].lo * f;
            if (g_rum[i].hi * f > hi) hi = g_rum[i].hi * f;
        }
        LeaveCriticalSection(&g_rumCs);
        lo *= k; hi *= k;
        v.lo = (WORD)((lo > 1.f ? 1.f : lo) * 65535.f);
        v.hi = (WORD)((hi > 1.f ? 1.f : hi) * 65535.f);
        if (idx < 0) { lastIdx = -1; continue; }
        if (idx == lastIdx && v.lo == last.lo && v.hi == last.hi) continue;
        if (set(idx, &v) == 0) { last = v; lastIdx = idx; }
    }
    return 0;
}
static int rumble_start(void)           /* 1 = lista */
{
    static int state;
    static const char *const dll[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"};
    HMODULE m = NULL;
    void *set;
    int i;
    if (state) return state > 0;
    state = -1;
    for (i = 0; i < 3 && !m; i++) m = GetModuleHandleA(dll[i]);
    set = m ? (void *)GetProcAddress(m, "XInputSetState") : NULL;
    if (set) {
        HANDLE h;
        InitializeCriticalSection(&g_rumCs);
        h = CreateThread(NULL, 0, rumble_thread, set, 0, NULL);
        if (h) { CloseHandle(h); state = 1; }
    }
    logf_("vibracion: %s", state > 0 ? "lista" : "NO disponible");
    return state > 0;
}

/* arma en la mano (o la ametralladora fija) y sus balas en el cargador, como el contador del HUD */
static BYTE *hand_weapon(BYTE *ws, int *type, int *clip)
{
    BYTE *w = NULL, *nest = *(BYTE **)(ws + 0x6c), *hands = *(BYTE **)(ws + 0x68);
    if (nest) w = ((BYTE *(__thiscall *)(void *))VT(nest, 3))(nest);
    if (!w && hands) w = ((BYTE *(__thiscall *)(void *))VT(hands, 3))(hands);
    if (!w) return NULL;
    *type = *(int *)(w + 0xc);
    if (*type == 0x23 || *type == 0x11) return NULL;
    if (((char (__thiscall *)(void *))VT(w, 0x13))(w)) *clip = ((int (__thiscall *)(void *))0x514dd0)(w);
    else *clip = ((int (__thiscall *)(void *))VT(w, 0x11))(w);
    return w;
}
static void rumble_shot(int type)
{
    switch (type) {
    case 19: case 20: case 21: case 31: case 32: rumble(0.85f, 0.9f, 190, 1); break;    /* fusiles */
    case 22: case 23: rumble(0.35f, 0.65f, 110, 1); break;                             /* pistolas */
    case 24: case 25: rumble(0.40f, 0.55f, 90, 0); break;                              /* subfusiles */
    case 26: case 27: rumble(0.65f, 0.70f, 100, 0); break;                             /* ametralladoras */
    case 8: case 29: rumble(1.0f, 1.0f, 350, 1); break;                                /* lanzacohetes */
    }
}
static void rumble_tick(void)
{
    static BYTE *weapon, *body, *who;
    static int clip, type;
    static DWORD fired;
    static float hp, hpMax;
    BYTE *p = pad_player(), *ws = p ? *(BYTE **)(p + 0x34) : NULL, *w, *e;
    DWORD *c = p ? *(DWORD **)(p + 0x30) : NULL, now = GetTickCount();
    XST st;
    int n = 0, t = 0;
    float h, *pos;
    if (p != who) { who = p; weapon = body = NULL; }
    if (!ws || !c || !G8(0x7adb2d) || G8(A_MENU) || cutscene()) { g_rumOn = 0; weapon = body = NULL; return; }
    if (!g_padMenus) read_pad(&st);      /* con los menus activados ya se leyo */
    if (g_padIdx < 0 || !rumble_start()) { g_rumOn = 0; return; }
    g_rumOn = 1;

    if (key_down(c[18])) fired = now;
    w = hand_weapon(ws, &t, &n);
    if (w && w == weapon && t == type && n < clip && clip - n <= 3 && now - fired < 400) {
        rumble_shot(t);
        if (g_rumLogs < 12) { g_rumLogs++; logf_("vibracion: disparo, arma %d, quedan %d", t, n); }
    }
    weapon = w; type = t; clip = n;

    e = ((BYTE *(__thiscall *)(void *, DWORD, int))0x464d00)((void *)0x75a4e4, *(DWORD *)(ws + 4), 1);
    if (!e) { body = NULL; return; }
    h = *(float *)(e + *(int *)(*(BYTE **)(e + 4) + 8) + 0x30);
    if (e != body) { body = e; hp = hpMax = h; }
    if (h > hpMax) hpMax = h;
    if (hp > 0.f && hpMax > 0.f && hp - h > hpMax * 0.01f) {      /* perdidas minimas y continuas: no */
        float k = (hp - h) / hpMax * 3.f;
        if (k > 1.f) k = 1.f;
        if (h <= 0.f) rumble(1.f, 1.f, 700, 1);
        else rumble(0.5f + 0.5f * k, 0.4f + 0.5f * k, 260, 1);
        if (g_rumLogs < 12) { g_rumLogs++; logf_("vibracion: dano %.2f de %.2f", hp - h, hpMax); }
    }
    hp = h;
    pos = entity_pos(e);
    if (pos) { g_p2Pos[0] = pos[0]; g_p2Pos[1] = pos[1]; g_p2Pos[2] = pos[2]; }
}
/* 0x523970(posicion, radio, id): aviso de explosion. El coop puede haber cambiado antes esa llamada: se sigue por la suya */
typedef int (__cdecl *PFN_EXPLO)(float *, float, DWORD);
static PFN_EXPLO oExplosion;
static int g_exploLogs;
static int __cdecl hkExplosion(float *pos, float radius, DWORD id)
{
    if (g_rumOn && pos && radius > 0.f) {
        float x = pos[0] - g_p2Pos[0], y = pos[1] - g_p2Pos[1], z = pos[2] - g_p2Pos[2];
        float k = 1.f - sqrtf(x*x + y*y + z*z) / (radius * 2.5f);
        if (k > 0.05f) {
            rumble(0.25f + 0.75f * k, 0.8f * k, 350 + (DWORD)(450.f * k), 1);
            if (g_exploLogs < 12) { g_exploLogs++; logf_("vibracion: explosion a %.0f m (radio %.0f)", (1.f - k) * radius * 2.5f, radius); }
        }
    }
    return oExplosion(pos, radius, id);
}

/* ---- Instalacion ---- */
/* callAt: posicion de un "call rel32" dentro de los bytes copiados (-1 = ninguno) */
static void *detour(DWORD addr, void *hook, int len, int callAt)
{
    BYTE *src = (BYTE *)addr, *tr;
    DWORD old;
    tr = VirtualAlloc(NULL, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tr) return NULL;
    memcpy(tr, src, len);
    if (callAt >= 0) *(DWORD *)(tr + callAt + 1) += (DWORD)src - (DWORD)tr;
    tr[len] = 0xE9; *(DWORD *)(tr + len + 1) = (DWORD)(src + len) - (DWORD)(tr + len + 5);
    VirtualProtect(src, len, PAGE_EXECUTE_READWRITE, &old);
    src[0] = 0xE9; *(DWORD *)(src + 1) = (DWORD)hook - (DWORD)(src + 5);
    memset(src + 5, 0x90, len - 5);
    VirtualProtect(src, len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), src, len);
    return tr;
}

/* ---- Iconos de los botones en los avisos ----
 * Los avisos piden el nombre de la tecla del jugador a 0x628990; para los botones del mando daba "?".
 * El motor conserva los iconos dentro del texto de las consolas: caracteres 0xe801-0xefff, con su ancho (0x4a0e10)
 * y su dibujo (0x4a0c40). En PC solo hay los del informe (0xea01-0xea12). Se anaden 0xeb01 + n para el boton n. */
#include "iconos.h"
#define ICON_CH 0xeb01
static int is_icon(DWORD ch) { ch &= 0xffff; return ch >= ICON_CH && ch < ICON_CH + 16; }

typedef const WCHAR *(__cdecl *PFN_KEYNAME)(DWORD, DWORD);
static PFN_KEYNAME oKeyName;
static const WCHAR *__cdecl hkKeyName(DWORD code, DWORD quoted)
{
    static WCHAR s[16][2];
    int n = -1;
    if (code >= 0x1c1 && code <= 0x1d0) n = code - 0x1c1;
    else if (g_icons1 && (DWORD)__builtin_return_address(0) != 0x4c04d5) {
        /* un jugador: el mando simula el teclado y se muestra el boton que hace de esa tecla. En coop
         * local da -1. Salvo en el menu de configurar los controles (0x4c04d0), que muestra teclas */
        n = pad_button_for_key(code, g_icons1 == 2);
    }
    if (n >= 0 && n < 16) { s[n][0] = (WCHAR)(ICON_CH + n); return s[n]; }
    return oKeyName(code, quoted);
}
/* alto del icono para una linea de texto de ese alto */
static float icon_h(float line) { return line * 1.15f; }
typedef float (__cdecl *PFN_ICONW)(DWORD, float);
static PFN_ICONW oIconW;
static float __cdecl hkIconW(DWORD ch, float scale)
{
    BYTE **fonts = (BYTE **)G32(0x76898c), *f;
    if (!is_icon(ch)) return oIconW(ch, scale);
    f = fonts ? fonts[G32(0x768994)] : NULL;
    return f ? icon_h(*(float *)(f + 4) * scale) * g_iconCell[(ch & 0xffff) - ICON_CH].w : 0.f;
}
static void *g_iconTex;                 /* IDirect3DTexture8 */
static int icon_texture(void)
{
    static void *dev; static int failed;
    static DWORD px[2][ATLAS_W * ATLAS_H];
    typedef HRESULT (WINAPI *PFN_CT)(void *, UINT, UINT, UINT, DWORD, DWORD, DWORD, void **);
    typedef HRESULT (WINAPI *PFN_LR)(void *, UINT, void *, const RECT *, DWORD);
    typedef HRESULT (WINAPI *PFN_UL)(void *, UINT);
    void *d = (void *)G32(A_DEVICE), *t = NULL;
    int lv, i, j, w = ATLAS_W, h = ATLAS_H;
    HRESULT hr;
    if (g_iconTex && d == dev) return 1;
    if (!d || (failed && d == dev)) return 0;
    dev = d; g_iconTex = NULL; failed = 1;
    if (!ico_atlas(px[0], g_icons == 1)) { logf_("iconos: no se pudieron dibujar"); return 0; }
    hr = ((PFN_CT)VT(d, 20))(d, w, h, 3, 0, 21 /* A8R8G8B8 */, 1 /* MANAGED */, &t);
    if (FAILED(hr) || !t) { logf_("iconos: CreateTexture %08lx", hr); return 0; }
    for (lv = 0; lv < 3; lv++) {
        struct { int pitch; BYTE *bits; } lk;
        DWORD *a = px[lv & 1], *b = px[~lv & 1];
        if (FAILED(((PFN_LR)VT(t, 16))(t, lv, &lk, NULL, 0))) { ((PFN_RELEASE)VT(t, 2))(t); return 0; }
        for (j = 0; j < h; j++) memcpy(lk.bits + j * lk.pitch, a + j * w, w * 4);
        ((PFN_UL)VT(t, 17))(t, lv);
        for (j = 0; j < h / 2; j++) for (i = 0; i < w / 2; i++) {     /* siguiente tamano: media con peso por opacidad */
            DWORD q[4] = {a[2*j*w + 2*i], a[2*j*w + 2*i + 1], a[(2*j+1)*w + 2*i], a[(2*j+1)*w + 2*i + 1]};
            DWORD al = 0, R = 0, G = 0, B = 0; int k;
            for (k = 0; k < 4; k++) { DWORD x = q[k] >> 24; al += x; R += (q[k] >> 16 & 255) * x; G += (q[k] >> 8 & 255) * x; B += (q[k] & 255) * x; }
            b[j * (w / 2) + i] = al ? (al / 4) << 24 | (R / al) << 16 | (G / al) << 8 | (B / al) : 0;
        }
        w /= 2; h /= 2;
    }
    g_iconTex = t; failed = 0;
    logf_("iconos: listos (%s)", g_icons == 1 ? "PlayStation" : "Xbox");
    return 1;
}
typedef char (__cdecl *PFN_ICOND)(float *, float, float, float, DWORD, DWORD);
static PFN_ICOND oIconD;
static char __cdecl hkIconD(float *clip, float x, float y, float scale, DWORD color, DWORD ch)
{
    float q[0x5c / 4], line, h, w, u, v;
    BYTE *b = (BYTE *)q;
    int n = (int)(ch & 0xffff) - ICON_CH;
    if (!is_icon(ch)) return oIconD(clip, x, y, scale, color, ch);
    if (!icon_texture()) return 0;
    line = ((float (__cdecl *)(void))0x40ebb0)() * scale;
    h = icon_h(line); w = h * g_iconCell[n].w;
    x = floorf(x + 0.5f); y = floorf(y + (line - h) * 0.5f + 0.5f);
    u = g_iconCell[n].col * (float)CELL / ATLAS_W; v = g_iconCell[n].row * (float)CELL / ATLAS_H;
    memset(q, 0, sizeof q);
    ((void (__thiscall *)(void *, float, float, float, float))0x4140a0)(q, u, v, (float)CELL * g_iconCell[n].w / ATLAS_W, (float)CELL / ATLAS_H);
    if (clip) ((void (__thiscall *)(void *, float, float, float, float, float, float, float, float))0x414120)(q, x, y, w, h, clip[0], clip[1], clip[2], clip[3]);
    else ((void (__thiscall *)(void *, float, float, float, float))0x4140e0)(q, x, y, w, h);
    /* la sombra del texto se dibuja aparte, en negro: ahi vale el color tal cual; si no, solo la transparencia */
    *(DWORD *)(b + 0x40) = (color & 0xffffff) ? (color | 0xffffff) : color;
    /* el motor busca la textura en 0x7a3938[indice] sin comprobar limites: el indice apunta a g_iconTex */
    *(DWORD *)(b + 0x50) = ((DWORD)&g_iconTex - 0x7a3938) >> 2;
    *(DWORD *)(b + 0x54) = 1;
    ((void (__thiscall *)(void *, DWORD))0x48b140)(q, 1);
    return 1;
}
static void install_icons(void)
{
    static const BYTE eName[] = {0x8b,0x44,0x24,0x04,0x3d,0x6e,0x01,0,0}, eW[] = {0x83,0xec,0x08,0x57,0x8b,0x7c,0x24,0x10},
                      eD[] = {0x83,0xec,0x68,0x56,0x8b,0xb4,0x24,0x84,0,0,0};
    if (!g_icons) { logf_("extras: iconos del mando desactivados"); return; }
    if (memcmp((void *)0x628990, eName, 9) || memcmp((void *)0x4a0e10, eW, 8) || memcmp((void *)0x4a0c40, eD, 11)) {
        logf_("extras: iconos del mando NO (bytes inesperados)"); return;
    }
    oIconW = (PFN_ICONW)detour(0x4a0e10, (void *)hkIconW, 8, -1);
    oIconD = (PFN_ICOND)detour(0x4a0c40, (void *)hkIconD, 11, -1);
    oKeyName = (PFN_KEYNAME)detour(0x628990, (void *)hkKeyName, 9, -1);
    logf_("extras: iconos del mando ok");
}

/* cada mejora se instala solo si su sitio esta como se espera */
static int patch_call(DWORD site, DWORD expect, BYTE op, void *hook)    /* cambia el destino de un call/jmp rel32 */
{
    BYTE *p = (BYTE *)site;
    DWORD old;
    if (p[0] != op || (expect && *(DWORD *)(p + 1) != expect - (DWORD)(p + 5))) return 0;
    VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old);
    *(DWORD *)(p + 1) = (DWORD)hook - (DWORD)(p + 5);
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    return 1;
}
static void install_mando(void)
{
    BYTE *p = (BYTE *)0x526382;
    int lean, in, ex = 0;
    lean = g_leanFix && patch_call(0x56a7d1, 0x5ea5f0, 0xe8, (void *)hkLean);
    in = patch_call(0x40ac5f, 0x628930, 0xe9, (void *)after_input);          /* "jmp 0x628930", una funcion vacia */
    g_itemsOk = g_itemsPS2 && patch_call(0x5e9ef7, 0x62a360, 0xe8, (void *)hkInvKey);
    if (g_rumble > 0 && p[0] == 0xe8) {      /* el coop puede haberla cambiado antes: se sigue por la suya */
        oExplosion = (PFN_EXPLO)(p + 5 + *(int *)(p + 1));
        ex = patch_call(0x526382, 0, 0xe8, (void *)hkExplosion);
    }
    logf_("mando: menus %s, granadas %s, inclinarse %s, ruleta %s, vibracion %d%% (explosiones %s)",
          !in ? "NO" : g_padMenus ? "si" : "desactivado", !in ? "NO" : g_padNade ? "si" : "desactivado",
          lean ? "si" : g_leanFix ? "NO" : "desactivado", g_itemsOk ? "si" : g_itemsPS2 ? "NO" : "desactivada",
          in ? g_rumble : 0, ex ? "si" : "no");
    install_icons();
}
