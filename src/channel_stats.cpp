#include "arska_common.h"

  

ChannelCounters::ChannelCounters()
{
  init();
}

extern bool ch_profile_is_active(uint8_t profile);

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
    channel_logs[channel_idx].profile = s.ch[channel_idx].default_profile;
    channel_logs[channel_idx].active = ch_profile_is_active(s.ch[channel_idx].default_profile);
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
  char field_name[256];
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
  if (channel_logs[channel_idx].active)
    channel_logs[channel_idx].on_time += previous_state_duration;
  else
    channel_logs[channel_idx].off_time += previous_state_duration;
  channel_logs[channel_idx].this_state_started_period_ts = time(nullptr);
}

void ChannelCounters::set_activity(int channel_idx, uint8_t new_profile)
{
  update_times(channel_idx);
  bool new_state = ch_profile_is_active(new_profile);
  if (channel_logs[channel_idx].active != new_state) {
      channel_logs[channel_idx].active = new_state;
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
  Serial.printf("add_period_variables_to_influx_buffer ts_report %lld\n", (long long)ts_report);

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
 //   Serial.println(F("Skipping influx write: invalid or missing parameters."));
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
  char field_name[24];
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
