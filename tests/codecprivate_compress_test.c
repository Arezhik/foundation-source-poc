/*
 * Issue #6. UpdateDataSizeTrackEntry mallocs a buffer and passes it to
 * CompressFrameZLib. A failed malloc must skip that call, leave the codec
 * private bytes unchanged, and clear the private-compression bit.
 *
 *   codecprivate_compress  zlib path stores the same bytes CompressFrameZLib writes
 *   codecprivate_oom       the codec-private malloc returns NULL; no crash
 *
 * The oom binary is linked with -Wl,--wrap=malloc. The compress binary is not.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "matroska2/matroska.h"
#include "ebml2/ebml_classes.h"
#include <corec/helpers/parser/parser.h>

enum { k_private_len = 137 };

struct matroska_trackentry
{
    ebml_master Base;
    MatroskaTrackEncodingCompAlgo CodecPrivateCompressionAlgo;
};

#if defined(CODEC_PRIVATE_TEST_WRAP_MALLOC)
static size_t g_fail_size = 0;
static int g_fail_once = 0;
static int g_failed = 0;

void *__real_malloc(size_t size);

void *__wrap_malloc(size_t size)
{
    if (g_fail_once && size == g_fail_size)
    {
        g_fail_once = 0;
        g_failed = 1;
        return NULL;
    }
    return __real_malloc(size);
}
#endif

static int fail(const char *msg)
{
    fprintf(stderr, "%s\n", msg);
    return 1;
}

/* Default string children are created with a null buffer. Their size update calls strlen. */
static void fill_empty_strings(ebml_element *elt)
{
    ebml_element *child;

    if (Node_IsPartOf(elt, EBML_STRING_CLASS) || Node_IsPartOf(elt, EBML_UNISTRING_CLASS))
    {
        ebml_string *text = (ebml_string *)elt;
        if (text->Buffer == NULL)
            EBML_StringSetValue(text, "");
        return;
    }
    if (!Node_IsPartOf(elt, EBML_MASTER_CLASS))
        return;
    for (child = EBML_MasterChildren(elt); child != NULL; child = EBML_MasterNext(child))
        fill_empty_strings(child);
}

static ebml_integer *scope_of(ebml_element *track)
{
    ebml_element *encodings;
    ebml_element *encoding;

    encodings = EBML_MasterFindChild(track, MATROSKA_getContextContentEncodings());
    if (encodings == NULL)
        return NULL;
    encoding = EBML_MasterFindChild((ebml_master *)encodings, MATROSKA_getContextContentEncoding());
    if (encoding == NULL)
        return NULL;
    return (ebml_integer *)EBML_MasterFindChild((ebml_master *)encoding, MATROSKA_getContextContentEncodingScope());
}

