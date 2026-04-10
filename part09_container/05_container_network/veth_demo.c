/*
 * veth_demo.c - Demonstrate container networking with veth pairs
 *
 * Creates a network namespace, sets up a veth pair to connect it
 * to the host, configures IP addresses, and pings between them.
 *
 * Network topology:
 *   Host (10.0.0.1/24) <--veth pair--> Container NS (10.0.0.2/24)
 *
 * Build:
 *   gcc -Wall -Wextra -O0 -g -std=c11 -o veth_demo veth_demo.c
 *
 * Usage (requires root):
 *   sudo ./veth_demo
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define NS_NAME     "veth_demo_ns"
#define VETH_HOST   "veth_host"
#define VETH_PEER   "veth_peer"
#define HOST_IP     "10.0.0.1/24"
#define PEER_IP     "10.0.0.2/24"
#define PEER_IP_RAW "10.0.0.2"
#define HOST_IP_RAW "10.0.0.1"

/* ------------------------------------------------------------------
 * Helper: run a shell command, print it, check result
 * ------------------------------------------------------------------ */
static int run_cmd(const char *cmd)
{
    printf("  $ %s\n", cmd);
    int ret = system(cmd);
    if (ret != 0) {
        fprintf(stderr, "    Command failed with status %d\n", ret);
    }
    return ret;
}

/* ------------------------------------------------------------------
 * Helper: run a command silently (no output unless error)
 * ------------------------------------------------------------------ */
static int run_cmd_quiet(const char *cmd)
{
    char full_cmd[512];
    snprintf(full_cmd, sizeof(full_cmd), "%s 2>/dev/null", cmd);
    return system(full_cmd);
}

/* ------------------------------------------------------------------
 * Cleanup any leftover state from previous runs
 * ------------------------------------------------------------------ */
static void cleanup(void)
{
    printf("\n--- Cleanup ---\n");

    char cmd[256];

    /* Delete the veth pair (deleting one end auto-deletes the other) */
    snprintf(cmd, sizeof(cmd), "ip link del %s", VETH_HOST);
    run_cmd_quiet(cmd);

    /* Delete the network namespace */
    snprintf(cmd, sizeof(cmd), "ip netns del %s", NS_NAME);
    run_cmd_quiet(cmd);

    printf("  Cleaned up.\n");
}

/* ------------------------------------------------------------------
 * Set up the network namespace and veth pair
 * ------------------------------------------------------------------ */
static int setup_network(void)
{
    char cmd[512];

    printf("--- Step 1: Create network namespace ---\n");
    snprintf(cmd, sizeof(cmd), "ip netns add %s", NS_NAME);
    if (run_cmd(cmd) != 0) {
        return -1;
    }

    printf("\n--- Step 2: Create veth pair ---\n");
    snprintf(cmd, sizeof(cmd),
             "ip link add %s type veth peer name %s",
             VETH_HOST, VETH_PEER);
    if (run_cmd(cmd) != 0) {
        return -1;
    }

    printf("\n--- Step 3: Move peer end into namespace ---\n");
    snprintf(cmd, sizeof(cmd),
             "ip link set %s netns %s", VETH_PEER, NS_NAME);
    if (run_cmd(cmd) != 0) {
        return -1;
    }

    printf("\n--- Step 4: Configure host-side veth ---\n");
    snprintf(cmd, sizeof(cmd),
             "ip addr add %s dev %s", HOST_IP, VETH_HOST);
    run_cmd(cmd);

    snprintf(cmd, sizeof(cmd), "ip link set %s up", VETH_HOST);
    run_cmd(cmd);

    printf("\n--- Step 5: Configure namespace-side veth ---\n");
    snprintf(cmd, sizeof(cmd),
             "ip netns exec %s ip addr add %s dev %s",
             NS_NAME, PEER_IP, VETH_PEER);
    run_cmd(cmd);

    snprintf(cmd, sizeof(cmd),
             "ip netns exec %s ip link set %s up", NS_NAME, VETH_PEER);
    run_cmd(cmd);

    /* Also bring up loopback inside the namespace */
    snprintf(cmd, sizeof(cmd),
             "ip netns exec %s ip link set lo up", NS_NAME);
    run_cmd(cmd);

    return 0;
}

