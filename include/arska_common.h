#include <array>
#pragma once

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
extern bool load_manager_discharge_in_overload;
#define PING_ENABLED          // for testing if internet connection etc ok

void load_config();
// NVS storage functions
bool save_config_to_nvs();
bool load_config_from_nvs();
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
#include <Preferences.h>

#include "WebAuthentication.h"

#include "version.h"

// new 1.4 tag based way 
#ifndef ARSKA_FW_VERSION
  #define ARSKA_FW_VERSION "dev"
#endif
#ifndef ARSKA_GIT_SHA
  #define ARSKA_GIT_SHA "unknown"
#endif
#ifndef ARSKA_BUILD_NUM
  #define ARSKA_BUILD_NUM 0
#endif
#ifndef ARSKA_BUILD_UTC
  #define ARSKA_BUILD_UTC ""
#endif

// net_link.cpp
extern volatile bool wifi_assoc_refused;

extern const char compile_date[];
extern char version_fs[45];
extern String version_fs_base;     //;
extern uint8_t now_updating;

extern char ca_cert_buffer[3000];
#include <Network.h>

#include <WiFi.h>
#include <AsyncTCP.h>

#include "net_link.h"

#include <HTTPClient.h>


#include <ESPAsyncWebServer.h>

#include <time.h>
#include <WiFiClient.h>

#ifndef DYNAMIC_JSON_DOCUMENT_SIZE
#define DYNAMIC_JSON_DOCUMENT_SIZE 4096
#endif
#include "AsyncJson.h" //https://github.com/me-no-dev/ESPAsyncWebServer#json-body-handling-with-arduinojson
#include <ArduinoJson.h>
// 1024 default in non 5

#ifdef PING_ENABLED
#include <ESP32Ping.h>
#endif

#ifndef __TIME_SERIES_H__
#define __TIME_SERIES_H__

// Forward declarations for any missing types that might cause issues
class timeSeries;
template<typename T> class timeSeriesTemplate;

#endif // __TIME_SERIES_H__

#ifdef RTC_PCF8563_ENABLED
#include "RTClib.h"
#include "esp_sntp.h" //required by on_ntp_time_sync
#define PCF8563_SLAVE_ADDRESS (0x51)

extern void setRTC();
#endif

#ifdef CRASH_REPORTING_ENABLED
#include "esp_core_dump.h"
#include "esp_partition.h"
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
#define MDNS_ENABLED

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

#define MAX_HISTORY_PERIODS (24 * 4)
#define HISTORY_VARIABLE_COUNT 3

#define HW_TEMPLATE_COUNT 9
#define HW_TEMPLATE_GPIO_COUNT 6 //!< template  max number of hardcoded gpio relays

#define CH_TYPE_UNDEFINED 0
#define CH_TYPE_GPIO_FIXED 1
#define CH_TYPE_GPIO_USER_DEF 3
#define CH_TYPE_SHELLY_1GEN 2               // new, was CH_TYPE_SHELLY_ONOFF
#define CH_TYPE_SHELLY_2GEN 4               //
#define CH_TYPE_TASMOTA 5                   //
#define CH_TYPE_GPIO_USR_INVERSED 10        // inversed
#define CH_TYPE_MODBUS_RTU 20               // RFU
#define CH_TYPE_FRONIUS_GEN24_MODBUS_TCP 50 // Fronius GEN24 battery handling
#define CH_TYPE_DISABLED 255                // RFU, we could have disabled, but allocated channels (binary )

// #define CHANNEL_RULES_MAX 3 //platformio.ini
#define RULE_STATEMENTS_MAX 5
#define MAX_CHANNELS_SWITCHED_AT_TIME 1

#define MAX_CH_ID_STR_LENGTH 20
#define MAX_ID_STR_LENGTH 30
#define MAX_PWD_STR_LENGTH 15

// Current phase of OTA update, s.ota_update_phase
#define OTA_PHASE_NONE 0
#define OTA_PHASE_FWUPDATED_CHECKFS 100

// Energy metering types
#define ENERGYM_NONE 0
#define ENERGYM_SHELLY3EM 1
#define ENERGYM_SHELLY_GEN2 2
#define ENERGYM_HAN_WIFI 4
#define ENERGYM_HAN_DIRECT 5

#define ENERGYM_CHECK_NONE 0
#define ENERGYM_CHECK_HAN_CRC16_ARC 10

// Production metering (inverter) types
#define PRODUCTIONM_NONE 0
#define PRODUCTIONM_FRONIUS_SOLAR 1
#define PRODUCTIONM_SMA_MODBUS_TCP 2

#define ID_NA 255
#define GPIO_STATE_NA -1

#ifdef BATTERY_ENABLED
#define CHANNEL_TYPE_COUNT 7 //
#else
#define CHANNEL_TYPE_COUNT 6 //
#endif

#define WIFI_FAILED_RECONNECT_INTERVAL_SEC 30
#define WIFI_FAILED_RESTART_RECONNECT_INTERVAL_SEC 3600

#define ERROR_MSG_LEN 100

// API
// const char *host_prices PROGMEM = "transparency.entsoe.eu"; //!< EntsoE reporting server for day-ahead prices
// fixed 14.2.2023, see https://transparency.entsoe.eu/news/widget?id=63eb9d10f9b76c35f7d06f2e
extern const char *host_prices;
extern const char *host_prices_elering;
extern const char *host_fcst_fmi;

extern const char *entsoe_ca_filename;
extern const char *fmi_ca_filename;
extern const char *elering_ca_filename;

extern const char *host_releases;

extern const char *timezone_info_eet;
extern const char *timezone_info_cet;

// #define OTA_BOOTLOADER "d2ccd8b68260859296c923437d702786"
#define RELEASES_HOST "iot.netgalleria.fi"
#define RELEASES_URL_BASE "/arska-install/releases.php?pre_releases=true"
#define VERSION_SEPARATOR "&version="

