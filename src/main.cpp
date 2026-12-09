#include <esp_wifi.h>
#include "arska_common.h"
// --- Globals moved from arska_common.h ---
const char *host_prices PROGMEM = "web-api.tp.entsoe.eu";
const char *host_prices_elering PROGMEM = "dashboard.elering.ee";
const char *host_fcst_fmi PROGMEM = "cdn.fmi.fi";
const char *entsoe_ca_filename PROGMEM = "/data/sectigo_ca.pem";
const char *fmi_ca_filename PROGMEM = "/data/GEANTOVRSACA4.cer";
const char *elering_ca_filename PROGMEM = "/data/GTS_Root_R4.pem";
const char *host_releases PROGMEM = "iot.netgalleria.fi";
const char *timezone_info_eet PROGMEM = "EET-2EEST,M3.5.0/3,M10.5.0/4";
const char *timezone_info_cet PROGMEM = "CET-1CEST,M3.5.0/02,M10.5.0/03";
const char *default_http_password PROGMEM = "arska";
const char *filename_config_in = "/cache/config_in.json";
const char *template_filename PROGMEM = "/data/templates.json";
const char *shadow_settings_filename PROGMEM = "/shadow_settings.json";
const char *ntp_server_1 PROGMEM = "europe.pool.ntp.org";
const char *ntp_server_2 PROGMEM = "time.google.com";
const char *ntp_server_3 PROGMEM = "time.windows.com";
time_t next_read_channels_stats_ts = 0;
bool load_manager_discharge_in_overload = false;
const char compile_date[] = __DATE__ " " __TIME__;
char version_fs[45];
String version_fs_base;     //= "";
uint8_t now_updating = 255; // could be included in /application query and outputted to /update page
char ca_cert_buffer[3000];
// setInternalTime declared in arska_common.h
int64_t getTimestamp(int year, int mon, int mday, int hour, int min, int sec);

/**
 * @brief Return true if line is chunk size line in the http response
 *
 * @param line
 * @return true
 * @return false
 */
bool is_chunksize_line(String line)
{
  // if line length between 2 and 5, ends with cr and all chars except the last one are hex numbersx
  if (line.charAt(line.length() - 1) != 13 || line.length() > 4 || line.length() < 2) // garbage line ends with cr
    return false;
  for (int i = 0; i < line.length() - 2; i++)
  {
    if (!isxdigit(line.charAt(i)))
      return false;
  }
  Serial.printf(PSTR("Garbage/chunk size removed [%s] (%d) %d\n"), line.substring(0, line.length() - 1).c_str(), line.length(), (int)line.charAt(0));
  return true;
}

/**
 * @brief Set the internal clock from RTC or browser
 *
 * @param epoch  epoch (seconds in GMT)
 * @param microseconds
 */
void setInternalTime(uint64_t epoch, uint32_t us)
{
  struct timeval tv;
  tv.tv_sec = epoch;
  tv.tv_usec = us;
  settimeofday(&tv, NULL);
}

// https://werner.rothschopf.net/microcontroller/202112_arduino_esp_ntp_rtc_en.htm
/**
 * @brief Get the Timestamp based of date/time components
 *
 * @param year
 * @param mon
 * @param mday
 * @param hour
 * @param min
 * @param sec
 * @return int64_t
 */
int64_t getTimestamp(int year, int mon, int mday, int hour, int min, int sec)
{
  const uint16_t ytd[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};                /* Anzahl der Tage seit Jahresanfang ohne Tage des aktuellen Monats und ohne Schalttag */
  int leapyears = ((year - 1) - 1968) / 4 - ((year - 1) - 1900) / 100 + ((year - 1) - 1600) / 400; /* Anzahl der Schaltjahre seit 1970 (ohne das evtl. laufende Schaltjahr) */
  int64_t days_since_1970 = (year - 1970) * 365 + leapyears + ytd[mon - 1] + mday - 1;
  if ((mon > 2) && (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0)))
    days_since_1970 += 1; /* +Schalttag, wenn Jahr Schaltjahr ist */
  return sec + 60 * (min + 60 * (hour + 24 * days_since_1970));
}

// *** Application Logic Core Functions
// * Variables calculations
void calculate_forecast_variables();
void calculate_meter_based_variables();
void calculate_price_rank_variables();
void calculate_time_based_variables();

// * Channel handling
void calculate_channel_states();
void ch_prio_sort();
long channel_history_cumulative_minutes(int channel_idx, int periods);
int get_channel_active_rule_idx(int channel_idx);
int get_channel_to_switch_prio(bool is_rise);
bool is_force_state_valid(int channel_idx);

// * Relay handling
void set_relays(bool grid_protection_delay_used);
bool apply_relay_state(int channel_idx, bool init_relay);
bool switch_http_relay(int channel_idx, bool up);
bool is_local_relay(uint8_t type);
bool is_wifi_relay(uint8_t type);
bool test_set_gpio_pinmode(int channel_idx, bool set_pinmode);
void updateShiftRegister();

time_t get_block_start_ts(const time_t time);
int get_variable_history_idx(int id);
time_t get_netting_period_start_time(time_t ts);
bool set_netting_source();

// *** Application Interface Functions
// * Get data from external sources
bool get_backup_country_code(const char *entsoe_country_code, char *backup_country_code);
bool get_entsoe_country_code(const char *backup_country_code, char *entsoe_country_code);
bool get_price_data_elering(char *country_code);

bool get_price_data_entsoe();

void read_energy_meter();
bool read_energy_meter_han_wifi();
bool read_energy_meter_shelly3em();
// bool receive_energy_meter_han_direct_2();
void process_energy_meter_readings();

void read_production_meter();
bool read_inverter_fronius_data(long int &total_energy, long int &current_power);
#ifdef INVERTER_SMA_MODBUS_ENABLED
bool read_inverter_sma_data(long int &total_energy, long int &current_power);
#endif

#ifdef SENSOR_DS18B20_ENABLED
void print_onewire_address(DeviceAddress deviceAddress);
bool read_ds18b20_sensors();
bool scan_sensors();
#endif

#ifdef METER_HAN_ENABLED
bool parse_han_message();
#endif

// * Read Utilities
String httpGETRequest(const char *url, int32_t connect_timeout_s);
// String read_http11_line(WiFiClientSecure *client_https);
//  bool modbus_callback(Modbus::ResultCode event, uint16_t transactionId, void *data);
long int get_mbus_value(IPAddress remote, const int reg_offset, uint16_t reg_num, uint8_t modbusip_unit);

// * HAN P1 message parsing
// bool get_han_dbl(String *strp, const char *obis_code, double *returned);
bool get_han_dbl(const char *rowp, const char *obis_code, double *returned);
// bool get_han_ts(String *strp, time_t *returned);
bool get_han_ts(const char *strp, time_t *returned);
bool parse_han_row(const char *row_in_p, bool *three_phase_detected);

// * Json node values to memory
bool ajson_str_to_mem(JsonVariant parent_node, char *doc_key, char *tostr, size_t buffer_length);
bool ajson_bool_get(JsonVariant parent_node, char *doc_key, bool default_val);
int32_t ajson_int_get(JsonVariant parent_node, char *doc_key, int32_t default_val);
float ajson_float_get(JsonVariant parent_node, char *doc_key, float default_val);
IPAddress ajson_ip_get(JsonVariant parent_node, char *doc_key, IPAddress default_val);

time_t ElementToUTCts(String elem);
String getElementValue(String outerXML);

#ifdef INFLUX_REPORT_ENABLED
// * Write to external destinations, Influx
bool update_prices_to_influx();
void add_period_variables_to_influx_buffer(time_t ts_report);
bool write_buffer_to_influx();
bool write_point_buffer_influx(InfluxDBClient *ifclient, Point *point_buffer);
#endif

#ifdef BATTERY_ENABLED
bool ch_is_profile_based(int channel_idx);
int8_t ch_consuming_profile(uint8_t profile);
#endif

// * Config store/read, Backup, restore
void readFromEEPROM();
void writeToEEPROM();
void reset_config();
void create_settings_doc(DynamicJsonDocument &doc, bool include_password);
bool create_shadow_settings();
bool read_shadow_settings();
bool store_settings_from_json_doc_dyn(DynamicJsonDocument doc);

// * Update Firmware, filesystem
void flash_update_ended();
void fs_update_ended();
bool get_releases();
void update_firmware_partition(uint8_t partition_type);
t_httpUpdate_return update_fs();
void handleFirmwareUpdate(AsyncWebServerRequest *request, const String &filename, size_t index, uint8_t *data, size_t len, bool final);
t_httpUpdate_return update_program();

// * System time
// void set_timezone_ntp_settings(bool set_tz, bool set_ntp);
void set_timezone_ntp_settings(bool set_ntp);

// * Real-time-clock, currently deprecated,
void getRTC();
void setRTC();
void ntp_time_is_set(bool from_sntp);

// * System management
void loop_watchdog(void *pvParameters);
void cooling(uint8_t cool_down_to_f, uint32_t max_wait_ms);
void io_tasks(uint8_t state);
// void log_msg(uint8_t type, const char *msg, bool write_to_file);
void log_msg(uint8_t type, const char *msg, bool write_to_file, bool update_last_msg);

// * Web interface, get
void onWebApplicationGet(AsyncWebServerRequest *request);
void onWebPricesGet(AsyncWebServerRequest *request);
void onWebSeriesGet(AsyncWebServerRequest *request);
void onWebSettingsGet(AsyncWebServerRequest *request);
void onWebStatusGet(AsyncWebServerRequest *request);
void onWebUpdateGet(AsyncWebServerRequest *request);
void onWebUploadConfigPost(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total);
void onWebWifisGet(AsyncWebServerRequest *request);

// * Web interface, post
void onWebSettingsPost(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total);
void onWebUpdatePost(AsyncWebServerRequest *request);
void onScheduleUpdatePost(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total);

// * Utility
long round_divide(long lval, long divider);
int get_hw_template_idx(int id);
void ts_to_date_str(time_t *tsp, char *out_str);

// wifi connectivity
bool connect_wifi();
void scan_and_store_wifis(bool print_out, bool store);
void wifi_event_handler(WiFiEvent_t event);
bool test_host(IPAddress hostip, uint8_t);

//* System main functions, naming from Arduino platform
void setup();
void loop();

// String read_chunked_line(WiFiClientSecure &client, String stop_tag);

IPAddress IP_UNDEFINED(0, 0, 0, 0);

/**/
#ifdef PING_ENABLED
bool ping_enabled = true;
/**
 * @brief test/ping connection to a host
 *
 * @param hostip
 * @param count
 * @return true
 * @return false
 */
bool test_host(IPAddress hostip, uint8_t count = 5)
{
  Serial.printf("Pinging %s\n", hostip.toString().c_str());
  yield();
  bool success = Ping.ping(hostip, count);
  Serial.println(success ? "success" : "no response");
  return success;
}
#else
bool ping_enabled = false;
bool test_host(IPAddress hostip, uint8_t count = 5) return true; // stub, not in use

#endif

tm tm_struct;

// for timezone https://github.com/nayarsystems/posix_tz_db/blob/master/zones.csv

bool wifi_sta_connection_required = false;
bool wifi_sta_connected = false;
uint32_t wifi_sta_connection_ended_ms = 0; //!< disconnected (after succesfull connection), restart if enough time since first try
uint32_t wifi_connect_tried_last_ms = 0;   //!< reconnect if enough time since first try

bool config_resetted = false; // true if configuration cleared when version upgraded
bool fs_mounted = false;      // true
bool cooling_down_state = false;

#ifdef DEBUG_FILE_ENABLED
const char *debug_filename PROGMEM = "/data/log.txt";
#endif

msg_st last_msg; //!< last system message
tm tm_struct_g;  //!< time structure variables for splitting time stamp
tm tm_struct_l;

time_t get_hour_start_ts(time_t ts)
{
  return ((int)(ts / SECONDS_IN_HOUR)) * SECONDS_IN_HOUR;
}

/**
 * @brief Utility, writes date string generated from a time stamp to memory buffer
 *
 * @param tsp
 * @param out_str
 */
void ts_to_date_str(time_t *tsp, char *out_str)
{
  tm tm_local;
  gmtime_r(tsp, &tm_local);
  sprintf(out_str, "%04d-%02d-%02dT%02d:%02d:00Z", tm_local.tm_year + 1900, tm_local.tm_mon + 1, tm_local.tm_mday, tm_local.tm_hour, tm_local.tm_min);
}

/**
 * @brief Store latest log message
 *
 * @param type
 * @param msg
 * @param write_to_file
 */
void log_msg(uint8_t type, const char *msg, bool write_to_file, bool update_last_msg)
{

  time_t now = time(nullptr);
  if (update_last_msg)
  {
    memset(last_msg.msg, 0, ERROR_MSG_LEN);
    strncpy(last_msg.msg, msg, (ERROR_MSG_LEN - 1));
    last_msg.type = type;
    last_msg.ts = now;
  }

#ifdef DEBUG_FILE_ENABLED
  char datebuff[48];
  if (write_to_file && fs_mounted)
  {
    File log_file = FILESYSTEM.open(debug_filename, "a");
    if (!log_file)
    {
      Serial.println(F("Cannot open the log file."));
      return;
    }
    gmtime_r(&now, &tm_struct_g);
    snprintf(datebuff, sizeof(datebuff),"%04d-%02d-%02dT%02d:%02d:%02dZ (%lu)", tm_struct_g.tm_year + 1900, tm_struct_g.tm_mon + 1, tm_struct_g.tm_mday, tm_struct_g.tm_hour, tm_struct_g.tm_min, tm_struct_g.tm_sec, millis());
    log_file.printf("%s %d %s\n", datebuff, (int)type, msg);
    log_file.close();
    // debug debug
    // Serial.println("Writing to log file:");
    Serial.printf("%s %d %s\n", datebuff, (int)type, msg);
  }
#endif
}

AsyncWebServer server_web(80);
bool server_web_running = false;

// Clock functions, supports optional DS3231 RTC
bool rtc_found = false;

const int price_variable_blocks[] = {9, 24}; //!< price ranks are calculated in 9 and 24 period windows

time_t prices_first_period = 0;

time_t prices_record_start;
// time_t prices_record_end_excl;
time_t prices_expires_ts = 0;

uint8_t chstate_transit[CHANNEL_COUNT]; // logging why the channel is in this state, latest transit decision (also blocking)

// Jos LMGMT blokkaa niin palataan entiseen eli käytännössä syyksi muuttuu CH_STATE_BYLMGMT
// Mutta ehdot lasketaan uusiksi, joten ei syytä jättää transitioon pidemmäksi aikaa, mutta priorisointi tehdään vasta myöhemmin
//  katso calculate_channel_states, get_channel_to_switch_prio
//  voisi olla paras tehdä aina prio-sortattu taulukko kanavista

// String url_base = "/api?documentType=A44&processType=A16";
const char *url_base PROGMEM = "/api?documentType=A44&processType=A16";
// API documents: https://transparency.entsoe.eu/content/static_content/Static%20content/web%20api/Guide.html#_areas

time_t next_query_price_data_ts = 0;
time_t next_query_fcst_data_ts = 0;

// https://transparency.entsoe.eu/api?securityToken=XXX&documentType=A44&In_Domain=10YFI-1--------U&Out_Domain=10YFI-1--------U&processType=A16&outBiddingZone_Domain=10YCZ-CEPS-----N&periodStart=202104200000&periodEnd=202104200100
const int httpsPort = 443;

// #ifdef RTC_DS3231_ENABLED

// RTC_DS3231 rtc; //!< Real time clock object
/*

   Take a broken-down time and convert it to calendar time (seconds since the Epoch 1970)
   Expects the input value to be Coordinated Universal Time (UTC)

   Parameters and values:
   - year  [1970..2038]
   - month [1..12]  ! - start with 1 for January
   - mday  [1..31]
   - hour  [0..23]
   - min   [0..59]
   - sec   [0..59]
   Code based on https://de.wikipedia.org/wiki/Unixzeit example "unixzeit"
*/
// Utility function to convert datetime elements to epoch time

// internal temperature, updated only if hw extensions
uint8_t cpu_temp_f = 128;

#ifdef COOLINGEXPR_ENABLED
#ifdef __cplusplus
extern "C"
{
#endif
  uint8_t temprature_sens_read();
#ifdef __cplusplus
}
#endif
uint8_t temprature_sens_read();

