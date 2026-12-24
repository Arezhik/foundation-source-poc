/*
 * Driver for issue #4 and issue #10. Builds a tiny Matroska file in memory,
 * opens it with mkv_Open, and checks copied strings.
 *
 *   prevnext_longer  SegmentFilename "a.mkv", Prev and Next 64 chars each
 *   prevnext_only    Prev and Next set, no SegmentFilename
 *   no_link_names    no filename elements
 *   prevnext_oom     PrevFilename allocation returns NULL; strcpy must not run
 *   strings_ok       title, apps, codec, attachment, chapter, and tag strings
 *   oom_*            one of those allocations returns NULL; strcpy must not run
 *   trackuid_tagdefault  TrackUID, AspectRatioType, TagDefault, and 0x44B4
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "MatroskaParser.h"

void haali_test_fail_next_track_append(void);
void haali_test_prepare_close(MatroskaFile *file);

enum { k_name_len = 64 };

static const uint8_t k_id_ebml[] = {0x1A, 0x45, 0xDF, 0xA3};
static const uint8_t k_id_ebml_version[] = {0x42, 0x86};
static const uint8_t k_id_ebml_read_version[] = {0x42, 0xF7};
static const uint8_t k_id_ebml_max_id[] = {0x42, 0xF2};
static const uint8_t k_id_ebml_max_size[] = {0x42, 0xF3};
static const uint8_t k_id_doctype[] = {0x42, 0x82};
static const uint8_t k_id_doctype_version[] = {0x42, 0x87};
static const uint8_t k_id_doctype_read_version[] = {0x42, 0x85};
static const uint8_t k_id_segment[] = {0x18, 0x53, 0x80, 0x67};
static const uint8_t k_id_info[] = {0x15, 0x49, 0xA9, 0x66};
static const uint8_t k_id_timestamp_scale[] = {0x2A, 0xD7, 0xB1};
static const uint8_t k_id_segment_filename[] = {0x73, 0x84};
static const uint8_t k_id_prev_filename[] = {0x3C, 0x83, 0xAB};
static const uint8_t k_id_next_filename[] = {0x3E, 0x83, 0xBB};
static const uint8_t k_id_title[] = {0x7B, 0xA9};
static const uint8_t k_id_muxing_app[] = {0x4D, 0x80};
static const uint8_t k_id_writing_app[] = {0x57, 0x41};
static const uint8_t k_id_tracks[] = {0x16, 0x54, 0xAE, 0x6B};
static const uint8_t k_id_track_entry[] = {0xAE};
static const uint8_t k_id_track_number[] = {0xD7};
static const uint8_t k_id_track_type[] = {0x83};
static const uint8_t k_id_codec_id[] = {0x86};
static const uint8_t k_id_codec_private[] = {0x63, 0xA2};
static const uint8_t k_id_attachments[] = {0x19, 0x41, 0xA4, 0x69};
static const uint8_t k_id_attached_file[] = {0x61, 0xA7};
static const uint8_t k_id_file_name[] = {0x46, 0x6E};
static const uint8_t k_id_file_mime[] = {0x46, 0x60};
static const uint8_t k_id_file_desc[] = {0x46, 0x7E};
static const uint8_t k_id_file_data[] = {0x46, 0x5C};
static const uint8_t k_id_chapters[] = {0x10, 0x43, 0xA7, 0x70};
static const uint8_t k_id_edition[] = {0x45, 0xB9};
static const uint8_t k_id_chapter_atom[] = {0xB6};
static const uint8_t k_id_chapter_time[] = {0x91};
static const uint8_t k_id_chapter_display[] = {0x80};
static const uint8_t k_id_chapter_string[] = {0x85};
static const uint8_t k_id_tags[] = {0x12, 0x54, 0xC3, 0x67};
static const uint8_t k_id_tag[] = {0x73, 0x73};
static const uint8_t k_id_simple_tag[] = {0x67, 0xC8};
static const uint8_t k_id_tag_name[] = {0x45, 0xA3};
static const uint8_t k_id_tag_string[] = {0x44, 0x87};
static const uint8_t k_id_track_uid[] = {0x73, 0xC5};
static const uint8_t k_id_video[] = {0xE0};
static const uint8_t k_id_aspect_ratio_type[] = {0x54, 0xB3};
static const uint8_t k_id_tag_default[] = {0x44, 0x84};
static const uint8_t k_id_tag_default_bogus[] = {0x44, 0xB4};

/* Non-zero, and not equal to the track number, so a stored UID is visible. */
static const uint64_t k_track_uid = 0x0A11C0DEull;

/* Distinct lengths so one fail_alloc_size hits one memalloc (size is strlen+1). */
static const char k_filename_short[] = "f";             /* alloc 2 */
static const char k_title[] = "Title";                  /* alloc 6 */
static const char k_muxing[] = "MuxingApp";             /* alloc 10 */
static const char k_writing[] = "WritingApp!";          /* alloc 12 */
static const char k_codec[] = "V_TEST";                 /* alloc 7 */
static const uint8_t k_private[] = {0x11, 0x22, 0x33, 0x44}; /* alloc 4 */
static const char k_attach_name[] = "cover";            /* alloc 6 */
static const char k_attach_mime[] = "text/plain";       /* alloc 11 */
static const char k_attach_desc[] = "a cover image";    /* alloc 14 */
static const uint8_t k_attach_bytes[] = {0x01, 0x02, 0x03};
static const char k_chapter[] = "Chapter One";          /* alloc 12 */
static const char k_tag_name[] = "ARTIST";              /* alloc 7 */
static const char k_tag_value[] = "Someone";            /* alloc 8 */

typedef struct buf_tag
{
    uint8_t *data;
    size_t len;
    size_t cap;
} buf_t;

typedef struct mem_file_tag
{
    InputStream io;
    const uint8_t *data;
    size_t size;
    size_t pos;
    size_t fail_alloc_size;
} mem_file;

static void buf_init(buf_t *buf)
{
    buf->data = NULL;
    buf->len = 0;
    buf->cap = 0;
}

static void buf_free(buf_t *buf)
{
    free(buf->data);
    buf->data = NULL;
    buf->len = 0;
    buf->cap = 0;
}

static int buf_append(buf_t *buf, const uint8_t *data, size_t len)
{
    size_t need;
    size_t cap;
    uint8_t *next;

    if (len == 0)
        return 0;
    if (data == NULL)
        return -1;
    if (buf->len > SIZE_MAX - len)
        return -1;
    need = buf->len + len;
    if (need > buf->cap)
    {
        cap = buf->cap == 0 ? 256u : buf->cap;
        while (cap < need)
        {
            if (cap > SIZE_MAX / 2u)
                return -1;
            cap *= 2u;
        }
        next = (uint8_t *)realloc(buf->data, cap);
        if (next == NULL)
            return -1;
        buf->data = next;
        buf->cap = cap;
    }
    memcpy(buf->data + buf->len, data, len);
    buf->len += len;
    return 0;
}