#ifndef STR
#define STR2(a) #a
#define STR(a) STR2(a)
#endif
// #define RELEASES_URL RELEASES_URL_BASE OTA_BOOTLOADER VERSION_SEPARATOR VERSION_BASE "&esp_idf_version=" ESP_IDF_VERSION_CUSTOM
#define RELEASES_URL RELEASES_URL_BASE VERSION_SEPARATOR VERSION_BASE "&esp_idf_version=" ESP_IDF_VERSION_CUSTOM "&chip_family=" CHIP_FAMILY

// Channel state info, Work in Progress...

#define CH_STATE_NONE 0
#define CH_STATE_BYRULE 1
#define CH_STATE_BYFORCE 2
#define CH_STATE_BYLMGMT 4
#define CH_STATE_BYDEFAULT 5
#define CH_STATE_BYLMGMT_MORATORIUM 6
#define CH_STATE_BYLMGMT_NOCAPACITY 7
#define CH_STATE_MINIMUM_UPTIME 32 // Bitmask, can be set with the previous values
// #define OTA_DOWNLOAD_ENABLED // OTA download from web site, OTA_UPDATE_ENABLED required, ->define in  platform.ini
#define WATT_EPSILON 50

#define MAX_LED_COUNT 3

extern const char *default_http_password;
extern const char *filename_config_in;
extern const char *template_filename;

extern const char *ntp_server_1;
extern const char *ntp_server_2;
extern const char *ntp_server_3;

#define MSG_TYPE_INFO 0
#define MSG_TYPE_WARN 1
#define MSG_TYPE_ERROR 2
#define MSG_TYPE_FATAL 3

// Non-volatile memory https://github.com/CuriousTech/ESP-HVAC/blob/master/Arduino/eeMem.cpp
#ifdef INVERTER_SMA_MODBUS_ENABLED
// Modbus registry offsets
#define SMA_DAYENERGY_OFFSET 30535
#define SMA_TOTALENERGY_OFFSET 30529
#define SMA_POWER_OFFSET 30775
#endif

#ifdef BATTERY_ENABLED

extern time_t next_read_channels_stats_ts;
#define READ_CHANNEL_STATS_INTERVAL_SECS 300
#define READ_CHANNEL_STATS_INTERVAL_FAILED_SECS 125

/* Modbus registry offsets , https://www.libe.net/en/byd-modbus
If you have set the SunSpec Model Type to "float", you must add 10 to the registers used here.
e.g. the start address for reading the battery is 40345 for "int + SF",
with "float" 40355 should be used as the address: "address: 40355". +10 applies to all registers mentioned in this article.
*/
// Gen24_Primo_Symo_Inverter_Register_Map_Float_storage_ROW
// #define FRONIUSGEN24_STORCTL_MOD_OFFSET 40358
/*valid range -100.00% - +100.00%
Scale factor in Register InOutWRte_SF, so for InOutWRte_SF = -2 the valid range in raw values is from -10000 to 10000.
*/
// #define FRONIUSGEN24_OUTWRTE_OFFSET 40365
// #define FRONIUSGEN24_INWRTE_OFFSET 40366
// #define FRONIUSGEN24_INOUTWRTE_SF_RO_OFFSET 40378

// Gen24_Primo_Symo_Inverter_Register_Map_Int&SF_storage_ROW, Excel value -1
#define FRONIUSGEN24_SUNSECSTATUS_OFFSET 40343
#define FRONIUSGEN24_WCHAMAX_OFFSET 40345
#define FRONIUSGEN24_SUNSECSTATUS_EXPECTED 124
#define FRONIUSGEN24_STORCTL_MOD_OFFSET 40348
#define FRONIUSGEN24_OUTWRTE_OFFSET 40355
#define FRONIUSGEN24_INWRTE_OFFSET 40356
#define FRONIUSGEN24_INOUTWRTE_SF_RO_OFFSET 40368
#define FRONIUSGEN24_CHASTATE_OFFSET 40351

#endif

#define USE_POWER_TO_ESTIMATE_ENERGY_SECS 120 // use power measurement to estimate

#define PROCESS_INTERVAL_SECS 60              //!< process interval, eg. energy meter polling and variable calculation
#define ACCEPTED_TIMESTAMP_MINIMUM 1700000000 // if timestamp is greater, we assume it is from a real-time clock

#define CONFIG_JSON_SIZE_MAX 10240 // was 6144, 20.1.2024 ->8192, 24.4.2025 10240 bigger allocation to get all channel data

/* Application variable constants */
#define VARIABLE_COUNT 56

#define STATUS_VARIABLES_ENABLED // WiP
#ifdef STATUS_VARIABLES_ENABLED
#define VARIABLE_COUNT_TOTAL (VARIABLE_COUNT + CHANNEL_COUNT)
#else
#define VARIABLE_COUNT_TOTAL (VARIABLE_COUNT)
#endif

#define VARIABLE_LONG_UNKNOWN -2147483648 //!< variable with this value is undefined
// #define VARIABLE_LONG_MISSING -2147483647 //!< variable with this value is undefined, replaced with VARIABLE_LONG_UNKNOWN
//  do not change variable id:s (will broke statements)

