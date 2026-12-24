/*
 * Issue #51. UpdateDataSize used to call strlen on a null string buffer.
 * An unset mandatory CodecID must size as 0 and survive Copy. An unset
 * Language still has a default, so a size update with bWithDefault 0 omits it.
 *
 * Issue #62. EBML_StringSetValue used to free the current buffer before
 * malloc. A failed malloc left Buffer NULL while bValueIsSet stayed 1, and
 * IsDefaultValue then called strcmp on that null buffer. The replacement is
 * allocated first. On failure the previous value, size, and flag stay put.
 * A set value with a null buffer is not the default.
 *
 * Issue #71. ReadData used to clear bValueIsSet and overwrite Buffer without
 * freeing the text already stored. A set value, then a read, replaces that
 * text. A second read of the same element does too. A truncated stream fails
 * the read and leaves the element unset with a null buffer. None of those
 * paths leak the previous buffer.
 *
 *   ebml_string_null  (no args) null buffers size as 0; the null-buffer guard;
 *                     ReadData replaces or drops a set value
 *   ebml_string_oom   the string malloc returns NULL; the previous value remains
 *
 * The oom binary is linked with -Wl,--wrap=malloc. The null binary is not.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "matroska2/matroska.h"
#include "ebml2/ebml_classes.h"
#include <corec/helpers/file/streams.h>
#include <corec/helpers/parser/parser.h>

/* Distinct from the 4-byte "eng" default so a failed store is obvious. */
static const char k_kept[] = "fre";

#if defined(EBML_STRING_TEST_WRAP_MALLOC)
/* Longer than the kept value so the fault hits this allocation only. */
static const char k_next[] = "not-the-default-language";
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

