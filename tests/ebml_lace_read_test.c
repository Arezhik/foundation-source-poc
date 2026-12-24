/*
 * Issue #11. ReadBlockData mallocs _tmpBuf for EBML lacing and passed a
 * null pointer to Stream_Read. A failed malloc must return ERR_OUT_OF_MEMORY.
 * A lace with two or more frames must still report the same frame sizes.
 *
 * Issue #59. A one-frame EBML lace (frame-count byte 0) stores the remaining
 * payload as the single frame. It does not allocate and does not read a size
 * code.
 *
 *   ebml_lace_sizes      two-frame EBML lace parses to sizes 2 and 5
 *   ebml_lace_oom        the lace malloc returns NULL; no crash
 *   ebml_lace_one_frame  frame-count byte 0, one frame, length equals payload
 *
 * The oom binary is linked with -Wl,--wrap=malloc. The other cases are not.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "matroska2/matroska.h"
#include "matroska2/matroska_classes.h"
#include <corec/helpers/file/streams.h>
#include <corec/helpers/parser/parser.h>

/* Keyframe bit plus EBML lacing in bits 2..1 (LACING_EBML is 3). */
enum { k_flags = 0x80 | (3 << 1) };
enum { k_frame_num = 1 }; /* frames in the lace, minus one */
enum { k_lace_alloc = k_frame_num * 4 };

#if defined(EBML_LACE_TEST_WRAP_MALLOC)
static int g_fail_once = 0;
static int g_failed = 0;

void *__real_malloc(size_t size);

