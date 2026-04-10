/*
 * symbol_visibility.c - Demonstrates extern, static, and symbol table entries
 *
 * Demonstrates:
 *   - extern declarations (reference symbols defined elsewhere or here)
 *   - static at file scope (internal linkage)
 *   - How different declarations appear in nm and objdump output
 *   - Initialized vs uninitialized data placement (.data vs .bss)
 *   - const data placement (.rodata)
 *
 * Build:
 *   gcc -Wall -Wextra -std=c11 -O0 -g -o symbol_visibility symbol_visibility.c
 *
 * Examine with nm:
 *   nm symbol_visibility
 *   nm -n symbol_visibility    # sorted by address
 *
 * Examine with objdump:
 *   objdump -t symbol_visibility          # symbol table
 *   objdump -d symbol_visibility          # disassembly
 *   objdump -s -j .rodata symbol_visibility  # rodata contents
 *
 * Examine with readelf:
 *   readelf -s symbol_visibility          # symbol table
 *   readelf -S symbol_visibility          # section headers
 */

#include <stdio.h>
#include <stdlib.h>

/* ========================================================================
 * Global variables with different storage and linkage
 * ======================================================================== */

/* Global initialized variable -> .data section, GLOBAL symbol (D) */
int global_init_var = 42;

/* Global uninitialized variable -> .bss section, GLOBAL symbol (B) */
int global_bss_var;

/* Static (file-scope) initialized variable -> .data section, LOCAL symbol (d) */
static int static_init_var = 99;

/* Static (file-scope) uninitialized variable -> .bss section, LOCAL symbol (b) */
static int static_bss_var;

/* Global const variable -> .rodata section, GLOBAL symbol (R) */
const int global_const_var = 777;

/* Static const variable -> .rodata section, LOCAL symbol (r) */
static const int static_const_var = 888;

/* Global string constant -> .rodata section */
const char *global_string = "Hello from global_string";

/* ========================================================================
 * Functions with different linkage
 * ======================================================================== */

/* Global function -> .text section, GLOBAL symbol (T) */
int global_function(int x)
{
    return x + global_init_var;
}

/* Static function -> .text section, LOCAL symbol (t) */
static int static_function(int x)
{
    return x + static_init_var;
}

/* ========================================================================
 * extern demo:
 *
 * 'extern' declares that a symbol is defined elsewhere (or confirms
 * the declaration without creating a new definition). When used inside
 * a function, it allows referencing a global from that scope.
 *
 * In this single-file demo, the extern declaration is somewhat
 * redundant, but it documents the intent clearly.
 * ======================================================================== */

/* extern declaration: "this variable is defined somewhere (in this file)" */
extern int global_init_var;     /* matches the definition above */

/* ========================================================================
 * Print helpers
 * ======================================================================== */
#define PRINT_VAR_INFO(name, val, section, nm_type, linkage)               \
    printf("  %-24s = %-6d  section: %-8s  nm: %c  linkage: %s\n",        \
           #name, (int)(val), section, nm_type, linkage)

#define PRINT_PTR_INFO(name, val, section, nm_type, linkage)               \
    printf("  %-24s = %-6p  section: %-8s  nm: %c  linkage: %s\n",        \
           #name, (const void *)(val), section, nm_type, linkage)

#define PRINT_FUNC_INFO(name, section, nm_type, linkage)                   \
    printf("  %-24s = %-6p  section: %-8s  nm: %c  linkage: %s\n",        \
           #name, (void *)(name), section, nm_type, linkage)

int main(void)
{
    printf("=== symbol_visibility demo ===\n\n");

    /* --- Variables --- */
    printf("[1] Variables and their symbol table entries:\n\n");

    printf("  %-24s   %-6s  %-10s  %-4s  %s\n",
           "Name", "Value", "Section", "nm", "Linkage");
    printf("  %-24s   %-6s  %-10s  %-4s  %s\n",
           "------------------------", "------", "----------", "----",
           "----------");

    PRINT_VAR_INFO(global_init_var,   global_init_var,   ".data",   'D', "external");
    PRINT_VAR_INFO(global_bss_var,    global_bss_var,    ".bss",    'B', "external");
    PRINT_VAR_INFO(static_init_var,   static_init_var,   ".data",   'd', "internal");
    PRINT_VAR_INFO(static_bss_var,    static_bss_var,    ".bss",    'b', "internal");
    PRINT_VAR_INFO(global_const_var,  global_const_var,  ".rodata", 'R', "external");
    PRINT_VAR_INFO(static_const_var,  static_const_var,  ".rodata", 'r', "internal");

    printf("\n  String pointer:\n");
    PRINT_PTR_INFO(global_string,     global_string,     ".rodata", 'D', "external");
    printf("    -> \"%s\"\n", global_string);

    /* --- Functions --- */
    printf("\n[2] Functions and their symbol table entries:\n\n");
    PRINT_FUNC_INFO(global_function,  ".text",  'T', "external");
    PRINT_FUNC_INFO(static_function,  ".text",  't', "internal");

    /* Call them to prove they work */
    printf("\n  global_function(10) = %d\n", global_function(10));
    printf("  static_function(10) = %d\n", static_function(10));

    /* --- extern demo --- */
    printf("\n[3] extern keyword:\n");
    {
        /* extern inside a block: references the global variable */
        extern int global_init_var;
        printf("  extern int global_init_var = %d (same object as the global)\n",
               global_init_var);

        /* Modify through the extern reference */
        global_init_var = 100;
        printf("  After modification: global_init_var = %d\n", global_init_var);
    }

    /* --- Section summary --- */
    printf("\n[4] ELF Section Summary:\n");
    printf("  +----------+------------------------------------+\n");
    printf("  | Section  | Contents                           |\n");
    printf("  +----------+------------------------------------+\n");
    printf("  | .text    | Machine code (functions)            |\n");
    printf("  | .data    | Initialized global/static vars      |\n");
    printf("  | .bss     | Uninitialized global/static vars    |\n");
    printf("  | .rodata  | Read-only data (const, strings)     |\n");
    printf("  +----------+------------------------------------+\n");

    /* --- Commands to try --- */
    printf("\n--- Try these commands to verify ---\n\n");
    printf("# Symbol table (all symbols):\n");
    printf("  nm symbol_visibility\n\n");
    printf("# Only global (external) symbols:\n");
    printf("  nm -g symbol_visibility\n\n");
    printf("# Symbols sorted by address:\n");
    printf("  nm -n symbol_visibility\n\n");
    printf("# Detailed symbol table with sections:\n");
    printf("  objdump -t symbol_visibility | grep -E 'global_|static_'\n\n");
    printf("# Section headers:\n");
    printf("  readelf -S symbol_visibility | grep -E '\\.text|\\.data|\\.bss|\\.rodata'\n\n");
    printf("# Disassembly of functions:\n");
    printf("  objdump -d -M intel symbol_visibility | grep -A10 '<global_function>'\n\n");
    printf("# Read-only data section contents:\n");
    printf("  objdump -s -j .rodata symbol_visibility\n\n");

    return EXIT_SUCCESS;
}