#define VARIABLE_PRICE 0                     //!< price of current period, 1 decimal
#define VARIABLE_PRICERANK_9 1               //!< price rank within 9 hours window
#define VARIABLE_PRICERANK_24 2              //!< price rank within 24 hours window
#define VARIABLE_PRICERANK_FIXED_24 3        //!< price rank within 24 hours (day) fixed 00-23
#define VARIABLE_PRICERANK_FIXED_8 4         //!< price rank within 8 hours fixed blocks 1)23-06, 2) 07-14, 3)15-22
#define VARIABLE_PRICEAVG_9 5                //!< average price of 9 hours sliding windows
#define VARIABLE_PRICEAVG_24 6               //!< average price of 24 hours sliding windows
#define VARIABLE_PRICERANK_FIXED_8_BLOCKID 7 //!< block id of 8 hours block, 0-indexed 0-2
#define VARIABLE_PRICEDIFF_9 9               //!< price diffrence of current price and VARIABLE_PRICEAVG_9
#define VARIABLE_PRICEDIFF_24 10             //!< price diffrence of current price and VARIABLE_PRICEAVG_24
#define VARIABLE_PRICERATIO_9 13
#define VARIABLE_PRICERATIO_24 14
#define VARIABLE_PRICERATIO_FIXED_24 15
#define VARIABLE_PVFORECAST_SUM24 20 //!< Solar power forecast for local panels, next 24 hours
#define VARIABLE_PVFORECAST_VALUE24 21
#define VARIABLE_PVFORECAST_AVGPRICE24 22
#define VARIABLE_AVGPRICE24_EXCEEDS_CURRENT 23
#define VARIABLE_PRICERANK_15_9 51        //!< price rank of 15 minutes within 9 hours window
#define VARIABLE_PRICERANK_15_24 52       //!< price rank of 15 minutes within 24 hours window
#define VARIABLE_PRICERANK_FIXED_15_24 53 //!< price rank within 24 hours (day) fixed 00-23
#define VARIABLE_PRICERANK_FIXED_15_8 54  //!< price rank within 8 hours fixed blocks 1)23-06, 2) 07-14, 3)15-22
#define VARIABLE_PRICERANK_15_HOUR 61     //!< price rank of 15 minutes within 9 hours window

#define VARIABLE_OVERPRODUCTION 100
#define VARIABLE_PRODUCTION_POWER 101 //!< average production power during this period, measured W
#define VARIABLE_SELLING_POWER 102
#define VARIABLE_SELLING_ENERGY 103
#define VARIABLE_SELLING_POWER_NOW 104
#define VARIABLE_PRODUCTION_ENERGY 105
#define VARIABLE_MM 110
#define VARIABLE_MMDD 111
#define VARIABLE_WDAY 112
#define VARIABLE_HH 115
#define VARIABLE_HHMM 116
#define VARIABLE_MINUTES 117
#define VARIABLE_DAYENERGY_FI 130        //!< true if day, (07:00-22:00 Finnish tariffs), logical
#define VARIABLE_WINTERDAY_FI 140        //!< true if winterday, (Finnish tariffs), logical
#define VARIABLE_CHANNEL_UTIL_PERIOD 150 //!< channel utilization this period, minutes
#define VARIABLE_CHANNEL_UTIL_8H 152     //!< channel utilization this hour and 7 previous, minutes
#define VARIABLE_CHANNEL_UTIL_24H 153    //!< channel utilization this hour and 23 previous, minutes
// #define VARIABLE_CHANNEL_UTIL_BLOCK_0 155    //!< channel utilization, this block, minutes
// #define VARIABLE_CHANNEL_UTIL_BLOCK_M1_0 156 //!< channel utilization, this and previous blocks, minutes - NOT IN USE
#define VARIABLE_CHANNEL_UTIL_BLOCK_M2_0 157 //!< channel utilization, this and 2 previous blocks, minutes - NOT IN USE

#define VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION 160 // Wh
#define VARIABLE_SENSOR_1 201                       //!< sensor1 value, float, 1 decimal
#define VARIABLE_SENSOR_DIFF_1 211                  //!< sensor1 value, float, 1 decimal

// #define VARIABLE_BEEN_UP_AGO_HOURS_0 170 // RFU
// #define VARIABLE_LOCALTIME_TS 1001
#define VARIABLE_SOLAR_MINUTES_TUNED 401 //!< minute counter increasing 0-...(theor 24*60)
#define VARIABLE_SOLAR_PRODUCTION_ESTIMATE_PERIOD 402
#define VARIABLE_WIND_AVG_DAY1_FI 411
#define VARIABLE_WIND_AVG_DAY2_FI 412
#define VARIABLE_WIND_AVG_DAY1B_FI 421
#define VARIABLE_WIND_AVG_DAY2B_FI 422
#define VARIABLE_SOLAR_RANK_FIXED_24 430

#define VARIABLE_LOADM_UTILIZED_POWER_PERIOD 501

#define VARIABLE_SOC_BASE_0 600
#define VARIABLE_PRODUCTION_BASE_0 620 // RFU

#define VARIABLE_NET_ESTIMATE_SOURCE 701 //!< 0-no estimate,1-grid measurement, 2-production measurement - baseload, 3-production estimate - baseload
#define VARIABLE_NET_ESTIMATE_SOURCE_NONE 0L
#define VARIABLE_NET_ESTIMATE_SOURCE_MEAS_ENERGY 1L
#define VARIABLE_NET_ESTIMATE_SOURCE_MEAS_PRODUCTION 2L
#define VARIABLE_NET_ESTIMATE_SOURCE_SOLAR_FORECAST 3L
#define VARIABLE_SELLING_ENERGY_ESTIMATE 702 // Estimate/measured selling energy in period

#define VARIABLE_CHANNEL_STATUS_BASE_0 900

/*constant_type, variable_type
long val_l
type = 0 default long
type = 1  10**1 stored to long  , ie. 1.5 -> 15
... 10
*/
#define CONSTANT_TYPE_INT 0                 //!< integer(long) value
#define CONSTANT_TYPE_DEC1 1                //!< numeric value, 1 decimal
#define CONSTANT_TYPE_CHAR_2 22             //!< 2 characters string to long, e.g. hh
#define CONSTANT_TYPE_CHAR_4 24             //!< 4 characters string to long, e.g. hhmm
#define CONSTANT_TYPE_BOOLEAN_NO_REVERSE 50 //!< boolean , no reverse allowed
#define CONSTANT_TYPE_BOOLEAN_REVERSE_OK 51 //!< boolean , reverse allowed

#define CONSTANT_BITMASK_NONE 0
#define CONSTANT_BITMASK_MONTH 112
#define CONSTANT_BITMASK_WEEKDAY 207
#define CONSTANT_BITMASK_HOUR 324
#define CONSTANT_BITMASK_BLOCK8H 403

// io_tasks states
#define STATE_NA 0
#define STATE_NONE 1
#define STATE_INIT 2
#define STATE_CONNECTING_WIFI 10
#define STATE_PROCESSING 50
#define STATE_UPDATING 90
#define STATE_COOLING 99