#if !defined(EBML_STRING_TEST_WRAP_MALLOC)
static int run(void)
{
    parsercontext ctx;
    ebml_element *track;
    ebml_element *old_lang;
    ebml_string *codec;
    ebml_string *lang;
    ebml_string *name;
    ebml_string *copy;
    ebml_element *child;
    filepos_t updated;
    filepos_t included;
    int rc = 1;

    memset(&ctx, 0, sizeof(ctx));
    ParserContext_Init(&ctx, NULL, NULL, NULL);
    if (MATROSKA_Init(&ctx) != ERR_NONE)
    {
        ParserContext_Done(&ctx);
        return fail("MATROSKA_Init failed");
    }

    track = EBML_ElementCreate((anynode *)&ctx, MATROSKA_getContextTrackEntry(), 1, PROFILE_MATROSKA_ANY);
    if (track == NULL)
    {
        ParserContext_Done(&ctx);
        return fail("TrackEntry create failed");
    }

    /* SetDefault stored "eng". Replace that child with an unset Language. */
    old_lang = EBML_MasterFindChild(track, MATROSKA_getContextLanguage());
    if (old_lang == NULL)
    {
        fprintf(stderr, "Language child missing\n");
        goto done;
    }
    NodeTree_SetParent(old_lang, NULL, NULL);
    NodeDelete((node *)old_lang);
    lang = (ebml_string *)EBML_MasterAddElt((ebml_master *)track, MATROSKA_getContextLanguage(), 0, PROFILE_MATROSKA_ANY);
    if (lang == NULL || lang->Buffer != NULL || lang->Base.bValueIsSet)
    {
        fprintf(stderr, "unset Language setup failed\n");
        goto done;
    }

    codec = (ebml_string *)EBML_MasterFindChild(track, MATROSKA_getContextCodecID());
    if (codec == NULL || codec->Buffer != NULL || codec->Base.bValueIsSet)
    {
        fprintf(stderr, "CodecID was not an unset string\n");
        goto done;
    }

    /* Unicode string, no default. Same null-buffer size update as CodecID. */
    name = (ebml_string *)EBML_MasterAddElt((ebml_master *)track, MATROSKA_getContextName(), 0, PROFILE_MATROSKA_ANY);
    if (name == NULL || name->Buffer != NULL || !Node_IsPartOf(name, EBML_UNISTRING_CLASS))
    {
        fprintf(stderr, "unset Name setup failed\n");
        goto done;
    }

    updated = EBML_ElementUpdateSize(track, 0, 0, PROFILE_MATROSKA_ANY);
    if (updated == 0 || updated == INVALID_FILEPOS_T)
    {
        fprintf(stderr, "UpdateDataSize returned %" PRId64 "\n", (int64_t)updated);
        goto done;
    }

    if (codec->Base.DataSize != 0 || codec->Buffer != NULL || codec->Base.bValueIsSet)
    {
        fprintf(stderr, "CodecID DataSize is %" PRId64 "\n", (int64_t)codec->Base.DataSize);
        goto done;
    }

    if (name->Base.DataSize != 0 || name->Buffer != NULL || name->Base.bValueIsSet)
    {
        fprintf(stderr, "Name DataSize is %" PRId64 "\n", (int64_t)name->Base.DataSize);
        goto done;
    }

    if (!EBML_ElementIsDefaultValue((ebml_element *)lang) || lang->Buffer != NULL || lang->Base.bValueIsSet)
    {
        fprintf(stderr, "unset Language is no longer the default\n");
        goto done;
    }
    if (lang->Base.DataSize != INVALID_FILEPOS_T || EBML_ElementFullSize((ebml_element *)lang, 0) != INVALID_FILEPOS_T)
    {
        fprintf(stderr, "unset Language was not omitted (DataSize %" PRId64 ")\n", (int64_t)lang->Base.DataSize);
        goto done;
    }

    included = 0;
    for (child = EBML_MasterChildren(track); child != NULL; child = EBML_MasterNext(child))
    {
        filepos_t part;

        if (EBML_ElementIsDefaultValue(child))
        {
            if (EBML_ElementFullSize(child, 0) != INVALID_FILEPOS_T)
            {
                fprintf(stderr, "default child %s was included\n", EBML_ElementGetClassName(child));
                goto done;
            }
            continue;
        }
        part = EBML_ElementFullSize(child, 0);
        if (part == INVALID_FILEPOS_T)
        {
            fprintf(stderr, "non-default child %s was omitted\n", EBML_ElementGetClassName(child));
            goto done;
        }
        included += part;
    }
    if (included != updated)
    {
        fprintf(stderr, "parent size %" PRId64 " != included %" PRId64 "\n", (int64_t)updated, (int64_t)included);
        goto done;
    }

    copy = (ebml_string *)EBML_ElementCopy((ebml_element *)codec);
    if (copy == NULL || copy == codec || copy->Buffer != NULL || copy->Base.DataSize != 0 || copy->Base.bValueIsSet)
    {
        fprintf(stderr, "Copy of unset CodecID failed\n");
        NodeDelete((node *)copy);
        goto done;
    }
    NodeDelete((node *)copy);
    rc = 0;
done:
    NodeDelete((node *)track);
    ParserContext_Done(&ctx);
    return rc;
}

/* bValueIsSet with a null buffer must not be treated as the default. */
static int run_null_buffer_guard(void)
{
    parsercontext ctx;
    ebml_string *lang;
    char *saved;
    int rc = 1;

    memset(&ctx, 0, sizeof(ctx));
    ParserContext_Init(&ctx, NULL, NULL, NULL);
    if (MATROSKA_Init(&ctx) != ERR_NONE)
    {
        ParserContext_Done(&ctx);
        return fail("MATROSKA_Init failed");
    }

    lang = (ebml_string *)EBML_ElementCreate((anynode *)&ctx, MATROSKA_getContextLanguage(), 1, PROFILE_MATROSKA_ANY);
    if (lang == NULL || !lang->Base.Context->HasDefault || lang->Buffer == NULL || strcmp(lang->Buffer, "eng") != 0)
    {
        fprintf(stderr, "Language default setup failed\n");
        goto done;
    }
    if (EBML_StringSetValue(lang, k_kept) != ERR_NONE || lang->Buffer == NULL || strcmp(lang->Buffer, k_kept) != 0)
    {
        fprintf(stderr, "Language set failed\n");
        goto done;
    }

    saved = (char *)lang->Buffer;
    lang->Buffer = NULL;
    if (!lang->Base.bValueIsSet || EBML_ElementIsDefaultValue((ebml_element *)lang))
    {
        fprintf(stderr, "set Language with a null buffer was treated as the default\n");
        lang->Buffer = saved;
        goto done;
    }
    lang->Buffer = saved;
    if (strcmp(lang->Buffer, k_kept) != 0 || lang->Base.DataSize != (filepos_t)(sizeof(k_kept) - 1))
    {
        fprintf(stderr, "Language value changed while probing the null buffer\n");
        goto done;
    }
    rc = 0;
done:
    NodeDelete((node *)lang);
    ParserContext_Done(&ctx);
    return rc;
}

