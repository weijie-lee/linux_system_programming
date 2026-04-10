/*
 * bitfield_demo.c - Demonstrates bitfields: defining bitfield structs,
 *                   using them for flags/permissions, memory savings,
 *                   and mapping hardware register layouts.
 *
 * Build: gcc -Wall -Wextra -std=c11 -O0 -g -o bitfield_demo bitfield_demo.c
 * Usage: ./bitfield_demo
 */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

/* ===================================================================
 * 1. Basic bitfield for file permissions
 * =================================================================== */

struct file_permissions {
    unsigned int owner_read    : 1;
    unsigned int owner_write   : 1;
    unsigned int owner_exec    : 1;
    unsigned int group_read    : 1;
    unsigned int group_write   : 1;
    unsigned int group_exec    : 1;
    unsigned int others_read   : 1;
    unsigned int others_write  : 1;
    unsigned int others_exec   : 1;
};

static void print_permissions(const char *label, const struct file_permissions *p)
{
    printf("  %s: %c%c%c%c%c%c%c%c%c\n", label,
           p->owner_read   ? 'r' : '-',
           p->owner_write  ? 'w' : '-',
           p->owner_exec   ? 'x' : '-',
           p->group_read   ? 'r' : '-',
           p->group_write  ? 'w' : '-',
           p->group_exec   ? 'x' : '-',
           p->others_read  ? 'r' : '-',
           p->others_write ? 'w' : '-',
           p->others_exec  ? 'x' : '-');
}

/* ===================================================================
 * 2. Bitfield for TCP flags (simplified header)
 * =================================================================== */

struct tcp_flags {
    unsigned int fin : 1;
    unsigned int syn : 1;
    unsigned int rst : 1;
    unsigned int psh : 1;
    unsigned int ack : 1;
    unsigned int urg : 1;
    unsigned int ece : 1;
    unsigned int cwr : 1;
};

static void print_tcp_flags(const struct tcp_flags *f)
{
    printf("  TCP flags: ");
    if (f->cwr) printf("CWR ");
    if (f->ece) printf("ECE ");
    if (f->urg) printf("URG ");
    if (f->ack) printf("ACK ");
    if (f->psh) printf("PSH ");
    if (f->rst) printf("RST ");
    if (f->syn) printf("SYN ");
    if (f->fin) printf("FIN ");
    printf("\n");
}

/* ===================================================================
 * 3. Hardware register simulation (e.g., UART control register)
 *
 *    Bit layout (8-bit register):
 *    [7]     : enable       (1=on, 0=off)
 *    [6:5]   : parity       (0=none, 1=odd, 2=even, 3=reserved)
 *    [4:3]   : stop_bits    (0=1bit, 1=1.5bits, 2=2bits)
 *    [2:0]   : baud_select  (0-7 maps to different baud rates)
 * =================================================================== */

struct uart_control_reg {
    uint8_t baud_select : 3;   /* bits [2:0] */
    uint8_t stop_bits   : 2;   /* bits [4:3] */
    uint8_t parity      : 2;   /* bits [6:5] */
    uint8_t enable      : 1;   /* bit  [7]   */
};

static const char *parity_name(unsigned int parity)
{
    switch (parity) {
    case 0: return "None";
    case 1: return "Odd";
    case 2: return "Even";
    default: return "Reserved";
    }
}

static const char *stop_bits_name(unsigned int stop)
{
    switch (stop) {
    case 0: return "1";
    case 1: return "1.5";
    case 2: return "2";
    default: return "?";
    }
}

static const unsigned int baud_rates[] = {
    1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200
};

static void print_uart_config(const struct uart_control_reg *reg)
{
    printf("  UART Config:\n");
    printf("    Enable:    %s\n", reg->enable ? "YES" : "NO");
    printf("    Baud:      %u (select=%u)\n",
           baud_rates[reg->baud_select], reg->baud_select);
    printf("    Parity:    %s (%u)\n", parity_name(reg->parity), reg->parity);
    printf("    Stop bits: %s (%u)\n", stop_bits_name(reg->stop_bits), reg->stop_bits);
}

/* ===================================================================
 * 4. Comparison: bitfield vs bitmask approach
 * =================================================================== */