// Led pulse patterns, read from right!
#define LED_PATTERN_SOS 0b10101011101110111010101UL; // testing
#define LED_PATTERN_DARK 0b0UL
#define LED_PATTERN_SHORT 0b1UL
#define LED_PATTERN_2SHORT 0b101L
#define LED_PATTERN_3SHORT 0b10101UL
#define LED_PATTERN_SHORT_LONG 0b11101UL
#define LED_PATTERN_SHORT_2LONG 0b111011101UL
#define LED_PATTERN_SHORT_LONG_SHORT 0b1011101UL

#define STATUS_LED_TYPE_NONE 0
#define STATUS_LED_TYPE_SINGLE_HIGHACTIVE 10
#define STATUS_LED_TYPE_SINGLE_LOWACTIVE 11
#define STATUS_LED_TYPE_RGB3_HIGHACTIVE 30 // output high to activate led, common cathode
#define STATUS_LED_TYPE_RGB3_LOWACTIVE 31  // output low to activate led, common anode
#define STATUS_LED_TYPE_SHIFTREG 100       // above 100 handled via shiftreg
#define STATUS_LED_TYPE_RGB3_HIGHACTIVE_SHIFTREG 130

#define RGB_IDX_RED 0
#define RGB_IDX_GREEN 1
#define RGB_IDX_BLUE 2

#define RGB_NONE 0
#define RGB_BLUE 1
#define RGB_GREEN 2
#define RGB_CYAN 3
#define RGB_RED 4
#define RGB_PURPLE 5
#define RGB_YELLOW 6
#define RGB_WHITE 7

#ifdef HW_SHIFTREG_ENABLED
// #pragma message("HW_SHIFTREG_ENABLED with shift register (SN)74hc595 support")
#define MAX_REGISTER_BITS 8
#endif

#ifdef COOLINGEXPR_ENABLED
#pragma message("COOLINGEXPR_ENABLED for device  cooling - experimental")
// Hardware extension / Shelly
// HW extensions shift register, led etc...
#define COOLING_PANIC_SHUTDOWN_F 203 // 95C
#define COOLING_START_F 194          // 90C
#define COOLING_RECOVER_TO_F 185     // 85 C
#endif

#define CHANNEL_CONFIG_MODE_RULE 0
#define CHANNEL_CONFIG_MODE_TEMPLATE 1

#define SERIAL_COMMAND_STATE_WAITWIFICODE 0
#define SERIAL_COMMAND_STATE_WAITWIFIPWD 1
#define SERIAL_COMMAND_STATE_NOPROCESS 100

#define OPER_COUNT 11

/**
 * @brief Statament checking rules
 * @details
0, "=", eq=true  \n
1, ">", gt=true  \n
2, "<", gt and eq are true, result is reversed so reverse=true \n
3, ">=",gt and eq are true \n
4, "<=", gt=true and result is reversed so reverse=true \n
5, "<>", eq=true and thre result is reversed so reverse=true \n
6, "is", boolean_only=true \n
7, "not",  boolean_only=true and because not reverse=true
8, "defined", true if variable has value
9, "undefined", true is variable value is not set
10, "selected", if tru can be multiselected
 */
// TODO: maybe operator NA - not available

/* Application variable definitions */
struct variable_st
{
  uint16_t id;
  uint8_t type;
  uint16_t bitmask_config;
  long val_l;
};

/**
 * @brief Statement structure, rules (rules) consist of one or more statements
 *
 */
struct statement_st
{
  int variable_id;
  uint8_t oper_id;
  uint8_t constant_type;
  long const_val;
};

struct msg_st
{
  uint8_t type; //  MSG_TYPE_ 0 info, 1-warn, 2 - error, 3-fatal ,
  time_t ts;
  char msg[ERROR_MSG_LEN];
};

struct hw_io_struct
{
  uint8_t reset_button_gpio;
  int reset_button_normal_state;
  bool shiftreg_relay_output; // default false
  uint8_t rclk_gpio;          // if shifted
  uint8_t ser_gpio;
  uint8_t srclk_gpio;
  uint8_t status_led_type; // STATUS_LED_TYPE_...
  uint8_t status_led_ids[MAX_LED_COUNT];
};

/**
 * @brief Operator handling rules

 *
 */
struct oper_st
{
  uint8_t id;        //!< identifier used in data structures
  char code[10];     //!< code used in UI
  bool gt;           //!< true if variable is greater than the compared value
  bool eq;           //!< true if variable is equal with then compared value
  bool reverse;      //!< negate comparison result
  bool boolean_only; //!< handle variable value as boolean (1=true), eq and reverse possible
  bool has_value;    //!< true if not value not VARIABLE_LONG_UNKNOWN, reverse possible
  bool multiselect;  //!< selected values creating bit combo to value field
};

const oper_st opers[OPER_COUNT] = {{10, "select", false, false, false, false, false, true}, {0, "=", false, true, false, false, false, false}, {1, ">", true, false, false, false, false, false}, {2, "<", true, true, true, false, false, false}, {3, ">=", true, true, false, false, false, false}, {4, "<=", true, false, true, false, false, false}, {5, "<>", false, true, true, false, false, false}, {6, "is", false, false, false, true, false, false}, {7, "not", false, false, true, true, false, false}, {8, "defined", false, false, false, false, true, false}, {9, "undefined", false, false, true, false, true, false}};

struct channel_type_st
{
  uint8_t id;
  const char *name;
  bool inversed;
};

// later , {CH_TYPE_MODBUS_RTU, "Modbus RTU"}
/*
struct device_db_struct
{
  const char *app;
  uint8_t switch_type;
  uint8_t outputs;
};

device_db_struct device_db[] PROGMEM = {{"shelly1l", CH_TYPE_SHELLY_1GEN, 1}, {"shellyswitch", CH_TYPE_SHELLY_1GEN, 2}, {"shellyswitch25", CH_TYPE_SHELLY_1GEN, 2}, {"shelly4pro", CH_TYPE_SHELLY_1GEN, 4}, {"shellyplug", CH_TYPE_SHELLY_1GEN, 1}, {"shellyplug-s", CH_TYPE_SHELLY_1GEN, 1}, {"shellyem", CH_TYPE_SHELLY_1GEN, 1}, {"shellyem3", CH_TYPE_SHELLY_1GEN, 1}, {"shellypro2", CH_TYPE_SHELLY_2GEN, 2}};
*/

