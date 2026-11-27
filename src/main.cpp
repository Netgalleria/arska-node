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

#define WIFI_FAILED_RECONNECT_INTERVAL_SEC 300
#define WIFI_FAILED_RESTART_RECONNECT_INTERVAL_SEC 3600

#define ERROR_MSG_LEN 100

// API
// const char *host_prices PROGMEM = "transparency.entsoe.eu"; //!< EntsoE reporting server for day-ahead prices
// fixed 14.2.2023, see https://transparency.entsoe.eu/news/widget?id=63eb9d10f9b76c35f7d06f2e
const char *host_prices PROGMEM = "web-api.tp.entsoe.eu";
const char *host_prices_elering PROGMEM = "dashboard.elering.ee";
const char *host_fcst_fmi PROGMEM = "cdn.fmi.fi";

const char *entsoe_ca_filename PROGMEM = "/data/sectigo_ca.pem";
const char *fmi_ca_filename PROGMEM = "/data/GEANTOVRSACA4.cer";
const char *elering_ca_filename PROGMEM = "/data/GTS_Root_R4.pem";

const char *host_releases PROGMEM = "iot.netgalleria.fi";

const char *timezone_info_eet PROGMEM = "EET-2EEST,M3.5.0/3,M10.5.0/4";
const char *timezone_info_cet PROGMEM = "CET-1CEST,M3.5.0/02,M10.5.0/03";

// #define OTA_BOOTLOADER "d2ccd8b68260859296c923437d702786"
#define RELEASES_HOST "iot.netgalleria.fi"
#define RELEASES_URL_BASE "/arska-install/releases.php?pre_releases=true"
#define VERSION_SEPARATOR "&version="

#define STR2(a) #a
#define STR(a) STR2(a)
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

const char *default_http_password PROGMEM = "arska";
const char *filename_config_in = "/cache/config_in.json";
const char *template_filename PROGMEM = "/data/templates.json";
const char *shadow_settings_filename PROGMEM = "/shadow_settings.json";

const char *ntp_server_1 PROGMEM = "europe.pool.ntp.org";
const char *ntp_server_2 PROGMEM = "time.google.com";
const char *ntp_server_3 PROGMEM = "time.windows.com";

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

time_t next_read_channels_stats_ts = 0;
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
struct hw_template_st
{
  int id;
  const char *name;
  uint8_t locked_channels;
  uint8_t relay_id[HW_TEMPLATE_GPIO_COUNT];
  uint8_t energy_meter_gpio;
  uint8_t uart_tx_gpio_unused;
  hw_io_struct hw_io;
};

