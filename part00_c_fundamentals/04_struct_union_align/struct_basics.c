/*
 * struct_basics.c - Demonstrates struct declaration, initialization,
 *                   nested structs, struct pointers, and passing structs
 *                   to functions (by value vs by pointer).
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o struct_basics struct_basics.c
 * Usage: ./struct_basics
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* ===================================================================
 * 1. Basic struct definition and initialization
 * =================================================================== */

struct point {
    int x;
    int y;
};

/* Typedef for cleaner syntax */
typedef struct {
    char   name[64];
    int    age;
    double height;  /* in meters */
} person_t;

/* ===================================================================
 * 2. Nested struct
 * =================================================================== */

struct rectangle {
    struct point top_left;
    struct point bottom_right;
};

/* ===================================================================
 * 3. Struct with flexible array member (C99)
 * =================================================================== */

struct packet {
    uint32_t length;
    uint8_t  data[];  /* flexible array member - must be last */
};

/* ===================================================================
 * 4. Passing struct by value (creates a copy)
 * =================================================================== */

static struct point translate_by_value(struct point p, int dx, int dy)
{
    /* p is a local copy; modifying it does NOT affect the caller's original */
    p.x += dx;
    p.y += dy;
    return p;  /* return the modified copy */
}

/* ===================================================================
 * 5. Passing struct by pointer (modifies original)
 * =================================================================== */

static void translate_in_place(struct point *p, int dx, int dy)
{
    /* p points to the caller's struct; modifications are visible to caller */
    p->x += dx;
    p->y += dy;
}

/* ===================================================================
 * 6. Print helpers
 * =================================================================== */

static void print_point(const char *label, const struct point *p)
{
    printf("  %s: (%d, %d)\n", label, p->x, p->y);
}

static void print_person(const person_t *p)
{
    printf("  Name: %s, Age: %d, Height: %.2f m\n", p->name, p->age, p->height);
}

static void print_rectangle(const char *label, const struct rectangle *r)
{
    printf("  %s: top_left=(%d,%d), bottom_right=(%d,%d)\n",
           label, r->top_left.x, r->top_left.y,
           r->bottom_right.x, r->bottom_right.y);
}

static int rectangle_area(const struct rectangle *r)
{
    int width  = abs(r->bottom_right.x - r->top_left.x);
    int height = abs(r->bottom_right.y - r->top_left.y);
    return width * height;
}

/* =================================================================== */