enum hw_eth_bus_t : uint8_t {
  HW_ETH_BUS_NONE = 0,
  HW_ETH_BUS_RMII
};

struct hw_eth_struct {
  hw_eth_bus_t bus;
  uint8_t phy_type;   // esim. ETH_PHY_LAN8720 tai ETH_PHY_RTL8201
  int8_t phy_addr;    // korttikohtainen osoite (tai -1)
  int8_t mdc_gpio;    // -1 jos ei käytössä
  int8_t mdio_gpio;
  int8_t power_gpio;  // -1 jos ei käytössä
  int8_t clk_mode;    // eth_clock_mode_t
};


struct hw_template_st
{
  int id;
  const char *name;
  uint8_t locked_channels;
  uint8_t relay_id[HW_TEMPLATE_GPIO_COUNT];
  uint8_t energy_meter_gpio;
  uint8_t uart_tx_gpio_unused;
  hw_io_struct hw_io;
  hw_eth_struct eth;
};

// Target/rule row stucture, elements of target array in channel, stored in non-volatile memory
typedef struct
{
  statement_st statements[RULE_STATEMENTS_MAX];
 // bool on;
  bool rule_active; // for showing if the rule is currently active, for tracing
  uint8_t profile;
} rule_struct; // size 64

// Channel stucture, elements of channel array in setting, stored in non-volatile memory
typedef struct
{
  rule_struct rules[CHANNEL_RULES_MAX];
  char id_str[MAX_CH_ID_STR_LENGTH];
  uint8_t relay_id;            //!< relay id, eg. gpio, number modbus server id
  uint8_t relay_unit_id;       //!<  unit id, eg. port id in a relay device
                               // uint8_t relay_iface_id;      // RFU, interface, eg eth, wifi
  IPAddress relay_ip;          //!< relay ip address
  uint8_t type;                //!< channel type, for values see constants CH_TYPE_...
  time_t uptime_minimum;       //!< minimum time channel should be up
  time_t up_last_ts;           //!< last time up time
  time_t force_state_from_ts;  //<! force channel up starting from
  time_t force_state_until_ts; //<! force channel up until
  uint8_t force_state_profile; //<! force channel up until
  uint8_t config_mode;         //<! rule config mode: CHANNEL_CONFIG_MODE_RULE, CHANNEL_CONFIG_MODE_TEMPLATE
  int template_id;             //<! template id if config mode is CHANNEL_CONFIG_MODE_TEMPLATE
  uint32_t channel_color;      //<! channel UI color in graphs etc
  uint8_t priority;            //<! channel switching priority, channel with the lowest priority value is switched on first and off last
  uint16_t load;               //<! estimated device load in Watts
  uint8_t profile;
  uint8_t wannabe_profile;
  uint8_t default_profile;
  bool actuator_synced;        //!< True when actuator accepted last target profile/state
  time_t actuator_last_try_ts; //!< Timestamp of last send attempt to actuator
  uint8_t actuator_retry_cnt;
} channel_struct;

#ifdef SENSOR_DS18B20_ENABLED
typedef struct
{
  DeviceAddress address;             //!< 1-wire hardware address of the sensor device
  char id_str[MAX_CH_ID_STR_LENGTH]; //!< sensor id string, RFU
} sensor_struct;
#endif

// Setting stucture, stored in non-volatile memory
typedef struct
{
  char wifi_ssid[MAX_ID_STR_LENGTH];     //!< WiFi SSID
  char wifi_password[MAX_ID_STR_LENGTH]; //!< WiFi password
  char http_username[MAX_ID_STR_LENGTH];
  char http_password[MAX_ID_STR_LENGTH];
  channel_struct ch[CHANNEL_COUNT];

  bool static_ip_enabled;
  IPAddress net_static_ip;
  IPAddress net_gateway;
  IPAddress net_netmask;

  // char variable_server[MAX_ID_STR_LENGTH]; //!< projected to be used in replica mode, RFU
  char entsoe_api_key[37];          //!< EntsoE API key
  char entsoe_area_code[17];        //!< Price area code in day ahead market
  int16_t pricemod;                 //!< Price modifier 0.1 cents, scaled
  uint32_t pricemod_hours;          //!< Price modifier hour mask hours 0-23, mask += Math.pow(2, i)
  char custom_ntp_server[35];       //!< RFU, TODO:UI to set up
  char timezone[4];                 //!< EET,CET supported
  uint8_t ota_update_phase;         //!< Phase of curent OTA update, if updating
  uint16_t netting_period_sec;      //!< Variable netting period in seconds, was in constant NETTING_PERIOD_SEC
  uint8_t energy_meter_type;        //!< energy metering type, see constants: ENERGYM_
  IPAddress energy_meter_ip;        //!< enerygy meter address string
  uint16_t energy_meter_port;       //!< energy meter port,  tcp port if energy_meter_type in (ENERGYM_HAN_WIFI,  ENERGYM_SHELLY3EM,ENERGYM_SHELLY_GEN2)
  uint8_t energy_meter_pollingfreq; //!< polling based meters, frequency in secs
#ifdef METER_HAN_DIRECT_ENABLED
  uint8_t energy_meter_gpio; //!< energy meter gpio , ENERGYM_HAN_DIRECT
#endif
#ifdef METER_HAN_ENABLED
  uint8_t energy_meter_check_type; //!< e.g. ENERGYM_CHECK_HAN_CRC16_ARC
#endif
  char energy_meter_password[MAX_PWD_STR_LENGTH];
  uint8_t production_meter_type; // PRODUCTIONM_
  IPAddress production_meter_ip;
  uint16_t production_meter_port;
  uint8_t production_meter_id;
  // char .forecast_loc[MAX_ID_STR_LENGTH]; //!< Energy forecast location, FMI-energy location
  char forecast_loc[10];
  uint8_t solar_forecast_source; // 0 none, 1 fmi, 2 forecast.solar
  float latitude, longitude;
  int16_t declination, azimuth;
  char lang[3]; //<! preferred language
#ifdef SENSOR_DS18B20_ENABLED
  sensor_struct sensors[MAX_DS18B20_SENSORS]; //!< 1-wire temperature sensors
#endif



int hw_template_id; //!< hardware template defining channel gpios, see hw_templates
#ifdef INFLUX_REPORT_ENABLED
  char influx_url[70];
  char influx_token[100];
  char influx_org[30];
  char influx_bucket[20];
#endif
  uint32_t baseload;      //!< production above baseload is "free" to use/store, used to estimate own consumption when production is read from inverter and no ebergy meter is connected
  uint32_t pv_power;      //!<
  bool disable_ca_checks; //!< If true client does not check server identity with certificates.
#ifdef LOAD_MGMT_ENABLED
  bool load_manager_active;                    //!< //
                                               // bool load_manager_discharge_in_overload;   //
  uint8_t load_manager_phase_count;            //!< 1 or 3 (Europe) //not yet export/import
  uint8_t load_manager_current_max;            //!< max current per phase in Amperes, eg. 25 (A)
  uint8_t load_manager_power_max;              //!< max total power in kW
  uint8_t load_manager_options_rfu;            //!< bitmask for load manager options, reserved for future use
  uint16_t load_manager_reswitch_moratorium_m; //<!
#endif
#ifdef REMOTE_ENABLED
  uint8_t wg_peer_id; // 0 none
  IPAddress wg_local_ip;
  char wg_private_key[MAX_WG_KEY_LENGTH];
  uint32_t wg_expires;
#endif
#ifdef MDNS_ENABLED
  bool mdns_active;
  char mdns_id[MAX_MDNS_ID_LENGTH];
#endif
} settings_struct;

