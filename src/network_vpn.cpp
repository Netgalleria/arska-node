#include "arska_common.h"

#define MAX_SPLIT_ARRAY_SIZE 10 // TODO: check if we do still need fixed array here

// Serial command interface
String serial_command;
uint8_t serial_command_state = SERIAL_COMMAND_STATE_NOPROCESS; // skip in the beginning, until <2
int network_count = 0;

#define WIFI_LIST_COUNT 6

wifi_st wifis[WIFI_LIST_COUNT];
#define WIFI_OPTION_NOWIFI_SERIAL 1 // 1 if no wifi option in serial console input, else 0

void clear_serial_input_buffer()
{
  while (Serial.available())
  {
    Serial.read();
  }
}
#define CONSOLE_SETTINGS_EDITABLE_SECS 120
// Handle (wifi) settings from serial console
void process_settings_serial()
{
  //  handle initial wifi setting from the serial console command line, first 2 minutes only
  // if (!wifi_sta_connected && Serial.available() && millis() < 1000 * 120)
  if ((serial_command_state <= SERIAL_COMMAND_STATE_WAITWIFIPWD) && (!(wifi_sta_connected))))
  {
    if (Serial.available())
    {
      serial_command = Serial.readStringUntil('\n');
      if (serial_command_state == SERIAL_COMMAND_STATE_WAITWIFICODE) // waiting for wifi code or setup string /SSID/PASSWORD/
      {
        // check code validity
        if (serial_command.startsWith("WIFI") && isdigit(serial_command[4]) && serial_command.length() <= 6)
        {
          int wifi_idx = serial_command.substring(4).toInt() - WIFI_OPTION_NOWIFI_SERIAL;
          if (wifi_idx < network_count && wifi_idx >= 0)
          {
            strncpy(s.wifi_ssid, WiFi.SSID(wifi_idx).c_str(), 30);
            Serial.printf(PSTR("Enter password for network %s\n"), WiFi.SSID(wifi_idx).c_str());
            Serial.println();
            if (Serial)
              clear_serial_input_buffer();

            serial_command_state = SERIAL_COMMAND_STATE_WAITWIFIPWD;
          }
          else if (wifi_idx == -1) // no wifi selected, WIFI_OPTION_NOWIFI_SERIAL must be 1
          {
            s.wifi_ssid[0] = 0;
            writeToEEPROM();
            log_msg(MSG_TYPE_FATAL, "Continue with disabled WiFI.", true);
            serial_command_state = SERIAL_COMMAND_STATE_NOPROCESS;
          }
          else
          {
            Serial.println("SERIAL");
            Serial.println(wifi_idx);
          }
        }
      }
      else if (serial_command_state == SERIAL_COMMAND_STATE_WAITWIFIPWD) // waiting for wifi password
      {
        strncpy(s.wifi_password, serial_command.c_str(), 30);
        for (int j = 0; j < strlen(s.wifi_password); j++)
          if (s.wifi_password[j] < 32) // cleanup, line feed
            s.wifi_password[j] = 0;

        Serial.printf(PSTR("Restarting with the new WiFI settings (SSID: %s, password: %s). Wait...\n\n\n"), s.wifi_ssid, s.wifi_password);
        Serial.println();
        if (Serial)
          Serial.flush();
        writeToEEPROM();
        log_msg(MSG_TYPE_FATAL, "Restarting with the new WiFI settings.", true);

        delay(2000);
        ESP.restart();
      }
    }
  }
};

/**
 * @brief Scans wireless networks on the area and stores list to a file.
 * @details description Started from loop-function. Do not run interactively (from a http call).
 *
 */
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
    if (WiFi.RSSI(i) < -80) // too weak signals not listed, could be actually -75
      continue;
    if (print_out)
      Serial.printf("WIFI%d - %s (%ld)\n", i + WIFI_OPTION_NOWIFI_SERIAL, WiFi.SSID(i).c_str(), WiFi.RSSI(i));
    if (store & array_i < WIFI_LIST_COUNT)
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

/**
 * @brief Set the netting source variable based on settings, called after setting change/init
 *
 * @return true
 * @return false
 */
