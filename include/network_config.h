#pragma once

#include <IPAddress.h>

// Eteenpäin-esittely, jos Settings on määritelty toisessa headerissa.
// Jos Settings on jo näkyvissä ennen tätä, korvaa tämä #include "settings.h":llä.
//struct Settings;
#include "arska_common.h"

namespace netcfg {

bool is_valid_ipv4(const IPAddress &ip);
bool is_valid_netmask(const IPAddress &mask);
IPAddress effective_gateway(const settings_struct &s);
bool validate_static_settings(const settings_struct &s, const char *&reason);

// Templaatti jätetään headeriin, jotta ETH ja WiFi voivat käyttää samaa kutsua.
template <typename NetIf>
bool apply_static_ip(const settings_struct &s, NetIf &net_if) {
    const char *reason = nullptr;
    if (!s.static_ip_enabled || !validate_static_settings(s, reason)) {
        if (s.static_ip_enabled && reason) {
            Serial.printf("NET: static IP skipped (%s), falling back to DHCP\n", reason);
        }
        return false;
    }

    const IPAddress gw = effective_gateway(s);
    const IPAddress dns1 = gw;
    const IPAddress dns2(1, 1, 1, 1);

    const bool ok = net_if.config(s.net_static_ip, gw, s.net_netmask, dns1, dns2);
    Serial.printf("NET: static IP %s (%s, gw=%s, mask=%s)\n",
                  ok ? "applied" : "config failed",
                  s.net_static_ip.toString().c_str(),
                  gw.toString().c_str(),
                  s.net_netmask.toString().c_str());
    return ok;
}

} // namespace netcfg