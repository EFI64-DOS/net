#pragma once
#include <stddef.h>
#include <stdint.h>

#define NET_FRAME_MAX 1518 /* Ethernet header and optional VLAN tag, no FCS */
typedef struct {
    const char *name;
    uint8_t mac[6];
    unsigned bdf, link, tx, rx, errors;
    uint64_t received,sent;
} NetInfo;

/* Single caller, polled raw Ethernet. All buffers are copied. */
unsigned NetInit(void);
void NetPoll(void);
const NetInfo *NetGetInfo(unsigned index);
int NetSend(unsigned index, const void *frame, size_t len);
/* Length, zero if empty, or negative errno. A short buffer leaves the frame queued. */
int NetReceive(unsigned index, void *frame, size_t capacity);
void NetShutdown(void);
void NetCommand(const char *arg);
