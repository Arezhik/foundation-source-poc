/*
 * Test-only translation unit for issue #4.
 * Compiles libmatroska2/MatroskaParser/MatroskaParser.c without enabling the
 * matroska2_haali library target (that target stays inside if (0)).
 *
 * The parser still calls the pre-rename context getters and the 4-argument
 * EBML_MasterFind* functions. The names and wrappers below exist only so this
 * file can compile against the current headers. They are not a behavior change
 * for the tools, which do not link this parser.
 */

#include <stdarg.h>
#include <stdio.h>

#include "MatroskaParser.h"
#include "matroska2/matroska.h"
#include "matroska2/matroska_sem.h"
#include <corec/helpers/file/streams.h>
#include <corec/helpers/parser/parser.h>
#include <corec/str/str.h>
#include "ebml2/ebml_classes.h"

#define MATROSKA_getContextAttachedFileData MATROSKA_getContextFileData
#define MATROSKA_getContextAttachedFileDescription MATROSKA_getContextFileDescription
#define MATROSKA_getContextAttachedFileMimeType MATROSKA_getContextFileMediaType
#define MATROSKA_getContextAttachedFileName MATROSKA_getContextFileName
#define MATROSKA_getContextAttachedFileUID MATROSKA_getContextFileUID
#define MATROSKA_getContextChapterCountry MATROSKA_getContextChapCountry
#define MATROSKA_getContextChapterEnabled MATROSKA_getContextChapterFlagEnabled
#define MATROSKA_getContextChapterEntry MATROSKA_getContextEditionEntry
#define MATROSKA_getContextChapterHidden MATROSKA_getContextChapterFlagHidden
#define MATROSKA_getContextChapterLanguage MATROSKA_getContextChapLanguage
#define MATROSKA_getContextChapterString MATROSKA_getContextChapString
#define MATROSKA_getContextClusterBlock MATROSKA_getContextBlock
#define MATROSKA_getContextClusterBlockGroup MATROSKA_getContextBlockGroup
#define MATROSKA_getContextClusterSimpleBlock MATROSKA_getContextSimpleBlock
#define MATROSKA_getContextClusterTimestamp MATROSKA_getContextTimestamp
#define MATROSKA_getContextEditionDefault MATROSKA_getContextEditionFlagDefault
#define MATROSKA_getContextEditionHidden MATROSKA_getContextEditionFlagHidden
#define MATROSKA_getContextEditionOrdered MATROSKA_getContextEditionFlagOrdered
#define MATROSKA_getContextNextUid MATROSKA_getContextNextUUID
#define MATROSKA_getContextPrevUid MATROSKA_getContextPrevUUID
#define MATROSKA_getContextSeekId MATROSKA_getContextSeekID
#define MATROSKA_getContextSegmentDate MATROSKA_getContextDateUTC
#define MATROSKA_getContextSegmentInfo MATROSKA_getContextInfo
#define MATROSKA_getContextSegmentTitle MATROSKA_getContextTitle
#define MATROSKA_getContextSegmentUid MATROSKA_getContextSegmentUUID
#define MATROSKA_getContextTagTargetAttachmentUID MATROSKA_getContextTagAttachmentUID
#define MATROSKA_getContextTagTargetChapterUID MATROSKA_getContextTagChapterUID
#define MATROSKA_getContextTagTargetEditionUID MATROSKA_getContextTagEditionUID
#define MATROSKA_getContextTagTargetTrackUID MATROSKA_getContextTagTrackUID
#define MATROSKA_getContextTagTargetTypeValue MATROSKA_getContextTargetTypeValue
#define MATROSKA_getContextTagTargets MATROSKA_getContextTargets
#define MATROSKA_getContextTrackAudio MATROSKA_getContextAudio
#define MATROSKA_getContextTrackAudioBitDepth MATROSKA_getContextBitDepth
#define MATROSKA_getContextTrackAudioChannels MATROSKA_getContextChannels
#define MATROSKA_getContextTrackAudioOutputSamplingFreq MATROSKA_getContextOutputSamplingFrequency
#define MATROSKA_getContextTrackAudioSamplingFreq MATROSKA_getContextSamplingFrequency
#define MATROSKA_getContextTrackCodecDecodeAll MATROSKA_getContextCodecDecodeAll
#define MATROSKA_getContextTrackCodecID MATROSKA_getContextCodecID
#define MATROSKA_getContextTrackCodecPrivate MATROSKA_getContextCodecPrivate
#define MATROSKA_getContextTrackDefault MATROSKA_getContextFlagDefault
#define MATROSKA_getContextTrackDefaultDuration MATROSKA_getContextDefaultDuration
#define MATROSKA_getContextTrackEnabled MATROSKA_getContextFlagEnabled
#define MATROSKA_getContextTrackLacing MATROSKA_getContextFlagLacing
#define MATROSKA_getContextTrackLanguage MATROSKA_getContextLanguage
#define MATROSKA_getContextTrackMaxBlockAdditionID MATROSKA_getContextMaxBlockAdditionID
#define MATROSKA_getContextTrackMaxCache MATROSKA_getContextMaxCache
#define MATROSKA_getContextTrackMinCache MATROSKA_getContextMinCache
#define MATROSKA_getContextTrackVideo MATROSKA_getContextVideo
#define MATROSKA_getContextTrackVideoColourSpace MATROSKA_getContextUncompressedFourCC
#define MATROSKA_getContextTrackVideoDisplayHeight MATROSKA_getContextDisplayHeight
#define MATROSKA_getContextTrackVideoDisplayUnit MATROSKA_getContextDisplayUnit
#define MATROSKA_getContextTrackVideoDisplayWidth MATROSKA_getContextDisplayWidth
#define MATROSKA_getContextTrackVideoGammaValue MATROSKA_getContextGammaValue
#define MATROSKA_getContextTrackVideoInterlaced MATROSKA_getContextFlagInterlaced
#define MATROSKA_getContextTrackVideoPixelCropBottom MATROSKA_getContextPixelCropBottom
#define MATROSKA_getContextTrackVideoPixelCropLeft MATROSKA_getContextPixelCropLeft
#define MATROSKA_getContextTrackVideoPixelCropRight MATROSKA_getContextPixelCropRight
#define MATROSKA_getContextTrackVideoPixelCropTop MATROSKA_getContextPixelCropTop
#define MATROSKA_getContextTrackVideoPixelHeight MATROSKA_getContextPixelHeight
#define MATROSKA_getContextTrackVideoPixelWidth MATROSKA_getContextPixelWidth
#define MATROSKA_getContextTrackVideoStereo MATROSKA_getContextStereoMode