bool set_netting_source()
{
  // TODO: tähän voisi lisätä myös päättelyn onko sitä ylimääräistä vai ei, vai?

  // primary grid measurement
  if (s.energy_meter_type != ENERGYM_NONE)
  {
    vars.set(VARIABLE_NET_ESTIMATE_SOURCE, VARIABLE_NET_ESTIMATE_SOURCE_MEAS_ENERGY);
    return true;
  }
  // secondary production measurement
  else if (s.production_meter_type != PRODUCTIONM_NONE)
  {
    vars.set(VARIABLE_NET_ESTIMATE_SOURCE, VARIABLE_NET_ESTIMATE_SOURCE_MEAS_PRODUCTION);
    return true;
  }
  // tertiary local solar forecast
  else if (strlen(s.forecast_loc) > 2)
  {
    vars.set(VARIABLE_NET_ESTIMATE_SOURCE, VARIABLE_NET_ESTIMATE_SOURCE_SOLAR_FORECAST);
    return true;
  }
  else
  {
    vars.set(VARIABLE_NET_ESTIMATE_SOURCE, 0L);
    return false;
  }
}

/**
 * @brief Reads settings from eeprom to s and s_influx data structures
 *
 */
void readFromEEPROM()
{
  int eeprom_used_size = sizeof(s);
  EEPROM.begin(eeprom_used_size); // TODO:
  EEPROM.get(eepromaddr, s);
  Serial.printf(PSTR("readFromEEPROM: Reading settings from eeprom, Size: %d\n"), eeprom_used_size);
  EEPROM.end();

  hw_template_idx = get_hw_template_idx(s.hw_template_id); // update cached variable

  if (s.netting_period_sec == 0)
  { // TODO: should not happen normally, only if not well resetted
    s.netting_period_sec = 900;
  }

#ifdef REMOTE_ENABLED
  s.wg_private_key[MAX_WG_KEY_LENGTH - 1] = '\0'; // null termination
#endif

#ifdef PRICE_ELERING_ENABLED
  // convert old Elering codes to EntsoE codes,
  if (strncmp(s.entsoe_area_code, "elering:", 8) == 0)
  {
    Serial.printf(PSTR("Converting Elering country code %s -> "), &s.entsoe_area_code[8]);
    get_entsoe_country_code(&s.entsoe_area_code[8], s.entsoe_area_code);
    Serial.println(s.entsoe_area_code);
    writeToEEPROM();
  }

#endif

  set_netting_source();

  ch_prio_sort(); // experimental, keep sorted channel array up to date
}

/**
 * @brief Writes settings to eeprom
 *
 */
void writeToEEPROM()
{
  set_netting_source();
  // is directly called for critical update
  int eeprom_used_size = sizeof(s);
  // sizeof(channel_struct);
  // sizeof(rule_struct);
  // sizeof(statement_st);
  EEPROM.begin(eeprom_used_size);
  EEPROM.put(eepromaddr, s); // write data to array in ram
  bool commit_ok = EEPROM.commit();
  Serial.printf(PSTR("writeToEEPROM: Writing %d bytes to eeprom. Result %s, check_value %d\n"), eeprom_used_size, commit_ok ? "OK" : "FAILED", s.check_value);
  if (eeprom_used_size > 4096)
    Serial.println(PSTR("DATA STRUCTURE WRITTEN TO EEPROM IS TOO BIG"));

  EEPROM.end();

  ch_prio_sort(); // experimental, keep sorted channel array up to date
}

/**
 * @brief Utility function to make http request, stores result to a cache file if defined
 *
 * @param url Url to call
 * //@param cache_file_name optional cache file name to store result
 * @return String
 */
#define CONNECT_TIMEOUT_EXTERNAL 30 // unsecure http is not really used in external communication
#define CONNECT_TIMEOUT_INTERNAL 5

String httpGETRequest(const char *url, int32_t connect_timeout_s)
{
  uint32_t call_started = millis();
  WiFiClient wifi_client;

  HTTPClient http;
  http.setReuse(false);
  // http.useHTTP10(true); // for json input, maybe also for disable chunked response

  http.setConnectTimeout(connect_timeout_s * 1000);
  http.begin(wifi_client, url); //  IP address with path or Domain name with URL path

  delay(100);
  int httpResponseCode = http.GET(); //  Send HTTP GET request

  String payload = "{}";

  if (httpResponseCode > 0)
  {
    payload = http.getString();
  }
  else
  {
    Serial.printf(PSTR("Error, httpResponseCode: %d in time %lu\n"), httpResponseCode, (millis() - call_started));
    http.end();
    return String("");
  }
  // Free resources
  http.end();

  return payload;
}

// [EXTRACTED -> src/sensors_temp.cpp (orig lines 3545-3736)]

#ifdef REMOTE_ENABLED

#include <WireGuard-ESP32.h>

