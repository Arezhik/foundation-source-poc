/* Issue #15: unaligned void* loads in DataToString, node get/set, and iconv terminators. */
#include <corec/helpers/charconvert/charconvert.h>
#include <corec/helpers/parser/parser.h>
#include <corec/node/node.h>
#include <corec/str/str.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

void DebugMessage(const tchar_t* Msg, ...)
{
    va_list Args;
    tchar_t Buffer[1024];

    va_start(Args, Msg);
    vstprintf_s(Buffer, TSIZEOF(Buffer), Msg, Args);
    va_end(Args);
    tcscat_s(Buffer, TSIZEOF(Buffer), T("\r\n"));

#ifdef UNICODE
    fprintf(stderr, "%ls", Buffer);
#else
    fprintf(stderr, "%s", Buffer);
#endif
}

#define PUN_CLASS FOURCC('P', 'U', 'N', 'T')

enum
{
    PUN_INT = 0x310,
    PUN_BIT = 0x311,
    PUN_REF = 0x312
};

typedef struct pun_node
{
    node Base;
    int Value;
    uint32_t Flags;
    node *Ref;
} pun_node;

META_START(Pun_Class, PUN_CLASS)
META_CLASS(SIZE, sizeof(pun_node))
META_DATA(TYPE_INT, PUN_INT, pun_node, Value)
META_DATA(TYPE_BOOL_BIT, PUN_BIT, pun_node, Flags)
META_PARAM(BIT, PUN_BIT, 0x4)
META_DATA(TYPE_NODE_REF, PUN_REF, pun_node, Ref)
META_END(NODE_CLASS)

static int fail(const char *Msg)
{
    fprintf(stderr, "%s\n", Msg);
    return 1;
}

static int same_unaligned(dataflags Type, const void *Value, size_t Size, const char *What)
{
    uint8_t raw[64];
    tchar_t aligned[128];
    tchar_t odd[128];

    if (Size + 1 > sizeof(raw))
        return fail(What);

    memset(raw, 0xA5, sizeof(raw));
    memcpy(raw + 1, Value, Size);
    aligned[0] = 0;
    odd[0] = 0;

    if (!DataToString(aligned, TSIZEOF(aligned), Value, Size, Type))
        return fail(What);
    if (!DataToString(odd, TSIZEOF(odd), raw + 1, Size, Type))
        return fail(What);
    if (tcscmp(aligned, odd) != 0)
        return fail(What);
    if (!aligned[0] && Type != TYPE_STRING)
        return fail(What);
    return 0;
}

static int test_data_to_string(void)
{
    int n = -123456;
    int16_t n16 = -200;
    int32_t n32 = 0x01020304;
    int64_t n64 = (int64_t)0x100000001LL;
    bool_t flag = 1;
    fourcc_t fcc = FOURCC('A', 'B', 'C', 'D');
    rgbval_t rgb = 0x11223344;
    size_t sz = (size_t)4000000000u;
    cc_fraction frac;
    cc_point pt;
    cc_rect rc;
    cc_guid guid;
    int fix = 0x00018000;
    uint8_t n8 = 0x7F;
    const char text[] = "odd";

    frac.Num = 1;
    frac.Den = 2;
    pt.x = 3;
    pt.y = -4;
    rc.x = 1;
    rc.y = 2;
    rc.Width = 3;
    rc.Height = 4;
    memset(&guid, 0, sizeof(guid));
    guid.v1 = 0xAABBCCDD;
    guid.v2 = 0x1122;
    guid.v4[0] = 0x99;

    if (same_unaligned(TYPE_INT, &n, sizeof(n), "TYPE_INT"))
        return 1;
    if (same_unaligned(TYPE_INT | TUNIT_PERCENT, &n, sizeof(n), "TYPE_INT percent"))
        return 1;
    if (same_unaligned(TYPE_INT8, &n8, sizeof(n8), "TYPE_INT8"))
        return 1;
    if (same_unaligned(TYPE_INT16, &n16, sizeof(n16), "TYPE_INT16"))
        return 1;
    if (same_unaligned(TYPE_INT32, &n32, sizeof(n32), "TYPE_INT32"))
        return 1;
    if (same_unaligned(TYPE_INT32 | TUNIT_HEX, &n32, sizeof(n32), "TYPE_INT32 hex"))
        return 1;
    if (same_unaligned(TYPE_INT64, &n64, sizeof(n64), "TYPE_INT64"))
        return 1;
    if (same_unaligned(TYPE_BOOLEAN, &flag, sizeof(flag), "TYPE_BOOLEAN"))
        return 1;
    if (same_unaligned(TYPE_FOURCC, &fcc, sizeof(fcc), "TYPE_FOURCC"))
        return 1;
    if (same_unaligned(TYPE_RGB, &rgb, sizeof(rgb), "TYPE_RGB"))
        return 1;
    if (same_unaligned(TYPE_SIZE, &sz, sizeof(sz), "TYPE_SIZE"))
        return 1;
    if (same_unaligned(TYPE_FRACTION, &frac, sizeof(frac), "TYPE_FRACTION"))
        return 1;
    if (same_unaligned(TYPE_POINT, &pt, sizeof(pt), "TYPE_POINT"))
        return 1;
    if (same_unaligned(TYPE_RECT, &rc, sizeof(rc), "TYPE_RECT"))
        return 1;
    if (same_unaligned(TYPE_FIX16, &fix, sizeof(fix), "TYPE_FIX16"))
        return 1;
    if (same_unaligned(TYPE_GUID, &guid, sizeof(guid), "TYPE_GUID"))
        return 1;
    if (same_unaligned(TYPE_STRING, text, sizeof(text), "TYPE_STRING"))
        return 1;
    return 0;
}