/* Distinct from the stream payload so a missed replace is obvious. */
static const char k_preset[] = "preset-value";
static const char k_from_stream[] = "from-stream";

/* SizePosition 0 and a 1-byte size length put the payload at offset 1. */
static void place_string_payload(ebml_string *Element, filepos_t data_size)
{
    Element->Base.DataSize = data_size;
    Element->Base.SizePosition = 0;
    Element->Base.SizeLength = 1;
    Element->Base.ElementPosition = 0;
}

/*
 * Set a value, read it from a stream, read that element again, then fail a
 * read on a short stream. LeakSanitizer runs when this process exits.
 */
static int run_reread(void)
{
    parsercontext ctx;
    ebml_string *codec = NULL;
    stream *input = NULL;
    uint8_t bytes[1 + sizeof(k_from_stream) - 1];
    err_t result;
    int rc = 1;

    memset(&ctx, 0, sizeof(ctx));
    ParserContext_Init(&ctx, NULL, NULL, NULL);
    if (MATROSKA_Init(&ctx) != ERR_NONE)
    {
        ParserContext_Done(&ctx);
        return fail("MATROSKA_Init failed");
    }

    codec = (ebml_string *)EBML_ElementCreate((anynode *)&ctx, MATROSKA_getContextCodecID(), 0, PROFILE_MATROSKA_ANY);
    if (codec == NULL || codec->Buffer != NULL)
    {
        fprintf(stderr, "CodecID create failed\n");
        goto done;
    }

    bytes[0] = 0;
    memcpy(bytes + 1, k_from_stream, sizeof(k_from_stream) - 1);
    input = (stream *)NodeCreate((anynode *)&ctx, MEMSTREAM_CLASS);
    if (input == NULL || Node_Set(input, MEMSTREAM_DATA, bytes, sizeof(bytes)) != ERR_NONE)
    {
        fprintf(stderr, "memstream setup failed\n");
        goto done;
    }

    if (EBML_StringSetValue(codec, k_preset) != ERR_NONE || codec->Buffer == NULL || strcmp(codec->Buffer, k_preset) != 0)
    {
        fprintf(stderr, "preset StringSetValue failed\n");
        goto done;
    }

    place_string_payload(codec, (filepos_t)(sizeof(k_from_stream) - 1));
    result = EBML_ElementReadData((ebml_element *)codec, input, NULL, 0, SCOPE_ALL_DATA, 0);
    if (result != ERR_NONE || !codec->Base.bValueIsSet || codec->Buffer == NULL || strcmp(codec->Buffer, k_from_stream) != 0)
    {
        fprintf(stderr, "first ReadData failed (%d)\n", (int)result);
        goto done;
    }

    result = EBML_ElementReadData((ebml_element *)codec, input, NULL, 0, SCOPE_ALL_DATA, 0);
    if (result != ERR_NONE || !codec->Base.bValueIsSet || codec->Buffer == NULL || strcmp(codec->Buffer, k_from_stream) != 0)
    {
        fprintf(stderr, "second ReadData failed (%d)\n", (int)result);
        goto done;
    }

    if (EBML_StringSetValue(codec, k_preset) != ERR_NONE || codec->Buffer == NULL || strcmp(codec->Buffer, k_preset) != 0)
    {
        fprintf(stderr, "preset before truncated read failed\n");
        goto done;
    }

    /* Longer than the bytes after the dummy, so Stream_Read hits end of file. */
    place_string_payload(codec, 40);
    result = EBML_ElementReadData((ebml_element *)codec, input, NULL, 0, SCOPE_ALL_DATA, 0);
    if (result == ERR_NONE || codec->Base.bValueIsSet || codec->Buffer != NULL)
    {
        fprintf(stderr, "truncated ReadData kept a value (err %d)\n", (int)result);
        goto done;
    }

    rc = 0;
done:
    if (input)
        NodeDelete((node *)input);
    NodeDelete((node *)codec);
    ParserContext_Done(&ctx);
    return rc;
}
#endif