int main(void)
{
    /* ----- Section 1: Basic declaration and initialization ---------- */
    printf("=== 1. Basic struct initialization ===\n");

    /* Method 1: Member-by-member assignment */
    struct point p1;
    p1.x = 10;
    p1.y = 20;
    print_point("p1 (member-wise)", &p1);

    /* Method 2: Initializer list */
    struct point p2 = { 30, 40 };
    print_point("p2 (initializer list)", &p2);

    /* Method 3: Designated initializers (C99) - order-independent */
    struct point p3 = { .y = 60, .x = 50 };
    print_point("p3 (designated init)", &p3);

    /* Method 4: Compound literal (C99) */
    struct point *p4 = &(struct point){ 70, 80 };
    print_point("p4 (compound literal)", p4);

    /* Zero initialization - all members set to 0 */
    struct point p5 = { 0 };
    print_point("p5 (zero-init)", &p5);

    printf("\n");

    /* ----- Section 2: Typedef struct ------------------------------- */
    printf("=== 2. Typedef struct ===\n");

    person_t alice = {
        .name   = "Alice",
        .age    = 30,
        .height = 1.65,
    };
    print_person(&alice);

    /* Struct assignment: copies all members */
    person_t bob = alice;
    snprintf(bob.name, sizeof(bob.name), "Bob");
    bob.age = 25;
    bob.height = 1.80;
    print_person(&bob);

    /* Verify alice is unchanged after assignment (deep copy for fixed arrays) */
    printf("  Alice after copy to Bob: ");
    print_person(&alice);

    printf("\n");

    /* ----- Section 3: Nested struct -------------------------------- */
    printf("=== 3. Nested struct ===\n");

    struct rectangle rect = {
        .top_left     = { .x = 0, .y = 10 },
        .bottom_right = { .x = 5, .y = 0  },
    };
    print_rectangle("rect", &rect);
    printf("  Area: %d\n", rectangle_area(&rect));

    /* Accessing nested members */
    printf("  rect.top_left.x = %d\n", rect.top_left.x);

    printf("\n");

    /* ----- Section 4: Struct pointer and -> operator --------------- */
    printf("=== 4. Struct pointer (-> operator) ===\n");

    struct point origin = { 0, 0 };
    struct point *ptr = &origin;

    /* The -> operator dereferences the pointer and accesses the member */
    printf("  ptr->x = %d (same as (*ptr).x = %d)\n", ptr->x, (*ptr).x);

    ptr->x = 100;
    ptr->y = 200;
    print_point("origin after ptr modification", &origin);

    printf("\n");

    /* ----- Section 5: Pass by value vs pass by pointer ------------- */
    printf("=== 5. Pass by value vs pass by pointer ===\n");

    struct point src = { 10, 20 };
    print_point("src before translate_by_value", &src);

    /* By value: src is NOT modified */
    struct point translated = translate_by_value(src, 5, 5);
    print_point("src after translate_by_value", &src);        /* unchanged */
    print_point("translated (return value)", &translated);

    /* By pointer: src IS modified */
    translate_in_place(&src, 5, 5);
    print_point("src after translate_in_place", &src);        /* changed */

    printf("\n");

    /* ----- Section 6: Struct assignment (member-wise copy) --------- */
    printf("=== 6. Struct assignment ===\n");

    struct point a = { 1, 2 };
    struct point b;

    /* Simple assignment copies all members */
    b = a;
    printf("  After b = a:\n");
    print_point("a", &a);
    print_point("b", &b);

    /* Modifying b does not affect a */
    b.x = 999;
    printf("  After b.x = 999:\n");
    print_point("a", &a);
    print_point("b", &b);

    printf("\n");

    /* ----- Section 7: Struct comparison ----------------------------- */
    printf("=== 7. Struct comparison ===\n");

    struct point c = { 3, 4 };
    struct point d = { 3, 4 };

    /*
     * NOTE: You cannot compare structs with == or !=.
     *   if (c == d)  // COMPILE ERROR!
     *
     * You must compare member by member, or use memcmp (but beware of
     * padding bytes which may contain garbage and cause false negatives).
     */
    if (c.x == d.x && c.y == d.y) {
        printf("  c and d are equal (member-wise comparison)\n");
    }

    /*
     * memcmp works here because struct point has no padding on most
     * systems (two ints = 8 bytes, no padding needed).
     * WARNING: Don't rely on this for structs with padding!
     */
    if (memcmp(&c, &d, sizeof(struct point)) == 0) {
        printf("  c and d are equal (memcmp - use with caution)\n");
    }

    printf("\n");

    /* ----- Section 8: Flexible array member ------------------------ */
    printf("=== 8. Flexible array member ===\n");

    size_t data_len = 16;
    struct packet *pkt = malloc(sizeof(struct packet) + data_len);
    if (!pkt) {
        perror("malloc");
        return 1;
    }

    pkt->length = (uint32_t)data_len;
    for (size_t i = 0; i < data_len; i++) {
        pkt->data[i] = (uint8_t)(i * 2);
    }

    printf("  Packet length field: %u\n", pkt->length);
    printf("  Packet data: ");
    for (size_t i = 0; i < pkt->length; i++) {
        printf("%02x ", pkt->data[i]);
    }
    printf("\n");
    printf("  sizeof(struct packet) = %zu (does NOT include flexible array)\n",
           sizeof(struct packet));
    printf("  Actual allocated: %zu bytes\n", sizeof(struct packet) + data_len);

    free(pkt);

    printf("\n=== Done ===\n");
    return 0;
}