// Target/rule row stucture, elements of target array in channel, stored in non-volatile memory
typedef struct
{
  statement_st statements[RULE_STATEMENTS_MAX];
  bool on;
  bool rule_active; // for showing if the rule is currently active, for tracing
#ifdef BATTERY_ENABLED
  uint8_t profile;
#endif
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
  bool is_up;                  //!< is channel currently up
  bool wannabe_up;             //!< should channel be switched up (when the time is right)
  bool default_state;          //!< channel up/down value if no rule matches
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
#ifdef BATTERY_ENABLED
  uint8_t profile;
  uint8_t wannabe_profile;
  uint8_t default_profile;
#endif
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
  int check_value;                       //!< version number of memory struct, if equals one in the eeprom, stored data can be directly used
  char wifi_ssid[MAX_ID_STR_LENGTH];     //!< WiFi SSID
  char wifi_password[MAX_ID_STR_LENGTH]; //!< WiFi password
  char http_username[MAX_ID_STR_LENGTH];
  char http_password[MAX_ID_STR_LENGTH];
  channel_struct ch[CHANNEL_COUNT];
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
  bool state;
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
  variable_st variables[VARIABLE_COUNT_TOTAL] = {{VARIABLE_PRICE, CONSTANT_TYPE_DEC1, 0}, {VARIABLE_PRICERANK_9, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE}, {VARIABLE_PRICERANK_24, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE}, {VARIABLE_PRICERANK_FIXED_24, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE}, {VARIABLE_PRICERANK_FIXED_8, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE}, {VARIABLE_PRICERANK_FIXED_8_BLOCKID, CONSTANT_TYPE_INT, CONSTANT_BITMASK_BLOCK8H}, {VARIABLE_PRICEAVG_9, CONSTANT_TYPE_DEC1}, {VARIABLE_PRICEAVG_24, CONSTANT_TYPE_DEC1}, {VARIABLE_PRICERATIO_9, CONSTANT_TYPE_DEC1}, {VARIABLE_PRICEDIFF_9, CONSTANT_TYPE_DEC1}, {VARIABLE_PRICEDIFF_24, CONSTANT_TYPE_DEC1}, {VARIABLE_PRICERATIO_24, CONSTANT_TYPE_DEC1}, {VARIABLE_PRICERATIO_FIXED_24, CONSTANT_TYPE_DEC1}, {VARIABLE_PVFORECAST_SUM24, CONSTANT_TYPE_DEC1}, {VARIABLE_PVFORECAST_VALUE24, CONSTANT_TYPE_DEC1}, {VARIABLE_PVFORECAST_AVGPRICE24, CONSTANT_TYPE_DEC1}, {VARIABLE_AVGPRICE24_EXCEEDS_CURRENT, CONSTANT_TYPE_DEC1}, {VARIABLE_PRICERANK_15_9, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE}, {VARIABLE_PRICERANK_15_24, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE}, {VARIABLE_PRICERANK_FIXED_15_24, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE}, {VARIABLE_PRICERANK_FIXED_15_8, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE}, {VARIABLE_PRICERANK_15_HOUR, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE}, {VARIABLE_OVERPRODUCTION, CONSTANT_TYPE_BOOLEAN_REVERSE_OK}, {VARIABLE_PRODUCTION_POWER, 0}, {VARIABLE_SELLING_POWER, 0, 0}, {VARIABLE_SELLING_ENERGY, 0, 0}, {VARIABLE_SELLING_POWER_NOW, 0, 0}, {VARIABLE_PRODUCTION_ENERGY, 0}, {VARIABLE_MM, CONSTANT_TYPE_CHAR_2, CONSTANT_BITMASK_MONTH}, {VARIABLE_MMDD, CONSTANT_TYPE_CHAR_4, 0}, {VARIABLE_WDAY, 0, CONSTANT_BITMASK_WEEKDAY}, {VARIABLE_HH, CONSTANT_TYPE_CHAR_2, CONSTANT_BITMASK_HOUR}, {VARIABLE_HHMM, CONSTANT_TYPE_CHAR_4, 0}, {VARIABLE_MINUTES, CONSTANT_TYPE_CHAR_2, 0}, {VARIABLE_DAYENERGY_FI, CONSTANT_TYPE_BOOLEAN_REVERSE_OK, 0}, {VARIABLE_WINTERDAY_FI, CONSTANT_TYPE_BOOLEAN_REVERSE_OK, 0}, {VARIABLE_SENSOR_1, CONSTANT_TYPE_DEC1, 0}, {VARIABLE_SENSOR_1 + 1, CONSTANT_TYPE_DEC1, 0}, {VARIABLE_SENSOR_1 + 2, CONSTANT_TYPE_DEC1, 0}, {VARIABLE_SENSOR_DIFF_1, CONSTANT_TYPE_DEC1, 0}, {VARIABLE_CHANNEL_UTIL_PERIOD, CONSTANT_TYPE_INT, 0}, {VARIABLE_CHANNEL_UTIL_8H, CONSTANT_TYPE_INT, 0}, {VARIABLE_CHANNEL_UTIL_24H, CONSTANT_TYPE_INT, 0}, {VARIABLE_CHANNEL_UTIL_BLOCK_M2_0, CONSTANT_TYPE_INT, 0}, {VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION, CONSTANT_TYPE_INT, 0}, {VARIABLE_SOLAR_MINUTES_TUNED, CONSTANT_TYPE_INT, 0}, {VARIABLE_SOLAR_PRODUCTION_ESTIMATE_PERIOD, CONSTANT_TYPE_INT, 0}, {VARIABLE_WIND_AVG_DAY1_FI, CONSTANT_TYPE_INT, 0}, {VARIABLE_WIND_AVG_DAY2_FI, CONSTANT_TYPE_INT, 0}, {VARIABLE_WIND_AVG_DAY1B_FI, CONSTANT_TYPE_INT, 0}, {VARIABLE_WIND_AVG_DAY2B_FI, CONSTANT_TYPE_INT, 0}, {VARIABLE_SOLAR_RANK_FIXED_24, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE}, {VARIABLE_LOADM_UTILIZED_POWER_PERIOD, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE}, {VARIABLE_SOC_BASE_0, CONSTANT_TYPE_INT, CONSTANT_BITMASK_NONE}, {VARIABLE_NET_ESTIMATE_SOURCE, CONSTANT_TYPE_INT, 0}, {VARIABLE_SELLING_ENERGY_ESTIMATE, CONSTANT_TYPE_INT, 0}};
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
  void set_state(int channel_idx, bool new_state);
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
void setInternalTime(uint64_t epoch, uint32_t us);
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
void setInternalTime(uint64_t epoch = 0, uint32_t us = 0)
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
void log_msg(uint8_t type, const char *msg, bool write_to_file = false, bool update_last_msg = true)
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
  char datebuff[35];
  bool fs_full = false;
  if (write_to_file && fs_mounted)
  {
    // delete log file if not enough space
    fs_full =  (FILESYSTEM.totalBytes() - FILESYSTEM.usedBytes() < 2048);
    File log_file = FILESYSTEM.open(debug_filename, fs_full ? FILE_WRITE:FILE_APPEND);

    if (!log_file)
    {
      Serial.println(F("Cannot open the log file."));
      return;
    }
    gmtime_r(&now, &tm_struct_g);
    sprintf(datebuff, "%04d-%02d-%02dT%02d:%02d:%02dZ (%lu)", tm_struct_g.tm_year + 1900, tm_struct_g.tm_mon + 1, tm_struct_g.tm_mday, tm_struct_g.tm_hour, tm_struct_g.tm_min, tm_struct_g.tm_sec, millis());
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
#define LED_TIMER_INTERVAL_US 100000 // 100ms

void led_write_color(bool show = true)
{
  // TODO: handle Shelly STATUS_LED_TYPE_RGB3_HIGHACTIVE_SHIFTREG, i.e. leds controlled by shiftreg (not gpio directly)
  //  experimental, blink led on HomeWizard P1 Meter when receiving data
  uint8_t element_val;
  uint8_t up_val;

  if (hw_templates[hw_template_idx].hw_io.status_led_type == STATUS_LED_TYPE_SINGLE_HIGHACTIVE && GPIO_IS_VALID_OUTPUT_GPIO(hw_templates[hw_template_idx].hw_io.status_led_ids[0]))
  {
    digitalWrite(hw_templates[hw_template_idx].hw_io.status_led_ids[0], show ? HIGH : LOW);
  }
  if (hw_templates[hw_template_idx].hw_io.status_led_type == STATUS_LED_TYPE_SINGLE_LOWACTIVE && GPIO_IS_VALID_OUTPUT_GPIO(hw_templates[hw_template_idx].hw_io.status_led_ids[0]))
  {
    digitalWrite(hw_templates[hw_template_idx].hw_io.status_led_ids[0], show ? LOW : HIGH);
  }
  else if (hw_templates[hw_template_idx].hw_io.status_led_type == STATUS_LED_TYPE_RGB3_HIGHACTIVE || hw_templates[hw_template_idx].hw_io.status_led_type == STATUS_LED_TYPE_RGB3_LOWACTIVE)
  {
    for (int rgb_idx = 0; rgb_idx < 3; rgb_idx++)
    {
      element_val = show ? led_rgb[rgb_idx] : 0;
      if (GPIO_IS_VALID_OUTPUT_GPIO(hw_templates[hw_template_idx].hw_io.status_led_ids[rgb_idx]))
      {
        up_val = (hw_templates[hw_template_idx].hw_io.status_led_type == STATUS_LED_TYPE_RGB3_HIGHACTIVE) ? HIGH : LOW;
        digitalWrite(hw_templates[hw_template_idx].hw_io.status_led_ids[rgb_idx], element_val > 0 ? up_val : (1 - up_val));
        //   Serial.printf("DEBUG led_write_color %d %d\n",hw_templates[hw_template_idx].hw_io.status_led_ids[i],(int)(element_val > 0 ? up_val : (1-up_val)));
      }
    }
  }
}

void led_set_color_rgb(byte r, byte g, byte b)
{
  led_rgb[0] = r;
  led_rgb[1] = g;
  led_rgb[2] = b;
  // Serial.printf("led_set_color_rgb %d, %d, %d\n", (int)r, (int)g, (int)b);
  led_write_color();
}

void IRAM_ATTR on_led_timer()
{
  int pattern_length = (int)log2(led_pattern) + 1;
  bool pattern_on = (led_tick_count_cyclic < pattern_length); // led pattern blinking during first ticks
  bool led_on = (1 == ((led_pattern >> led_tick_count_cyclic) & 1));

  if (pattern_on)
  {
    led_write_color(led_on); // led on
  }
  else if (!pattern_on && led_tick_count_cyclic == pattern_length)
  {
    led_write_color(false); // led off
  }
  led_tick_count_cyclic++;
  led_tick_count_cyclic = led_tick_count_cyclic % (pattern_length + led_noshow_ticks);
}

/**
 * @brief Set led blink pattern, pause and color
 *
 * @param r
 * @param g
 * @param b
 * @param show_ticks
 * @param pattern
 */

void set_led(byte r, byte g, byte b, int noshow_ticks, u32_t pattern)
{
  // Serial.printf("DEBUG set_led R %d, G %d, B %d\n",(int)r,(int)g,(int)b);
  led_set_color_rgb(r, g, b);
  led_pattern = pattern;
  led_noshow_ticks = noshow_ticks;
  // led_show_ticks = show_ticks;
  led_tick_count_cyclic = 0;
}

void set_led(byte color, int noshow_ticks, u32_t pattern)
{
  // Serial.printf("DEBUG set_led R %d, G %d, B %d\n",(int)r,(int)g,(int)b);
  set_led((color & RGB_RED) ? 255 : 0, (color & RGB_GREEN) ? 255 : 0, (color & RGB_BLUE) ? 255 : 0, noshow_ticks, pattern);
}

// check if reset button has pressed and for how long, act if needed
#ifdef RESET_BUTTON_ENABLED
uint32_t reset_button_push_started_ms;

void IRAM_ATTR check_reset_button()
{
  // reset buutton gpio defined in hardware template, skip if undefined, ski
  if (hw_templates[hw_template_idx].hw_io.reset_button_gpio == ID_NA)
  {
    return; // should not end up here if called from irq
  }

  int reset_button_current_state = digitalRead(hw_templates[hw_template_idx].hw_io.reset_button_gpio);

  // push, record start time
  if (reset_button_push_started_ms == 0 && reset_button_current_state != hw_templates[hw_template_idx].hw_io.reset_button_normal_state)
  {
    reset_button_push_started_ms = millis();
    Serial.println("DEBUG  check_reset_button pushed");
    return;
  }
  // release
  if (reset_button_push_started_ms > 0 && reset_button_current_state == hw_templates[hw_template_idx].hw_io.reset_button_normal_state)
  {
    // check how long was up
    if (millis() - reset_button_push_started_ms > 10000)
    {
      // reset and restart, we cannot do in the loop() - maybe not started yet

      led_set_color_rgb(255, 0, 0);
      reset_config();
      log_msg(MSG_TYPE_FATAL, "Resetting config due to user activity (settings/cmd/button).", true);
      writeToEEPROM();
      led_set_color_rgb(0, 0, 0);
      ESP.restart();
    }
    else if (millis() - reset_button_push_started_ms > 500) // was 5000
    {
      // restart
      led_set_color_rgb(0, 0, 255);
      todo_in_loop_restart = true;
    } // else do nothing, was up not long enough

    reset_button_push_started_ms = 0;
    Serial.println("DEBUG exiting check_reset_button");
  }
}
#endif

#ifdef HW_SHIFTREG_ENABLED
uint8_t register_out = 0;
/*
 * updateShiftRegister()
 */
void updateShiftRegister()
{
  if (!(hw_templates[hw_template_idx].hw_io.shiftreg_relay_output))
    return;

  // Sets the hw_io.rclk_gpio to low, hides register write results so far
  digitalWrite(hw_templates[hw_template_idx].hw_io.rclk_gpio, LOW);

  // Arduino 'shiftOut' to shift out contents of variable 'register_out' in the shift register
  shiftOut(hw_templates[hw_template_idx].hw_io.ser_gpio, hw_templates[hw_template_idx].hw_io.srclk_gpio, MSBFIRST, register_out);

  // hw_io.rclk_gpio high shows latest register content in the output pins
  digitalWrite(hw_templates[hw_template_idx].hw_io.rclk_gpio, HIGH); // makes changes visible to output

  Serial.printf("register_out %d\n", (int)register_out);
}
#endif // HW_SHIFTREG_ENABLED

#ifdef COOLINGEXPR_ENABLED
void cooling(uint8_t cool_down_to_f, uint32_t max_wait_ms);

/**
 * @brief Handles cool down to given temperature
 *
 * @param cool_down_to_f
 * @param max_wait_ms
 */
void cooling(uint8_t cool_down_to_f, uint32_t max_wait_ms)
{
  // TODO: check what to do with external relays when cooling..., now there is no changes during cooling period
  uint8_t cpu_temp_read;
  cooling_down_state = true; // global cooling state variable true,
  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
  {
    if (is_local_relay(s.ch[channel_idx].type))
    {
      relay_state_reapply_required[channel_idx] = true; // try to recover after cool down
      Serial.printf(PSTR("Taking local channel %d down for cooling.\n"), channel_idx);
      if (hw_template_idx > 0 && hw_templates[hw_template_idx].hw_io.shiftreg_relay_output)
      {
        if (s.ch[channel_idx].relay_id < MAX_REGISTER_BITS)
        {
          bitWrite(register_out, s.ch[channel_idx].relay_id, LOW);
          updateShiftRegister();
        }
      }
      else
      {
        if (test_set_gpio_pinmode(channel_idx, false))
          digitalWrite(s.ch[channel_idx].relay_id, LOW);
      }
    }
  }
  uint32_t wait_started = millis();
  log_msg(MSG_TYPE_FATAL, "Cooling down, all local relays switched off.", true);
  while (cpu_temp_f > cool_down_to_f)
  {
    io_tasks(STATE_COOLING);
    // Goes down for immediately if over PINIC limit or tried to cool down too long without success
    //  It is possible that temprature_sens_read() reading cannot go down without reset, so this would be the harder way
    if ((cpu_temp_f > COOLING_PANIC_SHUTDOWN_F) || ((millis() - wait_started) > max_wait_ms))
    {
      esp_sleep_enable_timer_wakeup(900 * 1000000ULL);
      log_msg(MSG_TYPE_FATAL, "HOT SHUTDOWN! Panic deep-sleep for 15 minutes cooling down period.", true);
      delay(1000);
      if (Serial)
        Serial.flush();
      esp_deep_sleep_start();
    }
    adc_power_acquire();
    delay(2000);
    cpu_temp_read = temprature_sens_read();
    adc_power_release();

    if (cpu_temp_read != 128)
    {
      Serial.printf("cooling(), temp %dF / %dC\n", (int)cpu_temp_f, (int)((cpu_temp_f - 32) * 5 / 9));
    }
    else
      Serial.println("cooling(), cannot read cpu temperature");

    delay(30000);
  }
  log_msg(MSG_TYPE_FATAL, "Recovering after cooling.", true);
  cooling_down_state = false;
  todo_in_loop_reapply_relay_states = true;
};

// Experimental device temperature measurent
uint8_t cpu_temp_read;
void measure_temperature_and_cool(uint8_t state)
{
  adc_power_acquire();
  cpu_temp_read = temprature_sens_read();
  adc_power_release();
  if (cpu_temp_read != 128) // 128 means no measured value
  {
    cpu_temp_f = cpu_temp_read;
    // DEBUG
    Serial.printf("io_tasks(), temp %dF / %dC\n", (int)cpu_temp_f, (int)((cpu_temp_f - 32) * 5 / 9));
    if (cpu_temp_f > COOLING_START_F && state != STATE_COOLING)
    { // avoid recursion
      cooling(COOLING_RECOVER_TO_F, 900000LU);
    }
  }
  else
    Serial.print(".");
  last_temp_read = millis();
}
#endif // COOLINGEXPR_ENABLED

uint8_t state_prev = STATE_NA;
void io_tasks(uint8_t state = STATE_NA)
{
  // #ifdef RESET_BUTTON_ENABLED
  //   check_reset_button();
  // #endif
  // experimental state color with homewizard, todo: other led types

#ifdef COOLINGEXPR_ENABLED
  // Temperature measurement (experimental)
  if (!cooling_down_state && (millis() - last_temp_read) > 30000) // 30 secs since last  measurement, which is quite long...
  {
    measure_temperature_and_cool(state);
  }
#endif // COOLINGEXPR_ENABLED

  if (state == STATE_NA || state_prev == state) // no change
  {
    return;
  }
  // else
  // Serial.printf("n%d",(int)state);

  if (hw_templates[hw_template_idx].hw_io.status_led_type == STATUS_LED_TYPE_RGB3_HIGHACTIVE || hw_templates[hw_template_idx].hw_io.status_led_type == STATUS_LED_TYPE_RGB3_LOWACTIVE || hw_templates[hw_template_idx].hw_io.status_led_type == STATUS_LED_TYPE_SINGLE_LOWACTIVE)
  {
    if (state == STATE_NONE)
      //  set_led(255, 255, 255, 50, LED_PATTERN_SHORT);
      set_led(RGB_GREEN, 50, LED_PATTERN_SHORT);
    else if (state == STATE_CONNECTING_WIFI)
      //  set_led(255, 255, 0, 9, LED_PATTERN_3SHORT);
      set_led(RGB_YELLOW, 9, LED_PATTERN_3SHORT);
    else if (state == STATE_PROCESSING)
      //  set_led(0, 255, 0, 9, LED_PATTERN_SHORT_LONG);
      set_led(RGB_WHITE, 9, LED_PATTERN_SHORT_LONG);
    else if (state == STATE_UPDATING)
      set_led(0, 255, 255, 4, LED_PATTERN_SHORT_2LONG);
    else if (!wifi_sta_connected) // Blue -AP mode.
      set_led(0, 0, 255, 15, LED_PATTERN_2SHORT);
  }
  state_prev = state;
  return;
};
// #endif // COOLINGEXPR_ENABLED

#ifdef INFLUX_REPORT_ENABLED
const char *influx_device_id_prefix PROGMEM = "arska-";
Point point_sensor_values("sensors");
Point point_period_avg("period_avg"); //!< Influx buffer
#endif

ChannelCounters ch_counters;
Variables::Variables()
{
  for (int variable_idx = 0; variable_idx < VARIABLE_COUNT_TOTAL; variable_idx++)
    variables[variable_idx].val_l = VARIABLE_LONG_UNKNOWN;

#ifdef STATUS_VARIABLES_ENABLED
  // Initiated channel status variables, WiP
  uint16_t variable_id = VARIABLE_CHANNEL_STATUS_BASE_0 + 1;
  for (int variable_idx = VARIABLE_COUNT; variable_idx < VARIABLE_COUNT_TOTAL; variable_idx++)
  {
    variables[variable_idx].id = variable_id++;
    variables[variable_idx].type = CONSTANT_TYPE_INT;
    variables[variable_idx].bitmask_config = CONSTANT_BITMASK_NONE;
    //  variables[variable_idx].val_l = VARIABLE_LONG_UNKNOWN;
  }
#endif
}
/**
 * @brief Rotates history variables value in the array to one index down, 0 earliest, MAX_HISTORY_PERIODS - 1 is current
 *
 */
void Variables::rotate_period()
{
  // rotate to variable history
  Serial.println("Variables::rotate_period");
  for (int v_idx = 0; v_idx < HISTORY_VARIABLE_COUNT; v_idx++)
  {
    variable_history[v_idx][MAX_HISTORY_PERIODS - 1] = this->get_l(history_variables[v_idx]);
    for (int h_idx = 0; (h_idx + 1) < MAX_HISTORY_PERIODS; h_idx++)
      variable_history[v_idx][h_idx] = variable_history[v_idx][h_idx + 1];
    if (history_variables[v_idx] != VARIABLE_SOC_BASE_0)    // init soc with last period value
      variable_history[v_idx][MAX_HISTORY_PERIODS - 1] = 0; // current period
  }
  this->set(VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION, 0L); // DO WE NEED THIS?
}

/**
 * @brief Returns true if variable is set e.g. then value is not VARIABLE_LONG_UNKNOWN
 *
 * @param id
 * @return true
 * @return false
 */
bool Variables::is_set(int id)
{
  int variable_idx = get_variable_index(id);
  if (variable_idx != -1)
  {
    return (variables[variable_idx].val_l != VARIABLE_LONG_UNKNOWN);
  }
  return false;
}
/**
 * @brief Set unconverted internal variable value
 *
 * @param id variable id
 * @param val_l variable unconverted internal value
 */
void Variables::set(int id, long val_l)
{
  int variable_idx = get_variable_index(id);
  if (variable_idx != -1)
  {
    variables[variable_idx].val_l = val_l;
    // update history
    int v_h_idx = get_variable_history_idx(id);
    if (v_h_idx != -1)
      variable_history[v_h_idx][MAX_HISTORY_PERIODS - 1] = val_l;
  }
}
/**
 * @brief Set variable unknown/not available
 *
 * @param id variable id
 */
void Variables::set_NA(int id)
{
  set(id, (long)VARIABLE_LONG_UNKNOWN);
}

/**
 * @brief Set variable value (float to be converted to internal value)
 *
 * @param id variable id
 * @param val_f variable float value
 */
void Variables::set(int id, float val_f)
{
  this->set(id, this->float_to_internal_l(id, val_f));
}

/**
 * @brief Get variable store value without conversions
 *
 * @param id
 * @return long
 */
long Variables::get_l(int id)
{
  int variable_idx = get_variable_index(id);
  if (variable_idx != -1)
  {
    return variables[variable_idx].val_l;
  }
  return -1;
}
/**
 * @brief Get variable store value without conversions, default value if undefined
 *
 * @param id
 * @param default_val
 * @return long
 */
long Variables::get_l(int id, long default_val)
{
  int variable_idx = get_variable_index(id);
  if (variable_idx != -1)
  {
    if (variables[variable_idx].val_l == VARIABLE_LONG_UNKNOWN)
      return default_val;
    else
      return variables[variable_idx].val_l;
  }
  return -1;
}

/**
 * @brief Converts/returns a float value to variable internal long value. Conversion depends on the variable
 *
 * @param id
 * @param val_float
 * @return long
 */
long Variables::float_to_internal_l(int id, float val_float)
{
  variable_st var;
  int variable_idx = get_variable_by_id(id, &var);
  float add_in_round = val_float < 0 ? -0.5 : 0.5;
  if (variable_idx != -1)
  {
    if (var.type < 10)
    {
      return (long)int(val_float * pow(10, var.type) + add_in_round);
    }
    else if ((var.type == CONSTANT_TYPE_CHAR_2) || (var.type == CONSTANT_TYPE_CHAR_4))
    {
      return (long)int(val_float + add_in_round);
    }
  }
  return -1;
}
//
/**
 * @brief Converts given value to float based on variable definition
 *
 * @param id
 * @param const_in
 * @return float
 */
/*
float Variables::const_to_float(int id, long const_in)
{
  variable_st var;
  if (var.type < 10)
  {
    return const_in / pow(10, var.type);
  }
  else if ((var.type == CONSTANT_TYPE_CHAR_2) || (var.type == CONSTANT_TYPE_CHAR_4))
  {
    return (float)const_in;
  }
  return -1;
}
*/
/**
 * @brief Returns variable value as string, format depends on variable type
 *
 * @param id
 * @param strbuff
 * @param use_overwrite_val
 * @param overwrite_val
 * @param buffer_length
 * @return int
 */
int Variables::to_str(int id, char *strbuff, bool use_overwrite_val, long overwrite_val, size_t buffer_length)
{
  variable_st var;
  int variable_idx = get_variable_by_id(id, &var);
  long val_l;

  if (variable_idx != -1)
  {
    if (use_overwrite_val)
      val_l = overwrite_val;
    else
      val_l = var.val_l;
    if (val_l == VARIABLE_LONG_UNKNOWN)
    {
      strncpy(strbuff, "null", buffer_length);
      return -1;
    }
    if (var.type < 10)
    {
      float val_f = val_l / pow(10, var.type);
      dtostrf(val_f, 1, var.type, strbuff);
      return strlen(strbuff);
    }
    else if (var.type == CONSTANT_TYPE_CHAR_4)
    {                                 // 4 char number, 0 padding, e.g. hhmm
                                      //   sprintf(strbuff, "%04ld", val_l);
      sprintf(strbuff, "%ld", val_l); // kokeiltu ilman paddingiä
      return strlen(strbuff);
    }
    else if (var.type == CONSTANT_TYPE_CHAR_2)
    { // 2 char number, 0 padding, e.g. hh

      sprintf(strbuff, "%ld", val_l); // kokeiltu ilman paddingiä
      return strlen(strbuff);
    }
    else if (var.type == CONSTANT_TYPE_BOOLEAN_NO_REVERSE || var.type == CONSTANT_TYPE_BOOLEAN_REVERSE_OK)
    {
      sprintf(strbuff, "%s", (var.val_l == 1) ? "true" : "false");
      return strlen(strbuff);
    }
  }
  strncpy(strbuff, "null", buffer_length);
  return -1;
}
/**
 * @brief Returns variable value as float.
 *
 * @param id
 * @return float
 */
float Variables::get_f(int id)
{
  variable_st var;
  int variable_idx = get_variable_by_id(id, &var);
  if (variable_idx != -1)
  {
    if (var.type < 10)
    {
      return (float)(var.val_l / pow(10, var.type));
    }
  }
  Serial.printf("get_f var with id %d not found.\n", id);
  return -1;
}
/**
 * @brief Returns variable index (variable_idx) for accessing directly the variable array.
 *
 * @param id
 * @return int
 */
int Variables::get_variable_index(int id)
{
  int var_count = (int)(sizeof(variables) / sizeof(variable_st));
  // Serial.printf("get_variable_index var_count: %d, ( %d /  %d ) \n",var_count,sizeof(variables),sizeof(variable_st));
  for (int variable_idx = 0; variable_idx < var_count; variable_idx++)
  {
    if (id == variables[variable_idx].id)
      return variable_idx;
  }
  return -1;
}

/**
 * @brief Returns variable index (idx) and copies variable content to given memory address
 *
 * @param id
 * @param variable
 * @return int
 */
int Variables::get_variable_by_id(int id, variable_st *variable)
{
  int variable_idx = get_variable_index(id);
  if (variable_idx != -1)
  {
    memcpy(variable, &variables[variable_idx], sizeof(variable_st));
    return variable_idx;
  }
  else
  {
    return -1;
  }
}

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

// TimeSeries pointed by prices used in calculations, by prices_in in price import, swapped when import ready
timeSeries prices1(0, 0, MAX_PRICE_PERIODS, PRICE_RESOLUTION_SEC, VARIABLE_LONG_UNKNOWN);
timeSeries prices2(0, 0, MAX_PRICE_PERIODS, PRICE_RESOLUTION_SEC, VARIABLE_LONG_UNKNOWN);
timeSeries *prices = &prices2;
timeSeries *prices_in = &prices1;
timeSeries *prices_tmp;

// Swap when new price info succesfully received
void swap_price_timeseries()
{
  Serial.printf(PSTR("DEBUG Swapping price series 0x%08x with incoming series 0x%08x\n"), prices, prices_in);
  prices_tmp = prices_in;
  prices_in = prices;
  prices = prices_tmp;
}

/**
 * @brief Returns start time of period of given time stamp (first second of an hour if 60 minutes netting period) ,
 *
 * @param ts
 * @return long
 */
time_t get_netting_period_start_time(time_t ts)
{
  return long(ts / (NETTING_PERIOD_SEC)) * (NETTING_PERIOD_SEC);
}

// experimental with channel_idx, resolve ch_counters reference
/**
 * @brief Return cumulative recorded history uptime minutes of given channel and nbr of history period
 *
 * @param channel_idx
 * @param periods
 * @return long
 */
long channel_history_cumulative_minutes(int channel_idx, int periods)
{
  time_t now_local = time(nullptr);
  time_t current_period_start_ts = get_netting_period_start_time(now_local);

  // u32_t util_history_pros_cum;
  u32_t history_cum_secs;
  // u32_t period_time_ts;
  time_t period_start = 0, period_end;
  u32_t periods_from_current;

  // ch_counters.update_utilization(channel_idx);
  ch_counters.update_times(channel_idx);

  // this period
  // period_time_ts = now_local - max(current_period_start_ts, processing_started_ts);
  history_cum_secs = ch_counters.get_period_uptime(channel_idx);

  for (int h_idx = MAX_HISTORY_PERIODS - 2; h_idx > MAX_HISTORY_PERIODS - periods - 1; h_idx--)
  {
    periods_from_current = MAX_HISTORY_PERIODS - 1 - h_idx;
    period_end = (current_period_start_ts - (periods_from_current - 1) * NETTING_PERIOD_SEC);

    period_start = max(processing_started_ts, (period_end - 3600));

    if (period_end < processing_started_ts) // not yet history from that
      continue;
    // period_time_ts = period_end - period_start;

    // util_history_pros_cum += channel_history[channel_idx][h_idx] * period_time_ts / 3600;
    history_cum_secs += channel_history_s[channel_idx][h_idx];
  }
  /*
  if (channel_idx == 0)
  { // debug
    Serial.printf("cumulative minutes: ch %d, periods %d, first period_start %lu, minutes %d\n", channel_idx, periods, period_start, (history_cum_secs + 30) / 60);
  }
  */
  return (long)((history_cum_secs + 30) / 60);
}

time_t get_block_start_ts(const time_t time)
{
  localtime_r(&time, &tm_struct_l);
  int block_start_before_this_idx = (24 + tm_struct_l.tm_hour - FIRST_BLOCK_START_HOUR) % DAY_BLOCK_SIZE_HOURS;
  return ((time / SECONDS_IN_HOUR) * SECONDS_IN_HOUR - block_start_before_this_idx * SECONDS_IN_HOUR);
}

/**
 * @brief Returns variable index (variable_idx) and copies variable content to given memory address based on variable id and channel idx
 *
 * @param id
 * @param variable
 * @param channel_idx
 * @return int
 */
int Variables::get_variable_by_id(int id, variable_st *variable, int channel_idx)
{
  int variable_idx = get_variable_index(id);
  int now_nth_period_in_block;

  if (variable_idx != -1)
  {
    memcpy(variable, &variables[variable_idx], sizeof(variable_st));

    // experimental channel variables
    if (id == VARIABLE_CHANNEL_UTIL_PERIOD)
    {
      variable->val_l = (long)(ch_counters.get_period_uptime(channel_idx) + 30) / 60;
    }
    else if (id == VARIABLE_CHANNEL_UTIL_8H) // update value for channel variables
    {                                        // 8h utilization
      variable->val_l = channel_history_cumulative_minutes(channel_idx, (8 * PERIODS_IN_HOUR));
    }
    else if (id == VARIABLE_CHANNEL_UTIL_24H) // update value for channel variables
    {                                         // 24h utilization
      variable->val_l = channel_history_cumulative_minutes(channel_idx, (24 * PERIODS_IN_HOUR));
    }
    /*   else if (VARIABLE_CHANNEL_UTIL_BLOCK_0 <= id && id <= VARIABLE_CHANNEL_UTIL_BLOCK_M2_0) //155 and 156 no in use, only 157
       //157 Channel uptime (minutes) during the current and two previous blocks
       {
         now_nth_period_in_hour = (current_period_start_ts - get_block_start_ts(current_period_start_ts)) / SECONDS_IN_HOUR;
       variable->val_l = channel_history_cumulative_minutes(channel_idx, now_nth_period_in_hour + (id - VARIABLE_CHANNEL_UTIL_BLOCK_0) * DAY_BLOCK_SIZE_HOURS); // this block hours + optional previous blocks
      }*/
    else if (id == VARIABLE_CHANNEL_UTIL_BLOCK_M2_0) // 157 Channel uptime (minutes) during the current and two previous blocks
    {
      now_nth_period_in_block = (current_period_start_ts - get_block_start_ts(current_period_start_ts)) / NETTING_PERIOD_SEC + 1;
      /* if (channel_idx == 0)
      { // DEBUG
        Serial.printf("VARIABLE_CHANNEL_UTIL_BLOCK_M2_0 now_nth_period_in_block %d, current_period_start_ts %lu, get_block_start_ts(current_period_start_ts) %lu\n", now_nth_period_in_block, current_period_start_ts, get_block_start_ts(current_period_start_ts));
      }
      */
      variable->val_l = channel_history_cumulative_minutes(channel_idx, now_nth_period_in_block + DAY_BLOCK_SIZE_PERIODS * 2); // this block hours + 2 previous blocks
    }
    else if (id == VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION)
    {
      uint32_t load_watt_seconds = 0;
      if (0 <= channel_idx)
      {
        ch_counters.update_times(channel_idx);
      }
      for (int channel_idx_local = 0; channel_idx_local < CHANNEL_COUNT; channel_idx_local++)
      {
        if (s.ch[channel_idx_local].type != 0) // do not count where no defined relay
          load_watt_seconds += ch_counters.get_period_uptime(channel_idx_local) * s.ch[channel_idx_local].load;
      }
      variable->val_l = (long)(load_watt_seconds / SECONDS_IN_HOUR);
      // update also to mem array for later use
      variables[variable_idx].val_l = variable->val_l;
    }

    return variable_idx;
  }
  else
  {
    return -1;
  }
}

/**
 * @brief Copies variable (given by idx/location index) content to given  memory address
 *
 * @param idx variable idx
 * @param variable memory pointer
 */
void Variables::get_variable_by_idx(int variable_idx, variable_st *variable)
{
  memcpy(variable, &variables[variable_idx], sizeof(variable_st));
}

/**
 * @brief Check if statement is true
 * @details  Checks current variable value with statement operatoe and constant value
 *
 * @param statement
 * @param default_value
 * @return true
 * @return false
 */
bool Variables::is_statement_true(statement_st *statement, bool default_value, int channel_idx)
{
  // kelaa operaattorit läpi, jos löytyy match niin etene sen kanssa, jos ei niin palauta default
  variable_st var;
  bool result = false;
  if (statement->variable_id == -1)
  {
    return default_value;
  }

  int variable_idx = get_variable_by_id(statement->variable_id, &var, channel_idx); // if channel variable, updates it
  if ((variable_idx == -1))
    return default_value;

  oper_st oper;
  for (int oper_idx = 0; oper_idx < OPER_COUNT; oper_idx++)
  {
    if (opers[oper_idx].id == statement->oper_id)
    {
      oper = opers[oper_idx];
      break;
    }
  }

  if (oper.multiselect)
  {
    int elem_count = variables[variable_idx].bitmask_config % 100;
    u_int32_t cur_idx_value;
    // hours are 0-indexed(range: 0..), the others 1-indexed (range: 1..)
    if (int(variables[variable_idx].bitmask_config / 100) == 3)
    {
      cur_idx_value = var.val_l;
    }
    else
    {
      cur_idx_value = var.val_l - 1;
    }
    for (int i = 0; (i < elem_count && i <= var.val_l); i++)
    {
      // 1) i:th bit in constant is set, i.e. i:th element (0-indexed) in the list would make condition true
      // 2) variable value is i
      if ((bitRead(statement->const_val, i) == 1) && (cur_idx_value == i))
      {
        //   Serial.printf("DEBUG variable %d multiselect match const_val %ld, cur_idx_value %ud, i %d\n", statement->variable_id, statement->const_val, cur_idx_value, i);
        return true;
      }
    }
    // Serial.printf("DEBUG variable %d NO multiselect match const_val %ld\n", statement->variable_id, statement->const_val);
    return false; // if oper is multiselect no other rule apply
  }

  if (oper.has_value) // check only if variable is defined
  {
    if (oper.reverse)
      return (var.val_l == VARIABLE_LONG_UNKNOWN);
    else
      return (var.val_l != VARIABLE_LONG_UNKNOWN);
  }

  // we want to have value, but it is undefined so return default
  if ((var.val_l == VARIABLE_LONG_UNKNOWN))
    return default_value;

  if (oper.boolean_only)
    result = (var.val_l == 1);
  else
  {
    // checking if variable value is equal to statement constant ,
    if (oper.eq && var.val_l == statement->const_val)
      result = true;
    // handles lest than, greater than...
    if (oper.gt && var.val_l > statement->const_val)
      result = true;
  }

  // finally optional reverse
  if (oper.reverse)
    result = !result;

  return result;
}

Variables vars;

ChannelCounters::ChannelCounters()
{
  init();
}
/**
 * @brief Initiate channle updatime counters
 *
 */
void ChannelCounters::init()
{
  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
  {
    channel_logs[channel_idx].off_time = 0;
    channel_logs[channel_idx].on_time = 0;
    channel_logs[channel_idx].state = s.ch[channel_idx].default_state; // assume that channels in default state
    channel_logs[channel_idx].this_state_started_period_ts = time(nullptr);
    channel_logs[channel_idx].this_state_started_epoch_ts = time(nullptr);
  }
}

time_t ChannelCounters::get_duration_in_this_state(int channel_idx)
{
  return (time(nullptr) - channel_logs[channel_idx].this_state_started_epoch_ts);
};
/**
 * @brief Updates channel utilization
 *
 * @param channel_idx
 */

/**
 * @brief Returns channel uptime in current period in minutes
 *
 * @param channel_idx
 * @return uint16_t
 */
uint16_t ChannelCounters::get_period_uptime(int channel_idx)
{
  update_times(channel_idx);
  return channel_logs[channel_idx].on_time;
}
/**
 * @brief Changing channel uptime counters to a new period. Updates influx buffer and rotates channel history logs.
 *
 * @param ts_report
 */
void ChannelCounters::new_log_period(time_t ts_report)
{
#ifdef INFLUX_REPORT_ENABLED
  // influx buffer
  if (!point_period_avg.hasTime())
    point_period_avg.setTime(ts_report);
  char field_name[10];
#endif
  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
  {
    update_times(channel_idx);

#ifdef INFLUX_REPORT_ENABLED
    snprintf(field_name, sizeof(field_name), "chup%d", channel_idx + 1);      // 1-indexed channel numbers in UI
    point_period_avg.addField(field_name, channel_logs[channel_idx].on_time); // now minutes
#endif

    // rotate to channel history
    // channel_history[channel_idx][MAX_HISTORY_PERIODS - 1] = (uint8_t)(utilization * 100 + 0.001);
    channel_history_s[channel_idx][MAX_HISTORY_PERIODS - 1] = channel_logs[channel_idx].on_time;
    for (int h_idx = 0; (h_idx + 1) < MAX_HISTORY_PERIODS; h_idx++)
    {
      channel_history_s[channel_idx][h_idx] = channel_history_s[channel_idx][h_idx + 1];
    }
    channel_history_s[channel_idx][MAX_HISTORY_PERIODS - 1] = 0;
  }
  // then reset this period time counters
  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
  {
    channel_logs[channel_idx].off_time = 0;
    channel_logs[channel_idx].on_time = 0;
    channel_logs[channel_idx].this_state_started_period_ts = time(nullptr);
  }
  yield();

  // write buffer
}

/**
 * @brief Updates channel state and updates channel utilization.
 *
 * @param channel_idx
 * @param new_state
 */
void ChannelCounters::update_times(int channel_idx) // no state change, just update times
{
  if (channel_idx < 0) // should not happen
    return;
  int previous_state_duration = (time(nullptr) - channel_logs[channel_idx].this_state_started_period_ts);
  if (channel_logs[channel_idx].state)
    channel_logs[channel_idx].on_time += previous_state_duration;
  else
    channel_logs[channel_idx].off_time += previous_state_duration;
  channel_logs[channel_idx].this_state_started_period_ts = time(nullptr);
}

void ChannelCounters::set_state(int channel_idx, bool new_state)
{
  update_times(channel_idx);
  if (channel_logs[channel_idx].state != new_state)
  {
    channel_logs[channel_idx].state = new_state;
    channel_logs[channel_idx].this_state_started_epoch_ts = time(nullptr);
  }
}
#ifdef INFLUX_REPORT_ENABLED
/**
 * @brief Add time-series point values to buffer for later database insert
 *
 * @param ts timestamp written to buffer point
 */
void add_period_variables_to_influx_buffer(time_t ts_report)
{
  point_period_avg.setTime(ts_report);
  Serial.printf("add_period_variables_to_influx_buffer ts_report %lu\n", ts_report);

  // remove?
  if (vars.is_set(VARIABLE_PRODUCTION_POWER))
    point_period_avg.addField("productionW", vars.get_f(VARIABLE_PRODUCTION_POWER));

  if (vars.is_set(VARIABLE_PRODUCTION_ENERGY))
    point_period_avg.addField("productionWh", vars.get_f(VARIABLE_PRODUCTION_ENERGY));

  // remove?
  if (vars.is_set(VARIABLE_SELLING_POWER))
    point_period_avg.addField("sellingW", vars.get_f(VARIABLE_SELLING_POWER));

  if (vars.is_set(VARIABLE_SELLING_ENERGY))
    point_period_avg.addField("sellingWh", vars.get_f(VARIABLE_SELLING_ENERGY));
}
/**
 * @brief Writes Influx point buffer to the server
 *
 * @param ifclient
 * @param point_buffer
 * @return true
 * @return false
 */
bool write_point_buffer_influx(InfluxDBClient *ifclient, Point *point_buffer)
{
  Serial.println(F("Starting write_point_buffer_influx"));
  bool write_ok = true;
  if (!point_buffer->hasTime())
  {
    point_buffer->setTime(time(nullptr));
  }

  if (point_buffer->hasFields())
  {
    if (!point_buffer->hasTags())
      point_buffer->addTag("device", String(influx_device_id_prefix) + wifi_mac_short);

    Serial.print("Writing: ");
    Serial.println(ifclient->pointToLineProtocol(*point_buffer));

    // Write point
    write_ok = ifclient->writePoint(*point_buffer);
    if (!write_ok)
    {
      Serial.print(F("InfluxDB write failed: "));
      Serial.println(ifclient->getLastErrorMessage());
    }

    point_buffer->clearFields();
    //  Serial.println("clearFields ok");
  }
  return write_ok;
}

/**
 * @brief Writes Influx data to specified server. Calls write_point_buffer_influx
 *
 * @return true if successful
 * @return false if not successful
 */

bool write_buffer_to_influx()
{

  // probably invalid parameters
  if (((strstr(s.influx_url, "http") - s.influx_url) != 0) || strlen(s.influx_org) < 5 || strlen(s.influx_token) < 5 || strlen(s.influx_bucket) < 1)
  {
    Serial.println(F("Skipping influx write: invalid or missing parameters."));
    return false;
  }

  InfluxDBClient ifclient(s.influx_url, s.influx_org, s.influx_bucket, s.influx_token);
  ifclient.setInsecure(true); // TODO: cert handling

  // ifclient.setWriteOptions(WriteOptions().writePrecision(WritePrecision::S)); // set time precision to seconds
  ifclient.setWriteOptions(WriteOptions().writePrecision(WritePrecision::S).batchSize(2).bufferSize(2));

  ifclient.setHTTPOptions(HTTPOptions().connectionReuse(true));

  bool influx_write_ok = write_point_buffer_influx(&ifclient, &point_period_avg);
  if (!influx_write_ok)
    return false;

// add current debug and sensor values to the buffer and write later them
#ifdef DEBUG_MODE_ENABLED
  point_sensor_values.addField("uptime", (long)(millis() / 1000));
#endif

// add sensor values to influx update
#ifdef SENSOR_DS18B20_ENABLED
  char field_name[10];
  for (int j = 0; j < sensor_count; j++)
  {
    if (vars.is_set(VARIABLE_SENSOR_1 + j))
    {
      snprintf(field_name, sizeof(field_name), "sensor%i", j + 1);
      point_sensor_values.addField(field_name, vars.get_f(VARIABLE_SENSOR_1 + j));
    }
  }
#endif
  influx_write_ok = write_point_buffer_influx(&ifclient, &point_sensor_values);

  ifclient.flushBuffer();
  return influx_write_ok; //
}

/**
 * @brief Updates new price data to the Influx server
 *
 * @return true
 * @return false
 */
bool update_prices_to_influx()
{
  long current_price;
  // int resolution_secs;
  bool write_ok;
  time_t last_price_in_file_ts;
  String last_price_in_db;
  bool db_price_found;
  char datebuff[30];

  // Missing or invalid parameters
  if (((strstr(s.influx_url, "http") - s.influx_url) != 0) || strlen(s.influx_org) < 5 || strlen(s.influx_token) < 5 || strlen(s.influx_bucket) < 1)
  {
    //  Serial.println(F("write_buffer_to_influx: invalid or missing parameters."));
    return false;
  }
  yield();

  String query = "from(bucket: \"" + String(s.influx_bucket) + "\") |> range(start: -1d, stop: 2d) |> filter(fn: (r) => r._measurement == \"period_price\" )|> filter(fn: (r) => r[\"_field\"] == \"price\") ";
  query += "  |> keep(columns: [\"_time\"]) |> last(column: \"_time\")";

  InfluxDBClient ifclient(s.influx_url, s.influx_org, s.influx_bucket, s.influx_token);
  ifclient.setInsecure(true); // TODO: cert handling

  Serial.println(query);
  // Send query to the server and get result
  FluxQueryResult result = ifclient.query(query);
  if (result.next())
  {
    FluxDateTime max_price_time = result.getValueByName("_time").getDateTime();
    Serial.print("max_price_time:");
    Serial.println(max_price_time.getRawValue());
    last_price_in_db = max_price_time.getRawValue();
    db_price_found = true;
  }
  else
  {
    Serial.println("no result.next()");
    db_price_found = false;
  }

  last_price_in_file_ts = prices_record_start + (PRICE_RESOLUTION_SEC * (MAX_PRICE_PERIODS - 1));

  ts_to_date_str(&last_price_in_file_ts, datebuff);

  Serial.print("Last ts in memory");
  Serial.println(datebuff);

  if (db_price_found)
  {
    if (last_price_in_db.equals(datebuff))
    {
      Serial.print("Last ts in the file equal one in the influxdb");
      return false;
    }
    if (last_price_in_db > String(datebuff))
    {
      Serial.print("Last ts in the file greater than one in the influxdb");
      return false;
    }
    else
    {
      Serial.print("We have new prices to write to influx db. ");
    }
  }

  ifclient.setWriteOptions(WriteOptions().writePrecision(WritePrecision::S).batchSize(12).bufferSize(24));
  ifclient.setHTTPOptions(HTTPOptions().connectionReuse(true));

  if (ifclient.isBufferEmpty())
    Serial.print("isBufferEmpty yes ");
  else
    Serial.print("isBufferEmpty no ");

  Point point_period_price("period_price");

  for (time_t current_period_start_ts = prices->start(); current_period_start_ts <= prices->end(); current_period_start_ts += prices->resolution_sec())
  {
    yield();
    //  Serial.printf("DEBUG current_period_start_ts %lu \n",current_period_start_ts);

    ts_to_date_str(&current_period_start_ts, datebuff);

    if (!(last_price_in_db < String(datebuff))) // already in the influxDb
      continue;

    current_price = (long)prices->get(current_period_start_ts);

    Serial.println(current_price);
    if (current_price != VARIABLE_LONG_UNKNOWN) // do not write undefined values
    {
      point_period_price.addField("price", (float)(current_price / 1000.0));
      point_period_price.setTime(current_period_start_ts);
      Serial.print("Writing: ");
      Serial.println(ifclient.pointToLineProtocol(point_period_price));
      // Write point
      write_ok = ifclient.writePoint(point_period_price);
      Serial.println(write_ok ? "write_ok" : "write not ok");
      point_period_price.clearFields();
    }
    else
      break; // do not continue pushing stuff to influx
  }

  ifclient.flushBuffer();
  delay(100);

  if (!ifclient.flushBuffer())
  {
    Serial.print("InfluxDB flush failed: ");
    Serial.println(ifclient.getLastErrorMessage());
    Serial.print("Full buffer: ");
    Serial.println(ifclient.isBufferFull() ? "Yes" : "No");
    return false;
  }
  return true;
}
#endif // inlflux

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
  if (serial_command_state <= SERIAL_COMMAND_STATE_WAITWIFIPWD & !wifi_sta_connected)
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

#ifdef SENSOR_DS18B20_ENABLED

/**
 * @brief Print (debug)  onewire (DS18B20 sensor) address
 *
 * @param deviceAddress
 */
void print_onewire_address(DeviceAddress deviceAddress)
{
  for (uint8_t i = 0; i < 8; i++)
  {
    if (deviceAddress[i] < 16)
      Serial.print("0");
    Serial.print(deviceAddress[i], HEX);
  }
}

/**
 * @brief Scan onewire sensors
 *
 * @return true if any sensors found
 * @return false
 */
bool scan_sensors()
{
  DeviceAddress device_address;
  int j;
  bool sensor_already_listed;
  int first_free_slot;

  sensors.begin(); // initiate bus
  delay(2000);     // let the sensors settle

  sensor_count = min(sensors.getDeviceCount(), (uint8_t)MAX_DS18B20_SENSORS);
  Serial.printf(PSTR("Scanning sensors, sensor_count:%d\n"), sensor_count);
  if (sensor_count == 0)
  {
    log_msg(MSG_TYPE_WARN, "No sensors found.", true);
  }
  else
  {
    snprintf(error_msg_buf, sizeof(error_msg_buf), "Found %d sensors", sensor_count);
    log_msg(MSG_TYPE_INFO, error_msg_buf, true);
  }

  sensors.requestTemperatures();
  delay(50);

  // clear first nonexistent sensors
  for (j = 0; j < MAX_DS18B20_SENSORS; j++)
  {
    if (s.sensors[j].address[0] != 0)
    {
      if (sensors.getTemp(s.sensors[j].address) != DEVICE_DISCONNECTED_RAW)
      { // still online?
        Serial.println(sensors.getTemp(s.sensors[j].address));
        print_onewire_address(s.sensors[j].address);
        Serial.printf(PSTR(" still online in slot %d\n"), j);
        continue;
      }
    }
    // Serial.printf(PSTR("DEBUG: scan_sensors, slot %d cleared\n"), j);
    memset(s.sensors[j].address, 0, sizeof(DeviceAddress));
    strncpy(s.sensors[j].id_str, "-", sizeof(s.sensors[j].id_str));
  }

  for (j = 0; j < sensor_count; j++)
  {
    if (sensors.getAddress(device_address, j)) // there is a sensor with this idx
    {
      sensor_already_listed = false;
      for (int k = 0; k < MAX_DS18B20_SENSORS; k++)
      {
        // verify that this is working
        if (memcmp(device_address, s.sensors[k].address, sizeof(device_address)) == 0)
        {
          sensor_already_listed = true;
          print_onewire_address(device_address);
          Serial.printf("DEBUG:  %02X == %02X\n", (int)device_address[1], (int)s.sensors[k].address[1]);
          Serial.printf("DEBUG: sensor_already_listed in slot %d\n", k);
          break;
        }
        else
        {
          print_onewire_address(device_address);
          Serial.printf("DEBUG:  %02X <> %042\n", (int)device_address[1], (int)s.sensors[k].address[1]);
        }
      }
      if (!sensor_already_listed)
      {
        first_free_slot = MAX_DS18B20_SENSORS;
        for (int l = 0; l < MAX_DS18B20_SENSORS; l++)
        {
          if (s.sensors[l].address[0] == 0)
          {
            first_free_slot = l;
            break;
          }
        }
        if (first_free_slot < MAX_DS18B20_SENSORS)
        { // now we have a slot for the sensor just found
          Serial.printf("DEBUG: new sensor to slot slot %d\n", first_free_slot);
          memcpy(s.sensors[first_free_slot].address, device_address, sizeof(device_address));
          printf(s.sensors[first_free_slot].id_str, "sensor %d", j + 1);
        }
        else
          break; // no more free slots, no reason to loop
      }
    }
  }
  Serial.println("DEBUG AFTER SCAN:");
  for (int k = 0; k < MAX_DS18B20_SENSORS; k++)
  {
    print_onewire_address(s.sensors[k].address);
    Serial.printf("sensor %d \n", k);
  }
  return true;
}

#define MINUTES_BETWEEN_SENSOR_READS 2
/**
 * @brief Read DS18B20 sensor values.
 *
 * @return true
 * @return false
 */
bool read_ds18b20_sensors()
{
  // temperature_updated_ts PROCESS_INTERVAL_SECS
  yield();
  if (sensor_count == 0)
    return false;

  if ((time(nullptr) % MINUTES_BETWEEN_SENSOR_READS) != 0) // read once in two minutes, experimental
    return false;

  Serial.printf(PSTR("Starting read_ds18b20_sensors, sensor_count: %d\n"), sensor_count);
  DeviceAddress device_address;
  sensors.requestTemperatures();
  delay(150);
  int32_t temp_raw;
  float temp_c;

  // Loop through each device, print out temperature data
  int j;
  for (j = 0; j < MAX_DS18B20_SENSORS; j++)
  {
    // Get the  address
    if (s.sensors[j].address != 0)
    {
      memcpy(device_address, s.sensors[j].address, sizeof(device_address));
      temp_raw = sensors.getTemp(s.sensors[j].address);
      if (temp_raw != DEVICE_DISCONNECTED_RAW)
      {
        temp_c = sensors.rawToCelsius(temp_raw);

        Serial.printf("Sensor %d, temp C: %f\n", j, temp_c);
        vars.set(VARIABLE_SENSOR_1 + j, temp_c);
        temperature_updated_ts = time(nullptr); // TODO: per sensor?
      }
      else
      { //

        if ((time(nullptr) - temperature_updated_ts) < SENSOR_VALUE_EXPIRE_TIME)
        {
          vars.set_NA(VARIABLE_SENSOR_1 + j);
        }
      }
    }
    else
    {
      Serial.printf("DEBUG Sensor %d, no address\n", j);
      vars.set_NA(VARIABLE_SENSOR_1 + j);
    }
  }
  // experimental temperature difference between sensor 1 and sensor 2
  if (vars.is_set(VARIABLE_SENSOR_1) && vars.is_set(VARIABLE_SENSOR_1 + 1))
  {
    vars.set(VARIABLE_SENSOR_DIFF_1, vars.get_l(VARIABLE_SENSOR_1) - vars.get_l(VARIABLE_SENSOR_1 + 1));
  }
  else
  {
    vars.set_NA(VARIABLE_SENSOR_DIFF_1);
  }

  return true;
}

#endif

#define RESTART_AFTER_LAST_OK_METER_READ 18000 //!< If all energy meter readings are failed within this period, restart the device
#define WARNING_AFTER_FAILED_READING_SECS 240  //!< If all energy/production meter readings are failed within this period, log/react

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

bool wg_handshake(bool force_reconnect = true)
{
  if (!wifi_sta_connected)
  {
    wg_status = REMOTE_STATUS_NO_INTERNET;
    return false;
  }

  if (strlen(s.wg_private_key) < 44)
  {
    return false;
    wg_status = REMOTE_STATUS_INVALID_PARAMS;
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
    Serial.printf("DEBUG %lu first succesful measurement since boot, record only initial values", time(nullptr));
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
    Serial.printf("DEBUG  %lu: Anomaly in energy_meter_period_netin: latest in, latest out, period start in,  period start out: ", time(nullptr));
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

#define METER_HAN_CRC_ENABLED // Not all telegrams have CRC and there can be different functions/implementations for CRC
#ifdef METER_HAN_CRC_ENABLED
// #pragma message("Experimental METER_HAN_CRC_ENABLED")

// CRC16-ARC, CRC-16-IBM calculation
uint16_t calculate_crc16_arc(const uint8_t *data, size_t length)
{
  uint16_t crc = 0x0000; // Initial value for CRC16-ARC
  for (size_t i = 0; i < length; i++)
  {
    crc ^= data[i];
    for (uint8_t j = 0; j < 8; j++)
    {
      if (crc & 0x0001)
      {
        crc = (crc >> 1) ^ 0xA001; // CRC-16/ARC polynomial (0x8005 reversed)
      }
      else
      {
        crc >>= 1;
      }
    }
  }
  return crc;
}

bool check_telegram_crc(const char *telegram)
{
  const char *excl = strchr(telegram, '!');
  if (!excl)
  {
    Serial.println("End '!' not found");
    return false;
  }

  // Find position of CRC (assumes exactly 4 hex chars follow the '!')
  const char *crcStart = excl + 1;
  if (strlen(crcStart) < 4)
  {
    Serial.println("CRC not found after '!'");
    return false;
  }

  // Parse expected CRC (4 hex digits after '!')
  char crcHex[5] = {0};
  strncpy(crcHex, crcStart, 4);
  uint16_t expectedCRC = (uint16_t)strtol(crcHex, NULL, 16);

  // Calculate CRC for everything up to and including '!'
  size_t telegramLength = excl - telegram + 1;
  uint16_t calculatedCRC = calculate_crc16_arc((const uint8_t *)telegram, telegramLength);

  if (expectedCRC != calculatedCRC)
  {
    Serial.printf("Expected CRC: 0x%04X (%s), length %u\n", expectedCRC, crcHex, telegramLength);
    Serial.printf("Calculated CRC: 0x%04X\n", calculatedCRC);
    /*
    #pragma message("EXTENSIVE CRC DEBUG, REMOVE IN PRODUCTION")

        Serial.println(telegram);
        for (int i = 0; i < telegramLength; i++)
        {
          Serial.printf(" %02X", telegram[i]);
        }

        Serial.println();
        */
  }

  yield();
  return expectedCRC == calculatedCRC;
}

#endif

#ifdef METER_HAN_ENABLED

uint32_t time_corrected_last_ms = 0;
// timestamp of last received time correction from HAN P1 direct
#define CORRECTION_DURATION_MINIMUM_HAN_MS (3600 * 1000 * 8) // once on 8 hours (if no correction from sntp)

//  Char array based replacing String input version
bool get_han_ts(const char *strp, time_t *returned)
{
  if (strncmp(strp, "0-0:1.0.0(", 10) != 0)
    return false;

  int32_t tz_secs = 3600; // CET, EET supported
  if (strcmp("EET", s.timezone) == 0)
    tz_secs = 7200;

  // Serial.print("ts:");
  int splitted[6];
  for (int i = 0; i < 6; i++) // date & time elements year, month, day, hour, minute,second
  {
    splitted[i] = (*(strp + 10 + i * 2) - '0') * 10 + (*(strp + 11 + i * 2) - '0'); // strp->substring(10 + i * 2, 12 + i * 2).toInt();
  }
  *returned = getTimestamp(2000 + splitted[0], splitted[1], splitted[2], splitted[3], splitted[4], splitted[5]) - tz_secs;

  // assume that we get clock from direct connection
  if (s.energy_meter_type == ENERGYM_HAN_DIRECT && *returned > ACCEPTED_TIMESTAMP_MINIMUM && (time(nullptr) < ACCEPTED_TIMESTAMP_MINIMUM || (millis() - time_corrected_last_ms > CORRECTION_DURATION_MINIMUM_HAN_MS)))
  {
    Serial.println("get_han_ts: set internal clock:");
    Serial.println(*returned);
    setInternalTime(*returned);
    time_corrected_last_ms = millis();
#ifdef RTC_PCF8563_ENABLED
    if (rtc_found)
    {
      todo_in_loop_save_time_to_rtc = true;
    }
#endif
  }
  time_t ts_age_s = time(nullptr) - (*returned);
  // Serial.printf("han_ts: %ld, ts: %ld , %ld s ago\n", (time_t)(*returned), time(nullptr), ts_age_s);
  // experimental, try to adjust polling time to meter updates, could be removed, does not work well if meter and mcuu times are not in sync
  if ((energy_meter_read_ok_count % 2 == 0) && s.energy_meter_type == ENERGYM_HAN_WIFI & (ts_age_s > 2))
  {
    next_energy_meter_read_ts -= 1;
    Serial.println("Tuning polling time ***.");
  }
  return true;
}

//  Char array based replacing String input version
//  TODO: would sscanf make this simpler, e.g. sscanf(line, "1-0:1.7.0(%lf", returned); // lisäksi kW/kVAr -tunnistus - joutuis konkatenoimaan stringin eli ei välttöämättä parempi

bool get_han_dbl(const char *rowp, const char *obis_code, double *returned)
{
  int factor_w;
  if (strstr(rowp, obis_code) == NULL)
    return false;
  char *vs = strchr(rowp, '(');
  char *va = strchr(rowp, '*');

  // check OBIS basic format
  if (vs == NULL || va == NULL || strchr(rowp, ')') == NULL)
    return false;
  if (strstr(rowp, "*kW") != NULL)
  {
    factor_w = 1000;
    //   Serial.print("*kW");
    //   Serial.println(strstr(rowp, "*kW"));
  }
  else
  {
    factor_w = 1;
  }
  *va = 0; // null terminate where number ends
  *returned = (float)(atof((vs + 1)) * factor_w);
  // Serial.printf("Read han %s -> %s: ",rowp, obis_code);
  // Serial.println(*returned);
  return true;
}

#ifdef METER_HAN_DIRECT_ENABLED
#define HAN_P1_SERIAL Serial1

/**
 * @brief Parses given string to a memory variable if OBIS code in the string matches
 *
 * @param row_in_p
 * @return true
 * @return false
 */

//  Char array based replacing String input version

time_t han_buffer_ts; //-> energy_meter_ts_latest
#define HAN_DBL_VALUECOUNT_MAX 7
#define HAN_DBL_OBIS_CURR_L3 6 // index of L3 current obis, used to detect if 3 phase meter
double han_buffer_value[HAN_DBL_VALUECOUNT_MAX];

const char *han_dbl_obis_codes[] = {
    "1-0:1.7.0",  // Active power import, energy_meter_power_latest_in
    "1-0:2.7.0",  // Active power export, energy_meter_power_latest_out
    "1-0:1.8.0",  // Active energy import, cumulative total, energy_meter_cumulative_latest_in_vol
    "1-0:2.8.0",  // Active energy export, cumulative total, energy_meter_cumulative_latest_out_vol
    "1-0:31.7.0", // Phase current L1, energy_meter_current_latest[0]
    "1-0:51.7.0", // Phase current L2, energy_meter_current_latest[1]
    "1-0:71.7.0", // Phase current L3, energy_meter_current_latest[2]
};

bool parse_han_row(const char *row_in_p, bool *three_phase_detected)
{
  //  Serial.println(row_in_p);
  // return if time obis code found in the row
  // Date and time stamp
  if (strncmp(row_in_p, "!", 1) == 0)
  {
    Serial.println(row_in_p);
    return false;
  }
  if ((strncmp(row_in_p, "0-0:1.0.0(", 10) == 0) && get_han_ts(row_in_p, &han_buffer_ts))
  {
    return true;
  }

  // Other rows than timestamp should start with "1-0:"
  if (strncmp(row_in_p, "1-0:", 4) != 0)
  {
    Serial.println("no 1-0:");

    return false;
  }

  for (int i = 0; i < HAN_DBL_VALUECOUNT_MAX; i++)
  {
    //  Serial.printf("Testing %s in %s\n", han_dbl_obis_codes[i], row_in_p);
    if (get_han_dbl(row_in_p, han_dbl_obis_codes[i], &han_buffer_value[i]))
    {

      if (i == HAN_DBL_OBIS_CURR_L3)
      {
        *three_phase_detected = true;
      }
      //   Serial.printf("Found code %s %f\n", han_dbl_obis_codes[i], (float)han_buffer_value[i]);
      return true;
    }
  }
  return false;
}

// global variable to save stack space, Aidon  max about 30 chars/row
#define ROW_BUFFER_LENGTH 50
char row_buffer[ROW_BUFFER_LENGTH];
// static uint16_t han_direct_error_count = 0;
static int han_value_count = 0;
static uint32_t han_telegram_count = 0;
static int han_telegram_error_crc_count = 0;

size_t han_received_chars;
size_t han_available_bytes;

#define EXTENDED_HAN_LOGGING_NOT // extra logging

#define HAN_BUFFER_SIZE 1024
#define HAN_VALUES_EXPECTED_PHASE1 6
#define HAN_VALUES_EXPECTED_PHASE3 8

volatile size_t hanIndex = 0;
char han_message_buffer[HAN_BUFFER_SIZE]; // write in isr, process  in parse_han_message()
volatile bool todo_in_loop_parse_han_message = false;
volatile bool han_read_busy = false; // lock writing in isr if busy
volatile unsigned han_telegram_received_ms = 0;

#define HAN_READ_IN_LOOP
volatile bool todo_in_loop_read_han_message = false;

#ifdef HAN_READ_IN_LOOP
void IRAM_ATTR receive_energy_meter_han_triggered()
{
  todo_in_loop_read_han_message = true;
}

#endif

volatile int last_han_buffer_cleanup = 0;

void IRAM_ATTR receive_energy_meter_han_direct_2()
{
  //  ets_printf("receive_energy_meter_han_direct_2 %lu\n",han_telegram_count);
  delay(100); // there should be some delay to fill the buffer, shouldn´t there...
  han_available_bytes = HAN_P1_SERIAL.available();

  if (han_available_bytes < 200 || han_read_busy)
  {
    while (HAN_P1_SERIAL.available()) // skip the message and empty the UART buffer to get next irq
    {
      HAN_P1_SERIAL.read();
    }
    return;
  }

  hanIndex = 0;
  while (HAN_P1_SERIAL.available())
  {
    char c = HAN_P1_SERIAL.read();
    if (hanIndex < HAN_BUFFER_SIZE - 2)
    {
      han_message_buffer[hanIndex++] = c;
    }
  }
  han_message_buffer[hanIndex] = '\0'; // Null-terminate safely

  han_telegram_received_ms = millis();

  // todo_in_loop_parse_han_message = true;

  // WiP
#ifdef HAN_READ_IN_LOOP
  // we are called from loop() so no more queueing
  if (parse_han_message())
  {
    process_energy_meter_readings(); //
  }
#else
  todo_in_loop_parse_han_message = true;
#endif

  // ets_printf("receive_energy_meter_han_direct_2 end\n");
  /*
  #pragma message("Testing random errors, REMOVE IN PRODUCTION")
    if ((int)random(1, 200) == 1)
    {
      han_message_buffer[random(1, hanIndex)] = random(32, 64);
    };
    */
}

// Utility for reading buffer char array as Stream
class CharArrayStream
{
public:
  CharArrayStream(const char *buffer, size_t length)
      : _buffer(buffer), _length(length), _pos(0) {}
  bool available() { return _pos < _length; }

  size_t readBytesUntil(char terminator, char *dest, size_t maxLen)
  {
    size_t count = 0;
    while (_pos < _length && count < maxLen)
    {
      char c = _buffer[_pos++];
      if (c == terminator)
        break;
      dest[count++] = c;
    }
    return count;
  }

private:
  const char *_buffer;
  size_t _length;
  size_t _pos;
};

bool parse_han_message() // direct
{
  han_value_count = 0;
  bool three_phase_detected = false;
  yield();
  han_telegram_count++;

  han_read_busy = true; // skip writing from ISR to the buffer

#ifdef METER_HAN_CRC_ENABLED
  // this should be conditional / paraetrized, because crc type varies and crc can be missing
  if (s.energy_meter_check_type == ENERGYM_CHECK_HAN_CRC16_ARC)
  {
    if (check_telegram_crc(han_message_buffer))
    {
      //  Serial.println("✅ CRC is valid");
      ;
    }
    else
    {
      han_telegram_error_crc_count++;
      Serial.println("❌ CRC mismatch");
      // log_msg(MSG_TYPE_WARN, "HAN P1 message CRC check failed");
      han_read_busy = false; // release read "lock"
      return false;
    }
  }
#endif

  CharArrayStream han_msg_stream(han_message_buffer, strlen(han_message_buffer));

  while (han_msg_stream.available())
  {
    yield();
    han_received_chars = han_msg_stream.readBytesUntil('\n', row_buffer, ROW_BUFFER_LENGTH - 1);
    row_buffer[han_received_chars] = '\0';
    if (han_received_chars < 10 || strchr(row_buffer, ':') == NULL) // cannot be valid {
      continue;
    if (parse_han_row(row_buffer, &three_phase_detected))
    {
      han_value_count++;
    }
  }

  han_read_busy = false; // now ISR can write to the buffer again

  yield();

  if (energy_meter_cumulative_latest_in_vol > han_buffer_value[2])
  {
    Serial.printf(PSTR("DEBUG  %lu: Anomaly in energy_meter_cumulative_latest_in_vol %s \n"), time(nullptr), row_buffer);
    return false;
  }
  if (energy_meter_cumulative_latest_out_vol > han_buffer_value[3])
  {
    Serial.printf(PSTR("DEBUG  %lu: Anomaly in energy_meter_cumulative_latest_out_vol %s \n"), time(nullptr), row_buffer);
    return false;
  }

  // Serial.printf(PSTR("DEBUG  %lu: han_value_count %d,phases %d \n"), time(nullptr), han_value_count, three_phase_detected ? 3 : 1);

  // if value count ok, store to final variables
  if (han_value_count == (three_phase_detected ? HAN_VALUES_EXPECTED_PHASE3 : HAN_VALUES_EXPECTED_PHASE1)) // time stamp + double values
  {
    energy_meter_ts_latest = han_buffer_ts;
    energy_meter_power_latest_in = han_buffer_value[0];
    energy_meter_power_latest_out = han_buffer_value[1];
    energy_meter_cumulative_latest_in_vol = han_buffer_value[2];
    energy_meter_cumulative_latest_out_vol = han_buffer_value[3];
    energy_meter_current_latest[0] = han_buffer_value[4];
    if (three_phase_detected)
    {
      energy_meter_current_latest[1] = han_buffer_value[5];
      energy_meter_current_latest[2] = han_buffer_value[6];
    }

    energy_meter_power_netin = energy_meter_power_latest_in - energy_meter_power_latest_out;
  }
  else
  {
    log_msg(MSG_TYPE_WARN, "HAN P1 message parsing failed");
    Serial.printf(PSTR("DEBUG  %lu: parse_han_message failed, han_value_count %d,  %d-phase\n"), time(nullptr), han_value_count, three_phase_detected ? 3 : 1);
    return false;
  }

  // read done
  return true;
}

#endif
/**
 * @brief Read HAN P1 meter telegram message from tcp port (http)
 *
 * @return true
 * @return false
 */
bool read_energy_meter_han_wifi()
{
  char url[90];
  snprintf(url, sizeof(url), "http://%s:%d/api/v1/telegram", s.energy_meter_ip.toString().c_str(), s.energy_meter_port);
  yield();
  String telegram = httpGETRequest(url, CONNECT_TIMEOUT_INTERNAL);
  yield();

  // int len = telegram.length();
  //  Serial.printf("Length of telegram: %i\n", len);
  //   copies data to the shared buffer and loop() initiated parse_han_message()  parses and process it further
  strncpy(han_message_buffer, telegram.c_str(), sizeof(han_message_buffer) - 1);
  han_message_buffer[sizeof(han_message_buffer) - 1] = '\0';
  // todo_in_loop_parse_han_message = true;
  return true;
}

#endif

#ifdef METER_SHELLY3EM_ENABLED

/**
 * @brief Read energy export/import values from Shelly3EM energy meter
 *
 * @param netEnergyInPeriod
 * @param netPowerInPeriod
 */
bool read_energy_meter_shelly3em()
{
  if (s.energy_meter_ip == IP_UNDEFINED)
    return false;

  DynamicJsonDocument doc(2048);

  char url[90];
  char auth[35];
  if (strlen(s.energy_meter_password) > 0)
    snprintf(auth, sizeof(auth), "admin:%s@", s.energy_meter_password);
  else
    auth[0] = 0;

  if (s.energy_meter_type == ENERGYM_SHELLY3EM)
  {
    snprintf(url, sizeof(url), "http://%s%s:%d/status", auth, s.energy_meter_ip.toString().c_str(), s.energy_meter_port);
  }
  else if (s.energy_meter_type == ENERGYM_SHELLY_GEN2)
  {
    // this version doesn not support authentication
    snprintf(url, sizeof(url), "http://%s:%d/rpc/EMData.GetStatus?id=0", s.energy_meter_ip.toString().c_str(), s.energy_meter_port);
  }
  Serial.println(url);

  yield();
  DeserializationError error = deserializeJson(doc, httpGETRequest(url, CONNECT_TIMEOUT_INTERNAL));
  yield();

  if (error)
  {
    Serial.print(F("Shelly meter deserializeJson() failed: "));
    Serial.println(error.f_str());
    return false;
  }

  // read
  float power_tot = 0;
  int phase_idx = 0;
  float power[3];
  energy_meter_cumulative_latest_in_vol = 0;
  energy_meter_cumulative_latest_out_vol = 0;
  energy_meter_power_latest_in = 0;
  energy_meter_power_latest_out = 0;
  if (s.energy_meter_type == ENERGYM_SHELLY3EM)
  {
    for (JsonObject emeter : doc["emeters"].as<JsonArray>())
    {
      power[phase_idx] = (float)emeter["power"];
      power_tot += power[phase_idx];
      if (emeter["is_valid"])
      {
        energy_meter_power_latest_in += (float)emeter["power"];
        energy_meter_cumulative_latest_in_vol += (float)emeter["total"];
        energy_meter_cumulative_latest_out_vol += (float)emeter["total_returned"];
        energy_meter_current_latest[phase_idx] = (double)emeter["current"];
      }
      phase_idx++;
    }
  }
  else if (s.energy_meter_type == ENERGYM_SHELLY_GEN2)
  {
    power_tot = 0; // not available in /status
    energy_meter_cumulative_latest_in_vol = (float)doc["total_act"];
    energy_meter_cumulative_latest_out_vol = (float)doc["total_act_ret"];
  }
  energy_meter_power_netin = power_tot;

  // read done
  yield();
  return true;
}
#endif

#ifdef INVERTER_FRONIUS_SOLARAPI_ENABLED
/**
 * @brief Reads production data from Fronius invertes (http/json Solar API)
 *
 * @param total_energy address to total energy
 * @param current_power  address to current power
 * @return true if successful
 * @return false if failed
 */
bool read_inverter_fronius_data(long int &total_energy, long int &current_power)
{
  //  globals updated: inverter_total_period_init
  Serial.println("read_inverter_fronius_data");
  if (s.production_meter_ip == IP_UNDEFINED)
    return false;

  StaticJsonDocument<64> filter;

  JsonObject filter_Body_Data = filter["Body"].createNestedObject("Data");
  // filter_Body_Data["DAY_ENERGY"] = true; //
  filter_Body_Data["TOTAL_ENERGY"] = true; //
  filter_Body_Data["PAC"] = true;

  StaticJsonDocument<256> doc;
  char inverter_url[190];
  snprintf(inverter_url, sizeof(inverter_url), "http://%s:%d/solar_api/v1/GetInverterRealtimeData.cgi?Scope=Device&DeviceId=1&DataCollection=CumulationInverterData", s.production_meter_ip.toString().c_str(), s.production_meter_port);
  Serial.println(inverter_url);

  yield();
  DeserializationError error = deserializeJson(doc, httpGETRequest(inverter_url, CONNECT_TIMEOUT_INTERNAL), DeserializationOption::Filter(filter));
  yield();

  if (error)
  {
    Serial.print(F("Fronius inverter deserializeJson() failed: "));
    Serial.println(error.f_str());
    energy_produced_period = 0; // TODO: is this too radical for one random error?
    power_produced_period_avg = 0;
    return false;
  }
  uint8_t valid_values = 0;
  for (JsonPair Body_Data_item : doc["Body"]["Data"].as<JsonObject>())
  {
    if (Body_Data_item.key() == "PAC")
    {
      // Serial.print(F(", PAC:"));
      // Serial.print((long)Body_Data_item.value()["Value"]);
      current_power = Body_Data_item.value()["Value"]; // update and return new value
      valid_values++;
    }
    // use DAY_ENERGY (more accurate) instead of TOTAL_ENERGY?
    if (Body_Data_item.key() == "TOTAL_ENERGY")
    {
      // Serial.print(F("DAY_ENERGY:"));
      total_energy = Body_Data_item.value()["Value"]; // update and return new value
      inverter_total_value_last = total_energy;
      valid_values++;
    }
  }
  return (valid_values == 2);

} //
#endif

#ifdef MODBUS_ENABLED

ModbusIP mb; //!< ModbusIP object for reading Modbus interfaces over TCP
Modbus::ResultCode last_modbus_code;
#define REG_COUNT 2
uint16_t buf[REG_COUNT];
uint16_t trans;

/**
 * @brief callback for ModBus, currently just debugging
 *
 * @param event
 * @param transactionId
 * @param data
 * @return true
 * @return false
 */
bool modbus_callback(Modbus::ResultCode event, uint16_t transactionId, void *data)
{ // Callback to monitor errors
  last_modbus_code = event;
  if (event != Modbus::EX_SUCCESS)
  {
    if (event == Modbus::EX_TIMEOUT)
    {
      Serial.println(F("EX_TIMEOUT"));
    }
    else
    {
      Serial.print(F("Modbus request result: 0x"));
      Serial.println(event, HEX);
    }
    //  mb.disconnect( remote);

#ifdef EXTENDED_FILE_DEBUG_ENABLED
    sprintf(error_msg_buf, PSTR("Modbus error: 0x%03X in (trans %u)"), event, transactionId);
    log_msg(MSG_TYPE_ERROR, error_msg_buf, true, false);
#endif
  }

  /* else
   {
     Serial.println(F(" Modbus read succesful"));
   }*/

  return true;
}

/**
 * @brief Get the  ModBus Hreg value
 *
 * @param remote
 * @param reg_offset
 * @param reg_num
 * @param modbusip_unit
 * @return long int
 */
long int get_mbus_value(IPAddress remote, const int reg_offset, uint16_t reg_num, uint8_t modbusip_unit)
{
  long int combined;

  uint16_t trans = mb.readHreg(remote, reg_offset, buf, reg_num, modbus_callback, modbusip_unit);

  while (mb.isTransaction(trans))
  { // Check if transaction is active
    mb.task();
    delay(10);
  }

  if (reg_num == 1)
  {
    combined = buf[0];
  }
  else if (reg_num == 2)
  {
    Serial.printf("buf[0] %d, buf[1] %d \n", (int)buf[0], (int)buf[1]);
    combined = buf[0] * (65536) + buf[1];
    if (buf[0] == 32768)
    { // special case
      combined = 0;
      Serial.println("buf[0] == 32768, disconnecting");
      mb.disconnect(s.production_meter_ip); // disconnect in the end
    }
  }
  else
  {
    combined = 0;
  }
  mb.task();
  return combined;
}
/*
void onDumpModbus(AsyncWebServerRequest *request)
{
  if (!request->authenticate(s.http_username, s.http_password))
  {
    return request->requestAuthentication();
  }
  StaticJsonDocument<512> doc;
  String output;
  int channel_idx = 0;    // hardcoded  so far
  uint16_t ip_port = 502; // TODO: need to change?
  yield();

  IPAddress ip_address = s.ch[channel_idx].relay_ip;
  uint8_t modbusip_unit = s.ch[channel_idx].relay_unit_id; // if this ok? writes to all units -probably not more than one listening

  Serial.printf("ModBus host: [%s], ip_port: [%d], unit_id: [%d] \n", ip_address.toString().c_str(), ip_port, modbusip_unit);

  mb.task();

  Serial.print(F("Connecting Modbus TCP..."));
  bool cresult = mb.connect(ip_address, ip_port);

  Serial.println(cresult);
  mb.task();

  JsonObject var_obj = doc.createNestedObject("values");

  yield();
  if (mb.isConnected(ip_address))
  { // Check if connection to Modbus slave is established
    mb.task();

    Serial.println(F("Connection ok. Reading values from Modbus registries."));

    // should be FRONIUSGEN24_SUNSECSTATUS_EXPECTED 124
    var_obj[String(FRONIUSGEN24_SUNSECSTATUS_OFFSET)] = get_mbus_value(ip_address, FRONIUSGEN24_SUNSECSTATUS_OFFSET, 1, modbusip_unit);
    ;
    var_obj[String(FRONIUSGEN24_WCHAMAX_OFFSET)] = get_mbus_value(ip_address, FRONIUSGEN24_WCHAMAX_OFFSET, 1, modbusip_unit);
    ;

    var_obj[String(FRONIUSGEN24_CHASTATE_OFFSET)] = get_mbus_value(ip_address, FRONIUSGEN24_CHASTATE_OFFSET, 1, modbusip_unit);
    ;

    var_obj[String(FRONIUSGEN24_STORCTL_MOD_OFFSET)] = get_mbus_value(ip_address, FRONIUSGEN24_STORCTL_MOD_OFFSET, 1, modbusip_unit);
    ;

    var_obj[String(FRONIUSGEN24_OUTWRTE_OFFSET)] = get_mbus_value(ip_address, FRONIUSGEN24_OUTWRTE_OFFSET, 1, modbusip_unit);
    ;

    var_obj[String(FRONIUSGEN24_INWRTE_OFFSET)] = get_mbus_value(ip_address, FRONIUSGEN24_INWRTE_OFFSET, 1, modbusip_unit);

    var_obj[String(FRONIUSGEN24_INOUTWRTE_SF_RO_OFFSET)] = get_mbus_value(ip_address, FRONIUSGEN24_INOUTWRTE_SF_RO_OFFSET, 1, modbusip_unit);

    mb.disconnect(ip_address); // disconnect in the end
    mb.task();
    serializeJson(doc, output);
    request->send(200, "application/json", output);
  }
}
*/
bool set_mbus_register_value(IPAddress remote, uint8_t modbusip_unit, const int reg_offset, long value)
{
  uint16_t trans = mb.writeHreg(remote, reg_offset, value, modbus_callback, modbusip_unit);

  Serial.printf("set_mbus_register_value %d %d (trans %u)\n", reg_offset, value, trans);

  while (mb.isTransaction(trans))
  { // Check if transaction is active
    mb.task();
    delay(10);
    yield();
  }
  if (last_modbus_code == Modbus::EX_TIMEOUT)
  {
    mb.disconnect(remote); // Close connection to slave and
    yield();
    mb.dropTransactions();
    yield();
  }

  yield();
  return (last_modbus_code == Modbus::EX_SUCCESS);
}
#endif

#ifdef INVERTER_SMA_MODBUS_ENABLED
/**
 * @brief Reads production data from SMA inverted (ModBus TCP)
 *
 * @param total_energy
 * @param current_power
 * @return true
 * @return false
 */
bool read_inverter_sma_data(long int &total_energy, long int &current_power)
{
  uint16_t ip_port = s.production_meter_port;
  uint8_t modbusip_unit = s.production_meter_id;
  yield();
  Serial.printf("ModBus host: [%s], ip_port: [%d], unit_id: [%d] \n", s.production_meter_ip.toString().c_str(), ip_port, modbusip_unit);

  mb.task();
  if (!mb.isConnected(s.production_meter_ip))
  {
    Serial.print(F("Connecting Modbus TCP..."));
    bool cresult = mb.connect(s.production_meter_ip, ip_port);

    Serial.println(cresult);
    mb.task();
  }
  yield();

  long int total_energy_new;

  if (mb.isConnected(s.production_meter_ip))
  { // Check if connection to Modbus slave is established
    mb.task();

    Serial.println(F("Connection ok. Reading values from Modbus registries."));
    total_energy_new = get_mbus_value(s.production_meter_ip, SMA_TOTALENERGY_OFFSET, 2, modbusip_unit);

    // validity check
    if (total_energy_new > 0 && (abs(total_energy_new - inverter_total_value_last) < 1000) || inverter_total_value_last == 0)
    {
      total_energy = total_energy_new;
      inverter_total_value_last = total_energy_new; // this variable is for checking validity
    }
    else
    {
      mb.task();
      return false;
    }

    mb.task();
    Serial.print(F(" total energy Wh:"));
    Serial.print(total_energy);

    current_power = get_mbus_value(s.production_meter_ip, SMA_POWER_OFFSET, 2, modbusip_unit);
    Serial.print(F(", current power W:"));
    Serial.println(current_power);

    // do not disconnect if no problems, disconnect+connect causes probably a memory leak or something
    ///   mb.disconnect(s.production_meter_ip); // disconnect in the end
    mb.task();
    yield();
    return true;
  }
  else
  {
    Serial.println(F("Connection failed."));
    return false;
  }
  mb.task();
}
#endif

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
      time_t period_started_real = max(processing_started_ts, current_period_start_ts);

#define ALLOCATE_WHOLE_ESTIMATED_PERIOD
#ifndef ALLOCATE_WHOLE_ESTIMATED_PERIOD // will allocate forecatested production for use gradually, more dynamic and more switching
      long baseload_energy_period_sofar = (time(nullptr) - period_started_real) * s.baseload / 3600;
      long production_estimate_sofar = (time(nullptr) - period_started_real) * period_power_fcst / 3600;
      vars.set(VARIABLE_SELLING_ENERGY_ESTIMATE, (long)(production_estimate_sofar - (vars.get_l(VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION, 0) + baseload_energy_period_sofar)));
      vars.set(VARIABLE_OVERPRODUCTION, (long)vars.get_l(VARIABLE_SELLING_ENERGY_ESTIMATE) > 0L ? 1L : 0L);
      Serial.printf("VARIABLE_SELLING_ENERGY_ESTIMATE %ld ; prod %ld , channels %ld , baseload so far %ld  \n", vars.get_l(VARIABLE_SELLING_ENERGY_ESTIMATE), production_estimate_sofar, vars.get_l(VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION), baseload_energy_period_sofar);
#else // allocate all estimated available energy for use from actual start to the end of period, less swtiching
      long estimated_available_energy = max(0L, (current_period_start_ts + NETTING_PERIOD_SEC - period_started_real) * (period_power_fcst - (long)s.baseload) / 3600);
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
      time_t period_started_real = max(processing_started_ts, current_period_start_ts);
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
    Serial.printf("day_start_local %lu \n", day_start_local);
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

  Serial.printf("calculate_price_rank_variables start: %ld, end: %ld, current_period_start_ts: %lu\n", prices_record_start, prices->end() + PRICE_RESOLUTION_SEC, current_period_start_ts);
  if (prices->get(time(nullptr), VARIABLE_LONG_UNKNOWN) == VARIABLE_LONG_UNKNOWN)
  {
    if (use_prices)
    {
      Serial.printf("Cannot get price info for current period current_period_start_ts %lu , prices_expires_ts %lu, now_infunc %lu \n", current_period_start_ts, prices_expires_ts, now_infunc);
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
    Serial.printf("prices_expires_ts: %lu\n", prices_expires_ts);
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
/**
 * @brief
 *
 *
 * @brief Get the Element Value from piece of xml
 *
 * @param outerXML
 * @return String
 */

String getElementValue(String outerXML)
{
  int s, e;
  s = outerXML.indexOf(">", 0) + 1;
  e = outerXML.indexOf("</");
  if (e == -1) // end tag missing, try to read to the end
    e = outerXML.length();
  if (s > e) // no start tag found in the beging (but the end), get from the start of the string
    s = 0;

  //    Serial.printf("getElementValue: %d, %d\n", s, e);
  //    Serial.printf("getElementValue: [%s] %d, %d -> [%s]\n", outerXML.c_str(), s, e, outerXML.substring(s, e).c_str());
  return outerXML.substring(s, e);
}

/**
 * @brief Convert date time string YYYYMMDDTmmhhss to UTC time stamp
 *
 * @param elem
 * @return time_t
 */
time_t ElementToUTCts(String elem)
{ //
  String str_val = getElementValue(elem);
  return getTimestamp(str_val.substring(0, 4).toInt(), str_val.substring(5, 7).toInt(), str_val.substring(8, 10).toInt(), str_val.substring(11, 13).toInt(), str_val.substring(14, 16).toInt(), 0);
}
/*
String read_http11_line(WiFiClientSecure *client_https)
{
  String line;
  String line2;
  if (client_https->available())
  {
    line = client_https->readStringUntil('\n');
    if (line.charAt(line.length() - 1) == 13)
    {
      line = line.substring(0, line.length() - 1); // remove cr
      if (client_https->available())
      {
        line2 = client_https->readStringUntil('\n');
        if (is_chunksize_line(line2))
        { // skip this line and read  next one
          Serial.print("Skipped line:");
          Serial.println(line2);
          if (client_https->available())
          {
            line2 = client_https->readStringUntil('\n');
          }
          else
            line2 = "";
        }
        return line + line2;
      }
      else
        return line;
    }
    else
      return line;
  }
  return "";
}
*/
char in_buffer[2048]; // common buffer for multi chunk response and multiline input

#define FORECAST_TYPE_FI_LOCAL_SOLAR 1
#define FORECAST_TYPE_FI_WIND 2

bool setCACertificate(WiFiClientSecure *client_https_p, const char *ca_str, const char *ca_file_name, const char *unit_str, bool disable_ca_check)
{
  if (disable_ca_check)
  {
    Serial.println(F("Connecting without CA check."));
    client_https_p->setInsecure();
    return true;
  }

  if (ca_str)
  {
    client_https_p->setCACert(ca_str);
    return true;
  }
  if (!FILESYSTEM.exists(ca_file_name))
  {
    sprintf(error_msg_buf, PSTR("%s: Cannot connect to server. Certificate file is missing."), unit_str);
    log_msg(MSG_TYPE_ERROR, error_msg_buf);
    return false;
  }
  File ca_file = FILESYSTEM.open(ca_file_name, "r");
  // String ca_cert = ca_file.readString();
  memset(ca_cert_buffer, 0, sizeof(ca_cert_buffer));

  ca_file.readBytes(ca_cert_buffer, ca_file.size());
  ca_file.close();
  client_https_p->setCACert(ca_cert_buffer);

  // client_https_p->setCACert(ca_cert.c_str());
  // client_https_p->setCACert(ca_file.readString().c_str());
  // ca_file.close();
  return true;
}

bool connect_https_with_check(WiFiClientSecure *client_https_p, const char *host, const int port, const char *unit_str)
{
  yield();
  if (client_https_p->connect(host, port))
  {
    yield();
    return true;
  }
  else
  {
    int err;
    sprintf(error_msg_buf, "%s: ", unit_str);
    err = client_https_p->lastError(&error_msg_buf[strlen(error_msg_buf)], sizeof(error_msg_buf) - 1);
    if (err == 0)
    {
      sprintf(error_msg_buf, "%s: Cannot connect to server.", unit_str);
    }
    log_msg(MSG_TYPE_ERROR, error_msg_buf);
    client_https_p->stop();
    return false;
  }
}

bool clean_stop_client(WiFiClientSecure &client)
{
  Serial.println("clean_stop_client()");
  while (client.connected() || client.available())
  {
    String line = client.readStringUntil('\n');
    // Serial.println(line);
  }
  client.stop();
  return true;
}

char api_url[200]; // use globally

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
/*
ChunkReader::ChunkReader(WiFiClientSecure &client, String stop_tag)
{
  _client = client;
  _stop_tag = stop_tag;
};
*/
ChunkReader::ChunkReader(WiFiClientSecure &client, String stop_tag)
    : _client(client), _stop_tag(stop_tag)
{
}
String ChunkReader::read_line()
{
  unsigned long start = millis();
  unsigned long timeout = 30000; // 30 seconds

  while (true)
  {
    // If we've reached end of chunks, return empty
    if (_endOfChunks)
    {
      Serial.println("endOfChunks A");
      return "";
    }

    // If no chunk size known, read it
    if (_chunkSize < 0)
    {
      String sizeLine = _client.readStringUntil('\n');
      sizeLine.trim(); // Remove \r
      if (sizeLine.length() == 0)
        continue;
      _chunkSize = (int)strtol(sizeLine.c_str(), NULL, 16);
      Serial.printf("chunkSize: %d\n", _chunkSize);
      if (_chunkSize == 0)
      {
        _endOfChunks = true;
        Serial.println("endOfChunks B");
        return "";
      }
      _chunkRemaining = _chunkSize;
    }

    while (_client.connected() && !_client.available())
    {
      delay(1);
      if (millis() - start > timeout)
      {
        Serial.println("Timeout");
        break;
      }
    }
    // Read data from chunk
    while (_chunkRemaining > 0 && _client.available())
    {
      char c = _client.read();
      _buffer += c;
      _chunkRemaining--;
      if (c == '\n')
      {
        String line = _buffer;
        _buffer = "";
        return line;
      }
      if (_stop_tag.length() > 0 && _buffer.indexOf(_stop_tag) > -1)
      {
        String line = _buffer;
        return line;
      }
    }

    // If chunk finished but no newline found, reset and continue
    if (_chunkRemaining == 0)
    {
      _chunkSize = -1;
      Serial.println("Chunk reset");
      _client.readStringUntil('\n'); // Consume trailing \r\n
    }

    delay(1); // Yield to avoid watchdog
  }
}
#define DISABLE_FMI_IDENTITY_CHECK // disable server cert check for Finnish Meteorogical Institute renewable forecast

/**
 * @brief Get the solar forecast from FMI open data.
 *
 * @return true
 * @return false
 */
bool get_renewable_forecast(uint8_t forecast_type, timeSeries *time_series)
{
  Serial.printf("get_renewable_forecast start getFreeHeap: %d\n", (int)ESP.getFreeHeap());
  //  if (forecast_type == FORECAST_TYPE_FI_LOCAL_SOLAR && strlen(s.forecast_loc) < 2)
  if (strlen(s.forecast_loc) < 2)
  {
    Serial.println(F("FMI forecast location undefined. Quitting"));
    return false;
  }

  WiFiClientSecure client_https;
  // char api_url[120];
  DynamicJsonDocument doc(4096);
  bool response_is_chunked = false;
  // reset variables

  if (forecast_type == FORECAST_TYPE_FI_LOCAL_SOLAR)
  {
    // adjust store window to start of the day,
    time_series->set_store_start(day_start_local); // assume day_start_local is up-to-date
  }
  else if (forecast_type == FORECAST_TYPE_FI_WIND)
  {
    time_series->set_store_start(day_start_local + 23 * SOLAR_FORECAST_RESOLUTION_SEC); // next day first block
  }

#ifdef DISABLE_FMI_IDENTITY_CHECK
  bool disable_fmi_server_certficate_check = true;
#else
  bool disable_fmi_server_certficate_check = s.disable_ca_checks;
#endif

  if (!setCACertificate(&client_https, nullptr, fmi_ca_filename, "FMI", disable_fmi_server_certficate_check))
  {
    client_https.lastError(error_msg_buf, sizeof(error_msg_buf));
    Serial.println(error_msg_buf);
    return false;
  }

  client_https.setTimeout(15); // was 15 Seconds
  client_https.setHandshakeTimeout(5);
  yield();

  Serial.println(host_fcst_fmi);
  delay(1000);

  if (!connect_https_with_check(&client_https, host_fcst_fmi, httpsPort, "FMI"))
    return false;

  yield();

  if (forecast_type == FORECAST_TYPE_FI_LOCAL_SOLAR)
  {
    snprintf(api_url, sizeof(api_url), "/products/renewable-energy-forecasts/solar/%s/solar_%s_fi_latest.json", s.forecast_loc, s.forecast_loc);
  }
  else if (forecast_type == FORECAST_TYPE_FI_WIND)
  {
    snprintf(api_url, sizeof(api_url), "/products/renewable-energy-forecasts/wind/windpower_fi_latest.json");
  }

  Serial.printf("Requesting URL: %s\n", api_url);

  client_https.print(String("GET ") + api_url + " HTTP/1.0\r\n" +
                     "Host: " + host_fcst_fmi + "\r\n" +
                     "User-Agent: ArskaNodeESP\r\n" +
                     "Connection: close\r\n\r\n");

  // Serial.println("request sent");
  if (client_https.connected())
    Serial.println("client_https connected");
  else
    Serial.println("client_https not connected");
  // yield();
  unsigned long task_started = millis();
  while (client_https.connected())
  {
    String lineh = client_https.readStringUntil('\n');
    if (lineh.startsWith("Transfer-Encoding:") && lineh.indexOf("chunked") >= 0)
    {
      response_is_chunked = true;
      Serial.println("Chunked data");
    }
    // Serial.println(lineh);
    if (lineh == "\r")
    {
      Serial.println("headers received");
      break;
    }
    if (millis() - task_started > 10000)
    {
      Serial.println(PSTR("Timeout in receiving headers"));
      // client_https.stop();
      clean_stop_client(client_https);

      return false;
    }
    yield();
  }
  Serial.println(F("Waiting the document"));
  String line;

  memset(in_buffer, 0, sizeof(in_buffer));
  strcat(in_buffer, "[");
  yield();
  bool actual_data;

  ChunkReader chunk_reader(client_https, "");

  while (client_https.available() > 1) // last byte in the end causes an error message
  {
    if (response_is_chunked)
    {
      //  line = read_http11_line(&client_https);
      //     line = read_chunked_line(client_https, "");

      line = chunk_reader.read_line();
      line.trim();
      //  Serial.print(line);
    }
    else
    {
      line = client_https.readStringUntil('\n');
    }
    // Serial.println(line);
    line.trim();
    line.replace("000.0", ""); // timestamp millisec -> sec

    if (line.indexOf("\"data\":") > -1) // process only node "data"
      actual_data = true;
    else if (actual_data)
    {
      // Serial.print("*");
      strncat(in_buffer, (const char *)line.c_str(), sizeof(in_buffer) - strlen(in_buffer) - 2);
      if ((line.indexOf("]") > -1) && (line.indexOf("],") == -1)) // data array ends
      {
        actual_data = false;
        strcat(in_buffer, "]");
      }
    }
  }
  // client_https.stop();
  clean_stop_client(client_https);

  Serial.println("in_buffer:");
  Serial.println(in_buffer);

  DeserializationError error = deserializeJson(doc, in_buffer);
  if (error)
  {
    Serial.print("deserializeJson() failed: ");
    Serial.println(error.c_str());
    return false;
  }

  time_t period;
  float energy;

  for (JsonArray elem : doc.as<JsonArray>())
  {
    period = (time_t)elem[0] - SECONDS_IN_HOUR; // The value represent previous hour, Anders Lindfors 3.5.2023
    energy = elem[1];
    if (energy > 0.001)
    {
      time_series->set(period, energy * 1000);
    }
  }
  // Free resources
  // client_https.stop();
  clean_stop_client(client_https);

  yield();
  Serial.printf("get_renewable_forecast end getFreeHeap: %d\n", (int)ESP.getFreeHeap());
  return true;
}
// We keep the CA certificate in program code to avoid potential littlefs-hack
// Let’s Encrypt R3 (RSA 2048, O = Let's Encrypt, CN = R3) Signed by ISRG Root X1:  pem
const char *letsencrypt_ca_certificate =
    "-----BEGIN CERTIFICATE-----\n"
    "MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw\n"
    "TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh\n"
    "cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4\n"
    "WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu\n"
    "ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY\n"
    "MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc\n"
    "h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+\n"
    "0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U\n"
    "A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW\n"
    "T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH\n"
    "B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC\n"
    "B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv\n"
    "KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn\n"
    "OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn\n"
    "jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw\n"
    "qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI\n"
    "rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV\n"
    "HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq\n"
    "hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL\n"
    "ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ\n"
    "3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK\n"
    "NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5\n"
    "ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur\n"
    "TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC\n"
    "jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc\n"
    "oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq\n"
    "4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA\n"
    "mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d\n"
    "emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=\n"
    "-----END CERTIFICATE-----\n";

// Solar Panel Parameters
// Empirically determined coefficients a,b - D.L. King, W.E. Boyson, J.A. Kratochvill: Photovoltaic Array Performance Model
const float constant_a = -3.47;
const float constant_b = -0.0594;

const float reference_temp = 25.0;
const float gamma2 = -0.004; // Temperature coefficient per °C

bool get_solar_forecast_openmeteo(timeSeries *time_series)
{
  float air_temperature;
  float wind_speed; // wind m/s, Open Meteo gives km/h
  float tilted_irradiance;
  float exp_term;
  float panel_temperature;
  float panel_efficiency;
  float energy_hour;
  String timestamp;
  HTTPClient http;
  // Open-Meteo API URL
  sprintf(api_url, "https://api.open-meteo.com/v1/forecast?latitude=%f&longitude=%f&hourly=temperature_2m,wind_speed_10m,global_tilted_irradiance&timezone=GMT&forecast_days=2&tilt=%d&azimuth=%d", s.latitude, s.longitude, s.declination, s.azimuth);
  Serial.println(api_url);
  int processed_hours = 0;
  http.begin(api_url);
  int httpResponseCode = http.GET();
  if (httpResponseCode == 200)
  {
    time_series->set_store_start(day_start_local); // assume day_start_local is up-to-date
    String payload = http.getString();

    // Parse JSON response
    DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);
    deserializeJson(doc, payload);

    JsonArray timeArray = doc["hourly"]["time"];
    JsonArray tempArray = doc["hourly"]["temperature_2m"];
    JsonArray windArray = doc["hourly"]["wind_speed_10m"];
    JsonArray gtiArray = doc["hourly"]["global_tilted_irradiance"];

    Serial.println("Hourly PV Estimates: ");
    for (size_t i = 0; i < timeArray.size(); i++)
    {
      air_temperature = tempArray[i];
      wind_speed = ((float)windArray[i]) / 3.6; // wind m/s, Open Meteo gives km/h
      tilted_irradiance = gtiArray[i];          // Tilted irradiance, power to panel surface on given azimuth and declination (given in the request)
      // Extract hour from timestamp
      timestamp = timeArray[i].as<String>();

      // Empirical model for module temperature based on irradiance and wind
      exp_term = exp(constant_a + constant_b * wind_speed);
      panel_temperature = tilted_irradiance * exp_term + air_temperature;

      panel_efficiency = (1.0 + gamma2 * (panel_temperature - reference_temp));

      // Energy output in Wh over 1 hour, 1kWp
      energy_hour = tilted_irradiance * panel_efficiency; // Scale by efficiency

      Serial.printf("[%s] %.1f°C,  %.1f m/s, panel_temperature %.1f°C ,eff: %.2f,  %.1f W/m² , energy_hour: %.2f W\n\n",
                    timestamp.c_str(), air_temperature, wind_speed, panel_temperature, panel_efficiency, tilted_irradiance, energy_hour);

      processed_hours++;

      time_series->set(ElementToUTCts(timestamp) - 3600, energy_hour); // time correction, future vs past
    }
  }
  else
  {
    Serial.printf("HTTP Error: %d\n", httpResponseCode);
    http.end();
    return false;
  }

  http.end();
  Serial.printf(PSTR("Processed %d forecast hours from Open Meteo\n"), processed_hours);

  return (processed_hours > 46);
}

//
void get_price_query_range(time_t ts, time_t *history_wanted_min_ts, time_t *future_wanted_max_ts, char *query_period_start_cet_str, char *query_period_end_cet_str)
{
  time_t current_day_started_cet_ts;
  // use cet in this part, back to eet (if used) asap
  setenv("TZ", timezone_info_cet, 1);
  localtime_r(&ts, &tm_struct);
  current_day_started_cet_ts = get_hour_start_ts(ts - tm_struct.tm_hour * SECONDS_IN_HOUR);

  *history_wanted_min_ts = current_day_started_cet_ts - SECONDS_IN_DAY;
  if (tm_struct.tm_hour >= 12)
  { // new prices for tomorrow could be available
    *future_wanted_max_ts = current_day_started_cet_ts + SECONDS_IN_DAY * 2 - SECONDS_IN_PT15M;
  }
  else
  {
    *future_wanted_max_ts = current_day_started_cet_ts + SECONDS_IN_DAY - SECONDS_IN_PT15M;
  }

  // string values for Entso-E
  if (query_period_start_cet_str != nullptr && query_period_end_cet_str != nullptr)
  {
    localtime_r(history_wanted_min_ts, &tm_struct);
    sprintf(query_period_start_cet_str, "%04d%02d%02d0000", tm_struct.tm_year + 1900, tm_struct.tm_mon + 1, tm_struct.tm_mday);
    localtime_r(future_wanted_max_ts, &tm_struct);
    sprintf(query_period_end_cet_str, "%04d%02d%02d0000", tm_struct.tm_year + 1900, tm_struct.tm_mon + 1, tm_struct.tm_mday);
  }
  // back to normal tz if eet
  if (strcmp("EET", s.timezone) == 0)
    setenv("TZ", timezone_info_eet, 1);
}

/*

static bool endOfChunks; // to do: could be a reader class
String read_chunked_line(WiFiClientSecure &client, String stop_tag)
{
  static int chunkSize = -1;
  static int chunkRemaining = 0;

  static String buffer = "";
  unsigned long start = millis();
  unsigned long timeout = 30000; // 30 seconds

  while (true)
  {
    // If we've reached end of chunks, return empty
    if (endOfChunks)
    {
      Serial.println("endOfChunks A");
      return "";
    }

    // If no chunk size known, read it
    if (chunkSize < 0)
    {
      String sizeLine = client.readStringUntil('\n');
      sizeLine.trim(); // Remove \r
      if (sizeLine.length() == 0)
        continue;
      chunkSize = (int)strtol(sizeLine.c_str(), NULL, 16);
      Serial.printf("chunkSize: %d\n", chunkSize);
      if (chunkSize == 0)
      {
        endOfChunks = true;
        Serial.println("endOfChunks B");
        return "";
      }
      chunkRemaining = chunkSize;
    }

    while (client.connected() && !client.available())
    {
      delay(1);
      if (millis() - start > timeout)
      {
        Serial.println("Timeout");
        break;
      }
    }
    // Read data from chunk
    while (chunkRemaining > 0 && client.available())
    {
      char c = client.read();
      buffer += c;
      chunkRemaining--;
      if (c == '\n')
      {
        String line = buffer;
        buffer = "";
        return line;
      }
      if (stop_tag.length() > 0 && buffer.indexOf(stop_tag) > -1)
      {
        String line = buffer;
        return line;
      }
    }

    // If chunk finished but no newline found, reset and continue
    if (chunkRemaining == 0)
    {
      chunkSize = -1;
      Serial.println("Chunk reset");
      client.readStringUntil('\n'); // Consume trailing \r\n
    }

    delay(1); // Yield to avoid watchdog
  }
}
*/
/**
 * @brief Gets SPOT-prices from Entso-E to a json file  (price_data_file_name)
 * @details If existing price data file is not expired use it and return immediately
 *
 * @return true
 * @return false
 */
#define ENTSOE_HEADER_TIMEOUT 25000
bool get_price_data_entsoe()
{
  Serial.printf("get_price_data_entsoe start\n");

  if (strlen(s.entsoe_api_key) < 36 || strlen(s.entsoe_area_code) < 5)
  {
    log_msg(MSG_TYPE_WARN, "Check Entso-E parameters (API key and price area) for price updates.");
    return false;
  }

  int16_t resolution = 3600;
  time_t period_start = 0, period_end = 0;
  time_t period_start_min = LONG_MAX, period_end_max = 0;

  time_t record_start = 0, record_end_excl = 0;
  char query_period_start_cet_str[13];
  char query_period_end_cet_str[13];
  WiFiClientSecure client_https;

  bool end_reached = false;
  int price_rows = 0;

  time_t history_wanted_min_ts, future_wanted_max_ts; // we do not need prices out of this range

  time_t now_ts = time(nullptr);
  // #pragma message("Testing with special date setting, REMOVE IN PRODUCTION")
  // now_ts += 2 * SECONDS_IN_HOUR;

  get_price_query_range(now_ts, &history_wanted_min_ts, &future_wanted_max_ts, query_period_start_cet_str, query_period_end_cet_str);

  int pos = -1; //, last_pos = -1;
  long price = VARIABLE_LONG_UNKNOWN;

  Serial.printf("Query period: %s (%d) - %s (%d)\n", query_period_start_cet_str, history_wanted_min_ts, query_period_end_cet_str, future_wanted_max_ts);

  if (!setCACertificate(&client_https, nullptr, entsoe_ca_filename, "Entso-E", s.disable_ca_checks))
    return false;

  client_https.setTimeout(15); // was 5,15 Seconds
  client_https.setHandshakeTimeout(15);
  delay(1000);

  if (!connect_https_with_check(&client_https, host_prices, httpsPort, "Entso-E"))
    return false;
  char url[220];
  snprintf(url, sizeof(url), "%s&securityToken=%s&In_Domain=%s&Out_Domain=%s&periodStart=%s&periodEnd=%s", url_base, s.entsoe_api_key, s.entsoe_area_code, s.entsoe_area_code, query_period_start_cet_str, query_period_end_cet_str);
  Serial.print("requesting URL: ");

  Serial.println(url);

  //
  client_https.print(String("GET ") + url + " HTTP/1.1\r\n" +
                     "Host: " + host_prices + "\r\n" +
                     "User-Agent: ArskaNodeESP\r\n" +
                     "Accept: */*\r\n" +
                     "Connection: close\r\n\r\n");

  Serial.println("request sent");

  bool save_on = false;
  bool read_ok = false;
  bool response_is_chunked = false;
  ChunkReader chunk_reader(client_https, "</Publication_MarketDocument>");

  unsigned long task_started = millis();
  if (!(client_https.connected()))
  {
    log_msg(MSG_TYPE_ERROR, "Disconnected from Entso-E server prematurely.", true);
    Serial.println("Disconnected from server prematurely.");
    //  client_https.stop();
    clean_stop_client(client_https);
    return false;
  }

  while (client_https.connected())
  {
    String lineh = client_https.readStringUntil('\n');
    Serial.println(lineh);
    if (lineh.startsWith("Transfer-Encoding:") && lineh.indexOf("chunked") >= 0)
    {
      response_is_chunked = true;
      //    endOfChunks = false; // init static
    }
    if (lineh.startsWith("HTTP/1.1 401"))
    {
      log_msg(MSG_TYPE_ERROR, "Access to Entso-E denied, check API key.");
      // client_https.stop();
      clean_stop_client(client_https);

      return false;
    }

    if (lineh == "\r")
    {
      Serial.println("headers received");
      break;
    }
    if (millis() - task_started > ENTSOE_HEADER_TIMEOUT)
    {
      Serial.println(PSTR("Timeout in receiving headers"));
      //  client_https.stop();
      clean_stop_client(client_https);

      return false;
    }
    yield();
  }

  Serial.println(F("Waiting the document"));
  String line;
  String line2;
  int wait_count = 0;
  bool contains_suspicious_prices = false;
  // we must remove extra carbage cr (13) + "5xx" + cr lines
  // .available() is 1 or low when the "garbage" comes, no more/much to read, after about 8k buffer is read
  wait_count = 0;
  while (!client_https.available() && wait_count < 100)
  {
    Serial.println("Waiting new stuff to the buffer");
    delay(100);
    wait_count++;
  }
  while (client_https.available())
  {
    if (response_is_chunked)
    {
      //  line = read_http11_line(&client_https);
      // line = read_chunked_line(client_https, "</Publication_MarketDocument>");
      line = chunk_reader.read_line();
      line.trim();
      //  Serial.print(line);
    }
    else
    {
      line = client_https.readStringUntil('\n');
    }

    if (line.length() == 0)
    {
      break; // end of
    }
    //   Serial.printf("[%s]\n", line.c_str());

    if (line.indexOf("<Publication_MarketDocument") > -1)
      save_on = true;
    if (line.indexOf("</Publication_MarketDocument>") > -1)
    {
      save_on = false;
      read_ok = true;
    }

    if (line.endsWith(F("</period.timeInterval>"))) // We got  start of response
    {                                               // header dates
      record_end_excl = period_end;
      Serial.printf("Debug before get_price_data_entsoe %lu, %d", period_end, prices_in->n());
      // skip prices too far in the future
      prices_in->set_store_start(min(future_wanted_max_ts, period_end - prices_in->n() * prices_in->resolution_sec()));

      // prepare for Entso-E missing data points
      for (int store_idx = 0; store_idx < prices_in->n(); store_idx++)
      {
        prices_in->set_by_pos(store_idx, VARIABLE_LONG_UNKNOWN); // VARIABLE_LONG_MISSING);
      }

      record_start = record_end_excl - (PRICE_RESOLUTION_SEC * MAX_PRICE_PERIODS);
      prices_first_period = record_start;
      Serial.printf("period_start: %ld record_start: %ld - period_end: %ld\n", period_start, record_start, period_end);
    }

    if (line.endsWith(F("</start>")))
    {
      period_start = ElementToUTCts(line);
      period_start_min = min(period_start_min, period_start);
    }

    if (line.endsWith(F("</end>")))
    {
      period_end = ElementToUTCts(line);
      period_end_max = max(period_end_max, period_end);
    }

    // MTU15M
    if (line.endsWith(F("PT15M</resolution>")))
      resolution = SECONDS_IN_PT15M;
    if (line.endsWith(F("PT60M</resolution>")))
      resolution = SECONDS_IN_PT60M;
    // DEBUG
    if (line.endsWith(F("</resolution>")))
      Serial.printf("DEBUG: got time series resolution: %d \n", (int)resolution);

    if (line.endsWith(F("</position>")))
    {
      pos = getElementValue(line).toInt();
      // last_pos = pos;
    }

    // max price in NordPool is 4000€/MWh https://www.nordpoolgroup.com/en/trading/Operational-Message-List/2022/04/day-ahead-reminder---new-harmonised-maximum-clearing-price-from-delivery-day-wednesday-11th-may-20220427161200/
    // 4000€ -> 400000
    else if (line.endsWith(F("</price.amount>")))
    {
      price = int(getElementValue(line).toFloat() * 100);
      if ((abs(price) < 0.001) || (price > 400000))
      { // suspicious value, could be parsing/data error
        contains_suspicious_prices = true;
        Serial.print("Suspicious prices:");
        Serial.println(getElementValue(line));
      }
      price_rows++;
    }
    else if (line.endsWith("</Point>"))
    {
      //  prices_in->set(period_start + (pos - 1) * PRICE_RESOLUTION_SEC, price);
      // MTU15M

      if (period_start + (pos - 1) * resolution <= future_wanted_max_ts)
      { // skip prices too far in the future
        prices_in->set(period_start + (pos - 1) * resolution, price);
      }

      pos = -1;
      price = VARIABLE_LONG_UNKNOWN;
    }

    // Fill potentially missing points with revious data point value
    // long price_last = VARIABLE_LONG_UNKNOWN;
    if (line.indexOf(F("</Publication_MarketDocument")) > -1)
    { // this signals the end of the response from XML API
      // fill potentially missing points - Entso-E new data format
      // MTU15M

      prices_in->fill_gaps();
      prices_in->debug_print();

      end_reached = true;
      save_on = false;
      read_ok = true;
      Serial.println(F("end_reached"));
      break;
    }

    if (line.indexOf(F("Service Temporarily Unavailable")) > 0)
    {
      Serial.println(F("Service Temporarily Unavailable"));
      read_ok = false;
      break;
    }

    // If read buffer is empty, wait for a while if new data is coming
    wait_count = 0;
    while (!client_https.available() && wait_count < 100)
    {
      Serial.println("Waiting new stuff to the buffer");
      delay(100);
      wait_count++;
    }
  }

  // client_https.stop();
  clean_stop_client(client_https);

  Serial.printf("DEBUG: ENTSO-E prices %d - %d, %d hours \n", period_start_min, period_end_max, (period_end_max - period_start_min) / SECONDS_IN_HOUR);
  // if (end_reached && (price_rows >= MAX_PRICE_PERIODS))
  // if (end_reached && ((period_end_max - period_start_min) / SECONDS_IN_HOUR >= MAX_PRICE_HOURS))
  if (end_reached && ((period_end_max - period_start_min) / SECONDS_IN_HOUR >= (MAX_PRICE_HOURS - 1))) // accept a few "missing rows", e.g. same price not duplicated
  {
    prices_record_start = record_start;

    if (contains_suspicious_prices)
    { // potential problem in the latest fetch, give shorter validity time
      Serial.println("Contains suspicious prices. Could be still ok. Retry in 4 hours.");
      prices_expires_ts = time(nullptr) + (4 * SECONDS_IN_HOUR);
    }
    else
    {
      prices_expires_ts = record_end_excl - (11 * SECONDS_IN_HOUR); // prices for next day should come after 12hUTC, so no need to query before that
      Serial.printf("No zero prices. Prices expires at %ld\n", prices_expires_ts);
    }

    prices_in->apply_pricemodifier(); // modify prices for defined hours
    prices_in->debug_print();

    Serial.println(F("Finished succesfully get_price_data_entsoe."));
    return true;
  }
  else
  {
    Serial.printf("ENTSO-E price data missing future prices, end_reached %d, price_rows %d \n", end_reached, price_rows);
    log_msg(MSG_TYPE_WARN, "ENTSO-E price data missing future prices.");
  }

  Serial.println(read_ok ? F("Price query OK") : F("Price query failed"));

  if (!read_ok)
    log_msg(MSG_TYPE_ERROR, "Failed to get price data from ENTSO-E.");

  return read_ok;
}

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

#ifdef BATTERY_ENABLED
  JSON_ARRAY_NODE json_ch_profiles = ADD_JSON_ARRAY(doc, "channel_profiles", json_ch_profiles);

#endif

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
#ifdef BATTERY_ENABLED
bool ch_is_profile_based(int channel_idx)
{
  switch (s.ch[channel_idx].type)
  {
  case CH_TYPE_FRONIUS_GEN24_MODBUS_TCP: // More battery controls here..., maybe
    return true;
  default:
    return false;
  }
}

// battery is consuming only if charging, -1 if discharging, 0 if passive or no control
int8_t ch_consuming_profile(uint8_t profile)
{
  if (CH_PROFILE_BATT_CHARGE_100 <= profile && profile < CH_PROFILE_BATT_CHARGE_0)
    return 1;
  else if ((CH_PROFILE_BATT_CHARGE_0 < profile && profile <= CH_PROFILE_BATT_DISCHARGE_100))
  {
    return -1;
  }
  else
    return 0;
}

bool channel_is_consuming(int channel_idx)
{
  if (ch_is_profile_based(channel_idx))
    return (ch_consuming_profile(channel_idx) == 1);
  else
    return s.ch[channel_idx].is_up;
}
bool ch_in_wannabe_state(int channel_idx)
{
  {
    if (ch_is_profile_based(channel_idx))
      return s.ch[channel_idx].profile == s.ch[channel_idx].wannabe_profile;
    else
      return s.ch[channel_idx].is_up == s.ch[channel_idx].wannabe_up;
  }
  // battery is active on selected profiles
}

bool ch_is_active(int channel_idx)
{
  if (ch_is_profile_based(channel_idx))
    return (s.ch[channel_idx].profile != CH_PROFILE_BATT_NO_CTRL);
  else
    return s.ch[channel_idx].is_up;
}

bool ch_wannabe_active(int channel_idx)
{
  if (ch_is_profile_based(channel_idx))
    return ch_consuming_profile(s.ch[channel_idx].wannabe_profile) != 0;
  else
    return s.ch[channel_idx].wannabe_up;
}

// WiP channel stats
bool read_channel_stats_modbus(int channel_idx)
{
  uint16_t ip_port = 502;
  uint8_t modbusip_unit = s.ch[channel_idx].relay_unit_id; // if this ok? writes to all units -probably not more than one listening
  IPAddress ip_address = s.ch[channel_idx].relay_ip;
  IPAddress undefined_ip = IPAddress(0, 0, 0, 0);

  //  Serial.println(F("read_channel_stats_modbus()"));

  if (s.ch[channel_idx].relay_ip == undefined_ip)
  {
    snprintf(error_msg_buf, ERROR_MSG_LEN, PSTR("Channel %d has undefined relay ip."), channel_idx + 1);
    log_msg(MSG_TYPE_WARN, error_msg_buf, false);
    return false;
  }
  yield();
  Serial.printf("Read ModBus host: [%s], ip_port: [%d], unit_id: [%d] \n", ip_address.toString().c_str(), ip_port, modbusip_unit);

  mb.task();
  yield();
  if (!mb.isConnected(ip_address))
  {
    Serial.print(F("read_channel_stats_modbus: Connecting Modbus TCP..."));
    bool cresult = mb.connect(ip_address, ip_port);
    Serial.println(cresult);
    mb.task();
  }
  yield();
  long soc = 0;

  if (mb.isConnected(ip_address))
  { // Check if connection to Modbus slave is established
    mb.task();
    Serial.println(F("Connection ok. Reading  Modbus registries."));

    int channel_variable_idx = 0; // RFU, later there could be more channels to store
    switch (s.ch[channel_idx].type)
    {
    case CH_TYPE_FRONIUS_GEN24_MODBUS_TCP:
      soc = get_mbus_value(ip_address, FRONIUSGEN24_CHASTATE_OFFSET, 1, modbusip_unit);

      Serial.print("soc:");
      Serial.println(soc);
      if (last_modbus_code == Modbus::EX_SUCCESS)
      {
        vars.set(VARIABLE_SOC_BASE_0 + channel_variable_idx, (long)((soc + 50) / 100));
      }
      else
      {
        Serial.printf(PSTR("Cannot read Soc (0x%02) \n"), Modbus::EX_SUCCESS);
      }

      break;
      // default:
    }
    mb.disconnect(ip_address); // disconnect in the end, TODO: check  memory leaks
    mb.task();
    yield();
    return true;
  }
  else
  {
    Serial.println(F("Connection failed."));
    return false;
  }
  mb.task();
  yield();
  return true;
}

void read_channels_stats()
{
  // Serial.println(F("read_channels_stats()"));
  bool ok = false;
  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
  {
    switch (s.ch[channel_idx].type)
    {
    case CH_TYPE_FRONIUS_GEN24_MODBUS_TCP:
      ok = read_channel_stats_modbus(channel_idx);
      break;
      // default:
    }
  }
  if (ok)
  {
    next_read_channels_stats_ts = time(nullptr) + READ_CHANNEL_STATS_INTERVAL_SECS;
  }
  else
  {
    next_read_channels_stats_ts = time(nullptr) + READ_CHANNEL_STATS_INTERVAL_FAILED_SECS;
  }
  return;
}
#endif

/**
 * @brief Get a channel to switch (is_rise: switch on, !is_rise: switch off) next, using channel priority
 * @details There can be multiple channels which could be switched but not all are switched at the same round
 *
 * @param is_rise
 * @return int
 */
int get_channel_to_switch_prio(bool is_rise)
{
  uint8_t matching_prio;
  int matching_prio_channel = -1;
  //  Serial.printf("get_channel_to_switch_prio is_rise %s \n", is_rise ? "true" : "false");

#ifdef BATTERY_ENABLED // new version, combine when stabile...
  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
  {
    //     Serial.printf("get_channel_to_switch_prio ch %d,  ch_is_active %s, ch_in_wannabe_state %s \n", channel_idx, ch_is_active(channel_idx) ? "true" : "false", ch_in_wannabe_state(channel_idx) ? "true" : "false");
    // select channels to switch on or change profile, select first channel with lowest priority value ie best priority
    if (is_rise && ((ch_is_profile_based(channel_idx) && !ch_in_wannabe_state(channel_idx)) || ((!s.ch[channel_idx].is_up && s.ch[channel_idx].wannabe_up))))
    {
      //   Serial.printf("get_channel_to_switch_prio ch %d wanna to be up \n", channel_idx);
      if (matching_prio_channel == -1 || matching_prio > s.ch[channel_idx].priority)
      {
        matching_prio = s.ch[channel_idx].priority;
        matching_prio_channel = channel_idx;
      }
    }
    // select channels to switch off,  select first channel (up) with highest priority value i.e. lowest priority
    if (!is_rise && !ch_is_profile_based(channel_idx) && s.ch[channel_idx].is_up && !s.ch[channel_idx].wannabe_up)
    {
      //    Serial.printf("get_channel_to_switch_prio ch %d wanna be down , matching_prio %d, priority %d\n", channel_idx, (int)matching_prio, s.ch[channel_idx].priority);
      if (matching_prio_channel == -1 || matching_prio < s.ch[channel_idx].priority)
      {
        matching_prio = s.ch[channel_idx].priority;
        matching_prio_channel = channel_idx;
      }
    }
  }
#else
  // old branch, not supporting profiles
  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
  {
    if (is_rise && !s.ch[channel_idx].is_up && s.ch[channel_idx].wannabe_up)
    { // we should rise this up, select down channel with lowest priority value
      //   Serial.printf("get_channel_to_switch_prio ch %d wanna to be up \n", channel_idx);
      if (matching_prio_channel == -1 || matching_prio > s.ch[channel_idx].priority)
      {
        matching_prio = s.ch[channel_idx].priority;
        matching_prio_channel = channel_idx;
      }
    }
    if (!is_rise && s.ch[channel_idx].is_up && !s.ch[channel_idx].wannabe_up)
    { // we should drop this channel, select up channel with highest priority value
      //   Serial.printf("get_channel_to_switch_prio ch %d wanna be down , matching_prio %d, priority %d\n", channel_idx, (int)matching_prio, s.ch[channel_idx].priority);
      if (matching_prio_channel == -1 || matching_prio < s.ch[channel_idx].priority)
      {
        matching_prio = s.ch[channel_idx].priority;
        matching_prio_channel = channel_idx;
      }
    }
  }
#endif

  return matching_prio_channel;
}

/**
 * @brief Test gpio and optionally set pin mode for gpio switches
 *
 * @param channel_idx
 * @param set_pinmode
 * @return true
 * @return false
 */

bool test_set_gpio_pinmode(int channel_idx, bool set_pinmode = true)
{
  if (is_local_relay(s.ch[channel_idx].type))
  {
    uint8_t gpio = s.ch[channel_idx].relay_id;
    // if ((gpio == 20) || (gpio == 24) || (gpio >= 28 && gpio <= 31) || (gpio > 39))
    if (!GPIO_IS_VALID_OUTPUT_GPIO(gpio))
    {
      Serial.printf("Channel %d, invalid output gpio %d\n", channel_idx, (int)gpio);
      return false;
    }
    if (set_pinmode)
    {
      pinMode(gpio, OUTPUT);
    }
    return true;
  }
  return false;
}

/**
 * @brief Switch http get relays
 *
 * @param channel_idx
 * @param up
 * @return true
 * @return false
 */
bool switch_http_relay(int channel_idx, bool up)
{
  // char error_msg[ERROR_MSG_LEN];
  char url_to_call[50];

  char response_key[20];
  bool switch_set_ok = false;
  IPAddress undefined_ip = IPAddress(0, 0, 0, 0);
  if (s.ch[channel_idx].relay_ip == undefined_ip)
  {
    snprintf(error_msg_buf, ERROR_MSG_LEN, PSTR("Channel %d has undefined relay ip."), channel_idx + 1);
    log_msg(MSG_TYPE_WARN, error_msg_buf, false);
    return false;
  }
  if (s.ch[channel_idx].type == CH_TYPE_SHELLY_1GEN)
  {
    snprintf(url_to_call, sizeof(url_to_call), "http://%s/relay/%d?turn=%s", s.ch[channel_idx].relay_ip.toString().c_str(), (int)s.ch[channel_idx].relay_unit_id, up ? "on" : "off");
    strcpy(response_key, "ison");
  }
  if (s.ch[channel_idx].type == CH_TYPE_SHELLY_2GEN)
  {
    snprintf(url_to_call, sizeof(url_to_call), "http://%s/rpc/Switch.Set?id=%d&on=%s", s.ch[channel_idx].relay_ip.toString().c_str(), (int)s.ch[channel_idx].relay_unit_id, up ? "true" : "false");
    strcpy(response_key, "was_on");
  }
  else if (s.ch[channel_idx].type == CH_TYPE_TASMOTA)
  {
    snprintf(url_to_call, sizeof(url_to_call), "http://%s/cm?cmnd=Power%d%%20%s", s.ch[channel_idx].relay_ip.toString().c_str(), (int)s.ch[channel_idx].relay_unit_id, up ? "On" : "Off");
    sprintf(response_key, "POWER%d", s.ch[channel_idx].relay_unit_id);
  }

  Serial.printf("url_to_call: %s\n", url_to_call);

  StaticJsonDocument<256> doc;
  yield();
  DeserializationError error = deserializeJson(doc, httpGETRequest(url_to_call, CONNECT_TIMEOUT_INTERNAL)); // shorter connect timeout for a local switch
  yield();
  if (error)
  {
    snprintf(error_msg_buf, ERROR_MSG_LEN, PSTR("Cannot connect channel %d switch at %s "), channel_idx + 1, s.ch[channel_idx].relay_ip.toString().c_str());
    log_msg(MSG_TYPE_WARN, error_msg_buf, false);
    Serial.println(error.f_str());
    return false;
  }
  else
  {
    Serial.println(F("Http relay switched."));
    if (doc.containsKey(response_key))
    {
      if (s.ch[channel_idx].type == CH_TYPE_SHELLY_1GEN && doc[response_key].is<bool>() && doc[response_key] == up)
        switch_set_ok = true;
      if (s.ch[channel_idx].type == CH_TYPE_SHELLY_2GEN && doc[response_key].is<bool>()) // we do not get new switch state, just check that response is ok
        switch_set_ok = true;
      else if (s.ch[channel_idx].type == CH_TYPE_TASMOTA && doc[response_key] == (up ? "ON" : "OFF"))
        switch_set_ok = true;
      if (switch_set_ok)
      {
        Serial.println("Switch set properly.");
      }
      else
      {
        snprintf(error_msg_buf, ERROR_MSG_LEN, PSTR("Switch for channel %d switch at %s not timely set."), channel_idx + 1, s.ch[channel_idx].relay_ip.toString().c_str());
        log_msg(MSG_TYPE_WARN, error_msg_buf, false);
      }
    }
    else
    {
      snprintf(error_msg_buf, ERROR_MSG_LEN, PSTR("Switch for channel  %d switch at %s, invalid response."), channel_idx + 1, s.ch[channel_idx].relay_ip.toString().c_str());
      log_msg(MSG_TYPE_WARN, error_msg_buf, false);
    }
    return true;
  }
}

/**
 * @brief Set battery control profile
 *
 * @param channel_idx
 * @return true
 * @return false if the first set_mbus_register_value timed out
 */
bool set_profile_modbus_tcp(int channel_idx)
{
  IPAddress undefined_ip = IPAddress(0, 0, 0, 0);
  if (s.ch[channel_idx].relay_ip == undefined_ip)
  {
    snprintf(error_msg_buf, ERROR_MSG_LEN, PSTR("Channel %d has undefined relay ip."), channel_idx + 1);
    log_msg(MSG_TYPE_WARN, error_msg_buf, false);
    return false;
  }
  yield();

  long StorCtl_Mod;
  long InWRte;
  long OutWRte;
  long InWRte_mbus;
  long OutWRte_mbus;

  bool cresult;
  bool first_write_timed_out;
  long OutOutWRte_SF;

  if (s.ch[channel_idx].wannabe_profile < CH_PROFILE_BATT_CHARGE_100 || s.ch[channel_idx].wannabe_profile > CH_PROFILE_BATT_DISCHARGE_EXCESS)
  {
    Serial.printf("set_profile_modbus_tcp: Invalid wannabe_profile %d\n", s.ch[channel_idx].wannabe_profile);
    return false;
  }

  switch (s.ch[channel_idx].wannabe_profile)
  {
  case CH_PROFILE_BATT_NO_CTRL: // Arska has no control over charging
    InWRte = 100;
    OutWRte = 100;
    StorCtl_Mod = 0;
    break;
  case CH_PROFILE_BATT_CHARGE_EXCESS: // let inverter decide charging rate between 0 % - 100 %, charging excess energy
    InWRte = 100;
    OutWRte = 0;
    StorCtl_Mod = 3;
    break;
  case CH_PROFILE_BATT_DISCHARGE_EXCESS: // let inverter decide discharging rate between 0 % - 100 %, discharging if consumption exceeds production
    InWRte = 0;
    OutWRte = 100;
    StorCtl_Mod = 3;
    break;
  default: // charging/discharging rate is fixed and depends on the selected (by channel rules) profile
    StorCtl_Mod = 3;
    // charge/discharge rates (InWRte, OutWRte) calculated based of profile id:s
    InWRte = (CH_PROFILE_BATT_CHARGE_0 - s.ch[channel_idx].wannabe_profile) * CH_PROFILE_BATT_STEP;
    OutWRte = (s.ch[channel_idx].wannabe_profile - CH_PROFILE_BATT_CHARGE_0) * CH_PROFILE_BATT_STEP;
  }

  uint16_t ip_port = 502;                                  // TODO: need to change?
  uint8_t modbusip_unit = s.ch[channel_idx].relay_unit_id; // if this ok? writes to all units -probably not more than one listening
  IPAddress ip_address = s.ch[channel_idx].relay_ip;
  yield();
  Serial.printf("ModBus host: [%s], ip_port: [%d], unit_id: [%d] \n", ip_address.toString().c_str(), ip_port, modbusip_unit);

  mb.task();
  yield();

#define FRONIUSGEN24_INOUTWRTE_FACTOR_MAX 40960 // max would be ca. 41 kW, (dis)charging power percentages are relative to this value
  // Calculate three variables set to inverter modbus registeries

  // This scaling factor is based on given inverter power, eg. full power for 5 kW inverter would be ca 12% (of 41 kW)
  OutOutWRte_SF = s.ch[channel_idx].relay_id * 100000 / FRONIUSGEN24_INOUTWRTE_FACTOR_MAX; // inverter power (kW, in field relay_id) * scaling

  // Calculate (dis)charging power variables and convert negative values for unsigned registers
  InWRte_mbus = InWRte >= 0 ? InWRte * OutOutWRte_SF : InWRte * OutOutWRte_SF + 65536;
  OutWRte_mbus = OutWRte >= 0 ? OutWRte * OutOutWRte_SF : OutWRte * OutOutWRte_SF + 65536;

  // Serial.printf("Writing to modbus OutWRte= %ld, InWRte = %ld, StorCtl = %ld \n", OutWRte_mbus, InWRte_mbus, StorCtl_Mod);
  sprintf(error_msg_buf, PSTR("Writing to modbus OutWRte= %ld, InWRte = %ld, StorCtl = %ld (profile %d)"), OutWRte_mbus, InWRte_mbus, StorCtl_Mod, (int)s.ch[channel_idx].wannabe_profile);

#ifdef EXTENDED_FILE_DEBUG_ENABLED
  log_msg(MSG_TYPE_ERROR, error_msg_buf, true, false);
#else
  Serial.println(error_msg_buf);
#endif
#define MODBUS_WRITE_TRIALS 2

  for (int trial_idx = 0; trial_idx < MODBUS_WRITE_TRIALS; trial_idx++)
  {
    if (!mb.isConnected(ip_address))
    {
      Serial.print(F("set_profile_modbus_tcp: Connecting Modbus TCP..."));
      cresult = mb.connect(ip_address, ip_port);
      Serial.println(cresult);
      mb.task();
    }
    yield();

    if (mb.isConnected(ip_address))
    { // Check if connection to Modbus slave is established
      mb.task();
      Serial.println(F("Connection ok. Setting Modbus registries."));
      delay(100);

      set_mbus_register_value(ip_address, modbusip_unit, FRONIUSGEN24_STORCTL_MOD_OFFSET, 0); // disable patterns first, to avoid atomaric checks

      first_write_timed_out = (last_modbus_code == Modbus::EX_TIMEOUT);

      // If the connection has timed out, disconnect (and retry)
      if (!first_write_timed_out)
      {
        set_mbus_register_value(ip_address, modbusip_unit, FRONIUSGEN24_OUTWRTE_OFFSET, OutWRte_mbus);
        set_mbus_register_value(ip_address, modbusip_unit, FRONIUSGEN24_INWRTE_OFFSET, InWRte_mbus);
        if (StorCtl_Mod != 0)
        {                                                                                                   // enable back if needed
          set_mbus_register_value(ip_address, modbusip_unit, FRONIUSGEN24_STORCTL_MOD_OFFSET, StorCtl_Mod); //
        }
      }
      mb.disconnect(ip_address); // disconnect in the end, TODO: check memory leaks
      mb.task();
      yield();
      if (!first_write_timed_out)
        return (!first_write_timed_out); // success - no timeout

#ifdef EXTENDED_FILE_DEBUG_ENABLED
      if (trial_idx == 0)
      {
        log_msg(MSG_TYPE_INFO, "Retrying set_profile_modbus_tcp() after Modbus timeout", true, false);
      }
#endif
    }
    else
    {
#ifdef EXTENDED_FILE_DEBUG_ENABLED
      log_msg(MSG_TYPE_ERROR, "Modbus connection failed.", true, false);
#else
      Serial.println(F("Connection failed."));
#endif
    }
    mb.task();
    delay(1000);
  }

  return true;
}

/**
 * @brief Sets a channel relay up/down, profile
 *
 * @param channel_idx
 * @param up
 * @return true
 * @return false
 */
bool apply_relay_state(int channel_idx, bool init_relay)
{
  relay_state_reapply_required[channel_idx] = false;

  if (s.ch[channel_idx].type == CH_TYPE_UNDEFINED)
    return false;

  bool up = s.ch[channel_idx].is_up;

  if (!init_relay && !up)
  { // channel goes normally down,
    s.ch[channel_idx].up_last_ts = time(nullptr);
    Serial.printf("Channel %d seen up now at %ld \n", channel_idx, (long)s.ch[channel_idx].up_last_ts);
  }
#ifdef STATUS_VARIABLES_ENABLED
  vars.set(VARIABLE_CHANNEL_STATUS_BASE_0 + channel_idx + 1, (long)s.ch[channel_idx].profile);
#endif

  if (ch_is_profile_based(channel_idx))
    Serial.printf("ch %d -> %d\n", channel_idx, (int)s.ch[channel_idx].profile);
  else
    Serial.printf("ch %d -> %s\n", channel_idx, up ? "HIGH  " : "LOW  ");

  ch_counters.set_state(channel_idx, up); // counters
  if (is_local_relay(s.ch[channel_idx].type))
  {
    uint8_t pin_val;
    if ((s.ch[channel_idx].type == CH_TYPE_GPIO_USR_INVERSED))
      pin_val = (up ? LOW : HIGH);
    else
      pin_val = (up ? HIGH : LOW);

#ifdef HW_SHIFTREG_ENABLED
    // local relays connected through shift register
    if (hw_templates[hw_template_idx].hw_io.shiftreg_relay_output)
    {
      if (s.ch[channel_idx].relay_id < MAX_REGISTER_BITS)
      {
        Serial.printf("Setting register bit %d %s, %d ->", s.ch[channel_idx].relay_id, pin_val == HIGH ? "HIGH" : "LOW", register_out);
        bitWrite(register_out, s.ch[channel_idx].relay_id, pin_val); // TODO: add mapping from relay_id to bit, it is not necessarily same bits, or lock the ui
        // Serial.println(register_out);
        //  Serial.printf("register_out %d\n", (int)register_out);
        updateShiftRegister();
        return true;
      }
      else
      {
        Serial.printf("Channel %d shiftreg relay id %d invalid.\n", channel_idx, s.ch[channel_idx].relay_id);
        return false; // invalid id
      }
    }
#endif
    // local relays connected to gpio
    if (test_set_gpio_pinmode(channel_idx, init_relay))
    {
      Serial.printf("Setting gpio  %d %s\n", s.ch[channel_idx].relay_id, pin_val == HIGH ? "HIGH" : "LOW");
      digitalWrite(s.ch[channel_idx].relay_id, pin_val);
      return true;
    }
    else
      return false; // invalid gpio
  }

  // do not try to connect if there is no wifi client initiated - or we should to get an error
  else if (wifi_sta_connected && is_wifi_relay(s.ch[channel_idx].type))
  {
    switch_http_relay(channel_idx, up);
    return true;
  }
#ifdef BATTERY_ENABLED
  else if (wifi_sta_connected && ch_is_profile_based(channel_idx))
  {
    if ((s.ch[channel_idx].type == CH_TYPE_FRONIUS_GEN24_MODBUS_TCP))
    {
      set_profile_modbus_tcp(channel_idx);
    }
  }

#endif

  return false;
}
/**
 * @brief Check which channels can be raised /dropped
 *
 */
void calculate_channel_states()
{
  bool is_forced;
  bool print_debug_info = false; // for problem solving / debugging
  float channel_phase_current;
  bool channel_is_load_controlled;
  float current_capacity_available = 9999;
#ifdef LOAD_MGMT_ENABLED
  current_capacity_available = load_manager_capacity_a;
#endif
  int channel_idx;
  // loop channels and check whether channel should be up
  for (int channel_idx_ = 0; channel_idx_ < CHANNEL_COUNT; channel_idx_++)
  {
    channel_idx = ch_prio_sorted[channel_idx_]; // handle in priority order - if capacity is limited only best priority can be switch on

    chstate_transit[channel_idx] &= ~CH_STATE_MINIMUM_UPTIME; // clear bit

    if (s.ch[channel_idx].type == CH_TYPE_UNDEFINED)
    {
      s.ch[channel_idx].wannabe_up = false;
      s.ch[channel_idx].wannabe_profile = CH_PROFILE_DOWN;
      chstate_transit[channel_idx] = CH_STATE_NONE;
      continue;
    }

    // reset rule_active variable
    bool wait_minimum_uptime = (ch_counters.get_duration_in_this_state(channel_idx) < s.ch[channel_idx].uptime_minimum); // channel must stay up minimum time
    if (print_debug_info)
      Serial.printf("\ncalculate_channel_states channel_idx %d, wait_minimum_uptime %s, duration %d\n", channel_idx, wait_minimum_uptime ? "true" : "false", ch_counters.get_duration_in_this_state(channel_idx));

    if (s.ch[channel_idx].force_state_until_ts == -1)
    { // force down
      s.ch[channel_idx].force_state_until_ts = 0;
      wait_minimum_uptime = false;
    }

#ifdef LOAD_MGMT_ENABLED

    // channel down and under loadm management control
    channel_phase_current = s.ch[channel_idx].load / WATTS_TO_AMPERES_FACTOR / s.load_manager_phase_count;
    channel_is_load_controlled = (s.ch[channel_idx].load > 0);

   
   // if (s.load_manager_active && ((!ch_is_profile_based(channel_idx) && !s.ch[channel_idx].is_up && channel_is_load_controlled) || ch_is_profile_based(channel_idx)))
   // skip channels with load = 0
   if (s.load_manager_active &&  channel_is_load_controlled && ((!ch_is_profile_based(channel_idx) && !s.ch[channel_idx].is_up) || ch_is_profile_based(channel_idx)))
    {
      if (!ch_is_profile_based(channel_idx) && channel_phase_current > current_capacity_available)
      {
        if (print_debug_info)
          Serial.printf(PSTR("DEBUG: Not available capacity for channel %d to get up, %f\n"), channel_idx, current_capacity_available);
        s.ch[channel_idx].wannabe_up = false;
        s.ch[channel_idx].wannabe_profile = CH_PROFILE_DOWN;
        chstate_transit[channel_idx] = CH_STATE_BYLMGMT_NOCAPACITY;
        continue; // cannot switch on
      }
      if (time(nullptr) - load_manager_overload_last_ts < s.load_manager_reswitch_moratorium_m * 60)
      {
        if (print_debug_info)
          Serial.printf("DEBUG: Load manager moratorium , channel %d \n", channel_idx);
        s.ch[channel_idx].wannabe_up = false;
        s.ch[channel_idx].wannabe_profile = CH_PROFILE_DOWN;
        chstate_transit[channel_idx] = CH_STATE_BYLMGMT_MORATORIUM;
        continue; // cannot switch on
      }
    }

#endif

    is_forced = (is_force_state_valid(channel_idx));

    if (print_debug_info)
      Serial.printf("DEBUG:  channel_idx %d is_forced %s\n", channel_idx, is_forced ? "true" : "false");

    if (is_forced)
    {
      s.ch[channel_idx].wannabe_profile = s.ch[channel_idx].force_state_profile;
      s.ch[channel_idx].wannabe_up = (s.ch[channel_idx].wannabe_profile == CH_PROFILE_UP); // still support wannabe_up, TODO: use only profiles
      chstate_transit[channel_idx] = CH_STATE_BYFORCE;
      Serial.println("CH_STATE_BYFORCE");
    }
    else if (!ch_is_profile_based(channel_idx))
    {
      if (wait_minimum_uptime && s.ch[channel_idx].profile == CH_PROFILE_UP) // stay in this profile
      {
        chstate_transit[channel_idx] |= CH_STATE_MINIMUM_UPTIME;
        s.ch[channel_idx].wannabe_profile = s.ch[channel_idx].profile;
        Serial.println("wait_minimum_uptime");
        continue;
      }
    }

    //  Serial.print("ch_in_wannabe_state(channel_idx):");
    //  Serial.println(ch_in_wannabe_state(channel_idx));

    // reset
    for (int rule_idx = 0; rule_idx < CHANNEL_RULES_MAX; rule_idx++)
    {
      s.ch[channel_idx].rules[rule_idx].rule_active = false;
    }

    if (!ch_in_wannabe_state(channel_idx) && is_forced)
    {

#ifdef LOAD_MGMT_ENABLED
      if (s.ch[channel_idx].wannabe_profile == CH_PROFILE_UP)
      {
        current_capacity_available -= channel_phase_current;
      }
#endif

      Serial.print("forcing to a new state:");
      Serial.println(s.ch[channel_idx].wannabe_profile);
      continue; // forced, not checking channel rules
    }
    else if (is_forced)
    {
      // Serial.println("forcing to the current state.");
      continue; // forced, not checking channel rules
    }

    // Now checking normal state based rules
    s.ch[channel_idx].wannabe_up = false;
    s.ch[channel_idx].wannabe_profile = s.ch[channel_idx].default_profile;

    // loop channel targets until there is match (or no more targets)
    bool statement_true;
    // if no statetements -> false (or default)
    int nof_matching_rules = 0;
    int nof_valid_statements;
    bool one_or_more_failed;

    for (int rule_idx = 0; rule_idx < CHANNEL_RULES_MAX; rule_idx++)
    {
      if (print_debug_info)
        Serial.printf("rule_idx: %d\n", rule_idx);
      nof_valid_statements = 0;
      one_or_more_failed = false;
      // now loop the statement until end or false statement
      for (int statement_idx = 0; statement_idx < RULE_STATEMENTS_MAX; statement_idx++)
      {
        statement_st *statement = &s.ch[channel_idx].rules[rule_idx].statements[statement_idx];
        if (statement->variable_id != -1) // statement defined
        {
          nof_valid_statements++;
          statement_true = vars.is_statement_true(statement, false, channel_idx);
          if (print_debug_info)
            Serial.printf("statement_idx %d, variable_id: %d, %s\n", statement_idx, statement->variable_id, statement_true ? "true" : "false");

          if (!statement_true)
          {
            one_or_more_failed = true;
            break;
          }
        }
      } // statement loop

      if (!(nof_valid_statements == 0) && !one_or_more_failed)
      { // rule  matches
        if (print_debug_info)
          Serial.printf("the rule is matching\n");

        if (ch_is_profile_based(channel_idx))
        {
          if (print_debug_info)
            Serial.printf("DEBUG ch %d set wannabe_profile <- rule (%d) profile %d\n", channel_idx, rule_idx, s.ch[channel_idx].rules[rule_idx].profile);
          s.ch[channel_idx].wannabe_profile = s.ch[channel_idx].rules[rule_idx].profile; // set
        }
        else
        {
          s.ch[channel_idx].wannabe_up = s.ch[channel_idx].rules[rule_idx].on; // set
        }

        chstate_transit[channel_idx] = CH_STATE_BYRULE;
        s.ch[channel_idx].rules[rule_idx].rule_active = true;
#ifdef LOAD_MGMT_ENABLED
        // TODO BATTERY: do we estimate capacity available?, we do not know
        if (s.ch[channel_idx].is_up != s.ch[channel_idx].wannabe_up)
        {
          current_capacity_available -= channel_phase_current;
        }
#endif
        if (!s.ch[channel_idx].rules[rule_idx].rule_active)
        {
          // report debug change
          if (print_debug_info)
            Serial.printf("channel_idx %d, rule_idx %d matches, channel wannabe_up: %s, tested %d rules.\n", channel_idx, rule_idx, s.ch[channel_idx].wannabe_up ? "true" : "false", nof_valid_statements);
        }
        nof_matching_rules++;
        break; // no more rule testing
      }
    } // rules/rule loop
    //
    // no rules match, using default value
    if (print_debug_info)
      Serial.printf("nof_matching_rules %d\n", nof_matching_rules);
    if (nof_matching_rules == 0)
    {
      chstate_transit[channel_idx] = CH_STATE_BYDEFAULT;
      if (ch_is_profile_based(channel_idx))
      {
        if (print_debug_info)
          Serial.printf("DEBUG ch %d set wannabe_profile <- rule default profile %d\n", channel_idx, s.ch[channel_idx].default_profile);
        s.ch[channel_idx].wannabe_profile = s.ch[channel_idx].default_profile; // set
      }
      else
      {
        s.ch[channel_idx].wannabe_up = s.ch[channel_idx].default_state; // set
      }
    }
    yield();
  } // channel loop

  /* experimental code  VARIABLE_BEEN_UP_AGO_HOURS_0
  // first test, move to channel loop when ready
  time_t since_last_up_secs = time(nullptr) - s.ch[0].up_last_ts;
  if (since_last_up_secs<0 || since_last_up_secs> (SECONDS_IN_DAY*30)) {
    Serial.printf("Not valid since_last_up_secs %ld\nn",(long)since_last_up_secs);
    vars.set_NA(VARIABLE_BEEN_UP_AGO_HOURS_0);
  }
  else {
     vars.set(VARIABLE_BEEN_UP_AGO_HOURS_0, (long)(round(since_last_up_secs / 360))); //1 decimal
  }
   */
}

/**
 * @brief Set relays up and down
 * @details  MAX_CHANNELS_SWITCHED_AT_TIME defines how many channel can be switched at time \n
 *
 *
 */
void set_relays(bool grid_protection_delay_used)
{
  // check if random delay is used (optional way:we could also limit rise_count?)
  if (grid_protection_delay_used && (time(nullptr) < (current_period_start_ts + grid_protection_delay_interval)))
  {
    Serial.printf(PSTR("Grid protection delay %ld of %d secs, %ld left\n"), grid_protection_delay_interval, (current_period_start_ts + grid_protection_delay_interval - time(nullptr)));
    return;
  }

  int rise_count = 0;
  int drop_count = 0;
  int change_profile_count = 0;
  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
  {
    if (s.ch[channel_idx].type == CH_TYPE_UNDEFINED)
      continue;
#ifdef BATTERY_ENABLED // proto, merge later
    // handle two_way ie battery profile change only on rise phase
    if (ch_is_profile_based(channel_idx))
    {
      if (!ch_in_wannabe_state(channel_idx))
      {
        rise_count++;
        change_profile_count++;
      }
    }
    else
    {
      if (!s.ch[channel_idx].is_up && s.ch[channel_idx].wannabe_up)
        rise_count++;
      if (s.ch[channel_idx].is_up && !s.ch[channel_idx].wannabe_up)
        drop_count++;
    }

#else
    if (!s.ch[channel_idx].is_up && s.ch[channel_idx].wannabe_up)
      rise_count++;
    if (s.ch[channel_idx].is_up && !s.ch[channel_idx].wannabe_up)
      drop_count++;
#endif
  }
  if (rise_count > 0 || drop_count > 0)
    Serial.printf("set_relays rise_count: %d, drop_count: %d\n", rise_count, drop_count);

  int switchings_to_todo;
  bool is_rise;
  int oper_count;

#define DROP_CHANNEL 0
#define RISE_CHANNEL 1
  for (int drop_rise = DROP_CHANNEL; drop_rise <= RISE_CHANNEL; drop_rise++)
  { // first round 0 drops, second round 1 rises
    is_rise = (drop_rise == RISE_CHANNEL);
    oper_count = is_rise ? rise_count : drop_count;
    switchings_to_todo = min(oper_count, MAX_CHANNELS_SWITCHED_AT_TIME);

#ifdef LOAD_MGMT_ENABLED
    // overload, drop all channels marked, and change profiles
    /* if (load_manager_capacity_a < 0 && (drop_rise == RISE_CHANNEL))
       switchings_to_todo = drop_count;*/
    if (load_manager_capacity_a < 0)
    {
      switchings_to_todo = (drop_rise == DROP_CHANNEL) ? drop_count : change_profile_count;
    }

#endif

    for (int i = 0; i < switchings_to_todo; i++)
    {
      int ch_to_switch = get_channel_to_switch_prio(is_rise); // return in priority order

      if (ch_is_profile_based(ch_to_switch))
      {
        Serial.printf("Switching ch %d from %d -> %d\n", ch_to_switch, s.ch[ch_to_switch].profile, s.ch[ch_to_switch].wannabe_profile);

        s.ch[ch_to_switch].profile = s.ch[ch_to_switch].wannabe_profile; // set even if communication error to prevent blocking
        s.ch[ch_to_switch].is_up = ch_is_active(ch_to_switch);           // for activity statistics
      }
      else
      {
        Serial.printf("Switching ch %d  (%d) from %d -> %d\n", ch_to_switch, s.ch[ch_to_switch].relay_id, s.ch[ch_to_switch].is_up, is_rise);
        s.ch[ch_to_switch].is_up = is_rise;
        s.ch[ch_to_switch].profile = drop_rise;
      }
      apply_relay_state(ch_to_switch, false);
    }
  }
}

#ifdef PRICE_ELERING_ENABLED
#define ELERING_CC_COUNT 4
struct elering_cc_st
{
  char entsoe_country_code[17]; //!< identifier used in data structures
  char elering_country_code[3];
};

const elering_cc_st elering_ccs[ELERING_CC_COUNT] =
    {{"10Y1001A1001A39I", "ee"},
     {"10YFI-1--------U", "fi"},
     {"10YLV-1001A00074", "lv"},
     {"10YLT-1001A0008Q", "lt"}};

bool get_backup_country_code(const char *entsoe_country_code, char *backup_country_code)
{
  for (int i = 0; i < ELERING_CC_COUNT; i++)
    if (strcmp(elering_ccs[i].entsoe_country_code, entsoe_country_code) == 0)
    {
      strcpy(backup_country_code, elering_ccs[i].elering_country_code);
      return true;
    }
  return false;
}
bool get_entsoe_country_code(const char *backup_country_code, char *entsoe_country_code)
{
  for (int i = 0; i < ELERING_CC_COUNT; i++)
    if (strcmp(elering_ccs[i].elering_country_code, backup_country_code) == 0)
    {
      strcpy(entsoe_country_code, elering_ccs[i].entsoe_country_code);
      return true;
    }
  return false;
}

// handle timeseries pointed by prices_in
bool get_price_data_elering(char *country_code)
{
  Serial.printf("get_price_data_elering \n");

  WiFiClientSecure client_https;
  char url[120];
  Serial.printf("Elering country code: %s\n", country_code);
  time_t history_wanted_min_ts, future_wanted_max_ts; // we do not need prices out of this range

  tm tm_struct;
  String line;
  int sep1, sep2;
  String ts_string, val_string;
  time_t ts;
  float price;
  char query_period_start_str[30];
  char query_period_end_str[30];
  int price_rows = 0;
  time_t ts_min = 4102444800;
  time_t ts_max = 0; // in the future
  time_t ts_min_stored;
  // time_t ts_window_start = -1;
  // long prices_local[MAX_PRICE_PERIODS];
  bool response_is_chunked = false;

  if (!setCACertificate(&client_https, nullptr, elering_ca_filename, "Elering", s.disable_ca_checks))
    return false;

  client_https.setTimeout(15); // was 15 Seconds
  client_https.setHandshakeTimeout(5);

  yield();

  if (!connect_https_with_check(&client_https, host_prices_elering, httpsPort, "Elering"))
    return false;

  yield();

  get_price_query_range(time(nullptr), &history_wanted_min_ts, &future_wanted_max_ts, nullptr, nullptr);

  gmtime_r(&history_wanted_min_ts, &tm_struct);
  snprintf(query_period_start_str, sizeof(query_period_start_str), "%04d-%02d-%02dT%02d%%3A%02d%%3A00Z", tm_struct.tm_year + 1900, tm_struct.tm_mon + 1, tm_struct.tm_mday, tm_struct.tm_hour, tm_struct.tm_min);
  gmtime_r(&future_wanted_max_ts, &tm_struct);
  snprintf(query_period_end_str, sizeof(query_period_end_str), "%04d-%02d-%02dT%02d%%3A%02d%%3A00Z", tm_struct.tm_year + 1900, tm_struct.tm_mon + 1, tm_struct.tm_mday, tm_struct.tm_hour, tm_struct.tm_min);

  Serial.printf("Query period: %s - %s\n", query_period_start_str, query_period_end_str);

  client_https.setTimeout(15); // was 15 Seconds
  delay(1000);

  /// api/nps/price/csv?start=2020-05-31T20%3A59%3A59.999Z&end=2020-06-30T20%3A59%3A59.999Z&fields=fi
  snprintf(url, sizeof(url), "/api/nps/price/csv?start=%s&end=%s&fields=%s", query_period_start_str, query_period_end_str, country_code);

  Serial.printf("Requesting URL: %s\n", url);

  client_https.print(String("GET ") + url + " HTTP/1.0\r\n" +
                     "Host: " + host_prices_elering + "\r\n" +
                     "User-Agent: ArskaNodeESP\r\n" +
                     "Connection: close\r\n\r\n");

  // Serial.println("request sent");
  if (client_https.connected())
    Serial.println("client_https connected");
  else
  {
    Serial.println("client_https not connected");
    return false;
  }
  ChunkReader chunk_reader(client_https, "");
  yield();

  unsigned long task_started = millis();
  while (client_https.connected())
  {
    String lineh = client_https.readStringUntil('\n');
    if (lineh.startsWith("Transfer-Encoding:") && lineh.indexOf("chunked") >= 0)
    {
      response_is_chunked = true;
      // endOfChunks = false; // init static

      Serial.println("Chunked data");
    }

    //  Serial.println(lineh);
    if (lineh == "\r")
    {
      Serial.println("headers received");
      break;
    }
    if (millis() - task_started > 10000)
    {
      Serial.println(PSTR("Timeout in receiving headers"));
      // client_https.stop();
      clean_stop_client(client_https);

      return false;
    }
    yield();
  }

  Serial.println(F("Waiting the document"));
  bool missing_initiated = false;

  delay(1000);
  while (client_https.available())
  {
    // prepare for missing data points, do not initiate before we get some data
    if (!missing_initiated)
    {
      for (int i = 0; i < prices_in->n(); i++)
      {
        prices_in->set_by_pos(i, VARIABLE_LONG_UNKNOWN); // VARIABLE_LONG_MISSING
      }
      missing_initiated = true;
    }

    // #pragma message("REMOVE THIS, simulates failing connection before all prices are received")
    //     Serial.println(" REMOVE THIS, simulates failing connection before all prices are received ");
    //     break;

    if (response_is_chunked)
    {
      //  line = read_http11_line(&client_https);
      // line = read_chunked_line(client_https, "");
      line = chunk_reader.read_line();
      line.trim();
      //   Serial.print(line);
    }
    else
    {
      line = client_https.readStringUntil('\n');
    }

    line.trim();
    line.replace("\"", "");
    sep1 = line.indexOf(";");
    sep2 = line.lastIndexOf(";");
    // Serial.printf("%s  (%d,%d)\n ",line.c_str(),sep1,sep2);
    if (sep1 > -1 && sep2 > -1 && sep2 > sep1)
    {
      ts_string = line.substring(0, sep1);
      ts_string.trim(); // remove?

      val_string = line.substring(sep2 + 1);
      val_string.trim(); // remove?
      val_string.replace(",", ".");
      ts = ts_string.toInt();
      //   if (ts > ACCEPTED_TIMESTAMP_MINIMUM )
      if (ts >= history_wanted_min_ts && ts <= future_wanted_max_ts) // handle only values in range, there should be no extra from Elering anyway
      {
        price = val_string.toFloat();
        // Serial.printf("-> |%s],  |%s| -> ",  ts_string.c_str(), val_string.c_str());
        //    Serial.printf("%lu,  %f\n", ts, price);
        //   price_idx = price_rows % MAX_PRICE_PERIODS;
        //   prices_local[price_idx] = (long)(price * 100 + 0.5);
        price_rows++;
        ts_min = min(ts_min, ts);
        ts_max = max(ts_max, ts);
#ifdef MTU15M_ENABLED
        ts_min_stored = get_hour_start_ts(ts_max) - MAX_PRICE_PERIODS * PRICE_RESOLUTION_SEC + SECONDS_IN_HOUR;

        SECONDS_IN_HOUR *(int)((ts_max - (MAX_PRICE_PERIODS)*PRICE_RESOLUTION_SEC) / SECONDS_IN_HOUR - 1) + SECONDS_IN_HOUR;

        // ts_min_stored = ts_max - (MAX_PRICE_PERIODS-1) * PRICE_RESOLUTION_SEC;
        if (prices_in->start() != ts_min_stored)
        {
          prices_in->set_store_start(ts_min_stored);
        }

        prices_in->set(ts, (long)(price * 100 + 0.5));

#endif
      }
    }
  } // while

  // client_https.stop();
  clean_stop_client(client_https);

  yield();

  if (price_rows < 47)
  {
    Serial.println(F("Incomplete price data from Elering"));
    return false;
  }

#ifdef MTU15M_ENABLED
  // maybe check for success...
  // prices_in->debug_print();
  prices_in->fill_gaps();
  prices_expires_ts = ts_max - (10 * SECONDS_IN_HOUR); // prices for next day should come after 12hUTC, so no need to query before that
  Serial.printf("prices_expires_ts %lu\n", prices_expires_ts);
  Serial.println(F("Finished succesfully get_price_data_elering."));

  prices_in->apply_pricemodifier(false);
  prices_in->debug_print();

  Serial.printf("MTU15M_ENABLED get_price_data_elering end ok.\n");
  return true;
#endif

  return false;
}
#endif

#ifdef OTA_DOWNLOAD_ENABLED

String update_releases = "{}"; // software releases for updates, cached in RAM
String update_release_selected = "";
time_t release_cache_expires_ts = 0;
/**
 * @brief Get firmware releases from download web server
 *
 * @return true
 * @return false
 */

bool get_releases()
{
  if (release_cache_expires_ts > time(nullptr))
  {
    Serial.println(F("Release cache still valid. No query."));
    return true;
  }

  WiFiClientSecure client_https;

  if (s.disable_ca_checks)
  {
    Serial.println(F("Connecting Arska install site without CA check."));
    client_https.setInsecure();
  }
  else
  {
    setCACertificate(&client_https, letsencrypt_ca_certificate, nullptr, "Firmware", s.disable_ca_checks);
  }
  if (!client_https.connect(RELEASES_HOST, 443))
  {
    Serial.println(F("Cannot get release info from the firmware site."));
    return false;
  }

  client_https.print("GET " RELEASES_URL " HTTP/1.1\r\n"
                     "Host: " RELEASES_HOST "\r\n"
                     "User-Agent: ArskaNoderESP\r\n"
                     "Connection: close\r\n\r\n");

  while (client_https.connected())
  {
    String lineh = client_https.readStringUntil('\n');
    if (lineh == "\r")
    {
      break;
    }
  }

  if (client_https.connected())
  {
    update_releases = client_https.readString();
    Serial.println(update_releases);
    release_cache_expires_ts = time(nullptr) + 2 * SECONDS_IN_HOUR;
  }

  // client_https.stop();
  clean_stop_client(client_https);

  return true;
}
/**
 * @brief // Callback called after succesful flash(program) update
 *
 */
void flash_update_ended()
{
  Serial.println("flash_update_ended:HTTP update process finished");
  // set phase to enable fs version check after next boot
  s.ota_update_phase = OTA_PHASE_FWUPDATED_CHECKFS;
  writeToEEPROM();
  delay(1000);
  todo_in_loop_restart = true;
}

// declare
bool create_shadow_settings();

/**
 * @brief Download and update flash(program), restarts the device if successful
 *
 * @return t_httpUpdate_return
 */

t_httpUpdate_return update_program()
{
  Serial.printf(PSTR("Updating firmware to version %s\n"), update_release_selected.c_str());
  if (String(VERSION_BASE).equals(update_release_selected))
  {
    Serial.println(F("No need for firmware update."));
    return HTTP_UPDATE_NO_UPDATES;
  }
  // create shadow settings file
  create_shadow_settings();

  WiFiClientSecure client_https;
  Serial.println("update_program");

  if (s.disable_ca_checks)
  {
    Serial.println(F("Connecting Arska install site without CA check."));
    client_https.setInsecure();
  }
  else
  {
    setCACertificate(&client_https, letsencrypt_ca_certificate, nullptr, "Firmware", s.disable_ca_checks);
  }

  client_https.setTimeout(15); // timeout for SSL fetch
  String file_to_download = "/arska-install/files/" + String(HWID) + "/" + update_release_selected + "/firmware.bin";
  Serial.println(file_to_download);

  // TODO: maybe not call from web fetch update
  httpUpdate.onEnd(flash_update_ended); // change update phase after succesful update but before restart
  t_httpUpdate_return result = httpUpdate.update(client_https, host_releases, 443, file_to_download);

  return result;
}
/**
 * @brief Callback called after succesfull filesystem update
 *
 */
void fs_update_ended()
{
  Serial.println("CALLBACK:  FS HTTP update process finished");
  // set phase to none/finished
  s.ota_update_phase = OTA_PHASE_NONE;
  writeToEEPROM();
}

/**
 * @brief Download and update littlefs filesystem
 *
 * @return t_httpUpdate_return
 */
t_httpUpdate_return update_fs()
{
  Serial.printf(PSTR("Updating filesystem to version %s\n"), VERSION_BASE); // oli VERSION_BASE
  if (String(VERSION_BASE).equals(version_fs_base))
  {
    Serial.println(F("No need for filesystem update."));
    return HTTP_UPDATE_NO_UPDATES;
  }
  WiFiClient wifi_client;
  FILESYSTEM.end();

  // TODO: update to new version without String when you can test it
  String file_to_download = "http://" + String(host_releases) + "/arska-install/files/" + String(HWID) + "/" + String(VERSION_BASE) + "/" + fs_filename;
  Serial.println(file_to_download);

  httpUpdate.onEnd(fs_update_ended); // change update phase after succesful update but before restart
  t_httpUpdate_return update_ok = httpUpdate.updateSpiffs(wifi_client, file_to_download.c_str(), "");
  if (update_ok == HTTP_UPDATE_FAILED)
  {
    Serial.println(F("Filesystem update failed!"));
    FILESYSTEM.begin(); // remount
    return update_ok;
  }
  if (update_ok == HTTP_UPDATE_OK)
  {
    Serial.println(F("Restarting after filesystem update."));
    log_msg(MSG_TYPE_FATAL, "Restarting after filesystem update.", false);

    ESP.restart(); // Restart to recreate cache files etc
  }
  return update_ok;
}
/**
 * @brief Update flash(program) or filesystem
 *
 * @param cmd
 */
void update_firmware_partition(uint8_t partition_type = U_FLASH)
{
  Serial.printf(PSTR("update_firmware_partition cmd %d, ota_update_phase %d"), (int)partition_type, s.ota_update_phase);
  t_httpUpdate_return update_result;
  if (partition_type == U_FLASH)
  {
    now_updating = partition_type;
    update_result = update_program();
  }
  else
  {
    if (s.ota_update_phase == OTA_PHASE_FWUPDATED_CHECKFS || true) // phase check disabled, maybe not always updated
    {
      now_updating = partition_type;
      update_result = update_fs();
    }
    else
    {
      Serial.printf(PSTR("Filesystem update requested but phase %d does not match.\n"), (int)s.ota_update_phase);
      Serial.println(s.ota_update_phase);
      return; // not correct update phase, should not normally end up here
    }
  }
  switch (update_result)
  {
  case HTTP_UPDATE_FAILED:
    Serial.printf("HTTP_UPDATE_FAILED Error (%d): %s\n", httpUpdate.getLastError(), httpUpdate.getLastErrorString().c_str());
    break;

  case HTTP_UPDATE_NO_UPDATES:
    Serial.println("HTTP_UPDATE_NO_UPDATES");
    break;

  case HTTP_UPDATE_OK:
    Serial.println("HTTP_UPDATE_OK");
    break;
  }
  now_updating = 255; // update finished
}

// The other html pages come from littlefs filesystem, but on update we do not want to be dependant on that

// minified from/data/update.html with https://www.textfixer.com/html/compress-html-compression.php
//  no double quotes, no onload etc with strinb params, no double slash // comments

// only manual update, automatic is integrated
// const char update_page_html[] PROGMEM = "<html><head> <!-- Copyright Netgalleria Oy 2023, Olli Rinne, Unminimized version: /data/update.html --> <title>Arska update</title> <script src='https://cdnjs.cloudflare.com/ajax/libs/jquery/3.6.0/jquery.min.js'></script> <style> body { background-color: #fff; margin: 1.8em; font-size: 20px; font-family: lato, sans-serif; color: #485156; } .indent { margin-left: 2em; clear: left; } a { cursor: pointer; border-bottom: 3px dotted #485156; color: black; text-decoration: none; } </style></head><body> <script> window.addEventListener('load', (event) => { init_document(); }); let hw = ''; let load_count = 0; let VERSION_SHORT = ''; function init_document() { if (window.jQuery) { /* document.getElementById('frm2').addEventListener('submit', (event) => { return confirm('Update software, this can take several minutes.'); });*/ $.ajax({ url: '/application', dataType: 'json', async: false, success: function (data, textStatus, jqXHR) { VERSION_SHORT = data.VERSION_SHORT; $('#ver_sw').text(data.VERSION); $('#ver_fs').text(data.version_fs); }, error: function (jqXHR, textStatus, errorThrown) { console.log('Cannot get /application', textStatus, jqXHR.status); } }); } else { console.log('Cannot load jQuery library'); } } function _(el) { return document.getElementById(el); } function upload() { var file = _('firmware').files[0]; var formdata = new FormData(); formdata.append('firmware', file); var ajax = new XMLHttpRequest(); ajax.upload.addEventListener('progress', progressHandler, false); ajax.addEventListener('load', completeHandler, false); ajax.addEventListener('error', errorHandler, false); ajax.addEventListener('abort', abortHandler, false); ajax.open('POST', 'doUpdate'); ajax.send(formdata); } function progressHandler(event) { _('loadedtotal').innerHTML = 'Uploaded ' + event.loaded + ' bytes of ' + event.total; var percent = (event.loaded / event.total) * 100; _('progressBar').value = Math.round(percent); _('status').innerHTML = Math.round(percent) + '&percnt; uploaded... please wait'; } function reloadAdmin() { window.location.href = '/update'; } function completeHandler(event) { _('status').innerHTML = event.target.responseText; _('progressBar').value = 0; setTimeout(reloadAdmin, 20000); } function errorHandler(event) { _('status').innerHTML = 'Upload Failed'; } function abortHandler(event) { _('status').innerHTML = 'Upload Aborted'; } </script> <h1>Arska firmware and filesystem update</h1> <div class='indent'> <p><a href='/settings?format=file'>Backup configuration</a> before starting upgrade.</p><br> </div> <div id='div_upd1'> <h3>Upload firmware files</h3> <div class='indent'> <p>Download files from <a href='https://iot.netgalleria.fi/arska-install/'>the installation page</a> or build from <a href='https://github.com/Netgalleria/arska-node'>the source code</a>. Update software (firmware.bin) first and filesystem (littlefs.bin) after that. After update check version data from the bottom of the page - update could be succeeded even if you get an error message. </p> <form id='frm1' method='post' enctype='multipart/form-data'> <input type='file' name='firmware' id='firmware' onchange='upload()'><br> <progress id='progressBar' value='0' max='100' style='width:250px;'></progress> <h2 id='status'></h2> <p id='loadedtotal'></p> </form> </div> </div> Current versions:<br> <table><tr><td>Firmware:</td><td><span id='ver_sw'>*</span></td></tr><tr><td>Filesystem:</td><td><span id='ver_fs'>*</span></td></tr></table> <br><a href='/'>Return to Arska</a></body></html>";
const char update_page_html[] PROGMEM = "<html><head><!-- Copyright Netgalleria Oy 2023, Olli Rinne, Unminimized version: /data/update.html --><title>Arska update</title><script src='https://cdnjs.cloudflare.com/ajax/libs/jquery/3.6.0/jquery.min.js'></script><style>body {background-color: #fff;margin: 1.8em;font-size: 20px;font-family: lato, sans-serif;color: #485156;}.indent {margin-left: 2em;clear: left;}a {cursor: pointer;border-bottom: 3px dotted #485156;color: black;text-decoration: none;}</style></head><body><script>window.addEventListener('load', (event) => {update_status();});function update_status() {if (window.jQuery) {$.ajax({url: '/application',dataType: 'json',async: false,success: function (data, textStatus, jqXHR) {var now_updating = 255;   $('#ver_sw').text(data.VERSION); if (data.now_updating == 0) {$('#ver_sw').append(', <b>now updating!</b>');} $('#ver_fs').text(data.version_fs); console.log('now_updating',data.now_updating); if (data.now_updating == 100) {$('#ver_fs').append(', <b>now updating!</b>');} if (data.now_updating==255) { $('#frm1').show(1000); } else { $('#frm1').hide(1000); setTimeout(function () { update_status(); }, 5000); }},error: function (jqXHR, textStatus, errorThrown) {console.log('Cannot get /application', textStatus, jqXHR.status);},});} else {console.log('Cannot load jQuery library');}} function _(el) {return document.getElementById(el);}function upload() {var file = _('firmware').files[0];var formdata = new FormData();formdata.append('firmware', file);var ajax = new XMLHttpRequest();ajax.upload.addEventListener('progress', progressHandler, false);ajax.addEventListener('load', completeHandler, false);ajax.addEventListener('error', errorHandler, false);ajax.addEventListener('abort', abortHandler, false);ajax.open('POST', 'doUpdate');ajax.send(formdata);}function progressHandler(event) {_('loadedtotal').innerHTML = 'Uploaded ' + event.loaded + ' bytes of ' + event.total;var percent = (event.loaded / event.total) * 100;_('progressBar').value = Math.round(percent);_('status').innerHTML = Math.round(percent) + '&percnt; uploaded... please wait';}function reloadAdmin() {window.location.href = '/update';}function completeHandler(event) {_('status').innerHTML = event.target.responseText;_('progressBar').value = 0;setTimeout(reloadAdmin, 20000);}function errorHandler(event) {_('status').innerHTML = 'Upload Failed';}function abortHandler(event) {_('status').innerHTML = 'Upload Aborted';}</script><h1>Arska firmware and filesystem update</h1><div class='indent'><p><a href='/settings?format=file'>Backup configuration</a> before starting upgrade.</p><br /></div><div id='div_upd1'><h3>Upload firmware files</h3><div class='indent'><p>Download files from <a href='https://iot.netgalleria.fi/arska-install/'>the installation page</a> or build from <a href='https://github.com/Netgalleria/arska-node'>the source code</a>. Update software (firmware.bin) first and filesystem (littlefs.bin) after that if not automatically updated. After update check version data from the bottom of the page - update could be succeeded even if you get an error message.</p><form id='frm1' method='post' enctype='multipart/form-data'><input type='file' name='firmware' id='firmware' onchange='upload()' /><br /><progress id='progressBar' value='0' max='100' style='width: 250px;'></progress><h2 id='status'></h2><p id='loadedtotal'></p></form></div></div>Current versions:<br /><table><tr><td>Firmware:</td><td><span id='ver_sw'>*</span></td></tr><tr><td>Filesystem:</td><td><span id='ver_fs'>*</span></td></tr></table><br /><a href='/'>Return to Arska</a></body></html>";
#define U_PART U_SPIFFS
/**
 * @brief Sends update form (url: /update)
 *
 * @param request
 */
void onWebUpdatePost(AsyncWebServerRequest *request)
{
  if (!request->authenticate(s.http_username, s.http_password))
    return request->requestAuthentication();

  update_release_selected = request->getParam("release", true)->value();
  if (!(update_release_selected.equals(String(VERSION_BASE))))
  {
    todo_in_loop_update_firmware_partition = true;
    Serial.println(update_release_selected);
    AsyncWebServerResponse *response = request->beginResponse(302, "text/html", PSTR("<html><body>Please wait while the device updates. This can take several minutes.</body></html>"));
    request->send(response);
  }
  else
  {
    request->redirect("/update");
  }
}

#endif // OTA_DOWNLOAD_ENABLED

#ifdef OTA_UPDATE_ENABLED

/**
 * @brief Returns update form from memory variable. (no littlefs required)
 *
 * @param request
 */
void onWebUpdateGet(AsyncWebServerRequest *request)
{
  if (!request->authenticate(s.http_username, s.http_password))
    return request->requestAuthentication();
  todo_in_loop_get_releases = true;
  // request->send_P(200, "text/html", update_page_html);
  request->send(200, "text/html", update_page_html);
}

/**
 * @brief Process update chunks
 *
 * @param request
 * @param filename
 * @param index
 * @param data
 * @param len
 */
void handleFirmwareUpdate(AsyncWebServerRequest *request, const String &filename, size_t index, uint8_t *data, size_t len, bool final)
{
  io_tasks(STATE_UPDATING);
  size_t content_len;
  if (!request->authenticate(s.http_username, s.http_password))
    return request->requestAuthentication();

  if (!index) // first
  {
    Serial.println("Update");

    content_len = request->contentLength();
    int cmd = (filename.indexOf("firmware") > -1) ? U_FLASH : U_PART;
    if (!Update.begin(UPDATE_SIZE_UNKNOWN, cmd))
    {
      Update.printError(Serial);
    }
  }

  if (Update.write(data, len) != len)
  {
    Update.printError(Serial);
  }

  if (final)
  {
    AsyncWebServerResponse *response = request->beginResponse(302, "text/plain", PSTR("Please wait while the device reboots"));
    response->addHeader("REFRESH", "15;URL=/");
    request->send(response);
    if (!Update.end(true))
    {
      Update.printError(Serial);
    }
    else
    {
      Serial.println("Update complete");
      if (Serial)
        Serial.flush();

      WiFi.disconnect();
      log_msg(MSG_TYPE_FATAL, "Restarting after firmware update.", true);
      create_shadow_settings();
      prices->clear_store(true);
      delay(2000);
      ESP.restart();
    }
  }
}

#endif

/**
 * @brief Reset config variables to defaults
 *
 *
 */
#define DEFAULT_COLOR_COUNT 9
void reset_config()
{
  Serial.println(F("Starting reset_config"));

  uint32_t default_colors[DEFAULT_COLOR_COUNT] = {0x005d85, 0x1fb9d8, 0x1d8fc0, 0x00b595, 0xf4a80c, 0xe26a00, 0xff547a, 0xea1e5f, 0x884ac1};

  // TODO: handle influx somehow
  // reset memory
  char current_password[MAX_ID_STR_LENGTH];

  char current_wifi_ssid[MAX_ID_STR_LENGTH];
  char current_wifi_password[MAX_ID_STR_LENGTH];

  bool reset_wifi_settings = false;

  if ((strlen(s.wifi_ssid) > sizeof(s.wifi_ssid) - 1) || (strlen(s.wifi_password) > sizeof(s.wifi_password) - 1))
    reset_wifi_settings = true;

  if (s.wifi_ssid[0] == 255 || s.wifi_password[0] == 255) // indication that flash is erased?
    reset_wifi_settings = true;

  if (reset_wifi_settings) // reset disabled, lets try to use old wifi settings anyways
  {
    strncpy(current_wifi_ssid, "", 1);
    strncpy(current_wifi_password, "", 1);
  }
  else
  {
    strncpy(current_wifi_ssid, s.wifi_ssid, sizeof(current_wifi_ssid));
    strncpy(current_wifi_password, s.wifi_password, sizeof(current_wifi_password));
  }

  bool first_reset = (memcmp(s.http_username, "admin", 5) != 0); // if "admin" in the memory
  if (first_reset)
  {
    Serial.println(F("Initializing the eeprom first time."));
  }
  else
  {
    strncpy(current_password, s.http_password, sizeof(current_password));
  }

  uint8_t ota_update_phase = s.ota_update_phase; // keep the phase over config reset
  memset(&s, 0, sizeof(s));
  s.ota_update_phase = ota_update_phase;

  // memset(&s_influx, 0, sizeof(s_influx));
  s.check_value = EEPROM_CHECK_VALUE;

  strncpy(s.http_username, "admin", sizeof(s.http_username)); // admin id is fixed

  if (first_reset)
  {
    strncpy(s.http_password, default_http_password, sizeof(s.http_password));
  }
  else
  {
    strncpy(s.http_password, current_password, sizeof(s.http_password));
  }

  // use previous wifi settings by default
  strncpy(s.wifi_ssid, current_wifi_ssid, sizeof(s.wifi_ssid));
  strncpy(s.wifi_password, current_wifi_password, sizeof(s.wifi_password));

  strncpy(s.custom_ntp_server, "", sizeof(s.custom_ntp_server));
  s.declination = 30;
  s.azimuth = 0;

  s.baseload = 0;
  s.pv_power = 5000;
  s.ota_update_phase = OTA_PHASE_NONE;
  s.energy_meter_type = ENERGYM_NONE;
  s.energy_meter_check_type = ENERGYM_CHECK_NONE;
  s.energy_meter_port = 80;
  s.netting_period_sec = 900;
  s.production_meter_type = PRODUCTIONM_NONE;
  s.production_meter_port = 80;
  s.production_meter_id = 3;
  s.energy_meter_pollingfreq = 60;
#ifdef METER_HAN_DIRECT_ENABLED
  s.energy_meter_gpio = 255; //!< energy meter gpio , ENERGYM_HAN_DIRECT
#endif

#ifdef REMOTE_ENABLED
  s.wg_peer_id = 0;
  s.wg_local_ip = IPAddress(0, 0, 0, 0);
  strcpy(s.wg_private_key, "");
  s.wg_expires = 0;
#endif

#ifdef MDNS_ENABLED
  s.mdns_active = false;
  strcpy(s.mdns_id, "arska");
#endif

  s.disable_ca_checks = false;

#ifdef LOAD_MGMT_ENABLED
  s.load_manager_active = false;
  s.load_manager_phase_count = 3;
  s.load_manager_current_max = 25;
  s.load_manager_power_max = 17;
  s.load_manager_reswitch_moratorium_m = 5;
#endif
  strcpy(s.forecast_loc, "#");

  strcpy(s.lang, "EN");
  strcpy(s.timezone, "EET");

  s.hw_template_id = 0; // undefined my default
  hw_template_idx = -1;

  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
  {
    // if (gpios_defined)
    //   s.ch[channel_idx].relay_id = channel_gpios[channel_idx]; // TODO: check first type, other types available
    // else
    s.ch[channel_idx].relay_id = 255;

    s.ch[channel_idx].type = (s.ch[channel_idx].relay_id < 255) ? CH_TYPE_GPIO_USER_DEF : CH_TYPE_UNDEFINED;

    s.ch[channel_idx].force_state_from_ts = 0;
    s.ch[channel_idx].force_state_until_ts = 0;
    s.ch[channel_idx].up_last_ts = 0;
    s.ch[channel_idx].config_mode = CHANNEL_CONFIG_MODE_RULE;
    s.ch[channel_idx].template_id = -1;

    s.ch[channel_idx].channel_color = default_colors[channel_idx % DEFAULT_COLOR_COUNT];

    s.ch[channel_idx].uptime_minimum = 60;
    s.ch[channel_idx].priority = channel_idx;
    s.ch[channel_idx].load = 0;

    snprintf(s.ch[channel_idx].id_str, sizeof(s.ch[channel_idx].id_str), "channel %d", channel_idx + 1);

    for (int rule_idx = 0; rule_idx < CHANNEL_RULES_MAX; rule_idx++)
    {
      s.ch[channel_idx].rules[rule_idx].on = false;
      for (int stmt_idx = 0; stmt_idx < RULE_STATEMENTS_MAX; stmt_idx++)
      {
        s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].variable_id = -1;
        s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].oper_id = 255;
        s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].const_val = 0;
      }
    }
  }
#ifdef SENSOR_DS18B20_ENABLED
  scan_sensors();
#endif
  Serial.println(F("Finishing reset_config"));
}

/**
 * @brief Copies string value from a json node to a char buffer.
 *
 * @param parent_node
 * @param doc_key
 * @param tostr
 * @param buffer_length
 * @return true
 * @return false
 */
bool ajson_str_to_mem(JsonVariant parent_node, char *doc_key, char *tostr, size_t buffer_length)
{
  JsonVariant element = parent_node[doc_key];
  if (!element.isNull())
  {
    Serial.println(element.as<const char *>());
    strncpy(tostr, element.as<const char *>(), buffer_length - 1); // leave one char for a null-character
    return true;
  }
  // Serial.printf("Element %s isNull.\n", doc_key);
  return false;
}
// new settings doc creation
void create_settings_doc(DynamicJsonDocument &doc, bool include_password)
{
  int active_rule_idx;
  char char_buffer[20];

  char export_time[20];
  time_t current_time_ts = time(nullptr);
  localtime_r(&current_time_ts, &tm_struct);
  snprintf(export_time, 20, "%04d-%02d-%02dT%02d:%02d:%02d", tm_struct.tm_year + 1900, tm_struct.tm_mon + 1, tm_struct.tm_mday, tm_struct.tm_hour, tm_struct.tm_min, tm_struct.tm_sec);

  doc["export_time"] = export_time;

  doc["check_value"] = s.check_value;

  if (include_password)
  { // no wifi parameters
    doc["wifi_ssid"] = s.wifi_ssid;
    doc["wifi_password"] = s.wifi_password;
  }
  doc["http_username"] = s.http_username;

  // current status, do not import
  doc["wifi_in_standalone_mode"] = !wifi_sta_connected;
  doc["using_default_password"] = String(s.http_password).equals(default_http_password);
  //  (strcmp(s.http_password, default_http_password) == 0) ? true : false;

  doc["entsoe_api_key"] = s.entsoe_api_key;
  doc["entsoe_area_code"] = s.entsoe_area_code;
  doc["pricemod"] = s.pricemod;
  doc["pricemod_hours"] = s.pricemod_hours;

  //  if (s.variable_mode == VARIABLE_MODE_REPLICA)
  //   doc["variable_server"] = s.variable_server;
  doc["custom_ntp_server"] = s.custom_ntp_server;
  doc["timezone"] = s.timezone;
  doc["baseload"] = s.baseload;
  doc["pv_power"] = s.pv_power;
  doc["energy_meter_type"] = s.energy_meter_type;
  doc["energy_meter_check_type"] = s.energy_meter_check_type;
  doc["netting_period_sec"] = NETTING_PERIOD_SEC;

  if (s.energy_meter_type != ENERGYM_NONE)
  {
    doc["energy_meter_ip"] = s.energy_meter_ip.toString();
    doc["energy_meter_password"] = s.energy_meter_password;
    doc["energy_meter_port"] = s.energy_meter_port;
    doc["energy_meter_pollingfreq"] = s.energy_meter_pollingfreq;
  }
#ifdef METER_HAN_DIRECT_ENABLED
  doc["energy_meter_gpio"] = s.energy_meter_gpio;
#endif

#ifdef REMOTE_ENABLED
  doc["wg_peer_id"] = s.wg_peer_id;
  doc["wg_local_ip"] = s.wg_local_ip.toString();
  doc["wg_private_key"] = s.wg_private_key;
  doc["wg_expires"] = s.wg_expires;
#endif

#ifdef MDNS_ENABLED
  doc["mdns_active"] = s.mdns_active;
  doc["mdns_id"] = s.mdns_id;
#endif

#ifdef HW_SHIFTREG_ENABLED
  doc["shiftreg_relay_output"] = (hw_template_idx > 0 && hw_templates[hw_template_idx].hw_io.shiftreg_relay_output);
#endif

  doc["production_meter_type"] = s.production_meter_type;
  if (s.production_meter_type != PRODUCTIONM_NONE)
  {
    doc["production_meter_ip"] = s.production_meter_ip.toString();
    doc["production_meter_port"] = s.production_meter_port;
  }
  if (s.production_meter_type == PRODUCTIONM_SMA_MODBUS_TCP)
  {
    doc["production_meter_id"] = s.production_meter_id;
  }

  doc["disable_ca_checks"] = s.disable_ca_checks;
#ifdef LOAD_MGMT_ENABLED
  doc["load_manager_active"] = s.load_manager_active;
  doc["load_manager_phase_count"] = s.load_manager_phase_count;
  doc["load_manager_current_max"] = s.load_manager_current_max;
  doc["load_manager_power_max"] = s.load_manager_power_max;
  doc["load_manager_reswitch_moratorium_m"] = s.load_manager_reswitch_moratorium_m;
#endif
  doc["forecast_loc"] = s.forecast_loc;
  doc["solar_forecast_source"] = s.solar_forecast_source;
  doc["latitude"] = s.latitude;
  doc["longitude"] = s.longitude;
  doc["declination"] = s.declination;
  doc["azimuth"] = s.azimuth;

  doc["lang"] = s.lang;
  doc["hw_template_id"] = s.hw_template_id;

#ifdef INFLUX_REPORT_ENABLED
  doc["influx_url"] = s.influx_url;
  doc["influx_token"] = s.influx_token;
  doc["influx_org"] = s.influx_org;
  doc["influx_bucket"] = s.influx_bucket;
#endif

  int rule_idx_output;
  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
  {
    //  Serial.printf(PSTR("Exporting channel %d\n"), channel_idx);

    doc["ch"][channel_idx]["locked"] = (hw_template_idx != -1 && hw_templates[hw_template_idx].locked_channels >= (channel_idx + 1));

    doc["ch"][channel_idx]["id_str"] = s.ch[channel_idx].id_str;
    doc["ch"][channel_idx]["type"] = s.ch[channel_idx].type;
    doc["ch"][channel_idx]["config_mode"] = s.ch[channel_idx].config_mode;
    doc["ch"][channel_idx]["template_id"] = s.ch[channel_idx].template_id;
    doc["ch"][channel_idx]["uptime_minimum"] = int(s.ch[channel_idx].uptime_minimum);
    doc["ch"][channel_idx]["load"] = int(s.ch[channel_idx].load);
    snprintf(char_buffer, 8, "#%06x", s.ch[channel_idx].channel_color);
    doc["ch"][channel_idx]["channel_color"] = char_buffer;
    doc["ch"][channel_idx]["priority"] = s.ch[channel_idx].priority;

    doc["ch"][channel_idx]["up_last"] = s.ch[channel_idx].up_last_ts;
    doc["ch"][channel_idx]["force_state_from"] = s.ch[channel_idx].force_state_from_ts;
    doc["ch"][channel_idx]["force_state_until"] = s.ch[channel_idx].force_state_until_ts;
    doc["ch"][channel_idx]["is_up"] = s.ch[channel_idx].is_up;
    doc["ch"][channel_idx]["wannabe_up"] = s.ch[channel_idx].wannabe_up;
    doc["ch"][channel_idx]["r_id"] = s.ch[channel_idx].relay_id;
    doc["ch"][channel_idx]["r_ip"] = s.ch[channel_idx].relay_ip.toString();
    doc["ch"][channel_idx]["r_uid"] = s.ch[channel_idx].relay_unit_id;
    doc["ch"][channel_idx]["default_state"] = s.ch[channel_idx].default_state;

#ifdef BATTERY_ENABLED
    doc["ch"][channel_idx]["profile"] = s.ch[channel_idx].profile;
    doc["ch"][channel_idx]["default_profile"] = s.ch[channel_idx].default_profile;
    doc["ch"][channel_idx]["wannabe_profile"] = s.ch[channel_idx].wannabe_profile;
#endif

    // rules[rule_idx].rule_active
    active_rule_idx = -1;
    rule_idx_output = 0;
    int active_rule_count = 0;
    for (int rule_idx = 0; rule_idx < CHANNEL_RULES_MAX; rule_idx++)
    {
      if (s.ch[channel_idx].rules[rule_idx].rule_active)
        active_rule_idx = rule_idx_output;

      int stmt_count = 0;
      for (int stmt_idx = 0; stmt_idx < RULE_STATEMENTS_MAX; stmt_idx++)
      {
        statement_st *stmt = &s.ch[channel_idx].rules[rule_idx].statements[stmt_idx];
        // is there any statements for the rule
        if (stmt->variable_id != -1 && stmt->oper_id != 255)
        {
          // Serial.printf("Active statement %d %d \n", (int)stmt->variable_id, (int)stmt->oper_id);
          vars.to_str(stmt->variable_id, char_buffer, true, stmt->const_val, sizeof(char_buffer));
          doc["ch"][channel_idx]["rules"][rule_idx_output]["stmts"][stmt_count][0] = stmt->variable_id;
          doc["ch"][channel_idx]["rules"][rule_idx_output]["stmts"][stmt_count][1] = stmt->oper_id;
          doc["ch"][channel_idx]["rules"][rule_idx_output]["stmts"][stmt_count][2] = stmt->const_val;
          doc["ch"][channel_idx]["rules"][rule_idx_output]["stmts"][stmt_count][3] = char_buffer;
          stmt_count++;
        }
      }
      if (stmt_count > 0)
      {
        doc["ch"][channel_idx]["rules"][rule_idx_output]["on"] = s.ch[channel_idx].rules[rule_idx].on;
#ifdef BATTERY_ENABLED
        doc["ch"][channel_idx]["rules"][rule_idx_output]["profile"] = s.ch[channel_idx].rules[rule_idx].profile;
#endif

        rule_idx_output++;
        active_rule_count++;
      }
    }
    // Serial.printf("Channel: %d,active_rule_count %d \n", channel_idx, active_rule_count);
    if (active_rule_count > 0)
    {
      doc["ch"][channel_idx]["active_rule_idx"] = active_rule_idx;
    }
  }
}

/**
 * @brief Export current configuration in json to web response
 *
 * @param request
 */

void onWebSettingsGet(AsyncWebServerRequest *request)
{
  uint8_t format = 0;
  String output;

  if (!request->authenticate(s.http_username, s.http_password))
    return request->requestAuthentication();

  if (request->hasParam("format"))
  {
    if (request->getParam("format")->value() == "file")
      format = 1;
  }
  DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);

  create_settings_doc(doc, (format == 0));

  serializeJson(doc, output);
  if (format == 0)
  {
    request->send(200, "application/json;charset=UTF-8", output);
  }
  else
  {
    char Content_Disposition[70];
    char export_time[20];

    ajson_str_to_mem(doc, (char *)"export_time", export_time, sizeof(export_time));

    snprintf(Content_Disposition, 70, "attachment; filename=\"arska-config-%s.json\"", export_time);
    // AsyncWebServerResponse *response = request->beginResponse(200, "application/json", output); //text
    AsyncWebServerResponse *response = request->beginResponse(200, "application/octet-stream", output); // file
    response->addHeader("Content-Disposition", Content_Disposition);
    request->send(response);
  }
}

/**
 * @brief Gets integer value from a json node.
 *
 * @param parent_node
 * @param doc_key
 * @param default_val
 * @return int32_t
 */
int32_t ajson_int_get(JsonVariant parent_node, char *doc_key, int32_t default_val = INT32_MIN)
{
  JsonVariant element = parent_node[doc_key];
  if (!element.isNull())
  {
    if (element.is<int32_t>())
      return element.as<int32_t>();
    else
      return (int32_t)atoi(element.as<const char *>());
  }
  return default_val;
}

float ajson_float_get(JsonVariant parent_node, char *doc_key, float default_val)
{
  JsonVariant element = parent_node[doc_key];
  if (!element.isNull())
  {
    if (element.is<float>())
      return element.as<float>();
    else
      return (float)atof(element.as<const char *>());
  }
  return default_val;
}

/*
float ajson_float_get(JsonVariant parent_node, char *doc_key, float default_val )
{
  JsonVariant element = parent_node[doc_key];
  if (!element.isNull())
  {
    if (element.is<float>())
      return element.as<float>();
    else
      return (float)atof(element.as<const char *>());
  }
  return default_val;
}
*/

/**
 * @brief Gets an ip address from a json node.
 *
 * @param parent_node
 * @param doc_key
 * @param default_val
 * @return IPAddress
 */
IPAddress ajson_ip_get(JsonVariant parent_node, char *doc_key, IPAddress default_val = (0, 0, 0, 0))
{
  JsonVariant element = parent_node[doc_key];
  if (!element.isNull())
  {
    IPAddress res_ip;
    res_ip.fromString(element.as<const char *>());
    return res_ip;
  }
  return default_val;
}

/**
 * @brief Gets a boolean value from a json node.
 *
 * @param parent_node
 * @param doc_key
 * @param default_val
 * @return true
 * @return false
 */
bool ajson_bool_get(JsonVariant parent_node, char *doc_key, bool default_val)
{
  JsonVariant element = parent_node[doc_key];
  if (!element.isNull())
  {
    return element.as<bool>();
    // return cJSON_IsTrue(cJSON_GetObjectItem(parent_node, doc_key));
  }
  return default_val;
}

/**
 * @brief Stores settings from a json document (from UI or restore upload)
 *
 * @param doc
 * @return true
 * @return false
 */
bool store_settings_from_json_doc_dyn(DynamicJsonDocument doc)
{
  char http_password[MAX_ID_STR_LENGTH];
  char http_password2[MAX_ID_STR_LENGTH];
  int channel_idx_loop = 0;

  ajson_str_to_mem(doc, (char *)"wifi_ssid", s.wifi_ssid, sizeof(s.wifi_ssid));
  ajson_str_to_mem(doc, (char *)"wifi_password", s.wifi_password, sizeof(s.wifi_password));
  ajson_str_to_mem(doc, (char *)"entsoe_api_key", s.entsoe_api_key, sizeof(s.entsoe_api_key));
  ajson_str_to_mem(doc, (char *)"entsoe_area_code", s.entsoe_area_code, sizeof(s.entsoe_area_code));

  s.pricemod = ajson_int_get(doc, (char *)"pricemod", s.pricemod);
  s.pricemod_hours = ajson_int_get(doc, (char *)"pricemod_hours", s.pricemod_hours);

  ajson_str_to_mem(doc, (char *)"custom_ntp_server", s.custom_ntp_server, sizeof(s.custom_ntp_server));
  ajson_str_to_mem(doc, (char *)"timezone", s.timezone, sizeof(s.timezone));
  ajson_str_to_mem(doc, (char *)"lang", s.lang, sizeof(s.lang));

  ajson_str_to_mem(doc, (char *)"forecast_loc", s.forecast_loc, sizeof(s.forecast_loc));
  s.solar_forecast_source = ajson_int_get(doc, (char *)"solar_forecast_source", s.solar_forecast_source);

  s.latitude = ajson_float_get(doc, (char *)"latitude", s.latitude);
  s.longitude = ajson_float_get(doc, (char *)"longitude", s.longitude);
  s.declination = ajson_int_get(doc, (char *)"declination", s.declination);
  s.azimuth = ajson_int_get(doc, (char *)"azimuth", s.azimuth);

  s.baseload = ajson_int_get(doc, (char *)"baseload", s.baseload);
  s.pv_power = ajson_int_get(doc, (char *)"pv_power", s.pv_power);

  if (ajson_str_to_mem(doc, (char *)"http_password", http_password, sizeof(http_password)))
  {
    if (ajson_str_to_mem(doc, (char *)"http_password2", http_password2, sizeof(http_password2)))
    {
      if ((strcmp(http_password, http_password2) == 0) && strlen(http_password) > 0 && strlen(http_password2) > 0)
      { // equal
        strncpy(s.http_password, http_password, sizeof(s.http_password));
        Serial.println("Password changed");
      }
    }
  }

  s.hw_template_id = ajson_int_get(doc, (char *)"hw_template_id", s.hw_template_id);
  hw_template_idx = get_hw_template_idx(s.hw_template_id); // update cached variable
  s.netting_period_sec = ajson_int_get(doc, (char *)"netting_period_sec", s.netting_period_sec);

  s.energy_meter_type = (uint8_t)ajson_int_get(doc, (char *)"energy_meter_type", s.energy_meter_type);
  Serial.printf("s.energy_meter_type %d\n", (int)s.energy_meter_type);

  s.energy_meter_check_type = (uint8_t)ajson_int_get(doc, (char *)"energy_meter_check_type", s.energy_meter_check_type);

  s.energy_meter_gpio = ajson_int_get(doc, (char *)"energy_meter_gpio", s.energy_meter_gpio);

#ifdef REMOTE_ENABLED
  uint32_t wg_connection_expires_rel = 0;
  s.wg_peer_id = ajson_int_get(doc, (char *)"wg_peer_id", s.wg_peer_id);
  s.wg_local_ip = ajson_ip_get(doc, (char *)"wg_local_ip", s.wg_local_ip);
  ajson_str_to_mem(doc, (char *)"wg_private_key", s.wg_private_key, sizeof(s.wg_private_key));

  // settings file
  s.wg_expires = ajson_int_get(doc, (char *)"wg_expires", s.wg_expires);
  // relative from UI
  wg_connection_expires_rel = ajson_int_get(doc, (char *)"wg_connection_expires_rel", wg_connection_expires_rel);

  if (wg_connection_expires_rel == 1)
    s.wg_expires = 0;
  else if (wg_connection_expires_rel == LONG_MAX)
    s.wg_expires = LONG_MAX;
  else if (wg_connection_expires_rel != 0)
    s.wg_expires = time(nullptr) + wg_connection_expires_rel;
#endif

#ifdef MDNS_ENABLED
  s.mdns_active = ajson_bool_get(doc, (char *)"mdns_active", s.mdns_active);
  ajson_str_to_mem(doc, (char *)"mdns_id", s.mdns_id, sizeof(s.mdns_id));
#endif

  s.energy_meter_ip = ajson_ip_get(doc, (char *)"energy_meter_ip", s.energy_meter_ip);
  ajson_str_to_mem(doc, (char *)"energy_meter_password", s.energy_meter_password, sizeof(s.energy_meter_password));
  s.energy_meter_port = ajson_int_get(doc, (char *)"energy_meter_port", s.energy_meter_port);
  s.energy_meter_pollingfreq = ajson_int_get(doc, (char *)"energy_meter_pollingfreq", s.energy_meter_pollingfreq);

  s.production_meter_type = ajson_int_get(doc, (char *)"production_meter_type", s.production_meter_type);
  s.production_meter_ip = ajson_ip_get(doc, (char *)"production_meter_ip", s.production_meter_ip);
  s.production_meter_port = ajson_int_get(doc, (char *)"production_meter_port", s.production_meter_port);
  s.production_meter_id = ajson_int_get(doc, (char *)"production_meter_id", s.production_meter_id);

  s.disable_ca_checks = ajson_bool_get(doc, (char *)"disable_ca_checks", s.disable_ca_checks);
#ifdef LOAD_MGMT_ENABLED
  s.load_manager_active = ajson_bool_get(doc, (char *)"load_manager_active", s.load_manager_active);
  s.load_manager_phase_count = ajson_int_get(doc, (char *)"load_manager_phase_count", s.load_manager_phase_count);
  s.load_manager_current_max = ajson_int_get(doc, (char *)"load_manager_current_max", s.load_manager_current_max);
  s.load_manager_power_max = ajson_int_get(doc, (char *)"load_manager_power_max", s.load_manager_power_max);
  s.load_manager_reswitch_moratorium_m = ajson_int_get(doc, (char *)"load_manager_reswitch_moratorium_m", s.load_manager_reswitch_moratorium_m);
#endif

#ifdef INFLUX_REPORT_ENABLED
  ajson_str_to_mem(doc, (char *)"influx_url", s.influx_url, sizeof(s.influx_url));
  ajson_str_to_mem(doc, (char *)"influx_token", s.influx_token, sizeof(s.influx_token));
  ajson_str_to_mem(doc, (char *)"influx_org", s.influx_org, sizeof(s.influx_org));
  ajson_str_to_mem(doc, (char *)"influx_bucket", s.influx_bucket, sizeof(s.influx_bucket));
#endif

  int channel_idx;
  int rule_idx = 0;
  int stmt_idx = 0;
  char hex_buffer[8];

  if (!doc["hw_template_id"].isNull())
  {
    Serial.printf("hw_template_idx %d, s.hw_template_id %d\n", hw_template_idx, s.hw_template_id);
    if (hw_template_idx != -1)
    {
      s.energy_meter_gpio = hw_templates[hw_template_idx].energy_meter_gpio;
      // copy template id:s (gpio)
      for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
      {
        if (channel_idx < HW_TEMPLATE_GPIO_COUNT)
        { // touch only channel which could have gpio definitions
          if (hw_templates[hw_template_idx].relay_id[channel_idx] < ID_NA)
          {
            s.ch[channel_idx].type = CH_TYPE_GPIO_USER_DEF; // was CH_TYPE_GPIO_FIXED;
            s.ch[channel_idx].relay_id = hw_templates[hw_template_idx].relay_id[channel_idx];
            Serial.printf("New value for s.ch[channel_idx].relay_id  %d\n", (int)hw_templates[hw_template_idx].relay_id[channel_idx]);
          }
          else if (s.ch[channel_idx].type == CH_TYPE_GPIO_FIXED) // deprecate CH_TYPE_GPIO_FIXED
          {                                                      // fixed gpio -> user defined, new way
            s.ch[channel_idx].type = CH_TYPE_UNDEFINED;          // CH_TYPE_GPIO_USER_DEF;
          }
        }
      }
    }
    else
    {
      Serial.printf("Cannot find hw_template with id %d\n", s.hw_template_id);
    }
  }

  for (JsonObject ch : doc["ch"].as<JsonArray>())
  {
    channel_idx = ajson_int_get(ch, (char *)"idx", channel_idx_loop);
    ajson_str_to_mem(ch, (char *)"id_str", s.ch[channel_idx].id_str, sizeof(s.ch[channel_idx].id_str));
    Serial.printf("s.ch[channel_idx].id_str %s\n", s.ch[channel_idx].id_str);

    s.ch[channel_idx].type = ajson_int_get(ch, (char *)"type", s.ch[channel_idx].type);
    s.ch[channel_idx].config_mode = ajson_int_get(ch, (char *)"config_mode", s.ch[channel_idx].config_mode);
    s.ch[channel_idx].template_id = ajson_int_get(ch, (char *)"template_id", s.ch[channel_idx].template_id);
    s.ch[channel_idx].uptime_minimum = ajson_int_get(ch, (char *)"uptime_minimum", s.ch[channel_idx].uptime_minimum);
    s.ch[channel_idx].load = ajson_int_get(ch, (char *)"load", s.ch[channel_idx].load);

    if (ch.containsKey("channel_color"))
    {
      ajson_str_to_mem(ch, (char *)"channel_color", hex_buffer, sizeof(hex_buffer));
      s.ch[channel_idx].channel_color = (uint32_t)strtol(hex_buffer + 1, NULL, 16);
    }

    s.ch[channel_idx].priority = ajson_int_get(ch, (char *)"priority", s.ch[channel_idx].priority);
    s.ch[channel_idx].relay_id = ajson_int_get(ch, (char *)"r_id", s.ch[channel_idx].relay_id);
    s.ch[channel_idx].relay_ip = ajson_ip_get(ch, (char *)"r_ip", s.ch[channel_idx].relay_ip);
    s.ch[channel_idx].relay_unit_id = ajson_int_get(ch, (char *)"r_uid", s.ch[channel_idx].relay_unit_id);

    s.ch[channel_idx].default_state = ajson_bool_get(ch, (char *)"default_state", s.ch[channel_idx].default_state);
#ifdef BATTERY_ENABLED
    s.ch[channel_idx].default_profile = ajson_int_get(ch, (char *)"default_profile", s.ch[channel_idx].default_profile);
#endif

    // clear  statements
    // TODO: add to new version
    for (rule_idx = 0; rule_idx < CHANNEL_RULES_MAX; rule_idx++)
    {
      for (stmt_idx = 0; stmt_idx < RULE_STATEMENTS_MAX; stmt_idx++)
      {
        s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].variable_id = -1;
        s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].oper_id = -1;
        s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].const_val = VARIABLE_LONG_UNKNOWN;
      }
    }

    // channel rulesq
    rule_idx = 0;

    // channel rules
    for (JsonObject ch_rule : ch["rules"].as<JsonArray>())
    {

      s.ch[channel_idx].rules[rule_idx].on = ch_rule["on"];
      Serial.println(ch_rule);

#ifdef BATTERY_ENABLED

      if (!ch_rule["profile"].isNull() && ch_rule["profile"].as<int>() > -1)
      {
        s.ch[channel_idx].rules[rule_idx].profile = ch_rule["profile"];
      }
      // Serial.print("profile:");
      // Serial.println(s.ch[channel_idx].rules[rule_idx].profile);

#endif
      stmt_idx = 0;
      Serial.printf("rule on %s", s.ch[channel_idx].rules[rule_idx].on ? "true" : "false");

      for (JsonArray ch_rule_stmt : ch_rule["stmts"].as<JsonArray>())
      {
        // TODO: Should we skip/continue if variable id == -1, e.g. pack statements if one or more removed from the middle
        s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].variable_id = ch_rule_stmt[0];
        s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].oper_id = ch_rule_stmt[1];
        s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].const_val = ch_rule_stmt[2]; // TODO: redundant?, remove if stms[3] is always upddated?

        // no float conversion & rounding for multiselect bitmask
        if (s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].oper_id == 10)
        {
          s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].const_val = ch_rule_stmt[3];
        }
        else
          s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].const_val = vars.float_to_internal_l(ch_rule_stmt[0], ch_rule_stmt[3]);

        Serial.printf("rules/stmts: [%d, %d, %ld]", s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].variable_id, (int)s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].oper_id, s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].const_val);
        stmt_idx++;
      }
      rule_idx++;
    }
    // just in case if the are changes in relay config
    relay_state_reapply_required[channel_idx] = true;
    todo_in_loop_reapply_relay_states = true;

    channel_idx++;
    channel_idx_loop++;
  }
  writeToEEPROM();
  return true;
}

