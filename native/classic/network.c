/* Report the listener's default interface. No DNS lookup, DHCP negotiation
   or traffic to other machines. See Apple's Open Transport Q&A NW61. */
#include "kit.h"
#include "../inet.h"
#include <stdio.h>
#include <string.h>

enum { DefaultInterface = -1, InvalidArgument = -3221, DNS = 6, MessageType = 53,
       ServerIdentifier = 54, DHCPAck = 5 };

static void address(char *out, uint32_t host) {
    *out = 0;
    if (host)
        OTInetHostToString(host, out);
}

static void optional(Output *out, const char *value) {
    if (*value)
        quote_mac(out, value, strlen(value));
    else
        puts_json(out, "null");
}

static void mac_address(char *out, const Interface *iface) {
    const uint8_t *p = iface->hardware;
    *out = 0;
    if (!p || iface->hardwareLength != 6 || (p[0] & 1) ||
        !(p[0] | p[1] | p[2] | p[3] | p[4] | p[5]))
        return;
    snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X", p[0], p[1], p[2], p[3], p[4], p[5]);
}

/* DHCP options have a two-byte header. Their IPv4 values can be unaligned. */
static uint32_t option_ip(const uint8_t *b) {
    return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
}

static int32_t read_option(DHCPOption *option, int tag) {
    memset(option, 0, sizeof *option);
    return OTInetGetDHCPConfigInfo(option, sizeof *option, DefaultInterface, tag);
}

void network_info(Output *out) {
    Interface iface = {0};
    if (!active_interface(&iface)) {
        error_result(out, "Cannot confirm the active TCP/IP interface. Check Server Status.");
        return;
    }
    char ip[16], mask[16], broadcast[16], gateway[16], dns[16], mac[18], server[16] = "";
    mac_address(mac, &iface); /* Copy before making any further OT calls. */
    address(ip, iface.address);
    address(mask, iface.mask);
    address(broadcast, iface.broadcast);
    address(gateway, iface.gateway);
    address(dns, iface.dns);

    DHCPOption option;
    int32_t err = read_option(&option, MessageType);
    bool ack = !err && option.tag == MessageType && option.length == 1 && option.value[0] == DHCPAck;
    /* For a configured interface, kEINVALErr indicates no DHCP/BOOTP
       configuration. Missing options or unavailable storage prove neither. */
    bool off = err == InvalidArgument;
    bool hasDNS = false;
    if (ack) {
        if (!read_option(&option, ServerIdentifier) && option.tag == ServerIdentifier &&
            option.length == 4)
            address(server, option_ip(option.value));
        hasDNS = !read_option(&option, DNS) && option.tag == DNS && option.length &&
                 option.length % 4 == 0;
        for (int i = 0; hasDNS && i < option.length; i += 4)
            if (!option_ip(option.value + i))
                hasDNS = false;
    }

    char text[208];
    snprintf(text, sizeof text, "IPv4 %s\rSubnet mask %s\rGateway %s\rPrimary DNS %s\rMAC %s\rDHCP %s",
             ip, mask, *gateway ? gateway : "unknown", *dns ? dns : "unknown",
             *mac ? mac : "unknown", ack ? "yes" : off ? "no" : "unknown");
    text_result(out, text, strlen(text), false);
    print_json(out, ",\"structuredContent\":{\"ipAddress\":\"%s\",\"subnetMask\":\"%s\","
                    "\"broadcastAddress\":", ip, mask);
    optional(out, broadcast);
    puts_json(out, ",\"gateway\":");
    optional(out, gateway);
    puts_json(out, ",\"dnsServers\":");
    if (*dns)
        print_json(out, "[\"%s\"]", dns);
    else
        puts_json(out, "null");
    puts_json(out, ",\"macAddress\":");
    optional(out, mac);
    puts_json(out, ",\"mtu\":");
    if (iface.mtu && iface.mtu != UINT32_MAX)
        print_json(out, "%lu", (unsigned long)iface.mtu);
    else
        puts_json(out, "null");
    print_json(out, ",\"dhcpEnabled\":%s,\"dhcpServer\":", ack ? "true" : off ? "false" : "null");
    optional(out, server);
    /* A manual resolver can override the list advertised in the lease. */
    puts_json(out, ",\"dhcpDnsServers\":");
    if (hasDNS) {
        puts_json(out, "[");
        for (int i = 0; i < option.length; i += 4) {
            address(dns, option_ip(option.value + i));
            print_json(out, "%s\"%s\"", i ? "," : "", dns);
        }
        puts_json(out, "]");
    } else
        puts_json(out, "null");
    puts_json(out, "}");
}
