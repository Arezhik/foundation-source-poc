/*****************************************************************************
 *
 * Issue #76: a successful iconv in charconvert_linux.c must not write the
 * trailing NUL past the end of an exact-fit output buffer.
 * Issue #87: CharConvSW and CharConvSU pass iconv the input length in bytes.
 * Issues #92 and #93: macOS NULL CFStringCreate results and exact-fit NULs.
 *
 ****************************************************************************/

#include <corec/helpers/charconvert/charconvert.h>
#include <corec/str/str.h>

#include <locale.h>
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

#if defined(TARGET_LINUX) || defined(TARGET_OSX)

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

#endif

#if defined(TARGET_LINUX)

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
 * UTF-32LE -> UTF-8 of L"Ab" is 3 bytes including the NUL. OutLen 3 takes the
 * success path and must keep that NUL inside the buffer. A shorter buffer
 * returns E2BIG and the fallback copies code units.
 * ASCII as the source sees the whole wchar_t byte string. Those bytes do not
 * fit in 3 output bytes, so that path falls back and still terminates in range.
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
        check(strcmp(exact, "Ab") == 0, "sw ascii units");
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
 * UTF-16LE -> UTF-8 of "Ab" is 3 bytes including the NUL. OutLen 3 takes the
 * success path and must keep that NUL inside the buffer. A shorter buffer
 * returns E2BIG and the fallback copies code units.
 * ASCII as the source sees the whole UTF-16 byte string. Those bytes do not
 * fit in 3 output bytes, so that path falls back and still terminates in range.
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
        check(strcmp(exact, "Ab") == 0, "su ascii units");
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

/* wchar_t on this Linux ABI is UTF-32LE. WCHAR_T follows the process locale. */
static charconv *open_wchar_to_utf8(const char *what)
{
    charconv *cc = NULL;

    if (sizeof(wchar_t) == 4)
        cc = CharConvOpen(T("UTF-32LE"), T("UTF-8"));
    if (!cc)
        cc = CharConvOpen(T("WCHAR_T"), T("UTF-8"));
    check(cc != NULL, what);
    return cc;
}

static void test_sw_bytes(void)
{
    static const wchar_t ascii[] = L"Ab";
    static const wchar_t accent[] = L"h\u00e9llo";
    static const unsigned char expect[] = {0x68, 0xc3, 0xa9, 0x6c, 0x6c, 0x6f};
    charconv *cc = open_wchar_to_utf8("open SW bytes");
    char ascii_out[8];
    char accent_out[16];

    if (!cc)
        return;

    memset(ascii_out, 0x5A, sizeof(ascii_out));
    CharConvSW(cc, ascii_out, sizeof(ascii_out), ascii);
    check(strcmp(ascii_out, "Ab") == 0, "sw ascii unchanged");

    memset(accent_out, 0x5A, sizeof(accent_out));
    CharConvSW(cc, accent_out, sizeof(accent_out), accent);
    check(memcmp(accent_out, expect, sizeof(expect)) == 0, "sw accent bytes");
    check(accent_out[sizeof(expect)] == 0, "sw accent nul");
    CharConvClose(cc);
}

static void test_su_bytes(void)
{
    static const utf16_t ascii[] = {(utf16_t)'A', (utf16_t)'b', 0};
    static const utf16_t accent[] = {(utf16_t)'h', 0x00e9, (utf16_t)'l', (utf16_t)'l', (utf16_t)'o', 0};
    static const unsigned char expect[] = {0x68, 0xc3, 0xa9, 0x6c, 0x6c, 0x6f};
    charconv *cc = open_conv(T("UTF-16LE"), T("UTF-8"), "open SU bytes");
    char ascii_out[8];
    char accent_out[16];

    if (!cc)
        return;

    memset(ascii_out, 0x5A, sizeof(ascii_out));
    CharConvSU(cc, ascii_out, sizeof(ascii_out), ascii);
    check(strcmp(ascii_out, "Ab") == 0, "su ascii unchanged");

    memset(accent_out, 0x5A, sizeof(accent_out));
    CharConvSU(cc, accent_out, sizeof(accent_out), accent);
    check(memcmp(accent_out, expect, sizeof(expect)) == 0, "su accent bytes");
    check(accent_out[sizeof(expect)] == 0, "su accent nul");
    CharConvClose(cc);
}

#endif

#if defined(TARGET_OSX)

static void test_osx_ss_reject(void)
{
    char in[3];
    char *out;
    charconv *cc = open_conv(T("ASCII"), T("UTF-8"), "open OSX SS reject");

    if (!cc)
        return;

    in[0] = 'A';
    in[1] = (char)0xE9;
    in[2] = 0;
    out = alloc_filled(4, "osx ss reject alloc");
    if (out)
    {
        CharConvSS(cc, out, 4, in);
        check(out[0] == 0, "osx ss reject empty");
        free(out);
    }
    CharConvClose(cc);
}

static void test_osx_ss_ascii(void)
{
    char *out;
    charconv *cc = open_conv(T("ASCII"), T("UTF-8"), "open OSX SS ascii");

    if (!cc)
        return;

    out = alloc_filled(4, "osx ss ascii alloc");
    if (out)
    {
        CharConvSS(cc, out, 4, "Ab");
        check(strcmp(out, "Ab") == 0, "osx ss ascii");
        free(out);
    }
    CharConvClose(cc);
}

