/* Iconos de los botones del mando, dibujados aqui mismo con GDI (no se usa ninguna imagen de terceros).
 * Atlas de 512x256 con celdas de 64: 8 columnas y 4 filas. El orden es el de los botones del motor (0x1c1 + n):
 * A B X Y LB RB Back Start L3 R3 LT RT arriba abajo izquierda derecha. Back y Start ocupan dos celdas de ancho. */
#define ATLAS_W 512
#define ATLAS_H 256
#define CELL 64
#define SS 4                                   /* se dibuja a 4x y se reduce: bordes suaves */
static const struct { BYTE col, row, w; } g_iconCell[16] = {
    {0,0,1},{1,0,1},{2,0,1},{3,0,1},{4,0,1},{5,0,1},{0,2,2},{2,2,2},
    {0,1,1},{1,1,1},{6,0,1},{7,0,1},{2,1,1},{3,1,1},{4,1,1},{5,1,1},
};

static void ico_poly(HDC dc, const POINT *p, int n, COLORREF fill)
{
    HBRUSH b = CreateSolidBrush(fill);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, GetStockObject(NULL_PEN));
    Polygon(dc, p, n);
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(b);
}
static void ico_round(HDC dc, int l, int t, int r, int b, int rad, COLORREF fill, COLORREF rim, int pw)
{
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pn = CreatePen(PS_INSIDEFRAME, pw, rim);
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pn);
    if (rad < 0) Ellipse(dc, l, t, r, b); else RoundRect(dc, l, t, r, b, rad, rad);
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(br); DeleteObject(pn);
}
static void ico_text(HDC dc, int w, int h, const char *s, int size, COLORREF c)
{
    HFONT f = CreateFontA(-size, 0, 0, 0, FW_BOLD, 0, 0, 0, ANSI_CHARSET, OUT_TT_PRECIS, 0, ANTIALIASED_QUALITY, 0, "Arial");
    HGDIOBJ of = SelectObject(dc, f);
    TEXTMETRICA tm; SIZE z;
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, c);
    GetTextMetricsA(dc, &tm);
    GetTextExtentPoint32A(dc, s, (int)strlen(s), &z);
    /* centrado por la altura de las mayusculas, no por la de la linea */
    TextOutA(dc, (w - z.cx) / 2, h / 2 - tm.tmAscent + (int)(size * 0.36f), s, (int)strlen(s));
    SelectObject(dc, of); DeleteObject(f);
}
/* mask = 1: solo la silueta en blanco (sera la transparencia); 0: el icono en color */
static void ico_draw(HDC dc, int n, int ps, int mask)
{
    static const char *const nps[16] = {"","","","","L1","R1","SELECT","START","L3","R3","L2","R2"};
    static const char *const nxb[16] = {"A","B","X","Y","LB","RB","BACK","START","L3","R3","LT","RT"};
    static const COLORREF cps[4] = {RGB(124,178,232), RGB(255,102,102), RGB(255,148,204), RGB(64,226,160)};
    static const COLORREF cxb[4] = {RGB(96,176,48), RGB(214,56,48), RGB(40,112,214), RGB(244,184,24)};
    const int S = CELL * SS, W = S * g_iconCell[n].w, m = 3 * SS;
    const COLORREF dark = mask ? RGB(255,255,255) : RGB(34,36,42), light = mask ? RGB(255,255,255) : RGB(232,232,228),
                   rim = mask ? RGB(255,255,255) : RGB(150,152,158);
    const char *t = ps ? nps[n] : nxb[n];
    if (n < 4) {
        COLORREF c = ps ? cps[n] : cxb[n];
        ico_round(dc, m, m, S - m, S - m, -1, ps || mask ? dark : c, mask ? dark : ps ? rim : RGB(245,245,245), 2 * SS);
        if (mask) return;
        if (!ps) { ico_text(dc, S, S, t, 40 * SS, n == 3 ? RGB(40,32,8) : RGB(255,255,255)); return; }
        {
            LOGBRUSH lb = {BS_SOLID, 0, 0};
            HPEN pn; HGDIOBJ op, ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
            int a = 21 * SS, b = S - a;
            lb.lbColor = c;
            pn = ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND, 5 * SS, &lb, 0, NULL);
            op = SelectObject(dc, pn);
            if (n == 0) { MoveToEx(dc, a, a, NULL); LineTo(dc, b, b); MoveToEx(dc, b, a, NULL); LineTo(dc, a, b); }
            if (n == 1) Ellipse(dc, a - 2 * SS, a - 2 * SS, b + 2 * SS, b + 2 * SS);
            if (n == 2) Rectangle(dc, a, a, b, b);
            if (n == 3) { POINT p[3] = {{S / 2, 16 * SS}, {47 * SS, 42 * SS}, {17 * SS, 42 * SS}}; Polygon(dc, p, 3); }
            SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(pn);
        }
        return;
    }
    if (n >= 12) {                             /* cruceta con la direccion iluminada */
        const int a = 5 * SS, b = 23 * SS, c = S - b, d = S - a, h = S / 2;
        POINT p[12] = {{b,a},{c,a},{c,b},{d,b},{d,c},{c,c},{c,d},{b,d},{b,c},{a,c},{a,b},{b,b}};
        POINT arm[4][5] = {
            {{b,a},{c,a},{c,b},{h,h},{b,b}}, {{c,d},{b,d},{b,c},{h,h},{c,c}},
            {{a,c},{a,b},{b,b},{h,h},{b,c}}, {{d,b},{d,c},{c,c},{h,h},{c,b}} };
        HPEN pn = CreatePen(PS_SOLID, 4 * SS, rim);
        HBRUSH br = CreateSolidBrush(dark);
        HGDIOBJ op = SelectObject(dc, pn), ob = SelectObject(dc, br);
        Polygon(dc, p, 12);
        SelectObject(dc, op); SelectObject(dc, ob); DeleteObject(pn); DeleteObject(br);
        if (!mask) ico_poly(dc, arm[n - 12], 5, RGB(255,255,255));
        return;
    }
    if (n == 8 || n == 9) {                    /* sticks: redondos */
        ico_round(dc, m, m, S - m, S - m, -1, dark, rim, 4 * SS);
        if (!mask) ico_text(dc, S, S, t, 26 * SS, RGB(255,255,255));
        return;
    }
    if (n == 6 || n == 7) ico_round(dc, 2 * SS, 14 * SS, W - 2 * SS, S - 14 * SS, 34 * SS, light, rim, 2 * SS);
    else ico_round(dc, 2 * SS, 9 * SS, W - 2 * SS, S - 9 * SS, 18 * SS, light, rim, 2 * SS);
    if (!mask) ico_text(dc, W, S, t, (n == 6 || n == 7 ? 25 : 31) * SS, RGB(28,30,36));
}
/* rellena el atlas ARGB; 1 = bien */
static int ico_atlas(DWORD *out, int ps)
{
    BITMAPINFO bi; HDC dc = CreateCompatibleDC(NULL);
    DWORD *px = NULL; HBITMAP bm; HGDIOBJ old;
    const int MW = CELL * SS * 2, MH = CELL * SS;
    int n, pass, x, y, i, j;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = MW; bi.bmiHeader.biHeight = -MH;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&px, NULL, 0);
    if (!dc || !bm) { if (dc) DeleteDC(dc); return 0; }
    old = SelectObject(dc, bm);
    memset(out, 0, ATLAS_W * ATLAS_H * 4);
    for (n = 0; n < 16; n++) for (pass = 0; pass < 2; pass++) {
        int w = CELL * g_iconCell[n].w;
        memset(px, 0, MW * MH * 4);
        ico_draw(dc, n, ps, pass == 0);
        GdiFlush();
        for (y = 0; y < CELL; y++) for (x = 0; x < w; x++) {
            DWORD r = 0, g = 0, b = 0, *o = out + (g_iconCell[n].row * CELL + y) * ATLAS_W + g_iconCell[n].col * CELL + x;
            for (j = 0; j < SS; j++) for (i = 0; i < SS; i++) {
                DWORD c = px[(y * SS + j) * MW + x * SS + i];
                r += c >> 16 & 255; g += c >> 8 & 255; b += c & 255;
            }
            if (pass == 0) { *o = (r / (SS * SS)) << 24; continue; }
            if (*o) {                          /* color medio solo de la parte cubierta, sin borde negro */
                DWORD a = *o >> 24, cov = a * SS * SS;
#define UNP(v) ((v) * 255 / cov > 255 ? 255 : (v) * 255 / cov)
                *o |= UNP(r) << 16 | UNP(g) << 8 | UNP(b);
#undef UNP
            }
        }
    }
    SelectObject(dc, old); DeleteObject(bm); DeleteDC(dc);
    return 1;
}