typedef struct
{
  bool active;
  uint8_t profile;
  time_t this_state_started_period_ts; //!< current state start time within period (minimum period start)
  time_t this_state_started_epoch_ts;
  int on_time;  // secs
  int off_time; // secs
} channel_log_struct;

struct wifi_st
{
  char ssid[MAX_ID_STR_LENGTH]; //!< WiFi SSID
  int32_t rssi;
};

/**
 * @brief Class defines variables defined by measurements, calculations and used to define channel statuses
 *
 */

class Variables
{
public:
  Variables();
  bool is_set(int id);
  void set(int id, long value_l);
  void set(int id, float val_f);
  void set_NA(int id);
  long get_l(int id);
  long get_l(int id, long default_val);
  float get_f(int id);
  bool is_statement_true(statement_st *statement, bool default_value, int channel_idx);
  int get_variable_by_id(int id, variable_st *variable);
  int get_variable_by_id(int id, variable_st *variable, int channel_idx);
  void get_variable_by_idx(int variable_idx, variable_st *variable);
  long float_to_internal_l(int id, float val_float);
  // float const_to_float(int id, long const_in);
  int to_str(int id, char *strbuff, bool use_overwrite_val = false, long overwrite_val = 0, size_t buffer_length = 1);
  int get_variable_count() { return VARIABLE_COUNT_TOTAL; };
  void rotate_period();

private:


  // uint16_t id;
//uint8_t type;
  //uint16_t bitmask_config;
  //long val_l;

variable_st variables[VARIABLE_COUNT_TOTAL] = {
  {VARIABLE_PRICE, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICERANK_9, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICERANK_24, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICERANK_FIXED_24, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICERANK_FIXED_8, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICERANK_FIXED_8_BLOCKID, CONSTANT_TYPE_INT, CONSTANT_BITMASK_BLOCK8H, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICEAVG_9, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICEAVG_24, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICERATIO_9, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICEDIFF_9, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICEDIFF_24, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICERATIO_24, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICERATIO_FIXED_24, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PVFORECAST_SUM24, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PVFORECAST_VALUE24, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PVFORECAST_AVGPRICE24, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_AVGPRICE24_EXCEEDS_CURRENT, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICERANK_15_9, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICERANK_15_24, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICERANK_FIXED_15_24, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICERANK_FIXED_15_8, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRICERANK_15_HOUR, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_OVERPRODUCTION, CONSTANT_TYPE_BOOLEAN_REVERSE_OK, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRODUCTION_POWER, 0, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_SELLING_POWER, 0, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_SELLING_ENERGY, 0, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_SELLING_POWER_NOW, 0, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_PRODUCTION_ENERGY, 0, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_MM, CONSTANT_TYPE_CHAR_2, CONSTANT_BITMASK_MONTH, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_MMDD, CONSTANT_TYPE_CHAR_4, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_WDAY, 0, CONSTANT_BITMASK_WEEKDAY, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_HH, CONSTANT_TYPE_CHAR_2, CONSTANT_BITMASK_HOUR, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_HHMM, CONSTANT_TYPE_CHAR_4, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_MINUTES, CONSTANT_TYPE_CHAR_2, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_DAYENERGY_FI, CONSTANT_TYPE_BOOLEAN_REVERSE_OK, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_WINTERDAY_FI, CONSTANT_TYPE_BOOLEAN_REVERSE_OK, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_SENSOR_1, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_SENSOR_1 + 1, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_SENSOR_1 + 2, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_SENSOR_DIFF_1, CONSTANT_TYPE_DEC1, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_CHANNEL_UTIL_PERIOD, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_CHANNEL_UTIL_8H, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_CHANNEL_UTIL_24H, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_CHANNEL_UTIL_BLOCK_M2_0, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_SOLAR_MINUTES_TUNED, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_SOLAR_PRODUCTION_ESTIMATE_PERIOD, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_WIND_AVG_DAY1_FI, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_WIND_AVG_DAY2_FI, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_WIND_AVG_DAY1B_FI, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_WIND_AVG_DAY2B_FI, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_SOLAR_RANK_FIXED_24, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_LOADM_UTILIZED_POWER_PERIOD, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_SOC_BASE_0, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_NET_ESTIMATE_SOURCE, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN},
  {VARIABLE_SELLING_ENERGY_ESTIMATE, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE, VARIABLE_LONG_UNKNOWN}
};
  int get_variable_index(int id);
};