/* CP1200 is UTF-16LE, the in-memory utf16_t order on little-endian macOS. */
static void test_osx_su_reject(void)
{
    utf16_t in[2];
    char *out;
    charconv *cc = open_conv(T("ASCII"), T("UTF-8"), "open OSX SU reject");

    if (!cc)
        return;

    in[0] = 0x00e9;
    in[1] = 0;
    out = alloc_filled(4, "osx su reject alloc");
    if (out)
    {
        CharConvSU(cc, out, 4, in);
        check(out[0] == 0, "osx su reject empty");
        free(out);
    }
    CharConvClose(cc);
}

static void test_osx_su_ascii(void)
{
    utf16_t in[3];
    char *out;
    charconv *cc = open_conv(T("CP1200"), T("UTF-8"), "open OSX SU ascii");

    if (!cc)
        return;

    in[0] = (utf16_t)'A';
    in[1] = (utf16_t)'b';
    in[2] = 0;
    out = alloc_filled(8, "osx su ascii alloc");
    if (out)
    {
        CharConvSU(cc, out, 8, in);
        check(strcmp(out, "Ab") == 0, "osx su ascii");
        free(out);
    }
    CharConvClose(cc);
}

static void test_osx_ww_reject(void)
{
#if defined(NDEBUG)
    wchar_t in[2];
    wchar_t *out;
    charconv *cc = open_conv(T("ASCII"), T("UTF-8"), "open OSX WW reject");

    if (!cc)
        return;

    in[0] = (wchar_t)0x00e9;
    in[1] = 0;
    out = alloc_filled(2 * sizeof(wchar_t), "osx ww reject alloc");
    if (out)
    {
        CharConvWW(cc, out, 2, in);
        check(out[0] == 0, "osx ww reject empty");
        free(out);
    }
    CharConvClose(cc);
#else
    /* assert(TmpIn) aborts before the empty-output branch while asserts are enabled. */
#endif
}

static void test_osx_ww_ascii(void)
{
    wchar_t in[2];
    unsigned char *bytes;
    wchar_t *out;
    charconv *cc = open_conv(T("ASCII"), T("UTF-8"), "open OSX WW ascii");

    if (!cc)
        return;

    in[0] = L'A';
    in[1] = 0;
    out = alloc_filled(4 * sizeof(wchar_t), "osx ww ascii alloc");
    if (out)
    {
        CharConvWW(cc, out, 4, in);
        bytes = (unsigned char *)out;
        check(bytes[0] == 'A', "osx ww ascii");
        free(out);
    }
    CharConvClose(cc);
}

static void test_osx_ss_nul(void)
{
    char *exact;
    char *room;
    char *minimal;
    charconv *cc = open_conv(T("ASCII"), T("UTF-8"), "open OSX SS nul");

    if (!cc)
        return;

    exact = alloc_filled(4, "osx ss exact alloc");
    if (exact)
    {
        CharConvSS(cc, exact, 3, "abc");
        check(exact[2] == 0, "osx ss exact nul");
        check((unsigned char)exact[3] == 0x5A, "osx ss exact canary");
        free(exact);
    }

    room = alloc_filled(5, "osx ss room alloc");
    if (room)
    {
        CharConvSS(cc, room, 4, "abc");
        check(strcmp(room, "abc") == 0, "osx ss room");
        check((unsigned char)room[4] == 0x5A, "osx ss room canary");
        free(room);
    }

    minimal = alloc_filled(2, "osx ss min alloc");
    if (minimal)
    {
        CharConvSS(cc, minimal, 1, "abc");
        check(minimal[0] == 0, "osx ss minimal");
        check((unsigned char)minimal[1] == 0x5A, "osx ss min canary");
        free(minimal);
    }
    CharConvClose(cc);
}

static void test_osx_su_nul(void)
{
    utf16_t in[4];
    char *exact;
    char *room;
    char *minimal;
    charconv *cc = open_conv(T("CP1200"), T("UTF-8"), "open OSX SU nul");

    if (!cc)
        return;

    in[0] = (utf16_t)'a';
    in[1] = (utf16_t)'b';
    in[2] = (utf16_t)'c';
    in[3] = 0;

    exact = alloc_filled(4, "osx su exact alloc");
    if (exact)
    {
        CharConvSU(cc, exact, 3, in);
        check(exact[2] == 0, "osx su exact nul");
        check((unsigned char)exact[3] == 0x5A, "osx su exact canary");
        free(exact);
    }

    room = alloc_filled(5, "osx su room alloc");
    if (room)
    {
        CharConvSU(cc, room, 4, in);
        check(strcmp(room, "abc") == 0, "osx su room");
        check((unsigned char)room[4] == 0x5A, "osx su room canary");
        free(room);
    }

    minimal = alloc_filled(2, "osx su min alloc");
    if (minimal)
    {
        CharConvSU(cc, minimal, 1, in);
        check(minimal[0] == 0, "osx su minimal");
        check((unsigned char)minimal[1] == 0x5A, "osx su min canary");
        free(minimal);
    }
    CharConvClose(cc);
}

#endif

int main(void)
{
#if defined(TARGET_LINUX)
    if (!setlocale(LC_ALL, "C.UTF-8"))
        setlocale(LC_ALL, "en_US.UTF-8");
    test_ss();
    test_ws();
    test_us();
    test_ww();
    test_sw();
    test_su();
    test_sw_bytes();
    test_su_bytes();
#endif
#if defined(TARGET_OSX)
    test_osx_ss_reject();
    test_osx_ss_ascii();
    test_osx_su_reject();
    test_osx_su_ascii();
    test_osx_ww_reject();
    test_osx_ww_ascii();
    test_osx_ss_nul();
    test_osx_su_nul();
#endif
#if defined(TARGET_LINUX) || defined(TARGET_OSX)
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
