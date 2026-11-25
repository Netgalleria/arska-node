// --- RELEVANT DEFINES & INCLUDES ---
/*
(C) Netgalleria Oy, Olli Rinne, 2021-2026

Resource files (see data subfolder):
- arska-ui.js - web UI Javascript routines
- ui3.html
- js/arska-ui.js - main javascript code template //TODO:separate variable(constant) and code
- js/jquery-3.6.0.min.js - jquery library
- data/version.txt - file system version info
- data/templates.json - rule template definitions
DEVEL BRANCH


 build options defined in platform.ini
#define ESP32 //if ESP32 platform
#define CHANNEL_COUNT 5 //number of channels, GPIO+virtual
#define CHANNEL_RULES_MAX 4 //max rules/rules per channel
#define ONEWIRE_DATA_GPIO 13
#define INFLUX_REPORT_ENABLED
#define SENSOR_DS18B20_ENABLED // DS18B20 funtionality
#define RTC_DS3231_ENABLED //debrecated, real time clock functionality
#define RTC_PCF8563_ENABLED
*/

// Features enabled
#define CRASH_REPORTING_ENABLED

#define MTU15M_ENABLED // Handle prices in 15 min intervals

#define METER_SHELLY3EM_ENABLED           //!< Shelly 3EM functionality enabled
#define INVERTER_FRONIUS_SOLARAPI_ENABLED // can read Fronius inverter solarapi
#define MODBUS_ENABLED
#define INVERTER_SMA_MODBUS_ENABLED // can read SMA inverter Modbus TCP, disable in battery version
#define METER_HAN_ENABLED
#define METER_HAN_DIRECT_ENABLED
#define HANP1_PROXY_ENABLED // allow http access to the latest han p1 message
#define LOAD_MGMT_ENABLED
// #define LOAD_MGMT_DISCHARGE_IN_OVERLOAD // replace with s.load_manager_discharge_in_overload when stable
bool load_manager_discharge_in_overload = false;
#define PING_ENABLED          // for testing if internet connection etc ok
#define PRICE_ELERING_ENABLED // price query from Elering
#define OTA_UPDATE_ENABLED    // OTA general
#define DEBUG_FILE_ENABLED
// #define COOLINGEXPR_ENABLED // Experimental device cooling
#define DEBUG_MODE_ENABLED
#define NVS_CACHE_ENABLED    // TimeSeries cache
#define RESET_BUTTON_ENABLED // HomeWizard & Shelly hardware

#ifdef NVS_CACHE_ENABLED
#include "nvs_flash.h"
#include "nvs.h"
#endif

#define FILESYSTEM_LITTLEFS

#ifdef FILESYSTEM_LITTLEFS
#include <LittleFS.h>
#define FILESYSTEM LittleFS
#define fs_filename "littlefs.bin"
#else
#include "SPIFFS.h"
#define FILESYSTEM SPIFFS
#define fs_filename "spiffs.bin"
#endif

#include <Arduino.h>
#include <math.h> //round
#include <EEPROM.h>

#include "WebAuthentication.h"

#include "version.h"

const char compile_date[] = __DATE__ " " __TIME__;
char version_fs[45];
String version_fs_base;     //= "";
uint8_t now_updating = 255; // could be included in /application query and outputted to /update page

char ca_cert_buffer[3000];
#include <WiFi.h>
#include <AsyncTCP.h>
#include <HTTPClient.h>

#include <ESPAsyncWebServer.h>

#include <time.h>
#include <WiFiClient.h>

#define DYNAMIC_JSON_DOCUMENT_SIZE 4096
#include "AsyncJson.h" //https://github.com/me-no-dev/ESPAsyncWebServer#json-body-handling-with-arduinojson
#include <ArduinoJson.h>
// 1024 default in non 5

#ifdef PING_ENABLED
#include <ESP32Ping.h>
#endif

#ifdef RTC_PCF8563_ENABLED
#include "RTClib.h"
#include "esp_sntp.h" //required by on_ntp_time_sync
#define PCF8563_SLAVE_ADDRESS (0x51)
RTC_PCF8563 rtc;
#endif