static int write_size(buf_t *dst, uint64_t size)
{
    int width = 1;
    uint64_t limit = 126ull;
    uint8_t bytes[8];
    uint64_t rest;
    int i;

    while (size > limit)
    {
        if (width >= 8)
            return -1;
        width++;
        limit = (1ull << (7 * width)) - 2ull;
    }
    rest = size;
    for (i = width - 1; i >= 0; i--)
    {
        bytes[i] = (uint8_t)(rest & 0xFFu);
        rest >>= 8;
    }
    bytes[0] = (uint8_t)(bytes[0] | (uint8_t)(1u << (8 - width)));
    return buf_append(dst, bytes, (size_t)width);
}

static int write_element(buf_t *dst, const uint8_t *id, size_t id_len, const uint8_t *payload, size_t payload_len)
{
    if (buf_append(dst, id, id_len) != 0)
        return -1;
    if (write_size(dst, (uint64_t)payload_len) != 0)
        return -1;
    if (payload_len == 0)
        return 0;
    return buf_append(dst, payload, payload_len);
}

static int write_master(buf_t *dst, const uint8_t *id, size_t id_len, const buf_t *payload)
{
    const uint8_t *data = payload->data;
    if (payload->len == 0)
        data = (const uint8_t *)"";
    return write_element(dst, id, id_len, data, payload->len);
}

static int write_uint(buf_t *dst, const uint8_t *id, size_t id_len, uint64_t value)
{
    uint8_t bytes[8];
    int width = 1;
    uint64_t probe = value;
    int i;

    if (value > 0)
    {
        width = 0;
        while (probe > 0)
        {
            width++;
            probe >>= 8;
        }
    }
    probe = value;
    for (i = width - 1; i >= 0; i--)
    {
        bytes[i] = (uint8_t)(probe & 0xFFu);
        probe >>= 8;
    }
    return write_element(dst, id, id_len, bytes, (size_t)width);
}

static int write_string(buf_t *dst, const uint8_t *id, size_t id_len, const char *text)
{
    size_t len = strlen(text);
    return write_element(dst, id, id_len, (const uint8_t *)text, len);
}

static int build_ebml_head(buf_t *dst)
{
    buf_t body;
    int rc = -1;

    buf_init(&body);
    if (write_uint(&body, k_id_ebml_version, sizeof(k_id_ebml_version), 1) != 0)
        goto done;
    if (write_uint(&body, k_id_ebml_read_version, sizeof(k_id_ebml_read_version), 1) != 0)
        goto done;
    if (write_uint(&body, k_id_ebml_max_id, sizeof(k_id_ebml_max_id), 4) != 0)
        goto done;
    if (write_uint(&body, k_id_ebml_max_size, sizeof(k_id_ebml_max_size), 8) != 0)
        goto done;
    if (write_string(&body, k_id_doctype, sizeof(k_id_doctype), "matroska") != 0)
        goto done;
    if (write_uint(&body, k_id_doctype_version, sizeof(k_id_doctype_version), 4) != 0)
        goto done;
    if (write_uint(&body, k_id_doctype_read_version, sizeof(k_id_doctype_read_version), 2) != 0)
        goto done;
    rc = write_master(dst, k_id_ebml, sizeof(k_id_ebml), &body);
done:
    buf_free(&body);
    return rc;
}

static int build_info(buf_t *dst, const char *filename, const char *prev, const char *next)
{
    buf_t body;
    int rc = -1;

    buf_init(&body);
    if (write_uint(&body, k_id_timestamp_scale, sizeof(k_id_timestamp_scale), 1000000) != 0)
        goto done;
    if (filename != NULL && write_string(&body, k_id_segment_filename, sizeof(k_id_segment_filename), filename) != 0)
        goto done;
    if (prev != NULL && write_string(&body, k_id_prev_filename, sizeof(k_id_prev_filename), prev) != 0)
        goto done;
    if (next != NULL && write_string(&body, k_id_next_filename, sizeof(k_id_next_filename), next) != 0)
        goto done;
    rc = write_master(dst, k_id_info, sizeof(k_id_info), &body);
done:
    buf_free(&body);
    return rc;
}

static int build_file(buf_t *out, const char *filename, const char *prev, const char *next)
{
    buf_t segment;
    buf_t info;
    int rc = -1;

    buf_init(&segment);
    buf_init(&info);
    if (build_ebml_head(out) != 0)
        goto done;
    if (build_info(&info, filename, prev, next) != 0)
        goto done;
    if (info.data != NULL && buf_append(&segment, info.data, info.len) != 0)
        goto done;
    rc = write_master(out, k_id_segment, sizeof(k_id_segment), &segment);
done:
    buf_free(&segment);
    buf_free(&info);
    return rc;
}

static int build_info_strings(buf_t *dst, const char *filename, const char *title, const char *muxing, const char *writing)
{
    buf_t body;
    int rc = -1;

    buf_init(&body);
    if (write_uint(&body, k_id_timestamp_scale, sizeof(k_id_timestamp_scale), 1000000) != 0)
        goto done;
    if (filename != NULL && write_string(&body, k_id_segment_filename, sizeof(k_id_segment_filename), filename) != 0)
        goto done;
    if (title != NULL && write_string(&body, k_id_title, sizeof(k_id_title), title) != 0)
        goto done;
    if (muxing != NULL && write_string(&body, k_id_muxing_app, sizeof(k_id_muxing_app), muxing) != 0)
        goto done;
    if (writing != NULL && write_string(&body, k_id_writing_app, sizeof(k_id_writing_app), writing) != 0)
        goto done;
    rc = write_master(dst, k_id_info, sizeof(k_id_info), &body);
done:
    buf_free(&body);
    return rc;
}

static int build_track(buf_t *dst, const char *codec, const uint8_t *priv, size_t priv_len)
{
    buf_t entry;
    buf_t tracks;
    int rc = -1;

    buf_init(&entry);
    buf_init(&tracks);
    if (write_uint(&entry, k_id_track_number, sizeof(k_id_track_number), 1) != 0)
        goto done;
    if (write_uint(&entry, k_id_track_type, sizeof(k_id_track_type), 1) != 0)
        goto done;
    if (codec != NULL && write_string(&entry, k_id_codec_id, sizeof(k_id_codec_id), codec) != 0)
        goto done;
    if (priv != NULL && write_element(&entry, k_id_codec_private, sizeof(k_id_codec_private), priv, priv_len) != 0)
        goto done;
    if (write_master(&tracks, k_id_track_entry, sizeof(k_id_track_entry), &entry) != 0)
        goto done;
    rc = write_master(dst, k_id_tracks, sizeof(k_id_tracks), &tracks);
done:
    buf_free(&entry);
    buf_free(&tracks);
    return rc;
}

static int build_attachment(buf_t *dst, const char *name, const char *mime, const char *desc)
{
    buf_t file;
    buf_t files;
    int rc = -1;

    buf_init(&file);
    buf_init(&files);
    if (name != NULL && write_string(&file, k_id_file_name, sizeof(k_id_file_name), name) != 0)
        goto done;
    if (mime != NULL && write_string(&file, k_id_file_mime, sizeof(k_id_file_mime), mime) != 0)
        goto done;
    if (desc != NULL && write_string(&file, k_id_file_desc, sizeof(k_id_file_desc), desc) != 0)
        goto done;
    if (write_element(&file, k_id_file_data, sizeof(k_id_file_data), k_attach_bytes, sizeof(k_attach_bytes)) != 0)
        goto done;
    if (write_master(&files, k_id_attached_file, sizeof(k_id_attached_file), &file) != 0)
        goto done;
    rc = write_master(dst, k_id_attachments, sizeof(k_id_attachments), &files);
done:
    buf_free(&file);
    buf_free(&files);
    return rc;
}

