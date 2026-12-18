#include "arska_common.h"

/**
 * @brief Reset config variables to defaults
 *
 *
 */
#define DEFAULT_COLOR_COUNT 9
extern bool ch_is_multi_state(int channel_idx);

void reset_config() {
    Serial.println(F("reset_config"));

    uint32_t default_colors[DEFAULT_COLOR_COUNT] = {0x005d85, 0x1fb9d8, 0x1d8fc0, 0x00b595, 0xf4a80c, 0xe26a00, 0xff547a, 0xea1e5f, 0x884ac1};

    // TODO: handle influx somehow
    // reset memory
    char current_password[MAX_ID_STR_LENGTH];

    char current_wifi_ssid[MAX_ID_STR_LENGTH];
    char current_wifi_password[MAX_ID_STR_LENGTH];

    bool reset_wifi_settings = false;

    if ((strlen(s.wifi_ssid) >= sizeof(s.wifi_ssid)) || (strlen(s.wifi_password) >= sizeof(s.wifi_password)))
        reset_wifi_settings = true;

    if (s.wifi_ssid[0] == 255 || s.wifi_password[0] == 255) // indication that flash is erased?
        reset_wifi_settings = true;

    if (reset_wifi_settings) // reset disabled, lets try to use old wifi settings anyways
    {
        strncpy(current_wifi_ssid, "", 1);
        strncpy(current_wifi_password, "", 1);
    }
    else {
        strncpy(current_wifi_ssid, s.wifi_ssid, sizeof(current_wifi_ssid));
        strncpy(current_wifi_password, s.wifi_password, sizeof(current_wifi_password));
    }

    bool first_reset = (memcmp(s.http_username, "admin", 5) != 0); // if "admin" in the memory
    // save http_password over memory cleanup
    if (!first_reset) {
        strncpy(current_password, s.http_password, sizeof(current_password));
    }

    uint8_t ota_update_phase = s.ota_update_phase; // keep the phase over config reset
    memset(&s, 0, sizeof(s));
    s.ota_update_phase = ota_update_phase;

    // memset(&s_influx, 0, sizeof(s_influx));

    strncpy(s.http_username, "admin", sizeof(s.http_username)); // admin id is fixed

    if (first_reset) {
        strncpy(s.http_password, default_http_password, sizeof(s.http_password));
    }
    else {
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

    for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++) {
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

        //   snprintf(s.ch[channel_idx].id_str, sizeof(s.ch[channel_idx].id_str), "channel %d", channel_idx + 1);

        for (int rule_idx = 0; rule_idx < CHANNEL_RULES_MAX; rule_idx++) {
            //    s.ch[channel_idx].rules[rule_idx].on = false;
            s.ch[channel_idx].rules[rule_idx].profile = CH_PROFILE_DOWN;
            for (int stmt_idx = 0; stmt_idx < RULE_STATEMENTS_MAX; stmt_idx++) {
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
bool ajson_str_to_mem(JsonVariant parent_node, const char *doc_key, char *tostr, size_t buffer_length, bool skip_empty = false) {
    JsonVariant element = parent_node[doc_key];
    
    if (!element.isNull()) {
        const char *val = element.as<const char *>();
        
        // Jos skip_empty on true ja arvo on tyhjä merkkijono, hylätään muutos
        if (skip_empty && (val == nullptr || val[0] == '\0')) {
            return false;
        }

        Serial.println(val);
        strncpy(tostr, val, buffer_length - 1); // leave one char for a null-character
        tostr[buffer_length - 1] = '\0';         // varmistetaan merkkijonon loppuminen
        return true;
    }
    
    // Serial.printf("Element %s isNull.\n", doc_key);
    return false;
}
// new settings doc creation
void create_settings_doc(DynamicJsonDocument &doc, bool include_password, bool for_nvs = false) {
    int active_rule_idx;
    char char_buffer[128]; // Increase buffer size to avoid format truncation warning

    char export_time[64];
    time_t current_time_ts = time(nullptr);
    localtime_r(&current_time_ts, &tm_struct);
    snprintf(export_time, sizeof(export_time), "%04d-%02d-%02dT%02d:%02d:%02d", tm_struct.tm_year + 1900, tm_struct.tm_mon + 1, tm_struct.tm_mday, tm_struct.tm_hour, tm_struct.tm_min, tm_struct.tm_sec);

    doc["export_time"] = export_time;

    doc["wifi_ssid"] = s.wifi_ssid;
    if (include_password) { // no wifi parameters
        doc["wifi_password"] = s.wifi_password;
        doc["http_password"] = s.http_password;
        doc["http_password2"] = s.http_password;
    }

    doc["static_ip_enabled"] = s.static_ip_enabled;
    doc["net_static_ip"] = s.net_static_ip.toString();
    doc["net_gateway"] = s.net_gateway.toString();
    doc["net_netmask"] = s.net_netmask.toString();

    doc["http_username"] = s.http_username;

    if (!for_nvs) {
        // current status, do not import
        doc["wifi_in_standalone_mode"] = !wifi_sta_connected;
        doc["using_default_password"] = String(s.http_password).equals(default_http_password);
        //  (strcmp(s.http_password, default_http_password) == 0) ? true : false;
    }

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

    if (s.energy_meter_type != ENERGYM_NONE) {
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
    if (s.production_meter_type != PRODUCTIONM_NONE) {
        doc["production_meter_ip"] = s.production_meter_ip.toString();
        doc["production_meter_port"] = s.production_meter_port;
    }
    if (s.production_meter_type == PRODUCTIONM_SMA_MODBUS_TCP) {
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
    for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++) {
        //  Serial.printf(PSTR("Exporting channel %d\n"), channel_idx);

        doc["ch"][channel_idx]["locked"] = (hw_template_idx != -1 && hw_templates[hw_template_idx].locked_channels >= (channel_idx + 1));

        doc["ch"][channel_idx]["id_str"] = s.ch[channel_idx].id_str;
        doc["ch"][channel_idx]["type"] = s.ch[channel_idx].type;
        doc["ch"][channel_idx]["config_mode"] = s.ch[channel_idx].config_mode;
        doc["ch"][channel_idx]["template_id"] = s.ch[channel_idx].template_id;
        doc["ch"][channel_idx]["uptime_minimum"] = int(s.ch[channel_idx].uptime_minimum);
        doc["ch"][channel_idx]["load"] = int(s.ch[channel_idx].load);
        doc["ch"][channel_idx]["channel_color"] = char_buffer;
        doc["ch"][channel_idx]["priority"] = s.ch[channel_idx].priority;

        doc["ch"][channel_idx]["up_last"] = s.ch[channel_idx].up_last_ts;
        doc["ch"][channel_idx]["force_state_from"] = s.ch[channel_idx].force_state_from_ts;
        doc["ch"][channel_idx]["force_state_until"] = s.ch[channel_idx].force_state_until_ts;
        doc["ch"][channel_idx]["r_id"] = s.ch[channel_idx].relay_id;
        doc["ch"][channel_idx]["r_ip"] = s.ch[channel_idx].relay_ip.toString();
        doc["ch"][channel_idx]["r_uid"] = s.ch[channel_idx].relay_unit_id;

#ifdef BATTERY_ENABLED
        doc["ch"][channel_idx]["profile"] = s.ch[channel_idx].profile;
        doc["ch"][channel_idx]["default_profile"] = s.ch[channel_idx].default_profile;
        doc["ch"][channel_idx]["wannabe_profile"] = s.ch[channel_idx].wannabe_profile;
        if (!ch_is_multi_state(channel_idx)) {
            doc["ch"][channel_idx]["default_state"] = (s.ch[channel_idx].profile == CH_PROFILE_UP);
        }
#endif

        // rules[rule_idx].rule_active
        active_rule_idx = -1;
        rule_idx_output = 0;
        int active_rule_count = 0;
        for (int rule_idx = 0; rule_idx < CHANNEL_RULES_MAX; rule_idx++) {
            if (s.ch[channel_idx].rules[rule_idx].rule_active)
                active_rule_idx = rule_idx_output;

            int stmt_count = 0;
            for (int stmt_idx = 0; stmt_idx < RULE_STATEMENTS_MAX; stmt_idx++) {
                statement_st *stmt = &s.ch[channel_idx].rules[rule_idx].statements[stmt_idx];
                // is there any statements for the rule
                if (stmt->variable_id != -1 && stmt->oper_id != 255) {
                    // Serial.printf("Active statement %d %d \n", (int)stmt->variable_id, (int)stmt->oper_id);
                    vars.to_str(stmt->variable_id, char_buffer, true, stmt->const_val, sizeof(char_buffer));
                    doc["ch"][channel_idx]["rules"][rule_idx_output]["stmts"][stmt_count][0] = stmt->variable_id;
                    doc["ch"][channel_idx]["rules"][rule_idx_output]["stmts"][stmt_count][1] = stmt->oper_id;
                    doc["ch"][channel_idx]["rules"][rule_idx_output]["stmts"][stmt_count][2] = stmt->const_val;
                    doc["ch"][channel_idx]["rules"][rule_idx_output]["stmts"][stmt_count][3] = char_buffer;
                    stmt_count++;
                }
            }

            if (stmt_count > 0) {
#ifdef BATTERY_ENABLED
                doc["ch"][channel_idx]["rules"][rule_idx_output]["profile"] = s.ch[channel_idx].rules[rule_idx].profile;
                if (!ch_is_multi_state(channel_idx)) {
                    doc["ch"][channel_idx]["rules"][rule_idx_output]["on"] = (s.ch[channel_idx].rules[rule_idx].profile == CH_PROFILE_UP);
                }
#endif

                // Only include active_rule_idx for non-NVS exports (runtime status)
                if (!for_nvs && active_rule_count > 0) {
                    doc["ch"][channel_idx]["active_rule_idx"] = active_rule_idx;
                }

                rule_idx_output++;
                active_rule_count++;
            }
        }
    }
}

/**
 * @brief Export current configuration in json to web response
 *
 * @param request
 */

void onWebSettingsGet(AsyncWebServerRequest *request) {
    uint8_t format = 0;
    String output;

    if (!request->authenticate(s.http_username, s.http_password))
        return request->requestAuthentication();

    if (request->hasParam("format")) {
        if (request->getParam("format")->value() == "file")
            format = 1;
    }
    DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);

    create_settings_doc(doc, (format == 1));

    serializeJson(doc, output);
    if (format == 0) {
        request->send(200, "application/json;charset=UTF-8", output);
    }
    else {
        char Content_Disposition[128];
        char export_time[64];

        ajson_str_to_mem(doc, (char *)"export_time", export_time, sizeof(export_time));

        snprintf(Content_Disposition, sizeof(Content_Disposition), "attachment; filename=\"arska-config-%s.json\"", export_time);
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
int32_t ajson_int_get(JsonVariant parent_node, char *doc_key, int32_t default_val) {
    JsonVariant element = parent_node[doc_key];
    if (!element.isNull()) {
        if (element.is<int32_t>())
            return element.as<int32_t>();
        else
            return (int32_t)atoi(element.as<const char *>());
    }
    return default_val;
}

float ajson_float_get(JsonVariant parent_node, char *doc_key, float default_val) {
    JsonVariant element = parent_node[doc_key];
    if (!element.isNull()) {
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

IPAddress ajson_ip_get(JsonVariant parent_node, char *doc_key, IPAddress default_val = IPAddress(0, 0, 0, 0)) {
    JsonVariant element = parent_node[doc_key];
    if (!element.isNull()) {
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
bool ajson_bool_get(JsonVariant parent_node, char *doc_key, bool default_val) {
    JsonVariant element = parent_node[doc_key];
    if (!element.isNull()) {
        return element.as<bool>();
        // return cJSON_IsTrue(cJSON_GetObjectItem(parent_node, doc_key));
    }
    return default_val;
}

bool save_config_to_nvs() {
    DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);
    create_settings_doc(doc, true, true);

    if (doc.overflowed()) {
        Serial.println(F("[NVS] ERROR: Config JSON document overflowed!"));
        return false;
    }

    size_t len = measureJson(doc);
    char *buf = (char *)malloc(len + 1);
    if (!buf) {
        Serial.println(F("[NVS] ERROR: malloc failed during save"));
        return false;
    }

    serializeJson(doc, buf, len + 1);

    Preferences prefs;
    if (!prefs.begin("arska", false)) {
        Serial.println(F("[NVS] ERROR: prefs.begin(rw) failed"));
        free(buf);
        return false;
    }

    size_t written = prefs.putBytes("cfg_json", (const uint8_t *)buf, len);
    prefs.end();
    free(buf);

    Serial.printf(PSTR("[NVS] Saved %u / %u bytes\n"), (unsigned)written, (unsigned)len);
    return (written == len && len > 0);
}

bool load_config_from_nvs() {
    Preferences prefs;
    if (!prefs.begin("arska", true)) {
        Serial.println(F("[NVS] ERROR: prefs.begin(ro) failed"));
        return false;
    }

    if (!prefs.isKey("cfg_json")) {
        prefs.end();
        Serial.println(F("[NVS] Key 'cfg_json' not found (empty NVS)"));
        return false;
    }

    size_t len = prefs.getBytesLength("cfg_json");
    if (len == 0) {
        prefs.end();
        Serial.println(F("[NVS] Key 'cfg_json' has 0 length"));
        return false;
    }

    char *buf = (char *)malloc(len + 1);
    if (!buf) {
        prefs.end();
        Serial.println(F("[NVS] ERROR: malloc failed during load"));
        return false;
    }

    size_t read_len = prefs.getBytes("cfg_json", (uint8_t *)buf, len);
    prefs.end();

    if (read_len != len) {
        free(buf);
        Serial.printf(PSTR("[NVS] ERROR: Read mismatch (%u / %u)\n"), (unsigned)read_len, (unsigned)len);
        return false;
    }
    buf[len] = '\0';

    DynamicJsonDocument doc(CONFIG_JSON_SIZE_MAX);
    DeserializationError error = deserializeJson(doc, (const char *)buf, len);
    free(buf);

    if (error) {
        Serial.print(F("[NVS] deserializeJson() failed: "));
        Serial.println(error.f_str());
        return false;
    }

    Serial.printf(PSTR("[NVS] Loaded %u bytes OK\n"), (unsigned)len);
    return store_settings_from_json_doc_dyn(doc, true);
}

/**
 * @brief Stores settings from a json document (from UI or restore upload)
 *
 * @param doc
 * @return true
 * @return false
 */

bool store_settings_from_json_doc_dyn(DynamicJsonDocument &doc, bool is_nvs_load) {
    char http_password[MAX_ID_STR_LENGTH];
    char http_password2[MAX_ID_STR_LENGTH];
    int channel_idx_loop = 0;

    ajson_str_to_mem(doc, (char *)"wifi_ssid", s.wifi_ssid, sizeof(s.wifi_ssid),true);
    ajson_str_to_mem(doc, (char *)"wifi_password", s.wifi_password, sizeof(s.wifi_password),true);

    s.static_ip_enabled = ajson_bool_get(doc, (char *)"static_ip_enabled", s.static_ip_enabled);
    s.net_static_ip = ajson_ip_get(doc, (char *)"net_static_ip", s.net_static_ip);
    s.net_gateway = ajson_ip_get(doc, (char *)"net_gateway", s.net_gateway);
    s.net_netmask = ajson_ip_get(doc, (char *)"net_netmask", s.net_netmask);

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

    if (is_nvs_load) {
        ajson_str_to_mem(doc, (char *)"http_password", s.http_password, sizeof(s.http_password));
    }
    else if (ajson_str_to_mem(doc, (char *)"http_password", http_password, sizeof(http_password))) {
        if (ajson_str_to_mem(doc, (char *)"http_password2", http_password2, sizeof(http_password2))) {
            if ((strcmp(http_password, http_password2) == 0) && strlen(http_password) > 0 && strlen(http_password2) > 0) {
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

    if (!doc["hw_template_id"].isNull()) {
        Serial.printf("hw_template_idx %d, s.hw_template_id %d\n", hw_template_idx, s.hw_template_id);
        if (hw_template_idx != -1) {
            s.energy_meter_gpio = hw_templates[hw_template_idx].energy_meter_gpio;
            // copy template id:s (gpio)
            for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++) {
                if (channel_idx < HW_TEMPLATE_GPIO_COUNT) { // touch only channel which could have gpio definitions
                    if (hw_templates[hw_template_idx].relay_id[channel_idx] < ID_NA) {
                        s.ch[channel_idx].type = CH_TYPE_GPIO_USER_DEF; // was CH_TYPE_GPIO_FIXED;
                        s.ch[channel_idx].relay_id = hw_templates[hw_template_idx].relay_id[channel_idx];
                        Serial.printf("New value for s.ch[channel_idx].relay_id  %d\n", (int)hw_templates[hw_template_idx].relay_id[channel_idx]);
                    }
                    else if (s.ch[channel_idx].type == CH_TYPE_GPIO_FIXED) // deprecate CH_TYPE_GPIO_FIXED
                    {                                                      // fixed gpio -> user defined, new way
                        s.ch[channel_idx].type = CH_TYPE_UNDEFINED;        // CH_TYPE_GPIO_USER_DEF;
                    }
                }
            }
        }
        else {
            Serial.printf("Cannot find hw_template with id %d\n", s.hw_template_id);
        }
    }

    for (JsonObject ch : doc["ch"].as<JsonArray>()) {
        channel_idx = ajson_int_get(ch, (char *)"idx", channel_idx_loop);
        ajson_str_to_mem(ch, (char *)"id_str", s.ch[channel_idx].id_str, sizeof(s.ch[channel_idx].id_str));
        //  Serial.printf("s.ch[channel_idx].id_str %s\n", s.ch[channel_idx].id_str);

        s.ch[channel_idx].type = ajson_int_get(ch, (char *)"type", s.ch[channel_idx].type);
        s.ch[channel_idx].config_mode = ajson_int_get(ch, (char *)"config_mode", s.ch[channel_idx].config_mode);
        s.ch[channel_idx].template_id = ajson_int_get(ch, (char *)"template_id", s.ch[channel_idx].template_id);
        s.ch[channel_idx].uptime_minimum = ajson_int_get(ch, (char *)"uptime_minimum", s.ch[channel_idx].uptime_minimum);
        s.ch[channel_idx].load = ajson_int_get(ch, (char *)"load", s.ch[channel_idx].load);

        if (ch.containsKey("channel_color")) {
            ajson_str_to_mem(ch, (char *)"channel_color", hex_buffer, sizeof(hex_buffer));
            s.ch[channel_idx].channel_color = (uint32_t)strtol(hex_buffer + 1, NULL, 16);
        }

        s.ch[channel_idx].priority = ajson_int_get(ch, (char *)"priority", s.ch[channel_idx].priority);
        s.ch[channel_idx].relay_id = ajson_int_get(ch, (char *)"r_id", s.ch[channel_idx].relay_id);
        s.ch[channel_idx].relay_ip = ajson_ip_get(ch, (char *)"r_ip", s.ch[channel_idx].relay_ip);
        s.ch[channel_idx].relay_unit_id = ajson_int_get(ch, (char *)"r_uid", s.ch[channel_idx].relay_unit_id);

        bool state_ui;
        if (ch_is_multi_state(channel_idx)) {
            s.ch[channel_idx].default_profile = ajson_int_get(ch, (char *)"default_profile", s.ch[channel_idx].default_profile);
        }
        else { // fix old ui api/fields
            state_ui = ajson_bool_get(ch, (char *)"default_state", s.ch[channel_idx].default_profile == CH_PROFILE_UP);
            s.ch[channel_idx].default_profile = (state_ui ? CH_PROFILE_UP : CH_PROFILE_DOWN);
        }

        // clear  statements
        // TODO: add to new version
        for (rule_idx = 0; rule_idx < CHANNEL_RULES_MAX; rule_idx++) {
            for (stmt_idx = 0; stmt_idx < RULE_STATEMENTS_MAX; stmt_idx++) {
                s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].variable_id = -1;
                s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].oper_id = -1;
                s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].const_val = VARIABLE_LONG_UNKNOWN;
            }
        }

        // channel rulesq
        rule_idx = 0;

        // channel rules
        for (JsonObject ch_rule : ch["rules"].as<JsonArray>()) {

            //  ch_rule["on"];
            // Remove the unused comma expression that was causing the warning
            // The previous line had: Serial.println(ch_rule);
            // which was likely meant to be a debug print but wasn't doing anything useful

#ifdef BATTERY_ENABLED
            if (ch_is_multi_state(channel_idx)) {
                if (!ch_rule["profile"].isNull() && ch_rule["profile"].as<int>() > -1) {
                    s.ch[channel_idx].rules[rule_idx].profile = ch_rule["profile"];
                }
            }
            else {
                s.ch[channel_idx].rules[rule_idx].profile = ch_rule["on"] ? CH_PROFILE_UP : CH_PROFILE_DOWN; // fix old UI fields
            }
            // Serial.print("profile:");
            // Serial.println(s.ch[channel_idx].rules[rule_idx].profile);

#endif
            stmt_idx = 0;
            Serial.printf("profile  %d", s.ch[channel_idx].rules[rule_idx].profile);

            for (JsonArray ch_rule_stmt : ch_rule["stmts"].as<JsonArray>()) {
                // TODO: Should we skip/continue if variable id == -1, e.g. pack statements if one or more removed from the middle
                s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].variable_id = ch_rule_stmt[0];
                s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].oper_id = ch_rule_stmt[1];
                s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].const_val = ch_rule_stmt[2]; // TODO: redundant?, remove if stms[3] is always upddated?

                // no float conversion & rounding for multiselect bitmask
                if (s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].oper_id == 10) {
                    s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].const_val = ch_rule_stmt[3];
                }
                else {
                    s.ch[channel_idx].rules[rule_idx].statements[stmt_idx].const_val = vars.float_to_internal_l(ch_rule_stmt[0], ch_rule_stmt[3]);
                }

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
    return true;
}