/*
#ifdef RTC_DS3231_ENABLED
#include <RTClib.h>
#include <coredecls.h>
// #include <ESP32Time.h>
#endif
*/

// experimental battery charging/discharging
#define BATTERY_ENABLED
#define EXTENDED_FILE_DEBUG_ENABLED // Modbus logs to  "/data/log.txt"

#ifdef BATTERY_ENABLED
#define CH_PROFILE_DOWN 0
#define CH_PROFILE_UP 1
// battery control profiles, ids 100-119 reserved for charging profiles, 121-140 for discharge
#define CH_PROFILE_BATT_STEP 5
#define CH_PROFILE_BATT_CHARGE_100 100
#define CH_PROFILE_BATT_CHARGE_75 105
#define CH_PROFILE_BATT_CHARGE_50 110
#define CH_PROFILE_BATT_CHARGE_25 115
#define CH_PROFILE_BATT_CHARGE_0 120
#define CH_PROFILE_BATT_DISCHARGE_25 125
#define CH_PROFILE_BATT_DISCHARGE_50 130
#define CH_PROFILE_BATT_DISCHARGE_75 135
#define CH_PROFILE_BATT_DISCHARGE_100 140
#define CH_PROFILE_BATT_NO_CTRL 141
#define CH_PROFILE_BATT_CHARGE_EXCESS 142    // Charge 0-100%
#define CH_PROFILE_BATT_DISCHARGE_EXCESS 143 // Discharge 0-100%

#endif

// experimental remote connection
#define REMOTE_ENABLED_NOT
#define MDNS_ENABLED_NOT

#define SERIAL_CONSOLE_CONFIG_WIP // WiP

#ifdef REMOTE_ENABLED
#pragma message("REMOTE_ENABLED")

#define MAX_WG_KEY_LENGTH 45
#define MAX_WG_HOST_LENGTH 20

#define REMOTE_STATUS_OK 0
#define REMOTE_STATUS_UNDEFINED 1
#define REMOTE_STATUS_INVALID_PARAMS 2
#define REMOTE_STATUS_EXPIRED 3
#define REMOTE_STATUS_NOT_INITIATED 4
#define REMOTE_STATUS_TEST_FAILED 5
#define REMOTE_STATUS_NO_INTERNET 6

uint8_t wg_status = REMOTE_STATUS_UNDEFINED;

#endif

#ifdef MDNS_ENABLED
#include <mdns.h>
#define MAX_MDNS_ID_LENGTH 11
#endif

#ifdef COOLINGEXPR_ENABLED
#include "driver/adc.h"
#endif

#ifdef SENSOR_DS18B20_ENABLED
#include <OneWire.h>
#include <DallasTemperature.h> // tätä ei ehkä välttämättä tarvita, jos käyttäisi onewire.h:n rutineeja
#endif

#ifdef MODBUS_ENABLED
#include <ModbusIP_ESP8266.h>
#endif

#ifdef INFLUX_REPORT_ENABLED
#include <InfluxDbClient.h>
#endif

#ifdef OTA_DOWNLOAD_ENABLED
#include <HTTPUpdate.h> //
#endif

#include <Update.h>
#include "esp_idf_version.h"

#define EEPROM_CHECK_VALUE 10114 //!< increment this is data structure changes
#define eepromaddr 0
#define MAX_DS18B20_SENSORS 3         //!< max number of sensors
#define SENSOR_VALUE_EXPIRE_TIME 1200 //!< if new value cannot read in this time (seconds), sensor value is set to 0
// experimental,move this to correct place, get from parameters/hw templates
#define DELAY_AFTER_EXTERNAL_DATA_UPDATE_MS 2000 // delay after longer queries (price, energy forecast) to keep more responsive in the init
#define WATTS_TO_AMPERES_FACTOR 230.0
#define TARIFF_VARIABLES_FI // add Finnish tariffs (yösähkö,kausisähkö) to variables

#define SECONDS_IN_PT60M 3600
#define SECONDS_IN_PT15M 900

#define MAX_PRICE_HOURS 48