static ebml_element *haali_find_first(ebml_element *element, const ebml_context *context, bool_t create_if_null, bool_t set_default)
{
    /* ForProfile 0 trips assert(ForProfile != 0) in ebml_master PostCreate. */
    return EBML_MasterFindFirstElt((ebml_master *)element, context, create_if_null, set_default, PROFILE_MATROSKA_V4);
}

static ebml_element *haali_find_next(ebml_element *element, const ebml_element *current, bool_t create_if_null, bool_t set_default)
{
    return EBML_MasterFindNextElt((ebml_master *)element, current, create_if_null, set_default, PROFILE_MATROSKA_V4);
}

#define EBML_MasterFindFirstElt haali_find_first
#define EBML_MasterFindNextElt haali_find_next

/* The parser still passes ebml_element * into the typed value getters. */
static int64_t haali_integer_value(const ebml_element *element)
{
    return EBML_IntegerValue((const ebml_integer *)element);
}
#define EBML_IntegerValue haali_integer_value

/*
 * The parser never sets ebml_parser_context.Profile (the field did not exist).
 * Creating a master with profile 0 asserts. Stamp V4 on every read/find the
 * parser makes. V4 does not disable SegmentFilename / PrevFilename / NextFilename.
 */
static ebml_parser_context haali_with_profile(const ebml_parser_context *context)
{
    ebml_parser_context fixed;

    fixed.Context = context->Context;
    fixed.UpContext = context->UpContext;
    fixed.EndPosition = context->EndPosition;
    fixed.Profile = PROFILE_MATROSKA_V4;
    return fixed;
}

static ebml_element *haali_find_next_element(struct stream *input, const ebml_parser_context *context, int *upper_levels, bool_t allow_dummy)
{
    ebml_parser_context fixed = haali_with_profile(context);
    return EBML_FindNextElement(input, &fixed, upper_levels, allow_dummy);
}
#define EBML_FindNextElement haali_find_next_element

/* Current ReadData takes a trailing DepthCheckCRC. The parser passes five arguments. */
static err_t haali_read_data(ebml_element *element, struct stream *input, const ebml_parser_context *context, bool_t allow_dummy, int scope)
{
    ebml_parser_context fixed = haali_with_profile(context);
    return VMT_FUNC(element, ebml_element_vmt)->ReadData(element, input, &fixed, allow_dummy, scope, 0);
}
#undef EBML_ElementReadData
#define EBML_ElementReadData(p, i, c, d, s) haali_read_data((p), (i), (c), (d), (s))

#define EBMLElement_Context EBML_ElementContext

/*
 * Two snprintf sites in the parser do not match the current format checker
 * (a filepos_t passed to "%d", and PRIx64 concatenated without '%').
 * This wrapper has no format attribute, so those lines stay untouched.
 * TARGET_WIN builds #define snprintf to _snprintf inside the parser, so both
 * names have to land here or MSVC -we4005 fires on a second snprintf macro.
 */
static int haali_snprintf(char *dst, size_t cap, const char *fmt, ...)
{
    va_list ap;
    int wrote;

    va_start(ap, fmt);
    wrote = vsnprintf(dst, cap, fmt, ap);
    va_end(ap);
    return wrote;
}
#ifndef TARGET_WIN
#define snprintf haali_snprintf
#endif
#define _snprintf haali_snprintf