/* Using bitmask constants (more portable) */
#define STATUS_ENABLE    (1u << 0)
#define STATUS_READY     (1u << 1)
#define STATUS_ERROR     (1u << 2)
#define STATUS_OVERFLOW  (1u << 3)
#define STATUS_MODE_MASK (3u << 4)
#define STATUS_MODE_SHIFT 4

/* Using bitfield (more readable) */
struct status_reg {
    unsigned int enable   : 1;   /* bit 0 */
    unsigned int ready    : 1;   /* bit 1 */
    unsigned int error    : 1;   /* bit 2 */
    unsigned int overflow : 1;   /* bit 3 */
    unsigned int mode     : 2;   /* bits 4-5 */
    unsigned int          : 2;   /* reserved bits 6-7 */
};

/* ===================================================================
 * 5. Memory savings demonstration
 * =================================================================== */

/* Without bitfields */
struct flags_no_bitfield {
    int flag_a;   /* 4 bytes for a single boolean */
    int flag_b;
    int flag_c;
    int flag_d;
    int flag_e;
    int flag_f;
    int flag_g;
    int flag_h;
};

/* With bitfields */
struct flags_with_bitfield {
    unsigned int flag_a : 1;
    unsigned int flag_b : 1;
    unsigned int flag_c : 1;
    unsigned int flag_d : 1;
    unsigned int flag_e : 1;
    unsigned int flag_f : 1;
    unsigned int flag_g : 1;
    unsigned int flag_h : 1;
};

/* ===================================================================
 * 6. Bitfield with explicit padding / unnamed fields
 * =================================================================== */

struct control_word {
    unsigned int opcode    : 4;   /* bits 0-3 */
    unsigned int           : 4;   /* bits 4-7: reserved/padding */
    unsigned int operand_a : 8;   /* bits 8-15 */
    unsigned int operand_b : 8;   /* bits 16-23 */
    unsigned int           : 0;   /* force alignment to next storage unit boundary */
    unsigned int flags     : 4;   /* starts at next storage unit */
};

/* =================================================================== */

