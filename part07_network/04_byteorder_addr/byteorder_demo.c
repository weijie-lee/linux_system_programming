/*
 * byteorder_demo.c - Demonstrates endianness detection and byte order conversions
 *
 * Detects the host byte order, demonstrates htons/htonl/ntohs/ntohl, and
 * shows how inet_pton/inet_ntop convert between string and binary IP addresses.
 *
 * Usage: ./byteorder_demo
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o byteorder_demo byteorder_demo.c
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <arpa/inet.h>

/*
 * detect_endianness - Determine host byte order using a union trick.
 * Stores a multi-byte value and inspects the first byte.
 */
static void detect_endianness(void)
{
    union {
        uint32_t value;
        uint8_t  bytes[4];
    } test;

    test.value = 0x01020304;

    printf("=== Endianness Detection ===\n");
    printf("Value: 0x%08X\n", test.value);
    printf("Memory layout: [%02X][%02X][%02X][%02X]\n",
           test.bytes[0], test.bytes[1], test.bytes[2], test.bytes[3]);

    if (test.bytes[0] == 0x01) {
        printf("Result: Big-Endian (MSB at lowest address)\n");
    } else if (test.bytes[0] == 0x04) {
        printf("Result: Little-Endian (LSB at lowest address)\n");
    } else {
        printf("Result: Mixed/Unknown endianness\n");
    }
    printf("\n");
}

/*
 * demo_byte_order_functions - Show htons, htonl, ntohs, ntohl conversions.
 */
static void demo_byte_order_functions(void)
{
    printf("=== Byte Order Conversion Functions ===\n");

    /* 16-bit conversion (port numbers) */
    uint16_t host_port = 8080;
    uint16_t net_port  = htons(host_port);
    printf("Port %u (host) → 0x%04X (host) → 0x%04X (network) → %u (back to host)\n",
           host_port, host_port, net_port, ntohs(net_port));

    /* Show the byte layout */
    uint8_t *p = (uint8_t *)&host_port;
    printf("  Host order bytes: [%02X][%02X]\n", p[0], p[1]);
    p = (uint8_t *)&net_port;
    printf("  Network order bytes: [%02X][%02X]\n", p[0], p[1]);

    printf("\n");

    /* 32-bit conversion (IP addresses) */
    uint32_t host_val = 0x0A000001;  /* 10.0.0.1 */
    uint32_t net_val  = htonl(host_val);
    printf("IP 0x%08X (host) → 0x%08X (network) → 0x%08X (back to host)\n",
           host_val, net_val, ntohl(net_val));

    p = (uint8_t *)&host_val;
    printf("  Host order bytes: [%02X][%02X][%02X][%02X]\n",
           p[0], p[1], p[2], p[3]);
    p = (uint8_t *)&net_val;
    printf("  Network order bytes: [%02X][%02X][%02X][%02X]\n",
           p[0], p[1], p[2], p[3]);

    printf("\n");

    /* Special values */
    printf("INADDR_ANY:       host=0x%08X  network=0x%08X\n",
           INADDR_ANY, htonl(INADDR_ANY));
    printf("INADDR_LOOPBACK:  host=0x%08X  network=0x%08X\n",
           INADDR_LOOPBACK, htonl(INADDR_LOOPBACK));
    printf("\n");
}

/*
 * demo_inet_conversion - Show inet_pton and inet_ntop conversions.
 */
static void demo_inet_conversion(void)
{
    printf("=== inet_pton / inet_ntop Conversion ===\n");

    /* IPv4: string → binary → string */
    const char *ipv4_str = "192.168.1.100";
    struct in_addr ipv4_addr;

    if (inet_pton(AF_INET, ipv4_str, &ipv4_addr) != 1) {
        fprintf(stderr, "inet_pton failed for '%s'\n", ipv4_str);
        return;
    }

    printf("IPv4: \"%s\" → binary 0x%08X (network order)\n",
           ipv4_str, ipv4_addr.s_addr);

    /* Show individual bytes */
    uint8_t *b = (uint8_t *)&ipv4_addr.s_addr;
    printf("  Bytes: %u.%u.%u.%u\n", b[0], b[1], b[2], b[3]);

    char result[INET_ADDRSTRLEN];
    if (inet_ntop(AF_INET, &ipv4_addr, result, sizeof(result)) == NULL) {
        perror("inet_ntop");
        return;
    }
    printf("  Back to string: \"%s\"\n", result);
    printf("\n");

    /* IPv6: string → binary → string */
    const char *ipv6_str = "2001:db8::1";
    struct in6_addr ipv6_addr;

    if (inet_pton(AF_INET6, ipv6_str, &ipv6_addr) != 1) {
        fprintf(stderr, "inet_pton failed for '%s'\n", ipv6_str);
        return;
    }

    printf("IPv6: \"%s\" → binary: ", ipv6_str);
    for (int i = 0; i < 16; i++) {
        printf("%02x", ipv6_addr.s6_addr[i]);
        if (i % 2 == 1 && i < 15) printf(":");
    }
    printf("\n");

    char result6[INET6_ADDRSTRLEN];
    if (inet_ntop(AF_INET6, &ipv6_addr, result6, sizeof(result6)) == NULL) {
        perror("inet_ntop");
        return;
    }
    printf("  Back to string: \"%s\"\n", result6);
    printf("\n");

    /* Edge cases */
    printf("=== Edge Cases ===\n");

    const char *test_addrs[] = {
        "0.0.0.0",
        "255.255.255.255",
        "127.0.0.1",
        "10.0.0.1",
        "999.999.999.999",  /* invalid */
        "hello",            /* invalid */
    };

    for (size_t i = 0; i < sizeof(test_addrs) / sizeof(test_addrs[0]); i++) {
        struct in_addr tmp;
        int ret = inet_pton(AF_INET, test_addrs[i], &tmp);
        printf("  inet_pton(\"%s\") = %d %s\n",
               test_addrs[i], ret,
               (ret == 1) ? "(valid)" : "(INVALID)");
    }
    printf("\n");
}

/*
 * demo_sockaddr_sizes - Show sizes of various sockaddr structures.
 */
static void demo_sockaddr_sizes(void)
{
    printf("=== sockaddr Structure Sizes ===\n");
    printf("  sizeof(struct sockaddr)         = %zu\n", sizeof(struct sockaddr));
    printf("  sizeof(struct sockaddr_in)      = %zu\n", sizeof(struct sockaddr_in));
    printf("  sizeof(struct sockaddr_in6)     = %zu\n", sizeof(struct sockaddr_in6));
    printf("  sizeof(struct sockaddr_storage) = %zu\n", sizeof(struct sockaddr_storage));
    printf("\n");
}

int main(void)
{
    detect_endianness();
    demo_byte_order_functions();
    demo_inet_conversion();
    demo_sockaddr_sizes();

    return EXIT_SUCCESS;
}