static int build_chapter(buf_t *dst, const char *text)
{
    buf_t display;
    buf_t atom;
    buf_t edition;
    buf_t chapters;
    int rc = -1;

    buf_init(&display);
    buf_init(&atom);
    buf_init(&edition);
    buf_init(&chapters);
    if (write_string(&display, k_id_chapter_string, sizeof(k_id_chapter_string), text) != 0)
        goto done;
    if (write_master(&atom, k_id_chapter_display, sizeof(k_id_chapter_display), &display) != 0)
        goto done;
    if (write_uint(&atom, k_id_chapter_time, sizeof(k_id_chapter_time), 0) != 0)
        goto done;
    if (write_master(&edition, k_id_chapter_atom, sizeof(k_id_chapter_atom), &atom) != 0)
        goto done;
    if (write_master(&chapters, k_id_edition, sizeof(k_id_edition), &edition) != 0)
        goto done;
    rc = write_master(dst, k_id_chapters, sizeof(k_id_chapters), &chapters);
done:
    buf_free(&display);
    buf_free(&atom);
    buf_free(&edition);
    buf_free(&chapters);
    return rc;
}

static int build_tag(buf_t *dst, const char *name, const char *value)
{
    buf_t simple;
    buf_t tag;
    buf_t tags;
    int rc = -1;

    buf_init(&simple);
    buf_init(&tag);
    buf_init(&tags);
    if (name != NULL && write_string(&simple, k_id_tag_name, sizeof(k_id_tag_name), name) != 0)
        goto done;
    if (value != NULL && write_string(&simple, k_id_tag_string, sizeof(k_id_tag_string), value) != 0)
        goto done;
    if (write_master(&tag, k_id_simple_tag, sizeof(k_id_simple_tag), &simple) != 0)
        goto done;
    if (write_master(&tags, k_id_tag, sizeof(k_id_tag), &tag) != 0)
        goto done;
    rc = write_master(dst, k_id_tags, sizeof(k_id_tags), &tags);
done:
    buf_free(&simple);
    buf_free(&tag);
    buf_free(&tags);
    return rc;
}

static int wrap_segment(buf_t *out, const buf_t *body)
{
    if (build_ebml_head(out) != 0)
        return -1;
    return write_master(out, k_id_segment, sizeof(k_id_segment), body);
}

static int io_read(InputStream *cc, filepos_t pos, void *buffer, size_t count)
{
    (void)cc;
    (void)pos;
    (void)buffer;
    (void)count;
    return 0;
}

static filepos_t io_scan(InputStream *cc, filepos_t start, unsigned signature)
{
    (void)cc;
    (void)start;
    (void)signature;
    return 0;
}

static size_t io_getcachesize(InputStream *cc)
{
    (void)cc;
    return 0;
}

static const char *io_geterror(InputStream *cc)
{
    (void)cc;
    return "";
}

static int io_progress(InputStream *cc, filepos_t cur, filepos_t max)
{
    (void)cc;
    (void)cur;
    (void)max;
    return 0;
}

static int io_ioreadch(InputStream *inf)
{
    (void)inf;
    return -1;
}

static int io_ioread(InputStream *inf, void *buffer, int count)
{
    mem_file *file = (mem_file *)inf;
    size_t avail;
    size_t take;

    if (count <= 0 || file->pos >= file->size)
        return 0;
    avail = file->size - file->pos;
    take = (size_t)count;
    if (take > avail)
        take = avail;
    memcpy(buffer, file->data + file->pos, take);
    file->pos += take;
    return (int)take;
}

static void io_ioseek(InputStream *inf, longlong where, int how)
{
    mem_file *file = (mem_file *)inf;
    int64_t next;

    if (how == SEEK_CUR)
        next = (int64_t)file->pos + (int64_t)where;
    else if (how == SEEK_END)
        next = (int64_t)file->size + (int64_t)where;
    else
        next = (int64_t)where;
    if (next < 0)
        next = 0;
    file->pos = (size_t)next;
}

static filepos_t io_iotell(InputStream *inf)
{
    mem_file *file = (mem_file *)inf;
    return (filepos_t)file->pos;
}

static filepos_t io_getfilesize(InputStream *inf)
{
    mem_file *file = (mem_file *)inf;
    return (filepos_t)file->size;
}

static void *io_makeref(InputStream *inf, int count)
{
    (void)inf;
    (void)count;
    return NULL;
}

static void io_releaseref(InputStream *inf, void *ref)
{
    (void)inf;
    (void)ref;
}

static void *io_memalloc(InputStream *cc, size_t size)
{
    mem_file *file = (mem_file *)cc;
    if (size == 0)
        size = 1;
    if (file->fail_alloc_size != 0 && size == file->fail_alloc_size)
        return NULL;
    return malloc(size);
}

static void *io_memrealloc(InputStream *cc, void *mem, size_t newsize)
{
    mem_file *file = (mem_file *)cc;
    if (newsize == 0)
        newsize = 1;
    if (file->fail_alloc_size != 0 && newsize == file->fail_alloc_size)
        return NULL;
    return realloc(mem, newsize);
}

static void io_memfree(InputStream *cc, void *mem)
{
    (void)cc;
    free(mem);
}

static void io_init(mem_file *file, const uint8_t *data, size_t size, size_t fail_alloc_size)
{
    memset(file, 0, sizeof(*file));
    file->data = data;
    file->size = size;
    file->pos = 0;
    file->fail_alloc_size = fail_alloc_size;
    file->io.read = io_read;
    file->io.scan = io_scan;
    file->io.getcachesize = io_getcachesize;
    file->io.getfilesize = io_getfilesize;
    file->io.geterror = io_geterror;
    file->io.progress = io_progress;
    file->io.ioreadch = io_ioreadch;
    file->io.ioread = io_ioread;
    file->io.ioseek = io_ioseek;
    file->io.iotell = io_iotell;
    file->io.makeref = io_makeref;
    file->io.releaseref = io_releaseref;
    file->io.memalloc = io_memalloc;
    file->io.memrealloc = io_memrealloc;
    file->io.memfree = io_memfree;
}

static int expect_str(const char *field, const char *got, const char *want)
{
    if (want == NULL && got == NULL)
        return 0;
    if (want == NULL)
    {
        fprintf(stderr, "%s: expected NULL, got \"%s\"\n", field, got);
        return 1;
    }
    if (got == NULL)
    {
        fprintf(stderr, "%s: expected \"%s\", got NULL\n", field, want);
        return 1;
    }
    if (strcmp(got, want) != 0)
    {
        fprintf(stderr, "%s: expected \"%s\", got \"%s\"\n", field, want, got);
        return 1;
    }
    return 0;
}

