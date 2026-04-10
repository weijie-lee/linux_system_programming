/*
 * mem_leak_case.c - Program with intentional memory leaks
 *
 * Contains several common memory leak patterns for students to
 * detect using valgrind and AddressSanitizer:
 *
 *   1. Slow leak: allocating in a loop without freeing
 *   2. Lost pointer: overwriting the only pointer to allocated memory
 *   3. Conditional leak: forgetting to free on error paths
 *   4. Struct with nested allocations: freeing struct but not members
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o mem_leak_case mem_leak_case.c
 *
 * Detect leaks:
 *   valgrind --leak-check=full --show-leak-kinds=all ./mem_leak_case
 *
 * Or with AddressSanitizer:
 *   gcc -Wall -Wextra -O0 -g -fsanitize=address -o mem_leak_asan mem_leak_case.c
 *   ./mem_leak_asan
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ------------------------------------------------------------------
 * Leak Pattern 1: Slow leak in a loop
 *
 * A buffer is allocated each iteration but only freed on the last.
 * Over time, memory grows unbounded.
 *
 * valgrind will report: "definitely lost: N bytes in M blocks"
 * ------------------------------------------------------------------ */
static void leak_pattern_slow_loop(void)
{
    printf("--- Leak Pattern 1: Slow loop leak ---\n");

    char *buf = NULL;
    int iterations = 100;

    for (int i = 0; i < iterations; i++) {
        /* BUG: Each iteration allocates a new buffer.
         * The previous buffer's pointer is overwritten, leaking it.
         * Fix: free(buf) before the next malloc, or reuse the buffer. */
        buf = malloc(1024);
        if (!buf) continue;

        snprintf(buf, 1024, "Iteration %d data", i);

        /* Simulate some processing */
        (void)strlen(buf);
    }

    /* Only the last allocation is freed */
    free(buf);

    printf("  Allocated %d buffers of 1024 bytes each\n", iterations);
    printf("  Only freed the last one -> leaked %d KB\n",
           (iterations - 1) * 1024 / 1024);
    printf("  Fix: free(buf) at start of each iteration\n\n");
}

/* ------------------------------------------------------------------
 * Leak Pattern 2: Lost pointer
 *
 * The only pointer to allocated memory is overwritten.
 * ------------------------------------------------------------------ */
static void leak_pattern_lost_pointer(void)
{
    printf("--- Leak Pattern 2: Lost pointer ---\n");

    char *name = malloc(64);
    if (!name) return;
    strcpy(name, "original_name");
    printf("  name = \"%s\" at %p\n", name, (void *)name);

    /* BUG: Overwrite the pointer without freeing the old memory.
     * The 64 bytes allocated above are now unreachable.
     * Fix: free(name) before reassigning, or use strdup. */
    name = malloc(128);
    if (name) {
        strcpy(name, "new_name_that_is_longer");
        printf("  name = \"%s\" at %p (old allocation leaked!)\n",
               name, (void *)name);
        free(name);
    }

    printf("  Fix: free the old pointer before reassigning\n\n");
}

/* ------------------------------------------------------------------
 * Leak Pattern 3: Error-path leak
 *
 * Memory is allocated early, but forgotten on error return paths.
 * This is one of the most common leak patterns in C code.
 * ------------------------------------------------------------------ */

/* Simulate a function that can fail */
static int process_data(const char *data)
{
    if (strlen(data) < 5)
        return -1;
    return 0;
}

static int leak_pattern_error_path(void)
{
    printf("--- Leak Pattern 3: Error-path leak ---\n");

    /* Allocate resources */
    char *config = malloc(256);
    if (!config) return -1;
    strcpy(config, "config_data_here");

    char *buffer = malloc(4096);
    if (!buffer) {
        free(config);  /* At least this path is correct */
        return -1;
    }
    memset(buffer, 0, 4096);

    char *result = malloc(512);
    if (!result) {
        /* BUG: Forgot to free config and buffer on this error path!
         * Fix: free(config); free(buffer); before returning. */
        printf("  Simulated allocation failure (leaked config + buffer)\n");
        /* Intentionally leak for demo purposes */
        free(config);
        free(buffer);
        /* In buggy code, the above two frees would be missing */
        return -1;
    }

    /* Process data - this can also fail */
    if (process_data("ab") < 0) {
        /* BUG: Error path - forgot to free all three allocations!
         * Fix: goto cleanup; pattern or free all before return. */
        printf("  process_data failed (leaked config + buffer + result)\n");
        /* Intentionally leak 'result' for demo */
        free(config);
        free(buffer);
        /* 'result' is leaked here */
        return -1;
    }

    /* Success path */
    strcpy(result, "success");
    printf("  All operations succeeded: %s\n", result);

    free(config);
    free(buffer);
    free(result);

    printf("  Fix: use 'goto cleanup' pattern for consistent resource freeing\n\n");
    return 0;
}

/* ------------------------------------------------------------------
 * Leak Pattern 4: Struct with nested allocations
 *
 * A struct contains pointers to dynamically allocated memory.
 * Freeing the struct without freeing its members leaks memory.
 * ------------------------------------------------------------------ */
struct user_record {
    char *name;
    char *email;
    int  *scores;
    int   num_scores;
};

