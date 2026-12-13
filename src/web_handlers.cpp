#include "arska_common.h"

extern bool ch_is_multi_state(int channel_idx);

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

void onWebUploadConfigPost(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {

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
        if (error) {
            Serial.println(error.f_str());
            request->send(500, "application/json", "{\"status\":\"failed\"}");
        }
        else {
            if (ajson_bool_get(doc, (char *)"reset_config", true)) {
                reset_config();
            }
            else
                Serial.println("Partial setup, no reset.");

            store_settings_from_json_doc_dyn(doc);
            save_config();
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

void onScheduleUpdatePost(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
    int channel_idx;
    bool force_state_changes = false;
    long force_state_minutes;
    time_t force_state_from_ts = 0;
    time_t force_state_until_ts;

    StaticJsonDocument<2048> doc; //
    bool final = ((len + index) == total);

    if (!request->authenticate(s.http_username, s.http_password)) {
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
        if (error) {
            Serial.print(F("onScheduleUpdatePost deserializeJson() failed: "));
            Serial.println(error.f_str());
            request->send(200, "application/json", "{\"status\":\"error\"}");
        }

        for (JsonObject schedule : doc["schedules"].as<JsonArray>()) {
            channel_idx = schedule["ch_idx"];
            int duration = schedule["duration"];
            time_t from = schedule["from"];
            uint8_t profile = ajson_int_get(schedule, (char *)"profile", -1);

            Serial.printf("%d %d-> %lld, profile %d\n", channel_idx, duration, (long long)from, profile);

            if (duration == -1)
                continue; // no selection

            force_state_minutes = duration;

            if (from == 0)
                force_state_from_ts = time(nullptr);
            else
                force_state_from_ts = max(time(nullptr), from); // absolute unix ts is waited

            Serial.printf("onScheduleUpdatePost channel_idx: %d, force_state_minutes: %lld , force_state_from_ts %lld , profile %d \n", channel_idx, (long long)force_state_minutes, (long long)force_state_from_ts, (int)profile);

            if (force_state_minutes > 0) {
                force_state_until_ts = force_state_from_ts + force_state_minutes * 60; //-1;
                s.ch[channel_idx].force_state_from_ts = force_state_from_ts;
                s.ch[channel_idx].force_state_until_ts = force_state_until_ts;
                s.ch[channel_idx].force_state_profile = profile;
                if (is_force_state_valid(channel_idx)) // force state now, not in the future
                {
                    s.ch[channel_idx].wannabe_profile = profile;
                    chstate_transit[channel_idx] = CH_STATE_BYFORCE;
                }
            }
            else {
                s.ch[channel_idx].force_state_from_ts = -1;  // forced down
                s.ch[channel_idx].force_state_until_ts = -1; // forced down
                s.ch[channel_idx].wannabe_profile = CH_PROFILE_DOWN;
                chstate_transit[channel_idx] = CH_STATE_BYFORCE;
            }
            force_state_changes = true;
        }
        if (force_state_changes) {
            todo_in_loop_set_relays = true;
            save_config();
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
AsyncCallbackJsonWebHandler *ActionsPostHandler = new AsyncCallbackJsonWebHandler("/actions", [](AsyncWebServerRequest *request, JsonVariant json) {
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
      save_config();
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
void onWebSettingsPost(AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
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
        if (error) {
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
        save_config();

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
void onWebPricesGet(AsyncWebServerRequest *request) {
    // StaticJsonDocument<2048> doc; //
    DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);
    String output;

    JsonArray prices_a = doc.createNestedArray("prices");

    Serial.printf("DEBUG onWebPricesGet %lld - %lld (%d)\n", prices->start(), prices->end(), prices->n());

    if (prices->start() > 0) {
        for (int i = 0; i < MAX_PRICE_PERIODS; i++) {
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

void onWebSeriesGet(AsyncWebServerRequest *request) {
    //  DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);
    StaticJsonDocument<2048> doc;

    String output;
    if (request->hasParam("solar_fcst") && request->getParam("solar_fcst")->value() == "true" && s.pv_power > 0) {
        JsonObject series_obj = doc.createNestedObject("solar_forecast");
        JsonArray series_a = series_obj.createNestedArray("s");
        if (solar_forecast.start() != 0) { // initiated
            for (int i = 0; i < solar_forecast.n(); i++) {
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

void check_loop_is_called() {
    if (last_loop_started == 0) // not timestamp value yet
        return;

    if (esp_timer_get_time() - last_loop_started > BOOT_AFTER_NO_LOOP_START) {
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

void loop_watchdog(void *pvParameters) {
    for (;;) {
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
void onWebStatusGet(AsyncWebServerRequest *request) {
#ifdef LOOP_WATCHDOG_ENABLED
//  check_loop_is_called(); // call watchdog also here, if task not working
#endif
    if (!request->authenticate(s.http_username, s.http_password)) {
        return request->requestAuthentication();
    }
    DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);
    String output;

    JsonObject var_obj = doc.createNestedObject("variables");

    char id_str[6];
    char buff_value[20];
    variable_st variable;
    JsonArray v_channel_array;
    for (int variable_idx = 0; variable_idx < vars.get_variable_count(); variable_idx++) {
        vars.get_variable_by_idx(variable_idx, &variable);
        snprintf(id_str, 6, "%d", variable.id);

        // Channel specific variables, create array
        if (VARIABLE_CHANNEL_UTIL_PERIOD <= variable.id && variable.id <= VARIABLE_CHANNEL_UTIL_BLOCK_M2_0) {

            sprintf(id_str, "%d", variable.id);
            v_channel_array = var_obj.createNestedArray(id_str);
            for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++) {
                vars.get_variable_by_id(variable.id, &variable, channel_idx);
                v_channel_array.add(vars.get_l(variable.id, variable.val_l));
            }
            continue;
        }
        // calculated variables, TODO: one variable get should be enough...
        if (VARIABLE_ESTIMATED_CHANNELS_CONSUMPTION == variable.id) {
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
    if (han_telegram_count > 0) {
        doc["han_telegram_error_rate"] = (100 * (float)han_telegram_error_crc_count / han_telegram_count);
    }
#endif

    for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++) {
        doc["ch"][channel_idx]["type"] = s.ch[channel_idx].type;
#ifdef BATTERY_ENABLED
        if (!ch_is_multi_state(channel_idx)) {
            doc["ch"][channel_idx]["is_up"] = (s.ch[channel_idx].profile == CH_PROFILE_UP);
            doc["ch"][channel_idx]["wannabe_up"] = (s.ch[channel_idx].wannabe_profile == CH_PROFILE_UP);
        }

        doc["ch"][channel_idx]["profile"] = s.ch[channel_idx].profile;
        doc["ch"][channel_idx]["force_state_profile"] = s.ch[channel_idx].force_state_profile;
        doc["ch"][channel_idx]["wannabe_profile"] = s.ch[channel_idx].wannabe_profile;

#endif

        doc["ch"][channel_idx]["active_rule"] = get_channel_active_rule_idx(channel_idx);
        doc["ch"][channel_idx]["force_state_from"] = (long long)s.ch[channel_idx].force_state_from_ts;
        doc["ch"][channel_idx]["force_state_until"] = (long long)s.ch[channel_idx].force_state_until_ts;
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
    doc["next_process_in"] = max((time_t)0, next_process_ts - time(nullptr));

#ifdef LOAD_MGMT_ENABLED
    for (int l = 0; l < s.load_manager_phase_count; l++) {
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
void onWebChannelHistoryGet(AsyncWebServerRequest *request) {
    if (!request->authenticate(s.http_username, s.http_password)) {
        return request->requestAuthentication();
    }
    DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);
    String output;
    for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++) {

        for (int h_idx = 0; h_idx < MAX_HISTORY_PERIODS - 1; h_idx++) {
            doc["channel_history"][channel_idx][h_idx] = (uint8_t)((channel_history_s[channel_idx][h_idx] + 30) / 60);
        }
        ch_counters.update_times(channel_idx);
        // this could cause too big value, maybe overflow, was  uint8_t
        doc["channel_history"][channel_idx][MAX_HISTORY_PERIODS - 1] = (int16_t)((ch_counters.get_period_uptime(channel_idx) + 30) / 60);
    }
    serializeJson(doc, output);
    request->send(200, "application/json", output);
}

void onWebVariableHistoryGet(AsyncWebServerRequest *request) {
    if (!request->authenticate(s.http_username, s.http_password)) {
        return request->requestAuthentication();
    }
    DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);
    String output;
    char id_str[6];
    // variables with history time series
    for (int v_idx = 0; v_idx < HISTORY_VARIABLE_COUNT; v_idx++) {
        snprintf(id_str, 6, "%d", history_variables[v_idx]);
        JsonArray v_history_array_item = doc["variable_history"].createNestedArray(id_str);
        for (int h_idx = 0; h_idx < MAX_HISTORY_PERIODS; h_idx++) {
            v_history_array_item.add((VARIABLE_LONG_UNKNOWN == variable_history[v_idx][h_idx]) ? 0 : variable_history[v_idx][h_idx]);
        }
    }
    serializeJson(doc, output);
    request->send(200, "application/json", output);
}
