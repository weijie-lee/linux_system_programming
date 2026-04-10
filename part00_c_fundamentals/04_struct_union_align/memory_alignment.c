/*
 * memory_alignment.c - Demonstrates memory alignment: sizeof with different
 *                      member ordering, offsetof to reveal padding, packed
 *                      attribute effect, _Alignof/_Alignas (C11).
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o memory_alignment memory_alignment.c
 * Usage: ./memory_alignment
 */

#include <stdio.h>
#include <stddef.h>   /* offsetof */
#include <stdint.h>
#include <stdalign.h> /* alignof, alignas (C11 macros for _Alignof, _Alignas) */

/* ===================================================================
 * Helper: print raw bytes of a memory region
 * =================================================================== */

static void print_bytes(const char *label, const void *ptr, size_t size)
{
    const uint8_t *bytes = (const uint8_t *)ptr;
    printf("  %s (%zu bytes):\n    ", label, size);
    for (size_t i = 0; i < size; i++) {
        printf("%02X ", bytes[i]);
        if ((i + 1) % 16 == 0 && i + 1 < size) {
            printf("\n    ");
        }
    }
    printf("\n");
}

/* ===================================================================
 * 1. Same members, different ordering -> different sizes
 * =================================================================== */

/* Bad ordering: members cause maximum padding */
struct bad_order {
    char   a;     /* 1 byte + 7 padding */
    double b;     /* 8 bytes */
    char   c;     /* 1 byte + 3 padding */
    int    d;     /* 4 bytes */
    char   e;     /* 1 byte + 1 padding */
    short  f;     /* 2 bytes + 4 padding */
};
/* Expected: 32 bytes on 64-bit */

/* Good ordering: members sorted by decreasing alignment */
struct good_order {
    double b;     /* 8 bytes */
    int    d;     /* 4 bytes */
    short  f;     /* 2 bytes */
    char   a;     /* 1 byte */
    char   c;     /* 1 byte */
    char   e;     /* 1 byte + 7 padding to round to multiple of 8 */
};
/* Expected: 24 bytes on 64-bit */

/* Optimal: minimal waste */
struct optimal_order {
    double b;     /* 8 bytes */
    int    d;     /* 4 bytes */
    short  f;     /* 2 bytes */
    char   a;     /* 1 byte */
    char   c;     /* 1 byte */
    char   e;     /* 1 byte + 7 padding */
};
/* Same as good_order - both are 24 bytes */

/* ===================================================================
 * 2. Packed struct - no padding
 * =================================================================== */

struct __attribute__((packed)) packed_version {
    char   a;
    double b;
    char   c;
    int    d;
    char   e;
    short  f;
};
/* Expected: 1+8+1+4+1+2 = 17 bytes */

/* ===================================================================
 * 3. Custom alignment
 * =================================================================== */

struct __attribute__((aligned(64))) cache_aligned {
    int    data[4];
    double value;
};
/* Size rounded up to multiple of 64 */

/* ===================================================================
 * 4. Nested struct alignment
 * =================================================================== */

struct inner {
    char a;
    int  b;
};

struct outer {
    char         x;
    struct inner y;   /* inner requires 4-byte alignment */
    char         z;
};

/* ===================================================================
 * 5. Pragma pack demonstration
 * =================================================================== */

#pragma pack(push, 1)
struct pragma_packed {
    char   a;
    int    b;
    double c;
    short  d;
};
#pragma pack(pop)

#pragma pack(push, 2)
struct pragma_pack2 {
    char   a;
    int    b;
    double c;
    short  d;
};
#pragma pack(pop)

/* ===================================================================
 * 6. Common interview struct
 * =================================================================== */

struct quiz_a {
    char  a;
    int   b;
    short c;
};

struct quiz_b {
    int   b;
    short c;
    char  a;
};

struct quiz_c {
    char  a;
    short c;
    int   b;
};

/* =================================================================== */

