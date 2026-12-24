/*
 * Deterministic minimal Matroska files for the CTest suite.
 *
 * The caller of each buf_* allocator owns the block and must buf_free it.
 * write_file opens the path, writes the bytes, and closes the handle.
 * Unicode names are compiled in (UTF-8) so the test driver never has to put
 * them on a Windows command line.
 */

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#endif

/* NFC "Café – 日本語 clip.mkv" (U+00E9, U+2013). */
static const char k_name_nfc[] = "Caf\xC3\xA9 \xE2\x80\x93 \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E clip.mkv";
/* NFD "Bublé (2019).mkv" (e + U+0301). */
static const char k_name_nfd[] = "Buble\xCC\x81 (2019).mkv";
/* "Billy Joel – Arena Run.mkv" (U+2013). */
static const char k_name_endash[] = "Billy Joel \xE2\x80\x93 Arena Run.mkv";
/* "日本語テスト.mkv". */
static const char k_name_jp[] =
    "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\xE3\x83\x86\xE3\x82\xB9\xE3\x83\x88.mkv";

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
static const uint8_t k_id_duration[] = {0x44, 0x89};
static const uint8_t k_id_muxing_app[] = {0x4D, 0x80};
static const uint8_t k_id_writing_app[] = {0x57, 0x41};
static const uint8_t k_id_tracks[] = {0x16, 0x54, 0xAE, 0x6B};
static const uint8_t k_id_track_entry[] = {0xAE};
static const uint8_t k_id_track_number[] = {0xD7};
static const uint8_t k_id_track_uid[] = {0x73, 0xC5};
static const uint8_t k_id_track_type[] = {0x83};
static const uint8_t k_id_flag_lacing[] = {0x9C};
static const uint8_t k_id_codec_id[] = {0x86};
static const uint8_t k_id_codec_private[] = {0x63, 0xA2};
static const uint8_t k_id_video[] = {0xE0};
static const uint8_t k_id_pixel_width[] = {0xB0};
static const uint8_t k_id_pixel_height[] = {0xBA};
static const uint8_t k_id_cluster[] = {0x1F, 0x43, 0xB6, 0x75};
static const uint8_t k_id_timestamp[] = {0xE7};
static const uint8_t k_id_simple_block[] = {0xA3};
static const uint8_t k_id_cues[] = {0x1C, 0x53, 0xBB, 0x6B};
static const uint8_t k_id_cue_point[] = {0xBB};
static const uint8_t k_id_cue_time[] = {0xB3};
static const uint8_t k_id_cue_track_positions[] = {0xB7};
static const uint8_t k_id_cue_track[] = {0xF7};
static const uint8_t k_id_cue_cluster_position[] = {0xF1};

typedef struct buf_tag
{
    uint8_t *data;
    size_t len;
    size_t cap;
} buf_t;

/* Zero the buffer. No allocation yet; buf_free is safe on the result. */
static void buf_init(buf_t *buf)
{
    buf->data = NULL;
    buf->len = 0;
    buf->cap = 0;
}

/* Free the block this buffer owns. Safe on a buf_init result. */
static void buf_free(buf_t *buf)
{
    free(buf->data);
    buf->data = NULL;
    buf->len = 0;
    buf->cap = 0;
}

/* Append bytes. On success the buffer owns any new allocation. */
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

/* EBML element size. Width grows so the all-ones "unknown" pattern is avoided. */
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