static int expect_distinct(const char *left_name, const char *left, const char *right_name, const char *right)
{
    if (left != NULL && right != NULL && left == right)
    {
        fprintf(stderr, "%s and %s are the same pointer\n", left_name, right_name);
        return 1;
    }
    return 0;
}

static void fill_repeat(char *dst, size_t len, char ch)
{
    memset(dst, ch, len);
    dst[len] = '\0';
}

static int run_case(const char *filename, const char *prev, const char *next, size_t fail_alloc_size, int oom)
{
    buf_t file;
    mem_file io;
    MatroskaFile *mkv = NULL;
    SegmentInfo *info;
    char err_msg[512];
    int rc = 1;

    buf_init(&file);
    if (build_file(&file, filename, prev, next) != 0 || file.data == NULL)
    {
        fprintf(stderr, "failed to build the sample\n");
        buf_free(&file);
        return 1;
    }

    io_init(&io, file.data, file.len, fail_alloc_size);
    memset(err_msg, 0, sizeof(err_msg));
    mkv = mkv_Open(&io.io, err_msg, sizeof(err_msg));
    if (mkv == NULL)
    {
        fprintf(stderr, "mkv_Open failed: %s\n", err_msg);
        buf_free(&file);
        return 1;
    }

    info = mkv_GetFileInfo(mkv);
    if (info == NULL)
    {
        fprintf(stderr, "mkv_GetFileInfo returned NULL\n");
        buf_free(&file);
        return 1;
    }

    if (oom)
    {
        if (strstr(err_msg, "Out of memory") == NULL)
        {
            fprintf(stderr, "oom: err_msg is \"%s\"\n", err_msg);
            goto close;
        }
        if (info->PrevFilename != NULL)
        {
            fprintf(stderr, "oom: PrevFilename is \"%s\"\n", info->PrevFilename);
            goto close;
        }
        if (info->NextFilename != NULL)
        {
            fprintf(stderr, "oom: NextFilename is \"%s\"\n", info->NextFilename);
            goto close;
        }
    }

    if (expect_str("Filename", info->Filename, filename) != 0)
        goto close;
    if (expect_str("PrevFilename", info->PrevFilename, oom ? NULL : prev) != 0)
        goto close;
    if (expect_str("NextFilename", info->NextFilename, oom ? NULL : next) != 0)
        goto close;
    if (expect_distinct("Filename", info->Filename, "PrevFilename", info->PrevFilename) != 0)
        goto close;
    if (expect_distinct("Filename", info->Filename, "NextFilename", info->NextFilename) != 0)
        goto close;
    if (expect_distinct("PrevFilename", info->PrevFilename, "NextFilename", info->NextFilename) != 0)
        goto close;
    rc = 0;
close:
    /*
     * mkv_Close is skipped. The disabled parser NodeCreate()s its Input
     * stream and never NodeDelete()s it, so ParserContext_Done aborts in
     * NodeContext_Done. Process exit releases that memory.
     */
    buf_free(&file);
    fflush(stdout);
    fflush(stderr);
    _Exit(rc);
}

static int open_sample(buf_t *file, size_t fail_alloc_size, mem_file *io, MatroskaFile **mkv, char *err_msg, size_t err_len)
{
    if (file->data == NULL)
    {
        fprintf(stderr, "failed to build the sample\n");
        return 1;
    }
    io_init(io, file->data, file->len, fail_alloc_size);
    memset(err_msg, 0, err_len);
    *mkv = mkv_Open(&io->io, err_msg, err_len);
    if (*mkv == NULL)
    {
        fprintf(stderr, "mkv_Open failed: %s\n", err_msg);
        return 1;
    }
    return 0;
}

static void finish_case(buf_t *file, int rc)
{
    /*
     * mkv_Close is skipped. The disabled parser NodeCreate()s its Input
     * stream and never NodeDelete()s it, so ParserContext_Done aborts in
     * NodeContext_Done. Process exit releases that memory.
     */
    buf_free(file);
    fflush(stdout);
    fflush(stderr);
    _Exit(rc);
}

static int expect_oom_msg(const char *err_msg)
{
    if (strstr(err_msg, "Out of memory") == NULL)
    {
        fprintf(stderr, "oom: err_msg is \"%s\"\n", err_msg);
        return 1;
    }
    return 0;
}

static int run_segment_strings(size_t fail_alloc_size)
{
    buf_t body;
    buf_t file;
    mem_file io;
    MatroskaFile *mkv = NULL;
    SegmentInfo *info;
    char err_msg[512];
    const char *filename = k_filename_short;
    const char *title = k_title;
    const char *muxing = k_muxing;
    const char *writing = k_writing;
    int rc = 1;

    buf_init(&body);
    buf_init(&file);
    if (build_info_strings(&body, filename, title, muxing, writing) != 0 || wrap_segment(&file, &body) != 0)
        goto close;
    if (open_sample(&file, fail_alloc_size, &io, &mkv, err_msg, sizeof(err_msg)) != 0)
    {
        buf_free(&body);
        buf_free(&file);
        return 1;
    }
    info = mkv_GetFileInfo(mkv);
    if (info == NULL)
    {
        fprintf(stderr, "mkv_GetFileInfo returned NULL\n");
        goto close;
    }
    if (fail_alloc_size != 0 && expect_oom_msg(err_msg) != 0)
        goto close;
    if (fail_alloc_size == strlen(k_filename_short) + 1u)
    {
        filename = NULL;
        title = NULL;
        muxing = NULL;
        writing = NULL;
    }
    else if (fail_alloc_size == strlen(k_title) + 1u)
    {
        title = NULL;
        muxing = NULL;
        writing = NULL;
    }
    else if (fail_alloc_size == strlen(k_muxing) + 1u)
    {
        muxing = NULL;
        writing = NULL;
    }
    else if (fail_alloc_size == strlen(k_writing) + 1u)
        writing = NULL;
    if (expect_str("Filename", info->Filename, filename) != 0)
        goto close;
    if (expect_str("Title", info->Title, title) != 0)
        goto close;
    if (expect_str("MuxingApp", info->MuxingApp, muxing) != 0)
        goto close;
    if (expect_str("WritingApp", info->WritingApp, writing) != 0)
        goto close;
    rc = 0;
close:
    buf_free(&body);
    finish_case(&file, rc);
    return rc;
}