// Write settings to a local file. Can be read after upgrade.
bool create_shadow_settings()
{
  Serial.printf(PSTR("create_shadow_settings %s\n"), shadow_settings_filename);
  DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);
  File settings_file = FILESYSTEM.open(shadow_settings_filename, "w"); // Open file for writing
  create_settings_doc(doc, true);
  serializeJson(doc, settings_file);
  settings_file.close();
  delay(2000);
  return true;
}

bool read_shadow_settings()
{
  Serial.println("read_shadow_settings ");
  // StaticJsonDocument<CONFIG_JSON_SIZE_MAX> doc; //
  DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);

  if (!FILESYSTEM.exists(shadow_settings_filename))
  {
    Serial.println("Shadow settings file does not exist.");
    return false;
  }
  File config_file = FILESYSTEM.open(shadow_settings_filename, "r");
  DeserializationError error = deserializeJson(doc, config_file);
  config_file.close();
  if (error)
  {
    Serial.println("Cannot get settings from shadow file");
    Serial.println(error.f_str());
    return false;
  }
  else
  {
    store_settings_from_json_doc_dyn(doc);
    Serial.println("Got settings from shadow file - dynamic");
    return true;
  }
}

/*
//

 * @brief Handle config file upload
 *
 * @param request
 * @param filename
 * @param index
 * @param data
 * @param len
 */
