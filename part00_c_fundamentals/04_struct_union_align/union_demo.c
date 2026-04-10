/*
 * union_demo.c - Demonstrates union: overlapping storage, type punning,
 *                tagged union pattern, and endianness detection.
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o union_demo union_demo.c
 * Usage: ./union_demo
 */

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

/* ===================================================================
 * 1. Basic union - overlapping storage
 * =================================================================== */

union basic_union {
    int    as_int;
    float  as_float;
    char   as_bytes[4];
};

/* ===================================================================
 * 2. Type punning - view float bits as integer
 *    (C99 explicitly allows type punning through unions)
 * =================================================================== */

union float_bits {
    float    f;
    uint32_t u;
};

static void print_float_bits(float value)
{
    union float_bits fb;
    fb.f = value;

    printf("  float %.6f = 0x%08X\n", fb.f, fb.u);
    printf("    sign: %u\n", (fb.u >> 31) & 1);
    printf("    exponent: %u (biased), %d (unbiased)\n",
           (fb.u >> 23) & 0xFF, (int)((fb.u >> 23) & 0xFF) - 127);
    printf("    mantissa: 0x%06X\n", fb.u & 0x7FFFFF);
}

/* ===================================================================
 * 3. Tagged union (discriminated union / variant type)
 * =================================================================== */

enum value_type {
    VAL_INT,
    VAL_DOUBLE,
    VAL_STRING,
};

struct variant {
    enum value_type type;
    union {
        int     i;
        double  d;
        char    s[64];
    } data;
};

static struct variant make_int_variant(int value)
{
    struct variant v;
    v.type = VAL_INT;
    v.data.i = value;
    return v;
}

static struct variant make_double_variant(double value)
{
    struct variant v;
    v.type = VAL_DOUBLE;
    v.data.d = value;
    return v;
}

static struct variant make_string_variant(const char *value)
{
    struct variant v;
    v.type = VAL_STRING;
    snprintf(v.data.s, sizeof(v.data.s), "%s", value);
    return v;
}

static void print_variant(const struct variant *v)
{
    switch (v->type) {
    case VAL_INT:
        printf("  Variant(int): %d\n", v->data.i);
        break;
    case VAL_DOUBLE:
        printf("  Variant(double): %.6f\n", v->data.d);
        break;
    case VAL_STRING:
        printf("  Variant(string): \"%s\"\n", v->data.s);
        break;
    default:
        printf("  Variant(unknown type %d)\n", v->type);
        break;
    }
}

/* ===================================================================
 * 4. Endianness detection using union
 * =================================================================== */

union endian_detector {
    uint32_t word;
    uint8_t  bytes[4];
};

static const char *detect_endianness(void)
{
    union endian_detector ed;
    ed.word = 0x01020304;

    /*
     * If the lowest address (bytes[0]) contains the most significant byte
     * (0x01), then it is big-endian. If it contains the least significant
     * byte (0x04), it is little-endian.
     */
    if (ed.bytes[0] == 0x01) {
        return "Big-Endian";
    } else if (ed.bytes[0] == 0x04) {
        return "Little-Endian";
    } else {
        return "Unknown (mixed-endian?)";
    }
}

/* ===================================================================
 * 5. Union for raw byte access
 * =================================================================== */

union ipv4_addr {
    uint32_t addr;
    uint8_t  octets[4];
};

static void print_ipv4(uint32_t addr_host_order)
{
    union ipv4_addr ip;
    ip.addr = addr_host_order;

    /*
     * On little-endian systems, octets[0] is the least significant byte.
     * For display in dotted-decimal (network byte order), we might need
     * to reverse. Here we show the raw memory layout.
     */
    printf("  IP 0x%08X in memory: %u.%u.%u.%u\n",
           ip.addr, ip.octets[0], ip.octets[1],
           ip.octets[2], ip.octets[3]);
}

/* ===================================================================
 * 6. Print raw bytes of a memory region
 * =================================================================== */

static void print_bytes(const char *label, const void *ptr, size_t size)
{
    const uint8_t *bytes = (const uint8_t *)ptr;
    printf("  %s (%zu bytes): ", label, size);
    for (size_t i = 0; i < size; i++) {
        printf("%02X ", bytes[i]);
    }
    printf("\n");
}

/* =================================================================== */