uint32_t last_temp_read = millis();
#endif // COOLINGEXPR_ENABLED

/**
 * @brief Check whether file system is up-to-date. Compares version info in the code and a filesystem file.
 *
 * @return true
 * @return false
 */
bool check_filesystem_version()
{
  bool is_ok;
  if (!fs_mounted)
    return false;

  String current_version;
  File info_file = FILESYSTEM.open("/data/version.txt", "r");

  if (info_file.available())
  {
    String current_fs_version = info_file.readStringUntil('\n'); // e.g. 0.92.0-rc1.1102 - 2022-09-28 12:24:56
    version_fs_base = current_fs_version.substring(0, current_fs_version.lastIndexOf('.'));
    Serial.printf("version_fs_base: %s ,  VERSION_BASE %s\n", version_fs_base.c_str(), VERSION_BASE);
    strncpy(version_fs, current_fs_version.c_str(), sizeof(version_fs) - 1);
    is_ok = version_fs_base.equals(VERSION_BASE);
    if (is_ok)
      Serial.println("No need for filesystem update.");
    else
      Serial.println("Filesystem update required.");
  }
  else
  {
    is_ok = false;
    Serial.println(F("Cannot open version.txt for reading."));
  }

  info_file.close();
  return is_ok;
}
RTC_NOINIT_ATTR time_t last_state_update_rtcmem;
RTC_NOINIT_ATTR long variable_history_guard_value;
RTC_NOINIT_ATTR long variable_history[HISTORY_VARIABLE_COUNT][MAX_HISTORY_PERIODS];

uint8_t channel_attr[CHANNEL_COUNT];

RTC_NOINIT_ATTR uint16_t channel_history_s[CHANNEL_COUNT][MAX_HISTORY_PERIODS]; // channel uptime history in seconds
const int history_variables[HISTORY_VARIABLE_COUNT] = {VARIABLE_SELLING_ENERGY, VARIABLE_PRODUCTION_ENERGY, VARIABLE_SOC_BASE_0};

char error_msg_buf[ERROR_MSG_LEN]; // global buffer
/**
 * @brief Returns idx of history variable based on variable id in history variable array
 *
 * @param id
 * @return int
 */
int get_variable_history_idx(int id)
{
  for (int i = 0; i < HISTORY_VARIABLE_COUNT; i++)
    if (history_variables[i] == id)
      return i;
  return -1;
}

#ifdef SENSOR_DS18B20_ENABLED
bool sensor_ds18b20_enabled = true;
// see: https://randomnerdtutorials.com/esp8266-ds18b20-temperature-sensor-web-server-with-arduino-ide/

time_t temperature_updated_ts = 0;

// Setup a oneWire instance to communicate with any OneWire devices
OneWire oneWire(ONEWIRE_DATA_GPIO);

// Pass our oneWire reference to Dallas Temperature sensor
DallasTemperature sensors(&oneWire);
float ds18B20_temp_c;
int sensor_count = 0;
#else
bool sensor_ds18b20_enabled = false;
#endif

time_t next_process_ts = 0;           // start reading as soon as you get to first loop
time_t next_energy_meter_read_ts = 0; // start reading as soon as you get to first loop

// experimental 0.93
int grid_protection_delay_max = 0;  // TODO: still disabled (=0),later set to admin parameters
int grid_protection_delay_interval; // random, init in setup()

time_t recorded_period_start_ts = 0; // first period: boot time, later period starts
time_t current_period_start_ts = 0;  //!< updated in loop
time_t previous_period_start_ts = 0;
time_t day_start_local = 0; //<! epoch time stamp of 00:00 in local time, TODO: DST change days

time_t processing_started_ts = 0; //<! timestamp of time clock was set and actual data processing started
bool first_loop_ended = false;    //<! true after running first time loop() to the and start to serve UI

time_t production_meter_read_last_ts = 0; //!< ts of last succesfull inverter read
long int production_meter_read_last = 0;  //!< last succesfull inverter value

// Energy meter globals
// Values directly read from the meter
time_t energy_meter_ts_latest;
volatile double energy_meter_cumulative_latest_in_vol = 0;  //!< Energy meter last import value
volatile double energy_meter_cumulative_latest_out_vol = 0; //!< Energy meter last export value
double energy_meter_power_latest_in = 0;
double energy_meter_power_latest_out = 0;
double energy_meter_current_latest[3] = {0, 0, 0};

// Previous cumulative values, used to set period start value when period changes
double energy_meter_value_previous_in = 0;  //!< Energy meter last import value
double energy_meter_value_previous_out = 0; //!< Energy meter last export value

// Energy meter cumulative values in the beginning of the period (or last measurement in the end of the previous period)
double energy_meter_cumulative_periodstart_in = 0;  //!< Energy meter import value in the end of last period
double energy_meter_cumulative_periodstart_out = 0; //!< Energy meter export value in the end of last period

// Calculated values
float energy_meter_power_netin = 0;    //!< Energy meter last, momentary power value
float energy_meter_period_power_netin; // avg power in withing period, W
float energy_meter_period_netin = 0;   //< Netted incoming energy during this period

// Energy meter read timestamps and counters
uint32_t energy_meter_last_read_started_ms = 0; // starting time of latest reading process
time_t energy_meter_period_first_read_ts = 0;
time_t energy_meter_read_succesfully_ts = 0; //!< Last time meter was read successfully, set in process_energy_meter_readings
uint32_t energy_meter_read_ok_count = 0;
uint32_t energy_meter_read_all_count = 0; //!< all meter reads
// time_t energy_meter_read_last_ts = 0; // vain shellyllä, voisi kai korvata energy_meter_read_succesfully_ts

// task requests to be fullfilled in loop asyncronously
// bool todo_in_loop_update_price_rank_variables = false;
bool todo_in_loop_influx_write = false;
bool todo_in_loop_restart = false;
bool todo_calculate_ranks_period_variables = false;

// bool todo_in_loop_test_gpio = false; //!< gpio should be tested in loop
// int gpio_to_test_in_loop = -1;       //!< if not -1 then gpio should be tested in loop
bool todo_in_loop_scan_wifis = false;
bool todo_in_loop_scan_sensors = false;
bool todo_in_loop_set_relays = false;
bool todo_in_loop_get_releases = false;
bool todo_in_loop_write_to_eeprom = false;
bool todo_in_loop_update_firmware_partition = false;

bool todo_in_loop_reapply_relay_states = false;
bool relay_state_reapply_required[CHANNEL_COUNT]; // if true channel parameters have been changed and r

bool todo_in_loop_save_time_to_rtc = false;

#ifdef BATTERY_ENABLED
channel_type_st channel_types[CHANNEL_TYPE_COUNT] = {{CH_TYPE_UNDEFINED, "undefined", false}, {CH_TYPE_GPIO_USER_DEF, "GPIO", false}, {CH_TYPE_SHELLY_1GEN, "Shelly Gen 1", false}, {CH_TYPE_SHELLY_2GEN, "Shelly Gen 2", false}, {CH_TYPE_TASMOTA, "Tasmota", false}, {CH_TYPE_GPIO_USR_INVERSED, "GPIO, inversed", true}, {CH_TYPE_FRONIUS_GEN24_MODBUS_TCP, "Fronius GEN24 Plus charging (int)", true}};
#else
channel_type_st channel_types[CHANNEL_TYPE_COUNT] = {{CH_TYPE_UNDEFINED, "undefined", false}, {CH_TYPE_GPIO_USER_DEF, "GPIO", false}, {CH_TYPE_SHELLY_1GEN, "Shelly Gen 1", false}, {CH_TYPE_SHELLY_2GEN, "Shelly Gen 2", false}, {CH_TYPE_TASMOTA, "Tasmota", false}, {CH_TYPE_GPIO_USR_INVERSED, "GPIO, inversed", true}};
#endif
// hw_template_st hw_templates[HW_TEMPLATE_COUNT] = {{0, "manual", {ID_NA, ID_NA, ID_NA, ID_NA}}, {1, "esp32lilygo-4ch", {21, 19, 18, 5}}, {2, "esp32wroom-4ch-a", {32, 33, 25, 26}}, {3, "devantech-esp32lr42", {33, 25, 26, 27}}};
/*
{
  int id;
  const char *name;
  uint8_t locked_channels;
  uint8_t relay_id[HW_TEMPLATE_GPIO_COUNT];
  uint8_t energy_meter_gpio;
  hw_io_struct hw_io;
};

|----------------------------------------------------------------------------------------------------------------------|
|    |                     |  fixed  | relay gpios/ids |  energy meter |           led  | rst btn | rst btn | shift    |
| id | board code          |  relays | relay gpios/ids |         gpios |        id/gpio |    gpio |  normal | reg gpio |
|--------------------------|---------|-----------------|---------------|----------------|---------|---------|----------|
| 0  | manual              |       0 |               ? |             ? |              - |       - |       - |        - |
| 1  | esp32lilygo-4ch     |       4 |   21, 19, 18, 5 |            36 | single 25,-, - |       - |       - |        - |
| 2  | esp32wroom-4ch-a    |       4 |  32, 33, 25, 26 |            35 |              - |       - |       - |        - |
| 3  | devantech-esp32lr42 |       4 |  33, 25, 26, 27 |            NA |              - |       - |       - |        - |
| 4  | shelly-pro-1        |       1 |          ids: 0 |            NA |        4, 3, 2 |      35 |     LOW |  4,13,14 |
| 5  | olimex-esp32-evb    |       2 |          32, 33 |  36 (uext rx) |                |       - |       - |        - |
| 6  | shelly-pro-2        |       2 |       ids: 0, 1 |            NA |        4, 3, 2 |      35 |     LOW |  4,13,14 |
| 7  | hw-p1-meter         |       0 |       ids: 0, 1 |            16 |rev 33R,25G,B26 |       2 |    HIGH |        - |
| 8  | esp32s3lilygo-6ch   |       6 |ids: 0,1,2,3,4,5 |            44 |        43,1,2  |       - |      -  |    6,7,5 |
|--------------------------|---------|-----------------|---------------|----------------|---------|---------|----------|

Extra notes about the boards:
- manual: all pins configured from the UI
- devantech-esp32lr42: no extra pins

Attributes:
- fixed relays: number of relays on hw, which cannot be edited
- energy_meter_gpio: gpio of HAN P1 meter input (RXD)
- extended: SN74hc595 shift register and leds supported,  current some Shelly pro models

Additional reserved gpios:
-  ONEWIRE_DATA_GPIO 27

  uint8_t reset_button_gpio;
  bool shiftreg_relay_output; // false
  uint8_t rclk_gpio;    // if shifted
  uint8_t ser_gpio;
  uint8_t srclk_gpio;

*/
hw_template_st hw_templates[HW_TEMPLATE_COUNT] = {
    {0, "manual", 0, {ID_NA, ID_NA, ID_NA, ID_NA, ID_NA, ID_NA}, ID_NA, ID_NA, {ID_NA, GPIO_STATE_NA, false, ID_NA, ID_NA, ID_NA, STATUS_LED_TYPE_NONE, {ID_NA, ID_NA, ID_NA}}},
    {1, "esp32lilygo-4ch", 4, {21, 19, 18, 5, ID_NA, ID_NA}, 36, ID_NA, {ID_NA, GPIO_STATE_NA, false, ID_NA, ID_NA, ID_NA, STATUS_LED_TYPE_SINGLE_LOWACTIVE, {25, ID_NA, ID_NA}}},
    {2, "esp32wroom-4ch-a", 4, {32, 33, 25, 26, ID_NA, ID_NA}, 35, ID_NA, {ID_NA, GPIO_STATE_NA, false, ID_NA, ID_NA, ID_NA, STATUS_LED_TYPE_NONE, {ID_NA, ID_NA, ID_NA}}},
    {3, "devantech-esp32lr42", 4, {33, 25, 26, 27, ID_NA, ID_NA}, ID_NA, ID_NA, {ID_NA, GPIO_STATE_NA, false, ID_NA, ID_NA, ID_NA, STATUS_LED_TYPE_NONE, {ID_NA, ID_NA, ID_NA}}},
    {4, "shelly-pro-1", 1, {0, ID_NA, ID_NA, ID_NA, ID_NA, ID_NA}, ID_NA, ID_NA, {35, LOW, true, 4, 13, 14, STATUS_LED_TYPE_RGB3_HIGHACTIVE_SHIFTREG, {4, 3, 2}}},
    {5, "olimex-esp32-evb", 2, {32, 33, ID_NA, ID_NA, ID_NA, ID_NA}, 36, ID_NA, {ID_NA, GPIO_STATE_NA, false, ID_NA, ID_NA, ID_NA, STATUS_LED_TYPE_NONE, {ID_NA, ID_NA, ID_NA}}},
    {6, "shelly-pro-2", 2, {0, 1, ID_NA, ID_NA, ID_NA, ID_NA}, ID_NA, ID_NA, {35, LOW, true, 4, 13, 14, STATUS_LED_TYPE_RGB3_HIGHACTIVE_SHIFTREG, {4, 3, 2}}},
    {7, "hw-p1-meter", 0, {ID_NA, ID_NA, ID_NA, ID_NA, ID_NA, ID_NA}, 16, ID_NA, {2, HIGH, false, ID_NA, ID_NA, ID_NA, STATUS_LED_TYPE_RGB3_LOWACTIVE, {26, 25, 33}}},
    {8, "esp32s3lilygo-6ch", 6, {0, 1, 2, 3, 4, 5}, 44, 34, {ID_NA, HIGH, true, 6, 7, 5, STATUS_LED_TYPE_RGB3_HIGHACTIVE, {43, 1, 2}}}}; //

#if defined(INVERTER_FRONIUS_SOLARAPI_ENABLED) || defined(INVERTER_SMA_MODBUS_ENABLED)
// inverter productuction info fields
uint32_t inverter_total_period_init = 0;
long inverter_total_value_last = 0; //<! compare reading with previous, validity check

uint32_t energy_produced_period = 0;
uint32_t power_produced_period_avg = 0;
#endif

// #ifdef SENSOR_DS18B20_ENABLED

// this stores settings also to eeprom
settings_struct s;

int hw_template_idx = -1; // cached hw_io copied from hw_template if id > 0
/**
 * @brief Get index in template array based on template id
 *
 * @param id
 * @return int
 */
int get_hw_template_idx(int id)
{
  for (int template_idx = 0; template_idx < HW_TEMPLATE_COUNT; template_idx++)
  {
    if (id == hw_templates[template_idx].id)
    {
      return template_idx;
    }
  }
  Serial.printf("DEBUG get_hw_template_idx for %d returned -1\n", id); // TODO: maybe should return 0/manual in this case
  return -1;
}

int ch_prio_sorted[CHANNEL_COUNT];
//
/**
 * @brief Sort channel indexes to priority order to array ch_prio_sorted
 *
 */
void ch_prio_sort()
{
  // init
  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
    ch_prio_sorted[channel_idx] = -1;

  // pienin, toiseksi pienin, huom.: samaa prioa voi olla useampi
  int least, least_idx;
  bool isthere;
  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
  {
    least = 256;
    for (int j = 0; j < CHANNEL_COUNT; j++) // is j smallest of remaining
    {
      isthere = false;
      for (int k = 0; k < channel_idx; k++)
      {
        if (ch_prio_sorted[k] == j)
        { // already in sorted array
          isthere = true;
          break;
        }
      }
      if (!isthere)
      {
        if (s.ch[j].priority < least)
        {
          least = s.ch[j].priority;
          least_idx = j;
        }
      }
    }
    if (least < 256)
    {
      ch_prio_sorted[channel_idx] = least_idx;
      //    Serial.printf("ch_prio_sorted[%d], least %d, least_idx %d \n", i, least, least_idx);
    }
  }

  Serial.print("Channels in priority order: [");
  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
    Serial.printf("[%d, %d],", ch_prio_sorted[channel_idx], s.ch[ch_prio_sorted[channel_idx]].priority);
  Serial.println("]");
}

// Utility functions, channel attributes based on type
bool is_wifi_relay(uint8_t type)
{
  return (type == CH_TYPE_SHELLY_1GEN || type == CH_TYPE_SHELLY_2GEN || type == CH_TYPE_TASMOTA);
}
bool is_local_relay(uint8_t type)
{
  return (type == CH_TYPE_GPIO_FIXED || type == CH_TYPE_GPIO_USER_DEF || type == CH_TYPE_GPIO_USR_INVERSED);
}

// experimental for response led on/off

