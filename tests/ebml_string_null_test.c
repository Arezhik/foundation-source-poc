/*
 * Issue #51. UpdateDataSize used to call strlen on a null string buffer.
 * An unset mandatory CodecID must size as 0 and survive Copy. An unset
 * Language still has a default, so a size update with bWithDefault 0 omits it.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "matroska2/matroska.h"
#include "ebml2/ebml_classes.h"
#include <corec/helpers/parser/parser.h>

static int fail(const char *msg)
{
    fprintf(stderr, "%s\n", msg);
    return 1;
}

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

int main(void)
{
    return run();
}