static int write_float64(buf_t *dst, const uint8_t *id, size_t id_len, double value)
{
    uint64_t bits = 0;
    uint8_t bytes[8];
    int i;

    memcpy(&bits, &value, sizeof(bits));
    for (i = 7; i >= 0; i--)
    {
        bytes[i] = (uint8_t)(bits & 0xFFu);
        bits >>= 8;
    }
    return write_element(dst, id, id_len, bytes, sizeof(bytes));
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

static int build_info(buf_t *dst)
{
    buf_t body;
    int rc = -1;

    buf_init(&body);
    if (write_uint(&body, k_id_timestamp_scale, sizeof(k_id_timestamp_scale), 1000000) != 0)
        goto done;
    if (write_float64(&body, k_id_duration, sizeof(k_id_duration), 40.0) != 0)
        goto done;
    if (write_string(&body, k_id_muxing_app, sizeof(k_id_muxing_app), "gen_minimal_mkv") != 0)
        goto done;
    if (write_string(&body, k_id_writing_app, sizeof(k_id_writing_app), "gen_minimal_mkv") != 0)
        goto done;
    rc = write_master(dst, k_id_info, sizeof(k_id_info), &body);
done:
    buf_free(&body);
    return rc;
}

/* 137 0x41 bytes. zlib shrinks this; the #7 trial compares that shrink to the header cost. */
static int write_codec_private(buf_t *dst)
{
    uint8_t bytes[137];

    memset(bytes, 0x41, sizeof(bytes));
    return write_element(dst, k_id_codec_private, sizeof(k_id_codec_private), bytes, sizeof(bytes));
}

static int build_tracks(buf_t *dst, int with_private)
{
    buf_t video;
    buf_t entry;
    buf_t tracks;
    int rc = -1;

    buf_init(&video);
    buf_init(&entry);
    buf_init(&tracks);
    if (write_uint(&video, k_id_pixel_width, sizeof(k_id_pixel_width), 16) != 0)
        goto done;
    if (write_uint(&video, k_id_pixel_height, sizeof(k_id_pixel_height), 16) != 0)
        goto done;
    if (write_uint(&entry, k_id_track_number, sizeof(k_id_track_number), 1) != 0)
        goto done;
    if (write_uint(&entry, k_id_track_uid, sizeof(k_id_track_uid), 1) != 0)
        goto done;
    if (write_uint(&entry, k_id_track_type, sizeof(k_id_track_type), 1) != 0)
        goto done;
    if (write_uint(&entry, k_id_flag_lacing, sizeof(k_id_flag_lacing), 0) != 0)
        goto done;
    if (write_string(&entry, k_id_codec_id, sizeof(k_id_codec_id), "V_UNCOMPRESSED") != 0)
        goto done;
    if (with_private && write_codec_private(&entry) != 0)
        goto done;
    if (write_master(&entry, k_id_video, sizeof(k_id_video), &video) != 0)
        goto done;
    if (write_master(&tracks, k_id_track_entry, sizeof(k_id_track_entry), &entry) != 0)
        goto done;
    rc = write_master(dst, k_id_tracks, sizeof(k_id_tracks), &tracks);
done:
    buf_free(&video);
    buf_free(&entry);
    buf_free(&tracks);
    return rc;
}

/* SimpleBlock payload is at least 5 bytes so the reader can load its header. */
static int build_cluster(buf_t *dst, uint64_t timestamp, const uint8_t *frame, size_t frame_len)
{
    buf_t body;
    uint8_t block[16];
    size_t block_len;
    int rc = -1;

    buf_init(&body);
    if (frame_len < 1 || frame_len > 8)
        goto done;
    block[0] = 0x81; /* track number 1 */
    block[1] = 0x00;
    block[2] = 0x00; /* relative timestamp */
    block[3] = 0x80; /* keyframe, no lacing */
    memcpy(block + 4, frame, frame_len);
    block_len = 4u + frame_len;
    if (write_uint(&body, k_id_timestamp, sizeof(k_id_timestamp), timestamp) != 0)
        goto done;
    if (write_element(&body, k_id_simple_block, sizeof(k_id_simple_block), block, block_len) != 0)
        goto done;
    rc = write_master(dst, k_id_cluster, sizeof(k_id_cluster), &body);
done:
    buf_free(&body);
    return rc;
}

static int build_cue(buf_t *dst, uint64_t cue_time, uint64_t cluster_pos)
{
    buf_t positions;
    buf_t point;
    int rc = -1;

    buf_init(&positions);
    buf_init(&point);
    if (write_uint(&positions, k_id_cue_track, sizeof(k_id_cue_track), 1) != 0)
        goto done;
    if (write_uint(&positions, k_id_cue_cluster_position, sizeof(k_id_cue_cluster_position), cluster_pos) != 0)
        goto done;
    if (write_uint(&point, k_id_cue_time, sizeof(k_id_cue_time), cue_time) != 0)
        goto done;
    if (write_master(&point, k_id_cue_track_positions, sizeof(k_id_cue_track_positions), &positions) != 0)
        goto done;
    rc = write_master(dst, k_id_cue_point, sizeof(k_id_cue_point), &point);
done:
    buf_free(&positions);
    buf_free(&point);
    return rc;
}

/*
 * cues_after == 0: one Cluster.
 * cues_after != 0: two Clusters, then a Cues element. mkclean drops Cues when a
 * segment has fewer than two clusters, so one cluster cannot show a relocation.
 * The caller owns *out.
 */
static int build_segment_file(buf_t *out, int cues_after, int with_private, uint64_t ts0, uint64_t ts1)
{
    static const uint8_t k_frame0[] = {0x11, 0x22, 0x33, 0x44};
    static const uint8_t k_frame1[] = {0x55, 0x66, 0x77, 0x88};
    buf_t segment;
    buf_t info;
    buf_t tracks;
    buf_t cluster0;
    buf_t cluster1;
    buf_t cues;
    size_t cluster0_pos;
    int rc = -1;

    buf_init(&segment);
    buf_init(&info);
    buf_init(&tracks);
    buf_init(&cluster0);
    buf_init(&cluster1);
    buf_init(&cues);

    if (build_ebml_head(out) != 0)
        goto done;
    if (build_info(&info) != 0)
        goto done;
    if (build_tracks(&tracks, with_private) != 0)
        goto done;
    if (build_cluster(&cluster0, ts0, k_frame0, sizeof(k_frame0)) != 0)
        goto done;
    if (buf_append(&segment, info.data, info.len) != 0)
        goto done;
    if (buf_append(&segment, tracks.data, tracks.len) != 0)
        goto done;
    cluster0_pos = segment.len;
    if (buf_append(&segment, cluster0.data, cluster0.len) != 0)
        goto done;

    if (cues_after)
    {
        size_t cluster1_pos = segment.len;
        if (build_cluster(&cluster1, ts1, k_frame1, sizeof(k_frame1)) != 0)
            goto done;
        if (buf_append(&segment, cluster1.data, cluster1.len) != 0)
            goto done;
        if (build_cue(&cues, ts0, (uint64_t)cluster0_pos) != 0)
            goto done;
        if (build_cue(&cues, ts1, (uint64_t)cluster1_pos) != 0)
            goto done;
        if (write_master(&segment, k_id_cues, sizeof(k_id_cues), &cues) != 0)
            goto done;
    }

    rc = write_master(out, k_id_segment, sizeof(k_id_segment), &segment);
done:
    buf_free(&segment);
    buf_free(&info);
    buf_free(&tracks);
    buf_free(&cluster0);
    buf_free(&cluster1);
    buf_free(&cues);
    return rc;
}

/* The caller owns *out. Two full EBML+Segment copies, back to back. */
static int build_two_segments(buf_t *out)
{
    buf_t one;
    int rc = -1;

    buf_init(&one);
    if (build_segment_file(&one, 0, 0, 0, 0) != 0)
        goto done;
    if (buf_append(out, one.data, one.len) != 0)
        goto done;
    if (buf_append(out, one.data, one.len) != 0)
        goto done;
    rc = 0;
done:
    buf_free(&one);
    return rc;
}

#if defined(_WIN32)
/* Convert a UTF-8 path. The caller owns the result and must free it. */
static wchar_t *utf8_to_wide(const char *text)
{
    int count;
    wchar_t *wide;

    count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, NULL, 0);
    if (count <= 0)
        return NULL;
    wide = (wchar_t *)malloc((size_t)count * sizeof(wchar_t));
    if (wide == NULL)
        return NULL;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide, count) != count)
    {
        free(wide);
        return NULL;
    }
    return wide;
}