byte led_rgb[3];
String wifi_mac_short;

// LED blinking
// https://circuitdigest.com/microcontroller-projects/esp32-timers-and-timer-interrupts
hw_timer_t *led_timer = NULL;
u32_t led_pattern = LED_PATTERN_DARK;
int led_noshow_ticks = 9;
// int led_show_ticks = 1;
int led_tick_count_cyclic = 0;
// [EXTRACTED -> src/hw_io.cpp]
ChannelCounters ch_counters;
// [EXTRACTED -> src/variables.cpp]
Variables vars;

// [EXTRACTED -> src/channel_stats.cpp (orig lines 2927-3277)]

// [EXTRACTED -> src/network_vpn.cpp]
#ifdef LOAD_MGMT_ENABLED
time_t load_manager_overload_last_ts = 0;

// void set_relays(bool grid_protection_delay_used); // defined later

float load_manager_capacity_a = 0; // global

// returns available load in the most loaded phase, use energy_meter_current_latest[], update global
float check_current_load()
{
  int drop_count = 0;
  load_manager_capacity_a = 9999;
  for (int phase_idx = 0; phase_idx < s.load_manager_phase_count; phase_idx++)
  {
    load_manager_capacity_a = min(load_manager_capacity_a, (float)(s.load_manager_current_max - energy_meter_current_latest[phase_idx]));
  }

  // Total power based calculation,  balance period based average
  load_manager_capacity_a = min(load_manager_capacity_a, (float)((s.load_manager_power_max * 1000 - energy_meter_period_power_netin) / s.load_manager_phase_count / WATTS_TO_AMPERES_FACTOR));

  if (load_manager_capacity_a < 0)
  {
    Serial.println("System overload, do something, buy a new fuse...");
    load_manager_overload_last_ts = time(nullptr);
    // Drops all (non-profile) channels if overload
    for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
    {
     if (s.ch[channel_idx].load == 0)  {
          continue; // skip all channels with zero load
      }
      if (ch_is_profile_based(channel_idx) && ch_consuming_profile(s.ch[channel_idx].profile))
      {
        s.ch[channel_idx].wannabe_profile = load_manager_discharge_in_overload ? CH_PROFILE_BATT_DISCHARGE_EXCESS : CH_PROFILE_BATT_CHARGE_0;
        Serial.println("Drop battery charging");
        chstate_transit[channel_idx] = CH_STATE_BYLMGMT;
      }

      else if (s.ch[channel_idx].is_up && s.ch[channel_idx].load > 0)
      {
        s.ch[channel_idx].wannabe_up = false;
        s.ch[channel_idx].wannabe_profile = CH_PROFILE_DOWN;
        chstate_transit[channel_idx] = CH_STATE_BYLMGMT;
        drop_count++;
      }
    }
    if (drop_count > 0)
    {
      Serial.printf("Dropping %d channels\n", drop_count);
    }
    set_relays(false);
  }
  // Serial.println(load_manager_capacity_a);
  return load_manager_capacity_a;
}

#endif

// update variable etc...
// postprocessing after succesfully received measure date

void process_energy_meter_readings()
{
  bool period_changed_since_last_read = ((energy_meter_period_first_read_ts / NETTING_PERIOD_SEC) != (time(nullptr) / NETTING_PERIOD_SEC));
  energy_meter_read_ok_count++; // global
  time_t energy_meter_read_previous_ts = energy_meter_read_succesfully_ts;
  energy_meter_read_succesfully_ts = time(nullptr);
  yield();
  // Serial.printf("HAN readings: energy_meter_power_latest_in %f W, power_out %f W, energy_meter_cumulative_latest_in_vol %f Wh, energy_meter_cumulative_latest_out_vol %f Wh, [%f A, %f A, %f A]", energy_meter_power_latest_in, energy_meter_power_latest_out, energy_meter_cumulative_latest_in_vol, energy_meter_cumulative_latest_out_vol, energy_meter_current_latest[0], energy_meter_current_latest[1], energy_meter_current_latest[2]);

  // first succesfull measurement since boot, record only initial values
  if (energy_meter_read_previous_ts == 0)
  {
    Serial.printf("DEBUG %lld first succesful measurement since boot, record only initial values",(long long) time(nullptr));
    Serial.println(energy_meter_cumulative_latest_in_vol);

    energy_meter_period_first_read_ts = time(nullptr);
    energy_meter_cumulative_periodstart_in = energy_meter_cumulative_latest_in_vol;
    energy_meter_cumulative_periodstart_out = energy_meter_cumulative_latest_out_vol;

    // OR 15.10.2025
    energy_meter_value_previous_in = energy_meter_cumulative_latest_in_vol;
    energy_meter_value_previous_out = energy_meter_cumulative_latest_out_vol;

    return; // skip other processing in the first measurement
  }

  if (period_changed_since_last_read)
  {
    energy_meter_period_first_read_ts = energy_meter_read_previous_ts; // earlier
    energy_meter_cumulative_periodstart_in = energy_meter_value_previous_in;
    energy_meter_cumulative_periodstart_out = energy_meter_value_previous_out;
  }

  yield();

  energy_meter_period_netin = (energy_meter_cumulative_latest_in_vol - energy_meter_cumulative_latest_out_vol - energy_meter_cumulative_periodstart_in + energy_meter_cumulative_periodstart_out);

  // debug anomalies
  if (abs(energy_meter_period_netin) > 100000)
  {
    Serial.printf("DEBUG  %lld: Anomaly in energy_meter_period_netin: latest in, latest out, period start in,  period start out: ", (long long)time(nullptr));
    Serial.print(energy_meter_cumulative_latest_in_vol);
    Serial.print(", ");
    Serial.print(energy_meter_cumulative_latest_out_vol);
    Serial.print(", ");
    Serial.print(energy_meter_cumulative_periodstart_in);
    Serial.print(", ");
    Serial.println(energy_meter_cumulative_periodstart_out);
  }
  energy_meter_period_power_netin = round(energy_meter_period_netin * 3600.0 / ((energy_meter_read_succesfully_ts - energy_meter_period_first_read_ts)));

#ifdef LOAD_MGMT_ENABLED
  if (s.load_manager_active)
  {
    check_current_load();
  }
  if (s.load_manager_power_max > 0 && abs(energy_meter_period_power_netin) > 0.1)
  {
    vars.set(VARIABLE_LOADM_UTILIZED_POWER_PERIOD, (long)round(energy_meter_period_power_netin / s.load_manager_power_max / 10));
  }

#endif
  yield();
  vars.set(VARIABLE_OVERPRODUCTION, (long)(energy_meter_period_netin < 0) ? 1L : 0L);
  vars.set(VARIABLE_SELLING_POWER, (long)round(-energy_meter_period_power_netin));
  vars.set(VARIABLE_SELLING_ENERGY, (long)round(-energy_meter_period_netin));
  vars.set(VARIABLE_SELLING_ENERGY_ESTIMATE, (long)round(-energy_meter_period_netin));
  vars.set(VARIABLE_SELLING_POWER_NOW, (long)round(-energy_meter_power_netin)); // momentary

  energy_meter_value_previous_in = energy_meter_cumulative_latest_in_vol;
  energy_meter_value_previous_out = energy_meter_cumulative_latest_out_vol;
}

// [EXTRACTED -> src/han_p1.cpp (orig lines 4010-4460)]

// [EXTRACTED -> src/modbus_inverters.cpp (orig lines 4462-4853)]

/**
 * @brief Updates global variables based on date, time or time based tariffs
 *
 */
void calculate_time_based_variables()
{
  time_t now_ts = time(nullptr);
  localtime_r(&now_ts, &tm_struct);
  Serial.println("DEBUG start calculate_time_based_variables");
  // Serial.println("Free DRAM: " + String(heap_caps_get_free_size(MALLOC_CAP_8BIT)) + " bytes");

  yield();
  // update globals
  day_start_local = (((int)(time(nullptr) / SECONDS_IN_HOUR)) - tm_struct.tm_hour) * SECONDS_IN_HOUR; // TODO:DST

  vars.set(VARIABLE_MM, (long)(tm_struct.tm_mon + 1));
  vars.set(VARIABLE_MMDD, (long)(tm_struct.tm_mon + 1) * 100 + tm_struct.tm_mday);
  vars.set(VARIABLE_WDAY, (long)(tm_struct.tm_wday + 6) % 7 + 1);

  vars.set(VARIABLE_HH, (long)(tm_struct.tm_hour));
  vars.set(VARIABLE_HHMM, (long)(tm_struct.tm_hour) * 100 + tm_struct.tm_min);
  vars.set(VARIABLE_MINUTES, (long)tm_struct.tm_min);

  if (solar_forecast.last_update() > time(nullptr) - SECONDS_IN_DAY)
  { // we have a solar forecast
    time_t day_end_local = day_start_local + 23 * SECONDS_IN_HOUR;
    // uint16_t day_sum = solar_forecast.sum(day_start_local, day_end_local);
    long period_power_fcst = max((long)0, (long)(solar_forecast.get(time(nullptr)) * s.pv_power / 1000));
    long period_power_fcst_available = max((long)0, (long)(solar_forecast.get(time(nullptr)) * s.pv_power / 1000 - (s.baseload * NETTING_PERIOD_SEC / SECONDS_IN_HOUR)));

    long day_sum_tuned = 0;

    for (time_t period = day_start_local; period <= day_end_local; period += solar_forecast.resolution_sec())
    {
      day_sum_tuned += max((long)0, (long)(solar_forecast.get(period) * s.pv_power / 1000 - s.baseload));
    }

    uint8_t isp_minutes = NETTING_PERIOD_SEC / SECONDS_IN_MINUTE;
    if (period_power_fcst_available < WATT_EPSILON / 10 || day_sum_tuned < WATT_EPSILON)
      vars.set(VARIABLE_SOLAR_MINUTES_TUNED, (long)HOURS_IN_DAY * 60);
    else if (NETTING_PERIOD_SEC == SECONDS_IN_HOUR)
    {
      vars.set(VARIABLE_SOLAR_MINUTES_TUNED, (long)(tm_struct.tm_min * day_sum_tuned / period_power_fcst_available));
    }
    else
    {
      // under construction, to be checked
      vars.set(VARIABLE_SOLAR_MINUTES_TUNED, (long)((tm_struct.tm_min % isp_minutes) * day_sum_tuned / period_power_fcst_available));
    }

    vars.set(VARIABLE_SOLAR_PRODUCTION_ESTIMATE_PERIOD, (long)(tm_struct.tm_min * period_power_fcst / 60));

    if (vars.get_l(VARIABLE_NET_ESTIMATE_SOURCE) == VARIABLE_NET_ESTIMATE_SOURCE_SOLAR_FORECAST)
    {
      time_t period_started_real = max((time_t)processing_started_ts, current_period_start_ts);

#define ALLOCATE_WHOLE_ESTIMATED_PERIOD
#ifndef ALLOCATE_WHOLE_ESTIMATED_PERIOD // will allocate forecatested production for use gradually, more dynamic and more switching
      long baseload_energy_period_sofar = (time(nullptr) - period_started_real) * s.baseload / 3600;
      long production_estimate_sofar = (time(nullptr) - period_started_real) * period_power_fcst / 3600;
      vars.set(VARIABLE_SELLING_ENERGY_ESTIMATE, (long)(production_estimate_sofar - (vars.get_l(VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION, 0) + baseload_energy_period_sofar)));
      vars.set(VARIABLE_OVERPRODUCTION, (long)vars.get_l(VARIABLE_SELLING_ENERGY_ESTIMATE) > 0L ? 1L : 0L);
      Serial.printf("VARIABLE_SELLING_ENERGY_ESTIMATE %ld ; prod %ld , channels %ld , baseload so far %ld  \n", vars.get_l(VARIABLE_SELLING_ENERGY_ESTIMATE), production_estimate_sofar, vars.get_l(VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION), baseload_energy_period_sofar);
#else // allocate all estimated available energy for use from actual start to the end of period, less swtiching
      long estimated_available_energy = max((time_t)0, (current_period_start_ts + NETTING_PERIOD_SEC - period_started_real) * (period_power_fcst - (long)s.baseload) / 3600);
      vars.set(VARIABLE_SELLING_ENERGY_ESTIMATE, estimated_available_energy - (vars.get_l(VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION, 0)));
      vars.set(VARIABLE_OVERPRODUCTION, (long)vars.get_l(VARIABLE_SELLING_ENERGY_ESTIMATE) > 0L ? 1L : 0L);
      //    Serial.printf("VARIABLE_SELLING_ENERGY_ESTIMATE %ld ; available %ld , channels used  %ld  \n", vars.get_l(VARIABLE_SELLING_ENERGY_ESTIMATE), estimated_available_energy, vars.get_l(VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION));
#endif
    };
  }
  yield();
#ifdef TARIFF_VARIABLES_FI
  // päiväsähkö/yösähkö (Finnish day/night tariff)
  bool is_day = (6 < tm_struct.tm_hour && tm_struct.tm_hour < 22);
  bool is_winterday = ((6 < tm_struct.tm_hour && tm_struct.tm_hour < 22) && (tm_struct.tm_mon > 9 || tm_struct.tm_mon < 3) && tm_struct.tm_wday != 0);

  vars.set(VARIABLE_DAYENERGY_FI, (long)(is_day ? 1L : 0L));
  vars.set(VARIABLE_WINTERDAY_FI, (long)(is_winterday ? 1L : 0L));
#endif
}
/**
 * @brief Updates global variables based inverter readings.
 *
 */
void calculate_meter_based_variables()
{
#ifdef METER_SHELLY3EM_ENABLED
  // grid energy meter enabled
  // functionality in read_energy_meter_shelly3em
#endif

#if defined(INVERTER_FRONIUS_SOLARAPI_ENABLED) || defined(INVERTER_SMA_MODBUS_ENABLED)
  // TODO: tsekkaa miksi joskus nousee ylös lyhyeksi aikaa vaikkei pitäisi - johtuu kai siitä että fronius sammuu välillä illalla, laita kuntoon...
  if ((s.production_meter_type == PRODUCTIONM_FRONIUS_SOLAR) || (s.production_meter_type == PRODUCTIONM_SMA_MODBUS_TCP))
  {
    vars.set(VARIABLE_PRODUCTION_POWER, (long)(power_produced_period_avg));
    vars.set(VARIABLE_PRODUCTION_ENERGY, (long)(energy_produced_period));

    if (vars.get_l(VARIABLE_NET_ESTIMATE_SOURCE) == VARIABLE_NET_ESTIMATE_SOURCE_MEAS_PRODUCTION)
    {
      time_t period_started_real = max((time_t)processing_started_ts, current_period_start_ts);
      uint32_t baseload_energy_period_sofar = (time(nullptr) - period_started_real) * s.baseload / 3600;
      vars.set(VARIABLE_SELLING_ENERGY_ESTIMATE, (long)(energy_produced_period - (vars.get_l(VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION, 0) + baseload_energy_period_sofar)));
      vars.set(VARIABLE_OVERPRODUCTION, (long)vars.get_l(VARIABLE_SELLING_ENERGY_ESTIMATE) > 0L ? 1L : 0L);
      Serial.printf("VARIABLE_SELLING_ENERGY_ESTIMATE %ld ; prod %ld , channels %ld , baseload so far %ld  \n", vars.get_l(VARIABLE_SELLING_ENERGY_ESTIMATE), (long)energy_produced_period, vars.get_l(VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION, 0), baseload_energy_period_sofar);
    };
  }
  yield();
#endif
}

/**
 * @brief Utility function to round both positive and negative long values
 *
 * @param lval
 * @param divider
 * @return long
 */
long round_divide(long lval, long divider)
{
  long add_in_round = lval < 0 ? -divider / 2 : divider / 2;
  return (lval + add_in_round) / divider;
}

/**
 * @brief Calculate variables based on forecasts, eg. solar
 *
 */
