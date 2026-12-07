// Console test harness: compiles calc.cpp in and exercises the evaluators and editing logic.
#include "../src/calc.cpp"
#include <stdio.h>

static int fails = 0, total = 0;
static void checkSci(const WCHAR* e, const WCHAR* want) {
    double v; int err; WCHAR out[128];
    total++;
    if (evalSci(e, &v, &err)) fmtNum(v, out, 128, false); else wcscpy_s(out, 128, errText(err));
    if (wcscmp(out, want)) { fails++; wprintf(L"FAIL sci  %-28ls => %ls (want %ls)\n", e, out, want); }
}
static void checkPrg(int radix, const WCHAR* e, const WCHAR* want) {
    g_radix = radix; int64_t v; int err; WCHAR out[128];
    total++;
    if (evalPrg(e, &v, &err)) fmtInt(v, radix, out, 128, false); else wcscpy_s(out, 128, errText(err));
    if (wcscmp(out, want)) { fails++; wprintf(L"FAIL prg  %-28ls => %ls (want %ls)\n", e, out, want); }
}
// Simulate key sequence in standard/sci mode. Tokens separated by '|'; special: =,C,CE,BS,NEG,RECIP,SQR,SQRT
static void keys(int mode, const WCHAR* seq, const WCHAR* wantExpr, const WCHAR* wantBig) {
    g_mode = mode; clearAll(C());
    WCHAR buf[256]; wcscpy_s(buf, 256, seq);
    WCHAR* ctx = NULL;
    for (WCHAR* t = wcstok_s(buf, L"|", &ctx); t; t = wcstok_s(NULL, L"|", &ctx)) {
        if (!wcscmp(t, L"=")) doEquals();
        else if (!wcscmp(t, L"C")) clearAll(C());
        else if (!wcscmp(t, L"CE")) { int i = operandStart(C(), isPrg()); if (i >= 0) trunc(C(), i); }
        else if (!wcscmp(t, L"BS")) doBackspace();
        else if (!wcscmp(t, L"NEG")) doNegate();
        else if (!wcscmp(t, L"RECIP")) doWrap(W_RECIP);
        else if (!wcscmp(t, L"SQR")) doWrap(W_SQR);
        else if (!wcscmp(t, L"SQRT")) doWrap(W_SQRT);
        else insertText(t);
    }
    Calc& c = C(); WCHAR big[128];
    if (c.err[0]) wcscpy_s(big, 128, c.err);
    else if (c.just) { if (isPrg()) fmtInt(g_pans, g_radix, big, 128, true); else fmtNum(g_ans, big, 128, true); }
    else wcscpy_s(big, 128, c.n ? c.e : L"0");
    total++;
    if ((wantExpr && wcscmp(c.e, wantExpr)) || wcscmp(big, wantBig)) {
        fails++; wprintf(L"FAIL keys %-28ls => expr '%ls' big '%ls' (want '%ls' / '%ls')\n", seq, c.e, big, wantExpr ? wantExpr : L"*", wantBig);
    }
}