/**
 * @brief Handling channel utilization (uptime/downtime) statistics
 *
 */
class ChannelCounters
{
public:
  ChannelCounters();
  void init();
  void new_log_period(time_t ts_report);
  void update_times(int channel_idx);
  void set_activity(int channel_idx, uint8_t new_profile);
  time_t get_duration_in_this_state(int channel_idx);
  uint16_t get_period_uptime(int channel_idx);
  void update_utilization(int channel_idx);

private:
  channel_log_struct channel_logs[CHANNEL_COUNT];
};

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
  void debug_print(bool rows = true);
  void set_store_start(time_t new_start);
  // new experimental version of time series ranking
  int get_period_rank(const int id, time_t period_ts, time_t start_ts, time_t end_ts_incl, bool descending = false);
  int get_period_rank_hour(const int id, time_t period_ts, time_t start_ts, time_t end_ts_incl, bool descending = false);
  void apply_pricemodifier(bool debug = false);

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

// --- Shared globals & forward declarations ---
extern settings_struct s;
extern struct tm tm_struct;
extern timeSeries prices1;
extern timeSeries prices2;
extern timeSeries *prices;
extern timeSeries *prices_in;
extern timeSeries solar_forecast;
extern timeSeries wind_forecast;
time_t get_netting_period_start_time(time_t ts);
void swap_price_timeseries();

// --- Shared globals & forward declarations (batch 2) ---
extern Variables vars;
extern ChannelCounters ch_counters;
extern Point point_period_avg;
extern Point point_sensor_values;
extern uint16_t channel_history_s[CHANNEL_COUNT][MAX_HISTORY_PERIODS];
extern int sensor_count;
extern time_t prices_record_start;
extern String wifi_mac_short;
extern const char *influx_device_id_prefix;
void ts_to_date_str(time_t *tsp, char *out_str);
void log_msg(uint8_t type, const char *msg, bool write_to_file = false, bool update_last_msg = true);

// --- Shared globals & defines (batch 3) ---
#define RESTART_AFTER_LAST_OK_METER_READ 18000 //!< If all energy meter readings are failed within this period, restart the device
#define WARNING_AFTER_FAILED_READING_SECS 240  //!< If all energy/production meter readings are failed within this period, log/react
#ifdef SENSOR_DS18B20_ENABLED
extern DallasTemperature sensors;
#endif
#ifdef HW_SHIFTREG_ENABLED
extern void updateShiftRegister();
#endif
extern char error_msg_buf[ERROR_MSG_LEN];
extern time_t temperature_updated_ts;

// --- Shared globals & defines (batch 4: HAN P1 & Energy Metering) ---
#define HAN_P1_SERIAL Serial1
#define HAN_BUFFER_SIZE 1024

extern time_t next_energy_meter_read_ts;
extern time_t energy_meter_ts_latest;
extern volatile double energy_meter_cumulative_latest_in_vol;
extern volatile double energy_meter_cumulative_latest_out_vol;
extern double energy_meter_power_latest_in;
extern double energy_meter_power_latest_out;
extern uint32_t energy_meter_read_ok_count;

extern uint32_t han_telegram_count;
extern int han_telegram_error_crc_count;
extern char han_message_buffer[HAN_BUFFER_SIZE];
extern volatile bool todo_in_loop_parse_han_message;
extern volatile bool han_read_busy;
extern volatile bool todo_in_loop_read_han_message;
extern volatile int last_han_buffer_cleanup;

int64_t getTimestamp(int year, int mon, int mday, int hour, int min, int sec);
void setInternalTime(uint64_t epoch = 0, uint32_t us = 0);
void process_energy_meter_readings();
bool parse_han_message();
bool read_energy_meter_han_wifi();
void IRAM_ATTR receive_energy_meter_han_triggered();
void IRAM_ATTR receive_energy_meter_han_direct_2();

extern uint32_t time_corrected_last_ms;
extern bool rtc_found;

// --- Shared globals & defines (batch 4b) ---
#define CONNECT_TIMEOUT_INTERNAL 5
extern double energy_meter_current_latest[3];
extern float energy_meter_power_netin;
extern volatile unsigned han_telegram_received_ms;
String httpGETRequest(const char *url, int32_t connect_timeout_s);

// --- Shared globals & declarations (batch 5: Shelly, Inverters & Modbus) ---
extern IPAddress IP_UNDEFINED;
extern long inverter_total_value_last;
#if defined(INVERTER_FRONIUS_SOLARAPI_ENABLED) || defined(INVERTER_SMA_MODBUS_ENABLED)
extern uint32_t energy_produced_period;
extern uint32_t power_produced_period_avg;
#endif
#ifdef MODBUS_ENABLED
extern ModbusIP mb;
extern Modbus::ResultCode last_modbus_code;
long int get_mbus_value(IPAddress remote, const int reg_offset, uint16_t reg_num, uint8_t modbusip_unit);
bool set_mbus_register_value(IPAddress remote, uint8_t modbusip_unit, const int reg_offset, long value);
void onDumpModbus(AsyncWebServerRequest *request);
#endif
#ifdef METER_SHELLY3EM_ENABLED
bool read_energy_meter_shelly3em();
#endif
#ifdef INVERTER_FRONIUS_SOLARAPI_ENABLED
bool read_inverter_fronius_data(long int &total_energy, long int &current_power);
#endif
#ifdef INVERTER_SMA_MODBUS_ENABLED
bool read_inverter_sma_data(long int &total_energy, long int &current_power);
#endif

// --- Shared globals & declarations (batch 6: HTTPS, ChunkReader & Forecasts) ---
extern time_t prices_first_period;
extern time_t prices_expires_ts;
extern const char *url_base;
extern const int httpsPort;
extern time_t day_start_local;
extern char in_buffer[2048];
extern const char *letsencrypt_ca_certificate;