static int run_track(size_t fail_alloc_size, int expect_track)
{
    buf_t body;
    buf_t file;
    mem_file io;
    MatroskaFile *mkv = NULL;
    TrackInfo *track;
    char err_msg[512];
    int rc = 1;

    buf_init(&body);
    buf_init(&file);
    if (build_info_strings(&body, NULL, NULL, NULL, NULL) != 0)
        goto close;
    if (build_track(&body, k_codec, k_private, sizeof(k_private)) != 0 || wrap_segment(&file, &body) != 0)
        goto close;
    if (open_sample(&file, fail_alloc_size, &io, &mkv, err_msg, sizeof(err_msg)) != 0)
    {
        buf_free(&body);
        buf_free(&file);
        return 1;
    }
    if (fail_alloc_size != 0 && expect_oom_msg(err_msg) != 0)
        goto close;
    if (mkv_GetNumTracks(mkv) != (expect_track ? 1u : 0u))
    {
        fprintf(stderr, "tracks: got %u\n", (unsigned)mkv_GetNumTracks(mkv));
        goto close;
    }
    if (!expect_track)
    {
        rc = 0;
        goto close;
    }
    track = mkv_GetTrackInfo(mkv, 0);
    if (track == NULL)
    {
        fprintf(stderr, "mkv_GetTrackInfo returned NULL\n");
        goto close;
    }
    if (expect_str("CodecID", track->CodecID, k_codec) != 0)
        goto close;
    if (track->CodecPrivate == NULL || track->CodecPrivateSize != sizeof(k_private) ||
        memcmp(track->CodecPrivate, k_private, sizeof(k_private)) != 0)
    {
        fprintf(stderr, "CodecPrivate mismatch\n");
        goto close;
    }
    rc = 0;
close:
    buf_free(&body);
    finish_case(&file, rc);
    return rc;
}

static int run_attachment(size_t fail_alloc_size)
{
    buf_t body;
    buf_t file;
    mem_file io;
    MatroskaFile *mkv = NULL;
    Attachment *attachments = NULL;
    unsigned count = 0;
    char err_msg[512];
    const char *name = k_attach_name;
    const char *mime = k_attach_mime;
    const char *desc = k_attach_desc;
    int rc = 1;

    buf_init(&body);
    buf_init(&file);
    if (build_info_strings(&body, NULL, NULL, NULL, NULL) != 0)
        goto close;
    if (build_attachment(&body, name, mime, desc) != 0 || wrap_segment(&file, &body) != 0)
        goto close;
    if (open_sample(&file, fail_alloc_size, &io, &mkv, err_msg, sizeof(err_msg)) != 0)
    {
        buf_free(&body);
        buf_free(&file);
        return 1;
    }
    if (fail_alloc_size != 0 && expect_oom_msg(err_msg) != 0)
        goto close;
    mkv_GetAttachments(mkv, &attachments, &count);
    if (count != 1 || attachments == NULL)
    {
        fprintf(stderr, "attachments: got %u\n", count);
        goto close;
    }
    if (fail_alloc_size == strlen(name) + 1u)
    {
        name = NULL;
        mime = NULL;
        desc = NULL;
    }
    else if (fail_alloc_size == strlen(mime) + 1u)
    {
        mime = NULL;
        desc = NULL;
    }
    else if (fail_alloc_size == strlen(desc) + 1u)
        desc = NULL;
    if (expect_str("Name", attachments[0].Name, name) != 0)
        goto close;
    if (expect_str("MimeType", attachments[0].MimeType, mime) != 0)
        goto close;
    if (expect_str("Description", attachments[0].Description, desc) != 0)
        goto close;
    rc = 0;
close:
    buf_free(&body);
    finish_case(&file, rc);
    return rc;
}

static int run_chapter(size_t fail_alloc_size)
{
    buf_t body;
    buf_t file;
    mem_file io;
    MatroskaFile *mkv = NULL;
    Chapter *chapters = NULL;
    unsigned count = 0;
    char err_msg[512];
    int rc = 1;

    buf_init(&body);
    buf_init(&file);
    if (build_info_strings(&body, NULL, NULL, NULL, NULL) != 0)
        goto close;
    if (build_chapter(&body, k_chapter) != 0 || wrap_segment(&file, &body) != 0)
        goto close;
    if (open_sample(&file, fail_alloc_size, &io, &mkv, err_msg, sizeof(err_msg)) != 0)
    {
        buf_free(&body);
        buf_free(&file);
        return 1;
    }
    mkv_GetChapters(mkv, &chapters, &count);
    if (fail_alloc_size != 0)
    {
        if (expect_oom_msg(err_msg) != 0)
            goto close;
        /* The atom's parseChapter returns 0, so the edition drops that child. */
        if (count != 1 || chapters == NULL || chapters[0].nChildren != 0)
        {
            fprintf(stderr, "chapter oom: count %u children %u\n", count,
                (count == 1 && chapters != NULL) ? (unsigned)chapters[0].nChildren : 0u);
            goto close;
        }
        rc = 0;
        goto close;
    }
    if (count != 1 || chapters == NULL || chapters[0].nChildren != 1 || chapters[0].Children == NULL)
    {
        fprintf(stderr, "chapters: count %u\n", count);
        goto close;
    }
    if (chapters[0].Children[0].nDisplay != 1 || chapters[0].Children[0].Display == NULL)
    {
        fprintf(stderr, "chapter display missing\n");
        goto close;
    }
    if (expect_str("ChapterString", chapters[0].Children[0].Display[0].String, k_chapter) != 0)
        goto close;
    rc = 0;
close:
    buf_free(&body);
    finish_case(&file, rc);
    return rc;
}

static int run_tag(size_t fail_alloc_size)
{
    buf_t body;
    buf_t file;
    mem_file io;
    MatroskaFile *mkv = NULL;
    Tag *tags = NULL;
    unsigned count = 0;
    char err_msg[512];
    int rc = 1;

    buf_init(&body);
    buf_init(&file);
    if (build_info_strings(&body, NULL, NULL, NULL, NULL) != 0)
        goto close;
    if (build_tag(&body, k_tag_name, k_tag_value) != 0 || wrap_segment(&file, &body) != 0)
        goto close;
    if (open_sample(&file, fail_alloc_size, &io, &mkv, err_msg, sizeof(err_msg)) != 0)
    {
        buf_free(&body);
        buf_free(&file);
        return 1;
    }
    mkv_GetTags(mkv, &tags, &count);
    if (count != 1 || tags == NULL)
    {
        fprintf(stderr, "tags: got %u\n", count);
        goto close;
    }
    if (fail_alloc_size != 0)
    {
        if (expect_oom_msg(err_msg) != 0)
            goto close;
        if (tags[0].nSimpleTags != 0)
        {
            fprintf(stderr, "tag oom: simple tags %u\n", (unsigned)tags[0].nSimpleTags);
            goto close;
        }
        rc = 0;
        goto close;
    }
    if (tags[0].nSimpleTags != 1 || tags[0].SimpleTags == NULL)
    {
        fprintf(stderr, "simple tags: %u\n", (unsigned)tags[0].nSimpleTags);
        goto close;
    }
    if (expect_str("TagName", tags[0].SimpleTags[0].Name, k_tag_name) != 0)
        goto close;
    if (expect_str("TagString", tags[0].SimpleTags[0].Value, k_tag_value) != 0)
        goto close;
    rc = 0;
close:
    buf_free(&body);
    finish_case(&file, rc);
    return rc;
}

