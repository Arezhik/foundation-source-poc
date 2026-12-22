/*
 * Driver for issue #4. Builds a tiny Matroska file in memory, opens it with
 * mkv_Open, and checks Segment Filename / PrevFilename / NextFilename.
 *
 *   prevnext_longer  SegmentFilename "a.mkv", Prev and Next 64 chars each
 *   prevnext_only    Prev and Next set, no SegmentFilename
 *   no_link_names    no filename elements
 *   prevnext_oom     PrevFilename allocation returns NULL; strcpy must not run
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "MatroskaParser.h"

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

static void usage(void)
{
    fprintf(stderr, "usage: prevnext_strcpy_test <prevnext_longer|prevnext_only|no_link_names|prevnext_oom>\n");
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

    usage();
    return 2;
}