void *__wrap_malloc(size_t size)
{
    if (g_fail_once && size == (size_t)k_lace_alloc)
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

/*
 * Dummy byte so SizePosition 0 and a 1-byte size length put the block
 * payload at offset 1. Track 1, timestamp 0, two frames of 2 and 5 bytes.
 * The first frame size is the EBML vint 0x82. The second size is the rest.
 */
static const uint8_t k_block[] = {
    0x00,
    0x81, 0x00, 0x00, k_flags, 0x01,
    0x82,
    0xAA, 0xBB,
    0x11, 0x22, 0x33, 0x44, 0x55
};

/*
 * Same header shape, frame-count byte 0, and four payload bytes with no size
 * vint. The dummy byte keeps the block payload at offset 1.
 * Prefix: dummy, track, timestamp (2), flags, frame count.
 */
enum { k_one_prefix = 6 };
static const uint8_t k_one_frame[] = {
    0x00,
    0x81, 0x00, 0x00, k_flags, 0x00,
    0xAA, 0xBB, 0xCC, 0xDD
};

static int run_case(int oom)
{
    parsercontext ctx;
    matroska_block *block;
    stream *input;
    err_t result;
    int rc = 1;

#if defined(EBML_LACE_TEST_WRAP_MALLOC)
    if (!oom)
        return fail("wrap build only runs the oom case");
#else
    if (oom)
        return fail("oom case requires -Wl,--wrap=malloc");
#endif

    memset(&ctx, 0, sizeof(ctx));
    ParserContext_Init(&ctx, NULL, NULL, NULL);
    if (MATROSKA_Init(&ctx) != ERR_NONE)
    {
        ParserContext_Done(&ctx);
        return fail("MATROSKA_Init failed");
    }

    block = (matroska_block *)EBML_ElementCreate((anynode *)&ctx, MATROSKA_getContextSimpleBlock(), 0, PROFILE_MATROSKA_ANY);
    if (block == NULL)
    {
        ParserContext_Done(&ctx);
        return fail("SimpleBlock create failed");
    }

    /* Payload length excludes the leading dummy byte. */
    block->Base.Base.DataSize = (filepos_t)(sizeof(k_block) - 1);
    block->Base.Base.SizePosition = 0;
    block->Base.Base.SizeLength = 1;
    block->Base.Base.ElementPosition = 0;
    block->Base.Base.bValueIsSet = 0;

    input = (stream *)NodeCreate((anynode *)&ctx, MEMSTREAM_CLASS);
    if (input == NULL || Node_Set(input, MEMSTREAM_DATA, k_block, sizeof(k_block)) != ERR_NONE)
    {
        fprintf(stderr, "memstream setup failed\n");
        goto done;
    }

#if defined(EBML_LACE_TEST_WRAP_MALLOC)
    g_fail_once = 1;
    g_failed = 0;
#endif

    result = EBML_ElementReadData((ebml_element *)block, input, NULL, 0, SCOPE_PARTIAL_DATA, 0);

    if (oom)
    {
#if defined(EBML_LACE_TEST_WRAP_MALLOC)
        if (!g_failed)
        {
            fprintf(stderr, "malloc(%d) was not failed\n", k_lace_alloc);
            goto done;
        }
#endif
        if (result != ERR_OUT_OF_MEMORY)
        {
            fprintf(stderr, "oom: ReadData returned %d\n", (int)result);
            goto done;
        }
    }
    else
    {
        if (result != ERR_NONE)
        {
            fprintf(stderr, "sizes: ReadData returned %d\n", (int)result);
            goto done;
        }
        if (MATROSKA_BlockTrackNum(block) != 1)
        {
            fprintf(stderr, "sizes: track %u\n", (unsigned)MATROSKA_BlockTrackNum(block));
            goto done;
        }
        if (MATROSKA_BlockGetFrameCount(block) != 2 ||
            MATROSKA_BlockGetLength(block, 0) != 2 ||
            MATROSKA_BlockGetLength(block, 1) != 5)
        {
            fprintf(stderr, "sizes: frames %zu lengths %zu %zu\n",
                MATROSKA_BlockGetFrameCount(block),
                MATROSKA_BlockGetLength(block, 0),
                MATROSKA_BlockGetLength(block, 1));
            goto done;
        }
    }

    rc = 0;
done:
    if (input)
        NodeDelete((node *)input);
    NodeDelete((node *)block);
    ParserContext_Done(&ctx);
    return rc;
}

/* One-frame lace. Not linked with --wrap=malloc. */
static int run_one_frame(void)
{
    parsercontext ctx;
    matroska_block *block;
    stream *input;
    err_t result;
    int rc = 1;
    size_t payload;

#if defined(EBML_LACE_TEST_WRAP_MALLOC)
    return fail("wrap build only runs the oom case");
#endif

    payload = sizeof(k_one_frame) - (size_t)k_one_prefix;
    memset(&ctx, 0, sizeof(ctx));
    ParserContext_Init(&ctx, NULL, NULL, NULL);
    if (MATROSKA_Init(&ctx) != ERR_NONE)
    {
        ParserContext_Done(&ctx);
        return fail("MATROSKA_Init failed");
    }

    block = (matroska_block *)EBML_ElementCreate((anynode *)&ctx, MATROSKA_getContextSimpleBlock(), 0, PROFILE_MATROSKA_ANY);
    if (block == NULL)
    {
        ParserContext_Done(&ctx);
        return fail("SimpleBlock create failed");
    }

    block->Base.Base.DataSize = (filepos_t)(sizeof(k_one_frame) - 1);
    block->Base.Base.SizePosition = 0;
    block->Base.Base.SizeLength = 1;
    block->Base.Base.ElementPosition = 0;
    block->Base.Base.bValueIsSet = 0;

    input = (stream *)NodeCreate((anynode *)&ctx, MEMSTREAM_CLASS);
    if (input == NULL || Node_Set(input, MEMSTREAM_DATA, k_one_frame, sizeof(k_one_frame)) != ERR_NONE)
    {
        fprintf(stderr, "memstream setup failed\n");
        goto done;
    }

    result = EBML_ElementReadData((ebml_element *)block, input, NULL, 0, SCOPE_PARTIAL_DATA, 0);
    if (result != ERR_NONE)
    {
        fprintf(stderr, "one frame: ReadData returned %d\n", (int)result);
        goto done;
    }
    if (MATROSKA_BlockTrackNum(block) != 1)
    {
        fprintf(stderr, "one frame: track %u\n", (unsigned)MATROSKA_BlockTrackNum(block));
        goto done;
    }
    if (MATROSKA_BlockGetFrameCount(block) != 1 ||
        MATROSKA_BlockGetLength(block, 0) != payload)
    {
        fprintf(stderr, "one frame: frames %zu length %zu payload %zu\n",
            MATROSKA_BlockGetFrameCount(block),
            MATROSKA_BlockGetLength(block, 0),
            payload);
        goto done;
    }

    rc = 0;
done:
    if (input)
        NodeDelete((node *)input);
    NodeDelete((node *)block);
    ParserContext_Done(&ctx);
    return rc;
}

static void usage(void)
{
    fprintf(stderr, "usage: ebml_lace_read_test <ebml_lace_sizes|ebml_lace_oom|ebml_lace_one_frame>\n");
}

int main(int argc, char **argv)
{
    if (argc != 2)
    {
        usage();
        return 2;
    }
    if (strcmp(argv[1], "ebml_lace_sizes") == 0)
        return run_case(0);
    if (strcmp(argv[1], "ebml_lace_oom") == 0)
        return run_case(1);
    if (strcmp(argv[1], "ebml_lace_one_frame") == 0)
        return run_one_frame();
    usage();
    return 2;
}