static FILE *open_utf8(const char *path, const char *mode)
{
    wchar_t *wpath;
    wchar_t *wmode;
    FILE *fp;

    wpath = utf8_to_wide(path);
    wmode = utf8_to_wide(mode);
    if (wpath == NULL || wmode == NULL)
    {
        free(wpath);
        free(wmode);
        return NULL;
    }
    fp = _wfopen(wpath, wmode);
    free(wpath);
    free(wmode);
    return fp;
}
#else
static FILE *open_utf8(const char *path, const char *mode)
{
    return fopen(path, mode);
}
#endif

static int write_stdio(FILE *fp, const uint8_t *data, size_t len)
{
    size_t wrote = 0;
    int close_rc;

    if (len > 0)
        wrote = fwrite(data, 1, len, fp);
    close_rc = fclose(fp);
    if (wrote != len || close_rc != 0)
        return -1;
    return 0;
}

/* Returns 0, 1 on I/O error, or 77 when a Unicode name cannot be created. */
static int write_file(const char *path, const uint8_t *data, size_t len, int unicode_name)
{
    FILE *fp = open_utf8(path, "wb");

    if (fp == NULL)
    {
        fprintf(stderr, "gen_minimal_mkv: cannot open '%s': %s\n", path, strerror(errno));
        return unicode_name ? 77 : 1;
    }
    if (write_stdio(fp, data, len) != 0)
    {
        fprintf(stderr, "gen_minimal_mkv: write failed for '%s'\n", path);
        return unicode_name ? 77 : 1;
    }
    return 0;
}