static int test_node_unaligned(void)
{
    nodecontext Context;
    node *Node;
    node *Other;
    int in_int = 0x12345678;
    int out_int = 0;
    bool_t in_flag = 1;
    bool_t out_flag = 0;
    node *out_ref = NULL;
    uint8_t raw_int[sizeof(int) + 1];
    uint8_t raw_flag[sizeof(bool_t) + 1];
    uint8_t raw_ref[sizeof(node *) + 1];
    uint8_t got_int[sizeof(int) + 1];
    uint8_t got_flag[sizeof(bool_t) + 1];
    uint8_t got_ref[sizeof(node *) + 1];

    NodeContext_Init(&Context, NULL, NULL, NULL);
    NodeRegisterClassEx(&Context.Base, Pun_Class);
    Node = NodeCreate(&Context, PUN_CLASS);
    Other = NodeCreate(&Context, NODE_CLASS);
    if (!Node || !Other)
    {
        if (Node)
            NodeDelete(Node);
        if (Other)
            NodeDelete(Other);
        NodeContext_Done(&Context);
        return fail("NodeCreate");
    }

    memset(raw_int, 0xA5, sizeof(raw_int));
    memcpy(raw_int + 1, &in_int, sizeof(in_int));
    if (Node_Set(Node, PUN_INT, raw_int + 1, sizeof(in_int)) != ERR_NONE)
    {
        NodeDelete(Node);
        NodeDelete(Other);
        NodeContext_Done(&Context);
        return fail("Node_Set int");
    }

    memset(got_int, 0xA5, sizeof(got_int));
    if (Node_Get(Node, PUN_INT, got_int + 1, sizeof(out_int)) != ERR_NONE)
    {
        NodeDelete(Node);
        NodeDelete(Other);
        NodeContext_Done(&Context);
        return fail("Node_Get int");
    }
    memcpy(&out_int, got_int + 1, sizeof(out_int));
    if (out_int != in_int)
    {
        NodeDelete(Node);
        NodeDelete(Other);
        NodeContext_Done(&Context);
        return fail("int value");
    }

    memset(raw_flag, 0xA5, sizeof(raw_flag));
    memcpy(raw_flag + 1, &in_flag, sizeof(in_flag));
    if (Node_Set(Node, PUN_BIT, raw_flag + 1, sizeof(in_flag)) != ERR_NONE)
    {
        NodeDelete(Node);
        NodeDelete(Other);
        NodeContext_Done(&Context);
        return fail("Node_Set bit");
    }
    memset(got_flag, 0xA5, sizeof(got_flag));
    if (Node_Get(Node, PUN_BIT, got_flag + 1, sizeof(out_flag)) != ERR_NONE)
    {
        NodeDelete(Node);
        NodeDelete(Other);
        NodeContext_Done(&Context);
        return fail("Node_Get bit");
    }
    memcpy(&out_flag, got_flag + 1, sizeof(out_flag));
    if (!out_flag)
    {
        NodeDelete(Node);
        NodeDelete(Other);
        NodeContext_Done(&Context);
        return fail("bit value");
    }

    in_flag = 0;
    memcpy(raw_flag + 1, &in_flag, sizeof(in_flag));
    if (Node_Set(Node, PUN_BIT, raw_flag + 1, sizeof(in_flag)) != ERR_NONE ||
        Node_Get(Node, PUN_BIT, got_flag + 1, sizeof(out_flag)) != ERR_NONE)
    {
        NodeDelete(Node);
        NodeDelete(Other);
        NodeContext_Done(&Context);
        return fail("Node bit clear");
    }
    memcpy(&out_flag, got_flag + 1, sizeof(out_flag));
    if (out_flag)
    {
        NodeDelete(Node);
        NodeDelete(Other);
        NodeContext_Done(&Context);
        return fail("bit stayed set");
    }

    memset(raw_ref, 0xA5, sizeof(raw_ref));
    memcpy(raw_ref + 1, &Other, sizeof(Other));
    if (Node_Set(Node, PUN_REF, raw_ref + 1, sizeof(Other)) != ERR_NONE)
    {
        NodeDelete(Node);
        NodeDelete(Other);
        NodeContext_Done(&Context);
        return fail("Node_Set ref");
    }
    memset(got_ref, 0xA5, sizeof(got_ref));
    if (Node_Get(Node, PUN_REF, got_ref + 1, sizeof(out_ref)) != ERR_NONE)
    {
        NodeDelete(Node);
        NodeDelete(Other);
        NodeContext_Done(&Context);
        return fail("Node_Get ref");
    }
    memcpy(&out_ref, got_ref + 1, sizeof(out_ref));
    if (out_ref != Other)
    {
        NodeDelete(Node);
        NodeDelete(Other);
        NodeContext_Done(&Context);
        return fail("ref value");
    }

    NodeDelete(Node);
    NodeDelete(Other);
    NodeContext_Done(&Context);
    return 0;
}

