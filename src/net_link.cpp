#include "net_link.h"
#include <esp_wifi.h>
#include "arska_common.h"

#define WIFI_LIST_COUNT 6
#define WIFI_OPTION_NOWIFI_SERIAL 1 // 1 if no wifi option in serial console input, else 0

extern settings_struct s;
extern wifi_st wifis[WIFI_LIST_COUNT];
extern int network_count;
extern uint8_t serial_command_state;

extern bool wifi_sta_connected;
extern bool wifi_sta_connection_required;
extern uint32_t wifi_connect_tried_last_ms;
extern uint32_t wifi_sta_connection_ended_ms;
extern bool server_web_running;
extern AsyncWebServer server_web;
extern String wifi_mac_short;

extern void set_timezone_ntp_settings(bool set_ntp);
#ifdef MDNS_ENABLED
extern void start_mdns_service();
#endif
extern void io_tasks(uint8_t state);
extern bool is_wifi_relay(uint8_t ch_type);
extern void clear_serial_input_buffer();

// Note: keep ch_counters extern declaration matching its actual type in your codebase
// extern ChannelCounters ch_counters;

uint16_t wifi_connect_count = 0;

/**
 * @brief Reports (acts on) changing wifi states
 */
void wifi_event_handler(WiFiEvent_t event)
{
  switch (event)
  {
  case ARDUINO_EVENT_WIFI_STA_CONNECTED:
    break;
  case ARDUINO_EVENT_WIFI_STA_GOT_IP:
    wifi_sta_connected = true;

    if (server_web_running)
    {
      Serial.println(F("Restarting web service"));
      server_web.end();
      server_web.begin();
    }

    set_timezone_ntp_settings(true);
#ifdef MDNS_ENABLED
    if (s.mdns_active)
      start_mdns_service();
#endif
    break;
  case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
    if (wifi_sta_connected)
    {
      wifi_sta_connection_ended_ms = millis();
      wifi_sta_connected = false;
    }

    Serial.println(F("Disconnected from WiFi Network"));
    break;
  case ARDUINO_EVENT_WIFI_AP_START:
    Serial.println(F("ESP soft AP started"));
    break;
  case ARDUINO_EVENT_WIFI_AP_STACONNECTED:
    Serial.println(F("Station connected to ESP soft AP"));
    break;
  case ARDUINO_EVENT_WIFI_AP_STADISCONNECTED:
    Serial.println(F("Station disconnected from ESP soft AP"));
    break;
  default:
    break;
  }
}

bool connect_wifi()
{
  uint32_t connect_started;
  wifi_connect_count++;
  wifi_sta_connection_required = strlen(s.wifi_ssid) > 0; // empty SSID -> stay standalone
  wifi_connect_tried_last_ms = millis();

  if (wifi_connect_count == 1)
  { // one handle should be enough
    WiFi.onEvent(wifi_event_handler);
  }

  if (wifi_sta_connection_required)
  {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname("arska");
    Serial.printf(PSTR("Trying to connect wifi [%s] with password [%s]\n"), s.wifi_ssid, s.wifi_password);
    WiFi.begin(s.wifi_ssid, s.wifi_password);
    connect_started = millis();
    while (WiFi.status() != WL_CONNECTED)
    { // Wait for the Wi-Fi to connect
      if (millis() - connect_started > 60000 || WiFi.status() == WL_NO_SSID_AVAIL)
      {
        Serial.println(F("WiFi Failed!"));
        if (WiFi.status() == WL_NO_SSID_AVAIL)
        {
          Serial.printf(PSTR("Wifi %s does not exist.\n"), s.wifi_ssid);
        }
        delay(1000);
        WiFi.disconnect();
        delay(3000);
        break;
      }
      io_tasks(STATE_CONNECTING_WIFI); // leds, reset
      delay(500);
    }
  }
  else
  {
    Serial.println(F("WiFi SSID undefined."));
  }

  if (WiFi.status() == WL_CONNECTED)
  {
    Serial.printf(PSTR("Connected to wifi [%s] with IP Address: %s, gateway: %s \n"), s.wifi_ssid, WiFi.localIP().toString().c_str(), WiFi.gatewayIP().toString().c_str());
    wifi_sta_connected = true;
    WiFi.setAutoReconnect(true);
    WiFi.persistent(true);
    if (wifi_connect_count == 1)
    {
      for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
      {
        if (is_wifi_relay(s.ch[channel_idx].type))
        {
          Serial.printf(PSTR("Reapply wifi relay state %d in init\n"), channel_idx);
          // ch_counters.update_times(channel_idx);
          apply_relay_state(channel_idx, true);
        }
      }
    }
    return true;
  }

  wifi_sta_connected = false;

  Serial.print("Creating AP");

  String APSSID = String("ARSKA-") + wifi_mac_short;
  wifi_country_t country_fi = {"FI", 1, 13, 0, WIFI_COUNTRY_POLICY_MANUAL};
  esp_wifi_set_country(&country_fi);
  int wifi_channel = (int)random(1, 12);
  if (WiFi.softAP(APSSID.c_str(), (const char *)__null, wifi_channel, 0, 3) == true)
  {
    if (wifi_sta_connection_required)
    {
      Serial.printf(PSTR("\nEnter valid WiFi SSID and password:, two methods:\n 1) Connect to WiFi %s and go to url http://%s to update your WiFi info.\n 2) Give WiFi code (see the list above, e.g. WIFI1<enter>) and give WiFi password <enter>.\n\n "), APSSID.c_str(), WiFi.softAPIP().toString().c_str());
      if (Serial)
      {
        clear_serial_input_buffer();
      }
    }
    delay(100);
    serial_command_state = SERIAL_COMMAND_STATE_WAITWIFICODE; // ready to receive commands from serial
  }
  else
  {
    Serial.println(F("Cannot create AP, restarting"));
    log_msg(MSG_TYPE_FATAL, "Cannot create AP, restarting.", true);
    delay(20000);
    ESP.restart();
  }
  Serial.println(F("DEBUG connect_wifi ended false"));
  return false;
}

void scan_and_store_wifis(bool print_out, bool store)
{
  int array_i = 0;
  network_count = WiFi.scanNetworks();
  if (store)
    memset(wifis, 0, sizeof(wifis));

  if (print_out)
  {
    Serial.println("Available WiFi networks:\n");
    if (WIFI_OPTION_NOWIFI_SERIAL == 1)
    {
      Serial.println(PSTR("WIFI0 - WiFi disabled"));
    }
  }

  for (int i = 0; i < network_count; ++i)
  {
    if (WiFi.RSSI(i) < -80)
      continue;
    if (print_out)
      Serial.printf("WIFI%d - %s (%ld)\n", i + WIFI_OPTION_NOWIFI_SERIAL, WiFi.SSID(i).c_str(), WiFi.RSSI(i));
    if (store & (array_i < WIFI_LIST_COUNT))
    {
      wifis[array_i].rssi = WiFi.RSSI(i);
      strncpy(wifis[array_i].ssid, WiFi.SSID(i).c_str(), MAX_ID_STR_LENGTH - 1);
    }
    array_i++;
  }

  if (print_out)
  {
    Serial.println("-");
    if (Serial)
      Serial.flush();
  }
}