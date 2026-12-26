/*****************************************************************************
 *
 * Issue #76: a successful iconv in charconvert_linux.c must not write the
 * trailing NUL past the end of an exact-fit output buffer.
 *
 ****************************************************************************/

#include <corec/helpers/charconvert/charconvert.h>
#include <corec/str/str.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static int failures;

static void check(int cond, const char *what)
{
    if (!cond)
    {
        fprintf(stderr, "FAIL: %s\n", what);
        failures++;
    }
}

#if defined(TARGET_LINUX)

static void *alloc_filled(size_t bytes, const char *what)
{
    void *block = malloc(bytes);

    check(block != NULL, what);
    if (block)
        memset(block, 0x5A, bytes);
    return block;
}

static charconv *open_conv(const tchar_t *from, const tchar_t *to, const char *what)
{
    charconv *cc = CharConvOpen(from, to);

    check(cc != NULL, what);
    return cc;
}

static charconv *open_wchar_sink(const char *what)
{
    charconv *cc = CharConvOpen(T("UTF-8"), T("WCHAR_T"));

    if (!cc && sizeof(wchar_t) == 4)
        cc = CharConvOpen(T("UTF-8"), T("UTF-32LE"));
    check(cc != NULL, what);
    return cc;
}

/* "Ab" is 3 bytes in ASCII and UTF-8, including the NUL. */
static void test_ss(void)
{
    static const char in[] = "Ab";
    charconv *cc = open_conv(T("ASCII"), T("UTF-8"), "open SS");
    char *exact;
    char *short_buf;
    char *minimal;

    if (!cc)
        return;

    exact = alloc_filled(3, "ss exact alloc");
    if (exact)
    {
        CharConvSS(cc, exact, 3, in);
        check(strcmp(exact, "Ab") == 0, "ss exact");
        free(exact);
    }

    short_buf = alloc_filled(2, "ss short alloc");
    if (short_buf)
    {
        CharConvSS(cc, short_buf, 2, in);
        check(strcmp(short_buf, "A") == 0, "ss one short");
        free(short_buf);
    }

    minimal = alloc_filled(1, "ss min alloc");
    if (minimal)
    {
        CharConvSS(cc, minimal, 1, in);
        check(minimal[0] == 0, "ss minimal");
        free(minimal);
    }

    CharConvClose(cc);
}

static void test_ws(void)
{
    static const char in[] = "Ab";
    charconv *cc = open_wchar_sink("open WS");
    wchar_t *exact;
    wchar_t *short_buf;
    wchar_t *minimal;

    if (!cc)
        return;

    exact = alloc_filled(3 * sizeof(wchar_t), "ws exact alloc");
    if (exact)
    {
        CharConvWS(cc, exact, 3, in);
        check(exact[0] == L'A' && exact[1] == L'b' && exact[2] == 0, "ws exact");
        free(exact);
    }

    short_buf = alloc_filled(2 * sizeof(wchar_t), "ws short alloc");
    if (short_buf)
    {
        CharConvWS(cc, short_buf, 2, in);
        check(short_buf[0] == L'A' && short_buf[1] == 0, "ws one short");
        free(short_buf);
    }

    minimal = alloc_filled(sizeof(wchar_t), "ws min alloc");
    if (minimal)
    {
        CharConvWS(cc, minimal, 1, in);
        check(minimal[0] == 0, "ws minimal");
        free(minimal);
    }

    CharConvClose(cc);
}

static void test_us(void)
{
    static const char in[] = "Ab";
    charconv *cc = open_conv(T("UTF-8"), T("UTF-16LE"), "open US");
    utf16_t *exact;
    utf16_t *short_buf;
    utf16_t *minimal;

    if (!cc)
        return;

    exact = alloc_filled(3 * sizeof(utf16_t), "us exact alloc");
    if (exact)
    {
        CharConvUS(cc, exact, 3, in);
        check(exact[0] == (utf16_t)'A' && exact[1] == (utf16_t)'b' && exact[2] == 0, "us exact");
        free(exact);
    }

    short_buf = alloc_filled(2 * sizeof(utf16_t), "us short alloc");
    if (short_buf)
    {
        CharConvUS(cc, short_buf, 2, in);
        check(short_buf[0] == (utf16_t)'A' && short_buf[1] == 0, "us one short");
        free(short_buf);
    }

    minimal = alloc_filled(sizeof(utf16_t), "us min alloc");
    if (minimal)
    {
        CharConvUS(cc, minimal, 1, in);
        check(minimal[0] == 0, "us minimal");
        free(minimal);
    }

    CharConvClose(cc);
}