#ifdef MTU15M_ENABLED
#define PERIODS_IN_HOUR 4
#define DAY_BLOCK_SIZE_PERIODS (4 * 8)
#define NETTING_PERIOD_SEC 900
#define PRICE_RESOLUTION_SEC 900
#define MAX_PRICE_PERIODS 196 //!< number of price period in the memory array, 192+4 (extra hour for fi )
#define TIMESERIES_ELEMENT_MAX 196
#else
#define PERIODS_IN_HOUR 1
#define DAY_BLOCK_SIZE_PERIODS (8)
#define NETTING_PERIOD_SEC (s.netting_period_sec)
#define PRICE_RESOLUTION_SEC 3600
#define MAX_PRICE_PERIODS 48 //!< number of price period in the memory array
#define TIMESERIES_ELEMENT_MAX 72
#endif

#define SOLAR_FORECAST_RESOLUTION_SEC 3600

#define SOLAR_FORECAST_TYPE_NONE 0
#define SOLAR_FORECAST_TYPE_FMI 1
// #define SOLAR_FORECAST_TYPE_FORECASTSOLAR 2
#define SOLAR_FORECAST_TYPE_OPENMETEO 3

#define SECONDS_IN_DAY 86400
#define SECONDS_IN_HOUR 3600
#define SECONDS_IN_MINUTE 60
#define HOURS_IN_DAY 24

#define FIRST_BLOCK_START_HOUR 23
#define DAY_BLOCK_SIZE_HOURS 8 //!< a day is divided into 3 blocks of 8 hours, starting from local hour 23

#define PV_FORECAST_HOURS 24 //!< solar forecast consist of this many hours

// --- CLASS DECLARATION ---
typedef int32_t T; // timeSeries data type
/**
 * @brief time series support class proving cached store, statistics etc.
 *
 */
#define STORAGE_NAMESPACE "cache"
class timeSeries
{
public:
  timeSeries(uint8_t id, time_t start, int n, uint16_t resolution_sec, T init_value);
  void fill_gaps();
  time_t expires() { return store.expires; }
  bool save_to_cache(time_t expires);
  bool read_from_cache(time_t expires);
  void clear_store(bool reset_cache);
  void set(time_t ts, T new_value);
  void set_by_pos(int store_idx, T new_value);
  int n() { return store.n; };
  uint16_t resolution_sec() { return store.resolution_sec; };
  time_t start() { return store.start; };
  time_t end() { return store.start + (int)store.resolution_sec * (store.n - 1); };
  time_t period_start(time_t ts) { return ((int)ts / store.resolution_sec) * store.resolution_sec; };
  time_t last_hour_ts() { return ((store.start + store.max_value_idx * store.resolution_sec) / SECONDS_IN_HOUR) * SECONDS_IN_HOUR; };

  time_t first_set_period_ts() { return store.start + store.min_value_idx * store.resolution_sec; };
  time_t last_set_period_ts();
  time_t last_update() { return store.last_update_ts; };
  T get(time_t ts);
  T get_by_pos(int store_idx);
  T get(time_t ts, T default_value);
  T avg(time_t start_ts, time_t end_ts_incl);
  void stats(time_t ts, time_t start_ts, time_t end_ts_incl, T *avg_, T *differs_avg, long *ratio_avg);
  int32_t sum(time_t start_ts, time_t end_ts_incl);
  int32_t sum();
  void debug_print(time_t start_ts, time_t end_ts_incl, bool rows);
  void debug_print(bool rows);
  void set_store_start(time_t new_start);
  // new experimental version of time series ranking
  int get_period_rank(const int id, time_t period_ts, time_t start_ts, time_t end_ts_incl, bool);
  int get_period_rank_hour(const int id, time_t period_ts, time_t start_ts, time_t end_ts_incl, bool);
  void apply_pricemodifier(bool debug);

private:
  uint8_t id_;
  T init_value_; // use this, not one in the store
  struct
  {
    time_t start;
    int n;
    uint16_t resolution_sec;
    // T init_value;
    T arr[TIMESERIES_ELEMENT_MAX];
    time_t expires;
    int min_value_idx;
    int max_value_idx;
    time_t last_update_ts;
  } store;

  int get_idx(time_t ts);
}; // Time series
// ****** Function declarations
bool is_chunksize_line(String line);