// String * 8

void onWebUploadConfigPost(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total)
{

  if (!request->authenticate(s.http_username, s.http_password))
    return request->requestAuthentication();

  bool final = ((len + index) == total);

  if (!index) // first
  {
    //  open the file on first call and store the file handle in the request object
    request->_tempFile = FILESYSTEM.open(filename_config_in, "w");
  }

  if (len) // contains data
  {
    // stream the incoming chunk to the opened file
    request->_tempFile.write(data, len);
  }

  if (final) // last call
  {
    Serial.println("onWebUploadConfigPost final");
    // close the file handle as the upload is now done
    request->_tempFile.close();

    File config_file = FILESYSTEM.open(filename_config_in, "r");
    DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);
    DeserializationError error = deserializeJson(doc, config_file);
    config_file.close();
    if (error)
    {
      Serial.println(error.f_str());
      request->send(500, "application/json", "{\"status\":\"failed\"}");
    }
    else
    {
      if (ajson_bool_get(doc, (char *)"reset_config", true))
      {
        reset_config();
      }
      else
        Serial.println("Partial setup, no reset.");

      store_settings_from_json_doc_dyn(doc);
      todo_in_loop_restart = true; // restart
      request->send(200, "application/json", "{\"status\":\"ok\", \"refresh\" : 30}");
    }
  }
}