static int run_strings_ok(void)
{
    buf_t body;
    buf_t file;
    mem_file io;
    MatroskaFile *mkv = NULL;
    SegmentInfo *info;
    TrackInfo *track;
    Attachment *attachments = NULL;
    Chapter *chapters = NULL;
    Tag *tags = NULL;
    unsigned count = 0;
    char err_msg[512];
    int rc = 1;

    buf_init(&body);
    buf_init(&file);
    if (build_info_strings(&body, k_filename_short, k_title, k_muxing, k_writing) != 0)
        goto close;
    if (build_track(&body, k_codec, k_private, sizeof(k_private)) != 0)
        goto close;
    if (build_attachment(&body, k_attach_name, k_attach_mime, k_attach_desc) != 0)
        goto close;
    if (build_chapter(&body, k_chapter) != 0)
        goto close;
    if (build_tag(&body, k_tag_name, k_tag_value) != 0 || wrap_segment(&file, &body) != 0)
        goto close;
    if (open_sample(&file, 0, &io, &mkv, err_msg, sizeof(err_msg)) != 0)
    {
        buf_free(&body);
        buf_free(&file);
        return 1;
    }
    if (err_msg[0] != '\0')
    {
        fprintf(stderr, "strings_ok: unexpected err_msg \"%s\"\n", err_msg);
        goto close;
    }
    info = mkv_GetFileInfo(mkv);
    if (info == NULL)
        goto close;
    if (expect_str("Filename", info->Filename, k_filename_short) != 0)
        goto close;
    if (expect_str("Title", info->Title, k_title) != 0)
        goto close;
    if (expect_str("MuxingApp", info->MuxingApp, k_muxing) != 0)
        goto close;
    if (expect_str("WritingApp", info->WritingApp, k_writing) != 0)
        goto close;
    if (mkv_GetNumTracks(mkv) != 1)
        goto close;
    track = mkv_GetTrackInfo(mkv, 0);
    if (track == NULL || expect_str("CodecID", track->CodecID, k_codec) != 0)
        goto close;
    if (track->CodecPrivate == NULL || track->CodecPrivateSize != sizeof(k_private) ||
        memcmp(track->CodecPrivate, k_private, sizeof(k_private)) != 0)
        goto close;
    mkv_GetAttachments(mkv, &attachments, &count);
    if (count != 1 || attachments == NULL)
        goto close;
    if (expect_str("Name", attachments[0].Name, k_attach_name) != 0)
        goto close;
    if (expect_str("MimeType", attachments[0].MimeType, k_attach_mime) != 0)
        goto close;
    if (expect_str("Description", attachments[0].Description, k_attach_desc) != 0)
        goto close;
    mkv_GetChapters(mkv, &chapters, &count);
    if (count != 1 || chapters == NULL || chapters[0].nChildren != 1 || chapters[0].Children == NULL)
    {
        fprintf(stderr, "strings_ok chapters: count %u children %u\n", count,
            (count == 1 && chapters != NULL) ? (unsigned)chapters[0].nChildren : 0u);
        goto close;
    }
    if (chapters[0].Children[0].nDisplay != 1 || chapters[0].Children[0].Display == NULL)
    {
        fprintf(stderr, "strings_ok chapter display missing\n");
        goto close;
    }
    if (expect_str("ChapterString", chapters[0].Children[0].Display[0].String, k_chapter) != 0)
        goto close;
    mkv_GetTags(mkv, &tags, &count);
    if (count != 1 || tags == NULL || tags[0].nSimpleTags != 1 || tags[0].SimpleTags == NULL)
        goto close;
    if (expect_str("TagName", tags[0].SimpleTags[0].Name, k_tag_name) != 0)
        goto close;
    if (expect_str("TagString", tags[0].SimpleTags[0].Value, k_tag_value) != 0)
        goto close;
    rc = 0;
close:
    buf_free(&body);
    finish_case(&file, rc);
    return rc;
}

/*
 * Issue #55. A video track (type 1) with CodecID and CodecPrivate is closed
 * through mkv_Close, then main returns so LeakSanitizer runs. The older cases
 * _Exit and never close.
 */
static int run_close_track(void)
{
    buf_t body;
    buf_t file;
    mem_file io;
    MatroskaFile *mkv = NULL;
    TrackInfo *track;
    char err_msg[512];

    buf_init(&body);
    buf_init(&file);
    if (build_info_strings(&body, NULL, NULL, NULL, NULL) != 0)
        goto done;
    if (build_track(&body, k_codec, k_private, sizeof(k_private)) != 0 || wrap_segment(&file, &body) != 0)
        goto done;
    if (open_sample(&file, 0, &io, &mkv, err_msg, sizeof(err_msg)) != 0)
    {
        buf_free(&body);
        buf_free(&file);
        return 1;
    }
    if (err_msg[0] != '\0')
    {
        fprintf(stderr, "close_track: unexpected err_msg \"%s\"\n", err_msg);
        goto fail;
    }
    if (mkv_GetNumTracks(mkv) != 1)
    {
        fprintf(stderr, "close_track: tracks %u\n", (unsigned)mkv_GetNumTracks(mkv));
        goto fail;
    }
    track = mkv_GetTrackInfo(mkv, 0);
    if (track == NULL)
    {
        fprintf(stderr, "close_track: no track\n");
        goto fail;
    }
    if (track->Type != 1)
    {
        fprintf(stderr, "close_track: type %u, expected video (1)\n", (unsigned)track->Type);
        goto fail;
    }
    if (expect_str("CodecID", track->CodecID, k_codec) != 0)
        goto fail;
    if (track->CodecPrivate == NULL || track->CodecPrivateSize != sizeof(k_private) ||
        memcmp(track->CodecPrivate, k_private, sizeof(k_private)) != 0)
    {
        fprintf(stderr, "close_track: CodecPrivate mismatch\n");
        goto fail;
    }
    haali_test_prepare_close(mkv);
    mkv_Close(mkv);
    buf_free(&body);
    buf_free(&file);
    return 0;

fail:
    haali_test_prepare_close(mkv);
    mkv_Close(mkv);
done:
    buf_free(&body);
    buf_free(&file);
    return 1;
}

/* ArrayAppend fails after CodecID and CodecPrivate are allocated. Close must not leak them. */
static int run_track_append_fail(void)
{
    buf_t body;
    buf_t file;
    mem_file io;
    MatroskaFile *mkv = NULL;
    char err_msg[512];

    buf_init(&body);
    buf_init(&file);
    if (build_info_strings(&body, NULL, NULL, NULL, NULL) != 0)
        goto done;
    if (build_track(&body, k_codec, k_private, sizeof(k_private)) != 0 || wrap_segment(&file, &body) != 0)
        goto done;
    haali_test_fail_next_track_append();
    if (open_sample(&file, 0, &io, &mkv, err_msg, sizeof(err_msg)) != 0)
    {
        buf_free(&body);
        buf_free(&file);
        return 1;
    }
    if (mkv_GetNumTracks(mkv) != 0)
    {
        fprintf(stderr, "oom_track_append: tracks %u\n", (unsigned)mkv_GetNumTracks(mkv));
        goto fail;
    }
    haali_test_prepare_close(mkv);
    mkv_Close(mkv);
    buf_free(&body);
    buf_free(&file);
    return 0;

fail:
    haali_test_prepare_close(mkv);
    mkv_Close(mkv);
done:
    buf_free(&body);
    buf_free(&file);
    return 1;
}

static void release_open(MatroskaFile *mkv, buf_t *body, buf_t *file)
{
    if (mkv != NULL)
    {
        haali_test_prepare_close(mkv);
        mkv_Close(mkv);
    }
    buf_free(body);
    buf_free(file);
}