// --- CLASS IMPLEMENTATION ---
timeSeries::timeSeries(uint8_t id, time_t start, int n, uint16_t resolution_sec, T init_value)
{
  id_ = id;
  init_value_ = init_value;
  store.start = start;
  store.n = n;
  store.resolution_sec = resolution_sec;
  // store.init_value = init_value;
  clear_store(false);
}
void timeSeries::fill_gaps()
{
  // Fill potentially missing points with revious data point value
  T last_defined_value = VARIABLE_LONG_UNKNOWN;
  Serial.printf(PSTR("DEBUG timeSeries::fill_gaps starting\n"));

  for (int store_idx = 0; store_idx < store.n; store_idx++)
  {
    if (store.arr[store_idx] == VARIABLE_LONG_UNKNOWN && last_defined_value > VARIABLE_LONG_UNKNOWN)
    {
      //   Serial.printf(PSTR("DEBUG timeSeries::fill_gaps %d -> %d\n"), i, last_defined_value);
      store.arr[store_idx] = last_defined_value;
    }
    else
    {
      last_defined_value = store.arr[store_idx];
    }
  }
}

// T operator [](int i) const    {return registers[i];}
void timeSeries::clear_store(bool reset_cache)
{
  store.min_value_idx = store.n;
  store.max_value_idx = -1;

  Serial.println(store.n);
  for (int store_idx = 0; store_idx < store.n; store_idx++)
  {
    store.arr[store_idx] = init_value_;
  }
  store.last_update_ts = 0;
  if (reset_cache)
  {
    save_to_cache(0);
  }
};
/**
 * @brief Save timeseries to cache (non-volatile memory)
 *
 * @param expires Expiry timestamp of the data
 * @return true
 * @return false
 */
bool timeSeries::save_to_cache(time_t expires) // save to nvs,true if successfull
{
  store.expires = expires;
  nvs_handle_t my_handle;
  esp_err_t err;
  char key[6];
  sprintf(key, "TS%du", (int)id_);

  // Open
  err = nvs_open(STORAGE_NAMESPACE, NVS_READWRITE, &my_handle);
  if (err != ESP_OK)
    return false;

  // Write blob
  err = nvs_set_blob(my_handle, key, &this->store, sizeof(store));
  if (err != ESP_OK)
    return false;

  // Commit
  err = nvs_commit(my_handle);
  if (err != ESP_OK)
    return false;
  // Close

  nvs_close(my_handle);
  Serial.printf("save_to_cache, wrote time series %d, %d - %d,  expiration %lu, size %lu\n", (int)id_, start(), end(), expires, sizeof(store));
  //  if (id_==0) Serial.printf("save_to_cache, got time series %d, expiration %lu,  store.min_value_idx %d, store.max_value_idx %d\n", (int)id_, store.expires, store.min_value_idx, store.max_value_idx);

  return true;
}

/**
 * @brief  read from cache, true if succesfull and not expired
 *
 * @param expires expiry timestamp, expired data is not valid
 * @return true if found and not expired
 * @return false
 */
bool timeSeries::read_from_cache(time_t expire_not_before) //  https://github.com/espressif/esp-idf/blob/b4268c874a4cf8fcf7c0c4153cffb76ad2ddda4e/examples/storage/nvs_rw_blob/main/nvs_blob_example_main.c
{
  nvs_handle_t my_handle;
  char key[6];
  sprintf(key, "TS%du", (int)id_);
  esp_err_t err;
  // Open
  err = nvs_open(STORAGE_NAMESPACE, NVS_READWRITE, &my_handle);
  if (err != ESP_OK)
    return false;

  // Read run time blob
  size_t required_size = 0; // value will default to 0, if not set yet in NVS
  // obtain required memory space to store blob being read from NVS
  err = nvs_get_blob(my_handle, key, NULL, &required_size);
  if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND)
    return false;
  if (required_size != sizeof(store))
  {
    printf("Not matching store data!\n");
    return false;
  }
  else
  {
    err = nvs_get_blob(my_handle, key, &store, &required_size);
    if (err != ESP_OK)
    {
      return false;
    }
  }
  // Close
  nvs_close(my_handle);
  Serial.printf("read_from_cache, read time series %d, %d - %d,  expiration %lu, size: %lu\n", (int)id_, start(), end(), store.expires, required_size);
  return (store.expires > expire_not_before); // check expiration
};

