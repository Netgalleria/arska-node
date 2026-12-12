#pragma once

#include <Arduino.h>
#include <WiFi.h>

// Network link and WiFi management (declared for main.cpp / other modules)
void wifi_event_handler(WiFiEvent_t event);
bool connect_wifi();
void scan_and_store_wifis(bool print_out, bool store);