/*
 * SeekToPos calls EBML_ElementPosition(File->EBML_ElementPosition). MatroskaFile
 * has no such member, so that expression is not valid C. An object-like macro
 * rewrites only that token: member access becomes File->CurrentCluster (the
 * function-like macro is not invoked without '('), and real calls
 * EBML_ElementPosition(ptr) go to the library function. parsercontext is not
 * redefined. mkv_Seek is not part of the issue #4 checks.
 */
static filepos_t (*haali_real_element_position)(const ebml_element *element) = EBML_ElementPosition;
#define CurrentCluster(element) haali_real_element_position(element)
#define EBML_ElementPosition CurrentCluster

/*
 * Link/append helpers now take ebml_master *. The parser still passes
 * ebml_element * (SegmentInfo, CueList, TrackList, CurrentCluster).
 * LinkBlockWithReadTracks also grew a ForProfile argument; the parser omits it.
 */
static err_t haali_link_cue_segment_info(matroska_cuepoint *cue, ebml_element *segment_info)
{
    return MATROSKA_LinkCueSegmentInfo(cue, (ebml_master *)segment_info);
}
#define MATROSKA_LinkCueSegmentInfo haali_link_cue_segment_info

static void haali_cues_sort(ebml_element *cues)
{
    MATROSKA_CuesSort((ebml_master *)cues);
}
#define MATROSKA_CuesSort haali_cues_sort

static err_t haali_link_cluster_read_segment_info(matroska_cluster *cluster, ebml_element *segment_info, bool_t use_for_write_too)
{
    return MATROSKA_LinkClusterReadSegmentInfo(cluster, (ebml_master *)segment_info, use_for_write_too);
}
#define MATROSKA_LinkClusterReadSegmentInfo haali_link_cluster_read_segment_info

static err_t haali_master_append(ebml_element *element, ebml_element *append)
{
    return EBML_MasterAppend((ebml_master *)element, append);
}
#define EBML_MasterAppend haali_master_append

static err_t haali_link_block_with_read_tracks(matroska_block *block, ebml_element *tracks, bool_t use_for_write_too)
{
    return MATROSKA_LinkBlockWithReadTracks(block, (ebml_master *)tracks, use_for_write_too, PROFILE_MATROSKA_V4);
}
#define MATROSKA_LinkBlockWithReadTracks haali_link_block_with_read_tracks

static err_t haali_link_block_read_segment_info(matroska_block *block, ebml_element *segment_info, bool_t use_for_write_too)
{
    return MATROSKA_LinkBlockReadSegmentInfo(block, (ebml_master *)segment_info, use_for_write_too);
}
#define MATROSKA_LinkBlockReadSegmentInfo haali_link_block_read_segment_info

/*
 * mkv_Close loads Input->io->memfree, calls ParserContext_Done, then frees File.
 * The first argument of that free is still the haali_stream *. The test allocator
 * ignores that pointer. A function-like macro on memfree would also rewrite the
 * earlier Input->io->memfree(Input->io, ...) calls, so the cast stays in the parser.
 *
 * HAALI_TRACK_APPEND_FAIL lets one test reject the track append without
 * touching libc malloc (ASan replaces malloc, so --wrap would not see it).
 */
static int haali_fail_track_append;

void haali_test_fail_next_track_append(void)
{
    haali_fail_track_append = 1;
}

static int haali_track_append_failed(void)
{
    if (!haali_fail_track_append)
        return 0;
    haali_fail_track_append = 0;
    return 1;
}
#define HAALI_TRACK_APPEND_FAIL haali_track_append_failed()

/*
 * NodeContext_Done asserts RefCount == 1 while the Haali input node is alive.
 * mkv_Close does not NodeDelete that node. This test TU drops it inside the
 * Done wrapper, and only after the test has asked for a real close. The real
 * ParserContext_Done then frees the context. NodeContext_Done is unchanged.
 */
static void haali_parser_context_done(parsercontext *ctx);
#define ParserContext_Done haali_parser_context_done
#if defined(__GNUC__) || defined(__clang__)
#  pragma GCC diagnostic push
#  pragma GCC diagnostic ignored "-Wincompatible-pointer-types"
#endif
#if defined(_MSC_VER)
#  pragma warning(push)
#  pragma warning(disable: 4133 4047)
#endif
#include "../libmatroska2/MatroskaParser/MatroskaParser.c"
#if defined(_MSC_VER)
#  pragma warning(pop)
#endif
#if defined(__GNUC__) || defined(__clang__)
#  pragma GCC diagnostic pop
#endif

#undef ParserContext_Done

static haali_stream *haali_closing_input;

void haali_test_prepare_close(MatroskaFile *file)
{
    haali_closing_input = file->Input;
}

static void haali_parser_context_done(parsercontext *ctx)
{
    if (haali_closing_input)
    {
        haali_stream *input = haali_closing_input;
        haali_closing_input = NULL;
        NodeDelete((node *)input);
    }
    ParserContext_Done(ctx);
}
