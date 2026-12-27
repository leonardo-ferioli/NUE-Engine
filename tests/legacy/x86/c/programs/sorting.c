// Recursion, structures that are copied, comparisons through a pointer.
#include "programs.h"

typedef struct { i32 key; short second; u8 name[6]; } Item;
typedef int Compare(const Item*, const Item*);

static APART int by_key(const Item* a, const Item* b) { return a->key < b->key ? -1 : a->key > b->key; }
static APART int by_second(const Item* a, const Item* b) { return a->second != b->second ? a->second - b->second : by_key(b, a); }
static APART int by_name(const Item* a, const Item* b) {
    for (int n = 0; n < 6; ++n) if (a->name[n] != b->name[n]) return a->name[n] < b->name[n] ? -1 : 1;
    return by_key(a, b);
}

static void swap(Item* a, Item* b) { const Item t = *a; *a = *b; *b = t; }
static APART void quick(Item* a, i32 low, i32 high, Compare* compare) {
    while (low < high) {
        const Item pivot = a[(low + high) / 2];
        i32 i = low, j = high;
        while (i <= j) {
            while (compare(&a[i], &pivot) < 0) ++i;
            while (compare(&a[j], &pivot) > 0) --j;
            if (i <= j) swap(&a[i++], &a[j--]);
        }
        if (j - low < high - i) { quick(a, low, j, compare); low = i; }
        else { quick(a, i, high, compare); high = j; }
    }
}
static APART void sift(u32* a, i32 root, i32 end) {
    for (i32 child; (child = 2 * root + 1) < end; root = child) {
        if (child + 1 < end && a[child] < a[child + 1]) ++child;
        if (a[root] >= a[child]) return;
        const u32 t = a[root]; a[root] = a[child]; a[child] = t;
    }
}
static APART void heap(u32* a, i32 n) {
    for (i32 start = n / 2 - 1; start >= 0; --start) sift(a, start, n);
    for (i32 end = n - 1; end > 0; --end) { const u32 t = a[end]; a[end] = a[0]; a[0] = t; sift(a, 0, end); }
}
static APART void merge(i32* a, i32* room, i32 n) {
    if (n < 2) return;
    const i32 half = n / 2;
    merge(a, room, half);
    merge(a + half, room, n - half);
    for (i32 n1 = 0; n1 < half; ++n1) room[n1] = a[n1];
    for (i32 i = 0, j = half, k = 0; i < half;) a[k++] = j < n && a[j] < room[i] ? a[j++] : room[i++];
}
static APART i32 find(const i32* a, i32 n, i32 key) {
    i32 low = 0;
    while (n) { const i32 half = n / 2; if (a[low + half] < key) { low += half + 1; n -= half + 1; } else n = half; }
    return low;
}

void sorting(void) {
    static Item items[300];
    static u32 words[257];
    static i32 numbers[1000], room[1000];
    static Compare* const orders[] = {by_key, by_second, by_name};
    Random r = {77};
    for (i32 n = 0; n < COUNT(items); ++n) {
        items[n].key = (i32)next_random(&r);
        items[n].second = (short)(next_random(&r) & 0x801F);
        for (int k = 0; k < 6; ++k) items[n].name[k] = (u8)('a' + next_random(&r) % 3);
    }
    for (i32 order = 0; order < COUNT(orders); ++order) {
        quick(items, 0, COUNT(items) - 1, orders[order]);
        u32 h = 0;
        i32 wrong = 0;
        for (i32 n = 0; n < COUNT(items); ++n) {
            h = h * 31 + (u32)items[n].key;
            if (n && orders[order](&items[n - 1], &items[n]) > 0) ++wrong;
        }
        put_line("items", h);
        put_line("wrong", (u32)wrong);
    }
    for (i32 n = 0; n < COUNT(words); ++n) words[n] = next_random(&r);
    heap(words, COUNT(words));
    for (i32 n = 0; n < COUNT(words); n += 16) put_line("word", words[n]);
    for (i32 n = 0; n < COUNT(numbers); ++n) numbers[n] = (i32)next_random(&r) >> 12;
    merge(numbers, room, COUNT(numbers));
    for (i32 n = 0; n < COUNT(numbers); n += 99) { put_number(numbers[n]); put_char(' '); put_number(find(numbers, COUNT(numbers), numbers[n])); put_char('\n'); }
}