static int join_path(char *dst, size_t dst_len, const char *dir, const char *name)
{
    size_t dir_len = strlen(dir);
    size_t name_len = strlen(name);
    int need_sep = 1;

    if (dir_len == 0)
        return -1;
    if (dir[dir_len - 1] == '/' || dir[dir_len - 1] == '\\')
        need_sep = 0;
    if (dir_len + (size_t)need_sep + name_len + 1u > dst_len)
        return -1;
    memcpy(dst, dir, dir_len);
    if (need_sep)
        dst[dir_len++] = '/';
    memcpy(dst + dir_len, name, name_len + 1u);
    return 0;
}

static const char *unicode_basename(const char *mode)
{
    if (strcmp(mode, "unicode-nfc") == 0)
        return k_name_nfc;
    if (strcmp(mode, "unicode-nfd") == 0)
        return k_name_nfd;
    if (strcmp(mode, "unicode-endash") == 0)
        return k_name_endash;
    if (strcmp(mode, "unicode-jp") == 0)
        return k_name_jp;
    return NULL;
}

/* Cap so a bad path cannot force a huge allocation. The suite's files are tiny. */
static const size_t k_inspect_max_bytes = 64u * 1024u * 1024u;

/* Read the whole file. The caller owns *out_data and must free it. */
static int read_entire_file(const char *path, uint8_t **out_data, size_t *out_len)
{
    FILE *fp;
    long end;
    size_t len;
    size_t got;
    uint8_t *data;

    *out_data = NULL;
    *out_len = 0;
    fp = open_utf8(path, "rb");
    if (fp == NULL)
        return -1;
    if (fseek(fp, 0, SEEK_END) != 0)
    {
        fclose(fp);
        return -1;
    }
    end = ftell(fp);
    if (end < 0 || (uint64_t)end > (uint64_t)k_inspect_max_bytes)
    {
        fclose(fp);
        return -1;
    }
    if (fseek(fp, 0, SEEK_SET) != 0)
    {
        fclose(fp);
        return -1;
    }
    len = (size_t)end;
    data = (uint8_t *)malloc(len > 0 ? len : 1u);
    if (data == NULL)
    {
        fclose(fp);
        return -1;
    }
    got = 0;
    if (len > 0)
        got = fread(data, 1, len, fp);
    if (fclose(fp) != 0 || got != len)
    {
        free(data);
        return -1;
    }
    *out_data = data;
    *out_len = len;
    return 0;
}

/* EBML ID width is 1..4. Element size width is 1..8. The marker bit is set. */
static int vint_width(uint8_t first, int max_width)
{
    int width = 1;
    uint8_t bit = 0x80u;

    while (width <= max_width)
    {
        if ((first & bit) != 0)
            return width;
        bit = (uint8_t)(bit >> 1);
        width++;
    }
    return -1;
}

static uint64_t read_be(const uint8_t *bytes, int width)
{
    uint64_t value = 0;
    int i;

    for (i = 0; i < width; i++)
        value = (value << 8) | (uint64_t)bytes[i];
    return value;
}