static int wchar_bits(wchar_t value, uint32_t expect)
{
    uint32_t got;

    if (sizeof(wchar_t) != sizeof(got))
        return 0;
    memcpy(&got, &value, sizeof(got));
    return got == expect;
}

static void test_ww(void)
{
    wchar_t in[3];
    charconv *cc;
    wchar_t *exact;
    wchar_t *short_buf;
    wchar_t *minimal;

    check(sizeof(wchar_t) == 4, "ww wchar size");
    if (sizeof(wchar_t) != 4)
        return;

    in[0] = L'A';
    in[1] = L'b';
    in[2] = 0;
    cc = open_conv(T("UTF-32LE"), T("UTF-32BE"), "open WW");
    if (!cc)
        return;

    exact = alloc_filled(3 * sizeof(wchar_t), "ww exact alloc");
    if (exact)
    {
        CharConvWW(cc, exact, 3, in);
        check(wchar_bits(exact[0], 0x41000000u) && wchar_bits(exact[1], 0x62000000u) && exact[2] == 0,
              "ww exact");
        free(exact);
    }

    /* iconv returns E2BIG, so the fallback copies native wchar_t units. */
    short_buf = alloc_filled(2 * sizeof(wchar_t), "ww short alloc");
    if (short_buf)
    {
        CharConvWW(cc, short_buf, 2, in);
        check(short_buf[0] == L'A' && short_buf[1] == 0, "ww one short");
        free(short_buf);
    }

    minimal = alloc_filled(sizeof(wchar_t), "ww min alloc");
    if (minimal)
    {
        CharConvWW(cc, minimal, 1, in);
        check(minimal[0] == 0, "ww minimal");
        free(minimal);
    }

    CharConvClose(cc);
}

/*
 * CharConvSW counts wcslen(In)+1 bytes, not wchar_t bytes. UTF-32 rejects that
 * short count and the fallback copies code units. ASCII accepts the leading
 * bytes of L"Ab" (0x41, 0x00, 0x00) and fills an OutLen of 3 exactly, which is
 * the success-path overflow.
 */
static void test_sw(void)
{
    wchar_t wide[3];
    wchar_t bytes[3];
    charconv *utf32;
    charconv *ascii;
    char *exact;
    char *short_buf;
    char *minimal;
    char got[3];

    wide[0] = L'A';
    wide[1] = L'b';
    wide[2] = 0;
    utf32 = open_conv(T("UTF-32LE"), T("UTF-8"), "open SW utf32");
    if (utf32)
    {
        exact = alloc_filled(3, "sw fallback exact alloc");
        if (exact)
        {
            CharConvSW(utf32, exact, 3, wide);
            check(strcmp(exact, "Ab") == 0, "sw fallback exact");
            free(exact);
        }

        short_buf = alloc_filled(2, "sw fallback short alloc");
        if (short_buf)
        {
            CharConvSW(utf32, short_buf, 2, wide);
            check(strcmp(short_buf, "A") == 0, "sw fallback one short");
            free(short_buf);
        }

        minimal = alloc_filled(1, "sw fallback min alloc");
        if (minimal)
        {
            CharConvSW(utf32, minimal, 1, wide);
            check(minimal[0] == 0, "sw fallback minimal");
            free(minimal);
        }
        CharConvClose(utf32);
    }

    bytes[0] = L'A';
    bytes[1] = L'b';
    bytes[2] = 0;
    ascii = open_conv(T("ASCII"), T("UTF-8"), "open SW ascii");
    if (!ascii)
        return;

    exact = alloc_filled(3, "sw exact alloc");
    if (exact)
    {
        CharConvSW(ascii, exact, 3, bytes);
        memcpy(got, exact, 3);
        check(got[0] == 'A' && got[1] == 0 && got[2] == 0, "sw exact");
        free(exact);
    }

    short_buf = alloc_filled(2, "sw short alloc");
    if (short_buf)
    {
        CharConvSW(ascii, short_buf, 2, bytes);
        check(strcmp(short_buf, "A") == 0, "sw one short");
        free(short_buf);
    }

    minimal = alloc_filled(1, "sw min alloc");
    if (minimal)
    {
        CharConvSW(ascii, minimal, 1, bytes);
        check(minimal[0] == 0, "sw minimal");
        free(minimal);
    }

    CharConvClose(ascii);
}