time_t get_hour_start_ts(time_t ts);
String getElementValue(String outerXML);
time_t ElementToUTCts(String elem);
String read_http11_line(WiFiClientSecure *client_https);
bool setCACertificate(WiFiClientSecure *client_https_p, const char *ca_str, const char *ca_file, const char *unit_str, bool disable_checks = false);
bool connect_https_with_check(WiFiClientSecure *client_https_p, const char *host, const int port, const char *unit_str);
bool clean_stop_client(WiFiClientSecure &client);
void get_price_query_range(time_t ts, time_t *history_wanted_min_ts, time_t *future_wanted_max_ts, char *query_start_str = nullptr, char *query_end_str = nullptr);
bool get_renewable_forecast(uint8_t forecast_type, timeSeries *time_series);
bool get_solar_forecast_openmeteo(timeSeries *time_series);
bool get_price_data_entsoe();

class ChunkReader
{
public:
  ChunkReader();
  ChunkReader(WiFiClientSecure &client, String stop_tag);
  String read_line();

private:
  WiFiClientSecure &_client;
  String _stop_tag;
  int _chunkSize = -1;
  int _chunkRemaining = 0;
  String _buffer = "";
  bool _endOfChunks = false;
};

// --- Forecast type defines ---
#define FORECAST_TYPE_FI_LOCAL_SOLAR 1
#define FORECAST_TYPE_FI_WIND 2

// --- Shared globals & declarations (batch 7: Channels & Relays) ---
extern bool wifi_sta_connected;
extern uint8_t chstate_transit[CHANNEL_COUNT];
extern int grid_protection_delay_interval;
extern time_t current_period_start_ts;
extern bool relay_state_reapply_required[CHANNEL_COUNT];
extern int ch_prio_sorted[CHANNEL_COUNT];
extern time_t load_manager_overload_last_ts;
extern float load_manager_capacity_a;

bool is_http_relay(uint8_t type);
bool is_local_relay(uint8_t type);
bool is_force_state_valid(int channel_idx);
void read_channels_stats();
void calculate_channel_states();
void set_relays(bool grid_protection_delay_used);
bool apply_relay_state(int channel_idx, bool init_relay);

// --- Shared globals & declarations (batch 8: Elering & OTA) ---
#define U_PART U_SPIFFS
extern String update_release_selected;
extern String update_releases;
extern bool todo_in_loop_restart;
extern bool todo_in_loop_update_firmware_partition;
extern bool todo_in_loop_get_releases;
extern bool todo_in_loop_save_time_to_rtc;


void save_config();
void io_tasks(uint8_t state = STATE_NA);
bool get_backup_country_code(const char *entsoe_country_code, char *backup_country_code);
bool get_entsoe_country_code(const char *backup_country_code, char *entsoe_country_code);
bool get_price_data_elering(char *country_code);
bool get_releases();
void update_firmware_partition(uint8_t partition_type = U_FLASH);
void onWebUpdatePost(AsyncWebServerRequest *request);
void onWebUpdateGet(AsyncWebServerRequest *request);
void handleFirmwareUpdate(AsyncWebServerRequest *request, const String &filename, size_t index, uint8_t *data, size_t len, bool final);

// --- Shared globals & declarations (batch 9: Config Storage & Templates) ---
extern hw_template_st hw_templates[HW_TEMPLATE_COUNT];
extern int hw_template_idx;
extern bool todo_in_loop_reapply_relay_states;

int get_hw_template_idx(int id);
#ifdef SENSOR_DS18B20_ENABLED
bool scan_sensors();
#endif

// Added for variables.cpp & hw_io.cpp split
extern struct tm tm_struct_l;
int get_variable_history_idx(int id);
extern byte led_rgb[3];
extern hw_timer_t *led_timer;
extern u32_t led_pattern;
extern int led_noshow_ticks;
extern int led_tick_count_cyclic;
void led_write_color(bool show = true);
void led_set_color_rgb(byte r, byte g, byte b);
void io_tasks(uint8_t state);
#define LED_TIMER_INTERVAL_US 100000
extern uint32_t reset_button_push_started_ms;
void check_reset_button();
void IRAM_ATTR on_led_timer();
void set_led(byte r, byte g, byte b, int noshow_ticks, u32_t pattern);



// Added for network_vpn.cpp split
extern String serial_command;
extern uint8_t serial_command_state;
extern int network_count;
void clear_serial_input_buffer();
void process_settings_serial();
bool set_netting_source();
void readFromServer();
bool wg_handshake(bool force_reconnect = true);
void start_mdns_service();
#define WIFI_LIST_COUNT 6
#define CONSOLE_SETTINGS_EDITABLE_SECS 120
extern wifi_st wifis[WIFI_LIST_COUNT];
void ch_prio_sort();



// --- Shared globals & declarations (batch 10: Web Handlers) ---
extern AsyncCallbackJsonWebHandler *ActionsPostHandler;
void onWebVariableHistoryGet(AsyncWebServerRequest *request);
void onWebChannelHistoryGet(AsyncWebServerRequest *request);

// --- Shared globals & declarations (batch 10b: Web Handlers status & config helpers) ---
extern msg_st last_msg;
extern uint8_t cpu_temp_f;
extern long variable_history[HISTORY_VARIABLE_COUNT][MAX_HISTORY_PERIODS];
extern const int history_variables[HISTORY_VARIABLE_COUNT];
extern bool todo_in_loop_set_relays;
extern bool todo_in_loop_scan_sensors;
extern bool todo_in_loop_scan_wifis;
extern time_t processing_started_ts;
extern time_t energy_meter_read_succesfully_ts;
extern time_t production_meter_read_last_ts;
extern time_t next_process_ts;

void reset_config();
bool store_settings_from_json_doc_dyn(DynamicJsonDocument &doc, bool is_nvs_load = false);
int32_t ajson_int_get(JsonVariant parent_node, char *doc_key, int32_t default_val = INT32_MIN);
bool ajson_bool_get(JsonVariant parent_node, char *doc_key, bool default_val);
int get_channel_active_rule_idx(int channel_idx);