static int run_case(int oom)
{
    parsercontext ctx;
    matroska_trackentry *track;
    ebml_binary *codec_private;
    ebml_integer *scope;
    uint8_t original[k_private_len];
    uint8_t expect[k_private_len];
    uint8_t *expect_ptr;
    size_t expect_size;
    const uint8_t *stored;
    filepos_t updated;
    filepos_t stored_size;
    size_t i;
    int rc = 1;

#if !defined(CONFIG_ZLIB) || !defined(CONFIG_EBML_WRITING)
    (void)oom;
    return fail("CONFIG_ZLIB and CONFIG_EBML_WRITING are required");
#else
#if defined(CODEC_PRIVATE_TEST_WRAP_MALLOC)
    if (!oom)
        return fail("wrap build only runs the oom case");
#else
    if (oom)
        return fail("oom case requires -Wl,--wrap=malloc");
#endif

    for (i = 0; i < (size_t)k_private_len; i++)
        original[i] = (uint8_t)'A';

    memset(&ctx, 0, sizeof(ctx));
    ParserContext_Init(&ctx, NULL, NULL, NULL);
    if (MATROSKA_Init(&ctx) != ERR_NONE)
    {
        ParserContext_Done(&ctx);
        return fail("MATROSKA_Init failed");
    }

    track = (matroska_trackentry *)EBML_ElementCreate((anynode *)&ctx, MATROSKA_getContextTrackEntry(), 1, PROFILE_MATROSKA_ANY);
    if (track == NULL)
    {
        ParserContext_Done(&ctx);
        return fail("TrackEntry create failed");
    }

    /* Zero-fill is zlib (0). The compress branch runs only from "none". */
    track->CodecPrivateCompressionAlgo = MATROSKA_TRACK_ENCODING_COMP_NONE;

    codec_private = (ebml_binary *)EBML_MasterGetChild((ebml_master *)track, MATROSKA_getContextCodecPrivate(), PROFILE_MATROSKA_ANY);
    if (codec_private == NULL || EBML_BinarySetData(codec_private, original, (size_t)k_private_len) != ERR_NONE)
    {
        fprintf(stderr, "CodecPrivate setup failed\n");
        goto done;
    }

    MATROSKA_TrackSetCompressionAlgo(track, MATROSKA_CONTENTENCODINGSCOPE_PRIVATE, PROFILE_MATROSKA_ANY, MATROSKA_TRACK_ENCODING_COMP_ZLIB);
    fill_empty_strings((ebml_element *)track);

#if defined(CODEC_PRIVATE_TEST_WRAP_MALLOC)
    g_fail_size = (size_t)k_private_len;
    g_fail_once = 1;
    g_failed = 0;
#endif

    /* bWithDefault is 0 so unset mandatory strings are not strlen'd. */
    updated = EBML_ElementUpdateSize((ebml_element *)track, 0, 0, PROFILE_MATROSKA_ANY);
    if (updated == 0 || updated == (filepos_t)-1)
    {
        fprintf(stderr, "UpdateDataSize returned %" PRId64 "\n", (int64_t)updated);
        goto done;
    }

    scope = scope_of((ebml_element *)track);
    if (scope == NULL)
    {
        fprintf(stderr, "ContentEncodingScope missing\n");
        goto done;
    }

    stored = EBML_BinaryGetData(codec_private);
    stored_size = EBML_ElementDataSize((ebml_element *)codec_private, 1);
    if (stored == NULL)
    {
        fprintf(stderr, "codec private has no bytes\n");
        goto done;
    }

    if (oom)
    {
#if defined(CODEC_PRIVATE_TEST_WRAP_MALLOC)
        if (!g_failed)
        {
            fprintf(stderr, "malloc(%d) was not failed\n", k_private_len);
            goto done;
        }
#endif
        if (track->CodecPrivateCompressionAlgo != MATROSKA_TRACK_ENCODING_COMP_NONE)
        {
            fprintf(stderr, "oom: compression algo changed\n");
            goto done;
        }
        if ((EBML_IntegerValue(scope) & MATROSKA_CONTENTENCODINGSCOPE_PRIVATE) != 0)
        {
            fprintf(stderr, "oom: private bit still set (%" PRId64 ")\n", EBML_IntegerValue(scope));
            goto done;
        }
        if (stored_size != (filepos_t)k_private_len || memcmp(stored, original, (size_t)k_private_len) != 0)
        {
            fprintf(stderr, "oom: codec private changed (size %" PRId64 ")\n", (int64_t)stored_size);
            goto done;
        }
    }
    else
    {
        expect_ptr = expect;
        expect_size = (size_t)k_private_len;
        if (CompressFrameZLib(original, (size_t)k_private_len, &expect_ptr, &expect_size) != ERR_NONE)
        {
            fprintf(stderr, "CompressFrameZLib failed\n");
            goto done;
        }
        if (expect_size == 0 || expect_size >= (size_t)k_private_len)
        {
            fprintf(stderr, "expected a smaller zlib payload, got %zu\n", expect_size);
            goto done;
        }
        if (track->CodecPrivateCompressionAlgo != MATROSKA_TRACK_ENCODING_COMP_ZLIB)
        {
            fprintf(stderr, "compress: algo was not recorded\n");
            goto done;
        }
        if ((EBML_IntegerValue(scope) & MATROSKA_CONTENTENCODINGSCOPE_PRIVATE) == 0)
        {
            fprintf(stderr, "compress: private bit was cleared\n");
            goto done;
        }
        if ((size_t)stored_size != expect_size || memcmp(stored, expect, expect_size) != 0)
        {
            fprintf(stderr, "compress: stored bytes differ from CompressFrameZLib\n");
            goto done;
        }
    }

    rc = 0;
done:
    NodeDelete((node *)track);
    ParserContext_Done(&ctx);
    return rc;
#endif
}

static void usage(void)
{
    fprintf(stderr, "usage: codecprivate_compress_test <codecprivate_compress|codecprivate_oom>\n");
}

int main(int argc, char **argv)
{
    if (argc != 2)
    {
        usage();
        return 2;
    }
    if (strcmp(argv[1], "codecprivate_compress") == 0)
        return run_case(0);
    if (strcmp(argv[1], "codecprivate_oom") == 0)
        return run_case(1);
    usage();
    return 2;
}