/**
 * @brief Process dashboard form, forcing channels up, JSON update, work in progress
 *
 * @param request
 */

void onScheduleUpdatePost(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total)
{
  int channel_idx;
  bool force_state_changes = false;
  bool channel_already_forced;
  long force_state_minutes;
  time_t force_state_from_ts = 0;
  time_t force_state_until_ts;

  StaticJsonDocument<2048> doc; //
  bool final = ((len + index) == total);

  if (!request->authenticate(s.http_username, s.http_password))
  {
    return request->requestAuthentication();
  }

  if (!index) // first chunk, initiate
  {
    memset(in_buffer, 0, sizeof(in_buffer));
  }
  if (len && index + len < sizeof(in_buffer)) // contains data, add it to the buffer
    strncat(in_buffer, (const char *)data, len);

  if (final) // last chunk, process
  {
    DeserializationError error = deserializeJson(doc, (const char *)in_buffer);
    if (error)
    {
      Serial.print(F("onScheduleUpdatePost deserializeJson() failed: "));
      Serial.println(error.f_str());
      request->send(200, "application/json", "{\"status\":\"error\"}");
    }

    for (JsonObject schedule : doc["schedules"].as<JsonArray>())
    {
      channel_idx = schedule["ch_idx"];
      int duration = schedule["duration"];
      time_t from = schedule["from"];
      uint8_t profile = ajson_int_get(schedule, (char *)"profile", -1);

      Serial.printf("%d %d-> %d, profile %d\n", channel_idx, duration, from, profile);

      if (duration == -1)
        continue; // no selection

      channel_already_forced = is_force_state_valid(channel_idx);
      force_state_minutes = duration;

      if (from == 0)
        force_state_from_ts = time(nullptr);
      else
        force_state_from_ts = max(time(nullptr), from); // absolute unix ts is waited

      Serial.printf("onScheduleUpdatePost channel_idx: %d, force_state_minutes: %ld , force_state_from_ts %ld , profile %d \n", channel_idx, force_state_minutes, force_state_from_ts, (int)profile);

      if (force_state_minutes > 0)
      {
        force_state_until_ts = force_state_from_ts + force_state_minutes * 60; //-1;
        s.ch[channel_idx].force_state_from_ts = force_state_from_ts;
        s.ch[channel_idx].force_state_until_ts = force_state_until_ts;
        s.ch[channel_idx].force_state_profile = profile;
        if (is_force_state_valid(channel_idx)) // force state now, not in the future
        {
          //  s.ch[channel_idx].wannabe_up = true;
          s.ch[channel_idx].wannabe_up = (profile == CH_PROFILE_UP);
          s.ch[channel_idx].wannabe_profile = profile;
          chstate_transit[channel_idx] = CH_STATE_BYFORCE;
        }
      }
      else
      {
        s.ch[channel_idx].force_state_from_ts = -1;  // forced down
        s.ch[channel_idx].force_state_until_ts = -1; // forced down
        s.ch[channel_idx].wannabe_up = false;
        s.ch[channel_idx].wannabe_profile = CH_PROFILE_DOWN;
        chstate_transit[channel_idx] = CH_STATE_BYFORCE;
      }
      force_state_changes = true;
    }
    if (force_state_changes)
    {
      todo_in_loop_set_relays = true;
      writeToEEPROM();
    }
    request->send(200, "application/json", "{\"status\":\"ok\"}");
  }
}