int wmain() {
    g_ang = 0;
    checkSci(L"1+2\xD7" L"3", L"7");
    checkSci(L"(1+2)\xD7" L"3", L"9");
    checkSci(L"0.1+0.2", L"0.3");
    checkSci(L"1\xF7" L"3", L"0.333333333333333");
    checkSci(L"2/3", L"0.666666666666667");
    checkSci(L"5\xF7" L"0", L"Cannot divide by zero");
    checkSci(L"2^10", L"1024");
    checkSci(L"2^3^2", L"512");
    checkSci(L"-2^2", L"-4");
    checkSci(L"(-2)\xB2", L"4");
    checkSci(L"2\x3C0", L"6.28318530717959");
    checkSci(L"sin(30)", L"0.5");
    checkSci(L"sin(180)", L"0");
    checkSci(L"cos(90)", L"0");
    checkSci(L"tan(90)", L"Invalid input");
    checkSci(L"asin(1)", L"90");
    checkSci(L"ln(e)", L"1");
    checkSci(L"log(1000)", L"3");
    checkSci(L"5!", L"120");
    checkSci(L"0.5!", L"0.886226925452758");
    checkSci(L"\x221A(16)", L"4");
    checkSci(L"\x221A" L"16", L"4");
    checkSci(L"\x221B(27)", L"3");
    checkSci(L"\x221A(-1)", L"Invalid input");
    checkSci(L"200+10%", L"220");
    checkSci(L"200\x2212" L"10%", L"180");
    checkSci(L"50%", L"0.5");
    checkSci(L"200\xD7" L"10%", L"20");
    checkSci(L"(1+2", L"3");
    checkSci(L"sin(30", L"0.5");
    checkSci(L"10 mod 3", L"1");
    checkSci(L"1.5E3+1", L"1501");
    checkSci(L"2E\x2212" L"3", L"0.002");
    checkSci(L"1E20\xD7" L"10", L"1E+21");
    checkSci(L"2e", L"5.43656365691809");
    checkSci(L"abs(-3)", L"3");
    checkSci(L"10^(2)", L"100");
    checkSci(L"1+", L"Syntax error");
    checkSci(L"170!", L"7.25741561530799E+306");
    checkSci(L"171!", L"Overflow");
    checkSci(L"3(4)", L"12");
    checkSci(L"0.000001", L"0.000001");
    checkSci(L"123456789\xD7" L"1000", L"123456789000");
    g_ang = 1; checkSci(L"sin(\x3C0/2)", L"1"); g_ang = 0;

    checkPrg(16, L"FF+1", L"100");
    checkPrg(16, L"FF AND 0F", L"F");
    checkPrg(16, L"F0 OR 0F", L"FF");
    checkPrg(16, L"FF XOR 0F", L"F0");
    checkPrg(16, L"NOT(0)", L"FFFFFFFFFFFFFFFF");
    checkPrg(10, L"1 << 10", L"1024");
    checkPrg(10, L"-16 >> 2", L"-4");
    checkPrg(10, L"7\xF7" L"2", L"3");
    checkPrg(10, L"7 mod 3", L"1");
    checkPrg(10, L"5\xF7" L"0", L"Cannot divide by zero");
    checkPrg(2, L"1010+1", L"1011");
    checkPrg(8, L"17+1", L"20");
    checkPrg(10, L"2+3\xD7" L"4", L"14");
    checkPrg(10, L"0\x2212" L"1", L"-1");
    checkPrg(16, L"0\x2212" L"1", L"FFFFFFFFFFFFFFFF");
    checkPrg(10, L"(1+2", L"3");

    // key sequences
    keys(M_STD, L"1|2|+|3|=", L"", L"15");
    keys(M_STD, L"1|2|+|3|=|\xD7|2|=", L"", L"30");
    keys(M_STD, L"5|+|\xD7|3|=", L"", L"15");                 // operator replacement
    keys(M_STD, L"0|0|7", L"7", L"7");                         // leading zeros
    keys(M_STD, L".|5", L"0.5", L"0.5");
    keys(M_STD, L"1|.|.|5", L"1.5", L"1.5");                   // double dot ignored
    keys(M_STD, L"9|SQRT", L"\x221A(9)", L"\x221A(9)");
    keys(M_STD, L"9|SQRT|=", L"", L"3");
    keys(M_STD, L"3|SQR|=", L"", L"9");
    keys(M_STD, L"4|RECIP|=", L"", L"0.25");
    keys(M_STD, L"2|+|3|NEG", L"2+-3", L"2+-3");
    keys(M_STD, L"2|+|3|NEG|NEG", L"2+3", L"2+3");
    keys(M_STD, L"2|+|3|NEG|SQR|=", L"", L"11");
    keys(M_STD, L"5|\x2212|3|NEG|=", L"", L"8");
    keys(M_STD, L"1|2|3|BS", L"12", L"12");
    keys(M_STD, L"1|2|+|3|4|CE", L"12+", L"12+");
    keys(M_STD, L"200|+|10|%|=", L"", L"220");
    keys(M_STD, L"1|\xF7|0|=", NULL, L"Cannot divide by zero");
    keys(M_STD, L"1|\xF7|0|=|5", L"5", L"5");                 // error clears on next key
    keys(M_STD, L"1|2|3|4|5|6|7|=", L"", L"1,234,567");
    keys(M_STD, L"5|\xD7|\x2212|2|=", L"", L"-10");            // unary minus after ×
    keys(M_STD, L"2|\x2212|3|=|\xD7|2|=", L"", L"-2");          // negative ans continuation
    keys(M_SCI, L"sin(|30|)|=", L"", L"0.5");
    keys(M_SCI, L"sin(|BS", L"", L"0");
    keys(M_SCI, L"5|10^(|2|=", L"", L"500");
    keys(M_SCI, L"30|=|sin(", L"sin(30)", L"sin(30)");          // function wraps answer
    keys(M_SCI, L"2|^|10|=", L"", L"1,024");
    keys(M_SCI, L"3| mod |BS", L"3", L"3");
    keys(M_SCI, L"2|\x2212|3|=|^|2|=", L"", L"1");               // (-1)^2
    g_radix = 16;
    keys(M_PRG, L"F|F| AND |0|F|=", L"", L"F");
    keys(M_PRG, L"NOT(|BS", L"", L"0");
    keys(M_PRG, L"1|+|1|=|NOT(", L"NOT(2)", L"NOT(2)");
    g_radix = 10;
    keys(M_PRG, L"1|0|+|5|=", L"", L"15");
    keys(M_PRG, L"5|NEG", L"-5", L"-5");

    // radix switch converts the value
    g_mode = M_PRG; g_radix = 10; clearAll(g_pc); insertText(L"2"); insertText(L"5"); insertText(L"5");
    setRadix(16);
    { WCHAR b[64]; fmtInt(g_pans, g_radix, b, 64, true); total++; if (wcscmp(b, L"FF") || !g_pc.just) { fails++; wprintf(L"FAIL radix => %ls\n", b); } }

    // dates
    {
        SYSTEMTIME a, b; total++;
        bool ok = parseDate(L"2024-02-29", &a) && parseDate(L"2026-12-07", &b) && !parseDate(L"2023-02-29", &a) && parseDate(L"2024-02-29", &a);
        if (!ok || dayNum(b) - dayNum(a) != 1012) { fails++; wprintf(L"FAIL date diff %lld\n", (long long)(dayNum(b) - dayNum(a))); }
    }
    // converter factors
    {
        total++;
        double f = 100.0 * uTemp[0].f + uTemp[0].o; double r = (f - uTemp[1].o) / uTemp[1].f;
        WCHAR b[64]; fmtNum(r, b, 64, false);
        if (wcscmp(b, L"212")) { fails++; wprintf(L"FAIL 100C->F = %ls\n", b); }
        total++;
        r = (1.0 * uLen[9].f) / uLen[4].f; fmtNum(r, b, 64, false);
        if (wcscmp(b, L"1609.344")) { fails++; wprintf(L"FAIL mile->m = %ls\n", b); }
    }
    wprintf(L"%d/%d passed\n", total - fails, total);
    return fails ? 1 : 0;
}