int main(void)
{
    /* ----- Section 1: Member ordering affects size ------------------ */
    printf("=== 1. Member ordering affects struct size ===\n");
    printf("  All structs contain: char, double, char, int, char, short\n");
    printf("  (same types, different ordering)\n\n");

    printf("  struct bad_order:     sizeof = %zu\n", sizeof(struct bad_order));
    printf("  struct good_order:    sizeof = %zu\n", sizeof(struct good_order));
    printf("  struct optimal_order: sizeof = %zu\n", sizeof(struct optimal_order));
    printf("  Savings: %zu bytes just by reordering!\n",
           sizeof(struct bad_order) - sizeof(struct good_order));

    printf("\n");

    /* ----- Section 2: offsetof reveals padding --------------------- */
    printf("=== 2. offsetof reveals padding (bad_order) ===\n");

    printf("  Member      Offset  Size  Padding_After\n");
    printf("  ------      ------  ----  -------------\n");

    size_t off_a = offsetof(struct bad_order, a);
    size_t off_b = offsetof(struct bad_order, b);
    size_t off_c = offsetof(struct bad_order, c);
    size_t off_d = offsetof(struct bad_order, d);
    size_t off_e = offsetof(struct bad_order, e);
    size_t off_f = offsetof(struct bad_order, f);

    printf("  a (char)    %4zu    %3zu   %zu\n", off_a, sizeof(char),   off_b - off_a - sizeof(char));
    printf("  b (double)  %4zu    %3zu   %zu\n", off_b, sizeof(double), off_c - off_b - sizeof(double));
    printf("  c (char)    %4zu    %3zu   %zu\n", off_c, sizeof(char),   off_d - off_c - sizeof(char));
    printf("  d (int)     %4zu    %3zu   %zu\n", off_d, sizeof(int),    off_e - off_d - sizeof(int));
    printf("  e (char)    %4zu    %3zu   %zu\n", off_e, sizeof(char),   off_f - off_e - sizeof(char));
    printf("  f (short)   %4zu    %3zu   %zu (tail padding)\n", off_f, sizeof(short),
           sizeof(struct bad_order) - off_f - sizeof(short));

    printf("\n  Visual layout (B=byte, .=padding):\n  ");
    struct bad_order bad_inst = { 'A', 1.5, 'B', 42, 'C', 7 };
    print_bytes("bad_order raw", &bad_inst, sizeof(bad_inst));

    printf("\n");

    /* ----- offsetof for good_order --------------------------------- */
    printf("=== 3. offsetof reveals less padding (good_order) ===\n");

    printf("  Member      Offset  Size\n");
    printf("  ------      ------  ----\n");
    printf("  b (double)  %4zu    %3zu\n", offsetof(struct good_order, b), sizeof(double));
    printf("  d (int)     %4zu    %3zu\n", offsetof(struct good_order, d), sizeof(int));
    printf("  f (short)   %4zu    %3zu\n", offsetof(struct good_order, f), sizeof(short));
    printf("  a (char)    %4zu    %3zu\n", offsetof(struct good_order, a), sizeof(char));
    printf("  c (char)    %4zu    %3zu\n", offsetof(struct good_order, c), sizeof(char));
    printf("  e (char)    %4zu    %3zu\n", offsetof(struct good_order, e), sizeof(char));

    struct good_order good_inst = { 1.5, 42, 7, 'A', 'B', 'C' };
    print_bytes("good_order raw", &good_inst, sizeof(good_inst));

    printf("\n");

    /* ----- Section 3: packed attribute ----------------------------- */
    printf("=== 4. __attribute__((packed)) ===\n");

    printf("  struct bad_order (normal):  sizeof = %zu\n", sizeof(struct bad_order));
    printf("  struct packed_version:      sizeof = %zu\n", sizeof(struct packed_version));
    printf("  Theoretical minimum: 1+8+1+4+1+2 = 17\n");

    struct packed_version pk = { 'A', 1.5, 'B', 42, 'C', 7 };
    print_bytes("packed raw", &pk, sizeof(pk));

    printf("\n  WARNING: packed structs may cause unaligned access.\n");
    printf("  On x86, unaligned access is slow but works.\n");
    printf("  On ARM/SPARC, it may cause a hardware fault!\n");

    printf("\n");

    /* ----- Section 4: _Alignof (C11) ------------------------------- */
    printf("=== 5. _Alignof / alignof (C11) ===\n");

    printf("  Alignment requirements of basic types:\n");
    printf("    alignof(char)      = %zu\n", alignof(char));
    printf("    alignof(short)     = %zu\n", alignof(short));
    printf("    alignof(int)       = %zu\n", alignof(int));
    printf("    alignof(long)      = %zu\n", alignof(long));
    printf("    alignof(long long) = %zu\n", alignof(long long));
    printf("    alignof(float)     = %zu\n", alignof(float));
    printf("    alignof(double)    = %zu\n", alignof(double));
    printf("    alignof(void *)    = %zu\n", alignof(void *));

    printf("\n  Alignment requirements of our structs:\n");
    printf("    alignof(struct bad_order)     = %zu\n", alignof(struct bad_order));
    printf("    alignof(struct good_order)    = %zu\n", alignof(struct good_order));
    printf("    alignof(struct packed_version)= %zu\n", alignof(struct packed_version));
    printf("    alignof(struct cache_aligned) = %zu\n", alignof(struct cache_aligned));

    printf("\n");

    /* ----- Section 5: _Alignas (C11) ------------------------------- */
    printf("=== 6. _Alignas / alignas (C11) ===\n");

    /* Align a variable to a specific boundary */
    alignas(16) int aligned_16 = 42;
    alignas(32) char buffer[64];

    printf("  alignas(16) int:  address = %p (mod 16 = %zu)\n",
           (void *)&aligned_16, (size_t)((uintptr_t)&aligned_16 % 16));
    printf("  alignas(32) char[64]: address = %p (mod 32 = %zu)\n",
           (void *)buffer, (size_t)((uintptr_t)buffer % 32));

    /* Cache-line aligned struct */
    struct cache_aligned ca = { .data = {1, 2, 3, 4}, .value = 3.14 };
    printf("  cache_aligned struct:\n");
    printf("    sizeof = %zu, alignof = %zu\n",
           sizeof(struct cache_aligned), alignof(struct cache_aligned));
    printf("    address = %p (mod 64 = %zu)\n",
           (void *)&ca, (size_t)((uintptr_t)&ca % 64));

    printf("\n");

    /* ----- Section 6: Nested struct alignment ---------------------- */
    printf("=== 7. Nested struct alignment ===\n");

    printf("  struct inner { char a; int b; }:\n");
    printf("    sizeof = %zu, alignof = %zu\n",
           sizeof(struct inner), alignof(struct inner));
    printf("    offsetof(a) = %zu, offsetof(b) = %zu\n",
           offsetof(struct inner, a), offsetof(struct inner, b));

    printf("  struct outer { char x; struct inner y; char z; }:\n");
    printf("    sizeof = %zu, alignof = %zu\n",
           sizeof(struct outer), alignof(struct outer));
    printf("    offsetof(x) = %zu\n", offsetof(struct outer, x));
    printf("    offsetof(y) = %zu\n", offsetof(struct outer, y));
    printf("    offsetof(z) = %zu\n", offsetof(struct outer, z));

    struct outer o = { 'X', { 'A', 99 }, 'Z' };
    print_bytes("outer raw", &o, sizeof(o));

    printf("\n");

    /* ----- Section 7: #pragma pack --------------------------------- */
    printf("=== 8. #pragma pack ===\n");

    printf("  Normal (no packing):    sizeof = %zu\n",
           sizeof(struct bad_order));

    printf("  #pragma pack(1):        sizeof = %zu\n",
           sizeof(struct pragma_packed));
    printf("    offsetof(a) = %zu\n", offsetof(struct pragma_packed, a));
    printf("    offsetof(b) = %zu\n", offsetof(struct pragma_packed, b));
    printf("    offsetof(c) = %zu\n", offsetof(struct pragma_packed, c));
    printf("    offsetof(d) = %zu\n", offsetof(struct pragma_packed, d));

    printf("  #pragma pack(2):        sizeof = %zu\n",
           sizeof(struct pragma_pack2));
    printf("    offsetof(a) = %zu\n", offsetof(struct pragma_pack2, a));
    printf("    offsetof(b) = %zu\n", offsetof(struct pragma_pack2, b));
    printf("    offsetof(c) = %zu\n", offsetof(struct pragma_pack2, c));
    printf("    offsetof(d) = %zu\n", offsetof(struct pragma_pack2, d));

    printf("\n");

    /* ----- Section 8: Classic interview questions ------------------- */
    printf("=== 9. Classic sizeof quiz ===\n");

    printf("  struct quiz_a { char a; int b; short c; }:\n");
    printf("    sizeof = %zu\n", sizeof(struct quiz_a));
    printf("    offsetof(a)=%zu, offsetof(b)=%zu, offsetof(c)=%zu\n",
           offsetof(struct quiz_a, a), offsetof(struct quiz_a, b),
           offsetof(struct quiz_a, c));

    printf("  struct quiz_b { int b; short c; char a; }:\n");
    printf("    sizeof = %zu\n", sizeof(struct quiz_b));
    printf("    offsetof(b)=%zu, offsetof(c)=%zu, offsetof(a)=%zu\n",
           offsetof(struct quiz_b, b), offsetof(struct quiz_b, c),
           offsetof(struct quiz_b, a));

    printf("  struct quiz_c { char a; short c; int b; }:\n");
    printf("    sizeof = %zu\n", sizeof(struct quiz_c));
    printf("    offsetof(a)=%zu, offsetof(c)=%zu, offsetof(b)=%zu\n",
           offsetof(struct quiz_c, a), offsetof(struct quiz_c, c),
           offsetof(struct quiz_c, b));

    printf("\n  Rule of thumb: sort members by decreasing size\n");
    printf("  to minimize padding.\n");

    printf("\n=== Done ===\n");
    return 0;
}