// experimental actions, uses "AsyncJson.h",
//  see https://github.com/me-no-dev/ESPAsyncWebServer#json-body-handling-with-arduinojson,
//  https://arduino.stackexchange.com/questions/89526/use-of-espasyncwebserver-h-with-arduinojson-version-6-for-master-client-transact
/**
 * @brief "/actions" url handler for asyncronous admin actions
 *
 */
AsyncCallbackJsonWebHandler *ActionsPostHandler = new AsyncCallbackJsonWebHandler("/actions", [](AsyncWebServerRequest *request, JsonVariant json)
                                                                                  {
    if (!request->authenticate(s.http_username, s.http_password))
      return request->requestAuthentication();

    JsonObject doc = json.as<JsonObject>();
    String action = doc["action"];
    Serial.println(action);

    bool todo_in_loop_restart_local = false; // set global variable in the end when data is set

    if (action == "update")
    {
      update_release_selected = String((const char *)doc["version"]);
      todo_in_loop_update_firmware_partition = true;
      Serial.println(update_release_selected);
      request->send(200, "application/json", "{\"status\":\"ok\", \"refresh\" : 240}");
    }

    if (action == "ts") // set time from workstation
    {
      time_t ts = (time_t)doc["ts"];
      Serial.print("DEBUG set internal clock:");
      Serial.println(ts);
      setInternalTime(ts);
#ifdef RTC_PCF8563_ENABLED
      if (rtc_found)
      {
        setRTC();
      }
#endif
      request->send(200, "application/json", "{\"status\":\"ok\", \"refresh\" : 0}");
      return;
    }

    if (doc["action"] == "restart")
    {
      todo_in_loop_restart_local = true;
      // expire caches
      prices->clear_store(true);

    }
    if (doc["action"] == "scan_sensors")
    {
      todo_in_loop_scan_sensors = true;
      request->send(200, "application/json", "{\"status\":\"ok\", \"refresh\" : 0}");
      return;
    }

    if (doc["action"] == "reset")
    {
      reset_config();
      prices->clear_store(true);
      todo_in_loop_restart_local = true;
      writeToEEPROM();
    }
    if (doc["action"] == "scan_wifis")
    {
      todo_in_loop_scan_wifis = true;
    }

    todo_in_loop_restart = todo_in_loop_restart_local;

    if (todo_in_loop_restart)
    {
      request->send(200, "application/json", "{\"status\":\"ok\", \"refresh\" : 30}");
    }
    else
      request->send(200, "application/json", "{\"status\":\"ok\", \"refresh\" : 0}"); });

