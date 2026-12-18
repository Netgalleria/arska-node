#include "network_config.h"
#include <Arduino.h>
// #include "settings_struct.h"  // poista struct settings_struct; headerista, jos käytät tätä
#include "arska_common.h"

namespace netcfg {

bool is_valid_ipv4(const IPAddress &ip) {
    return ip != INADDR_NONE && ip != IPAddress(0, 0, 0, 0);
}

bool is_valid_netmask(const IPAddress &mask) {
    if (!is_valid_ipv4(mask)) return false;

    const uint32_t m = (static_cast<uint32_t>(mask[0]) << 24) |
                       (static_cast<uint32_t>(mask[1]) << 16) |
                       (static_cast<uint32_t>(mask[2]) << 8)  |
                       static_cast<uint32_t>(mask[3]);

    // Hylkää /0 (0.0.0.0) ja /32 (255.255.255.255)
    if (m == 0x00000000UL || m == 0xFFFFFFFFUL) return false;

    const uint32_t inv = ~m;
    return (inv & (inv + 1U)) == 0U;
}

IPAddress effective_gateway(const settings_struct &s) {
    if (is_valid_ipv4(s.net_gateway)) return s.net_gateway;
    return IPAddress(s.net_static_ip[0], s.net_static_ip[1], s.net_static_ip[2], 1);
}

bool validate_static_settings(const settings_struct &s, const char *&reason) {
    if (!s.static_ip_enabled) {
        reason = nullptr;
        return true;
    }
    if (!is_valid_ipv4(s.net_static_ip)) {
        reason = "invalid static IP";
        return false;
    }
    if (!is_valid_netmask(s.net_netmask)) {
        reason = "invalid netmask";
        return false;
    }
    if (s.net_gateway != IPAddress(0, 0, 0, 0) && !is_valid_ipv4(s.net_gateway)) {
        reason = "invalid gateway";
        return false;
    }
    reason = nullptr;
    return true;
}

} // namespace netcfg