/* ------------------------------------------------------------------
 * Show network configuration
 * ------------------------------------------------------------------ */
static void show_network_info(void)
{
    char cmd[512];

    printf("\n--- Host network interfaces ---\n");
    snprintf(cmd, sizeof(cmd), "ip addr show %s", VETH_HOST);
    run_cmd(cmd);

    printf("\n--- Namespace network interfaces ---\n");
    snprintf(cmd, sizeof(cmd),
             "ip netns exec %s ip addr show %s", NS_NAME, VETH_PEER);
    run_cmd(cmd);

    printf("\n--- Namespace routing table ---\n");
    snprintf(cmd, sizeof(cmd),
             "ip netns exec %s ip route show", NS_NAME);
    run_cmd(cmd);
}

/* ------------------------------------------------------------------
 * Test connectivity with ping
 * ------------------------------------------------------------------ */
static void test_connectivity(void)
{
    char cmd[512];

    printf("\n--- Test 1: Ping from host to namespace (%s) ---\n", PEER_IP_RAW);
    snprintf(cmd, sizeof(cmd),
             "ping -c 3 -W 1 %s", PEER_IP_RAW);
    run_cmd(cmd);

    printf("\n--- Test 2: Ping from namespace to host (%s) ---\n", HOST_IP_RAW);
    snprintf(cmd, sizeof(cmd),
             "ip netns exec %s ping -c 3 -W 1 %s", NS_NAME, HOST_IP_RAW);
    run_cmd(cmd);
}

/* ------------------------------------------------------------------
 * Demonstrate running a process inside the network namespace
 * ------------------------------------------------------------------ */
static void demo_ns_isolation(void)
{
    char cmd[512];

    printf("\n--- Network isolation demo ---\n");

    printf("\nInterfaces visible on HOST:\n");
    run_cmd("ip -brief link show");

    printf("\nInterfaces visible inside NAMESPACE:\n");
    snprintf(cmd, sizeof(cmd),
             "ip netns exec %s ip -brief link show", NS_NAME);
    run_cmd(cmd);

    printf("\nNotice: the namespace only sees 'lo' and '%s',\n", VETH_PEER);
    printf("not the host's physical interfaces. This is network isolation!\n");
}

/* ------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------ */
int main(void)
{
    printf("=== Container Network (veth pair) Demo ===\n\n");

    if (geteuid() != 0) {
        fprintf(stderr, "Error: this program requires root privileges.\n");
        fprintf(stderr, "Run with: sudo ./veth_demo\n");
        return EXIT_FAILURE;
    }

    /* Clean up any leftovers from previous runs */
    run_cmd_quiet("ip link del " VETH_HOST " 2>/dev/null");
    run_cmd_quiet("ip netns del " NS_NAME " 2>/dev/null");

    /* Set up network */
    if (setup_network() != 0) {
        fprintf(stderr, "\nNetwork setup failed!\n");
        cleanup();
        return EXIT_FAILURE;
    }

    /* Show configuration */
    show_network_info();

    /* Test connectivity */
    test_connectivity();

    /* Demonstrate isolation */
    demo_ns_isolation();

    /* Cleanup */
    cleanup();

    printf("\n=== Demo Complete ===\n");
    printf("Key takeaways:\n");
    printf("  1. veth pairs connect two network namespaces\n");
    printf("  2. Each namespace has its own interfaces, IPs, routes\n");
    printf("  3. Docker uses this same mechanism (bridge + veth) for containers\n");

    return EXIT_SUCCESS;
}
