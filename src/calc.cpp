// LiteCalc - a tiny, portable, instant-start calculator for Windows.
// Pure Win32 + GDI, static CRT, single source file. Build with build.bat.
//
// Modes: Standard, Scientific, Programmer, Converter, Date.
// Keypads are painted directly on the main window (no child button windows) which keeps
// startup at a few milliseconds. Converter/Date edit controls are created lazily.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <uxtheme.h>
#include <dwmapi.h>
#include <objbase.h>
#include <shlobj.h>
#include <shellapi.h>
#include <imm.h>
#include <commctrl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <stdint.h>
#include "version.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "imm32.lib")
#pragma comment(lib, "version.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "delayimp.lib")
// shell32/ole32 are only needed for install/elevation: they are delay-loaded (see build.bat / calc.vcxproj).

// ============================================================================
// Basics
// ============================================================================
static const double PI = 3.14159265358979323846;
static const double EUL = 2.71828182845904523536;

enum Mode { M_STD, M_SCI, M_PRG, M_CNV, M_DATE, M_COUNT };
static const WCHAR* kModeNames[M_COUNT] = { L"Standard", L"Scientific", L"Programmer", L"Converter", L"Date" };

static HINSTANCE g_inst;
static HWND g_hwnd;
static int g_mode = M_STD;
static UINT g_dpi = 96;
static int S(int v) { return MulDiv(v, (int)g_dpi, 96); }
static void histAppend(const WCHAR* line);

static bool isDig(WCHAR c) { return c >= L'0' && c <= L'9'; }
static bool isAl(WCHAR c) { return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z'); }
static int hexv(WCHAR c) {
    if (isDig(c)) return c - L'0';
    if (c >= L'A' && c <= L'F') return c - L'A' + 10;
    if (c >= L'a' && c <= L'f') return c - L'a' + 10;
    return -1;
}
static bool isOpCh(WCHAR c) {
    return c == L'+' || c == L'-' || c == L'\x2212' || c == L'\xD7' || c == L'\xF7' || c == L'^' || c == L'*' || c == L'/';
}
// Display glyphs
#define CH_MINUS L'\x2212'   // −
#define CH_MUL   L'\xD7'     // ×
#define CH_DIV   L'\xF7'     // ÷
#define CH_PI    L'\x3C0'    // π
#define CH_SQRT  L'\x221A'   // √
#define CH_CBRT  L'\x221B'   // ∛
#define CH_SQ    L'\xB2'     // ²
#define CH_CUBE  L'\xB3'     // ³

// ============================================================================
// Theme
// ============================================================================
struct Pal { COLORREF bg, edit, text, sub, kNum, kOp, accent, accText; };
static const Pal DARK  = { RGB(32,32,32),   RGB(45,45,45),   RGB(255,255,255), RGB(160,160,160), RGB(59,59,59),   RGB(50,50,50),   RGB(96,205,255), RGB(0,0,0) };
static const Pal LIGHT = { RGB(243,243,243), RGB(255,255,255), RGB(26,26,26),    RGB(96,96,96),    RGB(255,255,255), RGB(249,249,249), RGB(0,95,184),   RGB(255,255,255) };
static Pal g_pal = DARK;
static bool g_dark = true;
static HBRUSH g_brBg, g_brEdit;

static COLORREF blend(COLORREF a, COLORREF b, double t) {
    return RGB((int)(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t),
               (int)(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t),
               (int)(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t));
}
static bool readDark() {
    DWORD v = 1, sz = sizeof v;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &v, &sz) == ERROR_SUCCESS)
        return v == 0;
    return false;
}

// ============================================================================
// Fonts
// ============================================================================
struct Fonts { HFONT tab, tabSel, sml, big[3], num, op, fn, sm, rad, radSel, ui, edit, edit2, lbl, diff, icon; };
static Fonts g_f;
static int g_hEdit, g_hEdit2;

