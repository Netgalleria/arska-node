#include "arska_common.h"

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

// class ChunkReader moved to arska_common.h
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
  bool actual_data = false; // Initialize explicitly to fix -Wmaybe-uninitialized warning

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
    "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\n"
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
   Serial.printf("get_price_data_entsoe A\n");
  WiFiClientSecure client_https;
  Serial.printf("get_price_data_entsoe A2\n");

  bool end_reached = false;
  int price_rows = 0;

  time_t history_wanted_min_ts, future_wanted_max_ts; // we do not need prices out of this range

  time_t now_ts = time(nullptr);
  // #pragma message("Testing with special date setting, REMOVE IN PRODUCTION")
  // now_ts += 2 * SECONDS_IN_HOUR;
 Serial.printf("get_price_data_entsoe B\n");
  get_price_query_range(now_ts, &history_wanted_min_ts, &future_wanted_max_ts, query_period_start_cet_str, query_period_end_cet_str);

  int pos = -1; //, last_pos = -1;
  long price = VARIABLE_LONG_UNKNOWN;

  Serial.printf("Query period: %s (%lld) - %s (%lld)\n", query_period_start_cet_str, (long long)history_wanted_min_ts, query_period_end_cet_str, (long long)future_wanted_max_ts);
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
    {
      // Mark as used to avoid warning
      (void)read_ok;
    }
    if (line.indexOf("</Publication_MarketDocument>") > -1)
    {
      // Mark as used to avoid warning
      (void)read_ok;
      read_ok = true;
    }

    if (line.endsWith(F("</period.timeInterval>"))) // We got  start of response
    {                                               // header dates
      record_end_excl = period_end;
      Serial.printf("Debug before get_price_data_entsoe %lld, %d", (long long)period_end, prices_in->n());
      // skip prices too far in the future
      prices_in->set_store_start(min((long long)future_wanted_max_ts, (long long)(period_end - prices_in->n() * prices_in->resolution_sec())));

      // prepare for Entso-E missing data points
      for (int store_idx = 0; store_idx < prices_in->n(); store_idx++)
      {
        prices_in->set_by_pos(store_idx, VARIABLE_LONG_UNKNOWN); // VARIABLE_LONG_MISSING);
      }

      record_start = record_end_excl - (PRICE_RESOLUTION_SEC * MAX_PRICE_PERIODS);
      prices_first_period = record_start;
      Serial.printf("period_start: %lld record_start: %lld - period_end: %lld\n", (long long)period_start, (long long)record_start, (long long)period_end);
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
      Serial.printf("DEBUG: got time series resolution: %lld \n", (long long)resolution);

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

  Serial.printf("DEBUG: ENTSO-E prices %lld - %lld, %lld hours \n", (long long)period_start_min, (long long)period_end_max, (long long)((period_end_max - period_start_min) / SECONDS_IN_HOUR));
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
      Serial.printf("No zero prices. Prices expires at %lld\n", (long long)prices_expires_ts);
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