static int test_charconv(void)
{
    wchar_t wout[8];
    charconv *cc;

    memset(wout, 0x5A, sizeof(wout));
#if defined(TARGET_LINUX)
    cc = CharConvOpen(T("UTF-8"), T("WCHAR_T"));
    if (!cc && sizeof(wchar_t) == 4)
        cc = CharConvOpen(T("UTF-8"), T("UTF-32LE"));
    if (!cc)
        return fail("CharConvOpen wchar");
    CharConvWS(cc, wout, 8, "Ab");
    CharConvClose(cc);
#else
    cc = CharConvOpen(T("UTF-8"), T("WCHAR_T"));
    if (cc)
    {
        CharConvWS(cc, wout, 8, "Ab");
        CharConvClose(cc);
    }
    else
        CharConvWS(NULL, wout, 8, "Ab");
#endif
    if (wout[0] != L'A' || wout[1] != L'b' || wout[2] != 0)
        return fail("CharConvWS");

#if defined(TARGET_LINUX)
    {
        utf16_t uout[8];

        cc = CharConvOpen(T("UTF-8"), T("UTF-16LE"));
        if (!cc)
            return fail("CharConvOpen UTF-16LE");
        memset(uout, 0x5A, sizeof(uout));
        CharConvUS(cc, uout, 8, "Ab");
        CharConvClose(cc);
        if (uout[0] != (utf16_t)'A' || uout[1] != (utf16_t)'b' || uout[2] != 0)
            return fail("CharConvUS");
    }
#if defined(__SIZEOF_WCHAR_T__) && __SIZEOF_WCHAR_T__ == 4
    {
        wchar_t in[2];
        wchar_t out[4];
        uint32_t got;
        uint32_t src;
        uint32_t expect;

        in[0] = L'A';
        in[1] = 0;
        cc = CharConvOpen(T("UTF-32LE"), T("UTF-32BE"));
        if (!cc)
            return fail("CharConvOpen UTF-32");
        memset(out, 0x5A, sizeof(out));
        CharConvWW(cc, out, 4, in);
        CharConvClose(cc);
        memcpy(&got, &out[0], sizeof(got));
        src = (uint32_t)L'A';
        expect = ((src & 0xFFu) << 24) | ((src & 0xFF00u) << 8) | ((src & 0xFF0000u) >> 8) |
                 ((src >> 24) & 0xFFu);
        if (got != expect || out[1] != 0 || out[2] != 0)
            return fail("CharConvWW");
    }
#endif
#endif
    return 0;
}

int main(void)
{
    if (test_data_to_string())
        return 1;
    if (test_node_unaligned())
        return 1;
    if (test_charconv())
        return 1;
    return 0;
}