static void print_ebml_element(uint32_t id, uint64_t offset)
{
    const char *name = NULL;

    switch (id)
    {
    case 0x1A45DFA3u:
        name = "EBML";
        break;
    case 0x18538067u:
        name = "Segment";
        break;
    case 0x114D9B74u:
        name = "SeekHead";
        break;
    case 0x1549A966u:
        name = "Info";
        break;
    case 0x1654AE6Bu:
        name = "Tracks";
        break;
    case 0x1F43B675u:
        name = "Cluster";
        break;
    case 0x1C53BB6Bu:
        name = "Cues";
        break;
    case 0x1941A469u:
        name = "Attachments";
        break;
    case 0x1043A770u:
        name = "Chapters";
        break;
    case 0x1254C367u:
        name = "Tags";
        break;
    case 0xECu:
        name = "Void";
        break;
    case 0xBFu:
        name = "CRC32";
        break;
    default:
        break;
    }
    if (name != NULL)
        printf("%s %llu\n", name, (unsigned long long)offset);
    else
        printf("ID_%08X %llu\n", (unsigned int)id, (unsigned long long)offset);
}

/*
 * Print each element in [begin, end). When descend_segment is non-zero, also
 * print the immediate children of each Segment (SeekHead, Info, Tracks, Cues,
 * Cluster, and the rest). A 0x00 byte ends this range so trailing padding is
 * not an error. *printed counts lines. Returns 0, or -1 on a truncated header.
 */
static int scan_elements(const uint8_t *data, size_t begin, size_t end, int descend_segment, int *printed)
{
    size_t pos = begin;

    while (pos < end)
    {
        int id_len;
        int size_len;
        size_t header;
        uint64_t id_raw;
        uint64_t size_raw;
        uint64_t mask;
        uint32_t id;
        int unknown;
        size_t body;
        size_t body_end;

        if (data[pos] == 0x00)
            return 0;
        id_len = vint_width(data[pos], 4);
        if (id_len < 1 || (size_t)id_len >= end - pos)
            return -1;
        id_raw = read_be(data + pos, id_len);
        size_len = vint_width(data[pos + (size_t)id_len], 8);
        if (size_len < 1 || size_len > 8)
            return -1;
        header = (size_t)id_len + (size_t)size_len;
        if (header > end - pos)
            return -1;
        size_raw = read_be(data + pos + (size_t)id_len, size_len);
        mask = (1ull << (7 * size_len)) - 1ull;
        unknown = (size_raw & mask) == mask;
        size_raw &= mask;
        body = pos + header;
        if (unknown || size_raw > (uint64_t)(end - body))
            body_end = end;
        else
            body_end = body + (size_t)size_raw;

        id = (uint32_t)id_raw;
        print_ebml_element(id, (uint64_t)pos);
        *printed += 1;
        if (descend_segment && id == 0x18538067u)
        {
            if (scan_elements(data, body, body_end, 0, printed) != 0)
                return -1;
        }
        if (unknown)
            return 0;
        pos = body_end;
    }
    return 0;
}

/* Print "Name offset" lines for the EBML header, each Segment, and its children. */
static int inspect_path(const char *path)
{
    uint8_t *data = NULL;
    size_t len = 0;
    int printed = 0;

    if (read_entire_file(path, &data, &len) != 0 || data == NULL)
    {
        fprintf(stderr, "gen_minimal_mkv: cannot read '%s'\n", path);
        return 1;
    }
    if (len == 0 || scan_elements(data, 0, len, 1, &printed) != 0 || printed == 0)
    {
        fprintf(stderr, "gen_minimal_mkv: inspect failed for '%s'\n", path);
        free(data);
        return 1;
    }
    free(data);
    return 0;
}

static int id_is_container(uint32_t id)
{
    switch (id)
    {
    case 0x1A45DFA3u: /* EBML */
    case 0x18538067u: /* Segment */
    case 0x1654AE6Bu: /* Tracks */
    case 0xAEu:       /* TrackEntry */
    case 0x6D80u:     /* ContentEncodings */
    case 0x6240u:     /* ContentEncoding */
        return 1;
    default:
        return 0;
    }
}

static uint64_t read_uint_payload(const uint8_t *data, size_t len)
{
    uint64_t value = 0;
    size_t i;

    if (len > 8)
        len = 8;
    for (i = 0; i < len; i++)
        value = (value << 8) | (uint64_t)data[i];
    return value;
}