int main(void)
{
    /* ----- Section 1: Basic union - shared storage ----------------- */
    printf("=== 1. Basic union - overlapping storage ===\n");

    union basic_union u;
    printf("  sizeof(union basic_union) = %zu\n", sizeof(u));
    printf("    sizeof(int)   = %zu\n", sizeof(int));
    printf("    sizeof(float) = %zu\n", sizeof(float));
    printf("    sizeof(char[4]) = %zu\n", sizeof(u.as_bytes));
    printf("  All members share the SAME memory at address %p\n", (void *)&u);

    /* Write as int, then read as different types */
    u.as_int = 0x41424344;  /* 'A', 'B', 'C', 'D' in ASCII */
    printf("\n  After setting as_int = 0x41424344:\n");
    printf("    as_int   = 0x%08X (%d)\n", u.as_int, u.as_int);
    printf("    as_float = %f\n", u.as_float);
    printf("    as_bytes = '%c' '%c' '%c' '%c'\n",
           u.as_bytes[0], u.as_bytes[1], u.as_bytes[2], u.as_bytes[3]);

    print_bytes("raw memory", &u, sizeof(u));

    printf("\n");

    /* ----- Section 2: Type punning - view float as bits ------------ */
    printf("=== 2. Type punning (float -> bits) ===\n");

    printf("  IEEE 754 breakdown of common float values:\n\n");
    print_float_bits(1.0f);
    printf("\n");
    print_float_bits(-1.0f);
    printf("\n");
    print_float_bits(3.14f);
    printf("\n");
    print_float_bits(0.0f);
    printf("\n");

    /* Demonstrate NaN and Infinity */
    print_float_bits(INFINITY);
    printf("\n");
    print_float_bits(NAN);

    printf("\n");

    /* ----- Section 3: Tagged union / variant ----------------------- */
    printf("=== 3. Tagged union (variant type) ===\n");

    printf("  sizeof(struct variant) = %zu\n", sizeof(struct variant));

    struct variant values[] = {
        make_int_variant(42),
        make_double_variant(3.141592653589793),
        make_string_variant("Hello, system programming!"),
    };

    size_t count = sizeof(values) / sizeof(values[0]);
    for (size_t i = 0; i < count; i++) {
        print_variant(&values[i]);
    }

    printf("\n");

    /* ----- Section 4: Endianness detection ------------------------- */
    printf("=== 4. Endianness detection ===\n");

    printf("  This system is: %s\n", detect_endianness());

    union endian_detector ed;
    ed.word = 0x01020304;
    printf("  word = 0x%08X\n", ed.word);
    printf("  bytes[0] = 0x%02X (address %p)\n", ed.bytes[0], (void *)&ed.bytes[0]);
    printf("  bytes[1] = 0x%02X (address %p)\n", ed.bytes[1], (void *)&ed.bytes[1]);
    printf("  bytes[2] = 0x%02X (address %p)\n", ed.bytes[2], (void *)&ed.bytes[2]);
    printf("  bytes[3] = 0x%02X (address %p)\n", ed.bytes[3], (void *)&ed.bytes[3]);

    printf("\n");

    /* ----- Section 5: Union for raw byte access -------------------- */
    printf("=== 5. Union for raw byte access (IPv4 example) ===\n");

    print_ipv4(0xC0A80001);  /* 192.168.0.1 in big-endian */
    print_ipv4(0x7F000001);  /* 127.0.0.1 in big-endian */

    printf("\n");

    /* ----- Section 6: Union size and alignment --------------------- */
    printf("=== 6. Union size and alignment ===\n");

    union mixed {
        char   c;
        int    i;
        double d;
        char   arr[20];
    };

    printf("  sizeof(union mixed) = %zu\n", sizeof(union mixed));
    printf("    sizeof(char)     = %zu\n", sizeof(char));
    printf("    sizeof(int)      = %zu\n", sizeof(int));
    printf("    sizeof(double)   = %zu\n", sizeof(double));
    printf("    sizeof(char[20]) = %zu\n", (size_t)20);
    printf("  Note: sizeof(union) = max member size, rounded up for alignment\n");
    printf("  Here: max(1, 4, 8, 20) = 20, rounded to 24 for 8-byte alignment\n");

    printf("\n");

    /* ----- Section 7: Anonymous union (C11) ------------------------ */
    printf("=== 7. Anonymous union (C11) ===\n");

    struct event {
        int type;
        union {
            int    key_code;     /* for keyboard events */
            struct {
                int x, y;
            } mouse_pos;         /* for mouse events */
            char   text[32];     /* for text events */
        };  /* anonymous union - members accessed directly */
    };

    struct event e;
    e.type = 1;
    e.mouse_pos.x = 100;
    e.mouse_pos.y = 200;
    printf("  Event type=%d, mouse=(%d, %d)\n", e.type, e.mouse_pos.x, e.mouse_pos.y);

    e.type = 0;
    e.key_code = 65;  /* 'A' */
    printf("  Event type=%d, key_code=%d\n", e.type, e.key_code);

    e.type = 2;
    snprintf(e.text, sizeof(e.text), "hello");
    printf("  Event type=%d, text=\"%s\"\n", e.type, e.text);

    printf("\n=== Done ===\n");
    return 0;
}