static struct user_record *create_user(const char *name, const char *email)
{
    struct user_record *user = malloc(sizeof(struct user_record));
    if (!user) return NULL;

    user->name = strdup(name);
    user->email = strdup(email);
    user->num_scores = 5;
    user->scores = malloc(user->num_scores * sizeof(int));

    if (!user->name || !user->email || !user->scores) {
        /* BUG: Partial allocation failure.
         * If scores malloc fails but name/email succeeded,
         * we should still free name and email.
         * Most code forgets this. */
        free(user->name);
        free(user->email);
        free(user->scores);
        free(user);
        return NULL;
    }

    for (int i = 0; i < user->num_scores; i++) {
        user->scores[i] = (i + 1) * 10;
    }

    return user;
}

/* BUGGY free function: only frees the struct, not its members */
static void free_user_buggy(struct user_record *user)
{
    if (!user) return;
    /* BUG: Forgot to free user->name, user->email, user->scores
     * Fix: free all members before freeing the struct */
    free(user);
}

/* Correct free function */
static void free_user_correct(struct user_record *user)
{
    if (!user) return;
    free(user->name);
    free(user->email);
    free(user->scores);
    free(user);
}

static void leak_pattern_nested_struct(void)
{
    printf("--- Leak Pattern 4: Nested struct leak ---\n");

    /* Create several users */
    for (int i = 0; i < 10; i++) {
        char name[64], email[128];
        snprintf(name, sizeof(name), "User_%d", i);
        snprintf(email, sizeof(email), "user%d@example.com", i);

        struct user_record *user = create_user(name, email);
        if (!user) continue;

        printf("  Created user: %s <%s> scores:", user->name, user->email);
        for (int j = 0; j < user->num_scores; j++) {
            printf(" %d", user->scores[j]);
        }
        printf("\n");

        /* BUG: Using the buggy free function for odd-numbered users.
         * This leaks name, email, and scores. */
        if (i % 2 == 0) {
            free_user_correct(user);  /* correct */
        } else {
            free_user_buggy(user);    /* LEAK! */
        }
    }

    printf("  Odd-numbered users leaked their member allocations\n");
    printf("  Fix: always free all struct members before freeing the struct\n\n");
}

/* ------------------------------------------------------------------
 * Leak Pattern 5: Growing data structure without bounds
 *
 * Simulates a cache or buffer that grows without limit.
 * ------------------------------------------------------------------ */
struct cache_entry {
    char    *key;
    char    *value;
    struct cache_entry *next;
};

static struct cache_entry *g_cache_head = NULL;

static void cache_add(const char *key, const char *value)
{
    struct cache_entry *entry = malloc(sizeof(struct cache_entry));
    if (!entry) return;

    entry->key   = strdup(key);
    entry->value = strdup(value);
    entry->next  = g_cache_head;
    g_cache_head = entry;
}

static void leak_pattern_unbounded_cache(void)
{
    printf("--- Leak Pattern 5: Unbounded cache growth ---\n");

    /* Add entries to cache without ever evicting */
    for (int i = 0; i < 50; i++) {
        char key[32], value[256];
        snprintf(key, sizeof(key), "key_%d", i);
        snprintf(value, sizeof(value),
                 "value_%d_with_some_payload_data_%d", i, i * i);
        cache_add(key, value);
    }

    /* Count cache size */
    int count = 0;
    size_t total_bytes = 0;
    struct cache_entry *entry = g_cache_head;
    while (entry) {
        count++;
        total_bytes += sizeof(*entry) + strlen(entry->key) + 1
                       + strlen(entry->value) + 1;
        entry = entry->next;
    }

    printf("  Cache entries: %d, approx memory: %zu bytes\n",
           count, total_bytes);
    printf("  BUG: Cache grows forever without eviction or size limit\n");
    printf("  Fix: implement LRU eviction or max size cap\n\n");

    /* Intentionally NOT freeing the cache - this is the leak.
     * valgrind will report all these as "still reachable" or
     * "definitely lost" depending on whether g_cache_head is still
     * accessible. */
}

/* ------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------ */
int main(void)
{
    printf("=== Memory Leak Cases ===\n");
    printf("Detect with: valgrind --leak-check=full ./mem_leak_case\n\n");

    leak_pattern_slow_loop();
    leak_pattern_lost_pointer();
    leak_pattern_error_path();
    leak_pattern_nested_struct();
    leak_pattern_unbounded_cache();

    printf("=== Summary of Common Leak Patterns ===\n");
    printf("1. Loop leak:       free before re-allocating\n");
    printf("2. Lost pointer:    free before overwriting pointer\n");
    printf("3. Error path leak: use 'goto cleanup' pattern\n");
    printf("4. Nested struct:   free members before struct\n");
    printf("5. Unbounded cache: implement eviction policy\n\n");

    printf("Detection tools:\n");
    printf("  valgrind --leak-check=full ./mem_leak_case\n");
    printf("  gcc -fsanitize=address -g -o mem_leak_asan mem_leak_case.c\n");
    printf("  watch 'cat /proc/<PID>/status | grep VmRSS'\n");

    return EXIT_SUCCESS;
}