void calculate_forecast_variables()
{
  long price;
  float sum_pv_fcst_with_price = 0;
  float pv_value_hour;
  float pv_value = 0;
  bool got_future_prices = false;

  long period_solar_rank = -1;
  if (solar_forecast.last_update() > time(nullptr) - SECONDS_IN_DAY)
  { // do we have the location & data
    Serial.println(F("VARIABLE_SOLAR_RANK_FIXED_24"));
    period_solar_rank = (long)solar_forecast.get_period_rank(VARIABLE_SOLAR_RANK_FIXED_24, current_period_start_ts, day_start_local, day_start_local + SECONDS_IN_DAY - SECONDS_IN_PT15M, true);
  }
  if (period_solar_rank == -1)
    vars.set_NA(VARIABLE_SOLAR_RANK_FIXED_24);
  else
    vars.set(VARIABLE_SOLAR_RANK_FIXED_24, period_solar_rank);

  vars.set_NA(VARIABLE_PVFORECAST_SUM24);
  vars.set_NA(VARIABLE_PVFORECAST_VALUE24);
  vars.set_NA(VARIABLE_PVFORECAST_AVGPRICE24);
  yield();

  // FORECAST_TYPE_FI_LOCAL_SOLAR
  //  next 24 h
  time_t current_hour_start_ts = (time(nullptr) / SECONDS_IN_HOUR) * SECONDS_IN_HOUR;
  if (solar_forecast.end() > time(nullptr))
  {
    for (time_t period = current_hour_start_ts; period < current_period_start_ts + SECONDS_IN_DAY; period += SOLAR_FORECAST_RESOLUTION_SEC)
    {
      price = prices->get(period, VARIABLE_LONG_UNKNOWN);
      if (price != VARIABLE_LONG_UNKNOWN)
      {
        sum_pv_fcst_with_price += (float)solar_forecast.get(period);
        pv_value_hour = price / 1000.0 * (float)solar_forecast.get(period);
        //  Serial.printf("period %lu, price %ld, pv_value_hour %f, forecast %f \n", period, price, pv_value_hour, (float)solar_forecast.get(period));
        pv_value += pv_value_hour;
        got_future_prices = true; // we got some price data
                                  //    Serial.printf("solar_forecast.end() %ld", solar_forecast.end());
        //  Serial.printf("j: %ld, price: %ld,  sum_pv_fcst_with_price: %f , pv_value_hour: %f, pv_value: %f\n", period, price, sum_pv_fcst_with_price, pv_value_hour, pv_value);
      }
      yield();
    }

    vars.set(VARIABLE_PVFORECAST_SUM24, (long)(solar_forecast.sum(current_period_start_ts, current_period_start_ts + 23 * SECONDS_IN_HOUR) * s.pv_power / 100) / 1000);

    // TODO: currently not levelized with
    if (got_future_prices && vars.get_l(VARIABLE_PVFORECAST_SUM24) > 1)
    {
      vars.set(VARIABLE_PVFORECAST_VALUE24, (float)(pv_value * (float)s.pv_power / 100000000));
      vars.set(VARIABLE_PVFORECAST_AVGPRICE24, (float)(pv_value / sum_pv_fcst_with_price));
    }
  }

  // FORECAST_TYPE_FI_WIND
  if (wind_forecast.start() != 0)
  {
    Serial.printf("day_start_local %lld \n", (long long)day_start_local);
    Serial.print("Finnish wind tomorrow avg, mWh:");
    Serial.println(wind_forecast.avg(day_start_local + SECONDS_IN_DAY, day_start_local + 47 * SECONDS_IN_HOUR));
    vars.set(VARIABLE_WIND_AVG_DAY1_FI, (long)wind_forecast.avg(day_start_local + SECONDS_IN_DAY, day_start_local + 47 * SECONDS_IN_HOUR));
    vars.set(VARIABLE_WIND_AVG_DAY2_FI, (long)wind_forecast.avg(day_start_local + 2 * SECONDS_IN_DAY, day_start_local + 71 * SECONDS_IN_HOUR));

    int block_start_before_this_idx = (24 + tm_struct_l.tm_hour - FIRST_BLOCK_START_HOUR) % DAY_BLOCK_SIZE_HOURS;
    time_t this_block_starts = (current_period_start_ts - block_start_before_this_idx * SECONDS_IN_HOUR);

    vars.set(VARIABLE_WIND_AVG_DAY1B_FI, (long)wind_forecast.avg(this_block_starts + 24 * SECONDS_IN_HOUR, this_block_starts + (24 + DAY_BLOCK_SIZE_HOURS - 1) * SECONDS_IN_HOUR));
    vars.set(VARIABLE_WIND_AVG_DAY2B_FI, (long)wind_forecast.avg(this_block_starts + 48 * SECONDS_IN_HOUR, this_block_starts + (48 + DAY_BLOCK_SIZE_HOURS - 1) * SECONDS_IN_HOUR));
    yield();
  }
}

/**
 * @brief Calculate price rank variables for current period
 * @details Price ranks tells how good is the price compared to other prices within window of periods \n
if rank is 1 then the price is best within the windows (e.g. from current period to next 9 hours) \n
windows/blocks are defined in variable price_variable_blocks, e.g. next 9 hours and 24 hours.
 *
 */
void calculate_price_rank_variables()
{
  int rank;
  long price_ratio_avg;

  int32_t window_price_avg;
  int32_t price_differs_avg;
  time_t now_infunc = time(nullptr);
  time_t current_period_start_ts = get_netting_period_start_time(time(nullptr));
  time_t current_hour_start_ts = (time(nullptr) / SECONDS_IN_HOUR) * SECONDS_IN_HOUR;
  bool use_prices = (strncmp(s.entsoe_area_code, "#", 1) != 0);
  time_t first_ts_in_window, last_ts_in_window;

  Serial.printf("calculate_price_rank_variables start: %lld, end: %lld, current_period_start_ts: %lld\n", (long long)prices_record_start, (long long)prices->end() + PRICE_RESOLUTION_SEC, (long long)current_period_start_ts);
  if (prices->get(time(nullptr), VARIABLE_LONG_UNKNOWN) == VARIABLE_LONG_UNKNOWN)
  {
    if (use_prices)
    {
      Serial.printf("Cannot get price info for current period current_period_start_ts %lld , prices_expires_ts %lld, now_infunc %lld \n", (long long)current_period_start_ts, (long long)prices_expires_ts, (long long)now_infunc);
      log_msg(MSG_TYPE_ERROR, "Cannot get price info for current period.");
    }
    vars.set_NA(VARIABLE_PRICE);
    vars.set_NA(VARIABLE_PRICERANK_9);
    vars.set_NA(VARIABLE_PRICEAVG_9);
    vars.set_NA(VARIABLE_PRICEDIFF_9);
    vars.set_NA(VARIABLE_PRICERATIO_9);

    vars.set_NA(VARIABLE_PRICERANK_24);
    vars.set_NA(VARIABLE_PRICEAVG_24);
    vars.set_NA(VARIABLE_PRICEDIFF_24);
    vars.set_NA(VARIABLE_PRICERATIO_24);

    vars.set_NA(VARIABLE_PRICERANK_15_9);
    vars.set_NA(VARIABLE_PRICERANK_15_24);

    vars.set_NA(VARIABLE_PRICERANK_FIXED_24);
    vars.set_NA(VARIABLE_PRICERATIO_FIXED_24);

    vars.set_NA(VARIABLE_PRICERANK_FIXED_8);
    vars.set_NA(VARIABLE_PRICERANK_FIXED_8_BLOCKID);

    vars.set_NA(VARIABLE_AVGPRICE24_EXCEEDS_CURRENT);
    yield();

    return;
  }
  else if (prices_expires_ts + SECONDS_IN_HOUR * 1 < time(nullptr))
  {
    Serial.printf("prices_expires_ts: %lld\n", (long long)prices_expires_ts);
    log_msg(MSG_TYPE_ERROR, "Cannot get prices from Entso-E or Elering. Check https://transparency.entsoe.eu/.");
  }

  localtime_r(&current_period_start_ts, &tm_struct_l);

  long price_now_raw = (long)prices->get(time(nullptr));
  vars.set(VARIABLE_PRICE, (long)(price_now_raw + (price_now_raw < 0 ? -50 : 50)) / 100);
  // Serial.printf("\n\n current_period_start_ts: %lu, %04d-%02d-%02d %02d:00, \n", current_period_start_ts, tm_struct_l.tm_year + 1900, tm_struct_l.tm_mon + 1, tm_struct_l.tm_mday, tm_struct_l.tm_hour);
  yield();

  // 9 h sliding
  // time_t last_ts_in_window = min(current_period_start_ts + 8 * prices->resolution_sec(), prices->last_set_period_ts());
  // Serial.printf("\n current_period_start_ts %ld last_ts_in_window %ld, A %ld,  B %ld\n", current_period_start_ts, last_ts_in_window, current_period_start_ts + 8 * prices->resolution_sec(), prices->last_set_period_ts());

  // rank = prices->get_period_rank(current_period_start_ts, last_ts_in_window - 8 * prices->resolution_sec(), last_ts_in_window);
  // Serial.println("VARIABLE_PRICERANK_9 1");
  last_ts_in_window = min(prices->period_start(current_hour_start_ts + 8 * SECONDS_IN_HOUR), prices->last_set_period_ts());
  first_ts_in_window = last_ts_in_window - 8 * SECONDS_IN_HOUR;

  rank = prices->get_period_rank_hour(1, current_period_start_ts, first_ts_in_window, last_ts_in_window);
  vars.set(VARIABLE_PRICERANK_9, (long)rank);
  yield();

  // MTU15M
  last_ts_in_window = min(prices->period_start(current_period_start_ts + 9 * SECONDS_IN_HOUR - 1), prices->last_set_period_ts());
  first_ts_in_window = last_ts_in_window - 9 * SECONDS_IN_HOUR + prices->resolution_sec();
  rank = prices->get_period_rank(VARIABLE_PRICERANK_15_9, current_period_start_ts, first_ts_in_window, last_ts_in_window);
  vars.set(VARIABLE_PRICERANK_15_9, (long)rank);

  // prices->stats(current_period_start_ts, last_ts_in_window - 8 * SECONDS_IN_HOUR, last_ts_in_window, &window_price_avg, &price_differs_avg, &price_ratio_avg);
  prices->stats(current_period_start_ts, first_ts_in_window, last_ts_in_window, &window_price_avg, &price_differs_avg, &price_ratio_avg);
  // Serial.printf("9 h current_period_start_ts  %ld, rank %ld, avg %ld, diff %ld, ratio %ld\n", current_period_start_ts, (long)rank, window_price_avg, price_differs_avg, price_ratio_avg);
  vars.set(VARIABLE_PRICEAVG_9, (long)round_divide(window_price_avg, 100));
  vars.set(VARIABLE_PRICEDIFF_9, (long)round_divide(price_differs_avg, 100));
  vars.set(VARIABLE_PRICERATIO_9, (long)price_ratio_avg);

  // 24 h sliding
  time_t last_hour_ts_in_window = min(current_hour_start_ts + 23 * SECONDS_IN_HOUR, prices->last_hour_ts());
  last_ts_in_window = min(prices->period_start(current_period_start_ts + 24 * SECONDS_IN_HOUR - 1), prices->last_set_period_ts());
  first_ts_in_window = last_ts_in_window - 24 * SECONDS_IN_HOUR + prices->resolution_sec();
  // rank = prices->get_period_rank(current_period_start_ts, last_ts_in_window - 23 * prices->resolution_sec(), last_ts_in_window);
  rank = prices->get_period_rank_hour(VARIABLE_PRICERANK_24, current_period_start_ts, last_hour_ts_in_window - 23 * SECONDS_IN_HOUR, last_hour_ts_in_window);
  vars.set(VARIABLE_PRICERANK_24, (long)rank);

  prices->stats(current_period_start_ts, first_ts_in_window, last_ts_in_window, &window_price_avg, &price_differs_avg, &price_ratio_avg);
  // Serial.printf("New way 24 h rank %ld, avg %ld, diff %ld, ratio %ld\n", (long)rank, window_price_avg, price_differs_avg, price_ratio_avg);

  // MTU15M
  // käykö edellinen last_ts_in_window = min(current_period_start_ts + 24 * SECONDS_IN_HOUR-1, prices->last_set_period_ts());
  rank = prices->get_period_rank(VARIABLE_PRICERANK_15_24, current_period_start_ts, last_ts_in_window - 24 * SECONDS_IN_HOUR + prices->resolution_sec(), last_ts_in_window);

  vars.set(VARIABLE_PRICERANK_15_24, (long)rank);

  vars.set(VARIABLE_PRICEAVG_24, (long)round_divide(window_price_avg, 100));
  vars.set(VARIABLE_PRICEDIFF_24, (long)round_divide(price_differs_avg, 100));
  vars.set(VARIABLE_PRICERATIO_24, (long)price_ratio_avg);
  yield();

  // 24 h fixed nychthemeron

  // 24 h fixed new,
  // first_ts_in_window = current_period_start_ts - tm_struct_l.tm_hour * SECONDS_IN_HOUR;
  first_ts_in_window = long(current_period_start_ts / SECONDS_IN_HOUR) * SECONDS_IN_HOUR - tm_struct_l.tm_hour * SECONDS_IN_HOUR;
  last_ts_in_window = first_ts_in_window + SECONDS_IN_HOUR * 24 - prices->resolution_sec();

  // rank = prices->get_period_rank(current_period_start_ts, last_ts_in_window - 23 * prices->resolution_sec(), last_ts_in_window);
  // Serial.println("VARIABLE_PRICERANK_FIXED_24");
  rank = prices->get_period_rank_hour(3, current_period_start_ts, last_ts_in_window - 23 * SECONDS_IN_HOUR, last_ts_in_window);
  vars.set(VARIABLE_PRICERANK_FIXED_24, (long)rank);
  /*
  #pragma  message("Testing random errors, REMOVE IN PRODUCTION")
    Serial.println("VARIABLE_PRICERANK_FIXED_24 TEST");
      first_ts_in_window = long(1759786200 / SECONDS_IN_HOUR) * SECONDS_IN_HOUR - 0 * SECONDS_IN_HOUR;
    last_ts_in_window = first_ts_in_window + SECONDS_IN_HOUR * 24 - prices->resolution_sec();
    rank = prices->get_period_rank_hour(3, 1759786200, last_ts_in_window - 23 * SECONDS_IN_HOUR, last_ts_in_window);
    Serial.println(rank);
    */

  // Serial.println("VARIABLE_PRICERANK_FIXED_15_24");
  // last_ts_in_window = first_ts_in_window + SECONDS_IN_HOUR * 24 - prices->resolution_sec();
  // first_ts_in_window = last_ts_in_window - 23 * SECONDS_IN_HOUR;
  rank = prices->get_period_rank(VARIABLE_PRICERANK_FIXED_15_24, current_period_start_ts, first_ts_in_window, last_ts_in_window);
  vars.set(VARIABLE_PRICERANK_FIXED_15_24, (long)rank);

  prices->stats(current_period_start_ts, first_ts_in_window, last_ts_in_window, &window_price_avg, &price_differs_avg, &price_ratio_avg);
  Serial.printf("New way 24 h fixed rank %ld, avg %ld, diff %ld, ratio %ld\n", (long)rank, window_price_avg, price_differs_avg, price_ratio_avg);

  vars.set(VARIABLE_PRICERATIO_FIXED_24, (long)price_ratio_avg);
  yield();

  // 8 h blocks
  int block_idx = (int)((HOURS_IN_DAY + tm_struct_l.tm_hour - FIRST_BLOCK_START_HOUR) / DAY_BLOCK_SIZE_HOURS) % (HOURS_IN_DAY / DAY_BLOCK_SIZE_HOURS);
  int block_start_before_this_idx = (HOURS_IN_DAY + tm_struct_l.tm_hour - FIRST_BLOCK_START_HOUR) % DAY_BLOCK_SIZE_HOURS;
  // first_ts_in_window = current_period_start_ts - PRICE_RESOLUTION_SEC * block_start_before_this_idx;
  // last_ts_in_window = first_ts_in_window + 7 * PRICE_RESOLUTION_SEC;
  // rank = prices->get_period_rank(current_period_start_ts, first_ts_in_window, last_ts_in_window);
  first_ts_in_window = current_hour_start_ts - SECONDS_IN_HOUR * block_start_before_this_idx;
  last_ts_in_window = prices->period_start(first_ts_in_window + 8 * SECONDS_IN_HOUR - 1);

  // Serial.println("VARIABLE_PRICERANK_FIXED_8");
  rank = prices->get_period_rank_hour(4, current_period_start_ts, first_ts_in_window, last_ts_in_window);

  // Serial.printf("New way 8 h block rank %ld\n", (long)rank);
  vars.set(VARIABLE_PRICERANK_FIXED_8, (long)rank);
  vars.set(VARIABLE_PRICERANK_FIXED_8_BLOCKID, (long)block_idx + 1);

  // MTU15M
  // Serial.println("VARIABLE_PRICERANK_FIXED_15_8");
  rank = prices->get_period_rank(54, current_period_start_ts, first_ts_in_window, last_ts_in_window);
  vars.set(VARIABLE_PRICERANK_FIXED_15_8, (long)rank);

  // period within current hour
  first_ts_in_window = current_hour_start_ts - SECONDS_IN_HOUR * block_start_before_this_idx;
  rank = prices->get_period_rank(VARIABLE_PRICERANK_15_HOUR, current_period_start_ts, current_hour_start_ts, current_hour_start_ts + 3599);
  vars.set(VARIABLE_PRICERANK_15_HOUR, (long)rank);

  yield();

  if (vars.is_set(VARIABLE_PVFORECAST_AVGPRICE24) && vars.is_set(VARIABLE_PRICE))
    vars.set(VARIABLE_AVGPRICE24_EXCEEDS_CURRENT, (long)vars.get_l(VARIABLE_PVFORECAST_AVGPRICE24) - (vars.get_l(VARIABLE_PRICE)));
  else
    vars.set_NA(VARIABLE_AVGPRICE24_EXCEEDS_CURRENT);
  return;
}
// [EXTRACTED -> src/forecast_prices.cpp (orig lines 5237-6178)]