static int payload_is_raw_a(const uint8_t *data, size_t len)
{
    size_t i;

    if (len == 0)
        return 0;
    for (i = 0; i < len; i++)
    {
        if (data[i] != 0x41)
            return 0;
    }
    return 1;
}

typedef struct private_info_tag
{
    size_t private_len;
    int private_raw;
    int encodings;
    int saw_scope;
    uint64_t scope;
} private_info_t;

/* Walk known containers. CodecPrivate is binary and is not entered. */
static int walk_private(const uint8_t *data, size_t begin, size_t end, private_info_t *info)
{
    size_t pos = begin;

    while (pos < end)
    {
        int id_len;
        int size_len;
        size_t header;
        uint64_t id_raw;
        uint64_t size_raw;
        uint64_t mask;
        uint32_t id;
        int unknown;
        size_t body;
        size_t body_end;
        size_t payload_len;

        if (data[pos] == 0x00)
            return 0;
        id_len = vint_width(data[pos], 4);
        if (id_len < 1 || (size_t)id_len >= end - pos)
            return -1;
        id_raw = read_be(data + pos, id_len);
        size_len = vint_width(data[pos + (size_t)id_len], 8);
        if (size_len < 1 || size_len > 8)
            return -1;
        header = (size_t)id_len + (size_t)size_len;
        if (header > end - pos)
            return -1;
        size_raw = read_be(data + pos + (size_t)id_len, size_len);
        mask = (1ull << (7 * size_len)) - 1ull;
        unknown = (size_raw & mask) == mask;
        size_raw &= mask;
        body = pos + header;
        if (unknown || size_raw > (uint64_t)(end - body))
        {
            body_end = end;
            payload_len = end - body;
        }
        else
        {
            body_end = body + (size_t)size_raw;
            payload_len = (size_t)size_raw;
        }

        id = (uint32_t)id_raw;
        if (id == 0x63A2u)
        {
            info->private_len = payload_len;
            info->private_raw = payload_is_raw_a(data + body, payload_len);
        }
        else if (id == 0x6D80u)
            info->encodings = 1;
        else if (id == 0x5032u)
        {
            info->saw_scope = 1;
            info->scope = read_uint_payload(data + body, payload_len);
        }

        if (id_is_container(id))
        {
            if (walk_private(data, body, body_end, info) != 0)
                return -1;
        }
        if (unknown)
            return 0;
        pos = body_end;
    }
    return 0;
}

/* codec_private_len, codec_private_raw, encodings, encoding_scope. */
static int inspect_private_path(const char *path)
{
    uint8_t *data = NULL;
    size_t len = 0;
    private_info_t info;

    memset(&info, 0, sizeof(info));
    if (read_entire_file(path, &data, &len) != 0 || data == NULL)
    {
        fprintf(stderr, "gen_minimal_mkv: cannot read '%s'\n", path);
        return 1;
    }
    if (len == 0 || walk_private(data, 0, len, &info) != 0)
    {
        fprintf(stderr, "gen_minimal_mkv: inspect-private failed for '%s'\n", path);
        free(data);
        return 1;
    }
    free(data);
    printf("codec_private_len %llu\n", (unsigned long long)info.private_len);
    printf("codec_private_raw %d\n", info.private_raw);
    printf("encodings %d\n", info.encodings);
    if (info.saw_scope)
        printf("encoding_scope %llu\n", (unsigned long long)info.scope);
    else
        printf("encoding_scope absent\n");
    return 0;
}

static void usage(void)
{
    fprintf(stderr, "usage: gen_minimal_mkv <mode> <output>\n");
    fprintf(stderr, "  valid | cues-after | cues-tie | codec-private | two-segments <output file>\n");
    fprintf(stderr, "  unicode-nfc | unicode-nfd | unicode-endash | unicode-jp <directory>\n");
    fprintf(stderr, "  inspect <file>   (Name <offset> of Segment children)\n");
    fprintf(stderr, "  inspect-private <file>   (codec private and content encoding)\n");
}