void timeSeries::set(time_t ts, T new_value)
{
  int store_idx = get_idx(ts);
  if (store_idx == -1)
    return;

  store.arr[store_idx] = new_value;
  store.min_value_idx = min(store.min_value_idx, store_idx);
  store.max_value_idx = max(store.max_value_idx, store_idx);

  store.last_update_ts = time(nullptr);
};

void timeSeries::set_by_pos(int store_idx, T new_value)
{
  store.arr[store_idx] = new_value;
  store.min_value_idx = min(store.min_value_idx, store_idx);
  store.max_value_idx = max(store.max_value_idx, store_idx);
  store.last_update_ts = time(nullptr);
};
int timeSeries::get_idx(time_t ts)
{
  int index_candidate = (ts - store.start) / store.resolution_sec;

  if (index_candidate < 0 || index_candidate >= store.n)
  {
    if (abs(index_candidate) > store.n * 10)
    { // something wrong
      Serial.printf("***Invalid timeSeries (%d) index %d, ts %lu, start_ %lu\n", (int)id_, index_candidate, ts, store.start);
    }
    // Serial.printf("DEBUG -1 --- get_idx (%d),ts %ld, store.start %ld, index_candidate %d \n", (int)id_, ts, store.start, index_candidate);

    return -1;
  }
  else
  {
    //    Serial.printf("DEBUG get_idx (%d),ts %ld, store.start %ld, index_candidate %d \n", (int)id_, ts, store.start, index_candidate);
    return index_candidate;
  }
};
time_t timeSeries::last_set_period_ts()
{
  return store.start + store.max_value_idx * store.resolution_sec;
};

T timeSeries::get(time_t ts = time(nullptr))
{
  int store_idx = get_idx(ts);
  if (store_idx == -1)
    return init_value_;
  else
    return store.arr[store_idx];
}
T timeSeries::get_by_pos(int store_idx)
{
  if (store_idx < 0 || store_idx >= store.n)
    return init_value_;
  else
    return store.arr[store_idx];
}

T timeSeries::get(time_t ts, T default_value)
{
  int store_idx = get_idx(ts);
  if (store_idx == -1)
    return default_value;
  else
    return store.arr[store_idx];
}

T timeSeries::avg(time_t start_ts, time_t end_ts_incl)
{
  return sum(start_ts, end_ts_incl) / ((end_ts_incl - start_ts) / store.resolution_sec + 1);
}

void timeSeries::stats(time_t ts, time_t start_ts, time_t end_ts_incl, T *avg_, T *differs_avg, long *ratio_avg)
{
  yield();
  Serial.printf("stats ts %ld, start_ts %ld, end_ts_incl %ld, 15-mins %ld \n", ts, start_ts, end_ts_incl, (get_netting_period_start_time(end_ts_incl) - get_netting_period_start_time(start_ts)) / 900 + 1);
  *avg_ = avg(start_ts, end_ts_incl);
  *differs_avg = get(ts) - *avg_;
  T suma = sum(start_ts, end_ts_incl);
  int64_t ratio_avg_calc;
  if (abs(suma) > 0)
  {
    //  *ratio_avg = ((end_ts_incl - start_ts) / resolution_sec() + 1) * (int64_t)(get(ts) * 1000) / suma;
    ratio_avg_calc = ((end_ts_incl - start_ts) / resolution_sec() + 1) * (int64_t)(get(ts) * 1000) / suma; // avoid memory overflow with int64_t in the calculation
    *ratio_avg = ratio_avg_calc;
  }
  else
    *ratio_avg = VARIABLE_LONG_UNKNOWN;
}

int32_t timeSeries::sum(time_t start_ts, time_t end_ts_incl)
{ // TODO: check DST change nights
  int32_t cum_sum = 0;
  int start_idx = max(0, get_idx(start_ts));            // filter out  -1 idx
  int end_idx = min(get_idx(end_ts_incl), store.n - 1); // max index store.n -1
  if (start_idx <= end_idx)
  {
    for (int store_idx = start_idx; store_idx <= end_idx; store_idx++)
      cum_sum += store.arr[store_idx];
  }
  return cum_sum;
}

