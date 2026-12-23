#ifndef CLASSIC_MCP_LAN_H
#define CLASSIC_MCP_LAN_H
#include <stdbool.h>
#include <stdint.h>
static inline bool private_v4(uint32_t address) {
    return address >> 24 == 10 || address >> 20 == 0xac1 || address >> 16 == 0xc0a8;
}
static inline bool private_interface(uint32_t address, uint32_t mask) {
    uint32_t hosts = ~mask;
    return private_v4(address) && mask && !(hosts & (hosts + 1)) && (address & hosts) != 0 &&
           (address & hosts) != hosts;
}
static inline bool same_lan(uint32_t address, uint32_t mask, uint32_t peer) {
    /* The actual connected subnet, restricted further to at most /24. */
    return private_interface(address, mask) && private_interface(peer, mask) && address != peer &&
           !((peer ^ address) & (mask | 0xffffff00u));
}
#endif