/**
 * @brief Handles chunks from post to /settings, called by UI Settings
 *
 * @param request pointer to the request object
 * @param data data of this chunk
 * @param len data length of this chunk
 * @param index Index of the chunk
 * @param total Total size
 */
void onWebSettingsPost(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total)
{
  if (!request->authenticate(s.http_username, s.http_password))
    return request->requestAuthentication();

  bool final = ((len + index) == total);

  if (!index) // first chunk, initiate
  {
    memset(in_buffer, 0, sizeof(in_buffer));
  }
  if (len && index + len < sizeof(in_buffer)) // contains data, add it to the buffer
    strncat(in_buffer, (const char *)data, len);

  if (final) // last chunk, process
  {
    StaticJsonDocument<256> out_doc; // global doc to discoveries
    String output;

    DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);

    DeserializationError error = deserializeJson(doc, in_buffer);
    if (error)
    {
      Serial.print(F("onWebSettingsPost deserializeJson() failed: "));
      Serial.println(in_buffer);
      Serial.println(error.f_str());
      out_doc["rc"] = -1;
      out_doc["msg"] = "deserializeJson() failed: ";
      out_doc["msg2"] = error.f_str();
      serializeJson(out_doc, output);
      request->send(200, "application/json", output);
      return;
    }

    store_settings_from_json_doc_dyn(doc);

    out_doc["rc"] = 0;
    out_doc["msg"] = "ok";

    serializeJson(out_doc, output);
    request->send(200, "application/json", output);
    ;
  }
  else
    return;
}