static int open_body(buf_t *body, buf_t *file, mem_file *io, MatroskaFile **mkv, char *err_msg, size_t err_len)
{
    if (wrap_segment(file, body) != 0 || file->data == NULL)
    {
        fprintf(stderr, "failed to build the sample\n");
        return 1;
    }
    io_init(io, file->data, file->len, 0);
    memset(err_msg, 0, err_len);
    *mkv = mkv_Open(&io->io, err_msg, err_len);
    return 0;
}

static int append_uid_track(buf_t *tracks, uint64_t number, uint64_t uid, const buf_t *video)
{
    buf_t entry;
    int rc = -1;

    buf_init(&entry);
    if (write_uint(&entry, k_id_track_number, sizeof(k_id_track_number), number) != 0)
        goto done;
    if (write_uint(&entry, k_id_track_uid, sizeof(k_id_track_uid), uid) != 0)
        goto done;
    if (write_uint(&entry, k_id_track_type, sizeof(k_id_track_type), 1) != 0)
        goto done;
    if (write_string(&entry, k_id_codec_id, sizeof(k_id_codec_id), k_codec) != 0)
        goto done;
    if (video != NULL && video->data != NULL && buf_append(&entry, video->data, video->len) != 0)
        goto done;
    rc = write_master(tracks, k_id_track_entry, sizeof(k_id_track_entry), &entry);
done:
    buf_free(&entry);
    return rc;
}

static int build_uid_tracks(buf_t *dst, const uint64_t *numbers, const uint64_t *uids, size_t count, const buf_t *video)
{
    buf_t tracks;
    size_t i;
    int rc = -1;

    buf_init(&tracks);
    for (i = 0; i < count; i++)
    {
        const buf_t *extra = (i == 0) ? video : NULL;
        if (append_uid_track(&tracks, numbers[i], uids[i], extra) != 0)
            goto done;
    }
    rc = write_master(dst, k_id_tracks, sizeof(k_id_tracks), &tracks);
done:
    buf_free(&tracks);
    return rc;
}

static int build_tag_flag(buf_t *dst, const char *name, const char *value, const uint8_t *flag_id, size_t flag_id_len, int write_flag)
{
    buf_t simple;
    buf_t tag;
    buf_t tags;
    int rc = -1;

    buf_init(&simple);
    buf_init(&tag);
    buf_init(&tags);
    if (name != NULL && write_string(&simple, k_id_tag_name, sizeof(k_id_tag_name), name) != 0)
        goto done;
    if (value != NULL && write_string(&simple, k_id_tag_string, sizeof(k_id_tag_string), value) != 0)
        goto done;
    if (write_flag && write_uint(&simple, flag_id, flag_id_len, 0) != 0)
        goto done;
    if (write_master(&tag, k_id_simple_tag, sizeof(k_id_simple_tag), &simple) != 0)
        goto done;
    if (write_master(&tags, k_id_tag, sizeof(k_id_tag), &tag) != 0)
        goto done;
    rc = write_master(dst, k_id_tags, sizeof(k_id_tags), &tags);
done:
    buf_free(&simple);
    buf_free(&tag);
    buf_free(&tags);
    return rc;
}

static int check_one_tag(const uint8_t *flag_id, size_t flag_id_len, int write_flag, int expect_default, const char *label)
{
    buf_t body;
    buf_t file;
    mem_file io;
    MatroskaFile *mkv = NULL;
    Tag *tags = NULL;
    unsigned count = 0;
    char err_msg[512];
    int rc = 1;

    buf_init(&body);
    buf_init(&file);
    if (build_info_strings(&body, NULL, NULL, NULL, NULL) != 0)
        goto done;
    if (build_tag_flag(&body, k_tag_name, k_tag_value, flag_id, flag_id_len, write_flag) != 0)
        goto done;
    if (open_body(&body, &file, &io, &mkv, err_msg, sizeof(err_msg)) != 0)
        goto done;
    if (mkv == NULL)
    {
        fprintf(stderr, "%s: mkv_Open failed: %s\n", label, err_msg);
        goto done;
    }
    if (err_msg[0] != '\0')
    {
        fprintf(stderr, "%s: unexpected err_msg \"%s\"\n", label, err_msg);
        goto done;
    }
    mkv_GetTags(mkv, &tags, &count);
    if (count != 1 || tags == NULL || tags[0].nSimpleTags != 1 || tags[0].SimpleTags == NULL)
    {
        fprintf(stderr, "%s: tags %u simple %u\n", label, count,
            (count == 1 && tags != NULL) ? (unsigned)tags[0].nSimpleTags : 0u);
        goto done;
    }
    if (expect_str("TagName", tags[0].SimpleTags[0].Name, k_tag_name) != 0)
        goto done;
    if (expect_str("TagString", tags[0].SimpleTags[0].Value, k_tag_value) != 0)
        goto done;
    if (tags[0].SimpleTags[0].Default != expect_default)
    {
        fprintf(stderr, "%s: Default %u, expected %d\n", label,
            (unsigned)tags[0].SimpleTags[0].Default, expect_default);
        goto done;
    }
    rc = 0;
done:
    release_open(mkv, &body, &file);
    return rc;
}

/*
 * Issue #56 and #57. TrackUID and AspectRatioType are stored. A repeated UID
 * is rejected and the error text contains UID. TagDefault 0 is stored, a
 * missing TagDefault stays 1, and 0x44B4 = 0 stores Default 0. TagString is
 * still the string.
 */
