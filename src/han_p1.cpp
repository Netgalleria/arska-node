#include "arska_common.h"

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

//uint32_t time_corrected_last_ms = 0;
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
  if (s.energy_meter_type == ENERGYM_HAN_DIRECT && *returned > ACCEPTED_TIMESTAMP_MINIMUM && (((time(nullptr) < ACCEPTED_TIMESTAMP_MINIMUM) || (millis() - time_corrected_last_ms > CORRECTION_DURATION_MINIMUM_HAN_MS))))
  {
    Serial.println("get_han_ts: set internal clock:");
    Serial.printf("%lld\n", (long long)*returned);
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
  if ((energy_meter_read_ok_count % 2) == 0 && s.energy_meter_type == ENERGYM_HAN_WIFI && (ts_age_s > 2))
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
  if ((strstr(rowp, "*kW") != NULL))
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
uint32_t han_telegram_count = 0;
int han_telegram_error_crc_count = 0;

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
void receive_energy_meter_han_triggered()
{
  todo_in_loop_read_han_message = true;
}

#endif

volatile int last_han_buffer_cleanup = 0;

void receive_energy_meter_han_direct_2()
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
      han_message_buffer[hanIndex] = c;
      hanIndex = hanIndex + 1;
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
    Serial.printf(PSTR("DEBUG  %lld: Anomaly in energy_meter_cumulative_latest_in_vol %s \n"), (long long)time(nullptr), row_buffer);
    return false;
  }
  if (energy_meter_cumulative_latest_out_vol > han_buffer_value[3])
  {
    Serial.printf(PSTR("DEBUG  %lld: Anomaly in energy_meter_cumulative_latest_out_vol %s \n"), (long long)time(nullptr), row_buffer);
    return false;
  }

  // Serial.printf(PSTR("DEBUG  %lld: han_value_count %d,phases %d \n"), (long long)time(nullptr), han_value_count, three_phase_detected ? 3 : 1);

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
    Serial.printf(PSTR("DEBUG  %lld: parse_han_message failed, han_value_count %d,  %d-phase\n"), (long long)time(nullptr), han_value_count, three_phase_detected ? 3 : 1);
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