/*
 * CharConvSU counts utf16len(In)+1 bytes, not utf16_t bytes. UTF-16 rejects a
 * 3-byte prefix of "Ab". ASCII accepts 0x41, 0x00, 0x62 and fills OutLen 3.
 * No bytes remain, so the success path stores NUL in the last element.
 */
static void test_su(void)
{
    utf16_t wide[3];
    utf16_t bytes[3];
    charconv *utf16;
    charconv *ascii;
    char *exact;
    char *short_buf;
    char *minimal;
    char got[3];

    wide[0] = (utf16_t)'A';
    wide[1] = (utf16_t)'b';
    wide[2] = 0;
    /* Referenced here so the static link pulls str.c and str_linux.c ahead of
       charconvert_linux.c, which calls utf16len, tcscpy_s, and tcsicmp. */
    check(utf16len(wide) == 2, "su utf16len");
    check(tcsicmp(T("UTF-16LE"), T("UTF-8")) != 0, "su charset names differ");
    utf16 = open_conv(T("UTF-16LE"), T("UTF-8"), "open SU utf16");
    if (utf16)
    {
        exact = alloc_filled(3, "su fallback exact alloc");
        if (exact)
        {
            CharConvSU(utf16, exact, 3, wide);
            check(strcmp(exact, "Ab") == 0, "su fallback exact");
            free(exact);
        }

        short_buf = alloc_filled(2, "su fallback short alloc");
        if (short_buf)
        {
            CharConvSU(utf16, short_buf, 2, wide);
            check(strcmp(short_buf, "A") == 0, "su fallback one short");
            free(short_buf);
        }

        minimal = alloc_filled(1, "su fallback min alloc");
        if (minimal)
        {
            CharConvSU(utf16, minimal, 1, wide);
            check(minimal[0] == 0, "su fallback minimal");
            free(minimal);
        }
        CharConvClose(utf16);
    }

    bytes[0] = (utf16_t)'A';
    bytes[1] = (utf16_t)'b';
    bytes[2] = 0;
    ascii = open_conv(T("ASCII"), T("UTF-8"), "open SU ascii");
    if (!ascii)
        return;

    exact = alloc_filled(3, "su exact alloc");
    if (exact)
    {
        CharConvSU(ascii, exact, 3, bytes);
        memcpy(got, exact, 3);
        check(got[0] == 'A' && got[1] == 0 && got[2] == 0, "su exact");
        free(exact);
    }

    short_buf = alloc_filled(2, "su short alloc");
    if (short_buf)
    {
        CharConvSU(ascii, short_buf, 2, bytes);
        check(strcmp(short_buf, "A") == 0, "su one short");
        free(short_buf);
    }

    minimal = alloc_filled(1, "su min alloc");
    if (minimal)
    {
        CharConvSU(ascii, minimal, 1, bytes);
        check(minimal[0] == 0, "su minimal");
        free(minimal);
    }

    CharConvClose(ascii);
}

#endif

int main(void)
{
#if defined(TARGET_LINUX)
    test_ss();
    test_ws();
    test_us();
    test_ww();
    test_sw();
    test_su();
    if (failures)
    {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("charconvert_nul_test passed\n");
    return 0;
#else
    printf("charconvert_nul_test skipped\n");
    return 0;
#endif
}