int32_t timeSeries::sum()
{
  return sum(store.start, store.start + (store.n - 1) * store.resolution_sec);
}

void timeSeries::debug_print(time_t start_ts, time_t end_ts_incl, bool print_rows = true)
{
  Serial.printf("Debug print store.start %lu -> %lu, store.resolution_sec %d, store.n: %d ,idx: %d - %d , init_value %d\n", start_ts, end_ts_incl, store.resolution_sec, (end_ts_incl - start_ts) / store.resolution_sec + 1, store.min_value_idx, store.max_value_idx, init_value_);

  yield();
  if (print_rows)
  {
    for (int store_idx = 0; store_idx < store.n; store_idx++)
    {
      Serial.printf("%d, %lu  ", store_idx, store.start + store_idx * store.resolution_sec);
      Serial.println(store.arr[store_idx]);
    }
  }
  Serial.print("Cumulative sum:");
  Serial.println(sum(start_ts, end_ts_incl));
  Serial.print("Avg:");
  Serial.println(avg(start_ts, end_ts_incl));
}

void timeSeries::debug_print(bool rows = true)
{
  debug_print(store.start, store.start + (store.n - 1) * store.resolution_sec, rows);
}

// Set time series start time saving existing values when in new series
void timeSeries::set_store_start(time_t new_start)
{
  int index_delta = (int)((store.start - new_start) / store.resolution_sec);
  // Serial.printf("DEBUG set_store_start  %lu -> %lu, index_delta %d\n", store.start, new_start, index_delta);
  if (index_delta == 0)
    return;

  store.start = new_start;
  yield();

  if (abs(index_delta) >= store.n)
  {
    // huge shift, nothing to save, just init
    clear_store(false);
  }
  else if (index_delta < 0)
  {
    if (store.min_value_idx != store.n)
    {
      store.min_value_idx = max(store.min_value_idx + index_delta, 0);
    }

    store.max_value_idx = max(store.max_value_idx + index_delta, -1);

    for (int store_idx = 0; store_idx < store.n; store_idx++)
    {
      if ((store_idx - index_delta >= 0) && (store_idx - index_delta < store.n))
        store.arr[store_idx] = store.arr[store_idx - index_delta];
      else
        store.arr[store_idx] = init_value_;
    }
  }
  else if (index_delta > 0)
  {
    store.min_value_idx = min(store.max_value_idx + index_delta, store.n);
    if (store.max_value_idx != -1)
    {
      store.max_value_idx = min(store.max_value_idx + index_delta, store.n - 1);
    }

    for (int store_idx = store.n - 1; store_idx >= 0; store_idx--)
    {
      if (store_idx - index_delta >= 0 && store_idx - index_delta < store.n)
        store.arr[store_idx] = store.arr[store_idx - index_delta];
      else
        store.arr[store_idx] = init_value_;
    }
  }
  //    Serial.println(PSTR("DEBUG set_store_start ended"));
}