bool is_force_state_valid(int channel_idx)
{
  // Serial.printf("DEBUGA ch %d force_state_from_ts %ld, time(nullptr) %ld, force_state_until_ts %ld\n", channel_idx, s.ch[channel_idx].force_state_from_ts, time(nullptr), s.ch[channel_idx].force_state_until_ts);
  return ((s.ch[channel_idx].force_state_from_ts <= time(nullptr)) && (time(nullptr) < s.ch[channel_idx].force_state_until_ts));
}
/**
 * @brief Returns active rule of the channel, -1 if no active
 *
 * @param channel_idx
 * @return int
 */
int get_channel_active_rule_idx(int channel_idx)
{
  for (int rule_idx = 0; rule_idx < CHANNEL_RULES_MAX; rule_idx++)
  {
    if (s.ch[channel_idx].rules[rule_idx].rule_active)
      return rule_idx;
  }
  return -1;
}

#if defined(ARDUINO)
#define JSON_DOCUMENT DynamicJsonDocument
#define CREATE_JSON_DOCUMENT(doc) DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX)

#define ADD_JSON_TEXT(parent, node_name, text) parent[node_name] = text
#define ADD_JSON_NUMBER(parent, node_name, number) parent[node_name] = number
#define ADD_JSON_BOOL(parent, node_name, bool_value) parent[node_name] = bool_value

#define ADD_JSON_ARRAY_NUMBER(parent, value) parent.add(value)
#define ADD_JSON_ARRAY_TEXT(parent, value) parent.add(value)
#define ADD_JSON_ARRAY_BOOL(parent, value) parent.add(value)

#define JSON_ARRAY_NODE JsonArray
#define ADD_JSON_ARRAY(parent, node_name, node) parent.createNestedArray(node_name)
#define ADD_JSON_ARRAY_NODE(parent, node) parent.createNestedArray()

#define JSON_CHILD_NODE JsonObject
#define ADD_JSON_CHILD_NODE(parent, node) parent.createNestedObject()

#define JSON_SERIALIZE(doc, output_string) \
  String output_string;                    \
  serializeJson(doc, output_string);
#define JSON_SEND(request, output_string) request->send(200, "application/json", output_string);
#define JSON_FREE_RESOURCES(output_string) ;

#endif

/**
 * @brief Generate application constants for the user interface
 *
 * @param force_create
 * @return true
 * @return false
 */

//   /application
void onWebApplicationGet(AsyncWebServerRequest *request)
{
  if (!request->authenticate(s.http_username, s.http_password))
  {
    return request->requestAuthentication();
  }

  CREATE_JSON_DOCUMENT(doc);

  /*********************/

  /**
    CREATE_JSON_DOCUMENT(doc);
    ADD_JSON_TEXT(doc, "test", "testvalue");
    // list of  objects
    JSON_ARRAY_NODE p0 = ADD_JSON_ARRAY(doc, "p0", p0);
    JSON_CHILD_NODE n0;
    for (int i = 0; i < 2; i++)
    {
        n0 = ADD_JSON_CHILD_NODE(p0, n0);
        ADD_JSON_TEXT(n0, "f1", "f1value");
        ADD_JSON_NUMBER(n0, "f2", 2);
        ADD_JSON_BOOL(n0, "f3", true);
    }

    JSON_ARRAY_NODE p1 = ADD_JSON_ARRAY(doc, "test1", p1);
    JSON_ARRAY_NODE oper;
    for (int i = 0; i < 2; i++)
    {
        oper = ADD_JSON_ARRAY_NODE(p1, oper);
        ADD_JSON_ARRAY_NUMBER(oper, i);
        ADD_JSON_ARRAY_NUMBER(oper, i * 2);
        ADD_JSON_ARRAY_TEXT(oper, "OIoi2");
    }
    */
  /*********************/

  // ADD_JSON_NUMBER(doc, "GPIO_PIN_COUNT", GPIO_PIN_COUNT);

  ADD_JSON_NUMBER(doc, "now_updating", now_updating); // eventual firmware update status
  ADD_JSON_TEXT(doc, "compile_date", compile_date);
  ADD_JSON_TEXT(doc, "HWID", HWID);
  ADD_JSON_TEXT(doc, "VERSION", VERSION);
  ADD_JSON_TEXT(doc, "VERSION_SHORT", VERSION_SHORT);
  ADD_JSON_TEXT(doc, "version_fs", version_fs);

  ADD_JSON_TEXT(doc, "wifi_ip", WiFi.localIP());
  ADD_JSON_TEXT(doc, "wifi_mac", WiFi.macAddress());

  ADD_JSON_NUMBER(doc, "RULE_STATEMENTS_MAX", RULE_STATEMENTS_MAX);
  ADD_JSON_NUMBER(doc, "CHANNEL_COUNT", CHANNEL_COUNT);
  ADD_JSON_NUMBER(doc, "CHANNEL_RULES_MAX", CHANNEL_RULES_MAX);

  // some debug info
  ADD_JSON_NUMBER(doc, "ts", time(nullptr));
  ADD_JSON_NUMBER(doc, "free_heap", ESP.getFreeHeap());
  ADD_JSON_BOOL(doc, "fs_mounted", fs_mounted);

#ifdef INFLUX_REPORT_ENABLED
  ADD_JSON_BOOL(doc, "INFLUX_REPORT_ENABLED", true);
#else
  ADD_JSON_BOOL(doc, "INFLUX_REPORT_ENABLED", false);
#endif

#ifdef REMOTE_ENABLED
  ADD_JSON_BOOL(doc, "REMOTE_ENABLED", true);
#endif

#ifdef MDNS_ENABLED
  ADD_JSON_BOOL(doc, "MDNS_ENABLED", true);
#endif

#ifdef PRICE_ELERING_ENABLED
  ADD_JSON_BOOL(doc, "PRICE_ELERING_ENABLED", true);
#endif

#ifdef MTU15M_ENABLED
  ADD_JSON_BOOL(doc, "MTU15M_ENABLED", true);
#endif

#ifdef DEBUG_MODE_ENABLED
  ADD_JSON_BOOL(doc, "DEBUG_MODE_ENABLED", true);
#else
  ADD_JSON_BOOL(doc, "DEBUG_MODE_ENABLED", false);
#endif

  // JsonArray json_opers = doc.createNestedArray("opers");
  JSON_ARRAY_NODE json_opers = ADD_JSON_ARRAY(doc, "opers", json_opers);
  for (int oper_idx = 0; oper_idx < OPER_COUNT; oper_idx++)
  {
    // JsonArray json_oper = json_opers.createNestedArray();
    JSON_ARRAY_NODE json_oper = ADD_JSON_ARRAY_NODE(json_opers, json_oper);
    // json_oper.add(opers[i].id);
    ADD_JSON_ARRAY_NUMBER(json_oper, opers[oper_idx].id);
    // json_oper.add(opers[i].code);
    ADD_JSON_ARRAY_TEXT(json_oper, opers[oper_idx].code);
    // json_oper.add(opers[i].gt);
    ADD_JSON_ARRAY_BOOL(json_oper, opers[oper_idx].gt);
    // json_oper.add(opers[i].eq);
    ADD_JSON_ARRAY_BOOL(json_oper, opers[oper_idx].eq);
    // json_oper.add(opers[i].reverse);
    ADD_JSON_ARRAY_BOOL(json_oper, opers[oper_idx].reverse);

    // json_oper.add(opers[i].boolean_only);
    ADD_JSON_ARRAY_BOOL(json_oper, opers[oper_idx].boolean_only);

    // json_oper.add(opers[i].has_value);
    ADD_JSON_ARRAY_BOOL(json_oper, opers[oper_idx].has_value);

    ADD_JSON_ARRAY_BOOL(json_oper, opers[oper_idx].multiselect);
  }

  int variable_count = vars.get_variable_count();
  variable_st variable;
  // String output;
  //  JsonArray json_variables = doc.createNestedArray("variables");
  JSON_ARRAY_NODE json_variables = ADD_JSON_ARRAY(doc, "variables", json_variables);
  for (int variable_idx = 0; variable_idx < variable_count; variable_idx++)
  {
    // JsonArray json_variable = json_variables.createNestedArray();
    JSON_ARRAY_NODE json_variable = ADD_JSON_ARRAY_NODE(json_variables, json_variable);
    vars.get_variable_by_idx(variable_idx, &variable);
    // json_variable.add(variable.id);
    ADD_JSON_ARRAY_NUMBER(json_variable, variable.id);
    // json_variable.add(variable.type);
    ADD_JSON_ARRAY_NUMBER(json_variable, variable.type);
    //  json_variable.add(variable.bitmask_config);
    ADD_JSON_ARRAY_NUMBER(json_variable, variable.bitmask_config);
  }

  // JsonArray json_channel_types = doc.createNestedArray("channel_types");
  JSON_ARRAY_NODE json_channel_types = ADD_JSON_ARRAY(doc, "channel_types", json_channel_types);
  for (int channel_type_idx = 0; channel_type_idx < CHANNEL_TYPE_COUNT; channel_type_idx++)
  {
    // JsonObject json_channel_type = json_channel_types.createNestedObject();
    JSON_CHILD_NODE json_channel_type = ADD_JSON_CHILD_NODE(json_channel_types, json_channel_type);
    // json_channel_type["id"] = (int)channel_types[channel_type_idx].id;
    ADD_JSON_NUMBER(json_channel_type, "id", (int)channel_types[channel_type_idx].id);
    // json_channel_type["name"] = channel_types[channel_type_idx].name;

    ADD_JSON_TEXT(json_channel_type, "name", channel_types[channel_type_idx].name);
  }

  // JsonArray json_hs_templates = doc.createNestedArray("hw_templates");

#ifdef REMOTE_ENABLED
  JSON_ARRAY_NODE json_wg_peers = ADD_JSON_ARRAY(doc, "wg_peers", json_wg_peers);
  for (int wg_peer_idx = 0; wg_peer_idx < WG_PEER_COUNT; wg_peer_idx++)
  {
    JSON_CHILD_NODE json_wg_peer = ADD_JSON_CHILD_NODE(json_wg_peers, json_wg_peer);
    ADD_JSON_NUMBER(json_wg_peer, "id", (int)wg_peers[wg_peer_idx].id);
    ADD_JSON_TEXT(json_wg_peer, "name", wg_peers[wg_peer_idx].name);
  }
#endif

  JSON_ARRAY_NODE json_hs_templates = ADD_JSON_ARRAY(doc, "hw_templates", json_hs_templates);
  for (int hw_template_idx = 0; hw_template_idx < HW_TEMPLATE_COUNT; hw_template_idx++)
  {
#ifndef HW_SHIFTREG_ENABLED // skip register templates
    if (hw_templates[hw_template_idx].hw_io.shiftreg_relay_output)
      continue;
#endif
    //  JsonObject json_hs_template = json_hs_templates.createNestedObject();
    JSON_CHILD_NODE json_hs_template = ADD_JSON_CHILD_NODE(json_hs_templates, json_hs_template);

    //  json_hs_template["id"] = (int)hw_templates[hw_template_idx].id;
    ADD_JSON_NUMBER(json_hs_template, "id", (int)hw_templates[hw_template_idx].id);

    //  json_hs_template["name"] = hw_templates[hw_template_idx].name;
    ADD_JSON_TEXT(json_hs_template, "name", hw_templates[hw_template_idx].name);
  }






  JSON_SERIALIZE(doc, output);
  JSON_SEND(request, output);
  JSON_FREE_RESOURCES(output_string);
}

#define HTTP_CHUNKSIZE 1000

void onWebWifisGet(AsyncWebServerRequest *request)
{
  StaticJsonDocument<512> doc;
  String output;
  for (int i = 0; i < WIFI_LIST_COUNT; i++)
  {
    if (strlen(wifis[i].ssid) > 0)
    {
      JsonObject json_wifi = doc.createNestedObject();
      json_wifi["id"] = wifis[i].ssid;
      json_wifi["rssi"] = wifis[i].rssi;
    }
  }
  serializeJson(doc, output);
  request->send(200, "application/json", output);
}

/**
 * @brief Read grid or production info from energy meter/inverter
 *
 */
// see also receive_energy_meter_han_direct which handles incoming messages from HAN P1 port
void read_energy_meter()
{
  bool read_ok;
  energy_meter_last_read_started_ms = millis();
  energy_meter_read_all_count++;

  yield();
  // SHELLY
  if (s.energy_meter_type == ENERGYM_SHELLY3EM || s.energy_meter_type == ENERGYM_SHELLY_GEN2)
  {
#ifdef METER_SHELLY3EM_ENABLED
    read_ok = read_energy_meter_shelly3em();
    if (read_ok)
    {
      process_energy_meter_readings();
    }

#endif
  }
  else if (s.energy_meter_type == ENERGYM_HAN_WIFI)
  {
#ifdef METER_HAN_ENABLED
    read_ok = read_energy_meter_han_wifi();
    if (read_ok)
    {
      if (parse_han_message())
      {
        process_energy_meter_readings();
      }
      else
      {
        Serial.println("read_energy_meter_han_wifi read_ok, but parse_han_message failed");
      }
    }
    else
    {
      Serial.println("read_energy_meter_han_wifi read failed");
    }
#endif
  }
  // NO ENERGY METER DEFINED, function should not be called
  else
  {
    return;
  }
  bool internet_connection_ok = false;
  if (!read_ok)
  {
    if ((energy_meter_read_succesfully_ts + WARNING_AFTER_FAILED_READING_SECS < time(nullptr))) // if specified time since last succesful read before logging/reacting
    {
      if (ping_enabled)
      {
        internet_connection_ok = test_host(IPAddress(8, 8, 8, 8)); // Google DNS, TODO: set address to parameters
      }
      if (internet_connection_ok)
        log_msg(MSG_TYPE_FATAL, "Internet connection ok, but cannot read energy meter. Check the meter.");
      else if ((energy_meter_read_succesfully_ts + RESTART_AFTER_LAST_OK_METER_READ < time(nullptr)) && (energy_meter_read_succesfully_ts > 0))
      { // connected earlier, but now many unsuccesfull reads
        WiFi.disconnect();
        log_msg(MSG_TYPE_FATAL, "Restarting after failed energy meter connections.", true);

        delay(2000);

        ESP.restart();
      }
      else
        log_msg(MSG_TYPE_ERROR, "Failed to read energy meter. Check Wifi, internet connection and the meter.");
    }
  }
  Serial.printf("read_energy_meter %s, took %lu ms, ok %lu, failed %lu\n", read_ok ? "ok" : "failed", millis() - energy_meter_last_read_started_ms, energy_meter_read_ok_count, energy_meter_read_all_count - energy_meter_read_ok_count);
}
//

/**
 * @brief Read  production info from an inverter
 *
 */
