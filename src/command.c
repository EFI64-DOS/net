// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-or-later
#include "net.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

/* Use a local experimental EtherType. Run only on an isolated segment. */
static int exchange(unsigned from, unsigned to, unsigned seq) {
    uint8_t frame[NET_FRAME_MAX], received[NET_FRAME_MAX];
    unsigned length = (seq & 1) ? 1514 : 60;
    for (unsigned i = 24; i < length; i++) frame[i] = (uint8_t)(seq + i);
    memcpy(frame, NetGetInfo(to)->mac, 6);
    memcpy(frame + 6, NetGetInfo(from)->mac, 6);
    frame[12] = 0x88;
    frame[13] = 0xb5;
    memcpy(frame + 14, "EFI64-DOS", 9);
    frame[23] = seq;
    if (NetSend(from, frame, length)) return 0;
    for (unsigned i = 0; i < 500; i++) {
        NetPoll();
        int n;
        while ((n = NetReceive(to, received, sizeof(received))) > 0)
            if ((unsigned)n == length && !memcmp(frame, received, n)) return 1;
        usleep(1000);
    }
    return 0;
}

void NetCommand(const char *arg) {
    if (!strcasecmp(arg, "off")) {
        NetShutdown();
        printf("Ethernet stopped\n");
        return;
    }
    if (*arg && strcasecmp(arg, "test")) {
        printf("Usage: net [test|off]\n");
        return;
    }
    unsigned n = NetInit();
    NetPoll();
    if (!n) printf("No supported Ethernet adapters opened\n");
    if (*arg && n < 2) printf("Connect two NICs to an isolated hub for this test\n");
    if (*arg && n >= 2) {
        unsigned i;
        for (i = 0; i < 32; i++)
            if (!exchange(0, 1, i) || !exchange(1, 0, i)) break;
        printf("Ethernet test %s (%u/32 round trips)\n", i == 32 ? "PASS" : "FAIL", i);
        NetPoll();
    }
    for (unsigned i = 0; i < n; i++) {
        const NetInfo *dev = NetGetInfo(i);
        printf("net%u %s %02x:%02x.%u ", i, dev->name, dev->bdf >> 8,
               (dev->bdf >> 3) & 31, dev->bdf & 7);
        for (unsigned j = 0; j < 6; j++) printf("%02x%s", dev->mac[j], j == 5 ? " " : ":");
        printf("link %s tx %u rx %u errors %u\n", dev->link ? "up" : "down",
               dev->tx, dev->rx, dev->errors);
    }
}
