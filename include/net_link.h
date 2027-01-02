#pragma once

#include <Arduino.h>
#include <WiFi.h>

#ifdef ARSKA_ENABLE_ETH
#include <ETH.h>
bool net_link_try_ethernet_early();


#define ARSKA_PHY_LAN8720 ETH_PHY_LAN8720
#define ARSKA_CLK_NONE    ETH_CLOCK_GPIO0_IN


/*
#ifndef ARSKA_ETH_PHY_ADDR
#define ARSKA_ETH_PHY_ADDR 0
#endif

#ifndef ARSKA_ETH_MDC_PIN
#define ARSKA_ETH_MDC_PIN 23
#endif

#ifndef ARSKA_ETH_MDIO_PIN
#define ARSKA_ETH_MDIO_PIN 18
#endif

#ifndef ARSKA_ETH_TX_EN_PIN
#define ARSKA_ETH_TX_EN_PIN 21
#endif

#ifndef ARSKA_ETH_TXD0_PIN
#define ARSKA_ETH_TXD0_PIN 19
#endif

#ifndef ARSKA_ETH_TXD1_PIN
#define ARSKA_ETH_TXD1_PIN 22
#endif

#ifndef ARSKA_ETH_CRS_PIN
#define ARSKA_ETH_CRS_PIN 27
#endif

#ifndef ARSKA_ETH_RXD0_PIN
#define ARSKA_ETH_RXD0_PIN 25
#endif

#ifndef ARSKA_ETH_RXD1_PIN
#define ARSKA_ETH_RXD1_PIN 26
#endif


// ESP32-EVB Rev K uses external 50 MHz clock input on GPIO0
#ifndef ARSKA_ETH_CLK_MODE
#define ARSKA_ETH_CLK_MODE ETH_CLOCK_GPIO0_IN
#endif

// Keep power pin disabled by default to avoid unintended GPIO0 strapping interference
#ifndef ARSKA_ETH_POWER_PIN
#define ARSKA_ETH_POWER_PIN -1
#endif
*/
#ifndef ARSKA_ETH_LINK_TIMEOUT_MS
#define ARSKA_ETH_LINK_TIMEOUT_MS 6000
#endif

#ifndef ARSKA_ETH_IP_TIMEOUT_MS
#define ARSKA_ETH_IP_TIMEOUT_MS 10000
#endif

extern bool ethernet_active;

#else

#define ARSKA_PHY_LAN8720 0
#define ARSKA_CLK_NONE    0

#endif // ARSKA_ENABLE_ETH

// Network link and WiFi management (declared for main.cpp / other modules)
void wifi_event_handler(WiFiEvent_t event, WiFiEventInfo_t info);

bool connect_network();
void scan_and_store_wifis(bool print_out, bool store);
bool net_link_connected();

IPAddress net_link_local_ip();