void read_production_meter()
{
  bool read_ok = false;
  bool internet_connection_ok = false;
  long int total_energy = 0;
  long int current_power = 0;
  bool period_changed_since_last_read = ((production_meter_read_last_ts / NETTING_PERIOD_SEC) != (time(nullptr) / NETTING_PERIOD_SEC));

  Serial.println("read_production_meter");

  yield();
  if (s.production_meter_type != PRODUCTIONM_FRONIUS_SOLAR && (s.production_meter_type != PRODUCTIONM_SMA_MODBUS_TCP))
  {
    return; // NO ENERGY METER DEFINED, function should not be called
  }

#if defined(INVERTER_FRONIUS_SOLARAPI_ENABLED) || defined(INVERTER_SMA_MODBUS_ENABLED)
  yield();
  if ((s.production_meter_type == PRODUCTIONM_FRONIUS_SOLAR))
  {
    read_ok = read_inverter_fronius_data(total_energy, current_power);
  }

#ifdef INVERTER_SMA_MODBUS_ENABLED
  else if (s.production_meter_type == PRODUCTIONM_SMA_MODBUS_TCP)
  {
    read_ok = read_inverter_sma_data(total_energy, current_power);
  }
#endif

  if (read_ok)
  {
    yield();
    if (period_changed_since_last_read) // new period or earlier reads in this period were unsuccessfull
    {
      if (production_meter_read_last == 0) // first read after boot,  initiate
      {
        production_meter_read_last = total_energy;
      }
      Serial.println(F("read_production_meter period_changed_since_last_read"));
      inverter_total_period_init = production_meter_read_last; // last reading from previous period
    }
    energy_produced_period = total_energy - inverter_total_period_init;
    production_meter_read_last_ts = time(nullptr);
    production_meter_read_last = total_energy;
  }
  else
  { // read was not ok
    Serial.println(F("Cannot read from the inverter."));
    if (period_changed_since_last_read)
    {
      //  inverter_total_period_init = 0;  //TODO: check is the same logic is in em also
      energy_produced_period = 0;
    }
    yield();
    if ((production_meter_read_last_ts + WARNING_AFTER_FAILED_READING_SECS < time(nullptr)))
    {                   // 3 minutes since last succesful read before logging
      if (ping_enabled) // TODO: ping local gw
      {
        internet_connection_ok = test_host(WiFi.gatewayIP()); // test_host(IPAddress(8, 8, 8, 8)); // Google DNS, TODO: set address to parameters
      }
      if (internet_connection_ok)
        log_msg(MSG_TYPE_FATAL, "Wifi connection ok, but cannot read production meter/inverter. Check the meter.");
      else
        log_msg(MSG_TYPE_ERROR, "Failed to read production meter. Check Wifi, internet connection and the meter.");
    }
  }

  long int time_since_recording_period_start = time(nullptr) - recorded_period_start_ts;
  if (time_since_recording_period_start > USE_POWER_TO_ESTIMATE_ENERGY_SECS) // in the beginning of period use current power to estimate energy generated
    power_produced_period_avg = energy_produced_period * 3600 / time_since_recording_period_start;
  else
    power_produced_period_avg = current_power;

  Serial.printf("energy_produced_period: %ld , time_since_recording_period_start: %ld , power_produced_period_avg: %ld , current_power:  %ld\n", energy_produced_period, time_since_recording_period_start, power_produced_period_avg, current_power);
  yield();

#endif
  ;

  yield();
}
//
// [EXTRACTED -> src/channels.cpp (orig lines 6603-7495)]

// [EXTRACTED -> src/ota_elering.cpp (orig lines 7497-8062)]

// [EXTRACTED -> src/config_storage.cpp (orig lines 8064-8835)]

// [EXTRACTED -> src/web_handlers.cpp (orig lines 8837-9466)]
#ifdef RTC_PCF8563_ENABLED
// RTC functionality - work in progress
void setRTC()
{
  DateTime new_time = DateTime(time(nullptr));
  Serial.print(F("Setting RTC from internal time "));
  Serial.println(time(nullptr));
  rtc.adjust(new_time);
  if (rtc.isrunning() == 0)
    rtc.start();

  //  Serial.printf("rtc isrunning partII:%d\n", (int)rtc.isrunning());
}
void getRTC()
{
  // Serial.println(F("getRTC --> update internal clock"));
  DateTime dtrtc = rtc.now(); // get date time from RTC
  if (!dtrtc.isValid())
  {
    Serial.print(F("E127: RTC not valid"));
  }
  else
  {
    time_t newTime = getTimestamp(dtrtc.year(), dtrtc.month(), dtrtc.day(), dtrtc.hour(), dtrtc.minute(), dtrtc.second());
    setInternalTime(newTime);
    Serial.printf("Internal time set from RTC, now: %lu\n", time(nullptr));
  }
}
void on_ntp_time_sync(timeval *tv)
{
  // Serial.printf("Got NTP update %ld\n", tv->tv_sec);
  //  TODO: set RTC if exists
  if (rtc_found)
  {
    todo_in_loop_save_time_to_rtc = true;
  }
  time_corrected_last_ms = millis();
}
#endif

// TODO: check how it works with RTC
/**
 * @brief Set the timezone info etc after wifi connected
 *
 */
// void set_timezone_ntp_settings(bool set_tz, bool set_ntp)
void set_timezone_ntp_settings(bool set_ntp)
{
  // new version, always set tz from a env variable
  //   Set timezone info
  char timezone_info[35];
  if (strcmp("EET", s.timezone) == 0)
    strcpy(timezone_info, timezone_info_eet);
  else // CET default
    strcpy(timezone_info, timezone_info_cet);

  setenv("TZ", timezone_info, 1);
  Serial.printf(PSTR("timezone_info: %s, %s\n"), timezone_info, s.timezone);

  if (!set_ntp)
  {
    tzset();
  }
  else
  {
    configTzTime(timezone_info, ntp_server_1, ntp_server_2, ntp_server_3);
  }

  struct tm timeinfo;
  //
  if (!getLocalTime(&timeinfo, 30000) && (time(nullptr) < ACCEPTED_TIMESTAMP_MINIMUM))
  {
    log_msg(MSG_TYPE_ERROR, "Failed to obtain time");
  }
  else
  {
    Serial.printf(PSTR("Setup waiting for clock time, current ts: %lld\n"), (long long)time(nullptr));
  }
}

/**
 * @brief Reports (acts on) changing wifi states
 *
 * @param event
 */
void wifi_event_handler(WiFiEvent_t event)
{
  switch (event)
  {
  case ARDUINO_EVENT_WIFI_STA_CONNECTED:
    //  Serial.println(F("Connected to WiFi Network"));
    break;
  case ARDUINO_EVENT_WIFI_STA_GOT_IP:
    wifi_sta_connected = true;

    if (server_web_running)
    {
      Serial.println(F("Restarting web service"));
      // restart to ensure clean state
      server_web.end();
      server_web.begin();
    }

    set_timezone_ntp_settings(true);
    // Experimental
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

uint16_t wifi_connect_count = 0;

bool connect_wifi()
{

  uint32_t connect_started;
  wifi_connect_count++;
  wifi_sta_connection_required = strlen(s.wifi_ssid) > 0; // empty SSID -> stay standalone
                                                          /*
                                                            if (wifi_sta_connection_ended_ms == 0)
                                                            {
                                                              wifi_sta_connection_ended_ms = millis();
                                                            }
                                                            */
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
    // Now wifi is up, set wifi relays to default state
    if (wifi_connect_count == 1)
    {
      for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
      {
        if (is_wifi_relay(s.ch[channel_idx].type))
        {
          Serial.printf(PSTR("Reapply wifi relay state %d in init\n"), channel_idx);
          ch_counters.update_times(channel_idx); // added for log init
          apply_relay_state(channel_idx, true);
        }
      }
    }
    return true;
  }

  wifi_sta_connected = false;


  // TODO: check also https://github.com/me-no-dev/ESPAsyncWebServer/blob/master/examples/CaptivePortal/CaptivePortal.ino
  // create ap-mode ssid for config wifi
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
    delay(20000); // cannot create AP, or connect existing wifi , restart
    ESP.restart();
  }
  Serial.println(F("DEBUG connect_wifi ended false"));
  return false;
}

#ifdef CRASH_REPORTING_ENABLED
#include "rom/ets_sys.h"

// This brings in the ESP32 exception handler API from ESP-IDF

//
RTC_NOINIT_ATTR bool rtc_crash_flag = false;
RTC_NOINIT_ATTR uint32_t rtc_crash_pc = 0;
RTC_NOINIT_ATTR uint32_t rtc_crash_reason = 0;

// 🔁 This handler will be used for all registered exceptions
void IRAM_ATTR universal_guru_handler(XtExcFrame *frame)
{
  rtc_crash_flag = true;
  rtc_crash_pc = frame->pc;
  rtc_crash_reason = frame->exccause;

  ets_printf("\n🚨 Guru Meditation Intercepted!\n");
  ets_printf("EXCCAUSE = %d\n", frame->exccause);
  ets_printf("PC       = 0x%08x\n", frame->pc);
  ets_printf("SP       = 0x%08x\n", frame->a1);
  ets_printf("A2       = 0x%08x\n", frame->a2);

  // Log to RTC/NVS/LEDs here if needed

  // Let system continue panic (do not return from this)
  while (true)
    ;
}
// 💡 List of common Guru Meditation causes
const uint8_t guruCauses[] = {
    6,  // IllegalInstruction
    9,  // DivideByZero
    28, // StoreProhibited (write to null/bad addr)
    29, // LoadProhibited (read from null/bad addr)
        // Optionally more like 31, 32 (coprocessor)
};
#endif

//************** S E T U P *****************/

/**
 * @brief Arduino framework function.  Everything starts from here while starting the controller.
 *
 */
SET_LOOP_TASK_STACK_SIZE(12 * 1024); // affect loop initiated tasks, not onreceive (etc interrupt)
// #define ARDUINO_SERIAL_EVENT_TASK_STACK_SIZE (3*1024) // no effect

#ifdef SERIAL_CONSOLE_CONFIG
void read_wifisettings(unsigned long timeoutMillis)
{
  unsigned long startTime = millis();
  String inputLine = "";

  Serial.println("Waiting for serial input...");

  while (millis() - startTime < timeoutMillis)
  {
    if (Serial.available())
    {
      char c = Serial.read();

      // Detect newline or carriage return as end of line
      if (c == '\n' || c == '\r')
      {
        if (inputLine.length() > 0)
        {
          if (strncmp("/WIFI/", inputLine.c_str(), 6) == 0)
          {
            int slash_pos = -1;
            for (int i = 6; i < inputLine.length() - 1; i++)
            {
              if (inputLine.charAt(i) == '/')
              {
                slash_pos = i;
                break;
              }
            }
            if (slash_pos > -1)
            {
              Serial.println("GOTSETTINGS");
              strncpy(s.wifi_ssid, inputLine.substring(6, slash_pos).c_str(), 30);
              strncpy(s.wifi_password, inputLine.substring(slash_pos + 1, inputLine.length() - 1).c_str(), 30);
              snprintf(error_msg_buf, sizeof(error_msg_buf), "Got new wifi settings %d [%s] [%s], restarting...", slash_pos, s.wifi_ssid, s.wifi_password);
              log_msg(MSG_TYPE_ERROR, error_msg_buf, true, false);
              log_msg(MSG_TYPE_ERROR, inputLine.c_str(), true, false);

              writeToEEPROM();
              delay(2000);
              ESP.restart();
            }
          }
        }
      }
      else
      {
        inputLine += c;
      }

      // Reset timeout on new data
      //  startTime = millis();
    }
  }

  Serial.println("Timeout reached. Stopping read.");
}
#endif

