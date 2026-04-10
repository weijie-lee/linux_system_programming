/*
 * sysv_msg.c - System V message queue demonstration
 *
 * Demonstrates:
 *   1. Creating a message queue with msgget()
 *   2. Sending typed messages with msgsnd()
 *   3. Receiving messages by type with msgrcv()
 *   4. Selective reception (filtering by message type)
 *   5. Cleanup with msgctl(IPC_RMID)
 *
 * Build: gcc -std=c11 -Wall -Wextra -O0 -g -o sysv_msg sysv_msg.c
 * Usage: ./sysv_msg
 */

#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/wait.h>
#include <unistd.h>

/*
 * Message structure.
 * The first field MUST be 'long mtype' (message type, must be > 0).
 * The rest is the message payload.
 */
struct message {
    long mtype;
    char mtext[256];
};

/* Message types for our protocol */
#define MSG_TYPE_REQUEST  1
#define MSG_TYPE_RESPONSE 2
#define MSG_TYPE_URGENT   3

/* ------------------------------------------------------------------ */
/* Helper: print error and exit                                        */
/* ------------------------------------------------------------------ */
static void die(const char *msg)
{
    perror(msg);
    exit(EXIT_FAILURE);
}

/* ------------------------------------------------------------------ */
/* Print message queue info via msgctl(IPC_STAT)                       */
/* ------------------------------------------------------------------ */
static void print_msgq_info(int msqid)
{
    struct msqid_ds info;
    if (msgctl(msqid, IPC_STAT, &info) == -1)
        die("msgctl IPC_STAT");

    printf("  Message Queue Info:\n");
    printf("    msqid          : %d\n", msqid);
    printf("    messages       : %lu\n", (unsigned long)info.msg_qnum);
    printf("    max bytes      : %lu\n", (unsigned long)info.msg_qbytes);
    printf("    last send pid  : %d\n", (int)info.msg_lspid);
    printf("    last recv pid  : %d\n", (int)info.msg_lrpid);
    printf("    permissions    : 0%o\n", info.msg_perm.mode & 0777);
}

/* ------------------------------------------------------------------ */
/* Demo 1: Basic send and receive                                      */
/* ------------------------------------------------------------------ */
static void demo_basic_msgq(void)
{
    printf("=== Demo 1: Basic Message Queue Send/Receive ===\n\n");

    /* Create a new message queue */
    int msqid = msgget(IPC_PRIVATE, IPC_CREAT | 0666);
    if (msqid == -1)
        die("msgget");

    printf("Created message queue (msqid=%d)\n\n", msqid);

    pid_t pid = fork();
    if (pid == -1)
        die("fork");

    if (pid == 0) {
        /* ---- Child: sender ---- */

        /* Send a REQUEST message */
        struct message msg;
        msg.mtype = MSG_TYPE_REQUEST;
        snprintf(msg.mtext, sizeof(msg.mtext), "Hello from child (PID %d)!", getpid());

        printf("  [sender ] Sending REQUEST (type=%ld): \"%s\"\n", msg.mtype, msg.mtext);
        if (msgsnd(msqid, &msg, strlen(msg.mtext) + 1, 0) == -1)
            die("msgsnd");

        /* Send an URGENT message */
        msg.mtype = MSG_TYPE_URGENT;
        snprintf(msg.mtext, sizeof(msg.mtext), "URGENT: System alert!");

        printf("  [sender ] Sending URGENT (type=%ld): \"%s\"\n", msg.mtype, msg.mtext);
        if (msgsnd(msqid, &msg, strlen(msg.mtext) + 1, 0) == -1)
            die("msgsnd");

        /* Send a RESPONSE message */
        msg.mtype = MSG_TYPE_RESPONSE;
        snprintf(msg.mtext, sizeof(msg.mtext), "Response data: 42");

        printf("  [sender ] Sending RESPONSE (type=%ld): \"%s\"\n", msg.mtype, msg.mtext);
        if (msgsnd(msqid, &msg, strlen(msg.mtext) + 1, 0) == -1)
            die("msgsnd");

        _exit(EXIT_SUCCESS);
    }

    /* ---- Parent: receiver ---- */

    /* Wait for sender to finish */
    int status;
    if (waitpid(pid, &status, 0) == -1)
        die("waitpid");

    printf("\n  Queue state after sending 3 messages:\n");
    print_msgq_info(msqid);
    printf("\n");

    /*
     * Receive messages. We demonstrate three reception modes:
     *
     * 1. msgtyp == 0: receive the first message (FIFO)
     * 2. msgtyp > 0 : receive first message of that specific type
     * 3. msgtyp < 0 : receive the smallest type <= |msgtyp|
     */

    struct message recv_msg;
    ssize_t n;

    /* Mode 1: Receive any message (FIFO order) */
    printf("  [receiver] Mode 1 - Receive any (msgtyp=0):\n");
    n = msgrcv(msqid, &recv_msg, sizeof(recv_msg.mtext), 0, 0);
    if (n == -1)
        die("msgrcv");
    printf("    Got type=%ld: \"%s\"\n\n", recv_msg.mtype, recv_msg.mtext);

    /* Mode 2: Receive specifically type URGENT (=3) */
    printf("  [receiver] Mode 2 - Receive URGENT (msgtyp=%d):\n", MSG_TYPE_URGENT);
    n = msgrcv(msqid, &recv_msg, sizeof(recv_msg.mtext), MSG_TYPE_URGENT, 0);
    if (n == -1)
        die("msgrcv");
    printf("    Got type=%ld: \"%s\"\n\n", recv_msg.mtype, recv_msg.mtext);

    /* Mode 3: Receive remaining message */
    printf("  [receiver] Mode 3 - Receive remaining:\n");
    n = msgrcv(msqid, &recv_msg, sizeof(recv_msg.mtext), 0, 0);
    if (n == -1)
        die("msgrcv");
    printf("    Got type=%ld: \"%s\"\n\n", recv_msg.mtype, recv_msg.mtext);

    /* Cleanup */
    if (msgctl(msqid, IPC_RMID, NULL) == -1)
        die("msgctl IPC_RMID");
    printf("Message queue removed.\n");
}