static HFONT mkFont(int dip, int weight) {
    return CreateFontW(-S(dip), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}
static int fontH(HFONT f) {
    HDC dc = GetDC(NULL);
    HGDIOBJ o = SelectObject(dc, f);
    TEXTMETRICW tm; GetTextMetricsW(dc, &tm);
    SelectObject(dc, o); ReleaseDC(NULL, dc);
    return tm.tmHeight;
}
static void makeFonts() {
    HFONT* all = (HFONT*)&g_f;
    for (size_t i = 0; i < sizeof(Fonts) / sizeof(HFONT); i++) if (all[i]) DeleteObject(all[i]);
    g_f.tab = mkFont(12, 400);  g_f.tabSel = mkFont(12, 700);
    g_f.sml = mkFont(15, 400);
    g_f.big[0] = mkFont(44, 600); g_f.big[1] = mkFont(32, 600); g_f.big[2] = mkFont(22, 600);
    g_f.num = mkFont(20, 600);  g_f.op = mkFont(20, 400); g_f.fn = mkFont(15, 400); g_f.sm = mkFont(12, 400);
    g_f.rad = mkFont(13, 400);  g_f.radSel = mkFont(13, 700);
    g_f.ui = mkFont(15, 400);   g_f.edit = mkFont(30, 600); g_f.edit2 = mkFont(18, 400);
    g_f.lbl = mkFont(13, 400);  g_f.diff = mkFont(22, 600);
    g_f.icon = CreateFontW(-S(15), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe MDL2 Assets");
    g_hEdit = fontH(g_f.edit); g_hEdit2 = fontH(g_f.edit2);
}

// ============================================================================
// Number formatting
// ============================================================================
static void groupDigits(const WCHAR* in, WCHAR* out, int cap, int every, WCHAR sep) {
    int i = 0, o = 0;
    if (in[0] == L'-') out[o++] = in[i++];
    int s = i;
    while (in[i] && in[i] != L'.' && in[i] != L'E') i++;
    int L = i - s;
    for (int k = 0; k < L && o < cap - 2; k++) {
        if (k > 0 && (L - k) % every == 0) out[o++] = sep;
        out[o++] = in[s + k];
    }
    while (in[i] && o < cap - 1) out[o++] = in[i++];
    out[o] = 0;
}

static void fmtNum(double v, WCHAR* o, int cap, bool grp) {
    if (v == 0 || !isfinite(v)) { wcscpy_s(o, cap, isnan(v) ? L"NaN" : v == 0 ? L"0" : (v > 0 ? L"Overflow" : L"-Overflow")); return; }
    double a = fabs(v);
    WCHAR b[96];
    if (a >= 1e16 || a < 1e-9) {
        swprintf_s(b, 96, L"%.15g", v);
        // tidy mantissa zeros "1.500000e+20" doesn't happen with %g, just uppercase E
        for (WCHAR* p = b; *p; p++) if (*p == L'e') *p = L'E';
    } else {
        int mag = (int)floor(log10(a));
        int dec = 14 - mag; if (dec < 0) dec = 0; if (dec > 24) dec = 24;
        swprintf_s(b, 96, L"%.*f", dec, v);
        if (wcschr(b, L'.')) {
            size_t l = wcslen(b);
            while (l && b[l - 1] == L'0') b[--l] = 0;
            if (l && b[l - 1] == L'.') b[--l] = 0;
        }
        if (wcscmp(b, L"-0") == 0) wcscpy_s(b, 96, L"0");
    }
    if (grp) groupDigits(b, o, cap, 3, L','); else wcscpy_s(o, cap, b);
}

static void fmtInt(int64_t v, int radix, WCHAR* o, int cap, bool grp) {
    WCHAR b[80];
    if (radix == 10) {
        swprintf_s(b, 80, L"%lld", (long long)v);
        if (grp) groupDigits(b, o, cap, 3, L','); else wcscpy_s(o, cap, b);
        return;
    }
    uint64_t u = (uint64_t)v; WCHAR t[72]; int n = 0;
    do { int d = (int)(u % (uint64_t)radix); t[n++] = (WCHAR)(d < 10 ? L'0' + d : L'A' + d - 10); u /= (uint64_t)radix; } while (u);
    for (int i = 0; i < n; i++) b[i] = t[n - 1 - i];
    b[n] = 0;
    if (grp) groupDigits(b, o, cap, radix == 8 ? 3 : 4, L' '); else wcscpy_s(o, cap, b);
}

// ============================================================================
// Expression evaluator (floating point) - Standard / Scientific / Converter
// ============================================================================
enum { E_OK, E_SYN, E_DIV0, E_DOM, E_OVF };
static int g_ang = 0;              // 0 DEG, 1 RAD, 2 GRAD
static double g_ans = 0;

struct DP {
    const WCHAR* p; int err; bool pct;
    void ws() { while (*p == L' ') p++; }
    bool kw(const WCHAR* k) {
        ws(); size_t n = wcslen(k);
        if (wcsncmp(p, k, n) == 0 && !isAl(p[n])) { p += n; return true; }
        return false;
    }
    void fail(int e) { if (!err) err = e; }
    double toRad(double x) { return g_ang == 0 ? x * PI / 180 : g_ang == 2 ? x * PI / 200 : x; }
    double fromRad(double x) { return g_ang == 0 ? x * 180 / PI : g_ang == 2 ? x * 200 / PI : x; }
    static double clean(double r) { return fabs(r) < 1e-15 ? 0 : r; }

    double expr() {
        double v = term();
        for (;;) {
            ws();
            if (*p == L'+') { p++; double r = term(); v = pct ? v + v * r : v + r; }
            else if (*p == L'-' || *p == CH_MINUS) { p++; double r = term(); v = pct ? v - v * r : v - r; }
            else break;
        }
        pct = false;
        return v;
    }
    bool startsPrimary() {
        ws(); WCHAR c = *p;
        if (isDig(c) || c == L'.' || c == L'(' || c == CH_PI || c == CH_SQRT || c == CH_CBRT) return true;
        if (isAl(c)) return !(wcsncmp(p, L"mod", 3) == 0 && !isAl(p[3]));
        return false;
    }
    double term() {
        pct = false;
        double v = unary();
        for (;;) {
            ws();
            if (*p == CH_MUL || *p == L'*') { p++; v *= unary(); pct = false; }
            else if (*p == CH_DIV || *p == L'/') {
                p++; double r = unary();
                if (r == 0) { fail(E_DIV0); return 0; }
                v /= r; pct = false;
            }
            else if (kw(L"mod")) {
                double r = unary();
                if (r == 0) { fail(E_DIV0); return 0; }
                v = fmod(v, r); pct = false;
            }
            else if (!err && startsPrimary()) { v *= unary(); pct = false; }   // implicit: 2π, 3(4), 2sin(30)
            else break;
        }
        return v;
    }
    double unary() {
        ws();
        if (*p == L'-' || *p == CH_MINUS) { p++; return -unary(); }
        if (*p == L'+') { p++; return unary(); }
        return power();
    }
    double power() {
        double b = postfix();
        ws();
        if (*p == L'^') { p++; double e = unary(); pct = false; b = pow(b, e); }
        return b;
    }
    double fact(double v) {
        if (v < 0 && v == floor(v)) { fail(E_DOM); return 0; }
        if (v > 170) { fail(E_OVF); return 0; }
        if (v == floor(v)) { double r = 1; for (int i = 2; i <= (int)v; i++) r *= i; return r; }
        return tgamma(v + 1);
    }
    double postfix() {
        double v = primary(); pct = false;
        for (;;) {
            ws(); WCHAR c = *p;
            if (c == CH_SQ) { p++; v = v * v; pct = false; }
            else if (c == CH_CUBE) { p++; v = v * v * v; pct = false; }
            else if (c == L'!') { p++; v = fact(v); pct = false; }
            else if (c == L'%') { p++; v /= 100; pct = true; }
            else break;
        }
        return v;
    }
    double number() {
        char b[80]; int k = 0, dots = 0;
        while ((isDig(*p) || *p == L'.') && k < 60) { if (*p == L'.') dots++; b[k++] = (char)*p++; }
        if (*p == L'E' && (isDig(p[1]) || ((p[1] == L'+' || p[1] == L'-' || p[1] == CH_MINUS) && isDig(p[2])))) {
            b[k++] = 'e'; p++;
            if (*p == L'+' || *p == L'-' || *p == CH_MINUS) { b[k++] = *p == L'+' ? '+' : '-'; p++; }
            while (isDig(*p) && k < 76) b[k++] = (char)*p++;
        }
        b[k] = 0;
        if (dots > 1 || (k == 1 && b[0] == '.')) { fail(E_SYN); return 0; }
        return strtod(b, NULL);
    }
    void closeParen() { ws(); if (*p == L')') p++; else if (*p) fail(E_SYN); }
    double primary() {
        ws(); WCHAR c = *p;
        if (isDig(c) || c == L'.') return number();
        if (c == L'(') { p++; double v = expr(); closeParen(); return v; }
        if (c == CH_PI) { p++; return PI; }
        if (c == CH_SQRT) { p++; double v = postfix(); if (v < 0) { fail(E_DOM); return 0; } return sqrt(v); }
        if (c == CH_CBRT) { p++; return cbrt(postfix()); }
        if (isAl(c)) {
            WCHAR w[16]; int n = 0;
            while (isAl(*p) && n < 15) w[n++] = *p++;
            w[n] = 0;
            if (isAl(*p)) { fail(E_SYN); return 0; }
            if (!wcscmp(w, L"e")) return EUL;
            if (!wcscmp(w, L"pi")) return PI;
            if (!wcscmp(w, L"ans")) return g_ans;
            ws();
            if (*p != L'(') { fail(E_SYN); return 0; }
            p++;
            double x = expr();
            closeParen();
            if (!wcscmp(w, L"sin")) return clean(sin(toRad(x)));
            if (!wcscmp(w, L"cos")) return clean(cos(toRad(x)));
            if (!wcscmp(w, L"tan")) {
                if (g_ang != 1) { double q = fmod(fabs(x), g_ang == 0 ? 180.0 : 200.0); if (q == (g_ang == 0 ? 90.0 : 100.0)) { fail(E_DOM); return 0; } }
                return clean(tan(toRad(x)));
            }
            if (!wcscmp(w, L"asin")) { if (x < -1 || x > 1) { fail(E_DOM); return 0; } return fromRad(asin(x)); }
            if (!wcscmp(w, L"acos")) { if (x < -1 || x > 1) { fail(E_DOM); return 0; } return fromRad(acos(x)); }
            if (!wcscmp(w, L"atan")) return fromRad(atan(x));
            if (!wcscmp(w, L"sinh")) return sinh(x);
            if (!wcscmp(w, L"cosh")) return cosh(x);
            if (!wcscmp(w, L"tanh")) return tanh(x);
            if (!wcscmp(w, L"asinh")) return asinh(x);
            if (!wcscmp(w, L"acosh")) { if (x < 1) { fail(E_DOM); return 0; } return acosh(x); }
            if (!wcscmp(w, L"atanh")) { if (x <= -1 || x >= 1) { fail(E_DOM); return 0; } return atanh(x); }
            if (!wcscmp(w, L"ln")) { if (x <= 0) { fail(E_DOM); return 0; } return log(x); }
            if (!wcscmp(w, L"log")) { if (x <= 0) { fail(E_DOM); return 0; } return log10(x); }
            if (!wcscmp(w, L"sqrt")) { if (x < 0) { fail(E_DOM); return 0; } return sqrt(x); }
            if (!wcscmp(w, L"cbrt")) return cbrt(x);
            if (!wcscmp(w, L"abs")) return fabs(x);
            if (!wcscmp(w, L"exp")) return exp(x);
            if (!wcscmp(w, L"floor")) return floor(x);
            if (!wcscmp(w, L"ceil")) return ceil(x);
            if (!wcscmp(w, L"round")) return round(x);
            if (!wcscmp(w, L"fact")) return fact(x);
            fail(E_SYN); return 0;
        }
        fail(E_SYN); return 0;
    }
};

// Close any unclosed parentheses, then evaluate.
static void autoClose(const WCHAR* s, WCHAR* buf, int cap) {
    int d = 0, n = 0;
    for (const WCHAR* q = s; *q && n < cap - 70; q++) { buf[n++] = *q; if (*q == L'(') d++; else if (*q == L')') d--; }
    while (d-- > 0 && n < cap - 1) buf[n++] = L')';
    buf[n] = 0;
}
static bool evalSci(const WCHAR* s, double* out, int* err) {
    WCHAR buf[700]; autoClose(s, buf, 700);
    DP d{ buf, 0, false };
    double v = d.expr();
    d.ws();
    if (!d.err && *d.p) d.err = E_SYN;
    if (!d.err && isnan(v)) d.err = E_DOM;
    if (!d.err && isinf(v)) d.err = E_OVF;
    *err = d.err; *out = v;
    return d.err == E_OK;
}
static const WCHAR* errText(int e) {
    switch (e) {
    case E_DIV0: return L"Cannot divide by zero";
    case E_DOM:  return L"Invalid input";
    case E_OVF:  return L"Overflow";
    default:     return L"Syntax error";
    }
}

// ============================================================================
// Expression evaluator (64-bit integer) - Programmer
// ============================================================================
static int g_radix = 10;
static int64_t g_pans = 0, g_plast = 0;

struct IP {
    const WCHAR* p; int err;
    void ws() { while (*p == L' ') p++; }
    bool kw(const WCHAR* k) {
        ws(); size_t n = wcslen(k);
        if (wcsncmp(p, k, n) == 0 && !isAl(p[n])) { p += n; return true; }
        return false;
    }
    bool sym(const WCHAR* k) { ws(); size_t n = wcslen(k); if (wcsncmp(p, k, n) == 0) { p += n; return true; } return false; }
    int64_t orx()  { int64_t v = xorx();  while (kw(L"OR"))  v |= xorx();  return v; }
    int64_t xorx() { int64_t v = andx();  while (kw(L"XOR")) v ^= andx();  return v; }
    int64_t andx() { int64_t v = shift(); while (kw(L"AND")) v &= shift(); return v; }
    int64_t shift() {
        int64_t v = add();
        for (;;) {
            if (sym(L"<<")) v = (int64_t)((uint64_t)v << (add() & 63));
            else if (sym(L">>")) v = v >> (add() & 63);
            else break;
        }
        return v;
    }
    int64_t add() {
        int64_t v = mul();
        for (;;) {
            ws();
            if (*p == L'+') { p++; v = (int64_t)((uint64_t)v + (uint64_t)mul()); }
            else if (*p == L'-' || *p == CH_MINUS) { p++; v = (int64_t)((uint64_t)v - (uint64_t)mul()); }
            else break;
        }
        return v;
    }
    int64_t mul() {
        int64_t v = unary();
        for (;;) {
            ws();
            if (*p == CH_MUL || *p == L'*') { p++; v = (int64_t)((uint64_t)v * (uint64_t)unary()); }
            else if (*p == CH_DIV || *p == L'/') {
                p++; int64_t r = unary();
                if (r == 0) { if (!err) err = E_DIV0; return 0; }
                v = (r == -1) ? (int64_t)(0 - (uint64_t)v) : v / r;
            }
            else if (kw(L"mod")) {
                int64_t r = unary();
                if (r == 0) { if (!err) err = E_DIV0; return 0; }
                v = (r == -1) ? 0 : v % r;
            }
            else break;
        }
        return v;
    }
    int64_t unary() {
        ws();
        if (*p == L'-' || *p == CH_MINUS) { p++; return (int64_t)(0 - (uint64_t)unary()); }
        if (*p == L'+') { p++; return unary(); }
        if (kw(L"NOT")) return ~unary();
        return primary();
    }
    int64_t primary() {
        ws();
        if (*p == L'(') {
            p++; int64_t v = orx(); ws();
            if (*p == L')') p++; else if (*p && !err) err = E_SYN;
            return v;
        }
        int d = hexv(*p);
        if (d < 0 || d >= g_radix) { if (!err) err = E_SYN; return 0; }
        uint64_t u = 0;
        while ((d = hexv(*p)) >= 0 && d < g_radix) { u = u * (uint64_t)g_radix + (uint64_t)d; p++; }
        return (int64_t)u;
    }
};
static bool evalPrg(const WCHAR* s, int64_t* out, int* err) {
    WCHAR buf[700]; autoClose(s, buf, 700);
    IP ip{ buf, 0 };
    int64_t v = ip.orx();
    ip.ws();
    if (!ip.err && *ip.p) ip.err = E_SYN;
    *err = ip.err; *out = v;
    return ip.err == E_OK;
}

// ============================================================================
// Calculator state & editing
// ============================================================================
struct Calc { WCHAR e[512]; int n; WCHAR prev[640]; WCHAR err[64]; bool just; };
static Calc g_sc, g_pc;             // Standard/Scientific share one, Programmer has its own
static double g_mem = 0; static bool g_hasMem = false;
static bool g_inv = false, g_hyp = false;

static bool isPrg() { return g_mode == M_PRG; }
static Calc& C() { return isPrg() ? g_pc : g_sc; }

static void setExpr(Calc& c, const WCHAR* s) { wcsncpy_s(c.e, 512, s, _TRUNCATE); c.n = (int)wcslen(c.e); }
static void app(Calc& c, const WCHAR* s) {
    int l = (int)wcslen(s);
    if (c.n + l < 500) { wcscpy_s(c.e + c.n, 512 - c.n, s); c.n += l; }
}
static void trunc(Calc& c, int n) { c.n = n; c.e[n] = 0; }
static void clearAll(Calc& c) { c.n = 0; c.e[0] = 0; c.prev[0] = 0; c.err[0] = 0; c.just = false; }

static void ansStr(WCHAR* o, int cap) {
    if (isPrg()) fmtInt(g_pans, g_radix, o, cap, false);
    else fmtNum(g_ans, o, cap, false);
}
static bool numCh(WCHAR c, bool prg) { return prg ? (hexv(c) >= 0) : (isDig(c) || c == L'.'); }

// Start index of the number literal ending at position n, or -1.
static int numStart(const WCHAR* e, int n, bool prg) {
    int i = n;
    while (i > 0 && numCh(e[i - 1], prg)) i--;
    if (!prg && i < n) {
        int j = i;
        if (j >= 2 && (e[j - 1] == L'+' || e[j - 1] == L'-' || e[j - 1] == CH_MINUS) && e[j - 2] == L'E') j -= 2;
        else if (j >= 1 && e[j - 1] == L'E') j -= 1;
        if (j < i) { int k = j; while (k > 0 && numCh(e[k - 1], false)) k--; if (k < j) i = k; }
    }
    return i < n ? i : -1;
}
// Start index of the last complete operand (number, constant, (group), f(group), with postfix ops and unary minus).
static int operandStart(const Calc& c, bool prg) {
    const WCHAR* e = c.e; int i = c.n;
    while (i > 0 && (e[i - 1] == CH_SQ || e[i - 1] == CH_CUBE || e[i - 1] == L'!' || e[i - 1] == L'%')) i--;
    if (i == 0) return -1;
    WCHAR ch = e[i - 1];
    if (ch == L')') {
        int d = 0;
        while (i > 0) { i--; if (e[i] == L')') d++; else if (e[i] == L'(' && --d == 0) break; }
        if (d) return -1;
        while (i > 0 && (isAl(e[i - 1]) || e[i - 1] == CH_SQRT || e[i - 1] == CH_CBRT)) i--;
    } else {
        int s = numStart(e, i, prg);
        if (s >= 0) i = s;
        else if (!prg && (ch == CH_PI || isAl(ch))) { while (i > 0 && (isAl(e[i - 1]) || e[i - 1] == CH_PI)) i--; }
        else return -1;
    }
    if (i > 0 && (e[i - 1] == L'-' || e[i - 1] == CH_MINUS) && (i == 1 || isOpCh(e[i - 2]) || e[i - 2] == L'(' || e[i - 2] == L' '))
        i--;
    return i;
}
static bool isContIns(const WCHAR* s) {
    if (s[0] == L' ') return true;
    if (!isPrg() && s[0] == L'E' && !s[1]) return true;
    return wcschr(L"+\x2212\xD7\xF7^\xB2\xB3!%)", s[0]) != NULL;
}
static bool isBinIns(const WCHAR* s) { return s[0] == L' ' || (!s[1] && wcschr(L"+\x2212\xD7\xF7^", s[0])); }
static int trailingOp(const Calc& c) {
    if (!c.n) return 0;
    WCHAR l = c.e[c.n - 1];
    if (l == L' ') {
        int i = c.n;
        while (i > 0 && c.e[i - 1] == L' ') i--;
        while (i > 0 && c.e[i - 1] != L' ') i--;
        while (i > 0 && c.e[i - 1] == L' ') i--;
        return c.n - i;
    }
    return wcschr(L"+\x2212\xD7\xF7^", l) ? 1 : 0;
}

static void insertText(const WCHAR* ins) {
    Calc& c = C(); bool prg = isPrg();
    if (c.err[0]) clearAll(c);
    size_t L = wcslen(ins);
    bool cont = isContIns(ins), func = L > 1 && ins[L - 1] == L'(';
    if (c.just) {
        WCHAR a[128]; ansStr(a, 128);
        c.just = false; c.prev[0] = 0;
        if (cont) {
            WCHAR w[140];
            if (a[0] == L'-') swprintf_s(w, 140, L"(%s)", a); else wcscpy_s(w, 140, a);
            setExpr(c, w); app(c, ins); return;
        }
        if (func) { setExpr(c, ins); app(c, a); app(c, L")"); return; }
        trunc(c, 0);
    }
    if (isBinIns(ins)) {
        int t = trailingOp(c);
        if (t) {
            WCHAR l = c.e[c.n - 1];
            bool unaryMinus = ins[0] == CH_MINUS && l != L'+' && l != CH_MINUS;
            if (!unaryMinus) trunc(c, c.n - t);
        } else if (c.n && c.e[c.n - 1] == L'(' && ins[0] != CH_MINUS) return;
    }
    if (cont && c.n == 0 && ins[0] != CH_MINUS) {
        if (ins[0] == L')') return;
        app(c, L"0");
    }
    if (ins[0] == L'.') {
        int s = numStart(c.e, c.n, prg);
        if (s >= 0 && wcschr(c.e + s, L'.')) return;
        if (s < 0) { app(c, L"0."); return; }
    }
    if (!ins[1] && numCh(ins[0], prg) && ins[0] != L'.') {
        int s = numStart(c.e, c.n, prg);
        if (s >= 0 && c.n - s == 1 && c.e[s] == L'0') trunc(c, c.n - 1);    // "0" -> "5"
    }
    if (func && isDig(ins[0]) && numStart(c.e, c.n, prg) >= 0) app(c, L"\xD7");  // 5 then 10^( -> 5×10^(
    app(c, ins);
}

// Replace / append a whole operand (memory recall, random)
static void insertOperand(const WCHAR* s) {
    Calc& c = C();
    if (c.err[0]) clearAll(c);
    if (c.just) { c.just = false; c.prev[0] = 0; trunc(c, 0); }
    int st = numStart(c.e, c.n, isPrg());
    if (st >= 0) trunc(c, st);
    app(c, s);
}

static bool curValue(double* v) {
    Calc& c = g_sc;
    if (c.err[0]) return false;
    if (c.just) { *v = g_ans; return true; }
    if (!c.n) { *v = 0; return true; }
    int e; return evalSci(c.e, v, &e);
}
static int64_t prgCurrent() {
    Calc& c = g_pc;
    if (c.just) return g_pans;
    if (!c.n) return 0;
    int64_t v; int e;
    if (evalPrg(c.e, &v, &e)) g_plast = v;
    return g_plast;
}

static void doEquals() {
    Calc& c = C();
    if (c.err[0]) { clearAll(c); return; }
    if (c.just || !c.n) return;
    int e;
    if (isPrg()) {
        int64_t v;
        if (evalPrg(c.e, &v, &e)) {
            WCHAR h[700]; swprintf_s(h, 700, L"P\t%s\t%lld\t%d", c.e, (long long)v, g_radix); histAppend(h);
            swprintf_s(c.prev, 640, L"%s =", c.e); g_pans = v; c.just = true; trunc(c, 0);
        }
        else { swprintf_s(c.prev, 640, L"%s", c.e); wcscpy_s(c.err, 64, errText(e)); }
    } else {
        double v;
        if (evalSci(c.e, &v, &e)) {
            WCHAR h[700]; swprintf_s(h, 700, L"S\t%d\t%s\t%.17g", g_mode == M_SCI ? 1 : 0, c.e, v); histAppend(h);
            swprintf_s(c.prev, 640, L"%s =", c.e); g_ans = v; c.just = true; trunc(c, 0);
        }
        else { swprintf_s(c.prev, 640, L"%s", c.e); wcscpy_s(c.err, 64, errText(e)); }
    }
}

static void doBackspace() {
    Calc& c = C(); bool prg = isPrg();
    if (c.err[0]) { clearAll(c); return; }
    if (c.just || !c.n) return;
    WCHAR l = c.e[c.n - 1];
    int i = c.n;
    if (l == L' ') {
        while (i > 0 && c.e[i - 1] == L' ') i--;
        while (i > 0 && c.e[i - 1] != L' ') i--;
        while (i > 0 && c.e[i - 1] == L' ') i--;
    } else if (l == L'(') {
        i--;
        if (prg) { if (i >= 3 && !wcsncmp(c.e + i - 3, L"NOT", 3)) i -= 3; }
        else while (i > 0 && isAl(c.e[i - 1]) && c.e[i - 1] != L'E') i--;
    } else if (!prg && isAl(l) && l != L'E') {
        while (i > 0 && isAl(c.e[i - 1]) && c.e[i - 1] != L'E') i--;
    } else i--;
    trunc(c, i);
}

static void doNegate() {
    Calc& c = C(); bool prg = isPrg();
    if (c.err[0]) clearAll(c);
    WCHAR b[128];
    if (c.just) {
        if (prg) fmtInt((int64_t)(0 - (uint64_t)g_pans), g_radix, b, 128, false); else fmtNum(-g_ans, b, 128, false);
        c.just = false; c.prev[0] = 0; setExpr(c, b); return;
    }
    int i = operandStart(c, prg);
    if (i < 0) { if (!c.n) app(c, L"-"); return; }
    if (c.e[i] == L'-' || c.e[i] == CH_MINUS) { memmove(c.e + i, c.e + i + 1, (c.n - i) * sizeof(WCHAR)); c.n--; }
    else if (c.n < 500) { memmove(c.e + i + 1, c.e + i, (c.n - i + 1) * sizeof(WCHAR)); c.e[i] = L'-'; c.n++; }
}

enum { W_RECIP, W_SQR, W_SQRT };
static void doWrap(int kind) {
    Calc& c = C();
    if (c.err[0]) clearAll(c);
    WCHAR op[512];
    if (c.just) { ansStr(op, 512); c.just = false; c.prev[0] = 0; trunc(c, 0); }
    else {
        int i = operandStart(c, false);
        if (i < 0) { if (c.n) return; wcscpy_s(op, 512, L"0"); }
        else { wcscpy_s(op, 512, c.e + i); trunc(c, i); }
    }
    WCHAR w[540];
    bool simple = op[0] == L'(' || (numStart(op, (int)wcslen(op), false) == 0);
    if (kind == W_RECIP) swprintf_s(w, 540, L"(1/%s)", op);
    else if (kind == W_SQR) swprintf_s(w, 540, simple ? L"%s\xB2" : L"(%s)\xB2", op);
    else swprintf_s(w, 540, L"\x221A(%s)", op);
    app(c, w);
}

// ============================================================================
// Keypads
// ============================================================================
enum Cmd : WORD { X_INS, X_EQ, X_CLR, X_CE, X_BS, X_NEG, X_RECIP, X_SQRW, X_SQRTW, X_MC, X_MR, X_MP, X_MM, X_MS,
                  X_ANG, X_2ND, X_HYP, X_TRIG, X_RAND, X_SWAP, X_DTF, X_DTT, X_DSWAP };
enum Kind : BYTE { KN, KO, KF, KE, KM, KT };   // number, operator, function, equals(accent), memory(flat), toggle(flat)
struct Key { const WCHAR* lab; const WCHAR* ins; WORD cmd; BYTE kind; BYTE span; const WCHAR* lab2; const WCHAR* ins2; };
struct Row { BYTE w; BYTE n; Key k[8]; };
struct Pad { int nr; const Row* r; };

#define D(s) { L##s, L##s, X_INS, KN, 1 }
#define H(s) { L##s, L##s, X_INS, KN, 1 }
#define OP(s) { L##s, L##s, X_INS, KO, 1 }
static const Key kDiv = { L"\xF7", L"\xF7", X_INS, KO, 1 }, kMul = { L"\xD7", L"\xD7", X_INS, KO, 1 },
                 kSub = { L"\x2212", L"\x2212", X_INS, KO, 1 }, kAdd = OP("+");

static const Row kStd[] = {
    {6, 5, {{L"MC",0,X_MC,KM,1},{L"MR",0,X_MR,KM,1},{L"M+",0,X_MP,KM,1},{L"M\x2212",0,X_MM,KM,1},{L"MS",0,X_MS,KM,1}}},
    {10,4, {{L"%",L"%",X_INS,KO,1},{L"CE",0,X_CE,KO,1},{L"C",0,X_CLR,KO,1},{L"\x232B",0,X_BS,KO,1}}},
    {10,4, {{L"1/x",0,X_RECIP,KO,1},{L"x\xB2",0,X_SQRW,KO,1},{L"\x221Ax",0,X_SQRTW,KO,1},kDiv}},
    {10,4, {D("7"),D("8"),D("9"),kMul}},
    {10,4, {D("4"),D("5"),D("6"),kSub}},
    {10,4, {D("1"),D("2"),D("3"),kAdd}},
    {10,4, {{L"\xB1",0,X_NEG,KN,1},D("0"),{L".",L".",X_INS,KN,1},{L"=",0,X_EQ,KE,1}}},
};
static const Row kSci[] = {
    {6, 8, {{L"DEG",0,X_ANG,KT,1},{L"2nd",0,X_2ND,KT,1},{L"hyp",0,X_HYP,KT,1},{L"MC",0,X_MC,KM,1},{L"MR",0,X_MR,KM,1},
            {L"M+",0,X_MP,KM,1},{L"M\x2212",0,X_MM,KM,1},{L"MS",0,X_MS,KM,1}}},
    {10,6, {{L"sin",L"sin",X_TRIG,KF,1},{L"cos",L"cos",X_TRIG,KF,1},{L"tan",L"tan",X_TRIG,KF,1},
            {L"ln",L"ln(",X_INS,KF,1,L"e\x2E3",L"e^("},{L"log",L"log(",X_INS,KF,1,L"10\x2E3",L"10^("},{L"C",0,X_CLR,KO,1}}},
    {10,6, {{L"\x3C0",L"\x3C0",X_INS,KF,1},{L"e",L"e",X_INS,KF,1},{L"|x|",L"abs(",X_INS,KF,1},
            {L"(",L"(",X_INS,KF,1},{L")",L")",X_INS,KF,1},{L"\x232B",0,X_BS,KO,1}}},
    {10,6, {{L"x\xB2",L"\xB2",X_INS,KF,1,L"x\xB3",L"\xB3"},{L"x\x2B8",L"^",X_INS,KF,1},{L"\x221Ax",L"\x221A(",X_INS,KF,1,L"\x221Bx",L"\x221B("},
            {L"n!",L"!",X_INS,KF,1},{L"mod",L" mod ",X_INS,KF,1},kDiv}},
    {10,6, {{L"10\x2E3",L"10^(",X_INS,KF,1,L"2\x2E3",L"2^("},{L"e\x2E3",L"e^(",X_INS,KF,1},D("7"),D("8"),D("9"),kMul}},
    {10,6, {{L"1/x",0,X_RECIP,KF,1},{L"%",L"%",X_INS,KF,1},D("4"),D("5"),D("6"),kSub}},
    {10,6, {{L"EXP",L"E",X_INS,KF,1},{L"CE",0,X_CE,KF,1},D("1"),D("2"),D("3"),kAdd}},
    {10,6, {{L"Ans",L"ans",X_INS,KF,1},{L"Rand",0,X_RAND,KF,1},{L"\xB1",0,X_NEG,KN,1},D("0"),{L".",L".",X_INS,KN,1},{L"=",0,X_EQ,KE,1}}},
};
static const Row kPrg[] = {
    {10,5, {{L"AND",L" AND ",X_INS,KF,1},{L"OR",L" OR ",X_INS,KF,1},{L"XOR",L" XOR ",X_INS,KF,1},{L"NOT",L"NOT(",X_INS,KF,1},{L"mod",L" mod ",X_INS,KF,1}}},
    {10,5, {H("A"),{L"<<",L" << ",X_INS,KF,1},{L">>",L" >> ",X_INS,KF,1},{L"CLR",0,X_CLR,KO,1},{L"\x232B",0,X_BS,KO,1}}},
    {10,5, {H("B"),{L"(",L"(",X_INS,KF,1},{L")",L")",X_INS,KF,1},{L"CE",0,X_CE,KO,1},kDiv}},
    {10,5, {H("C"),D("7"),D("8"),D("9"),kMul}},
    {10,5, {H("D"),D("4"),D("5"),D("6"),kSub}},
    {10,5, {H("E"),D("1"),D("2"),D("3"),kAdd}},
    {10,4, {H("F"),{L"\xB1",0,X_NEG,KN,1},D("0"),{L"=",0,X_EQ,KE,2}}},
};
static const Row kCnv[] = {
    {10,4, {D("7"),D("8"),D("9"),{L"\x232B",0,X_BS,KO,1}}},
    {10,4, {D("4"),D("5"),D("6"),{L"CE",0,X_CE,KO,1}}},
    {10,4, {D("1"),D("2"),D("3"),{L"\xB1",0,X_NEG,KO,1}}},
    {10,3, {{L"0",L"0",X_INS,KN,2},{L".",L".",X_INS,KN,1},{L"\x21C5",0,X_SWAP,KE,1}}},
};
static const Row kDate[] = {
    {10,3, {{L"From: today",0,X_DTF,KO,1},{L"To: today",0,X_DTT,KO,1},{L"\x21C5  Swap",0,X_DSWAP,KO,1}}},
};
static const Row kMini[] = {
    {10,4, {{L"C",0,X_CLR,KO,1},{L"\x232B",0,X_BS,KO,1},{L"%",L"%",X_INS,KO,1},kDiv}},
    {10,4, {D("7"),D("8"),D("9"),kMul}},
    {10,4, {D("4"),D("5"),D("6"),kSub}},
    {10,4, {D("1"),D("2"),D("3"),kAdd}},
    {10,4, {{L"\xB1",0,X_NEG,KN,1},D("0"),{L".",L".",X_INS,KN,1},{L"=",0,X_EQ,KE,1}}},
};
static const Pad kPads[M_COUNT] = { {7,kStd}, {8,kSci}, {7,kPrg}, {4,kCnv}, {1,kDate} };

static const WCHAR* kAngNames[3] = { L"DEG", L"RAD", L"GRAD" };

static const WCHAR* keyIns(const Key& k, WCHAR* tmp) {
    if (k.cmd == X_TRIG) { swprintf_s(tmp, 16, L"%s%s%s(", g_inv ? L"a" : L"", k.ins, g_hyp ? L"h" : L""); return tmp; }
    if (g_inv && k.ins2) return k.ins2;
    return k.ins;
}
static const WCHAR* keyLabel(const Key& k, WCHAR* tmp) {
    if (k.cmd == X_TRIG) { swprintf_s(tmp, 16, L"%s%s%s", k.ins, g_hyp ? L"h" : L"", g_inv ? L"\x207B\xB9" : L""); return tmp; }
    if (k.cmd == X_ANG) return kAngNames[g_ang];
    if (g_inv && k.lab2) return k.lab2;
    return k.lab;
}
static bool keyDisabled(const Key& k) {
    if (g_mode == M_PRG && k.cmd == X_INS && k.ins && !k.ins[1]) { int d = hexv(k.ins[0]); if (d >= g_radix) return true; }
    if ((k.cmd == X_MC || k.cmd == X_MR) && !g_hasMem) return true;
    return false;
}
static bool keyOn(const Key& k) { return (k.cmd == X_2ND && g_inv) || (k.cmd == X_HYP && g_hyp); }

// ============================================================================
// Converter
// ============================================================================
struct Unit { const WCHAR* name; double f, o; };   // base = v*f + o
struct Cat { const WCHAR* name; const Unit* u; int n; int df, dt; };

static const Unit uLen[] = { {L"Nanometers",1e-9},{L"Micrometers",1e-6},{L"Millimeters",1e-3},{L"Centimeters",1e-2},{L"Meters",1},
    {L"Kilometers",1e3},{L"Inches",0.0254},{L"Feet",0.3048},{L"Yards",0.9144},{L"Miles",1609.344},{L"Nautical miles",1852},
    {L"Light years",9.4607304725808e15} };
static const Unit uMass[] = { {L"Milligrams",1e-6},{L"Grams",1e-3},{L"Kilograms",1},{L"Metric tonnes",1000},{L"Carats",0.0002},
    {L"Ounces",0.028349523125},{L"Pounds",0.45359237},{L"Stone",6.35029318},{L"Short tons (US)",907.18474},{L"Long tons (UK)",1016.0469088} };
static const Unit uTemp[] = { {L"Celsius",1,0},{L"Fahrenheit",5.0/9.0,-160.0/9.0},{L"Kelvin",1,-273.15},{L"Rankine",5.0/9.0,-273.15} };
static const Unit uArea[] = { {L"Square millimeters",1e-6},{L"Square centimeters",1e-4},{L"Square meters",1},{L"Hectares",1e4},
    {L"Square kilometers",1e6},{L"Square inches",0.00064516},{L"Square feet",0.09290304},{L"Square yards",0.83612736},
    {L"Acres",4046.8564224},{L"Square miles",2589988.110336} };
static const Unit uVol[] = { {L"Milliliters",1e-3},{L"Liters",1},{L"Cubic meters",1000},{L"Teaspoons (US)",0.00492892159375},
    {L"Tablespoons (US)",0.01478676478125},{L"Fluid ounces (US)",0.0295735295625},{L"Cups (US)",0.2365882365},
    {L"Pints (US)",0.473176473},{L"Quarts (US)",0.946352946},{L"Gallons (US)",3.785411784},{L"Cubic inches",0.016387064},
    {L"Cubic feet",28.316846592},{L"Fluid ounces (UK)",0.0284130625},{L"Pints (UK)",0.56826125},{L"Gallons (UK)",4.54609} };
static const Unit uSpeed[] = { {L"Centimeters per second",0.01},{L"Meters per second",1},{L"Kilometers per hour",1/3.6},
    {L"Feet per second",0.3048},{L"Miles per hour",0.44704},{L"Knots",1852.0/3600.0},{L"Mach (sea level)",340.3} };
static const Unit uTime[] = { {L"Microseconds",1e-6},{L"Milliseconds",1e-3},{L"Seconds",1},{L"Minutes",60},{L"Hours",3600},
    {L"Days",86400},{L"Weeks",604800},{L"Months (avg)",2629746},{L"Years (365.2425 d)",31556952} };
static const Unit uData[] = { {L"Bits",0.125},{L"Bytes",1},{L"Kilobits",125},{L"Kilobytes (KB)",1e3},{L"Kibibytes (KiB)",1024},
    {L"Megabits",125000},{L"Megabytes (MB)",1e6},{L"Mebibytes (MiB)",1048576},{L"Gigabits",1.25e8},{L"Gigabytes (GB)",1e9},
    {L"Gibibytes (GiB)",1073741824.0},{L"Terabytes (TB)",1e12},{L"Tebibytes (TiB)",1099511627776.0},{L"Petabytes (PB)",1e15} };
static const Unit uPress[] = { {L"Pascals",1},{L"Kilopascals",1e3},{L"Bars",1e5},{L"Atmospheres",101325},{L"PSI",6894.757293168},
    {L"mmHg",133.322387415},{L"inHg",3386.389},{L"Torr",101325.0/760.0} };
static const Unit uEnergy[] = { {L"Electron volts",1.602176634e-19},{L"Joules",1},{L"Kilojoules",1e3},{L"Calories",4.184},
    {L"Kilocalories",4184},{L"Watt-hours",3600},{L"Kilowatt-hours",3.6e6},{L"BTU",1055.05585262},{L"Foot-pounds",1.3558179483314004} };
static const Unit uPower[] = { {L"Watts",1},{L"Kilowatts",1e3},{L"Megawatts",1e6},{L"Horsepower (mech)",745.69987158227022},
    {L"Horsepower (metric)",735.49875},{L"BTU per minute",17.584264210333},{L"Foot-pounds per second",1.3558179483314004} };
static const Unit uAngle[] = { {L"Degrees",1},{L"Radians",180.0/PI},{L"Gradians",0.9},{L"Arcminutes",1.0/60},{L"Arcseconds",1.0/3600},{L"Turns",360} };

#define CAT(n, a, f, t) { n, a, (int)(sizeof(a)/sizeof(a[0])), f, t }
static const Cat kCats[] = {
    CAT(L"Length", uLen, 7, 3), CAT(L"Weight and mass", uMass, 2, 6), CAT(L"Temperature", uTemp, 0, 1),
    CAT(L"Area", uArea, 2, 6), CAT(L"Volume", uVol, 1, 9), CAT(L"Speed", uSpeed, 2, 4), CAT(L"Time", uTime, 4, 3),
    CAT(L"Data", uData, 9, 10), CAT(L"Pressure", uPress, 3, 4), CAT(L"Energy", uEnergy, 6, 1), CAT(L"Power", uPower, 1, 3),
    CAT(L"Angle", uAngle, 0, 1),
};
static const int kNumCats = sizeof(kCats) / sizeof(kCats[0]);

enum { ID_CAT = 300, ID_FROM, ID_FUNIT, ID_TO, ID_TUNIT, ID_DFROM = 310, ID_DTO, ID_DDAYS };
static HWND g_cCat, g_cFrom, g_cFUnit, g_cTo, g_cTUnit;
static HWND g_dFrom, g_dTo, g_dDays;
static int g_ccat = 0, g_cfu = -1, g_ctu = -1;
static WCHAR g_cnvRaw[96] = L"0";
static int g_comboH;

static void cnvRecompute() {
    if (!g_cFrom) return;
    WCHAR t[256], s[256]; GetWindowTextW(g_cFrom, t, 256);
    int k = 0; for (WCHAR* p = t; *p && k < 255; p++) if (*p != L',') s[k++] = *p;
    s[k] = 0;
    double v = 0; int e = 0; bool ok = true;
    bool blank = true; for (WCHAR* p = s; *p; p++) if (*p != L' ') blank = false;
    if (!blank) ok = evalSci(s, &v, &e);
    int ci = (int)SendMessageW(g_cCat, CB_GETCURSEL, 0, 0); if (ci < 0) ci = 0;
    int fu = (int)SendMessageW(g_cFUnit, CB_GETCURSEL, 0, 0), tu = (int)SendMessageW(g_cTUnit, CB_GETCURSEL, 0, 0);
    if (fu < 0 || tu < 0) return;
    const Cat& c = kCats[ci];
    double base = v * c.u[fu].f + c.u[fu].o;
    double r = (base - c.u[tu].o) / c.u[tu].f;
    WCHAR out[96];
    if (ok && isfinite(r)) { fmtNum(r, g_cnvRaw, 96, false); fmtNum(r, out, 96, true); }
    else wcscpy_s(out, 96, L"\x2014");
    SetWindowTextW(g_cTo, out);
}
static void cnvFillUnits(int ci, int fu, int tu) {
    const Cat& c = kCats[ci];
    SendMessageW(g_cFUnit, CB_RESETCONTENT, 0, 0); SendMessageW(g_cTUnit, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < c.n; i++) {
        SendMessageW(g_cFUnit, CB_ADDSTRING, 0, (LPARAM)c.u[i].name);
        SendMessageW(g_cTUnit, CB_ADDSTRING, 0, (LPARAM)c.u[i].name);
    }
    if (fu < 0 || fu >= c.n) fu = c.df;
    if (tu < 0 || tu >= c.n) tu = c.dt;
    SendMessageW(g_cFUnit, CB_SETCURSEL, fu, 0); SendMessageW(g_cTUnit, CB_SETCURSEL, tu, 0);
}

// ============================================================================
// Date calculation
// ============================================================================
static bool parseDate(const WCHAR* s, SYSTEMTIME* st) {
    int v[3] = { 0, 0, 0 }, k = 0;
    while (*s == L' ') s++;
    for (; k < 3; k++) {
        if (!isDig(*s)) return false;
        while (isDig(*s) && v[k] < 100000) v[k] = v[k] * 10 + (*s++ - L'0');
        if (k < 2) { if (*s != L'-' && *s != L'/' && *s != L'.') return false; s++; }
    }
    while (*s == L' ') s++;
    if (*s) return false;
    int y = v[0], m = v[1], d = v[2];
    if (y < 1601 || y > 30000 || m < 1 || m > 12 || d < 1 || d > 31) return false;
    SYSTEMTIME t = {}; t.wYear = (WORD)y; t.wMonth = (WORD)m; t.wDay = (WORD)d;
    FILETIME ft;
    if (!SystemTimeToFileTime(&t, &ft)) return false;
    FileTimeToSystemTime(&ft, st);           // normalizes and fills day of week
    return st->wDay == d;
}
static int64_t dayNum(const SYSTEMTIME& st) {
    FILETIME ft; SystemTimeToFileTime(&st, &ft);
    ULARGE_INTEGER u; u.LowPart = ft.dwLowDateTime; u.HighPart = ft.dwHighDateTime;
    return (int64_t)(u.QuadPart / 864000000000ULL);
}
static bool fromDayNum(int64_t d, SYSTEMTIME* st) {
    if (d < 0 || d > 10000000) return false;
    ULARGE_INTEGER u; u.QuadPart = (uint64_t)d * 864000000000ULL;
    FILETIME ft; ft.dwLowDateTime = u.LowPart; ft.dwHighDateTime = u.HighPart;
    return FileTimeToSystemTime(&ft, st) != 0;
}
static int daysInMonth(int y, int m) {
    static const int dm[] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    if (m == 2 && ((y % 4 == 0 && y % 100) || y % 400 == 0)) return 29;
    return dm[m - 1];
}
static void longDate(const SYSTEMTIME& st, WCHAR* o, int cap) {
    if (!GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_LONGDATE, &st, NULL, o, cap, NULL))
        swprintf_s(o, cap, L"%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
}
static void todayStr(WCHAR* o, int cap) {
    SYSTEMTIME t; GetLocalTime(&t);
    swprintf_s(o, cap, L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay);
}
static void plural(WCHAR* o, int cap, long long n, const WCHAR* w) {
    size_t l = wcslen(o);
    swprintf_s(o + l, cap - l, L"%s%lld %s%s", l ? L", " : L"", n, w, n == 1 ? L"" : L"s");
}

// ============================================================================
// Window state
// ============================================================================
static RECT g_rcTab[M_COUNT], g_rcTool[4], g_rcPrev, g_rcBig, g_rcRad[4];
static RECT g_kRc[64]; static const Key* g_kp[64]; static int g_nk;
static RECT g_panel[4]; static int g_npanel;
static RECT g_dLbl[3], g_dDiff, g_dDiff2, g_dRes;
static RECT g_rcHist, g_rcHClear;
static int g_hot = -1, g_down = -1, g_flash = -1;
static bool g_tracking;
static bool g_dragArmed; static POINT g_downPt;   // press anywhere + move = drag the window
static bool g_mini, g_top, g_histOpen;
static bool g_anim = false;   // Windows open/close/minimize animations for this window (off = appears instantly)
static int g_miniPrevMode = M_STD; static bool g_miniPrevTop;
static RECT g_normRc, g_miniRc; static bool g_normMax, g_hasMiniRc;
static bool g_initing, g_cnvPending, g_datePending;
static WCHAR g_lastCnv[400], g_lastDate[400];
static const int kRadix[4] = { 16, 10, 8, 2 };
static const WCHAR* kRadName[4] = { L"HEX", L"DEC", L"OCT", L"BIN" };

static WCHAR g_exe[MAX_PATH], g_exeDir[MAX_PATH], g_dataDir[MAX_PATH], g_ini[MAX_PATH], g_histPath[MAX_PATH];

enum { T_MINI, T_PIN, T_NEW, T_HIST };
enum { HIT_TAB = 100, HIT_RAD = 200, HIT_TOOL = 400, HIT_HCLEAR = 501, HIT_HITEM = 1000 };

static const Pad& curPad() { static const Pad mini = { 5, kMini }; return g_mini ? mini : kPads[g_mode]; }
static bool calcView() { return g_mini || g_mode <= M_PRG; }

// ============================================================================
// History (shared by every window and every session: append-only UTF-8 file)
// ============================================================================
// Line format: <seconds since 1601>\t<type>\t<fields...>
//   S \t sci(0/1) \t expr \t result        P \t expr \t value \t radix
//   C \t cat \t from \t to \t input \t result     D \t from \t to \t days \t summary
struct HItem { WCHAR* f[8]; int nf; };
static const int kMaxHist = 400;
static HItem g_hi[kMaxHist]; static int g_nh;
static WCHAR* g_hbuf;
static int g_hScroll;

static void histLoad() {
    g_nh = 0;
    if (g_hbuf) { HeapFree(GetProcessHeap(), 0, g_hbuf); g_hbuf = NULL; }
    HANDLE h = CreateFileW(g_histPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER sz; GetFileSizeEx(h, &sz);
    const LONGLONG cap = 256 * 1024;
    LONGLONG off = sz.QuadPart > cap ? sz.QuadPart - cap : 0;
    DWORD n = (DWORD)(sz.QuadPart - off), rd = 0;
    char* a = (char*)HeapAlloc(GetProcessHeap(), 0, n + 1);
    if (!a) { CloseHandle(h); return; }
    LARGE_INTEGER o; o.QuadPart = off; SetFilePointerEx(h, o, NULL, FILE_BEGIN);
    ReadFile(h, a, n, &rd, NULL); CloseHandle(h);
    char* s = a; char* end = a + rd;
    if (off) { while (s < end && *s != '\n') s++; if (s < end) s++; }
    int wn = MultiByteToWideChar(CP_UTF8, 0, s, (int)(end - s), NULL, 0);
    g_hbuf = (WCHAR*)HeapAlloc(GetProcessHeap(), 0, (wn + 1) * sizeof(WCHAR));
    if (!g_hbuf) { HeapFree(GetProcessHeap(), 0, a); return; }
    MultiByteToWideChar(CP_UTF8, 0, s, (int)(end - s), g_hbuf, wn);
    g_hbuf[wn] = 0;
    HeapFree(GetProcessHeap(), 0, a);
    // walk lines from the end so the newest come first
    WCHAR* p = g_hbuf + wn;
    while (p > g_hbuf && g_nh < kMaxHist) {
        while (p > g_hbuf && (p[-1] == L'\n' || p[-1] == L'\r')) *--p = 0;
        WCHAR* e = p;
        while (p > g_hbuf && p[-1] != L'\n') p--;
        if (e == p) continue;
        HItem& it = g_hi[g_nh]; it.nf = 0;
        WCHAR* q = p; it.f[it.nf++] = q;
        for (; q < e && it.nf < 8; q++) if (*q == L'\t') { *q = 0; it.f[it.nf++] = q + 1; }
        WCHAR t = it.nf > 1 ? it.f[1][0] : 0;
        bool ok = (t == L'S' && it.nf >= 5) || (t == L'P' && it.nf >= 5) || (t == L'C' && it.nf >= 7) || (t == L'D' && it.nf >= 6);
        if (ok) g_nh++;
        if (p > g_hbuf) *--p = 0;      // terminate the previous line at its '\n'
    }
}
static void histAppend(const WCHAR* line) {
    if (!g_histPath[0]) return;
    FILETIME ft; GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER u; u.LowPart = ft.dwLowDateTime; u.HighPart = ft.dwHighDateTime;
    WCHAR w[1400]; swprintf_s(w, 1400, L"%llu\t%s\n", u.QuadPart / 10000000ULL, line);
    char a[4200];
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, a, sizeof a, NULL, NULL);
    if (n <= 1) return;
    HANDLE h = CreateFileW(g_histPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD wr; WriteFile(h, a, (DWORD)(n - 1), &wr, NULL);
    CloseHandle(h);
    if (g_histOpen) { histLoad(); InvalidateRect(g_hwnd, NULL, FALSE); }
}
static void histClear() {
    HANDLE h = CreateFileW(g_histPath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    g_lastCnv[0] = g_lastDate[0] = 0;
    histLoad(); g_hScroll = 0;
}
static void stripTabs(const WCHAR* s, WCHAR* o, int cap) {
    int k = 0;
    for (; *s && k < cap - 1; s++) o[k++] = (*s == L'\t' || *s == L'\r' || *s == L'\n') ? L' ' : *s;
    o[k] = 0;
}
static void histTime(const WCHAR* secs, WCHAR* o, int cap) {
    ULARGE_INTEGER u; u.QuadPart = _wcstoui64(secs, NULL, 10) * 10000000ULL;
    FILETIME ft = { u.LowPart, u.HighPart }, lf; SYSTEMTIME st, now;
    FileTimeToLocalFileTime(&ft, &lf); FileTimeToSystemTime(&lf, &st); GetLocalTime(&now);
    if (st.wYear == now.wYear && st.wMonth == now.wMonth && st.wDay == now.wDay) swprintf_s(o, cap, L"%02d:%02d", st.wHour, st.wMinute);
    else swprintf_s(o, cap, L"%04d-%02d-%02d %02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
}
static const int kNumCatsX = sizeof(kCats) / sizeof(kCats[0]);
static void histText(const HItem& h, WCHAR* l1, WCHAR* l2, WCHAR* tag, int cap) {
    WCHAR tm[40]; histTime(h.f[0], tm, 40);
    WCHAR t = h.f[1][0], b[160];
    l1[0] = l2[0] = 0;
    if (t == L'S') {
        swprintf_s(l1, cap, L"%s =", h.f[3]);
        fmtNum(wcstod(h.f[4], NULL), l2, cap, true);
        swprintf_s(tag, cap, L"%s  \x00B7  %s", h.f[2][0] == L'1' ? L"Scientific" : L"Standard", tm);
    } else if (t == L'P') {
        int r = _wtoi(h.f[4]); if (r != 16 && r != 8 && r != 2) r = 10;
        swprintf_s(l1, cap, L"%s =", h.f[2]);
        fmtInt(_wcstoi64(h.f[3], NULL, 10), r, b, 160, true);
        swprintf_s(l2, cap, L"%s %s", b, r == 16 ? L"HEX" : r == 8 ? L"OCT" : r == 2 ? L"BIN" : L"DEC");
        swprintf_s(tag, cap, L"Programmer  \x00B7  %s", tm);
    } else if (t == L'C') {
        int ci = _wtoi(h.f[2]), fu = _wtoi(h.f[3]), tu = _wtoi(h.f[4]);
        if (ci < 0 || ci >= kNumCatsX || fu < 0 || fu >= kCats[ci].n || tu < 0 || tu >= kCats[ci].n) { wcscpy_s(tag, cap, L"?"); return; }
        swprintf_s(l1, cap, L"%s %s =", h.f[5], kCats[ci].u[fu].name);
        fmtNum(wcstod(h.f[6], NULL), b, 160, true);
        swprintf_s(l2, cap, L"%s %s", b, kCats[ci].u[tu].name);
        swprintf_s(tag, cap, L"%s  \x00B7  %s", kCats[ci].name, tm);
    } else {
        swprintf_s(l1, cap, L"%s \x2192 %s", h.f[2], h.f[3]);
        wcscpy_s(l2, cap, h.f[5]);
        swprintf_s(tag, cap, L"Date  \x00B7  %s", tm);
    }
}

// ============================================================================
// Layout
// ============================================================================
static void layoutPad(RECT a) {
    const Pad& p = curPad();
    int tw = 0; for (int i = 0; i < p.nr; i++) tw += p.r[i].w;
    int gap = S(2), H = a.bottom - a.top + gap, acc = 0;
    g_nk = 0;
    for (int ri = 0; ri < p.nr; ri++) {
        const Row& r = p.r[ri];
        int y0 = a.top + H * acc / tw, y1 = a.top + H * (acc + r.w) / tw - gap;
        acc += r.w;
        int cols = 0; for (int k = 0; k < r.n; k++) cols += r.k[k].span;
        int W = a.right - a.left + gap, cacc = 0;
        for (int k = 0; k < r.n && g_nk < 64; k++) {
            int x0 = a.left + W * cacc / cols, x1 = a.left + W * (cacc + r.k[k].span) / cols - gap;
            cacc += r.k[k].span;
            g_kRc[g_nk] = { x0, y0, x1, y1 }; g_kp[g_nk] = &r.k[k]; g_nk++;
        }
    }
}
static void placeEdit(HWND h, RECT panel, int fh) {
    int pad = S(10);
    int y = panel.top + (panel.bottom - panel.top - fh) / 2;
    MoveWindow(h, panel.left + pad, y, panel.right - panel.left - 2 * pad, fh, TRUE);
}
static int g_comboH2() { return g_comboH ? g_comboH : S(28); }

static void layout() {
    RECT rc; GetClientRect(g_hwnd, &rc);
    int W = rc.right, Hh = rc.bottom;
    int tabH = g_mini ? 0 : S(36);
    memset(g_rcTab, 0, sizeof g_rcTab);
    if (!g_mini) {
        HDC dc = GetDC(g_hwnd); HGDIOBJ o = SelectObject(dc, g_f.tabSel);
        int tw[M_COUNT], sum = 0;
        for (int i = 0; i < M_COUNT; i++) { SIZE sz; GetTextExtentPoint32W(dc, kModeNames[i], (int)wcslen(kModeNames[i]), &sz); tw[i] = sz.cx; sum += sz.cx; }
        SelectObject(dc, o); ReleaseDC(g_hwnd, dc);
        int extra = W - S(8) - sum; if (extra < 0) extra = 0;
        int x = S(4), accx = 0;
        for (int i = 0; i < M_COUNT; i++) {
            accx += tw[i];
            int right = S(4) + accx + extra * (i + 1) / M_COUNT;
            g_rcTab[i] = { x, 0, right, tabH };
            x = right;
        }
    }
    // toolbar: [mini][pin][new] ........ preview ........ [history]
    int y = tabH, tb = S(34), bw = S(34);
    g_rcTool[T_MINI] = { S(4), y, S(4) + bw, y + tb };
    g_rcTool[T_PIN] = { S(4) + bw, y, S(4) + 2 * bw, y + tb };
    g_rcTool[T_NEW] = g_mini ? RECT{ 0, 0, 0, 0 } : RECT{ S(4) + 2 * bw, y, S(4) + 3 * bw, y + tb };
    g_rcTool[T_HIST] = { W - S(4) - bw, y, W - S(4), y + tb };
    g_rcPrev = { (g_mini ? g_rcTool[T_PIN].right : g_rcTool[T_NEW].right) + S(6), y, g_rcTool[T_HIST].left - S(4), y + tb };
    y += tb;
    g_npanel = 0; g_nk = 0;
    int m = S(12);
    if (g_histOpen) {
        g_rcHist = { S(4), y + S(2), W - S(4), Hh - S(46) };
        g_rcHClear = { W - S(48), Hh - S(42), W - S(8), Hh - S(6) };
        return;
    }
    if (calcView()) {
        int bh = g_mini ? S(48) : S(62);
        g_rcBig = { m, y, W - m, y + bh }; y += bh + S(4);
        if (!g_mini && g_mode == M_PRG) {
            for (int i = 0; i < 3; i++) { g_rcRad[i] = { S(4), y, W - S(4), y + S(22) }; y += S(22); }
            g_rcRad[3] = { S(4), y, W - S(4), y + S(42) }; y += S(46);
        }
        layoutPad({ S(4), y, W - S(4), Hh - S(4) });
    } else if (g_mode == M_CNV) {
        y += S(4);
        if (g_cCat) MoveWindow(g_cCat, m, y, W - 2 * m, S(400), TRUE);
        y += g_comboH2() + S(10);
        g_panel[g_npanel++] = { m, y, W - m, y + S(56) };
        if (g_cFrom) placeEdit(g_cFrom, g_panel[0], g_hEdit);
        y += S(60);
        if (g_cFUnit) MoveWindow(g_cFUnit, m, y, W - 2 * m, S(400), TRUE);
        y += g_comboH2() + S(12);
        g_panel[g_npanel++] = { m, y, W - m, y + S(56) };
        if (g_cTo) placeEdit(g_cTo, g_panel[1], g_hEdit);
        y += S(60);
        if (g_cTUnit) MoveWindow(g_cTUnit, m, y, W - 2 * m, S(400), TRUE);
        y += g_comboH2() + S(12);
        layoutPad({ S(4), y, W - S(4), Hh - S(4) });
    } else {
        g_dLbl[0] = { m, y, W - m, y + S(20) }; y += S(22);
        g_panel[g_npanel++] = { m, y, W - m, y + S(40) }; if (g_dFrom) placeEdit(g_dFrom, g_panel[0], g_hEdit2); y += S(46);
        g_dLbl[1] = { m, y, W - m, y + S(20) }; y += S(22);
        g_panel[g_npanel++] = { m, y, W - m, y + S(40) }; if (g_dTo) placeEdit(g_dTo, g_panel[1], g_hEdit2); y += S(46);
        layoutPad({ m - S(2), y, W - m + S(2), y + S(38) }); y += S(48);
        g_dDiff = { m, y, W - m, y + S(34) }; y += S(34);
        g_dDiff2 = { m, y, W - m, y + S(22) }; y += S(32);
        g_dLbl[2] = { m, y, W - m, y + S(20) }; y += S(22);
        g_panel[g_npanel++] = { m, y, W - m, y + S(40) }; if (g_dDays) placeEdit(g_dDays, g_panel[2], g_hEdit2); y += S(44);
        g_dRes = { m, y, W - m, y + S(34) };
    }
}

// ============================================================================
// Date computation
// ============================================================================
struct DateOut { bool ok1, ok2; WCHAR a[64], b[64], d[64]; WCHAR big[200], sm[200], res[160]; SYSTEMTIME s1, s2; };
static void dateCompute(DateOut& o) {
    GetWindowTextW(g_dFrom, o.a, 64); GetWindowTextW(g_dTo, o.b, 64); GetWindowTextW(g_dDays, o.d, 64);
    o.ok1 = parseDate(o.a, &o.s1); o.ok2 = parseDate(o.b, &o.s2);
    o.big[0] = o.sm[0] = 0; wcscpy_s(o.res, 160, L"\x2014");
    if (o.ok1 && o.ok2) {
        SYSTEMTIME x = o.s1, y = o.s2;
        int64_t dn = dayNum(o.s2) - dayNum(o.s1);
        if (dn < 0) { x = o.s2; y = o.s1; dn = -dn; }
        int yy = y.wYear - x.wYear, mm = y.wMonth - x.wMonth, dd = y.wDay - x.wDay;
        if (dd < 0) { mm--; int pm = y.wMonth == 1 ? 12 : y.wMonth - 1, py = y.wMonth == 1 ? y.wYear - 1 : y.wYear; dd += daysInMonth(py, pm); }
        if (mm < 0) { yy--; mm += 12; }
        if (dn == 0) wcscpy_s(o.big, 200, L"Same dates");
        else {
            if (yy) plural(o.big, 200, yy, L"year");
            if (mm) plural(o.big, 200, mm, L"month");
            if (dd / 7) plural(o.big, 200, dd / 7, L"week");
            if (dd % 7) plural(o.big, 200, dd % 7, L"day");
        }
        plural(o.sm, 200, dn, L"day");
        if (dn >= 7) {
            WCHAR w[80] = L""; plural(w, 80, dn / 7, L"week"); if (dn % 7) plural(w, 80, dn % 7, L"day");
            wcscat_s(o.sm, 200, L"  \x2022  "); wcscat_s(o.sm, 200, w);
        }
    } else wcscpy_s(o.big, 200, L"\x2014");
    double nd; int e;
    if (o.ok1 && o.d[0] && evalSci(o.d, &nd, &e) && fabs(nd) < 4e6) {
        SYSTEMTIME r;
        if (fromDayNum(dayNum(o.s1) + (int64_t)llround(nd), &r)) longDate(r, o.res, 160);
    }
}

// ============================================================================
// Painting
// ============================================================================
static void fillR(HDC dc, RECT r, COLORREF c, COLORREF pen, int rad) {
    SelectObject(dc, GetStockObject(DC_BRUSH)); SelectObject(dc, GetStockObject(DC_PEN));
    SetDCBrushColor(dc, c); SetDCPenColor(dc, pen);
    if (rad) RoundRect(dc, r.left, r.top, r.right, r.bottom, rad, rad);
    else Rectangle(dc, r.left, r.top, r.right, r.bottom);
}
static void fill(HDC dc, RECT r, COLORREF c) { SetDCBrushColor(dc, c); FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH)); }
static void text(HDC dc, const WCHAR* s, RECT r, HFONT f, COLORREF c, UINT fmt) {
    SelectObject(dc, f); SetTextColor(dc, c); DrawTextW(dc, s, -1, &r, fmt | DT_NOPREFIX);
}
static void textFit(HDC dc, const WCHAR* s, RECT r, COLORREF c) {
    int len = (int)wcslen(s); HFONT f = g_f.big[2];
    int h = r.bottom - r.top;
    for (int i = 0; i < 3; i++) {
        SelectObject(dc, g_f.big[i]); SIZE sz; GetTextExtentPoint32W(dc, s, len, &sz);
        if (sz.cx <= r.right - r.left && sz.cy <= h + S(10)) { f = g_f.big[i]; break; }
    }
    text(dc, s, r, f, c, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

static void paintKeys(HDC dc) {
    const Pal& P = g_pal;
    for (int i = 0; i < g_nk; i++) {
        const Key& k = *g_kp[i]; RECT r = g_kRc[i];
        bool dis = keyDisabled(k);
        COLORREF base = k.kind == KN ? P.kNum : k.kind == KE ? P.accent : (k.kind == KM || k.kind == KT) ? P.bg : P.kOp;
        COLORREF ink = k.kind == KE ? P.accText : P.text;
        if (!dis) {
            bool pressed = (i == g_down && i == g_hot) || i == g_flash;
            if (pressed) base = k.kind == KE ? blend(base, P.bg, 0.25) : blend(base, P.text, 0.14);
            else if (i == g_hot) base = k.kind == KE ? blend(base, P.bg, 0.12) : blend(base, P.text, 0.07);
        }
        bool flat = (k.kind == KM || k.kind == KT) && base == P.bg;
        if (!flat) fillR(dc, r, base, k.kind == KE ? base : blend(base, P.text, 0.05), S(8));
        WCHAR tmp[16]; const WCHAR* lab = keyLabel(k, tmp);
        HFONT f = (k.kind == KM || k.kind == KT) ? g_f.sm : wcslen(lab) == 1 ? (k.kind == KN ? g_f.num : g_f.op) : g_f.fn;
        COLORREF tc = dis ? blend(P.sub, P.bg, 0.45) : keyOn(k) ? P.accent : (k.kind == KM || k.kind == KT) && k.cmd != X_ANG ? P.text : ink;
        text(dc, lab, r, f, tc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (keyOn(k)) { RECT u = { r.left + (r.right - r.left) / 2 - S(8), r.bottom - S(4), r.left + (r.right - r.left) / 2 + S(8), r.bottom - S(2) }; fill(dc, u, P.accent); }
    }
}

static int histItemH() { return S(66); }
static int histMaxScroll() { int v = g_nh * histItemH() - (g_rcHist.bottom - g_rcHist.top); return v > 0 ? v : 0; }

static void paintHistory(HDC dc) {
    const Pal& P = g_pal;
    RECT L = g_rcHist;
    if (!g_nh) {
        RECT r = { L.left + S(12), L.top + S(12), L.right - S(12), L.top + S(40) };
        text(dc, L"There\x2019s no history yet", r, g_f.sml, P.sub, DT_LEFT | DT_SINGLELINE);
        return;
    }
    int ih = histItemH();
    if (g_hScroll > histMaxScroll()) g_hScroll = histMaxScroll();
    int sd = SaveDC(dc);
    IntersectClipRect(dc, L.left, L.top, L.right, L.bottom);
    WCHAR l1[700], l2[300], tag[160];
    for (int i = 0; i < g_nh; i++) {
        int y = L.top + i * ih - g_hScroll;
        if (y + ih < L.top || y > L.bottom) continue;
        RECT r = { L.left, y, L.right - S(6), y + ih - S(2) };
        if (g_hot == HIT_HITEM + i) fillR(dc, r, blend(P.bg, P.text, 0.07), blend(P.bg, P.text, 0.07), S(8));
        histText(g_hi[i], l1, l2, tag, 300);
        RECT tr = { r.left + S(10), r.top + S(5), r.right - S(10), r.top + S(22) };
        text(dc, tag, tr, g_f.sm, blend(P.sub, P.bg, 0.25), DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
        RECT ar = { r.left + S(10), r.top + S(5), r.right - S(10), r.top + S(24) };
        SIZE ts; SelectObject(dc, g_f.sm); GetTextExtentPoint32W(dc, tag, (int)wcslen(tag), &ts);
        ar.left += ts.cx + S(12);
        if (ar.left < ar.right) text(dc, l1, ar, g_f.lbl, P.sub, DT_RIGHT | DT_SINGLELINE | DT_END_ELLIPSIS);
        RECT br = { r.left + S(10), r.top + S(24), r.right - S(10), r.bottom - S(4) };
        text(dc, l2, br, g_f.diff, P.text, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    RestoreDC(dc, sd);
    int ms = histMaxScroll();
    if (ms > 0) {   // thin scroll indicator
        int lh = L.bottom - L.top, th = lh * lh / (lh + ms); if (th < S(24)) th = S(24);
        int ty = L.top + (lh - th) * g_hScroll / ms;
        RECT sb = { L.right - S(3), ty, L.right - S(1), ty + th };
        fill(dc, sb, blend(P.bg, P.text, 0.3));
    }
    // clear button
    RECT c = g_rcHClear;
    if (g_hot == HIT_HCLEAR) fillR(dc, c, blend(P.bg, P.text, 0.08), blend(P.bg, P.text, 0.08), S(8));
    text(dc, L"\xE74D", c, g_f.icon, P.text, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    RECT cl = { S(12), c.top, c.left - S(8), c.bottom };
    WCHAR cnt[64]; swprintf_s(cnt, 64, L"%d entr%s%s", g_nh, g_nh == 1 ? L"y" : L"ies", g_nh >= kMaxHist ? L" (latest)" : L"");
    text(dc, cnt, cl, g_f.lbl, P.sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

static void paint(HDC dc, RECT rc) {
    const Pal& P = g_pal;
    fill(dc, rc, P.bg);
    SetBkMode(dc, TRANSPARENT);
    // tabs
    if (!g_mini) for (int i = 0; i < M_COUNT; i++) {
        RECT r = g_rcTab[i]; bool sel = i == g_mode && !g_histOpen;
        if (g_hot == HIT_TAB + i && !sel) { RECT h = { r.left + S(2), r.top + S(4), r.right - S(2), r.bottom - S(4) }; fillR(dc, h, blend(P.bg, P.text, 0.07), blend(P.bg, P.text, 0.07), S(8)); }
        text(dc, kModeNames[i], r, i == g_mode ? g_f.tabSel : g_f.tab, i == g_mode ? P.text : P.sub, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (i == g_mode) { int cx = (r.left + r.right) / 2; RECT u = { cx - S(14), r.bottom - S(4), cx + S(14), r.bottom - S(1) }; fillR(dc, u, P.accent, P.accent, S(3)); }
    }
    // toolbar
    const WCHAR* ico[4] = { g_mini ? L"\xE740" : L"\xE73F", g_top ? L"\xE840" : L"\xE718", L"\xE78B", L"\xE81C" };
    for (int i = 0; i < 4; i++) {
        RECT r = g_rcTool[i];
        if (r.right <= r.left) continue;
        RECT b = { r.left + S(2), r.top + S(3), r.right - S(2), r.bottom - S(3) };
        if (g_hot == HIT_TOOL + i) fillR(dc, b, blend(P.bg, P.text, 0.08), blend(P.bg, P.text, 0.08), S(6));
        bool on = (i == T_PIN && g_top) || (i == T_HIST && g_histOpen);
        text(dc, ico[i], r, g_f.icon, on ? P.accent : P.text, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    if (g_histOpen) {
        text(dc, L"History", g_rcPrev, g_f.tabSel, P.text, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        paintHistory(dc);
        return;
    }
    if (calcView()) {
        Calc& c = C(); bool prg = isPrg();
        WCHAR big[700], sml[700]; sml[0] = 0;
        if (c.err[0]) { wcscpy_s(big, 700, c.err); wcscpy_s(sml, 700, c.prev); }
        else if (c.just) {
            if (prg) fmtInt(g_pans, g_radix, big, 700, true); else fmtNum(g_ans, big, 700, true);
            wcscpy_s(sml, 700, c.prev);
        } else {
            wcscpy_s(big, 700, c.n ? c.e : L"0");
            if (!prg && c.n && numStart(c.e, c.n, false) != 0) {
                double v; int e;
                if (evalSci(c.e, &v, &e)) { WCHAR t[96]; fmtNum(v, t, 96, true); swprintf_s(sml, 700, L"= %s", t); }
            }
        }
        RECT sr = g_rcPrev;
        if (!prg && g_hasMem) { text(dc, L"M", sr, g_f.lbl, P.sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE); sr.left += S(18); }
        if (!g_mini && g_mode == M_SCI) { text(dc, kAngNames[g_ang], sr, g_f.sm, P.sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE); sr.left += S(40); }
        text(dc, sml, sr, g_f.sml, P.sub, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        textFit(dc, big, g_rcBig, P.text);
        if (prg && !g_mini) {
            int64_t cur = prgCurrent();
            for (int i = 0; i < 4; i++) {
                RECT r = g_rcRad[i]; bool sel = kRadix[i] == g_radix;
                if (g_hot == HIT_RAD + i && !sel) fillR(dc, r, blend(P.bg, P.text, 0.06), blend(P.bg, P.text, 0.06), S(6));
                if (sel) { RECT b = { r.left + S(2), r.top + S(4), r.left + S(5), r.top + S(18) }; fillR(dc, b, P.accent, P.accent, S(3)); }
                RECT lr = { r.left + S(12), r.top + S(2), r.left + S(52), r.bottom };
                text(dc, kRadName[i], lr, sel ? g_f.radSel : g_f.rad, sel ? P.text : P.sub, DT_LEFT | DT_TOP | DT_SINGLELINE);
                WCHAR v[160]; fmtInt(cur, kRadix[i], v, 160, true);
                RECT vr = { r.left + S(56), r.top + S(2), r.right - S(8), r.bottom };
                text(dc, v, vr, sel ? g_f.radSel : g_f.rad, sel ? P.text : P.sub, DT_LEFT | DT_TOP | DT_WORDBREAK);
            }
        }
    } else {
        for (int i = 0; i < g_npanel; i++) {
            RECT r = g_panel[i];
            fillR(dc, r, P.edit, blend(P.edit, P.text, 0.10), S(8));
            RECT u = { r.left + S(4), r.bottom - S(2), r.right - S(4), r.bottom - S(1) };
            fill(dc, u, blend(P.edit, P.text, 0.25));
        }
        if (g_mode == M_DATE && g_dFrom) {
            DateOut o; dateCompute(o);
            const WCHAR* lbl[3] = { L"From", L"To", L"Add (+) or subtract (\x2212) days from \x201C" L"From\x201D" };
            for (int i = 0; i < 3; i++) text(dc, lbl[i], g_dLbl[i], g_f.lbl, P.sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            WCHAR t[160];
            for (int i = 0; i < 2; i++) {
                bool ok = i ? o.ok2 : o.ok1;
                if (ok) longDate(i ? o.s2 : o.s1, t, 160); else wcscpy_s(t, 160, L"Invalid date (use YYYY-MM-DD)");
                text(dc, t, g_dLbl[i], g_f.lbl, ok ? P.sub : RGB(232, 72, 85), DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            }
            text(dc, o.big, g_dDiff, g_f.diff, P.text, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            text(dc, o.sm, g_dDiff2, g_f.sml, P.sub, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            text(dc, o.res, g_dRes, g_f.diff, P.text, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
    }
    paintKeys(dc);
}

// ============================================================================
// Controls (lazy)
// ============================================================================
static void themeCtl(HWND h) {
    if (!h) return;
    SetWindowTheme(h, g_dark ? L"DarkMode_CFD" : L"Explorer", NULL);
    COMBOBOXINFO ci = { sizeof ci };
    if (GetComboBoxInfo(h, &ci) && ci.hwndList) SetWindowTheme(ci.hwndList, g_dark ? L"DarkMode_Explorer" : L"Explorer", NULL);
}
static HWND mkCtl(const WCHAR* cls, DWORD style, int id, HFONT f) {
    HWND h = CreateWindowExW(0, cls, L"", WS_CHILD | WS_TABSTOP | style, 0, 0, 10, 10, g_hwnd, (HMENU)(INT_PTR)id, g_inst, NULL);
    SendMessageW(h, WM_SETFONT, (WPARAM)f, FALSE);
    if (!wcscmp(cls, L"EDIT")) SendMessageW(h, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(2), S(2)));
    themeCtl(h);
    return h;
}
static void measureCombo() {
    if (!g_cCat) return;
    RECT r; GetWindowRect(g_cCat, &r); g_comboH = r.bottom - r.top;
}
static void ensureConverter() {
    if (g_cCat) return;
    g_initing = true;
    g_cCat = mkCtl(L"COMBOBOX", CBS_DROPDOWNLIST | WS_VSCROLL, ID_CAT, g_f.ui);
    g_cFrom = mkCtl(L"EDIT", ES_AUTOHSCROLL, ID_FROM, g_f.edit);
    g_cFUnit = mkCtl(L"COMBOBOX", CBS_DROPDOWNLIST | WS_VSCROLL, ID_FUNIT, g_f.ui);
    g_cTo = mkCtl(L"EDIT", ES_AUTOHSCROLL | ES_READONLY, ID_TO, g_f.edit);
    g_cTUnit = mkCtl(L"COMBOBOX", CBS_DROPDOWNLIST | WS_VSCROLL, ID_TUNIT, g_f.ui);
    for (int i = 0; i < kNumCats; i++) SendMessageW(g_cCat, CB_ADDSTRING, 0, (LPARAM)kCats[i].name);
    if (g_ccat < 0 || g_ccat >= kNumCats) g_ccat = 0;
    SendMessageW(g_cCat, CB_SETCURSEL, g_ccat, 0);
    cnvFillUnits(g_ccat, g_cfu, g_ctu);
    measureCombo();
    SetWindowTextW(g_cFrom, L"1");
    cnvRecompute();
    g_initing = false;
}
static void ensureDate() {
    if (g_dFrom) return;
    g_initing = true;
    g_dFrom = mkCtl(L"EDIT", ES_AUTOHSCROLL, ID_DFROM, g_f.edit2);
    g_dTo = mkCtl(L"EDIT", ES_AUTOHSCROLL, ID_DTO, g_f.edit2);
    g_dDays = mkCtl(L"EDIT", ES_AUTOHSCROLL, ID_DDAYS, g_f.edit2);
    WCHAR t[32]; todayStr(t, 32);
    SetWindowTextW(g_dFrom, t); SetWindowTextW(g_dTo, t); SetWindowTextW(g_dDays, L"30");
    g_initing = false;
}
static void showControls() {
    bool vis = !g_histOpen && !g_mini;
    int c = vis && g_mode == M_CNV ? SW_SHOW : SW_HIDE, d = vis && g_mode == M_DATE ? SW_SHOW : SW_HIDE;
    HWND cs[] = { g_cCat, g_cFrom, g_cFUnit, g_cTo, g_cTUnit }, ds[] = { g_dFrom, g_dTo, g_dDays };
    for (HWND h : cs) if (h) ShowWindow(h, c);
    for (HWND h : ds) if (h) ShowWindow(h, d);
}

static void applyTheme() {
    g_dark = readDark();
    g_pal = g_dark ? DARK : LIGHT;
    BOOL d = g_dark;
    DwmSetWindowAttribute(g_hwnd, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &d, sizeof d);
    if (g_brBg) DeleteObject(g_brBg);
    if (g_brEdit) DeleteObject(g_brEdit);
    g_brBg = CreateSolidBrush(g_pal.bg); g_brEdit = CreateSolidBrush(g_pal.edit);
    HWND all[] = { g_cCat, g_cFrom, g_cFUnit, g_cTo, g_cTUnit, g_dFrom, g_dTo, g_dDays };
    for (HWND h : all) themeCtl(h);
    RedrawWindow(g_hwnd, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

// Converter / date history commits (recorded once the input has settled)
static void cnvCommit() {
    g_cnvPending = false; KillTimer(g_hwnd, 2);
    if (!g_cFrom) return;
    WCHAR in[200], s[200], to[96];
    GetWindowTextW(g_cFrom, in, 200); GetWindowTextW(g_cTo, to, 96);
    stripTabs(in, s, 200);
    bool blank = true; for (WCHAR* p = s; *p; p++) if (*p != L' ') blank = false;
    if (blank || to[0] == 0x2014) return;
    WCHAR line[400];
    swprintf_s(line, 400, L"C\t%d\t%d\t%d\t%s\t%s", (int)SendMessageW(g_cCat, CB_GETCURSEL, 0, 0),
               (int)SendMessageW(g_cFUnit, CB_GETCURSEL, 0, 0), (int)SendMessageW(g_cTUnit, CB_GETCURSEL, 0, 0), s, g_cnvRaw);
    if (wcscmp(line, g_lastCnv)) { wcscpy_s(g_lastCnv, 400, line); histAppend(line); }
}
static void dateCommit() {
    g_datePending = false; KillTimer(g_hwnd, 3);
    if (!g_dFrom) return;
    DateOut o; dateCompute(o);
    if (!o.ok1 || !o.ok2) return;
    WCHAR a[64], b[64], d[64], sum[200], line[400];
    stripTabs(o.a, a, 64); stripTabs(o.b, b, 64); stripTabs(o.d, d, 64); stripTabs(o.big, sum, 200);
    swprintf_s(line, 400, L"D\t%s\t%s\t%s\t%s", a, b, d, sum);
    if (wcscmp(line, g_lastDate)) { wcscpy_s(g_lastDate, 400, line); histAppend(line); }
}
static void flushPending() {
    if (g_cnvPending) cnvCommit();
    if (g_datePending) dateCommit();
}

static void focusMode() {
    if (g_histOpen || calcView()) SetFocus(g_hwnd);
    else if (g_mode == M_CNV) { SetFocus(g_cFrom); SendMessageW(g_cFrom, EM_SETSEL, 0, -1); }
    else if (g_mode == M_DATE) SetFocus(g_dFrom);
}
static void setMode(int m) {
    if (m < 0 || m >= M_COUNT) return;
    if (m != g_mode) flushPending();
    g_histOpen = false;
    g_mode = m; g_hot = g_down = g_flash = -1;
    if (!g_mini && m == M_CNV) ensureConverter();
    if (!g_mini && m == M_DATE) ensureDate();
    layout(); showControls(); focusMode();
    InvalidateRect(g_hwnd, NULL, FALSE);
}
static void toggleHistory() {
    g_histOpen = !g_histOpen;
    if (g_histOpen) { flushPending(); histLoad(); g_hScroll = 0; }
    g_hot = g_down = -1;
    layout(); showControls(); focusMode();
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void setRadix(int r) {
    Calc& c = g_pc; int64_t v = 0; bool ok = false;
    if (c.err[0]) clearAll(c);
    else if (c.just) { v = g_pans; ok = true; }
    else if (c.n) { int e; ok = evalPrg(c.e, &v, &e); }
    g_radix = r;
    if (ok) { g_pans = v; c.just = true; trunc(c, 0); c.prev[0] = 0; }
    else if (c.n) clearAll(c);
    g_plast = ok ? v : 0;
}

// ============================================================================
// Always on top, mini mode, new window
// ============================================================================
// DWM transitions (fade/zoom on open, close, minimize, maximize) for this window only.
static void applyAnim() {
    BOOL off = !g_anim;
    DwmSetWindowAttribute(g_hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &off, sizeof off);
}
static void setTop(bool on) {
    g_top = on;
    SetWindowPos(g_hwnd, on ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    InvalidateRect(g_hwnd, NULL, FALSE);
}
static RECT defaultMiniRect(RECT from) {
    RECT r = { 0, 0, S(250), S(350) };
    AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, g_dpi);
    return { from.left, from.top, from.left + r.right - r.left, from.top + r.bottom - r.top };
}
static void enterMini(int show) {
    if (g_mini) return;
    flushPending();
    WINDOWPLACEMENT wp = { sizeof wp };
    GetWindowPlacement(g_hwnd, &wp);
    g_normRc = wp.rcNormalPosition; g_normMax = wp.showCmd == SW_SHOWMAXIMIZED;
    g_miniPrevMode = g_mode; g_miniPrevTop = g_top;
    g_mini = true; g_histOpen = false;
    g_mode = M_STD;
    showControls();
    wp.showCmd = (UINT)show;
    wp.rcNormalPosition = g_hasMiniRc ? g_miniRc : defaultMiniRect(g_normRc);
    SetWindowPlacement(g_hwnd, &wp);
    setTop(true);
    setMode(M_STD);
}
static void exitMini() {
    if (!g_mini) return;
    WINDOWPLACEMENT wp = { sizeof wp };
    GetWindowPlacement(g_hwnd, &wp);
    g_miniRc = wp.rcNormalPosition; g_hasMiniRc = true;
    g_mini = false; g_histOpen = false;
    g_mode = g_miniPrevMode;
    wp.showCmd = g_normMax ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
    wp.rcNormalPosition = g_normRc;
    SetWindowPlacement(g_hwnd, &wp);
    setTop(g_miniPrevTop);
    setMode(g_miniPrevMode);
}
static void newWindow() {
    RECT r; GetWindowRect(g_hwnd, &r);
    WCHAR cmd[MAX_PATH + 64];
    swprintf_s(cmd, MAX_PATH + 64, L"\"%s\" --pos %d,%d", g_exe, r.left + S(30), r.top + S(30));
    STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi;
    if (CreateProcessW(g_exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
}

// ============================================================================
// Actions
// ============================================================================
static void copyText(const WCHAR* s) {
    if (!OpenClipboard(g_hwnd)) return;
    EmptyClipboard();
    size_t n = (wcslen(s) + 1) * sizeof(WCHAR);
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, n);
    if (g) { memcpy(GlobalLock(g), s, n); GlobalUnlock(g); SetClipboardData(CF_UNICODETEXT, g); }
    CloseClipboard();
}
static void doCopy() {
    Calc& c = C(); WCHAR b[700];
    if (c.err[0]) return;
    if (c.just) ansStr(b, 700);
    else if (!c.n) wcscpy_s(b, 700, L"0");
    else {
        double v = 0; int64_t iv = 0; int e;
        if (isPrg() ? evalPrg(c.e, &iv, &e) : evalSci(c.e, &v, &e)) { if (isPrg()) fmtInt(iv, g_radix, b, 700, false); else fmtNum(v, b, 700, false); }
        else {
            int k = 0;
            for (int i = 0; i < c.n && k < 698; i++) {
                WCHAR ch = c.e[i];
                b[k++] = ch == CH_MINUS ? L'-' : ch == CH_MUL ? L'*' : ch == CH_DIV ? L'/' : ch;
            }
            b[k] = 0;
        }
    }
    copyText(b);
}
static void doPaste() {
    if (!OpenClipboard(g_hwnd)) return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    WCHAR b[512]; int k = 0;
    if (h) {
        const WCHAR* s = (const WCHAR*)GlobalLock(h);
        if (s) {
            for (; *s && k < 500; s++) {
                WCHAR ch = *s;
                if (ch == L',' || ch == L'\r' || ch == L'\n' || ch == L'\t' || ch == L'_') continue;
                if (ch == L'*') ch = CH_MUL; else if (ch == L'/') ch = CH_DIV; else if (ch == L'-' && k > 0) ch = CH_MINUS;
                if (isPrg() && ch >= L'a' && ch <= L'f') ch = (WCHAR)(ch - 32);
                b[k++] = ch;
            }
        }
        GlobalUnlock(h);
    }
    CloseClipboard();
    b[k] = 0;
    if (!k) return;
    Calc& c = C();
    if (c.err[0] || c.just) clearAll(c);
    app(c, b);
}

static void cnvAct(WORD cmd, const WCHAR* ins) {
    WCHAR t[256]; GetWindowTextW(g_cFrom, t, 250); size_t n = wcslen(t);
    switch (cmd) {
    case X_INS:
        if (ins[0] == L'.') { if (wcschr(t, L'.')) break; if (!n || (n == 1 && t[0] == L'-')) wcscat_s(t, 256, L"0"); }
        else if (!wcscmp(t, L"0")) t[0] = 0;
        else if (!wcscmp(t, L"-0")) t[1] = 0;
        wcscat_s(t, 256, ins); break;
    case X_BS: if (n) t[n - 1] = 0; break;
    case X_CE: t[0] = 0; break;
    case X_NEG:
        if (t[0] == L'-') memmove(t, t + 1, n * sizeof(WCHAR));
        else { memmove(t + 1, t, (n + 1) * sizeof(WCHAR)); t[0] = L'-'; }
        break;
    case X_SWAP: {
        int fu = (int)SendMessageW(g_cFUnit, CB_GETCURSEL, 0, 0), tu = (int)SendMessageW(g_cTUnit, CB_GETCURSEL, 0, 0);
        SendMessageW(g_cFUnit, CB_SETCURSEL, tu, 0); SendMessageW(g_cTUnit, CB_SETCURSEL, fu, 0);
        WCHAR to[96]; GetWindowTextW(g_cTo, to, 96);
        if (to[0] != 0x2014) wcscpy_s(t, 256, g_cnvRaw);
        break; }
    default: return;
    }
    SetWindowTextW(g_cFrom, t);
    int l = GetWindowTextLengthW(g_cFrom);
    SetFocus(g_cFrom); SendMessageW(g_cFrom, EM_SETSEL, l, l);
    cnvRecompute();
}
static void dateAct(WORD cmd) {
    WCHAR t[32], a[64], b[64];
    switch (cmd) {
    case X_DTF: todayStr(t, 32); SetWindowTextW(g_dFrom, t); break;
    case X_DTT: todayStr(t, 32); SetWindowTextW(g_dTo, t); break;
    case X_DSWAP: GetWindowTextW(g_dFrom, a, 64); GetWindowTextW(g_dTo, b, 64); SetWindowTextW(g_dFrom, b); SetWindowTextW(g_dTo, a); break;
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static uint64_t g_rng;
static void doAct(WORD cmd, const WCHAR* ins) {
    if (!calcView()) {
        if (g_mode == M_CNV) cnvAct(cmd, ins); else dateAct(cmd);
        return;
    }
    Calc& c = C();
    WCHAR b[128]; double v;
    switch (cmd) {
    case X_INS: insertText(ins); break;
    case X_EQ: doEquals(); break;
    case X_CLR: clearAll(c); break;
    case X_CE: {
        if (c.err[0] || c.just) { clearAll(c); break; }
        int i = operandStart(c, isPrg());
        if (i >= 0) trunc(c, i);
        break; }
    case X_BS: doBackspace(); break;
    case X_NEG: doNegate(); break;
    case X_RECIP: doWrap(W_RECIP); break;
    case X_SQRW: doWrap(W_SQR); break;
    case X_SQRTW: doWrap(W_SQRT); break;
    case X_MC: g_mem = 0; g_hasMem = false; break;
    case X_MR: if (g_hasMem) { fmtNum(g_mem, b, 128, false); if (g_mem < 0) { WCHAR w[140]; swprintf_s(w, 140, L"(%s)", b); insertOperand(w); } else insertOperand(b); } break;
    case X_MS: if (curValue(&v)) { g_mem = v; g_hasMem = true; } break;
    case X_MP: if (curValue(&v)) { g_mem += v; g_hasMem = true; } break;
    case X_MM: if (curValue(&v)) { g_mem -= v; g_hasMem = true; } break;
    case X_ANG: g_ang = (g_ang + 1) % 3; break;
    case X_2ND: g_inv = !g_inv; break;
    case X_HYP: g_hyp = !g_hyp; break;
    case X_RAND: {
        if (!g_rng) { LARGE_INTEGER q; QueryPerformanceCounter(&q); g_rng = (uint64_t)q.QuadPart * 0x9E3779B97F4A7C15ULL | 1; }
        g_rng ^= g_rng << 13; g_rng ^= g_rng >> 7; g_rng ^= g_rng << 17;
        fmtNum((double)(g_rng >> 11) / 9007199254740992.0, b, 128, false);
        insertOperand(b); break; }
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void flashKey(WORD cmd, const WCHAR* ins) {
    WCHAR tmp[16];
    for (int i = 0; i < g_nk; i++) {
        const Key& k = *g_kp[i];
        if (k.cmd != cmd) continue;
        const WCHAR* ki = keyIns(k, tmp);
        if (ins && (!ki || wcscmp(ki, ins))) continue;
        g_flash = i; SetTimer(g_hwnd, 1, 110, NULL); return;
    }
}
static void keyAct(WORD cmd, const WCHAR* ins) { flashKey(cmd, ins); doAct(cmd, ins); }

static void onChar(WCHAR ch) {
    if (g_histOpen) {
        toggleHistory();
        if (ch == 27) return;
    }
    bool prg = isPrg() && !g_mini, sci = g_mode == M_SCI && !g_mini;
    WCHAR s[2] = { ch, 0 };
    if (ch == 3) { doCopy(); return; }
    if (ch == 22) { doPaste(); InvalidateRect(g_hwnd, NULL, FALSE); return; }
    if (isDig(ch)) { if (prg && ch - L'0' >= g_radix) return; keyAct(X_INS, s); return; }
    if (prg && g_radix == 16 && hexv(ch) >= 10) { s[0] = (WCHAR)(ch & ~0x20); keyAct(X_INS, s); return; }
    switch (ch) {
    case L'.': case L',': if (!prg) keyAct(X_INS, L"."); return;
    case L'+': keyAct(X_INS, L"+"); return;
    case L'-': keyAct(X_INS, L"\x2212"); return;
    case L'*': keyAct(X_INS, L"\xD7"); return;
    case L'/': keyAct(X_INS, L"\xF7"); return;
    case L'(': keyAct(X_INS, L"("); return;
    case L')': keyAct(X_INS, L")"); return;
    case L'=': case L'\r': keyAct(X_EQ, NULL); return;
    case L'\b': keyAct(X_BS, NULL); return;
    case 27: keyAct(X_CLR, NULL); return;
    }
    if (prg) {
        switch (ch) {
        case L'&': keyAct(X_INS, L" AND "); return;
        case L'|': keyAct(X_INS, L" OR "); return;
        case L'^': keyAct(X_INS, L" XOR "); return;
        case L'~': keyAct(X_INS, L"NOT("); return;
        case L'<': keyAct(X_INS, L" << "); return;
        case L'>': keyAct(X_INS, L" >> "); return;
        case L'%': keyAct(X_INS, L" mod "); return;
        }
        return;
    }
    switch (ch) {
    case L'%': keyAct(X_INS, L"%"); return;
    case L'^': doAct(X_INS, L"^"); return;
    case L'!': doAct(X_INS, L"!"); return;
    case L'@': keyAct(X_SQRTW, NULL); return;
    case L'q': keyAct(X_SQRW, NULL); return;
    case L'r': keyAct(X_RECIP, NULL); return;
    }
    if (!sci) return;
    WCHAR tmp[16];
    const WCHAR* trig = ch == L's' ? L"sin" : ch == L'o' ? L"cos" : ch == L't' ? L"tan" : NULL;
    if (trig) { swprintf_s(tmp, 16, L"%s%s%s(", g_inv ? L"a" : L"", trig, g_hyp ? L"h" : L""); doAct(X_INS, tmp); return; }
    switch (ch) {
    case L'n': keyAct(X_INS, L"ln("); return;
    case L'l': keyAct(X_INS, L"log("); return;
    case L'p': keyAct(X_INS, L"\x3C0"); return;
    case L'e': keyAct(X_INS, L"e"); return;
    case L'E': keyAct(X_INS, L"E"); return;
    case L'a': doAct(X_INS, L"ans"); return;
    }
}

// Click on a history entry: bring that calculation back.
static void histRestore(int i) {
    if (i < 0 || i >= g_nh) return;
    HItem& h = g_hi[i];
    WCHAR t = h.f[1][0];
    if (t != L'S' && g_mini) exitMini();
    g_histOpen = false;
    if (t == L'S') {
        if (!g_mini) setMode(h.f[2][0] == L'1' ? M_SCI : M_STD); else setMode(M_STD);
        clearAll(g_sc); g_ans = wcstod(h.f[4], NULL); g_sc.just = true;
        swprintf_s(g_sc.prev, 640, L"%s =", h.f[3]);
    } else if (t == L'P') {
        int r = _wtoi(h.f[4]); g_radix = (r == 16 || r == 8 || r == 2) ? r : 10;
        setMode(M_PRG);
        clearAll(g_pc); g_pans = _wcstoi64(h.f[3], NULL, 10); g_pc.just = true;
        swprintf_s(g_pc.prev, 640, L"%s =", h.f[2]);
    } else if (t == L'C') {
        int ci = _wtoi(h.f[2]);
        if (ci < 0 || ci >= kNumCats) return;
        setMode(M_CNV);
        g_initing = true;
        SendMessageW(g_cCat, CB_SETCURSEL, ci, 0);
        cnvFillUnits(ci, _wtoi(h.f[3]), _wtoi(h.f[4]));
        SetWindowTextW(g_cFrom, h.f[5]);
        cnvRecompute();
        g_initing = false;
        swprintf_s(g_lastCnv, 400, L"C\t%d\t%s\t%s\t%s\t%s", ci, h.f[3], h.f[4], h.f[5], h.f[6]);
    } else if (t == L'D') {
        setMode(M_DATE);
        g_initing = true;
        SetWindowTextW(g_dFrom, h.f[2]); SetWindowTextW(g_dTo, h.f[3]); SetWindowTextW(g_dDays, h.f[4]);
        g_initing = false;
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

// ============================================================================
// Paths & settings (portable: data next to the exe, or %LOCALAPPDATA%\LiteCalc if read-only)
// ============================================================================
// The admin-only copy that the default-calculator redirect runs (see setDefaultFlow).
static void systemCopyDir(WCHAR* o) { ExpandEnvironmentStringsW(L"%ProgramFiles%\\LiteCalc", o, MAX_PATH); }
static void systemCopyExe(WCHAR* o) { systemCopyDir(o); wcscat_s(o, MAX_PATH, L"\\LiteCalc.exe"); }

static void initPaths() {
    GetModuleFileNameW(NULL, g_exe, MAX_PATH);
    wcscpy_s(g_exeDir, MAX_PATH, g_exe);
    WCHAR* s = wcsrchr(g_exeDir, L'\\'); if (s) *s = 0;
    WCHAR sysDir[MAX_PATH]; systemCopyDir(sysDir);
    bool sysCopy = !_wcsicmp(g_exeDir, sysDir);   // never write data into Program Files, even when elevated
    swprintf_s(g_ini, MAX_PATH, L"%s\\calc.ini", g_exeDir);
    HANDLE h = sysCopy ? INVALID_HANDLE_VALUE
        : CreateFileW(g_ini, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_ALWAYS, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) { CloseHandle(h); wcscpy_s(g_dataDir, MAX_PATH, g_exeDir); }
    else {
        // read-only folder: share the installed copy's settings and history if LiteCalc is installed
        WCHAR inst[MAX_PATH];
        ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\Programs\\LiteCalc\\LiteCalc.exe", inst, MAX_PATH);
        if (GetFileAttributesW(inst) != INVALID_FILE_ATTRIBUTES) ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\Programs\\LiteCalc", g_dataDir, MAX_PATH);
        else ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\LiteCalc", g_dataDir, MAX_PATH);
        CreateDirectoryW(g_dataDir, NULL);
        swprintf_s(g_ini, MAX_PATH, L"%s\\calc.ini", g_dataDir);
    }
    swprintf_s(g_histPath, MAX_PATH, L"%s\\calc-history.txt", g_dataDir);
}

// Process hardening, applied first thing in wWinMain.
//  * DLLs loaded later (delay-loaded version/comctl32/shell32/ole32, and anything Windows loads on
//    our behalf) are searched in System32 only, never in the exe's folder: a planted DLL next to a
//    portable calc.exe (e.g. in Downloads) cannot run inside LiteCalc. Static imports are covered by
//    the /DEPENDENTLOADFLAG:0x800 linker option.
//  * No DLLs from network shares or low-integrity locations; System32 preferred.
//  * No legacy injection points (AppInit_DLLs, global window-hook DLLs, legacy IMEs, Winsock LSPs).
static void hardenProcess() {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    PROCESS_MITIGATION_IMAGE_LOAD_POLICY il = {};
    il.NoRemoteImages = 1; il.NoLowMandatoryLabelImages = 1; il.PreferSystem32Images = 1;
    SetProcessMitigationPolicy(ProcessImageLoadPolicy, &il, sizeof il);
    PROCESS_MITIGATION_EXTENSION_POINT_DISABLE_POLICY ep = {};
    ep.DisableExtensionPoints = 1;
    SetProcessMitigationPolicy(ProcessExtensionPointDisablePolicy, &ep, sizeof ep);
}

static RECT g_iniRc; static bool g_hasIniRc, g_iniMini;
static int iniInt(const WCHAR* k, int def) { return (int)GetPrivateProfileIntW(L"calc", k, def, g_ini); }
static void iniSet(const WCHAR* k, int v) { WCHAR b[16]; swprintf_s(b, 16, L"%d", v); WritePrivateProfileStringW(L"calc", k, b, g_ini); }
static bool iniRect(const WCHAR* p, RECT* r) {
    WCHAR k[8];
    swprintf_s(k, 8, L"%sw", p); int w = iniInt(k, 0);
    swprintf_s(k, 8, L"%sh", p); int h = iniInt(k, 0);
    if (w < 100 || h < 100) return false;
    swprintf_s(k, 8, L"%sx", p); r->left = iniInt(k, 0);
    swprintf_s(k, 8, L"%sy", p); r->top = iniInt(k, 0);
    r->right = r->left + w; r->bottom = r->top + h;
    return MonitorFromRect(r, MONITOR_DEFAULTTONULL) != NULL;
}
static void iniSetRect(const WCHAR* p, RECT r) {
    WCHAR k[8];
    swprintf_s(k, 8, L"%sx", p); iniSet(k, r.left);
    swprintf_s(k, 8, L"%sy", p); iniSet(k, r.top);
    swprintf_s(k, 8, L"%sw", p); iniSet(k, r.right - r.left);
    swprintf_s(k, 8, L"%sh", p); iniSet(k, r.bottom - r.top);
}
static void loadIni() {
    g_mode = iniInt(L"mode", M_STD); if (g_mode < 0 || g_mode >= M_COUNT) g_mode = M_STD;
    g_ang = iniInt(L"angle", 0) % 3;
    int r = iniInt(L"radix", 10); g_radix = (r == 16 || r == 8 || r == 2) ? r : 10;
    g_ccat = iniInt(L"cat", 0); g_cfu = iniInt(L"from", -1); g_ctu = iniInt(L"to", -1);
    g_top = iniInt(L"top", 0) != 0;
    g_anim = iniInt(L"anim", 0) != 0;
    g_iniMini = iniInt(L"mini", 0) != 0;
    g_hasIniRc = iniRect(L"", &g_iniRc);
    g_hasMiniRc = iniRect(L"m", &g_miniRc);
}
static void saveIni() {
    WINDOWPLACEMENT wp = { sizeof wp };
    GetWindowPlacement(g_hwnd, &wp);
    if (g_mini) { g_miniRc = wp.rcNormalPosition; g_hasMiniRc = true; iniSetRect(L"", g_normRc); }
    else iniSetRect(L"", wp.rcNormalPosition);
    if (g_hasMiniRc) iniSetRect(L"m", g_miniRc);
    iniSet(L"mini", g_mini);
    iniSet(L"top", g_mini ? g_miniPrevTop : g_top);
    iniSet(L"mode", g_mini ? g_miniPrevMode : g_mode);
    iniSet(L"angle", g_ang); iniSet(L"radix", g_radix); iniSet(L"anim", g_anim);
    if (g_cCat) {
        iniSet(L"cat", (int)SendMessageW(g_cCat, CB_GETCURSEL, 0, 0));
        iniSet(L"from", (int)SendMessageW(g_cFUnit, CB_GETCURSEL, 0, 0));
        iniSet(L"to", (int)SendMessageW(g_cTUnit, CB_GETCURSEL, 0, 0));
    }
}

// ============================================================================
// Install / uninstall / default calculator
// ============================================================================
static const WCHAR* kUninstKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\LiteCalc";
static const WCHAR* kAppPathKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\LiteCalc.exe";
static const WCHAR* kCalcKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\AppKey\\18";
static const WCHAR* kIfeoKey = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Image File Execution Options\\calc.exe";
static bool g_cli;   // running from the command line (no main window)

static int msg(const WCHAR* text, UINT flags) { return MessageBoxW(g_cli ? NULL : g_hwnd, text, L"LiteCalc", flags); }
static void installDir(WCHAR* o) { ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\Programs\\LiteCalc", o, MAX_PATH); }
static void installedExe(WCHAR* o) { installDir(o); wcscat_s(o, MAX_PATH, L"\\LiteCalc.exe"); }
// Named "... Calculator" so that typing "calculator" in Start search finds it (not only Microsoft's app).
static void startMenuLink(WCHAR* o) { ExpandEnvironmentStringsW(L"%APPDATA%\\Microsoft\\Windows\\Start Menu\\Programs\\LiteCalc Calculator.lnk", o, MAX_PATH); }
static void oldStartMenuLink(WCHAR* o) { ExpandEnvironmentStringsW(L"%APPDATA%\\Microsoft\\Windows\\Start Menu\\Programs\\LiteCalc.lnk", o, MAX_PATH); }   // name used before 1.17
static bool fileExists(const WCHAR* p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }
static bool isInstalledSelf() { WCHAR d[MAX_PATH]; installedExe(d); return !_wcsicmp(d, g_exe); }
static bool isElevated() {
    HANDLE t; TOKEN_ELEVATION e; DWORD sz; bool r = false;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) {
        if (GetTokenInformation(t, TokenElevation, &e, sizeof e, &sz)) r = e.TokenIsElevated != 0;
        CloseHandle(t);
    }
    return r;
}
static void regStr(HKEY root, const WCHAR* key, const WCHAR* name, const WCHAR* val) {
    HKEY k;
    if (RegCreateKeyExW(root, key, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) == ERROR_SUCCESS) {
        RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)val, (DWORD)((wcslen(val) + 1) * sizeof(WCHAR)));
        RegCloseKey(k);
    }
}
static void regDword(HKEY root, const WCHAR* key, const WCHAR* name, DWORD v) {
    HKEY k;
    if (RegCreateKeyExW(root, key, 0, NULL, 0, KEY_SET_VALUE, NULL, &k, NULL) == ERROR_SUCCESS) {
        RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE*)&v, sizeof v); RegCloseKey(k);
    }
}
static bool regHasLiteCalc(HKEY root, const WCHAR* key, const WCHAR* name, DWORD flags) {
    WCHAR v[MAX_PATH * 2]; DWORD sz = sizeof v;
    if (RegGetValueW(root, key, name, RRF_RT_REG_SZ | flags, NULL, v, &sz) != ERROR_SUCCESS) return false;
    _wcslwr_s(v, MAX_PATH * 2);
    return wcsstr(v, L"litecalc.exe") != NULL;
}
static bool isDefaultSet() { return regHasLiteCalc(HKEY_LOCAL_MACHINE, kIfeoKey, L"Debugger", RRF_SUBKEY_WOW6464KEY); }

static bool makeShortcut(const WCHAR* lnk, const WCHAR* target) {
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    bool init = SUCCEEDED(hr);
    IShellLinkW* sl = NULL;
    hr = CoCreateInstance(CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**)&sl);
    if (SUCCEEDED(hr)) {
        sl->SetPath(target); sl->SetDescription(L"LiteCalc - fast calculator (Standard, Scientific, Programmer, Converter, Date)"); sl->SetIconLocation(target, 0);
        IPersistFile* pf = NULL;
        hr = sl->QueryInterface(IID_IPersistFile, (void**)&pf);
        if (SUCCEEDED(hr)) { hr = pf->Save(lnk, TRUE); pf->Release(); }
        sl->Release();
    }
    if (init) CoUninitialize();
    return SUCCEEDED(hr);
}
static DWORD runElevated(const WCHAR* exe, const WCHAR* args) {
    SHELLEXECUTEINFOW sei = { sizeof sei };
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.hwnd = g_cli ? NULL : g_hwnd;
    sei.lpVerb = L"runas"; sei.lpFile = exe; sei.lpParameters = args; sei.nShow = SW_HIDE;
    if (!ShellExecuteExW(&sei) || !sei.hProcess) return 1;
    WaitForSingleObject(sei.hProcess, 120000);
    DWORD code = 1; GetExitCodeProcess(sei.hProcess, &code); CloseHandle(sei.hProcess);
    return code;
}
// Image File Execution Options: Windows starts the "Debugger" instead of calc.exe (needs admin).
static bool ifeoSet(bool on, const WCHAR* exePath) {
    const REGSAM views[2] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
    bool ok = true;
    for (REGSAM v : views) {
        HKEY k;
        if (on) {
            if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, kIfeoKey, 0, NULL, 0, KEY_SET_VALUE | v, NULL, &k, NULL) != ERROR_SUCCESS) { ok = false; continue; }
            WCHAR q[MAX_PATH + 4]; swprintf_s(q, MAX_PATH + 4, L"\"%s\"", exePath);
            if (RegSetValueExW(k, L"Debugger", 0, REG_SZ, (const BYTE*)q, (DWORD)((wcslen(q) + 1) * sizeof(WCHAR))) != ERROR_SUCCESS) ok = false;
            RegCloseKey(k);
        } else if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kIfeoKey, 0, KEY_SET_VALUE | KEY_QUERY_VALUE | v, &k) == ERROR_SUCCESS) {
            LSTATUS s = RegDeleteValueW(k, L"Debugger");
            if (s != ERROR_SUCCESS && s != ERROR_FILE_NOT_FOUND) ok = false;
            DWORD subs = 1, vals = 1;
            RegQueryInfoKeyW(k, NULL, NULL, NULL, &subs, NULL, NULL, &vals, NULL, NULL, NULL, NULL);
            RegCloseKey(k);
            if (!subs && !vals) RegDeleteKeyExW(HKEY_LOCAL_MACHINE, kIfeoKey, v, 0);
        }
    }
    return ok;
}

// The redirect is machine-wide and also fires for elevated programs that start calc.exe, so it must
// point at a file only administrators can change: a copy in %ProgramFiles%\LiteCalc. (Pointing it at
// the per-user install would let anything running as the user swap the exe and gain admin rights.)
static bool replaceExe(const WCHAR* src, const WCHAR* dst);
static bool ifeoPointsTo(const WCHAR* exe) {
    WCHAR v[MAX_PATH * 2], want[MAX_PATH + 4]; DWORD sz = sizeof v;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, kIfeoKey, L"Debugger", RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, NULL, v, &sz) != ERROR_SUCCESS) return false;
    swprintf_s(want, MAX_PATH + 4, L"\"%s\"", exe);
    return !_wcsicmp(v, want);
}
static bool applyDefaultElevated(const WCHAR* src) {   // needs admin
    WCHAR dir[MAX_PATH], exe[MAX_PATH]; systemCopyDir(dir); systemCopyExe(exe);
    CreateDirectoryW(dir, NULL);                         // inherits Program Files' admin-only write access
    if (_wcsicmp(src, exe) && !replaceExe(src, exe)) return false;
    return ifeoSet(true, exe);
}
static void removeSystemCopyElevated() {               // needs admin
    WCHAR dir[MAX_PATH], exe[MAX_PATH], old[MAX_PATH + 8]; systemCopyDir(dir); systemCopyExe(exe);
    swprintf_s(old, MAX_PATH + 8, L"%s.old", exe);
    const WCHAR* files[2] = { exe, old };
    for (const WCHAR* f : files)
        if (fileExists(f) && !DeleteFileW(f)) MoveFileExW(f, NULL, MOVEFILE_DELAY_UNTIL_REBOOT);   // still running
    RemoveDirectoryW(dir);
}

static int doInstall(bool quiet, bool makeDefault);
static int setDefaultFlow(bool quiet) {
    WCHAR dst[MAX_PATH]; installedExe(dst);
    if (!fileExists(dst) && doInstall(true, false) != 0) {
        if (!quiet) msg(L"Could not install LiteCalc, so it cannot be made the default calculator.", MB_ICONERROR);
        return 1;
    }
    bool ok;
    if (isElevated()) ok = applyDefaultElevated(g_exe);
    else ok = runElevated(dst, L"--set-default --quiet") == 0;
    if (!quiet) msg(ok ? L"LiteCalc is now the default calculator.\n\ncalc.exe, Win+R “calc”, shortcuts to calc.exe and the Calculator keyboard key all open LiteCalc."
                       : L"LiteCalc was not set as the default calculator (administrator permission is required).",
                    ok ? MB_ICONINFORMATION : MB_ICONWARNING);
    return ok ? 0 : 1;
}
static int unsetDefaultFlow(bool quiet) {
    bool ok;
    if (isElevated()) { ok = ifeoSet(false, NULL); removeSystemCopyElevated(); }
    else {
        WCHAR dst[MAX_PATH]; installedExe(dst);
        ok = runElevated(fileExists(dst) ? dst : g_exe, L"--unset-default --quiet") == 0;
    }
    if (!quiet) msg(ok ? L"Windows Calculator is the default calculator again." : L"Could not restore the default calculator (administrator permission is required).",
                    ok ? MB_ICONINFORMATION : MB_ICONWARNING);
    return ok ? 0 : 1;
}

// ---- versions & running instances (used by install / update) ----
static bool g_force;   // --force: allow replacing a newer installed version without asking
static uint64_t packVer(int a, int b, int c) { return ((uint64_t)a << 32) | ((uint64_t)b << 16) | (uint64_t)c; }
static bool fileVersion(const WCHAR* path, uint64_t* v, WCHAR* s, int cap) {
    DWORD hnd = 0, n = GetFileVersionInfoSizeW(path, &hnd);
    if (!n) return false;
    void* buf = HeapAlloc(GetProcessHeap(), 0, n);
    if (!buf) return false;
    bool ok = false; VS_FIXEDFILEINFO* fi; UINT len;
    if (GetFileVersionInfoW(path, 0, n, buf) && VerQueryValueW(buf, L"\\", (void**)&fi, &len) && len >= sizeof *fi) {
        int a = HIWORD(fi->dwFileVersionMS), b = LOWORD(fi->dwFileVersionMS), c = HIWORD(fi->dwFileVersionLS);
        *v = packVer(a, b, c); swprintf_s(s, cap, L"%d.%d.%d", a, b, c); ok = true;
    }
    HeapFree(GetProcessHeap(), 0, buf);
    return ok;
}
struct Running { HWND h[32]; DWORD pid[32]; RECT rc[32]; bool iconic[32]; int n; const WCHAR* path; };
static BOOL CALLBACK enumLiteCalc(HWND h, LPARAM lp) {
    Running* r = (Running*)lp; WCHAR cls[32];
    if (r->n >= 32 || !GetClassNameW(h, cls, 32) || wcscmp(cls, L"LiteCalcWnd")) return TRUE;
    DWORD pid; GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId()) return TRUE;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return TRUE;
    WCHAR img[MAX_PATH]; DWORD sz = MAX_PATH;
    if (QueryFullProcessImageNameW(p, 0, img, &sz) && !_wcsicmp(img, r->path)) {
        r->h[r->n] = h; r->pid[r->n] = pid; GetWindowRect(h, &r->rc[r->n]); r->iconic[r->n] = IsIconic(h) != 0; r->n++;
    }
    CloseHandle(p);
    return TRUE;
}
// Close the windows gracefully (they save settings) and wait for their processes to exit.
static void closeRunning(Running& r) {
    HANDLE hs[32]; int nh = 0;
    for (int i = 0; i < r.n; i++) {
        bool dup = false;
        for (int j = 0; j < i; j++) if (r.pid[j] == r.pid[i]) dup = true;
        if (!dup) { HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, r.pid[i]); if (p) hs[nh++] = p; }
        PostMessageW(r.h[i], WM_CLOSE, 0, 0);
    }
    if (nh) WaitForMultipleObjects((DWORD)nh, hs, TRUE, 5000);
    for (int i = 0; i < nh; i++) CloseHandle(hs[i]);
}
static void relaunch(const WCHAR* exe, const Running& r) {
    for (int i = 0; i < r.n; i++) {
        WCHAR cmd[MAX_PATH + 64];
        if (r.iconic[i]) swprintf_s(cmd, MAX_PATH + 64, L"\"%s\"", exe);
        else swprintf_s(cmd, MAX_PATH + 64, L"\"%s\" --pos %d,%d", exe, (int)r.rc[i].left, (int)r.rc[i].top);
        STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi;
        if (CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    }
}
// Windows lets you rename a running exe but not overwrite it: move the old one aside, then copy.
static bool replaceExe(const WCHAR* src, const WCHAR* dst) {
    WCHAR old[MAX_PATH]; swprintf_s(old, MAX_PATH, L"%s.old", dst);
    DeleteFileW(old);
    bool moved = false;
    if (fileExists(dst)) {
        if (!MoveFileExW(dst, old, MOVEFILE_REPLACE_EXISTING)) return false;
        moved = true;
    }
    if (!CopyFileW(src, dst, FALSE)) {
        DWORD e = GetLastError();
        if (moved) MoveFileExW(old, dst, MOVEFILE_REPLACE_EXISTING);
        SetLastError(e);
        return false;
    }
    if (moved) DeleteFileW(old);   // fails if an old copy is still running; removed when LiteCalc next starts
    return true;
}

// --install: fresh install, or update / reinstall an existing installation in place.
static int doInstall(bool quiet, bool makeDefault) {
    WCHAR dir[MAX_PATH], dst[MAX_PATH], parent[MAX_PATH], lnk[MAX_PATH], t[MAX_PATH * 3];
    installDir(dir); installedExe(dst);
    bool self = !_wcsicmp(g_exe, dst), existed = fileExists(dst);
    uint64_t iv = 0, mv = packVer(VER_MAJOR, VER_MINOR, VER_PATCH);
    WCHAR is[32] = L"unknown";
    bool hasVer = existed && fileVersion(dst, &iv, is, 32);
    enum { FRESH, UPDATE, SAME, DOWNGRADE, REFRESH } kind =
        !existed ? FRESH : self ? REFRESH : !hasVer || mv > iv ? UPDATE : mv == iv ? SAME : DOWNGRADE;
    if (kind == DOWNGRADE && !g_force) {
        if (quiet) return 2;
        swprintf_s(t, MAX_PATH * 3, L"A newer LiteCalc (%s) is already installed. This copy is %s.\n\nReplace the installed version with this older one?", is, VER_WSTRING);
        if (msg(t, MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) return 2;
    }
    ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\Programs", parent, MAX_PATH);
    CreateDirectoryW(parent, NULL); CreateDirectoryW(dir, NULL);

    Running run = {}; run.path = dst;
    if (!self) {
        if (existed) {
            EnumWindows(enumLiteCalc, (LPARAM)&run);
            if (run.n) closeRunning(run);      // restarted on the new version below
        }
        if (!replaceExe(g_exe, dst)) {
            swprintf_s(t, MAX_PATH * 3, L"Could not copy LiteCalc to\n%s\n\n(error %lu)", dst, GetLastError());
            if (run.n) relaunch(dst, run);
            if (!quiet) msg(t, MB_ICONERROR);
            return 1;
        }
        // carry settings and history over (never overwrite existing ones)
        const WCHAR* files[2] = { L"calc.ini", L"calc-history.txt" };
        for (const WCHAR* f : files) {
            WCHAR s[MAX_PATH], d[MAX_PATH];
            swprintf_s(s, MAX_PATH, L"%s\\%s", g_dataDir, f); swprintf_s(d, MAX_PATH, L"%s\\%s", dir, f);
            if (_wcsicmp(s, d)) CopyFileW(s, d, TRUE);
        }
    }
    startMenuLink(lnk);
    makeShortcut(lnk, dst);
    { WCHAR old[MAX_PATH]; oldStartMenuLink(old); DeleteFileW(old); }
    regStr(HKEY_CURRENT_USER, kAppPathKey, NULL, dst);
    regStr(HKEY_CURRENT_USER, kAppPathKey, L"Path", dir);
    swprintf_s(t, MAX_PATH * 3, L"\"%s\" --uninstall", dst);
    regStr(HKEY_CURRENT_USER, kUninstKey, L"UninstallString", t);
    swprintf_s(t, MAX_PATH * 3, L"\"%s\" --uninstall --quiet", dst);
    regStr(HKEY_CURRENT_USER, kUninstKey, L"QuietUninstallString", t);
    regStr(HKEY_CURRENT_USER, kUninstKey, L"DisplayName", L"LiteCalc");
    regStr(HKEY_CURRENT_USER, kUninstKey, L"DisplayIcon", dst);
    regStr(HKEY_CURRENT_USER, kUninstKey, L"DisplayVersion", VER_WSTRING);
    regStr(HKEY_CURRENT_USER, kUninstKey, L"Publisher", L"LiteCalc");
    regStr(HKEY_CURRENT_USER, kUninstKey, L"InstallLocation", dir);
    regDword(HKEY_CURRENT_USER, kUninstKey, L"NoModify", 1);
    regDword(HKEY_CURRENT_USER, kUninstKey, L"NoRepair", 1);
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(dst, GetFileExInfoStandard, &fa)) regDword(HKEY_CURRENT_USER, kUninstKey, L"EstimatedSize", fa.nFileSizeLow / 1024 + 1);
    // Calculator key on the keyboard -> LiteCalc (per user, no admin needed)
    regStr(HKEY_CURRENT_USER, kCalcKey, L"ShellExecute", dst);

    if (run.n) relaunch(dst, run);

    if (kind == FRESH) {
        if (makeDefault) return setDefaultFlow(quiet);
        if (!quiet) {
            swprintf_s(t, MAX_PATH * 3,
                L"LiteCalc %s was installed to:\n%s\n\n• Start menu: LiteCalc\n• Win+R: litecalc\n• The Calculator keyboard key now opens LiteCalc\n\n"
                L"Do you also want to make LiteCalc the default calculator for the whole PC? "
                L"(calc.exe and Win+R “calc” will open LiteCalc; needs administrator permission.)", VER_WSTRING, dir);
            if (msg(t, MB_ICONINFORMATION | MB_YESNO) == IDYES) setDefaultFlow(false);
        }
        return 0;
    }
    // update / reinstall. If LiteCalc is the default calculator, the admin-only copy that calc.exe runs
    // must be brought up to date too, and an older redirect to the per-user exe moved to that copy.
    WCHAR defNote[160] = L"";
    if (makeDefault && !isDefaultSet()) setDefaultFlow(quiet);
    else if (isDefaultSet()) {
        WCHAR sys[MAX_PATH], sv[32]; uint64_t svv = 0; systemCopyExe(sys);
        bool stale = !ifeoPointsTo(sys) || !fileVersion(sys, &svv, sv, 32) || svv != packVer(VER_MAJOR, VER_MINOR, VER_PATCH);
        if (stale) {
            bool ok = false, asked = false;
            if (isElevated()) ok = applyDefaultElevated(dst);
            else if (!quiet) {
                asked = true;
                if (msg(L"LiteCalc is the default calculator. The copy that calc.exe opens is kept in Program Files, where only "
                        L"administrators can change it, and needs to be updated too.\n\nUpdate it now? (needs administrator permission)",
                        MB_ICONQUESTION | MB_YESNO) == IDYES)
                    ok = runElevated(dst, L"--set-default --quiet") == 0;
            }
            if (ok) wcscpy_s(defNote, 160, L"\nThe copy that calc.exe opens (in Program Files) was updated too.");
            else if (asked || !quiet) wcscpy_s(defNote, 160, L"\ncalc.exe still opens the previous version; run LiteCalc with --set-default as administrator to update it.");
        }
    }
    if (!quiet) {
        WCHAR extra[300] = L"";
        if (run.n) swprintf_s(extra, 300, L"\n\n%d open LiteCalc window%s restarted on the new version.", run.n, run.n == 1 ? L" was" : L"s were");
        wcscat_s(extra, 300, defNote);
        if (kind == UPDATE) swprintf_s(t, MAX_PATH * 3, L"LiteCalc was updated from %s to %s.\nSettings and history were kept.%s", is, VER_WSTRING, extra);
        else if (kind == DOWNGRADE) swprintf_s(t, MAX_PATH * 3, L"LiteCalc %s replaced the newer version %s.%s", VER_WSTRING, is, extra);
        else if (kind == SAME) swprintf_s(t, MAX_PATH * 3, L"LiteCalc %s is already installed. The installation was refreshed.%s", VER_WSTRING, extra);
        else swprintf_s(t, MAX_PATH * 3, L"This is the installed copy of LiteCalc %s. Its shortcut and registration were refreshed.", VER_WSTRING);
        msg(t, MB_ICONINFORMATION);
    }
    return 0;
}

static int doUninstall(bool quiet) {
    if (!quiet && msg(L"Remove LiteCalc from this PC?\n\nThe installed copy, its shortcut, settings and history in the install folder will be deleted.",
                      MB_ICONQUESTION | MB_YESNO) != IDYES) return 1;
    if (isDefaultSet()) unsetDefaultFlow(true);
    if (regHasLiteCalc(HKEY_CURRENT_USER, kCalcKey, L"ShellExecute", 0)) {
        RegDeleteKeyValueW(HKEY_CURRENT_USER, kCalcKey, L"ShellExecute");
        RegDeleteKeyW(HKEY_CURRENT_USER, kCalcKey);   // only succeeds if now empty
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, kAppPathKey); RegDeleteKeyW(HKEY_CURRENT_USER, kAppPathKey);
    RegDeleteTreeW(HKEY_CURRENT_USER, kUninstKey); RegDeleteKeyW(HKEY_CURRENT_USER, kUninstKey);
    WCHAR lnk[MAX_PATH], dir[MAX_PATH], f[MAX_PATH];
    startMenuLink(lnk); DeleteFileW(lnk);
    oldStartMenuLink(lnk); DeleteFileW(lnk);
    installDir(dir);
    if (isInstalledSelf()) {
        // can't delete a running exe: let a hidden cmd remove the folder once we have exited
        WCHAR cmd[MAX_PATH * 2 + 120], tmp[MAX_PATH];
        swprintf_s(cmd, MAX_PATH * 2 + 120, L"cmd.exe /d /c ping 127.0.0.1 -n 3 >nul & rmdir /s /q \"%s\"", dir);
        GetTempPathW(MAX_PATH, tmp);
        STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi;
        if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, tmp, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    } else {
        const WCHAR* files[4] = { L"LiteCalc.exe", L"LiteCalc.exe.old", L"calc.ini", L"calc-history.txt" };
        for (const WCHAR* n : files) { swprintf_s(f, MAX_PATH, L"%s\\%s", dir, n); DeleteFileW(f); }
        RemoveDirectoryW(dir);
    }
    if (!quiet) msg(L"LiteCalc was removed.", MB_ICONINFORMATION);
    return 0;
}

// ============================================================================
// Window procedure
// ============================================================================
enum { SYS_TOP = 0x110, SYS_MINI = 0x120, SYS_HIST = 0x130, SYS_NEW = 0x140, SYS_INST = 0x150, SYS_DEF = 0x160, SYS_ABOUT = 0x170, SYS_ANIM = 0x180 };

#define LITECALC_URL L"https://github.com/alternat0r/LiteCalc"

static HRESULT CALLBACK aboutCallback(HWND, UINT n, WPARAM wp, LPARAM lp, LONG_PTR) {
    if (n == TDN_HYPERLINK_CLICKED) ShellExecuteW(NULL, L"open", (LPCWSTR)lp, NULL, NULL, SW_SHOWNORMAL);
    if (n == TDN_BUTTON_CLICKED && wp == 100) { ShellExecuteW(NULL, L"open", LITECALC_URL, NULL, NULL, SW_SHOWNORMAL); return S_FALSE; }  // keep open
    return S_OK;
}
static void buildDate(WCHAR* o, int cap) {   // __DATE__ ("Dec  7 2026") -> "2026-12-07"
    const char* d = __DATE__; static const char m[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    int mon = 1; for (int i = 0; i < 12; i++) if (!strncmp(d, m + i * 3, 3)) mon = i + 1;
    swprintf_s(o, cap, L"%.4S-%02d-%02d", d + 7, mon, atoi(d + 4));
}
// About box: native Task Dialog (comctl32 v6, delay-loaded so it costs nothing at startup).
static void showAbout() {
    WCHAR details[1200];
    swprintf_s(details, 1200,
        L"Program:\t%s\nData folder:\t%s\nInstalled copy:\t%s\nDefault calculator:\t%s\n\n"
        L"Keyboard: Alt+1\u20135 modes \u2022 Ctrl+H history \u2022 Ctrl+T on top \u2022 Alt+\u2191 mini \u2022 Ctrl+N new window \u2022 Ctrl+W close",
        g_exe, g_dataDir, isInstalledSelf() ? L"yes (this one)" : L"no / portable", isDefaultSet() ? L"yes" : L"no");
    TASKDIALOG_BUTTON btn[] = { { 100, L"Open on GitHub" } };
    TASKDIALOGCONFIG tc = { sizeof tc };
    tc.hwndParent = g_cli ? NULL : g_hwnd;
    tc.hInstance = g_inst;
    tc.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW | TDF_USE_HICON_MAIN;
    HICON ico = NULL;
    LoadIconMetric(g_inst, MAKEINTRESOURCEW(1), LIM_LARGE, &ico);
    tc.hMainIcon = ico;
    tc.pszWindowTitle = L"About LiteCalc";
    tc.pszMainInstruction = L"LiteCalc " VER_WSTRING;
    tc.pszContent = L"An instant calc.exe\n"
                    L"Standard \u2022 Scientific \u2022 Programmer \u2022 Converter \u2022 Date\n\n"
                    L"<a href=\"" LITECALC_URL L"\">github.com/alternat0r/LiteCalc</a>";
    tc.pszExpandedInformation = details;
    tc.pszExpandedControlText = L"Hide details";
    tc.pszCollapsedControlText = L"Details";
    WCHAR foot[96], bd[16]; buildDate(bd, 16);
    swprintf_s(foot, 96, L"Native Win32 \u2022 built %s", bd);
    tc.pszFooter = foot;
    tc.pszFooterIcon = TD_INFORMATION_ICON;
    tc.cButtons = 1; tc.pButtons = btn;
    tc.dwCommonButtons = TDCBF_OK_BUTTON;
    tc.nDefaultButton = IDOK;
    tc.pfCallback = aboutCallback;
    if (FAILED(TaskDialogIndirect(&tc, NULL, NULL, NULL))) {
        WCHAR t[300]; swprintf_s(t, 300, L"LiteCalc %s\n\n%s", VER_WSTRING, LITECALC_URL);
        msg(t, MB_ICONINFORMATION);
    }
    if (ico) DestroyIcon(ico);
}

static void buildSysMenu() {
    HMENU m = GetSystemMenu(g_hwnd, FALSE);
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, SYS_TOP, L"Always on top\tCtrl+T");
    AppendMenuW(m, MF_STRING, SYS_MINI, L"Mini mode\tAlt+Up");
    AppendMenuW(m, MF_STRING, SYS_HIST, L"History\tCtrl+H");
    AppendMenuW(m, MF_STRING, SYS_NEW, L"New window\tCtrl+N");
    AppendMenuW(m, MF_STRING, SYS_ANIM, L"Window animations");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, SYS_INST, L"Install LiteCalc...");
    AppendMenuW(m, MF_STRING, SYS_DEF, L"Use as default calculator");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, SYS_ABOUT, L"About LiteCalc " VER_WSTRING);
}

static int hitTest(int x, int y) {
    POINT pt = { x, y };
    if (!g_mini) for (int i = 0; i < M_COUNT; i++) if (PtInRect(&g_rcTab[i], pt)) return HIT_TAB + i;
    for (int i = 0; i < 4; i++) if (PtInRect(&g_rcTool[i], pt)) return HIT_TOOL + i;
    if (g_histOpen) {
        if (g_nh && PtInRect(&g_rcHClear, pt)) return HIT_HCLEAR;
        if (PtInRect(&g_rcHist, pt)) { int i = (y - g_rcHist.top + g_hScroll) / histItemH(); if (i >= 0 && i < g_nh) return HIT_HITEM + i; }
        return -1;
    }
    if (!g_mini && g_mode == M_PRG) for (int i = 0; i < 4; i++) if (PtInRect(&g_rcRad[i], pt)) return HIT_RAD + i;
    for (int i = 0; i < g_nk; i++) if (PtInRect(&g_kRc[i], pt)) return keyDisabled(*g_kp[i]) ? -1 : i;
    return -1;
}

static void onDpi(UINT dpi) {
    g_dpi = dpi;
    makeFonts();
    HWND ui[] = { g_cCat, g_cFUnit, g_cTUnit }, ed[] = { g_cFrom, g_cTo }, ed2[] = { g_dFrom, g_dTo, g_dDays };
    for (HWND h : ui) if (h) SendMessageW(h, WM_SETFONT, (WPARAM)g_f.ui, TRUE);
    for (HWND h : ed) if (h) SendMessageW(h, WM_SETFONT, (WPARAM)g_f.edit, TRUE);
    for (HWND h : ed2) if (h) SendMessageW(h, WM_SETFONT, (WPARAM)g_f.edit2, TRUE);
    measureCombo();
}

static void toolAct(int i) {
    switch (i) {
    case T_MINI: if (g_mini) exitMini(); else enterMini(SW_SHOWNORMAL); break;
    case T_PIN: setTop(!g_top); break;
    case T_NEW: newWindow(); break;
    case T_HIST: toggleHistory(); break;
    }
}

// Optional startup profiling: build with /DLC_TIMING. Appends "main_ms paint_ms" (since process creation) to %TEMP%\litecalc_timing.txt
#ifdef LC_TIMING
static double sinceProcessStart() {
    FILETIME c, e, k, u, now; GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u); GetSystemTimePreciseAsFileTime(&now);
    ULARGE_INTEGER a, b; a.LowPart = c.dwLowDateTime; a.HighPart = c.dwHighDateTime; b.LowPart = now.dwLowDateTime; b.HighPart = now.dwHighDateTime;
    return (double)(b.QuadPart - a.QuadPart) / 10000.0;
}
static double g_tMain; static bool g_tDone;
static void timingFirstPaint() {
    if (g_tDone) return; g_tDone = true;
    WCHAR p[MAX_PATH]; ExpandEnvironmentStringsW(L"%TEMP%\\litecalc_timing.txt", p, MAX_PATH);
    char b[400]; int n = sprintf_s(b, 400, "%.2f %.2f", g_tMain, sinceProcessStart());
    n += sprintf_s(b + n, 400 - n, "\r\n");
    HANDLE h = CreateFileW(p, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(h, b, (DWORD)n, &w, NULL); CloseHandle(h); }
}
#endif

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msgId, WPARAM wp, LPARAM lp) {
    switch (msgId) {
    case WM_CREATE:
        g_hwnd = hwnd;
        g_dpi = GetDpiForWindow(hwnd);
        applyAnim();   // must happen before the window is first shown
        makeFonts();
        applyTheme();
        buildSysMenu();
        setMode(g_mode);
        return 0;
    case WM_SIZE:
        layout();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_GETMINMAXINFO: {
        RECT r = { 0, 0, g_mini ? S(200) : S(300), g_mini ? S(260) : S(470) };
        AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, g_dpi);
        ((MINMAXINFO*)lp)->ptMinTrackSize = { r.right - r.left, r.bottom - r.top };
        return 0; }
    case WM_DPICHANGED: {
        onDpi(HIWORD(wp));
        RECT* r = (RECT*)lp;
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        layout(); InvalidateRect(hwnd, NULL, FALSE);
        return 0; }
    case WM_SETTINGCHANGE:
        if (lp && !wcscmp((const WCHAR*)lp, L"ImmersiveColorSet")) applyTheme();
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        HGDIOBJ ob = SelectObject(mem, bmp), of = SelectObject(mem, g_f.fn);
        paint(mem, rc);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, of); SelectObject(mem, ob);
        DeleteObject(bmp); DeleteDC(mem);
        EndPaint(hwnd, &ps);
#ifdef LC_TIMING
        GdiFlush(); timingFirstPaint();
#endif
        return 0; }
    case WM_MOUSEMOVE: {
        if (g_dragArmed && (wp & MK_LBUTTON)) {
            int dx = GET_X_LPARAM(lp) - g_downPt.x, dy = GET_Y_LPARAM(lp) - g_downPt.y;
            int tx = GetSystemMetricsForDpi(SM_CXDRAG, g_dpi), ty = GetSystemMetricsForDpi(SM_CYDRAG, g_dpi);
            if (tx < S(5)) tx = S(5);
            if (ty < S(5)) ty = S(5);
            if (abs(dx) > tx || abs(dy) > ty) {
                // Moved far enough: this press is a window drag, not a click.
                g_dragArmed = false; g_down = -1; g_hot = -1;
                if (GetCapture() == hwnd) ReleaseCapture();
                InvalidateRect(hwnd, NULL, FALSE);
                POINT sp = g_downPt; ClientToScreen(hwnd, &sp);
                SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(sp.x, sp.y));   // system move loop (snap etc.)
                return 0;
            }
        }
        if (!g_tracking) { TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, hwnd, 0 }; TrackMouseEvent(&t); g_tracking = true; }
        int h = hitTest(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        if (h != g_hot) { g_hot = h; InvalidateRect(hwnd, NULL, FALSE); }
        return 0; }
    case WM_CAPTURECHANGED:
        if ((HWND)lp != hwnd && (g_dragArmed || g_down >= 0)) { g_dragArmed = false; g_down = -1; InvalidateRect(hwnd, NULL, FALSE); }
        return 0;
    case WM_LBUTTONDBLCLK: break;
    case WM_MOUSELEAVE:
        g_tracking = false;
        if (g_hot != -1) { g_hot = -1; InvalidateRect(hwnd, NULL, FALSE); }
        return 0;
    case WM_MOUSEWHEEL:
        if (g_histOpen) {
            g_hScroll -= GET_WHEEL_DELTA_WPARAM(wp) * histItemH() / WHEEL_DELTA;
            if (g_hScroll < 0) g_hScroll = 0;
            if (g_hScroll > histMaxScroll()) g_hScroll = histMaxScroll();
            POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) }; ScreenToClient(hwnd, &pt);
            g_hot = hitTest(pt.x, pt.y);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        break;
    case WM_LBUTTONDOWN:
        if (calcView() || g_histOpen) SetFocus(hwnd);
        g_down = hitTest(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
        g_hot = g_down;
        g_downPt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        g_dragArmed = true;
        SetCapture(hwnd);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_LBUTTONUP: {
        int h = hitTest(GET_X_LPARAM(lp), GET_Y_LPARAM(lp)), d = g_down;
        g_down = -1; g_dragArmed = false;
        if (GetCapture() == hwnd) ReleaseCapture();
        if (d >= 0 && h == d) {
            if (d >= HIT_HITEM) histRestore(d - HIT_HITEM);
            else if (d == HIT_HCLEAR) histClear();
            else if (d >= HIT_TOOL) { toolAct(d - HIT_TOOL); return 0; }
            else if (d >= HIT_RAD) setRadix(kRadix[d - HIT_RAD]);
            else if (d >= HIT_TAB) { setMode(d - HIT_TAB); return 0; }
            else { WCHAR tmp[16]; const Key& k = *g_kp[d]; doAct(k.cmd == X_TRIG ? (WORD)X_INS : k.cmd, keyIns(k, tmp)); }
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0; }
    case WM_TIMER:
        if (wp == 2) cnvCommit();
        else if (wp == 3) dateCommit();
        else { KillTimer(hwnd, 1); g_flash = -1; InvalidateRect(hwnd, NULL, FALSE); }
        return 0;
    case WM_CHAR:
        if (calcView() || g_histOpen) onChar((WCHAR)wp);
        return 0;
    case WM_KEYDOWN:
        if (calcView() && !g_histOpen) {
            if (wp == VK_DELETE) keyAct(X_CE, NULL);
            else if (wp == VK_F9) keyAct(X_NEG, NULL);
            else if (wp == VK_INSERT && GetKeyState(VK_CONTROL) < 0) doCopy();
            else if (wp == VK_INSERT && GetKeyState(VK_SHIFT) < 0) { doPaste(); InvalidateRect(hwnd, NULL, FALSE); }
            else if (!g_mini && g_mode == M_PRG && (wp == VK_F5 || wp == VK_F6 || wp == VK_F7 || wp == VK_F8)) { setRadix(kRadix[wp - VK_F5]); InvalidateRect(hwnd, NULL, FALSE); }
        } else if (g_histOpen) {
            int page = (g_rcHist.bottom - g_rcHist.top);
            if (wp == VK_DOWN || wp == VK_UP || wp == VK_NEXT || wp == VK_PRIOR || wp == VK_HOME || wp == VK_END) {
                g_hScroll += wp == VK_DOWN ? histItemH() : wp == VK_UP ? -histItemH() : wp == VK_NEXT ? page : wp == VK_PRIOR ? -page : wp == VK_HOME ? -1000000 : 1000000;
                if (g_hScroll < 0) g_hScroll = 0;
                if (g_hScroll > histMaxScroll()) g_hScroll = histMaxScroll();
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if (id == IDCANCEL && g_histOpen) { toggleHistory(); return 0; }
        bool user = !g_initing;
        if (id == ID_CAT && code == CBN_SELCHANGE) {
            int ci = (int)SendMessageW(g_cCat, CB_GETCURSEL, 0, 0);
            cnvFillUnits(ci, -1, -1); cnvRecompute();
        } else if ((id == ID_FUNIT || id == ID_TUNIT) && code == CBN_SELCHANGE) cnvRecompute();
        else if (id == ID_FROM && code == EN_CHANGE) cnvRecompute();
        else if (id >= ID_DFROM && id <= ID_DDAYS && code == EN_CHANGE) {
            InvalidateRect(hwnd, NULL, FALSE);
            if (user) { g_datePending = true; SetTimer(hwnd, 3, 2000, NULL); }
            return 0;
        } else return 0;
        if (user) { g_cnvPending = true; SetTimer(hwnd, 2, 2000, NULL); }
        return 0; }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORSTATIC: case WM_CTLCOLORLISTBOX: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, g_pal.text); SetBkColor(dc, g_pal.edit);
        return (LRESULT)g_brEdit; }
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE) {
            if (g_histOpen) { histLoad(); InvalidateRect(hwnd, NULL, FALSE); }   // other windows may have added entries
            focusMode();
            return 0;
        }
        break;
    case WM_INITMENUPOPUP:
        if (HIWORD(lp)) {
            HMENU m = (HMENU)wp;
            CheckMenuItem(m, SYS_TOP, g_top ? MF_CHECKED : MF_UNCHECKED);
            CheckMenuItem(m, SYS_MINI, g_mini ? MF_CHECKED : MF_UNCHECKED);
            CheckMenuItem(m, SYS_HIST, g_histOpen ? MF_CHECKED : MF_UNCHECKED);
            CheckMenuItem(m, SYS_ANIM, g_anim ? MF_CHECKED : MF_UNCHECKED);
            CheckMenuItem(m, SYS_DEF, isDefaultSet() ? MF_CHECKED : MF_UNCHECKED);
            WCHAR lab[96] = L"Install LiteCalc for this user...";
            if (isInstalledSelf()) wcscpy_s(lab, 96, L"Uninstall LiteCalc...");
            else {
                WCHAR dst[MAX_PATH], is[32]; uint64_t iv; installedExe(dst);
                if (fileExists(dst) && fileVersion(dst, &iv, is, 32)) {
                    if (iv < packVer(VER_MAJOR, VER_MINOR, VER_PATCH)) swprintf_s(lab, 96, L"Update installed LiteCalc (%s \x2192 %s)...", is, VER_WSTRING);
                    else wcscpy_s(lab, 96, L"Reinstall LiteCalc...");
                }
            }
            ModifyMenuW(m, SYS_INST, MF_BYCOMMAND | MF_STRING, SYS_INST, lab);
        }
        break;
    case WM_SYSCOMMAND:
        switch (wp & 0xFFF0) {
        case SYS_TOP: setTop(!g_top); return 0;
        case SYS_MINI: if (g_mini) exitMini(); else enterMini(SW_SHOWNORMAL); return 0;
        case SYS_HIST: toggleHistory(); return 0;
        case SYS_NEW: newWindow(); return 0;
        case SYS_ANIM: g_anim = !g_anim; applyAnim(); iniSet(L"anim", g_anim); return 0;   // saved now so new windows follow
        case SYS_INST:
            if (isInstalledSelf()) { if (doUninstall(false) == 0) DestroyWindow(hwnd); }
            else doInstall(false, false);
            return 0;
        case SYS_DEF: if (isDefaultSet()) unsetDefaultFlow(false); else setDefaultFlow(false); return 0;
        case SYS_ABOUT: showAbout(); return 0;
        }
        break;
    case WM_DESTROY:
        flushPending();
        saveIni();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msgId, wp, lp);
}

// ---- Microsoft Calculator (Store app) removal ----
// Start-menu search for "calculator" opens the Store app through package activation, which no
// redirect can catch. Removing the app (for this user only) is the clean fix; it can be reinstalled
// from the Microsoft Store at any time.
#define MS_CALC_STORE L"ms-windows-store://pdp/?ProductId=9WZDNCRFHVN5"
static bool msCalcInstalled() {   // per-user package repository
    HKEY k; bool found = false;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\Repository\\Packages",
                      0, KEY_READ, &k) != ERROR_SUCCESS) return false;
    WCHAR name[256];
    for (DWORD i = 0, n = 256; !found && RegEnumKeyExW(k, i, name, &n, NULL, NULL, NULL, NULL) == ERROR_SUCCESS; i++, n = 256)
        if (!_wcsnicmp(name, L"Microsoft.WindowsCalculator_", 28)) found = true;
    RegCloseKey(k);
    return found;
}
// Leftover shortcuts to the Store app (e.g. one dragged into the Start Menu folder) keep a dead
// "Calculator" entry in Start after the app is removed. Find them in the user's Start Menu and on the desktop.
struct LinkList { WCHAR p[16][MAX_PATH]; int n; };
static bool linkMentionsMsCalc(const WCHAR* path) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    static BYTE buf[65536]; DWORD n = 0;
    BOOL ok = ReadFile(f, buf, sizeof buf, &n, NULL); CloseHandle(f);
    if (!ok) return false;
    static const char a[] = "Microsoft.WindowsCalculator_";
    const int al = (int)sizeof a - 1;
    for (DWORD i = 0; i + al * 2 <= n; i++) {
        bool ascii = true, wide = true;
        for (int j = 0; j < al && (ascii || wide); j++) {
            if (buf[i + j] != (BYTE)a[j]) ascii = false;
            if (buf[i + j * 2] != (BYTE)a[j] || buf[i + j * 2 + 1] != 0) wide = false;
        }
        if (ascii || wide) return true;
    }
    return false;
}
static void findMsCalcLinks(const WCHAR* dir, LinkList& out, int depth) {
    WCHAR pat[MAX_PATH]; swprintf_s(pat, MAX_PATH, L"%s\\*", dir);
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (out.n >= 16) break;
        if (fd.cFileName[0] == L'.') continue;
        WCHAR full[MAX_PATH];
        if (swprintf_s(full, MAX_PATH, L"%s\\%s", dir, fd.cFileName) < 0) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth < 4 && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) findMsCalcLinks(full, out, depth + 1);
        } else {
            size_t l = wcslen(fd.cFileName);
            if (l > 4 && !_wcsicmp(fd.cFileName + l - 4, L".lnk") && linkMentionsMsCalc(full)) wcscpy_s(out.p[out.n++], MAX_PATH, full);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}
static void msCalcLinks(LinkList& out) {
    out.n = 0;
    WCHAR d[MAX_PATH];
    ExpandEnvironmentStringsW(L"%APPDATA%\\Microsoft\\Windows\\Start Menu", d, MAX_PATH); findMsCalcLinks(d, out, 0);
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, d))) findMsCalcLinks(d, out, 3);   // desktop: top level only
}
static int recycleLinks(const LinkList& l) {   // to the Recycle Bin, so they can be restored
    int done = 0;
    for (int i = 0; i < l.n; i++) {
        WCHAR from[MAX_PATH + 1] = {}; wcscpy_s(from, MAX_PATH, l.p[i]);   // double-NUL terminated
        SHFILEOPSTRUCTW op = {}; op.wFunc = FO_DELETE; op.pFrom = from;
        op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
        if (SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted && GetFileAttributesW(l.p[i]) == INVALID_FILE_ATTRIBUTES) done++;
    }
    return done;
}
static void appendLinkList(WCHAR* t, int cap, const LinkList& l) {
    for (int i = 0; i < l.n && i < 6; i++) {
        const WCHAR* name = wcsrchr(l.p[i], L'\\'); name = name ? name + 1 : l.p[i];
        wcscat_s(t, cap, L"\n   \u2022 "); wcscat_s(t, cap, name);
    }
    if (l.n > 6) wcscat_s(t, cap, L"\n   \u2022 \u2026");
}

static int removeMsCalculator(bool quiet) {
    bool installed = msCalcInstalled();
    LinkList links; msCalcLinks(links);
    WCHAR t[1600];
    if (!installed && !links.n) {
        if (!quiet) msg(L"Microsoft Calculator is not installed for this user and no shortcuts to it are left, so there is nothing to remove.", MB_ICONINFORMATION);
        return 0;
    }
    if (!quiet) {
        if (installed)
            wcscpy_s(t, 1600, L"Remove Microsoft Calculator (the Store app) for this user?\n\n"
                              L"Typing \u201Ccalculator\u201D in Start will then find only LiteCalc. calc.exe, Win+R \u201Ccalc\u201D and the "
                              L"Calculator key are not affected.");
        else
            wcscpy_s(t, 1600, L"Microsoft Calculator is already removed, but leftover shortcuts to it still show a "
                              L"\u201CCalculator\u201D entry in Start that does nothing when clicked.");
        if (links.n) {
            wcscat_s(t, 1600, installed ? L"\n\nThese shortcuts to it will also be moved to the Recycle Bin:" : L"\n\nMove these shortcuts to the Recycle Bin?");
            appendLinkList(t, 1600, links);
        }
        wcscat_s(t, 1600, L"\n\nYou can reinstall Microsoft Calculator from the Microsoft Store at any time (or run LiteCalc with --restore-ms-calculator).");
        if (msg(t, MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2) != IDYES) return 2;
    }
    HCURSOR old = SetCursor(LoadCursorW(NULL, IDC_WAIT));
    if (installed) {
        WCHAR ps[MAX_PATH], cmd[512];
        GetSystemDirectoryW(ps, MAX_PATH); wcscat_s(ps, MAX_PATH, L"\\WindowsPowerShell\\v1.0\\powershell.exe");
        swprintf_s(cmd, 512, L"\"%s\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command "
                   L"\"Get-AppxPackage Microsoft.WindowsCalculator | Remove-AppxPackage -ErrorAction Stop\"", ps);
        STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi;
        if (CreateProcessW(ps, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            WaitForSingleObject(pi.hProcess, 120000);
            CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        }
        if (msCalcInstalled()) {
            SetCursor(old);
            if (!quiet) msg(L"Microsoft Calculator could not be removed.\n\nYou can remove it yourself in Settings \u2192 Apps \u2192 Installed apps \u2192 Calculator \u2192 Uninstall.", MB_ICONERROR);
            return 1;
        }
    }
    int moved = recycleLinks(links);
    SetCursor(old);
    if (moved < links.n) {
        if (!quiet) {
            swprintf_s(t, 1600, L"%s%d of %d shortcuts could not be moved to the Recycle Bin. Delete them yourself:",
                       installed ? L"Microsoft Calculator was removed, but " : L"", links.n - moved, links.n);
            for (int i = 0; i < links.n; i++)
                if (GetFileAttributesW(links.p[i]) != INVALID_FILE_ATTRIBUTES) { wcscat_s(t, 1600, L"\n   "); wcscat_s(t, 1600, links.p[i]); }
            msg(t, MB_ICONWARNING);
        }
        return 1;
    }
    if (!quiet) {
        swprintf_s(t, 1600, L"%s%s\n\nTyping \u201Ccalculator\u201D in Start now finds LiteCalc Calculator.",
                   installed ? L"Microsoft Calculator was removed for this user." : L"",
                   moved ? (installed ? L" Its shortcuts were moved to the Recycle Bin." : L"The leftover shortcuts were moved to the Recycle Bin.") : L"");
        msg(t, MB_ICONINFORMATION);
    }
    return 0;
}
static int restoreMsCalculator(bool quiet) {
    if (msCalcInstalled()) {
        if (!quiet) msg(L"Microsoft Calculator is already installed.", MB_ICONINFORMATION);
        return 0;
    }
    ShellExecuteW(NULL, L"open", MS_CALC_STORE, NULL, NULL, SW_SHOWNORMAL);   // Store page: click Get / Install
    return 0;
}

// ---- default-calculator redirect pass-through ----
// The IFEO redirect applies to EVERY file named calc.exe, so Windows starts us as
//   "LiteCalc.exe" "<path>\calc.exe" args...
// When <path>\calc.exe is not Windows' own calculator (e.g. a newer LiteCalc build being used to
// update this install), run it for real. Windows does not apply IFEO to a process created under a
// debugger, so create it that way and detach at once. Returns -1 when not applicable.
static const WCHAR* cmdToken(const WCHAR* p, WCHAR* out, int cap) {   // copies one argv token, returns the rest
    while (*p == L' ' || *p == L'\t') p++;
    int n = 0; bool q = false;
    for (; *p && (q || (*p != L' ' && *p != L'\t')); p++) {
        if (*p == L'"') { q = !q; continue; }
        if (n < cap - 1) out[n++] = *p;
    }
    out[n] = 0;
    return p;
}
static int ifeoPassThrough() {
    const WCHAR* cl = GetCommandLineW();
    WCHAR tok[MAX_PATH * 2];
    const WCHAR* rest = cmdToken(cl, tok, MAX_PATH * 2);       // our own exe
    while (*rest == L' ' || *rest == L'\t') rest++;
    const WCHAR* targetCmd = rest;                              // original command line of the redirected calc.exe
    cmdToken(rest, tok, MAX_PATH * 2);
    size_t n = wcslen(tok);
    if (n < 8 || _wcsicmp(tok + n - 8, L"calc.exe") || (n > 8 && tok[n - 9] != L'\\' && tok[n - 9] != L'/')) return -1;
    if (!wcschr(tok, L'\\') && !wcschr(tok, L'/')) return -1;   // bare "calc.exe": Windows' calculator
    WCHAR full[MAX_PATH], sys[MAX_PATH], win[MAX_PATH];
    if (!GetFullPathNameW(tok, MAX_PATH, full, NULL) || GetFileAttributesW(full) == INVALID_FILE_ATTRIBUTES) return -1;
    if (!_wcsicmp(full, g_exe)) return -1;
    UINT ns = GetSystemDirectoryW(sys, MAX_PATH);
    if (ns && !_wcsnicmp(full, sys, ns) && full[ns] == L'\\') return -1;             // System32
    UINT nw = GetSystemWindowsDirectoryW(win, MAX_PATH);
    if (nw) {
        const WCHAR* sub[2] = { L"\\SysWOW64\\", L"\\Sysnative\\" };
        for (const WCHAR* s : sub) if (!_wcsnicmp(full, win, nw) && !_wcsnicmp(full + nw, s, wcslen(s))) return -1;
    }
    WCHAR cmd[4096]; wcsncpy_s(cmd, 4096, targetCmd, _TRUNCATE);
    STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi;
    if (!CreateProcessW(full, cmd, NULL, NULL, FALSE, DEBUG_ONLY_THIS_PROCESS, NULL, NULL, &si, &pi)) return -1;
    DebugSetProcessKillOnExit(FALSE);
    DebugActiveProcessStop(pi.dwProcessId);
    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);   // so callers (scripts, --install) see its exit code
    DWORD code = 0; GetExitCodeProcess(pi.hProcess, &code); CloseHandle(pi.hProcess);
    return (int)code;
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int show) {
#ifdef LC_TIMING
    g_tMain = sinceProcessStart();
#endif
    hardenProcess();
    g_inst = hi;
    initPaths();
    { int rc = ifeoPassThrough(); if (rc != -1) return rc; }
    WCHAR cl[2048]; wcsncpy_s(cl, 2048, GetCommandLineW(), _TRUNCATE); _wcslwr_s(cl, 2048);
    bool quiet = wcsstr(cl, L"--quiet") != NULL;
    g_force = wcsstr(cl, L"--force") != NULL;
    g_cli = true;
    if (wcsstr(cl, L"--uninstall")) return doUninstall(quiet);
    if (wcsstr(cl, L"--install")) return doInstall(quiet, wcsstr(cl, L"--default") != NULL);
    if (wcsstr(cl, L"--unset-default")) return unsetDefaultFlow(quiet);
    if (wcsstr(cl, L"--set-default")) return setDefaultFlow(quiet);
    if (wcsstr(cl, L"--remove-ms-calculator")) return removeMsCalculator(quiet);
    if (wcsstr(cl, L"--restore-ms-calculator")) return restoreMsCalculator(quiet);
    if (wcsstr(cl, L"--version")) { showAbout(); return 0; }
    if (wcsstr(cl, L"--help") || wcsstr(cl, L" /?")) {
        msg(L"LiteCalc " VER_WSTRING L" \u2013 An instant calc.exe\n"
            L"Usage: calc.exe [option]   (no option starts the calculator)\n\n"
            L"--install\n\u2003Install for this user, or update the installed copy in place\n"
            L"--install --default\n\u2003Install and make LiteCalc the default calculator (admin)\n"
            L"--set-default  /  --unset-default\n\u2003Make LiteCalc the default calculator, or give it back to Windows (admin)\n"
            L"--uninstall\n\u2003Remove the installed copy\n"
            L"--remove-ms-calculator\n\u2003Remove Microsoft Calculator (Store app) for this user\n"
            L"--restore-ms-calculator\n\u2003Open its Microsoft Store page to reinstall it\n"
            L"--version\n\u2003Show the About box\n\n"
            L"--quiet skips all prompts.  --force allows installing over a newer version.", MB_ICONINFORMATION);
        return 0;
    }
    g_cli = false;
    { WCHAR old[MAX_PATH + 8]; swprintf_s(old, MAX_PATH + 8, L"%s.old", g_exe); DeleteFileW(old); }   // leftover from an update
    // A calculator never needs IME composition. Disabling it stops Windows from loading the
    // Text Services Framework (msctf, textinputframework, coremessaging...) on first focus: ~30 ms saved.
    ImmDisableIME((DWORD)-1);
    loadIni();
    POINT pos = { 0, 0 }; bool hasPos = false;
    if (const WCHAR* p = wcsstr(cl, L"--pos ")) {
        WCHAR* e; pos.x = wcstol(p + 6, &e, 10);
        if (*e == L',') { pos.y = wcstol(e + 1, NULL, 10); hasPos = true; g_iniMini = false; }
    }

    WNDCLASSEXW wc = { sizeof wc };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
    wc.hIconSm = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpszClassName = L"LiteCalcWnd";
    RegisterClassExW(&wc);

    UINT dpi = GetDpiForSystem();
    RECT r = { 0, 0, MulDiv(340, dpi, 96), MulDiv(560, dpi, 96) };
    AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    HWND h = CreateWindowExW(0, wc.lpszClassName, L"Calculator", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, NULL, NULL, hi, NULL);
    if (!h) return 1;
    if (show == SW_SHOWDEFAULT) show = SW_SHOWNORMAL;
    if (g_hasIniRc || hasPos) {
        WINDOWPLACEMENT wp = { sizeof wp };
        GetWindowPlacement(h, &wp);
        RECT nr = g_hasIniRc ? g_iniRc : wp.rcNormalPosition;
        if (hasPos) { OffsetRect(&nr, pos.x - nr.left, pos.y - nr.top); if (!MonitorFromRect(&nr, MONITOR_DEFAULTTONULL)) OffsetRect(&nr, -S(60), -S(60)); }
        wp.showCmd = (UINT)(g_iniMini ? SW_HIDE : show); wp.rcNormalPosition = nr;
        SetWindowPlacement(h, &wp);
    } else if (!g_iniMini) ShowWindow(h, show);
    if (g_iniMini) { bool top = g_top; enterMini(show); g_miniPrevTop = top; }
    else if (g_top) setTop(true);
    UpdateWindow(h);

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0) {
            if (m.wParam == 'T') { setTop(!g_top); continue; }
            if (m.wParam == 'H') { toggleHistory(); continue; }
            if (m.wParam == 'N') { newWindow(); continue; }
            if (m.wParam == 'W') { PostMessageW(h, WM_CLOSE, 0, 0); continue; }
        }
        if (m.message == WM_SYSKEYDOWN) {
            if (m.wParam >= '1' && m.wParam <= '5') { if (g_mini) exitMini(); setMode((int)(m.wParam - '1')); continue; }
            if (m.wParam == VK_UP) { enterMini(SW_SHOWNORMAL); continue; }
            if (m.wParam == VK_DOWN) { exitMini(); continue; }
        }
        if ((calcView() || g_histOpen) && (m.message == WM_KEYDOWN || m.message == WM_CHAR) && m.hwnd != h) m.hwnd = h;
        if (!calcView() && !g_histOpen && IsDialogMessageW(h, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return (int)m.wParam;
}