#if defined(_WIN32)
/* Convert one UTF-16 argument. The caller owns the result and must free it. */
static char *wide_to_utf8(const wchar_t *text)
{
    int count;
    char *utf8;

    if (text == NULL)
        return NULL;
    count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1, NULL, 0, NULL, NULL);
    if (count <= 0)
        return NULL;
    utf8 = (char *)malloc((size_t)count);
    if (utf8 == NULL)
        return NULL;
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1, utf8, count, NULL, NULL) != count)
    {
        free(utf8);
        return NULL;
    }
    return utf8;
}

static void free_utf8_args(int argc, char **argv)
{
    int i;

    if (argv == NULL)
        return;
    for (i = 0; i < argc; i++)
        free(argv[i]);
    free(argv);
}

/* Replace the CRT's ACP argv with UTF-8. The caller owns *out_argv and must free_utf8_args it. */
static int win_utf8_args(int *out_argc, char ***out_argv)
{
    int argc = 0;
    int i;
    wchar_t **wargv;
    char **argv;

    wargv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (wargv == NULL || argc < 1)
        return -1;
    argv = (char **)calloc((size_t)argc + 1u, sizeof(*argv));
    if (argv == NULL)
    {
        LocalFree(wargv);
        return -1;
    }
    for (i = 0; i < argc; i++)
    {
        argv[i] = wide_to_utf8(wargv[i]);
        if (argv[i] == NULL)
        {
            free_utf8_args(i, argv);
            LocalFree(wargv);
            return -1;
        }
    }
    LocalFree(wargv);
    *out_argc = argc;
    *out_argv = argv;
    return 0;
}
#endif

static int run_mode(int argc, char **argv)
{
    const char *mode;
    const char *output;
    const char *base;
    buf_t file;
    char path[4096];
    char side[4096];
    int rc;

    if (argc != 3)
    {
        usage();
        return 1;
    }
    mode = argv[1];
    output = argv[2];
    if (strcmp(mode, "inspect") == 0)
        return inspect_path(output);
    if (strcmp(mode, "inspect-private") == 0)
        return inspect_private_path(output);

    buf_init(&file);

    if (strcmp(mode, "valid") == 0)
        rc = build_segment_file(&file, 0, 0, 0, 0);
    else if (strcmp(mode, "cues-after") == 0)
        rc = build_segment_file(&file, 1, 0, 0, 40);
    else if (strcmp(mode, "cues-tie") == 0)
        rc = build_segment_file(&file, 1, 0, 5, 5);
    else if (strcmp(mode, "codec-private") == 0)
        rc = build_segment_file(&file, 1, 1, 0, 40);
    else if (strcmp(mode, "two-segments") == 0)
        rc = build_two_segments(&file);
    else if (unicode_basename(mode) != NULL)
        rc = build_segment_file(&file, 0, 0, 0, 0);
    else
    {
        usage();
        buf_free(&file);
        return 1;
    }

    if (rc != 0 || file.data == NULL)
    {
        fprintf(stderr, "gen_minimal_mkv: failed to build '%s'\n", mode);
        buf_free(&file);
        return 1;
    }

    base = unicode_basename(mode);
    if (base == NULL)
    {
        rc = write_file(output, file.data, file.len, 0);
        buf_free(&file);
        return rc;
    }

    if (join_path(path, sizeof(path), output, base) != 0 || join_path(side, sizeof(side), output, "basename.txt") != 0)
    {
        fprintf(stderr, "gen_minimal_mkv: output path is too long\n");
        buf_free(&file);
        return 1;
    }
    rc = write_file(path, file.data, file.len, 1);
    if (rc == 0)
        rc = write_file(side, (const uint8_t *)base, strlen(base), 0);
    buf_free(&file);
    return rc;
}

int main(int argc, char **argv)
{
#if defined(_WIN32)
    char **utf8_argv = NULL;
    int utf8_argc = 0;
    int rc;

    /* CRT argv is the ANSI code page. Paths go through _wfopen as UTF-8. */
    (void)argc;
    (void)argv;
    if (win_utf8_args(&utf8_argc, &utf8_argv) != 0)
    {
        fprintf(stderr, "gen_minimal_mkv: cannot read the command line\n");
        return 1;
    }
    rc = run_mode(utf8_argc, utf8_argv);
    free_utf8_args(utf8_argc, utf8_argv);
    return rc;
#else
    return run_mode(argc, argv);
#endif
}