/**
 * @brief "/prices" ur handler for getting price data in json format
 *
 * @param request
 */
void onWebPricesGet(AsyncWebServerRequest *request)
{
  // StaticJsonDocument<2048> doc; //
  DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);
  String output;

  JsonArray prices_a = doc.createNestedArray("prices");

  Serial.printf("DEBUG onWebPricesGet %lu - %lu (%d)\n", prices->start(), prices->end(), prices->n());

  if (prices->start() > 0)
  {
    for (int i = 0; i < MAX_PRICE_PERIODS; i++)
    {
      prices_a[i] = prices->get(prices->start() + prices->resolution_sec() * i);
      //   Serial.print(prices->get(prices->start() + prices->resolution_sec() * i));
    }
  }

  // new time series, mieti miten nämä korvataan, myös UI
  doc["record_start"] = prices->start();                         // prices_record_start;
  doc["record_end_excl"] = prices->end() + PRICE_RESOLUTION_SEC; // prices_record_end_excl;
  doc["resolution_sec"] = PRICE_RESOLUTION_SEC;
  doc["ts"] = time(nullptr);
  doc["expires"] = prices_expires_ts;

  serializeJson(doc, output);
  request->send(200, "application/json", output);
}

void onWebSeriesGet(AsyncWebServerRequest *request)
{
  //  DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);
  StaticJsonDocument<2048> doc;

  String output;
  if (request->hasParam("solar_fcst") && request->getParam("solar_fcst")->value() == "true" && s.pv_power > 0)
  {
    JsonObject series_obj = doc.createNestedObject("solar_forecast");
    JsonArray series_a = series_obj.createNestedArray("s");
    if (solar_forecast.start() != 0)
    { // initiated
      for (int i = 0; i < solar_forecast.n(); i++)
      {
        series_a[i] = solar_forecast.get(solar_forecast.start() + i * solar_forecast.resolution_sec()) * s.pv_power / 1000;
      }

      series_obj["start"] = solar_forecast.start();
      series_obj["first_set_period_ts"] = solar_forecast.first_set_period_ts();
      series_obj["last_set_period_ts"] = solar_forecast.last_set_period_ts();
      series_obj["resolution_sec"] = solar_forecast.resolution_sec();
      //   Serial.println("DEBUG");
      //   solar_forecast.debug_print();
    }
  }
  doc["ts"] = time(nullptr);
  serializeJson(doc, output);
  request->send(200, "application/json", output);
}

// loop wathcdog functionality to check that loop() function is called in timely fashion
#define LOOP_WATCHDOG_ENABLED
#ifdef LOOP_WATCHDOG_ENABLED
#define BOOT_AFTER_NO_LOOP_START 300000000 // microseconds 5 mins
static uint64_t last_loop_started = 0;     //

void check_loop_is_called()
{
  if (last_loop_started == 0) // not timestamp value yet
    return;

  if (esp_timer_get_time() - last_loop_started > BOOT_AFTER_NO_LOOP_START)
  {
    log_msg(MSG_TYPE_FATAL, "Loop watchdog launch system restart.", true);
    delay(2000);
    ESP.restart();
  }
  /* else
   {
     Serial.printf("DEBUG: check_loop_is_called ok\n");
   }
   */
}

void loop_watchdog(void *pvParameters)
{
  for (;;)
  {
    Serial.print("loop_watchdog() running at core ");
    Serial.println(xPortGetCoreID());
    check_loop_is_called();
    /* if (s.energy_meter_type == ENERGYM_HAN_DIRECT)
     {
       while (HAN_P1_SERIAL.available()) // empty the UART buffer
       {
         HAN_P1_SERIAL.read();
       }
     }
     */
    delay(100000);
  }
}
#endif
/*
void write_string_chunked_experimental(const char *content_type, AsyncWebServerRequest *request, String output)
{
  std::shared_ptr<uint16_t> sind = std::make_shared<uint16_t>(0);
  AsyncWebServerResponse *response = request->beginChunkedResponse(content_type, [sind, output](uint8_t *buffer, size_t maxLen, size_t index)
                                                                   {
      if (*sind< output.length()) {
        size_t chunksize = min(maxLen, (size_t)HTTP_CHUNKSIZE)-1;
      //  memcpy((char *)buffer, output.c_str() + (*sind), chunksize);
        output.toCharArray((char *)buffer, chunksize, *sind);
        buffer[chunksize] = 0;
        (*sind)+=chunksize;
        return strlen((char *)buffer);
      }
      return (size_t)0; });
  request->send(response);
}
*/
/**
 * @brief "/status" url handler, returns status in json
 *
 * @param request
 */
void onWebStatusGet(AsyncWebServerRequest *request)
{
#ifdef LOOP_WATCHDOG_ENABLED
//  check_loop_is_called(); // call watchdog also here, if task not working
#endif
  if (!request->authenticate(s.http_username, s.http_password))
  {
    return request->requestAuthentication();
  }
  DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);
  String output;

  JsonObject var_obj = doc.createNestedObject("variables");

  char id_str[6];
  char buff_value[20];
  variable_st variable;
  JsonArray v_channel_array;
  for (int variable_idx = 0; variable_idx < vars.get_variable_count(); variable_idx++)
  {
    vars.get_variable_by_idx(variable_idx, &variable);
    snprintf(id_str, 6, "%d", variable.id);

    // Channel specific variables, create array
    if (VARIABLE_CHANNEL_UTIL_PERIOD <= variable.id && variable.id <= VARIABLE_CHANNEL_UTIL_BLOCK_M2_0)
    {

      sprintf(id_str, "%d", variable.id);
      v_channel_array = var_obj.createNestedArray(id_str);
      for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
      {
        vars.get_variable_by_id(variable.id, &variable, channel_idx);
        v_channel_array.add(vars.get_l(variable.id, variable.val_l));
      }
      continue;
    }
    // calculated variables, TODO: one variable get should be enough...
    if (VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION == variable.id)
    {
      vars.get_variable_by_id(variable.id, &variable, -1);
    }

    //  vars.to_str(variable.id, buff_value, false, 0, sizeof(buff_value));
    vars.to_str(variable.id, buff_value, true, variable.val_l, sizeof(buff_value));
    var_obj[id_str] = buff_value;
  }

  // TODO/DONE: voisi hakea get_variable_by_id() niin ei tarvitsisi monistaa laskentaa?
  // vars.get_variable_by_idx(variable_idx, &variable);
  /*
   char var_id_str[5];
   sprintf(var_id_str, "%d", (int)VARIABLE_CHANNEL_UTIL_PERIOD);

   JsonArray v_channel_array = var_obj.createNestedArray(var_id_str); //(;
   for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
   {
     v_channel_array.add((long)(ch_counters.get_period_uptime(channel_idx) + 30) / 60);
   }
   sprintf(var_id_str, "%d", (int)VARIABLE_CHANNEL_UTIL_8H);
   v_channel_array = var_obj.createNestedArray(var_id_str); // 152 (VARIABLE_CHANNEL_UTIL_8H);
   for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
   {
     v_channel_array.add(channel_history_cumulative_minutes(channel_idx, 8 * PERIODS_IN_HOUR));
   }
   sprintf(var_id_str, "%d", (int)VARIABLE_CHANNEL_UTIL_24H);
   v_channel_array = var_obj.createNestedArray(var_id_str); //(VARIABLE_CHANNEL_UTIL_24H);
   for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
   {
     v_channel_array.add(channel_history_cumulative_minutes(channel_idx, 24 * PERIODS_IN_HOUR));
   }

   sprintf(var_id_str, "%d", (int)VARIABLE_CHANNEL_UTIL_BLOCK_M2_0);
   v_channel_array = var_obj.createNestedArray(var_id_str);
   // int now_nth_period_in_hour = (current_period_start_ts - get_block_start_ts(current_period_start_ts)) / SECONDS_IN_HOUR;
   for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
   { // this and previous 2 blocks utilization
     vars.get_variable_by_id(VARIABLE_CHANNEL_UTIL_BLOCK_M2_0, &variable, channel_idx);
         v_channel_array.add(vars.get_l(VARIABLE_CHANNEL_UTIL_BLOCK_M2_0,variable.val_l));
   }
 */

#ifdef METER_HAN_ENABLED
  if (han_telegram_count > 0)
  {
    doc["han_telegram_error_rate"] = (100 * (float)han_telegram_error_crc_count / han_telegram_count);
  }
#endif

  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
  {
    doc["ch"][channel_idx]["is_up"] = s.ch[channel_idx].is_up;
    doc["ch"][channel_idx]["wannabe_up"] = s.ch[channel_idx].wannabe_up;
    doc["ch"][channel_idx]["type"] = s.ch[channel_idx].type;
#ifdef BATTERY_ENABLED
    doc["ch"][channel_idx]["profile"] = s.ch[channel_idx].profile;
    doc["ch"][channel_idx]["force_state_profile"] = s.ch[channel_idx].force_state_profile;
    doc["ch"][channel_idx]["wannabe_profile"] = s.ch[channel_idx].wannabe_profile;

#endif

    doc["ch"][channel_idx]["active_rule"] = get_channel_active_rule_idx(channel_idx);
    doc["ch"][channel_idx]["force_state_from"] = s.ch[channel_idx].force_state_from_ts;
    doc["ch"][channel_idx]["force_state_until"] = s.ch[channel_idx].force_state_until_ts;
    doc["ch"][channel_idx]["up_last"] = s.ch[channel_idx].up_last_ts;

    doc["ch"][channel_idx]["transit"] = chstate_transit[channel_idx];

    /*  for (int h_idx = 0; h_idx < MAX_HISTORY_PERIODS - 1; h_idx++)
      {
        //  doc["channel_history"][channel_idx][h_idx] = channel_history[channel_idx][h_idx];
        doc["channel_history"][channel_idx][h_idx] = (uint8_t)((channel_history_s[channel_idx][h_idx] + 30) / 60);
      }

    ch_counters.update_times(channel_idx);
    // this could cause too big value, maybe overflow, was  uint8_t
    doc["channel_history"][channel_idx][MAX_HISTORY_PERIODS - 1] = (int16_t)((ch_counters.get_period_uptime(channel_idx) + 30) / 60);
    */
  }

  doc["ts"] = time(nullptr);
  doc["started"] = processing_started_ts;
  doc["temp_f"] = cpu_temp_f;
  doc["last_msg_msg"] = last_msg.msg;
  doc["last_msg_ts"] = last_msg.ts;
  doc["last_msg_type"] = last_msg.type;
  doc["energy_meter_read_last_ts"] = energy_meter_read_succesfully_ts;
  doc["production_meter_read_last_ts"] = production_meter_read_last_ts;
  doc["next_process_in"] = max((long)0, (long)next_process_ts - time(nullptr));

#ifdef LOAD_MGMT_ENABLED
  for (int l = 0; l < s.load_manager_phase_count; l++)
  {
    doc["energy_meter_current_latest"][l] = round(energy_meter_current_latest[l] * 10) / 10; // energy_meter_current_latest[l];
  }
  doc["load_manager_overload_last_ts"] = load_manager_overload_last_ts;
#endif

#ifdef REMOTE_ENABLED
  doc["wg_status"] = wg_status;
#endif
  /* split...
    // variables with history time series
    for (int v_idx = 0; v_idx < HISTORY_VARIABLE_COUNT; v_idx++)
    {
      snprintf(id_str, 6, "%d", history_variables[v_idx]);
      JsonArray v_history_array_item = doc["variable_history"].createNestedArray(id_str);
      for (int h_idx = 0; h_idx < MAX_HISTORY_PERIODS; h_idx++)
      {
        v_history_array_item.add((VARIABLE_LONG_UNKNOWN == variable_history[v_idx][h_idx]) ? 0 : variable_history[v_idx][h_idx]);
      }
    }
    */

  doc["free_heap"] = ESP.getFreeHeap();
  serializeJson(doc, output);
  request->send(200, "application/json", output);
  // write_string_chunked_experimental("application/json", request, output);
};

// split status query
void onWebChannelHistoryGet(AsyncWebServerRequest *request)
{
  if (!request->authenticate(s.http_username, s.http_password))
  {
    return request->requestAuthentication();
  }
  DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);
  String output;
  for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++)
  {

    for (int h_idx = 0; h_idx < MAX_HISTORY_PERIODS - 1; h_idx++)
    {
      doc["channel_history"][channel_idx][h_idx] = (uint8_t)((channel_history_s[channel_idx][h_idx] + 30) / 60);
    }
    ch_counters.update_times(channel_idx);
    // this could cause too big value, maybe overflow, was  uint8_t
    doc["channel_history"][channel_idx][MAX_HISTORY_PERIODS - 1] = (int16_t)((ch_counters.get_period_uptime(channel_idx) + 30) / 60);
  }
  serializeJson(doc, output);
  request->send(200, "application/json", output);
}

void onWebVariableHistoryGet(AsyncWebServerRequest *request)
{
  if (!request->authenticate(s.http_username, s.http_password))
  {
    return request->requestAuthentication();
  }
  DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);
  String output;
  char id_str[6];
  // variables with history time series
  for (int v_idx = 0; v_idx < HISTORY_VARIABLE_COUNT; v_idx++)
  {
    snprintf(id_str, 6, "%d", history_variables[v_idx]);
    JsonArray v_history_array_item = doc["variable_history"].createNestedArray(id_str);
    for (int h_idx = 0; h_idx < MAX_HISTORY_PERIODS; h_idx++)
    {
      v_history_array_item.add((VARIABLE_LONG_UNKNOWN == variable_history[v_idx][h_idx]) ? 0 : variable_history[v_idx][h_idx]);
    }
  }
  serializeJson(doc, output);
  request->send(200, "application/json", output);
}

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
    Serial.printf(PSTR("Setup waiting for clock time, current ts: %ld\n"), time(nullptr));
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
  case SYSTEM_EVENT_STA_CONNECTED:
    //  Serial.println(F("Connected to WiFi Network"));
    break;
  case SYSTEM_EVENT_STA_GOT_IP:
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
  case SYSTEM_EVENT_STA_DISCONNECTED:
    if (wifi_sta_connected)
    {
      wifi_sta_connection_ended_ms = millis();
      wifi_sta_connected = false;
    }

    Serial.println(F("Disconnected from WiFi Network"));
    break;
  case SYSTEM_EVENT_AP_START:
    Serial.println(F("ESP soft AP started"));
    break;
  case SYSTEM_EVENT_AP_STACONNECTED:
    Serial.println(F("Station connected to ESP soft AP"));
    break;
  case SYSTEM_EVENT_AP_STADISCONNECTED:
    Serial.println(F("Station disconnected from ESP soft AP"));
    break;
  default:
    break;
  }
}

uint16_t wifi_connect_count = 0;

bool connect_wifi()
{
  bool create_wifi_ap = false;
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
  create_wifi_ap = true;

  // TODO: check also https://github.com/me-no-dev/ESPAsyncWebServer/blob/master/examples/CaptivePortal/CaptivePortal.ino
  // create ap-mode ssid for config wifi
  Serial.print("Creating AP");

  String APSSID = String("ARSKA-") + wifi_mac_short;
  int wifi_channel = (int)random(1, 14);
  if (WiFi.softAP(APSSID.c_str(), (const char *)__null, wifi_channel, 0, 3) == true)
  {
    if (wifi_sta_connection_required)
    {
      Serial.printf(PSTR("\nEnter valid WiFi SSID and password:, two methods:\n 1) Connect to WiFi %s and go to url http://%s to update your WiFi info.\n 2) Give WiFi code (see the list above, e.g. WIFI1<enter>) and give WiFi password <enter>.\n\n "), APSSID.c_str(), WiFi.softAPIP().toString());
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
    sprintf(error_msg_buf, PSTR("Crashed before previous boot, cause: %d, PC: 0x%08X\n"), rtc_crash_reason, rtc_crash_pc);
    log_msg(MSG_TYPE_ERROR, error_msg_buf, true, false);
    Serial.printf("Crashed before previous boot, cause: %d, PC: 0x%08X\n", rtc_crash_reason, rtc_crash_pc);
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
    led_timer = timerBegin(0, 80, true);
    timerAttachInterrupt(led_timer, &on_led_timer, true);
    timerAlarmWrite(led_timer, LED_TIMER_INTERVAL_US, true);
    timerAlarmEnable(led_timer);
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
        Serial.printf(PSTR("Got from prices from cache, expires %lu \n"), prices_in->expires());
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
    Serial.printf("next_query_price_data_ts: %ld %s\n", next_query_price_data_ts, got_price_ok ? "ok" : "failed");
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
    Serial.printf("\nForcing processing before period change %ld\n", time(nullptr));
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
    Serial.printf("\nPeriod changed %ld -> %ld, grid protection delay %d secs\n", previous_period_start_ts, current_period_start_ts, grid_protection_delay_interval);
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
    Serial.printf("Finishing period_changed previous_period_start_ts %ld, current_period_start_ts %ld \n", previous_period_start_ts, current_period_start_ts);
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
    Serial.printf("Finishing period_changed B previous_period_start_ts %ld, current_period_start_ts %ld \n", previous_period_start_ts, current_period_start_ts);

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