void setup()
{
  // esp_sleep_wakeup_cause_t wakeup_reason = esp_sleep_get_wakeup_cause();
  // esp_reset_reason_t reset_reason = esp_reset_reason();

  // if(Serial) //experimental for LilyGo ESP32s,
  Serial.begin(115200);

  // reset variable history if uninitiated
  if (variable_history_guard_value != 12345)
  {
    variable_history_guard_value = 12345;
    memset(variable_history, 0, sizeof(variable_history));
    memset(channel_history_s, 0, sizeof(channel_history_s));
  };

  delay(2000); // wait for console to settle - only needed when debugging

// RTC PCF8563 functionality  -work in progress
#ifdef RTC_PCF8563_ENABLED

  Wire.begin(I2CSDA_GPIO, I2CSCL_GPIO);
  if (!rtc.begin())
  {
    Serial.println(F("Couldn't find RTC!"));
    if (Serial)
      Serial.flush();
  }
  else
  {
    rtc_found = true;
    Serial.println(PSTR("RTC found"));
    if (rtc.lostPower())
    {
      Serial.println("RTC is NOT initialized, let's set the time!");
      // When time needs to be set on a new device, or after a power loss, the
      // following line sets the RTC to the date & time this sketch was compiled
      //  rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
      rtc.adjust(DateTime(ACCEPTED_TIMESTAMP_MINIMUM - 360000));
      //  Serial.print("isrunning after lostPower:");
      //  Serial.println(rtc.isrunning());
    }
    rtc.start();

    if (Serial)
      Serial.flush();
    getRTC(); // Fallback to RTC on startup if we are before 2020-09-13
  }
  sntp_set_time_sync_notification_cb(on_ntp_time_sync); // callback for ntp update, requires esp_sntp.h
#endif                                                  // RTC - Work in Progress

  randomSeed(analogRead(2)); // initiate random generator, 2 works with esp32 and esp32s3

  Serial.printf(PSTR("/VERSION/%s/%s/%s/%s/\n"), CHIP_FAMILY, VERSION_BASE, VERSION, compile_date);

  // String
  wifi_mac_short = WiFi.macAddress();
  for (int i = 14; i > 0; i -= 3)
  {
    wifi_mac_short.remove(i, 1);
  }
  Serial.printf(PSTR("Device mac address: %s\n"), WiFi.macAddress().c_str());

  // Experimental
  grid_protection_delay_interval = random(0, grid_protection_delay_max / PROCESS_INTERVAL_SECS) * PROCESS_INTERVAL_SECS;
  Serial.printf(PSTR("Grid protection delay after interval change %d seconds.\n"), grid_protection_delay_interval);

  // mount filesystem
  if (!FILESYSTEM.begin(false))
  {
    delay(5000);
    if (!FILESYSTEM.begin(false))
    {
      Serial.println(F("Failed to initialize filesystem library,."));
      log_msg(MSG_TYPE_FATAL, "Cannot use corrupted filesystem! Update the system!");
      // delay(5000);
      //  ESP.restart();
    }
  }
  else
  {
    fs_mounted = true;
    Serial.println(F("Filesystem initialized"));
  }

#ifdef CRASH_REPORTING_ENABLED
  if (rtc_crash_flag)
  {
    sprintf(error_msg_buf, PSTR("Crashed before previous boot, cause: %lu, PC: 0x%08X\n"), rtc_crash_reason, (unsigned int)rtc_crash_pc);
    log_msg(MSG_TYPE_ERROR, error_msg_buf, true, false);
    Serial.printf("Crashed before previous boot, cause: %lu, PC: 0x%08X\n", rtc_crash_reason, (unsigned int)rtc_crash_pc);
    rtc_crash_flag = false;
  }
  Serial.println("Registering handler for Guru Meditation causes...");
  for (int i = 0; i < sizeof(guruCauses); i++)
  {
    xt_set_exception_handler(guruCauses[i], universal_guru_handler);
  }
#endif

  // if (wakeup_reason == ESP_SLEEP_WAKEUP_TIMER)
  //   log_msg(MSG_TYPE_INFO, "Wakeup caused by timer", true);

  log_msg(MSG_TYPE_INFO, "Initializing the system.", true);

#ifdef SENSOR_DS18B20_ENABLED
  sensors.begin();
  delay(1000); // let the sensors settle
  // get a count of devices on the wire
  sensor_count = min(sensors.getDeviceCount(), (uint8_t)MAX_DS18B20_SENSORS);
  Serial.printf(PSTR("sensor_count:%d\n"), sensor_count);
#endif

  // Serial0.println(PSTR("Serial0"));

  // Check if filesystem update is needed
  Serial.println(F("Checking filesystem version"));

  todo_in_loop_update_firmware_partition = fs_mounted ? !(check_filesystem_version()) : true;

  readFromEEPROM();

#ifdef SERIAL_CONSOLE_CONFIG
  Serial.printf(PSTR("/WIFI/%s/%s/\n"), s.wifi_ssid, s.wifi_password);
  Serial.println("ENTERWIFI"); // for browser app
  read_wifisettings(2000);

#endif

  // tweak for Lilygo esp32s3 6ch rev 1.1
  if (s.hw_template_id == 8)
  {
    pinMode(4, OUTPUT);
    digitalWrite(4, LOW);
  }

// test led functinality, currently only LilyGo T6
#ifdef TEST_LEDS_RGB_INIT
  int ledgpio;
  if (hw_templates[hw_template_idx].hw_io.status_led_type == STATUS_LED_TYPE_RGB3_HIGHACTIVE)
  {
    for (int rgb_idx = 0; rgb_idx < 3; rgb_idx++)
    {
      ledgpio = hw_templates[hw_template_idx].hw_io.status_led_ids[rgb_idx];
      Serial.printf("Led %d, gpio %d\n", rgb_idx, ledgpio);
      pinMode(ledgpio, OUTPUT);
      digitalWrite(ledgpio, HIGH);
      delay(2000);
      digitalWrite(ledgpio, LOW);
      delay(1000);
    }
  }
#endif

#ifdef METER_HAN_DIRECT_ENABLED
#define HAN_P1_SERIAL_SIZE_RX 1024 // Big enough for HAN P1 message

  int8_t uart_tx_gpio_unused = hw_templates[hw_template_idx].uart_tx_gpio_unused;
  if (!GPIO_IS_VALID_OUTPUT_GPIO(uart_tx_gpio_unused))
    uart_tx_gpio_unused = -1;
  if (s.energy_meter_type == ENERGYM_HAN_DIRECT && GPIO_IS_VALID_GPIO(s.energy_meter_gpio))
  {
    Serial.printf("Initializing HAN P1 Serial for HAN P1 read. GPIO: %d\n", (int)s.energy_meter_gpio);

    // uart_set_rx_full_threshold();
    // HAN_P1_SERIAL.setRxFIFOFull();//default 120
    HAN_P1_SERIAL.setRxBufferSize(HAN_P1_SERIAL_SIZE_RX);
    HAN_P1_SERIAL.begin(115200, SERIAL_8N1, s.energy_meter_gpio, uart_tx_gpio_unused); // Hardware Serial of ESP32, was -1 now 34
    HAN_P1_SERIAL.flush();
// HAN_P1_SERIAL.onReceive(receive_energy_meter_han_direct, false); // sets a RX callback function for Serial 2
// New version adopted 14.5.2025
#ifdef HAN_READ_IN_LOOP
    HAN_P1_SERIAL.onReceive(receive_energy_meter_han_triggered, false); // sets a RX callback function for Serial 2
#else
    HAN_P1_SERIAL.onReceive(receive_energy_meter_han_direct_2, false); // sets a RX callback function for Serial 2
#endif
  }
#endif
  Serial.printf("Arduino Stack was set to %d bytes.\n", getArduinoLoopTaskStackSize());

#ifdef RESET_BUTTON_ENABLED
  if (GPIO_IS_VALID_GPIO(hw_templates[hw_template_idx].hw_io.reset_button_gpio))
  {
    pinMode(hw_templates[hw_template_idx].hw_io.reset_button_gpio, hw_templates[hw_template_idx].hw_io.reset_button_normal_state == HIGH ? INPUT_PULLUP : INPUT_PULLDOWN);
    reset_button_push_started_ms = 0;
    // check when change in gpio state - could be polling in the loop/iotasks instead
    attachInterrupt(hw_templates[hw_template_idx].hw_io.reset_button_gpio, check_reset_button, CHANGE);
    Serial.printf("DEBUG: Activating reset button interrupt for gpio %d\n", hw_templates[hw_template_idx].hw_io.reset_button_gpio);
  }
#endif

  io_tasks();

  if (s.check_value != EEPROM_CHECK_VALUE) // setup not initiated
  {
    Serial.printf(PSTR("Memory structure changed. Resetting settings. Current check value %d, new %d\n "), s.check_value, (int)EEPROM_CHECK_VALUE);
    reset_config(); // assume check value -1 on first run after eeprom init
    config_resetted = true;
    read_shadow_settings(); // try to get save settings from shadow settings file
  }
  else
    Serial.printf(PSTR("Current check value %d match with firmware check value.\n "), s.check_value);

#ifdef HW_SHIFTREG_ENABLED
  // shift register setup
  if (hw_template_idx != -1)
  {
    io_tasks();
    // Set all the pins of 74HC595 as OUTPUT
    if (hw_templates[hw_template_idx].hw_io.shiftreg_relay_output)
    {
      Serial.printf("Setting shift register rclk: %d, ser: %d, srclk: %d\n", hw_templates[hw_template_idx].hw_io.rclk_gpio, hw_templates[hw_template_idx].hw_io.ser_gpio, hw_templates[hw_template_idx].hw_io.srclk_gpio);
      pinMode(hw_templates[hw_template_idx].hw_io.rclk_gpio, OUTPUT);
      pinMode(hw_templates[hw_template_idx].hw_io.ser_gpio, OUTPUT);
      pinMode(hw_templates[hw_template_idx].hw_io.srclk_gpio, OUTPUT);
      register_out = 0; // all down
      //   Serial.printf("register_out %d\n", (int)register_out);
      updateShiftRegister();
    }
  }
#endif

  // Channel init with state DOWN/failsafe
  Serial.println(F("Setting relays default/failsafe."));
  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
  {
    if (s.ch[channel_idx].type == CH_TYPE_GPIO_FIXED) // deprecate CH_TYPE_GPIO_FIXED type
      s.ch[channel_idx].type = CH_TYPE_GPIO_USER_DEF;

    //  set channels to default states before calculated values
    if (ch_is_profile_based(channel_idx))
    {
      Serial.printf("DEBUG ch %d set wannabe_profile default profile %d\n", channel_idx, s.ch[channel_idx].default_profile);
      s.ch[channel_idx].wannabe_profile = s.ch[channel_idx].default_profile;
      s.ch[channel_idx].profile = s.ch[channel_idx].default_profile;
    }
    else
    {
      Serial.printf("DEBUG ch %d default state %s\n", channel_idx, s.ch[channel_idx].default_state ? "up" : "down");

      s.ch[channel_idx].wannabe_up = s.ch[channel_idx].default_state;
      s.ch[channel_idx].wannabe_profile = s.ch[channel_idx].wannabe_up ? CH_PROFILE_UP : CH_PROFILE_DOWN;

      s.ch[channel_idx].is_up = s.ch[channel_idx].default_state;
      s.ch[channel_idx].profile = s.ch[channel_idx].is_up ? CH_PROFILE_UP : CH_PROFILE_DOWN;
    }

    chstate_transit[channel_idx] = CH_STATE_BYDEFAULT;

    apply_relay_state(channel_idx, true);
    relay_state_reapply_required[channel_idx] = false;
  }

  Serial.printf("hw_template_idx %d\n", hw_template_idx);
  // TODO: handle shiftreg leds, refactor  bitWrite/digitalWrite to one function call for changing relay state (and leds)
  if (hw_templates[hw_template_idx].hw_io.status_led_type != STATUS_LED_TYPE_NONE && hw_templates[hw_template_idx].hw_io.status_led_type < STATUS_LED_TYPE_RGB3_HIGHACTIVE_SHIFTREG)
  {
    for (int rgb_idx = 0; rgb_idx < 3; rgb_idx++)
    {
      if (hw_templates[hw_template_idx].hw_io.status_led_ids[rgb_idx] != ID_NA)
      {
        if (GPIO_IS_VALID_OUTPUT_GPIO(hw_templates[hw_template_idx].hw_io.status_led_ids[rgb_idx]))
        {
          pinMode(hw_templates[hw_template_idx].hw_io.status_led_ids[rgb_idx], OUTPUT);
          digitalWrite(hw_templates[hw_template_idx].hw_io.status_led_ids[rgb_idx], LOW);
        }
        else
          Serial.printf("Invalid led gpio %d. \n", hw_templates[hw_template_idx].hw_io.status_led_ids[rgb_idx]);
      }
    }
    // setup() led
    set_led(255, 0, 0, 30, LED_PATTERN_SHORT_LONG_SHORT);
    led_timer = timerBegin(1000000);
    timerAttachInterrupt(led_timer, &on_led_timer);
    timerAlarm(led_timer, LED_TIMER_INTERVAL_US, true, 0);
  }

  Serial.println("Starting wifi");
  scan_and_store_wifis(true, false); // testing this in the beginning
  connect_wifi();
  /*
  #ifdef RTC_DS3231_ENABLED
    Serial.println(F("Starting RTC!"));
    Wire.begin(I2CSDA_GPIO, I2CSCL_GPIO);
    if (!rtc.begin())
    {
      Serial.println(F("Couldn't find RTC!"));
      Serial.flush();
    }
    else
    {
      rtc_found = true;
      Serial.println(F("RTC found"));
      Serial.flush();
      settimeofday_cb(ntp_time_is_set); // register callback if time was sent
      if (time(nullptr) < ACCEPTED_TIMESTAMP_MINIMUM)
        getRTC(); // Fallback to RTC on startup if we are before 2020-09-13
    }
  #endif
  */

  io_tasks(); // starting leds

#ifdef REMOTE_ENABLED
  // define before web server startup
  Serial.print("wg_handshake(true):");
  Serial.println(wg_handshake(true));
#endif

#ifdef OTA_UPDATE_ENABLED
  //  update form
  server_web.on("/update", HTTP_GET, [](AsyncWebServerRequest *request)
                { onWebUpdateGet(request); });

  //
  server_web.on("/update", HTTP_POST, [](AsyncWebServerRequest *request)
                { onWebUpdatePost(request); });

  server_web.on(
      "/releases", HTTP_GET, [](AsyncWebServerRequest *request)
      { request->send(200,"application/json",update_releases.c_str()); 
        todo_in_loop_get_releases= true; });

  server_web.on(
      "/doUpdate", HTTP_POST,
      [](AsyncWebServerRequest *request) {},
      [](AsyncWebServerRequest *request, const String &filename, size_t index, uint8_t *data,
         size_t len, bool final)
      { handleFirmwareUpdate(request, filename, index, data, len, final); });
#endif

  server_web.on("/status", HTTP_GET, onWebStatusGet);
  server_web.on("/variable-history", HTTP_GET, onWebVariableHistoryGet);
  server_web.on("/channel-history", HTTP_GET, onWebChannelHistoryGet);

  server_web.on("/prices", HTTP_GET, onWebPricesGet);
  server_web.on("/series", HTTP_GET, onWebSeriesGet);

  server_web.on("/application", HTTP_GET, onWebApplicationGet);

  server_web.on("/settings", HTTP_GET, onWebSettingsGet);
  server_web.on("/wifis", HTTP_GET, onWebWifisGet);

  /*
  #ifdef MODBUS_ENABLED
    server_web.on("/modbusdump", HTTP_GET, onDumpModbus);
  #endif
  */

#ifdef HANP1_PROXY_ENABLED
  server_web.on("/api/v1/telegram", HTTP_GET, [](AsyncWebServerRequest *request) { // TODO: control what appens if now writing
    han_read_busy = true;                                                          // skip writing from ISR to the buffer
    request->send(200, "text/plain", han_message_buffer);
    han_read_busy = false;

  });
#endif

  server_web.on(
      "/settings", HTTP_POST,
      [](AsyncWebServerRequest *request) {},
      [](AsyncWebServerRequest *request, const String &filename, size_t index, uint8_t *data,
         size_t len, bool final) {},
      onWebSettingsPost);

  server_web.addHandler(ActionsPostHandler); // for url "/actions"

  // full json file, multi part upload
  server_web.on(
      "/settings-restore",
      HTTP_POST,
      [](AsyncWebServerRequest *request) {},
      [](AsyncWebServerRequest *request, const String &filename, size_t index, uint8_t *data,
         size_t len, bool final) {},
      onWebUploadConfigPost);

  // server_web.on("/", HTTP_GET, onWebUIGet);
  server_web.on("/", HTTP_GET, [](AsyncWebServerRequest *request)
                { 
                  if (!request->authenticate(s.http_username, s.http_password))
    return request->requestAuthentication(); 
    if (!first_loop_ended && WiFi.getMode() == WIFI_STA )  {
      request->send(200, "text/html", PSTR("<!DOCTYPE html><html><head><meta http-equiv=\"refresh\" content=\"10\"></head><body><p>&#127774; Arska is waking up... just a moment!</p></body></html>"));
    }
    else {
      request->send(FILESYSTEM, "/ui3.html", "text/html");    
    } });

  // Testing update form from filesystem
  // server_web.serveStatic("/update.html", FILESYSTEM, "/update.html").setCacheControl("max-age=84600, public");

  server_web.on(
      "/update.schedule", HTTP_POST,
      [](AsyncWebServerRequest *request) {},
      [](AsyncWebServerRequest *request, const String &filename, size_t index, uint8_t *data,
         size_t len, bool final) {},
      onScheduleUpdatePost);

  server_web.serveStatic("/js/", FILESYSTEM, "/js/").setCacheControl("max-age=84600, public");
  server_web.serveStatic("/css/", FILESYSTEM, "/css/").setCacheControl("max-age=84600, public");
  // TODO: check authentication for files in /cache
  server_web.serveStatic("/data/", FILESYSTEM, "/data/").setCacheControl("max-age=84600, public");
  server_web.serveStatic("/data/log.txt", FILESYSTEM, "/data/log.txt").setCacheControl("max-age=10");

  server_web.serveStatic("/cache/", FILESYSTEM, "/cache/");

  server_web.on("/favicon.ico", HTTP_GET, [](AsyncWebServerRequest *request)
                { request->header("Cache-Control: max-age=86400, public"); request->send(FILESYSTEM, F("/data/favicon.ico"), F("image/x-icon")); });
  server_web.on("/favicon-32x32.png", HTTP_GET, [](AsyncWebServerRequest *request)
                { request->header("Cache-Control: max-age=86400, public"); request->send(FILESYSTEM, F("/data/favicon-32x32.png"), F("image/png")); });
  server_web.on("/favicon-16x16.png", HTTP_GET, [](AsyncWebServerRequest *request)
                {  request->header("Cache-Control: max-age=86400, public"); request->send(FILESYSTEM, F("/data/favicon-16x16.png"), F("image/png")); });

  // templates
  server_web.on(template_filename, HTTP_GET, [](AsyncWebServerRequest *request)
                { request->send(FILESYSTEM, template_filename, "text/json"); });
  //

  // TODO: remove function notfound
  server_web.onNotFound([](AsyncWebServerRequest *request)
                        { request->send(404, "text/plain", "Not found"); });

  // TODO: remove force create
  // generate_ui_constants(true); // generate ui constant json if needed
  server_web.begin();
  server_web_running = true;

  if (wifi_sta_connected)
  {
    Serial.printf("\nArska dashboard url: http://%s/ in WiFi: %s\n", WiFi.localIP().toString().c_str(), WiFi.SSID().c_str());
#ifdef SERIAL_CONSOLE_CONFIG
    Serial.printf(PSTR("/WIFISTATUS/%s/%s/\n\n"), WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
#endif
  }
  else
  {
    Serial.printf("\nArska dashboard url: http://%s/ in Arska private WiFi: %s\n", WiFi.softAPIP().toString().c_str(), WiFi.softAPSSID().c_str());
#ifdef SERIAL_CONSOLE_CONFIG
    Serial.printf(PSTR("/WIFISTATUS/%s/%s/\n\n"), WiFi.softAPSSID().c_str(), WiFi.softAPIP().toString().c_str());
#endif
  }
  Serial.printf(PSTR("Web admin: [%s], password: [%s]\n\n"), s.http_username, s.http_password);
  Serial.println(F("setup() ended."));

#ifdef LOOP_WATCHDOG_ENABLED
  // watchdog loop
  xTaskCreatePinnedToCore(loop_watchdog, "loop_watchdog", 1000, NULL, 0, NULL, 1); //  0 - wifi,ble, 1 - user
#endif
} // end of setup()

//************** L O O P *****************/
/**
 * @brief Arduino framwork function. This function is executed repeatedly after setup().  Make calls to scheduled functions
 *
 */
void loop()
{
#ifdef LOOP_WATCHDOG_ENABLED
  last_loop_started = esp_timer_get_time(); // store start time for a watchdog process
#endif

  bool period_changed = false;

  bool got_forecast_ok = false;
  bool got_price_ok = false;
  bool got_data_from_cache = false;

  io_tasks();
  if (millis() < 1000 * CONSOLE_SETTINGS_EDITABLE_SECS)
  { // after startup process potential wifi settings from console
    process_settings_serial();
  }

  if (todo_in_loop_write_to_eeprom)
  {
    todo_in_loop_write_to_eeprom = false;
    writeToEEPROM();
  }

  if (todo_in_loop_restart)
  {
    led_set_color_rgb(0, 0, 0);
    WiFi.disconnect();
    log_msg(MSG_TYPE_FATAL, "Restarting due to user activity (settings/cmd).", true);
    writeToEEPROM();
    delay(2000);
    ESP.restart();
  }

  if (cooling_down_state) // the cpu is cooling down,  keep calm and wait
    delay(10000);

  if (todo_in_loop_scan_wifis)
  {
    todo_in_loop_scan_wifis = false;
    scan_and_store_wifis(false, true);
  }

#ifdef OTA_DOWNLOAD_ENABLED
  if (todo_in_loop_get_releases)
  {
    todo_in_loop_get_releases = false;
    get_releases();
  }
#endif

// started from admin UI
#ifdef SENSOR_DS18B20_ENABLED
  if (todo_in_loop_scan_sensors)
  {
    todo_in_loop_scan_sensors = false;
    if (scan_sensors())
      writeToEEPROM();
  }
#endif

#ifdef OTA_UPDATE_ENABLED
  // Note:  was earlier after time setup
  if (todo_in_loop_update_firmware_partition)
  {
    todo_in_loop_update_firmware_partition = false;
    Serial.printf(PSTR("Partition update VERSION_BASE: %s, version_fs_base: %s, update_release_selected: %s\n"), VERSION_BASE, version_fs_base.c_str(), update_release_selected.c_str());
    // experimental, we should check the phase or have two different todo_in variables
    // TODO: check that there is no upload in process at the same time (especially filesystem)
    if (!update_release_selected.equals(VERSION_BASE) && update_release_selected.length() > 0) // update firmware if requested and needed
    {
      Serial.println(F("Starting firmware update."));
      update_firmware_partition(U_FLASH);
    }
    else
    {
      Serial.println(F("Starting filesystem update."));
      update_firmware_partition(U_PART); // update fs if needed
      check_filesystem_version();        // update variables to see if  version is updated
    }
  }
#endif

  if (!wifi_sta_connected && wifi_sta_connection_required && (millis() - wifi_connect_tried_last_ms > WIFI_FAILED_RECONNECT_INTERVAL_SEC * 1000))
  {
    Serial.println(PSTR("Trying to reconnect wifi"));
    connect_wifi();
  }

  if (!wifi_sta_connected && wifi_sta_connection_required && ((millis() - wifi_sta_connection_ended_ms) > (WIFI_FAILED_RESTART_RECONNECT_INTERVAL_SEC * 1000)))
  {
    WiFi.disconnect();
    log_msg(MSG_TYPE_FATAL, "Restarting due to missing wifi connection.", true);
    delay(2000);
    ESP.restart();
  }

  if (todo_in_loop_read_han_message)
  {
    todo_in_loop_read_han_message = false;
    receive_energy_meter_han_direct_2();
  }
  else if (s.energy_meter_type == ENERGYM_HAN_DIRECT && millis() - last_han_buffer_cleanup > 3000000)
  {
    while (HAN_P1_SERIAL.available()) // empty the UART buffer, could prevent passive irq
    {
      HAN_P1_SERIAL.read();
    }
    last_han_buffer_cleanup = millis();
    Serial.println("HAN Buffer cleanup");
  }

  if (time(nullptr) < ACCEPTED_TIMESTAMP_MINIMUM)
  {
    delay(1000);
    return;
    //  <<--******* no other operations allowed before the clock is set
  }
  else if (processing_started_ts == 0) // we have clock set, run once
  {
    // There was a extra waiting here (for ntp time settle ?), removed because most probably not needed

    // reset variable history if not from the same period,
    if ((time(nullptr) / SECONDS_IN_PT15M) != (last_state_update_rtcmem / SECONDS_IN_PT15M))
    {
      memset(variable_history, 0, sizeof(variable_history));
      memset(channel_history_s, 0, sizeof(channel_history_s));
    };

    processing_started_ts = time(nullptr);
    calculate_time_based_variables(); // no external info needed for these

    if (config_resetted)
      log_msg(MSG_TYPE_WARN, "Version upgrade caused configuration reset. Started processing.", true);
    else if (wifi_sta_connected)
      log_msg(MSG_TYPE_INFO, "Started processing.", true);
    else if (wifi_sta_connection_required)
      log_msg(MSG_TYPE_WARN, "Started processing in configuration only mode.", true);
    else if (!wifi_sta_connected)
      log_msg(MSG_TYPE_INFO, "Started processing in standalone mode.", true);

    bool give_wifi_relay_warning = false;
    for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
    {
      if (is_wifi_relay(s.ch[channel_idx].type) && !wifi_sta_connected && !wifi_sta_connection_required)
        give_wifi_relay_warning = true;
    }
    if (give_wifi_relay_warning)
      log_msg(MSG_TYPE_WARN, "Wifi relays cannot be switched in standalone mode.", true);

    set_timezone_ntp_settings(false); // need to set tz

    ch_counters.init();
    next_query_price_data_ts = time(nullptr);
    next_query_fcst_data_ts = time(nullptr);
    recorded_period_start_ts = processing_started_ts;
    current_period_start_ts = get_netting_period_start_time(processing_started_ts);
    period_changed = true;

#ifdef BATTERY_ENABLED
    next_read_channels_stats_ts = time(nullptr);
    Serial.print("next_read_channels_stats_ts:");
    Serial.println(next_read_channels_stats_ts);
#endif

    Serial.println("DEBUG: processing initiated.");
    yield();
  }

  // Below business logic actions that require mcu clock in time -->

  // process measurements
  if (todo_in_loop_parse_han_message)
  {
    todo_in_loop_parse_han_message = false;
    // do not process old telegrams
    //  Serial.printf("Processing telegram, age %lu ms\n", millis() - han_telegram_received_ms);
    if ((millis() - han_telegram_received_ms < 5000) && parse_han_message())
    {
      process_energy_meter_readings(); //
    }
  }
  // experimental , save internal time to rtc

  if (todo_in_loop_save_time_to_rtc)
  {
#ifdef RTC_PCF8563_ENABLED
    Serial.println("todo_in_loop_save_time_to_rtc starting setRTC");
    setRTC();
#endif
    todo_in_loop_save_time_to_rtc = false;
  }

  // reapply current relay states (if relay parameters are changed)
  if (todo_in_loop_reapply_relay_states)
  {
    Serial.println("queue task todo_in_loop_reapply_relay_states");

    todo_in_loop_reapply_relay_states = false;
    for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
    {
      if (relay_state_reapply_required[channel_idx])
      {
        Serial.printf("Reapply relay %d\n", channel_idx);
        apply_relay_state(channel_idx, true);
      }
    }
  }

  // recalculate channel states and set relays, if forced from dashboard
  if (todo_in_loop_set_relays)
  {
    Serial.println("queue task todo_in_loop_set_relays");
    todo_in_loop_set_relays = false;
    calculate_channel_states();
    set_relays(false);
  }

  if ((next_query_price_data_ts <= time(nullptr)) && (prices_expires_ts <= time(nullptr)) && wifi_sta_connected)
  {
    io_tasks(STATE_PROCESSING);
    got_price_ok = false;

    if (strncmp(s.entsoe_area_code, "#", 1) != 0) // if no area code, not price query
    {
#ifdef NVS_CACHE_ENABLED
      got_data_from_cache = prices_in->read_from_cache(time(nullptr));
      if (got_data_from_cache)
      {
        Serial.printf(PSTR("Got from prices from cache, expires %lld \n"), (long long)prices_in->expires());
        prices_expires_ts = prices_in->expires();
        got_price_ok = true;
      }
#endif
      if (!got_price_ok)
      {
        got_price_ok = get_price_data_entsoe();
      }

#ifdef PRICE_ELERING_ENABLED
      char backup_country_code[3];
      delay(DELAY_AFTER_EXTERNAL_DATA_UPDATE_MS);
      if (!got_price_ok && get_backup_country_code(s.entsoe_area_code, backup_country_code))
      {
        got_price_ok = get_price_data_elering(backup_country_code);
        if (got_price_ok)
        {
          log_msg(MSG_TYPE_INFO, "Got price data from secondary source Elering (EE,FI,LV,LT).");
        }
      }
#endif

      delay(DELAY_AFTER_EXTERNAL_DATA_UPDATE_MS);
    }
    io_tasks(STATE_PROCESSING);
    // todo_in_loop_update_price_rank_variables = got_price_ok;
    if (got_price_ok)
    {
      // When new price info succesfully received, swap pointers prices_in <-> prices
      swap_price_timeseries();

#ifdef NVS_CACHE_ENABLED
      if (!got_data_from_cache && got_price_ok)
      {
        prices->save_to_cache(prices_expires_ts);
      }
#endif
      todo_calculate_ranks_period_variables = true;

#ifdef INFLUX_REPORT_ENABLED
      if (!got_data_from_cache & got_price_ok)
      {
        update_prices_to_influx();
      }
#endif
    }
    next_query_price_data_ts = (got_price_ok ? (max(prices_expires_ts, time(nullptr)) + 900 + random(0, 900)) : (time(nullptr) + 600 + random(0, 60))); // random, to prevent query peak
    Serial.printf("next_query_price_data_ts: %lld %s\n", (long long)next_query_price_data_ts, got_price_ok ? "ok" : "failed");
  }

  if (next_query_fcst_data_ts <= time(nullptr) && wifi_sta_connected) // got solar & wind fcsts
  {
    io_tasks(STATE_PROCESSING);
    if ((s.solar_forecast_source == SOLAR_FORECAST_TYPE_FMI) && (strlen(s.forecast_loc) > 1))
    {
      got_forecast_ok = get_renewable_forecast(FORECAST_TYPE_FI_LOCAL_SOLAR, &solar_forecast);
    }
    else if (s.solar_forecast_source == SOLAR_FORECAST_TYPE_OPENMETEO)
    {
      got_forecast_ok = get_solar_forecast_openmeteo(&solar_forecast);
      if (!got_forecast_ok)
      {
        log_msg(MSG_TYPE_WARN, "Failed to get solar forecast data from Open Meteo.");
      }
    }

    delay(DELAY_AFTER_EXTERNAL_DATA_UPDATE_MS);
    if (strlen(s.forecast_loc) > 1)
    {
      get_renewable_forecast(FORECAST_TYPE_FI_WIND, &wind_forecast);
    }
    delay(DELAY_AFTER_EXTERNAL_DATA_UPDATE_MS);
    // WiP: got_forecast_ok = get_renewable_forecast_fmi();

    todo_calculate_ranks_period_variables = true;
    next_query_fcst_data_ts = time(nullptr) + (got_forecast_ok ? (3 * SECONDS_IN_HOUR + random(0, 200)) : 600 + random(0, 100));
  }

// new period coming, record last minute, launch only once in period end, EXPERIMENTAL
#define ESTIMATED_LOOP_PROCESSING_TIME_A_SEC 10
  // estimated time for (optional) meter polling + variable processing
  if (get_netting_period_start_time(time(nullptr)) < get_netting_period_start_time(time(nullptr) + ESTIMATED_LOOP_PROCESSING_TIME_A_SEC) && (millis() - energy_meter_last_read_started_ms > (ESTIMATED_LOOP_PROCESSING_TIME_A_SEC * 1000)) && next_process_ts < time(nullptr) + ESTIMATED_LOOP_PROCESSING_TIME_A_SEC) // second last cond could be removed?
  {
    Serial.printf("\nForcing processing before period change %lld\n", (long long)time(nullptr));
    next_energy_meter_read_ts = time(nullptr);
    next_process_ts = time(nullptr);
  }

  // new period
  if (previous_period_start_ts != get_netting_period_start_time(time(nullptr)))
  {
    period_changed = true;
    next_energy_meter_read_ts = time(nullptr);
    next_process_ts = time(nullptr); // process now if new period

    // update period info
    current_period_start_ts = get_netting_period_start_time(time(nullptr));
    recorded_period_start_ts = current_period_start_ts;

    // rotates history array and sets selected variables to the history array
    vars.rotate_period();
    calculate_time_based_variables();
    calculate_price_rank_variables();
    calculate_forecast_variables();
    Serial.printf("\nPeriod changed %lld -> %lld, grid protection delay %d secs\n", (long long)previous_period_start_ts, (long long)current_period_start_ts, grid_protection_delay_interval);
  }

#ifdef BATTERY_ENABLED
  if (next_read_channels_stats_ts < time(nullptr))
  {
    read_channels_stats();
  }
#endif

#ifdef INFLUX_REPORT_ENABLED
  if (todo_in_loop_influx_write && wifi_sta_connected) // TODO: maybe we could combine this with buffer update
  {
    todo_in_loop_influx_write = false;
    write_buffer_to_influx();
  }
#endif

  // Todo tasks (time must be set) -->
  if (todo_calculate_ranks_period_variables) // set after price query
  {
    io_tasks(STATE_PROCESSING);
    todo_calculate_ranks_period_variables = false;
    calculate_price_rank_variables();
    delay(1000);
    calculate_forecast_variables();
  }
  // <-- Todo tasks (time must be set) -

  // Scheduled tasks -->
  // Meter polling could be shorter than normal processing frequency
#define ESTIMATED_METER_READ_TIME_MAX_SEC (CONNECT_TIMEOUT_INTERNAL + 1)
  if (next_energy_meter_read_ts <= time(nullptr) && wifi_sta_connected)
  {
    if (s.energy_meter_type == ENERGYM_SHELLY3EM || s.energy_meter_type == ENERGYM_SHELLY_GEN2 || s.energy_meter_type == ENERGYM_HAN_WIFI)
    {
      io_tasks(STATE_PROCESSING);
      read_energy_meter();
      next_energy_meter_read_ts = max((time_t)(next_energy_meter_read_ts + s.energy_meter_pollingfreq), time(nullptr) + (s.energy_meter_pollingfreq - ESTIMATED_METER_READ_TIME_MAX_SEC)); // max is just in case to allow skipping reading, if reading takes too long
    }
  }

  // TODO: all sensor /meter reads could be here?, do we need different frequencies?
  if (next_process_ts <= time(nullptr)) // time to process
  {
    if (s.production_meter_type != PRODUCTIONM_NONE && wifi_sta_connected)
    {
      io_tasks(STATE_PROCESSING);
      read_production_meter();
    }

#ifdef SENSOR_DS18B20_ENABLED
    read_ds18b20_sensors();
#endif
    calculate_time_based_variables();                                                                                      // call here for minute level changes
    calculate_meter_based_variables();                                                                                     // TODO: if period change we could set write influx buffer after this?
    next_process_ts = max((time_t)(next_process_ts + PROCESS_INTERVAL_SECS), time(nullptr) + (PROCESS_INTERVAL_SECS / 2)); // max is just in case to allow skipping processing, if processing takes too long
    calculate_channel_states();
    set_relays(true); // grid protection delay active
  }

  // finalize period change
  if (period_changed)
  {
    last_state_update_rtcmem = time(nullptr);
    Serial.printf("Finishing period_changed previous_period_start_ts %lld, current_period_start_ts %lld \n", (long long)previous_period_start_ts, (long long)current_period_start_ts);
#ifdef INFLUX_REPORT_ENABLED
    if (previous_period_start_ts != 0)
    {
      // add values from the last period to the influx buffer and schedule writing to the influx db
      // we still must have old period variable values set
      add_period_variables_to_influx_buffer(previous_period_start_ts);

      ch_counters.new_log_period(previous_period_start_ts);
      todo_in_loop_influx_write = true;
    }
#endif

    previous_period_start_ts = current_period_start_ts;
    Serial.printf("Finishing period_changed B previous_period_start_ts %lld, current_period_start_ts %lld \n", (long long)previous_period_start_ts, (long long)current_period_start_ts);

    period_changed = false;
  }
  // <-- Scheduled tasks

#ifdef REMOTE_ENABLED
  if (millis() - last_wg_handshake > (WG_HANDSHAKE_INTERVAL_SEC * 1000))
  {
    wg_handshake(false);
  }
#endif

  // Tasks that should be run
#ifdef INVERTER_SMA_MODBUS_ENABLED
  mb.task(); // process modbus event queue
#endif
  yield();
  delay(50); // short break
  io_tasks(STATE_NONE);
  first_loop_ended = true;
}