int main(void)
{
    /* ----- Section 1: File permissions with bitfields -------------- */
    printf("=== 1. File permissions (bitfield) ===\n");

    struct file_permissions perm = { 0 };
    printf("  sizeof(struct file_permissions) = %zu\n", sizeof(perm));

    /* Set rwxr-xr-- (754) */
    perm.owner_read   = 1;
    perm.owner_write  = 1;
    perm.owner_exec   = 1;
    perm.group_read   = 1;
    perm.group_write  = 0;
    perm.group_exec   = 1;
    perm.others_read  = 1;
    perm.others_write = 0;
    perm.others_exec  = 0;
    print_permissions("rwxr-xr--", &perm);

    printf("\n");

    /* ----- Section 2: TCP flags ------------------------------------ */
    printf("=== 2. TCP flags (bitfield) ===\n");

    struct tcp_flags flags = { 0 };
    printf("  sizeof(struct tcp_flags) = %zu\n", sizeof(flags));

    /* SYN packet */
    flags.syn = 1;
    print_tcp_flags(&flags);

    /* SYN-ACK response */
    flags.ack = 1;
    print_tcp_flags(&flags);

    /* Reset */
    memset(&flags, 0, sizeof(flags));
    flags.fin = 1;
    flags.ack = 1;
    print_tcp_flags(&flags);

    printf("\n");

    /* ----- Section 3: Hardware register simulation ----------------- */
    printf("=== 3. UART control register (bitfield) ===\n");

    struct uart_control_reg uart = { 0 };
    printf("  sizeof(struct uart_control_reg) = %zu\n", sizeof(uart));

    /* Configure: enable, 9600 baud (select=3), even parity, 1 stop bit */
    uart.enable      = 1;
    uart.baud_select = 3;
    uart.parity      = 2;  /* even */
    uart.stop_bits   = 0;  /* 1 stop bit */
    print_uart_config(&uart);

    /* Show raw byte value */
    uint8_t raw;
    memcpy(&raw, &uart, sizeof(raw));
    printf("  Raw register byte: 0x%02X (binary: ", raw);
    for (int i = 7; i >= 0; i--) {
        printf("%d", (raw >> i) & 1);
    }
    printf(")\n");

    printf("\n");

    /* ----- Section 4: Bitfield vs bitmask comparison --------------- */
    printf("=== 4. Bitfield vs bitmask comparison ===\n");

    /* Bitfield approach */
    struct status_reg status_bf = { 0 };
    status_bf.enable = 1;
    status_bf.ready  = 1;
    status_bf.mode   = 2;
    printf("  [Bitfield] enable=%u, ready=%u, error=%u, mode=%u\n",
           status_bf.enable, status_bf.ready, status_bf.error, status_bf.mode);

    /* Bitmask approach (equivalent) */
    unsigned int status_mask = 0;
    status_mask |= STATUS_ENABLE;
    status_mask |= STATUS_READY;
    status_mask |= (2u << STATUS_MODE_SHIFT) & STATUS_MODE_MASK;
    printf("  [Bitmask]  enable=%u, ready=%u, error=%u, mode=%u\n",
           (status_mask & STATUS_ENABLE) ? 1u : 0u,
           (status_mask & STATUS_READY) ? 1u : 0u,
           (status_mask & STATUS_ERROR) ? 1u : 0u,
           (status_mask & STATUS_MODE_MASK) >> STATUS_MODE_SHIFT);

    printf("  Bitmask approach is MORE portable (bit ordering is defined).\n");
    printf("  Bitfield approach is MORE readable but implementation-defined.\n");

    printf("\n");

    /* ----- Section 5: Memory savings ------------------------------- */
    printf("=== 5. Memory savings with bitfields ===\n");

    printf("  Without bitfields: sizeof = %zu bytes (8 flags * 4 bytes each)\n",
           sizeof(struct flags_no_bitfield));
    printf("  With bitfields:    sizeof = %zu bytes (8 flags in 1 storage unit)\n",
           sizeof(struct flags_with_bitfield));
    printf("  Savings: %zu bytes (%.0f%% reduction)\n",
           sizeof(struct flags_no_bitfield) - sizeof(struct flags_with_bitfield),
           100.0 * (1.0 - (double)sizeof(struct flags_with_bitfield) /
                          (double)sizeof(struct flags_no_bitfield)));

    printf("\n");

    /* ----- Section 6: Unnamed bitfields and zero-width ------------- */
    printf("=== 6. Unnamed bitfields and zero-width field ===\n");

    printf("  sizeof(struct control_word) = %zu\n", sizeof(struct control_word));
    printf("  Note: zero-width unnamed bitfield (:0) forces next field\n");
    printf("  to start at the next storage unit boundary.\n");

    struct control_word cw = { 0 };
    cw.opcode    = 0xA;
    cw.operand_a = 0x12;
    cw.operand_b = 0x34;
    cw.flags     = 0x5;
    printf("  opcode=0x%X, operand_a=0x%02X, operand_b=0x%02X, flags=0x%X\n",
           cw.opcode, cw.operand_a, cw.operand_b, cw.flags);

    printf("\n");

    /* ----- Section 7: Important limitations ------------------------ */
    printf("=== 7. Bitfield limitations ===\n");

    printf("  1. Cannot take address of a bitfield member.\n");
    printf("     e.g., &status_bf.enable is ILLEGAL\n");
    printf("  2. Bit ordering is implementation-defined:\n");
    printf("     GCC on x86 packs LSB first, but this is NOT portable.\n");
    printf("  3. Bitfields cannot span storage unit boundaries on some compilers.\n");
    printf("  4. Signed bitfields: a 1-bit signed field can only be 0 or -1!\n");

    /* Demonstrate signed bitfield quirk */
    struct signed_bf {
        int val : 1;  /* signed 1-bit field */
    };

    struct signed_bf sbf;
    sbf.val = 1;  /* WARNING: 1 doesn't fit in 1 signed bit! */
    printf("\n  Signed 1-bit bitfield set to 1: val = %d (surprise!)\n", sbf.val);
    printf("  A 1-bit signed field can only represent 0 and -1.\n");
    printf("  Always use 'unsigned' for bitfields unless you need signed behavior.\n");

    printf("\n=== Done ===\n");
    return 0;
}