int timeSeries::get_period_rank(const int id, time_t period_ts, time_t start_ts, time_t end_ts_incl, bool descending = false)
{
  yield();
  int rank = 1;
  int start_idx = max(0, get_idx(start_ts));
  int end_idx = min(get_idx(end_ts_incl), store.n - 1); // 12.4.25 -1 added
  int this_period_idx = get_idx(period_ts);
  Serial.printf("get_period_rank (id:%d) period_ts %ld, start_idx %d, this_period_idx %d, end_idx %d,start_ts %d,  end_ts_incl %d, 15-mins %ld\n", id, period_ts, start_idx, this_period_idx, end_idx, start_ts, end_ts_incl, (get_netting_period_start_time(end_ts_incl) - get_netting_period_start_time(start_ts)) / 900 + 1);

  if (start_idx <= this_period_idx && this_period_idx <= end_idx)
  {
    for (int i = start_idx; i <= end_idx; i++)
    {
      // TODO: should it be <= to have 24 as 0 rank
      if (store.arr[i] < store.arr[this_period_idx] && i != this_period_idx)
      {
        //  Serial.printf("%d: %d < %d \n", i, store.arr[i], store.arr[this_period_idx]);
        rank++;
      }
    }
    Serial.printf("rank: %d\n", rank);

    if (descending)
      return end_idx - start_idx + 2 - rank;
    else
      return rank;
  }
  else
    return (int)VARIABLE_LONG_UNKNOWN; // return undefined in error, was -1;

  yield();
  return rank;
}
// WiP
int timeSeries::get_period_rank_hour(const int id, time_t period_ts, time_t start_ts, time_t end_ts_incl, bool descending = false)
{
  if (store.resolution_sec == SECONDS_IN_HOUR)
  {
    return get_period_rank(id, period_ts, start_ts, end_ts_incl, descending);
  }

  yield();
  time_t period_hour_ts = int(period_ts / SECONDS_IN_HOUR) * SECONDS_IN_HOUR;
  time_t start_hour_ts = int(start_ts / SECONDS_IN_HOUR) * SECONDS_IN_HOUR;
  time_t end_hour_ts_incl = int(end_ts_incl / SECONDS_IN_HOUR) * SECONDS_IN_HOUR;
  int hours_in_range = (end_hour_ts_incl - start_hour_ts) / SECONDS_IN_HOUR + 1;

  Serial.printf("get_period_rank_hour (id:%d) period_hour_ts %d, start_hour_ts %d, end_hour_ts_incl %d, hours_in_range %d\n", id, period_hour_ts, start_hour_ts, end_hour_ts_incl, hours_in_range);

  int rank = 1;
  T period_avg;

  period_avg = avg(start_hour_ts, start_hour_ts + SECONDS_IN_HOUR - 1);

  // Serial.printf("get_period_rank period_ts %ld, start_idx %d, this_period_idx %d, end_idx %d\n", period_ts, start_idx, this_period_idx, end_idx);

  if (start_hour_ts <= period_hour_ts && period_hour_ts <= end_ts_incl)
  {
    for (time_t hour_ts = start_hour_ts; hour_ts <= end_ts_incl; hour_ts += SECONDS_IN_HOUR)
    {
      // TODO: should it be <= to have 24 as 0 rank
      // if (store.arr[i] < store.arr[this_period_idx] && i != this_period_idx)
      if (hour_ts != period_hour_ts && avg(hour_ts, hour_ts + SECONDS_IN_HOUR - 1) < avg(period_hour_ts, period_hour_ts + SECONDS_IN_HOUR - 1))
      {
        //  Serial.printf("%d < %d \n",avg(hour_ts,hour_ts+SECONDS_IN_HOUR-1),avg(period_hour_ts,period_hour_ts+SECONDS_IN_HOUR-1));
        rank++;
      }
    }

    // #pragma message("Test descending for future use")
    if (descending)
      return hours_in_range - rank + 1;
    else
      return rank;
  }
  else
    return (int)VARIABLE_LONG_UNKNOWN; // return undefined in error, was -1;

  yield();
  return rank;
}

void timeSeries::apply_pricemodifier(bool debug = false)
{

  time_t start_ts;
  bool hour_modified;
  if (s.pricemod == 0)
  { //
    return;
  }

  for (int store_idx = 0; store_idx < store.n; store_idx++)
  {
    start_ts = store.start + store_idx * store.resolution_sec;
    localtime_r(&start_ts, &tm_struct);
    //  if (((g_settings["pricemod_hours"] & (1 << (i))) != 0)) {

    hour_modified = s.pricemod_hours & (1 << tm_struct.tm_hour);
    if (hour_modified && store.arr[store_idx] > VARIABLE_LONG_UNKNOWN)
    { // skip special values
      store.arr[store_idx] += s.pricemod * 100;
    }
    if (debug)
    {
      Serial.printf("%d, %lu  hour %d  %s", store_idx, start_ts, tm_struct.tm_hour, hour_modified ? "M" : " ");
      Serial.println(store.arr[store_idx]);
    }
  }
};

// Time series globals
timeSeries solar_forecast(1, 0, 72, SOLAR_FORECAST_RESOLUTION_SEC, 0);
timeSeries wind_forecast(2, 0, 72, SOLAR_FORECAST_RESOLUTION_SEC, 0);