typedef struct
{
  uint16_t id;
  char name[MAX_WG_HOST_LENGTH];
  uint32_t gw_ip;
  uint32_t netmask;
  char public_key[MAX_WG_KEY_LENGTH];
  uint16_t port;
  char hostname[MAX_WG_HOST_LENGTH];

} wg_peer_st;

#define WG_PEER_COUNT 2
wg_peer_st wg_peers[WG_PEER_COUNT] = {
    {0, "undefined", 0, 0, "", 0, ""},
    {2, "Arska - test", (10) + (10 << 8) + (0 << 16) + (1 << 24), (255) + (255 << 8) + (0 << 16) + (0 << 24), "VBdULdt0f5jWnvXFBcE0uM7mCfqJbEnogZo5jFk1LSc=", 51822, "vpn.arska.info"}};
// 167789056, 1107296266

unsigned long last_wg_handshake = 0;
#define WG_HANDSHAKE_INTERVAL_SEC 180

static WireGuard wg;

int get_peer_idx(int id)
{
  for (int peer_idx = 0; peer_idx < WG_PEER_COUNT; peer_idx++)
  {
    if (id == wg_peers[peer_idx].id)
    {
      return peer_idx;
    }
  }
  Serial.printf("DEBUG get_hw_template_idx for %d returned -1\n", id);
  return 0;
}

bool wg_handshake(bool force_reconnect)
{
  if (!wifi_sta_connected)
  {
    wg_status = REMOTE_STATUS_NO_INTERNET;
    return false;
  }

  if (strlen(s.wg_private_key) < 44)
  {
    wg_status = REMOTE_STATUS_INVALID_PARAMS;
    return false;
  }
  if (s.wg_peer_id == 0)
  {
    wg_status = REMOTE_STATUS_UNDEFINED;
    return false;
  }

  last_wg_handshake = millis();
  if (s.wg_expires < time(nullptr))
  {
    if (wg.is_initialized())
    {
      log_msg(MSG_TYPE_INFO, "Remote connection expired.", true);
      wg.end();
      s.wg_expires = 0;
      wg_status = REMOTE_STATUS_EXPIRED;
      writeToEEPROM();
    }
    return false;
  }
  yield();

  // time_t now_infunc = time(nullptr);
  // localtime_r(&now_infunc, &tm_struct);
  //  snprintf(date_str, sizeof(date_str), "%04d-%02d-%02dT%02d:%02d:%02d", tm_struct.tm_year + 1900, tm_struct.tm_mon + 1, tm_struct.tm_mday, tm_struct.tm_hour, tm_struct.tm_min, tm_struct.tm_sec);

  int wg_peer_idx = get_peer_idx(s.wg_peer_id);
  if (wg_peer_idx == 0)
  {
    wg_status = REMOTE_STATUS_INVALID_PARAMS;
    return false;
  }

  bool test_ok = test_host(IPAddress(wg_peers[wg_peer_idx].gw_ip), 2);

  yield();

  if (!wg.is_initialized() || !test_ok)
  {
    if (wg.is_initialized())
      wg.end();
    // Serial.print(date_str);
    Serial.print(" connecting wg:");

    wg.begin(
        s.wg_local_ip, wg_peers[wg_peer_idx].netmask, wg_peers[wg_peer_idx].port, wg_peers[wg_peer_idx].gw_ip,
        s.wg_private_key,
        wg_peers[wg_peer_idx].hostname,
        wg_peers[wg_peer_idx].public_key,
        wg_peers[wg_peer_idx].port, IPAddress(0, 0, 0, 0), IPAddress(0, 0, 0, 0) // filters
        ,
        false // default interface
    );
  }
  if (!wg.is_initialized())
    wg_status = REMOTE_STATUS_NOT_INITIATED;
  else
    wg_status = test_host(IPAddress(wg_peers[wg_peer_idx].gw_ip), 2) ? REMOTE_STATUS_OK : REMOTE_STATUS_TEST_FAILED;
  // test_ok = test_host(IPAddress(wg_peers[wg_peer_idx].gw_ip), 2);
  return (wg_status == REMOTE_STATUS_OK);
}

// WireGuard configuration --- UPDATE this configuration from JSON

#endif

#ifdef MDNS_ENABLED

void start_mdns_service()
{
  // initialize mDNS service
  esp_err_t err = mdns_init();
  if (err)
  {
    Serial.printf("MDNS Init failed: %d\n", err);
    return;
  }
  else
    Serial.println("Started mDNS.");
  // set hostname
  mdns_hostname_set(s.mdns_id);
  // set default instance
  mdns_instance_name_set("Arska Energy");
  mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
}
#endif