/* ------------------------------------------------------------------ */
/* Demo 2: Multi-client server using message types                     */
/*                                                                     */
/* Server receives requests (type=1) and sends replies using the       */
/* client's PID as the message type, so each client only receives      */
/* its own reply.                                                      */
/* ------------------------------------------------------------------ */
static void demo_client_server(void)
{
    printf("\n=== Demo 2: Client-Server with Message Types ===\n\n");

    int msqid = msgget(IPC_PRIVATE, IPC_CREAT | 0666);
    if (msqid == -1)
        die("msgget");

    #define NUM_CLIENTS 3

    pid_t client_pids[NUM_CLIENTS];

    /* Fork client processes */
    for (int i = 0; i < NUM_CLIENTS; i++) {
        pid_t pid = fork();
        if (pid == -1)
            die("fork");

        if (pid == 0) {
            /* ---- Client process ---- */

            /* Send request to server (type = 1) */
            struct message req;
            req.mtype = MSG_TYPE_REQUEST;
            snprintf(req.mtext, sizeof(req.mtext),
                     "Request from client %d (PID %d)", i, getpid());

            printf("  [client %d] Sending: \"%s\"\n", i, req.mtext);
            if (msgsnd(msqid, &req, strlen(req.mtext) + 1, 0) == -1)
                die("msgsnd (client)");

            /*
             * Wait for reply. The server sends replies with
             * mtype = client's PID. This way, each client only
             * receives its own reply.
             */
            struct message reply;
            ssize_t n = msgrcv(msqid, &reply, sizeof(reply.mtext), getpid(), 0);
            if (n == -1)
                die("msgrcv (client)");

            printf("  [client %d] Got reply: \"%s\"\n", i, reply.mtext);

            _exit(EXIT_SUCCESS);
        }

        client_pids[i] = pid;
    }

    /* ---- Parent acts as server ---- */
    /* Small delay to let clients send their requests */
    usleep(100000);

    printf("  [server ] Processing requests...\n");

    for (int i = 0; i < NUM_CLIENTS; i++) {
        /* Receive a request (type = 1) */
        struct message req;
        ssize_t n = msgrcv(msqid, &req, sizeof(req.mtext), MSG_TYPE_REQUEST, 0);
        if (n == -1)
            die("msgrcv (server)");

        printf("  [server ] Received: \"%s\"\n", req.mtext);

        /*
         * Parse client PID from message.
         * In a real application, the request struct would contain
         * the client PID as a field. Here we use msg_lspid.
         */
        struct msqid_ds info;
        if (msgctl(msqid, IPC_STAT, &info) == -1)
            die("msgctl");
        pid_t client_pid = info.msg_lspid;

        /* Send reply with mtype = client's PID */
        struct message reply;
        reply.mtype = client_pid;
        snprintf(reply.mtext, sizeof(reply.mtext),
                 "Server ACK for PID %d (processed request %d)", client_pid, i + 1);

        if (msgsnd(msqid, &reply, strlen(reply.mtext) + 1, 0) == -1)
            die("msgsnd (server)");
    }

    /* Wait for all clients */
    for (int i = 0; i < NUM_CLIENTS; i++) {
        waitpid(client_pids[i], NULL, 0);
    }

    printf("  [server ] All clients served.\n");

    /* Cleanup */
    if (msgctl(msqid, IPC_RMID, NULL) == -1)
        die("msgctl IPC_RMID");
    printf("  Message queue removed.\n");
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */
int main(void)
{
    printf("sysv_msg - System V Message Queue Demonstration\n");
    printf("================================================\n\n");

    demo_basic_msgq();
    demo_client_server();

    printf("\nAll demos completed.\n");
    printf("Tip: Use 'ipcs -q' to list System V message queues.\n");
    printf("     Use 'ipcrm -q <msqid>' to remove a leaked queue.\n");
    return 0;
}