static int run_trackuid_tagdefault(void)
{
    buf_t body;
    buf_t file;
    buf_t video;
    mem_file io;
    MatroskaFile *mkv = NULL;
    TrackInfo *track;
    char err_msg[512];
    uint64_t one_number[1];
    uint64_t one_uid[1];

    buf_init(&body);
    buf_init(&file);
    one_number[0] = 1;
    one_uid[0] = k_track_uid;
    if (build_info_strings(&body, NULL, NULL, NULL, NULL) != 0)
        goto fail_uid;
    if (build_uid_tracks(&body, one_number, one_uid, 1, NULL) != 0)
        goto fail_uid;
    if (open_body(&body, &file, &io, &mkv, err_msg, sizeof(err_msg)) != 0)
        goto fail_uid;
    if (mkv == NULL)
    {
        fprintf(stderr, "track uid: mkv_Open failed: %s\n", err_msg);
        goto fail_uid;
    }
    if (err_msg[0] != '\0')
    {
        fprintf(stderr, "track uid: unexpected err_msg \"%s\"\n", err_msg);
        goto fail_uid;
    }
    if (mkv_GetNumTracks(mkv) != 1)
    {
        fprintf(stderr, "track uid: tracks %u\n", (unsigned)mkv_GetNumTracks(mkv));
        goto fail_uid;
    }
    track = mkv_GetTrackInfo(mkv, 0);
    if (track == NULL || track->UID != k_track_uid)
    {
        fprintf(stderr, "track uid: got %llu\n",
            track == NULL ? 0ull : (unsigned long long)track->UID);
        goto fail_uid;
    }
    release_open(mkv, &body, &file);
    mkv = NULL;

    buf_init(&body);
    buf_init(&file);
    buf_init(&video);
    {
        buf_t aspect;
        int built;

        buf_init(&aspect);
        built = write_uint(&aspect, k_id_aspect_ratio_type, sizeof(k_id_aspect_ratio_type), 1);
        if (built == 0)
            built = write_master(&video, k_id_video, sizeof(k_id_video), &aspect);
        buf_free(&aspect);
        if (built != 0)
            goto fail_aspect;
    }
    if (build_info_strings(&body, NULL, NULL, NULL, NULL) != 0)
        goto fail_aspect;
    if (build_uid_tracks(&body, one_number, one_uid, 1, &video) != 0)
        goto fail_aspect;
    if (open_body(&body, &file, &io, &mkv, err_msg, sizeof(err_msg)) != 0)
        goto fail_aspect;
    if (mkv == NULL)
    {
        fprintf(stderr, "aspect: mkv_Open failed: %s\n", err_msg);
        goto fail_aspect;
    }
    if (err_msg[0] != '\0')
    {
        fprintf(stderr, "aspect: unexpected err_msg \"%s\"\n", err_msg);
        goto fail_aspect;
    }
    track = mkv_GetTrackInfo(mkv, 0);
    if (track == NULL)
    {
        fprintf(stderr, "aspect: no track\n");
        goto fail_aspect;
    }
    if (track->AV.Video.AspectRatioType != 1)
    {
        fprintf(stderr, "aspect: AspectRatioType %u\n", (unsigned)track->AV.Video.AspectRatioType);
        goto fail_aspect;
    }
    if (track->AV.Video.DisplayUnit != 0)
    {
        fprintf(stderr, "aspect: DisplayUnit changed to %u\n", (unsigned)track->AV.Video.DisplayUnit);
        goto fail_aspect;
    }
    release_open(mkv, &body, &file);
    buf_free(&video);
    mkv = NULL;

    if (check_one_tag(k_id_tag_default, sizeof(k_id_tag_default), 1, 0, "tag default 0") != 0)
        return 1;
    if (check_one_tag(NULL, 0, 0, 1, "tag default absent") != 0)
        return 1;
    if (check_one_tag(k_id_tag_default_bogus, sizeof(k_id_tag_default_bogus), 1, 0, "tag default bogus") != 0)
        return 1;
    return 0;

fail_aspect:
    release_open(mkv, &body, &file);
    buf_free(&video);
    return 1;
fail_uid:
    release_open(mkv, &body, &file);
    return 1;
}

/* Repeated TrackUID fails the open. The error text contains UID. */
static int run_track_uid_dup(void)
{
    buf_t body;
    buf_t file;
    mem_file io;
    MatroskaFile *mkv = NULL;
    char err_msg[512];
    uint64_t numbers[2];
    uint64_t uids[2];

    buf_init(&body);
    buf_init(&file);
    numbers[0] = 1;
    numbers[1] = 2;
    uids[0] = k_track_uid;
    uids[1] = k_track_uid;
    if (build_info_strings(&body, NULL, NULL, NULL, NULL) != 0)
        goto fail;
    if (build_uid_tracks(&body, numbers, uids, 2, NULL) != 0)
        goto fail;
    if (open_body(&body, &file, &io, &mkv, err_msg, sizeof(err_msg)) != 0)
        goto fail;
    if (mkv != NULL || strstr(err_msg, "UID") == NULL)
    {
        fprintf(stderr, "duplicate UID: open did not fail (err \"%s\")\n", err_msg);
        release_open(mkv, &body, &file);
        return 1;
    }
    buf_free(&body);
    buf_free(&file);
    fflush(stdout);
    fflush(stderr);
    /* NULL open does not free the partial file. _Exit skips LeakSanitizer,
     * matching the other early mkv_Open failures in this harness. */
    _Exit(0);
fail:
    release_open(mkv, &body, &file);
    return 1;
}

static void usage(void)
{
    fprintf(stderr,
        "usage: prevnext_strcpy_test <prevnext_longer|prevnext_only|no_link_names|prevnext_oom|\n"
        "  strings_ok|oom_title|oom_muxing|oom_writing|oom_filename|oom_codecid|oom_codecprivate|\n"
        "  oom_attach_name|oom_attach_mime|oom_attach_desc|oom_chapter|oom_tag_name|oom_tag_value|\n"
        "  close_track|oom_track_append|trackuid_tagdefault|track_uid_dup>\n");
}

int main(int argc, char **argv)
{
    char prev[k_name_len + 1];
    char next[k_name_len + 1];
    const char *mode;

    if (argc != 2)
    {
        usage();
        return 2;
    }
    mode = argv[1];
    fill_repeat(prev, (size_t)k_name_len, 'p');
    fill_repeat(next, (size_t)k_name_len, 'n');

    if (strcmp(mode, "prevnext_longer") == 0)
        return run_case("a.mkv", prev, next, 0, 0);
    if (strcmp(mode, "prevnext_only") == 0)
        return run_case(NULL, prev, next, 0, 0);
    if (strcmp(mode, "no_link_names") == 0)
        return run_case(NULL, NULL, NULL, 0, 0);
    if (strcmp(mode, "prevnext_oom") == 0)
        return run_case("a.mkv", prev, next, (size_t)k_name_len + 1u, 1);
    if (strcmp(mode, "strings_ok") == 0)
        return run_strings_ok();
    if (strcmp(mode, "oom_title") == 0)
        return run_segment_strings(strlen(k_title) + 1u);
    if (strcmp(mode, "oom_muxing") == 0)
        return run_segment_strings(strlen(k_muxing) + 1u);
    if (strcmp(mode, "oom_writing") == 0)
        return run_segment_strings(strlen(k_writing) + 1u);
    if (strcmp(mode, "oom_filename") == 0)
        return run_segment_strings(strlen(k_filename_short) + 1u);
    if (strcmp(mode, "oom_codecid") == 0)
        return run_track(strlen(k_codec) + 1u, 0);
    if (strcmp(mode, "oom_codecprivate") == 0)
        return run_track(sizeof(k_private), 0);
    if (strcmp(mode, "oom_attach_name") == 0)
        return run_attachment(strlen(k_attach_name) + 1u);
    if (strcmp(mode, "oom_attach_mime") == 0)
        return run_attachment(strlen(k_attach_mime) + 1u);
    if (strcmp(mode, "oom_attach_desc") == 0)
        return run_attachment(strlen(k_attach_desc) + 1u);
    if (strcmp(mode, "oom_chapter") == 0)
        return run_chapter(strlen(k_chapter) + 1u);
    if (strcmp(mode, "oom_tag_name") == 0)
        return run_tag(strlen(k_tag_name) + 1u);
    if (strcmp(mode, "oom_tag_value") == 0)
        return run_tag(strlen(k_tag_value) + 1u);
    if (strcmp(mode, "close_track") == 0)
        return run_close_track();
    if (strcmp(mode, "oom_track_append") == 0)
        return run_track_append_fail();
    if (strcmp(mode, "trackuid_tagdefault") == 0)
        return run_trackuid_tagdefault();
    if (strcmp(mode, "track_uid_dup") == 0)
        return run_track_uid_dup();

    usage();
    return 2;
}
