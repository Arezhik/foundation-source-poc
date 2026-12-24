/*****************************************************************************
 *
 * Regression for issue #12: allocation sizes in array.c must not wrap.
 *
 ****************************************************************************/

#include <corec/array/array.h>
#include <corec/memheap.h>
#include <corec/str/str.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int failures;

static void check(int cond, const char *what)
{
    if (!cond)
    {
        fprintf(stderr, "FAIL: %s\n", what);
        failures++;
    }
}

static void test_normal_append_insert(void)
{
    array a;
    uint8_t first[] = {1, 2, 3, 4};
    uint8_t second[] = {5, 6};
    uint8_t head[] = {9, 8, 7, 6};
    uint8_t after_append[] = {1, 2, 3, 4, 5, 6};
    uint8_t after_insert[] = {9, 8, 7, 6, 1, 2, 3, 4, 5, 6};
    const tchar_t *merged;

    ArrayInit(&a);
    check(ArrayAppend(&a, first, sizeof(first), 0) != 0, "append first");
    check(ArrayAppend(&a, second, sizeof(second), 0) != 0, "append second");
    check(a._Used == sizeof(after_append), "append used");
    check(a._Begin != NULL && memcmp(a._Begin, after_append, sizeof(after_append)) == 0,
          "append bytes");
    ArrayShrink(&a, sizeof(second));
    check(a._Used == sizeof(first), "shrink used");
    check(memcmp(a._Begin, first, sizeof(first)) == 0, "shrink bytes");
    check(ArrayInsert(&a, 0, head, sizeof(head), 0) != 0, "insert head");
    check(a._Used == sizeof(head) + sizeof(first), "insert used");
    check(memcmp(a._Begin, after_insert, sizeof(head) + sizeof(first)) == 0, "insert bytes");
    ArrayClear(&a);

    ArrayInit(&a);
    check(ArrayAppendStr(&a, T("ab"), 0, 0) != 0, "appendstr ab");
    check(a._Used == 3 * sizeof(tchar_t), "appendstr ab used");
    check(ArrayAppendStr(&a, T("cd"), 1, 0) != 0, "appendstr merge");
    merged = T("abcd");
    check(a._Used == 5 * sizeof(tchar_t), "appendstr merge used");
    check(a._Begin != NULL && memcmp(a._Begin, merged, 5 * sizeof(tchar_t)) == 0,
          "appendstr merge bytes");
    ArrayClear(&a);
}

static void test_append_resize_reject(void)
{
    array a;
    uint8_t first[] = {1, 2, 3, 4};
    size_t used;

    ArrayInit(&a);
    check(ArrayAppend(&a, first, sizeof(first), 0) != 0, "seed append");
    used = a._Used;

    check(ArrayAppend(&a, first, SIZE_MAX, 0) == 0, "append SIZE_MAX");
    check(a._Used == used, "append SIZE_MAX used");
    check(memcmp(a._Begin, first, sizeof(first)) == 0, "append SIZE_MAX bytes");

    check(ArrayAppend(&a, first, SIZE_MAX - used + 1, 0) == 0, "append wrap");
    check(a._Used == used, "append wrap used");
    check(memcmp(a._Begin, first, sizeof(first)) == 0, "append wrap bytes");

    check(ArrayResize(&a, SIZE_MAX, 0) == 0, "resize SIZE_MAX");
    check(a._Used == used, "resize SIZE_MAX used");
    check(memcmp(a._Begin, first, sizeof(first)) == 0, "resize SIZE_MAX bytes");

    check(ArrayInsert(&a, 0, first, SIZE_MAX, 0) == 0, "insert SIZE_MAX");
    check(a._Used == used, "insert SIZE_MAX used");
    check(memcmp(a._Begin, first, sizeof(first)) == 0, "insert SIZE_MAX bytes");

    ArrayClear(&a);
}

static void test_memheap_and_realloc(void)
{
    array heap;
    array grown;
    uint8_t payload[32];
    uint8_t tail[32];
    size_t used;

    memset(payload, 0x5A, sizeof(payload));
    memset(tail, 0xA5, sizeof(tail));

    ArrayInitEx(&heap, MemHeap_GetDefault());
    check(ArrayResize(&heap, SIZE_MAX, 1) == 0, "memheap resize SIZE_MAX");
    check(heap._Used == 0, "memheap used stays 0");
    check(ArrayAppend(&heap, payload, sizeof(payload), 0) != 0, "memheap append");
    check(heap._Used == sizeof(payload), "memheap append used");
    check(heap._Begin != NULL && memcmp(heap._Begin, payload, sizeof(payload)) == 0,
          "memheap append bytes");
    used = heap._Used;
    check(ArrayResize(&heap, SIZE_MAX, 1) == 0, "memheap resize after grow");
    check(heap._Used == used, "memheap grow used");
    check(memcmp(heap._Begin, payload, sizeof(payload)) == 0, "memheap grow bytes");
    ArrayClear(&heap);

    ArrayInit(&grown);
    check(ArrayAppend(&grown, payload, sizeof(payload), 0) != 0, "heap first block");
    check(ArrayResize(&grown, sizeof(payload) + sizeof(tail), 0) != 0, "heap realloc grow");
    memcpy(grown._Begin + sizeof(payload), tail, sizeof(tail));
    used = grown._Used;
    /* Align 1 keeps SizeAlign from wrapping, so the next grow is the realloc path. */
    check(ArrayResize(&grown, SIZE_MAX, 1) == 0, "realloc SIZE_MAX");
    check(grown._Used == used, "realloc used");
    check(memcmp(grown._Begin, payload, sizeof(payload)) == 0, "realloc prefix");
    check(memcmp(grown._Begin + sizeof(payload), tail, sizeof(tail)) == 0, "realloc tail");
    ArrayClear(&grown);
}

static void test_fifo(void)
{
    cc_fifo fifo;
    uint8_t msg[] = {0x11, 0x22, 0x33, 0x44};
    uint8_t *out;

    Fifo_Init(&fifo);
    out = Fifo_Write(&fifo, msg, sizeof(msg), 0);
    check(out != NULL, "fifo write");
    check(out != NULL && memcmp(out, msg, sizeof(msg)) == 0, "fifo bytes");
    check(Fifo_Write(&fifo, msg, SIZE_MAX, 0) == NULL, "fifo SIZE_MAX");
    check(fifo._Read == 0, "fifo read unchanged");
    check(fifo._Base._Used == sizeof(msg), "fifo used unchanged");
    check(FIFO_SIZE(fifo) == sizeof(msg), "fifo readable size");
    check(memcmp(FIFO_BEGIN(fifo), msg, sizeof(msg)) == 0, "fifo still readable");
    Fifo_Clear(&fifo);
}

int main(void)
{
    test_normal_append_insert();
    test_append_resize_reject();
    test_memheap_and_realloc();
    test_fifo();
    if (failures)
    {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("array_overflow_test passed\n");
    return 0;
}