#if defined(EBML_STRING_TEST_WRAP_MALLOC)
static int run_oom(void)
{
    parsercontext ctx;
    ebml_string *lang;
    const char *kept;
    filepos_t kept_size;
    err_t err;
    int rc = 1;

    memset(&ctx, 0, sizeof(ctx));
    ParserContext_Init(&ctx, NULL, NULL, NULL);
    if (MATROSKA_Init(&ctx) != ERR_NONE)
    {
        ParserContext_Done(&ctx);
        return fail("MATROSKA_Init failed");
    }

    /* Language's default is "eng". Replace it, then fail the next store. */
    lang = (ebml_string *)EBML_ElementCreate((anynode *)&ctx, MATROSKA_getContextLanguage(), 1, PROFILE_MATROSKA_ANY);
    if (lang == NULL || !lang->Base.Context->HasDefault || !lang->Base.bValueIsSet || lang->Buffer == NULL || strcmp(lang->Buffer, "eng") != 0)
    {
        fprintf(stderr, "Language default setup failed\n");
        goto done;
    }
    if (!EBML_ElementIsDefaultValue((ebml_element *)lang))
    {
        fprintf(stderr, "default Language was not the default\n");
        goto done;
    }
    if (EBML_StringSetValue(lang, k_kept) != ERR_NONE || lang->Buffer == NULL || strcmp(lang->Buffer, k_kept) != 0 || EBML_ElementIsDefaultValue((ebml_element *)lang))
    {
        fprintf(stderr, "Language set to a non-default failed\n");
        goto done;
    }

    kept = lang->Buffer;
    kept_size = lang->Base.DataSize;
    g_fail_size = sizeof(k_next);
    g_fail_once = 1;
    g_failed = 0;
    err = EBML_StringSetValue(lang, k_next);
    if (err != ERR_OUT_OF_MEMORY || !g_failed)
    {
        fprintf(stderr, "expected out of memory from the string allocation (err %d, failed %d)\n", (int)err, g_failed);
        goto done;
    }
    if (lang->Buffer != kept || lang->Buffer == NULL || strcmp(lang->Buffer, k_kept) != 0 || lang->Base.DataSize != kept_size || !lang->Base.bValueIsSet)
    {
        fprintf(stderr, "failed StringSetValue changed the previous value\n");
        goto done;
    }
    if (EBML_ElementIsDefaultValue((ebml_element *)lang))
    {
        fprintf(stderr, "previous Language value was reported as the default\n");
        goto done;
    }
    if (EBML_StringSetValue(lang, "eng") != ERR_NONE || lang->Buffer == NULL || strcmp(lang->Buffer, "eng") != 0 || !EBML_ElementIsDefaultValue((ebml_element *)lang))
    {
        fprintf(stderr, "StringSetValue did not store a later value\n");
        goto done;
    }
    rc = 0;
done:
    NodeDelete((node *)lang);
    ParserContext_Done(&ctx);
    return rc;
}
#endif

#if defined(EBML_STRING_TEST_WRAP_MALLOC)
int main(int argc, char **argv)
{
    if (argc != 2 || strcmp(argv[1], "ebml_string_oom") != 0)
    {
        fprintf(stderr, "usage: ebml_string_oom_test ebml_string_oom\n");
        return 2;
    }
    return run_oom();
}
#else
int main(void)
{
    int rc = run();
    if (rc != 0)
        return rc;
    rc = run_null_buffer_guard();
    if (rc != 0)
        return rc;
    return run_reread();
}
#endif
