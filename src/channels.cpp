#include "arska_common.h"

#ifdef BATTERY_ENABLED
bool ch_is_profile_based(int channel_idx)
{
    switch (s.ch[channel_idx].type) {
        case CH_TYPE_FRONIUS_GEN24_MODBUS_TCP: // More battery controls here...,
                                               // maybe
            return true;
        default:
            return false;
    }
}

// battery is consuming only if charging, -1 if discharging, 0 if passive or no
// control
int8_t ch_consuming_profile(uint8_t profile)
{
    if (CH_PROFILE_BATT_CHARGE_100 <= profile && profile < CH_PROFILE_BATT_CHARGE_0)
        return 1;
    else if ((CH_PROFILE_BATT_CHARGE_0 < profile && profile <= CH_PROFILE_BATT_DISCHARGE_100)) {
        return -1;
    } else
        return 0;
    // return CH_PROFILE_UP; // on/off consumes if up
}

int8_t ch_profile_consuming_level(uint8_t profile)
{ // based on profile constants
    if (profile == CH_PROFILE_DOWN || profile == CH_PROFILE_UP)
        return profile; // 0 or 1
    else if (CH_PROFILE_BATT_CHARGE_100 <= profile && profile < CH_PROFILE_BATT_DISCHARGE_100)
        return CH_PROFILE_BATT_CHARGE_0 - profile; //   -20 - +20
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
    uint8_t modbusip_unit = s.ch[channel_idx].relay_unit_id; // if this ok? writes to all units
                                                             // -probably not more than one listening
    IPAddress ip_address = s.ch[channel_idx].relay_ip;
    IPAddress undefined_ip = IPAddress(0, 0, 0, 0);

    //  Serial.println(F("read_channel_stats_modbus()"));

    if (s.ch[channel_idx].relay_ip == undefined_ip) {
        snprintf(error_msg_buf, ERROR_MSG_LEN, PSTR("Channel %d has undefined relay ip."), channel_idx + 1);
        log_msg(MSG_TYPE_WARN, error_msg_buf, false);
        return false;
    }
    yield();
    Serial.printf("Read ModBus host: [%s], ip_port: [%d], unit_id: [%d]\n", ip_address.toString().c_str(), ip_port,
                  modbusip_unit);

    mb.task();
    yield();
    if (!mb.isConnected(ip_address)) {
        Serial.print(F("read_channel_stats_modbus: Connecting Modbus TCP..."));
        bool connect_result = mb.connect(ip_address, ip_port);
        Serial.println(connect_result);
        mb.task();
    }
    yield();
    long soc = 0;

    if (mb.isConnected(ip_address)) { // Check if connection to Modbus slave is established
        mb.task();
        Serial.println(F("Connection ok. Reading  Modbus registries."));

        int channel_variable_idx = 0; // RFU, later there could be more channels to store
        switch (s.ch[channel_idx].type) {
            case CH_TYPE_FRONIUS_GEN24_MODBUS_TCP:
                soc = get_mbus_value(ip_address, FRONIUSGEN24_CHASTATE_OFFSET, 1, modbusip_unit);

                Serial.print("soc:");
                Serial.println(soc);
                if (last_modbus_code == Modbus::EX_SUCCESS) {
                    vars.set(VARIABLE_SOC_BASE_0 + channel_variable_idx, (long)((soc + 50) / 100));
                } else {
                    Serial.printf(PSTR("Cannot read Soc (0x%02X) \n"), Modbus::EX_SUCCESS);
                }

                break;
                // default:
        }
        mb.disconnect(ip_address); // disconnect in the end, TODO: check  memory leaks
        mb.task();
        yield();
        return true;
    } else {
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
    for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++) {
        switch (s.ch[channel_idx].type) {
            case CH_TYPE_FRONIUS_GEN24_MODBUS_TCP:
                ok = read_channel_stats_modbus(channel_idx);
                break;
                // default:
        }
    }
    if (ok) {
        next_read_channels_stats_ts = time(nullptr) + READ_CHANNEL_STATS_INTERVAL_SECS;
    } else {
        next_read_channels_stats_ts = time(nullptr) + READ_CHANNEL_STATS_INTERVAL_FAILED_SECS;
    }
    return;
}
#endif

/**
 * @brief Get a channel to switch (is_rise: switch on, !is_rise: switch off)
 * next, using channel priority
 * @details There can be multiple channels which could be switched but not all
 * are switched at the same round
 *
 * @param is_rise
 * @return int
 */
int get_channel_to_switch_prio(bool is_rise)
{
    uint8_t matching_prio;
    int matching_prio_channel = -1;
    //  Serial.printf("get_channel_to_switch_prio is_rise %s \n", is_rise ?
    //  "true" : "false");

#ifdef BATTERY_ENABLED // new version, combine when stabile...
    for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++) {
        //     Serial.printf("get_channel_to_switch_prio ch %d,  ch_is_active %s,
        //     ch_in_wannabe_state %s \n", channel_idx, ch_is_active(channel_idx)
        //     ? "true" : "false", ch_in_wannabe_state(channel_idx) ? "true" :
        //     "false");
        // select channels to switch on or change profile, select first channel
        // with lowest priority value ie best priority
        if (is_rise && ((ch_is_profile_based(channel_idx) && !ch_in_wannabe_state(channel_idx)) || ((!s.ch[channel_idx].is_up && s.ch[channel_idx].wannabe_up)))) {
            //   Serial.printf("get_channel_to_switch_prio ch %d wanna to be up
            //   \n", channel_idx);
            if (matching_prio_channel == -1 || matching_prio > s.ch[channel_idx].priority) {
                matching_prio = s.ch[channel_idx].priority;
                matching_prio_channel = channel_idx;
            }
        }
        // select channels to switch off,  select first channel (up) with highest
        // priority value i.e. lowest priority
        if (!is_rise && !ch_is_profile_based(channel_idx) && s.ch[channel_idx].is_up && !s.ch[channel_idx].wannabe_up) {
            //    Serial.printf("get_channel_to_switch_prio ch %d wanna be down ,
            //    matching_prio %d, priority %d\n", channel_idx,
            //    (int)matching_prio, s.ch[channel_idx].priority);
            if (matching_prio_channel == -1 || matching_prio < s.ch[channel_idx].priority) {
                matching_prio = s.ch[channel_idx].priority;
                matching_prio_channel = channel_idx;
            }
        }
    }
#else
    // old branch, not supporting profiles
    for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++) {
        if (is_rise && !s.ch[channel_idx].is_up && s.ch[channel_idx].wannabe_up) { // we should rise this up, select down
            // channel with lowest priority value
            //   Serial.printf("get_channel_to_switch_prio ch %d wanna to be up
            //   \n", channel_idx);
            if (matching_prio_channel == -1 || matching_prio > s.ch[channel_idx].priority) {
                matching_prio = s.ch[channel_idx].priority;
                matching_prio_channel = channel_idx;
            }
        }
        if (!is_rise && s.ch[channel_idx].is_up && !s.ch[channel_idx].wannabe_up) { // we should drop this channel, select up channel
            // with highest priority value
            //   Serial.printf("get_channel_to_switch_prio ch %d wanna be down ,
            //   matching_prio %d, priority %d\n", channel_idx,
            //   (int)matching_prio, s.ch[channel_idx].priority);
            if (matching_prio_channel == -1 || matching_prio < s.ch[channel_idx].priority) {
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
    if (is_local_relay(s.ch[channel_idx].type)) {
        uint8_t gpio = s.ch[channel_idx].relay_id;
        // if ((gpio == 20) || (gpio == 24) || (gpio >= 28 && gpio <= 31) ||
        // (gpio > 39))
        if (!GPIO_IS_VALID_OUTPUT_GPIO(gpio)) {
            Serial.printf("Channel %d, invalid output gpio %d\n", channel_idx, (int)gpio);
            return false;
        }
        if (set_pinmode) {
            pinMode(gpio, OUTPUT);
        }
        return true;
    }
    return false;
}

void set_actuator_response(int channel_idx, bool actuator_synced)
{
    s.ch[channel_idx].actuator_synced = actuator_synced;
    s.ch[channel_idx].actuator_last_try_ts = time(nullptr);
    if (actuator_synced)
        s.ch[channel_idx].actuator_retry_cnt = 0;
    else
        s.ch[channel_idx].actuator_retry_cnt++;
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
    char url_to_call[256];

    char response_key[20];
    bool switch_set_ok = false;
    IPAddress undefined_ip = IPAddress(0, 0, 0, 0);
    if (s.ch[channel_idx].relay_ip == undefined_ip) {
        snprintf(error_msg_buf, ERROR_MSG_LEN, PSTR("Channel %d has undefined relay ip."), channel_idx + 1);
        log_msg(MSG_TYPE_WARN, error_msg_buf, false);
        return false;
    }
    if (s.ch[channel_idx].type == CH_TYPE_SHELLY_1GEN) {
        snprintf(url_to_call, sizeof(url_to_call), "http://%s/relay/%d?turn=%s",
                 s.ch[channel_idx].relay_ip.toString().c_str(), (int)s.ch[channel_idx].relay_unit_id,
                 up ? "on" : "off");
        strcpy(response_key, "ison");
    }
    if (s.ch[channel_idx].type == CH_TYPE_SHELLY_2GEN) {
        snprintf(url_to_call, sizeof(url_to_call), "http://%s/rpc/Switch.Set?id=%d&on=%s",
                 s.ch[channel_idx].relay_ip.toString().c_str(), (int)s.ch[channel_idx].relay_unit_id,
                 up ? "true" : "false");
        strcpy(response_key, "was_on");
    } else if (s.ch[channel_idx].type == CH_TYPE_TASMOTA) {
        snprintf(url_to_call, sizeof(url_to_call), "http://%s/cm?cmnd=Power%d%%20%s",
                 s.ch[channel_idx].relay_ip.toString().c_str(), (int)s.ch[channel_idx].relay_unit_id,
                 up ? "On" : "Off");
        sprintf(response_key, "POWER%d", s.ch[channel_idx].relay_unit_id);
    }

    Serial.printf("url_to_call: %s\n", url_to_call);

    StaticJsonDocument<256> doc;
    yield();
    DeserializationError error = deserializeJson(doc, httpGETRequest(url_to_call,
                                                                     CONNECT_TIMEOUT_INTERNAL)); // shorter connect timeout
                                                                                                 // for a local switch
    yield();
    if (error) {
        snprintf(error_msg_buf, ERROR_MSG_LEN, PSTR("Cannot connect channel %d switch at %s "), channel_idx + 1,
                 s.ch[channel_idx].relay_ip.toString().c_str());
        log_msg(MSG_TYPE_WARN, error_msg_buf, false);
        Serial.println(error.f_str());
        return false;
    } else {
        Serial.println(F("Http relay switched."));
        if (doc.containsKey(response_key)) {
            if (s.ch[channel_idx].type == CH_TYPE_SHELLY_1GEN && doc[response_key].is<bool>() && doc[response_key] == up)
                switch_set_ok = true;
            if (s.ch[channel_idx].type == CH_TYPE_SHELLY_2GEN && doc[response_key].is<bool>()) // we do not get new switch state, just
                                                                                               // check that response is ok
                switch_set_ok = true;
            else if (s.ch[channel_idx].type == CH_TYPE_TASMOTA && doc[response_key] == (up ? "ON" : "OFF"))
                switch_set_ok = true;
            if (switch_set_ok) {
                Serial.println("Switch set properly.");
            } else {
                snprintf(error_msg_buf, ERROR_MSG_LEN, PSTR("Switch for channel %d switch at %s not timely set."),
                         channel_idx + 1, s.ch[channel_idx].relay_ip.toString().c_str());
                log_msg(MSG_TYPE_WARN, error_msg_buf, false);
            }
        } else {
            snprintf(error_msg_buf, ERROR_MSG_LEN, PSTR("Switch for channel  %d switch at %s, invalid response."),
                     channel_idx + 1, s.ch[channel_idx].relay_ip.toString().c_str());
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
    if (s.ch[channel_idx].relay_ip == undefined_ip) {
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

    bool connect_result = false, set_result = false;
    bool first_write_timed_out;
    long OutOutWRte_SF;

    if (s.ch[channel_idx].wannabe_profile < CH_PROFILE_BATT_CHARGE_100 || s.ch[channel_idx].wannabe_profile > CH_PROFILE_BATT_DISCHARGE_EXCESS) {
        Serial.printf("set_profile_modbus_tcp: Invalid wannabe_profile %d\n", s.ch[channel_idx].wannabe_profile);
        return false;
    }

    switch (s.ch[channel_idx].wannabe_profile) {
        case CH_PROFILE_BATT_NO_CTRL: // Arska has no control over charging
            InWRte = 100;
            OutWRte = 100;
            StorCtl_Mod = 0;
            break;
        case CH_PROFILE_BATT_CHARGE_EXCESS: // let inverter decide charging rate
                                            // between 0 % - 100 %, charging excess
                                            // energy
            InWRte = 100;
            OutWRte = 0;
            StorCtl_Mod = 3;
            break;
        case CH_PROFILE_BATT_DISCHARGE_EXCESS: // let inverter decide discharging
                                               // rate between 0 % - 100 %,
                                               // discharging if consumption
                                               // exceeds production
            InWRte = 0;
            OutWRte = 100;
            StorCtl_Mod = 3;
            break;
        default: // charging/discharging rate is fixed and depends on the selected
                 // (by channel rules) profile
            StorCtl_Mod = 3;
            // charge/discharge rates (InWRte, OutWRte) calculated based of profile
            // id:s
            InWRte = (CH_PROFILE_BATT_CHARGE_0 - s.ch[channel_idx].wannabe_profile) * CH_PROFILE_BATT_STEP;
            OutWRte = (s.ch[channel_idx].wannabe_profile - CH_PROFILE_BATT_CHARGE_0) * CH_PROFILE_BATT_STEP;
    }

    uint16_t ip_port = 502;                                  // TODO: need to change?
    uint8_t modbusip_unit = s.ch[channel_idx].relay_unit_id; // if this ok? writes to all units
                                                             // -probably not more than one listening
    IPAddress ip_address = s.ch[channel_idx].relay_ip;
    yield();
    Serial.printf("ModBus host: [%s], ip_port: [%d], unit_id: [%d] \n", ip_address.toString().c_str(), ip_port,
                  modbusip_unit);

    mb.task();
    yield();

#define FRONIUSGEN24_INOUTWRTE_FACTOR_MAX \
    40960 // max would be ca. 41 kW, (dis)charging power percentages are relative
          // to this value
    // Calculate three variables set to inverter modbus registeries

    // This scaling factor is based on given inverter power, eg. full power for 5
    // kW inverter would be ca 12% (of 41 kW)
    OutOutWRte_SF = s.ch[channel_idx].relay_id * 100000 / FRONIUSGEN24_INOUTWRTE_FACTOR_MAX; // inverter power (kW, in field
                                                                                             // relay_id) * scaling

    // Calculate (dis)charging power variables and convert negative values for
    // unsigned registers
    InWRte_mbus = InWRte >= 0 ? InWRte * OutOutWRte_SF : InWRte * OutOutWRte_SF + 65536;
    OutWRte_mbus = OutWRte >= 0 ? OutWRte * OutOutWRte_SF : OutWRte * OutOutWRte_SF + 65536;

    // Serial.printf("Writing to modbus OutWRte= %ld, InWRte = %ld, StorCtl = %ld
    // \n", OutWRte_mbus, InWRte_mbus, StorCtl_Mod);
    sprintf(error_msg_buf,
            PSTR("Writing to modbus OutWRte= %ld, InWRte = %ld, StorCtl = %ld "
                 "(profile %d)"),
            OutWRte_mbus, InWRte_mbus, StorCtl_Mod, (int)s.ch[channel_idx].wannabe_profile);

#ifdef EXTENDED_FILE_DEBUG_ENABLED
    log_msg(MSG_TYPE_ERROR, error_msg_buf, true, false);
#else
    Serial.println(error_msg_buf);
#endif
#define MODBUS_WRITE_TRIALS 2

    for (int trial_idx = 0; trial_idx < MODBUS_WRITE_TRIALS; trial_idx++) {
        if (!mb.isConnected(ip_address)) {
            Serial.print(F("set_profile_modbus_tcp: Connecting Modbus TCP..."));
            connect_result = mb.connect(ip_address, ip_port);
            Serial.println(connect_result);
            mb.task();
        }
        yield();

        if (mb.isConnected(ip_address)) { // Check if connection to Modbus slave is
            // established
            mb.task();
            Serial.println(F("Connection ok. Setting Modbus registries."));
            delay(100);

            set_result = set_mbus_register_value(ip_address, modbusip_unit, FRONIUSGEN24_STORCTL_MOD_OFFSET,
                                                 0); // disable patterns first, to avoid atomaric checks

            first_write_timed_out = (last_modbus_code == Modbus::EX_TIMEOUT);

            // If the connection has timed out, disconnect (and retry)
            if (set_result) {
                set_result = set_mbus_register_value(ip_address, modbusip_unit, FRONIUSGEN24_OUTWRTE_OFFSET, OutWRte_mbus);
                set_result = set_mbus_register_value(ip_address, modbusip_unit, FRONIUSGEN24_INWRTE_OFFSET, InWRte_mbus);
                if (StorCtl_Mod != 0) { // enable back if needed
                    set_result = set_mbus_register_value(ip_address, modbusip_unit, FRONIUSGEN24_STORCTL_MOD_OFFSET,
                                                         StorCtl_Mod); //
                }
            }
            mb.disconnect(ip_address); // disconnect in the end, TODO: check memory leaks
            mb.task();
            yield();
            if (set_result) {
                return true; // success - no timeout
            }

#ifdef EXTENDED_FILE_DEBUG_ENABLED
            if (trial_idx == 0) {
                log_msg(MSG_TYPE_INFO, "Retrying set_profile_modbus_tcp() after Modbus timeout", true, false);
            }
#endif
        } else {
#ifdef EXTENDED_FILE_DEBUG_ENABLED
            log_msg(MSG_TYPE_ERROR, "Modbus connection failed.", true, false);
#else
            Serial.println(F("Connection failed."));
#endif
        }
        mb.task();
        delay(1000);
    }

    return false; // not succesful if not returned after modbus set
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

    // bool up = s.ch[channel_idx].is_up;
    bool up = (s.ch[channel_idx].profile == CH_PROFILE_UP);

    if (!init_relay && !up) { // channel goes normally down,
        s.ch[channel_idx].up_last_ts = time(nullptr);
        Serial.printf("Channel %d seen up now at %lld \n", channel_idx, (long long)s.ch[channel_idx].up_last_ts);
    }
#ifdef STATUS_VARIABLES_ENABLED
    vars.set(VARIABLE_CHANNEL_STATUS_BASE_0 + channel_idx + 1, (long)s.ch[channel_idx].profile);
#endif

    if (ch_is_profile_based(channel_idx))
        Serial.printf("ch %d -> %d\n", channel_idx, (int)s.ch[channel_idx].profile);
    else
        Serial.printf("ch %d -> %s\n", channel_idx, up ? "HIGH  " : "LOW  ");

    ch_counters.set_state(channel_idx, up); // counters
    if (is_local_relay(s.ch[channel_idx].type)) {
        uint8_t pin_val;
        if ((s.ch[channel_idx].type == CH_TYPE_GPIO_USR_INVERSED))
            pin_val = (up ? LOW : HIGH);
        else
            pin_val = (up ? HIGH : LOW);

#ifdef HW_SHIFTREG_ENABLED
        // local relays connected through shift register
        if (hw_templates[hw_template_idx].hw_io.shiftreg_relay_output) {
            if (s.ch[channel_idx].relay_id < MAX_REGISTER_BITS) {
                Serial.printf("Setting register bit %d %s, %d ->", s.ch[channel_idx].relay_id,
                              pin_val == HIGH ? "HIGH" : "LOW", register_out);
                bitWrite(register_out, s.ch[channel_idx].relay_id,
                         pin_val); // TODO: add mapping from relay_id to bit, it is
                                   // not necessarily same bits, or lock the ui
                // Serial.println(register_out);
                //  Serial.printf("register_out %d\n", (int)register_out);
                updateShiftRegister();
                set_actuator_response(channel_idx, true); // assume reliable switching
                return true;
            } else {
                Serial.printf("Channel %d shiftreg relay id %d invalid.\n", channel_idx, s.ch[channel_idx].relay_id);
                return false; // invalid id
            }
        }
#endif
        // local relays connected to gpio
        if (test_set_gpio_pinmode(channel_idx, init_relay)) {
            Serial.printf("Setting gpio  %d %s\n", s.ch[channel_idx].relay_id, pin_val == HIGH ? "HIGH" : "LOW");
            digitalWrite(s.ch[channel_idx].relay_id, pin_val);
            set_actuator_response(channel_idx, true); // assume reliable switching
            return true;
        } else
            return false; // invalid gpio
    }

    // do not try to connect if there is no wifi client initiated - or we should
    // to get an error
    else if (net_link_connected && is_http_relay(s.ch[channel_idx].type)) {
        bool switch_result = switch_http_relay(channel_idx, up);
        set_actuator_response(channel_idx, switch_result);
        return true;
    }
#ifdef BATTERY_ENABLED
    else if (net_link_connected && ch_is_profile_based(channel_idx)) {
        if ((s.ch[channel_idx].type == CH_TYPE_FRONIUS_GEN24_MODBUS_TCP)) {
            bool modbus_result = set_profile_modbus_tcp(channel_idx);
            set_actuator_response(channel_idx, modbus_result);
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
    for (int channel_idx_ = 0; channel_idx_ < CHANNEL_COUNT; channel_idx_++) {
        channel_idx = ch_prio_sorted[channel_idx_]; // handle in priority order - if
                                                    // capacity is limited only best
                                                    // priority can be switch on

        chstate_transit[channel_idx] &= ~CH_STATE_MINIMUM_UPTIME; // clear bit

        if (s.ch[channel_idx].type == CH_TYPE_UNDEFINED) {
            s.ch[channel_idx].wannabe_up = false;
            s.ch[channel_idx].wannabe_profile = CH_PROFILE_DOWN;
            chstate_transit[channel_idx] = CH_STATE_NONE;
            continue;
        }

        // reset rule_active variable
        bool wait_minimum_uptime = (ch_counters.get_duration_in_this_state(channel_idx) < s.ch[channel_idx].uptime_minimum); // channel must stay up minimum time
        if (print_debug_info)
            Serial.printf("\ncalculate_channel_states channel_idx %d, wait_minimum_uptime "
                          "%s, "
                          "duration %lld\n",
                          channel_idx, wait_minimum_uptime ? "true" : "false",
                          (long long)ch_counters.get_duration_in_this_state(channel_idx));

        if (s.ch[channel_idx].force_state_until_ts == -1) { // force down
            s.ch[channel_idx].force_state_until_ts = 0;
            wait_minimum_uptime = false;
        }

#ifdef LOAD_MGMT_ENABLED

        // channel down and under loadm management control
        channel_phase_current = s.ch[channel_idx].load / WATTS_TO_AMPERES_FACTOR / s.load_manager_phase_count;
        channel_is_load_controlled = (s.ch[channel_idx].load > 0);

        // if (s.load_manager_active && ((!ch_is_profile_based(channel_idx) &&
        // !s.ch[channel_idx].is_up && channel_is_load_controlled) ||
        // ch_is_profile_based(channel_idx))) skip channels with load = 0
        if (s.load_manager_active && channel_is_load_controlled && ((!ch_is_profile_based(channel_idx) && !s.ch[channel_idx].is_up) || ch_is_profile_based(channel_idx))) {
            if (!ch_is_profile_based(channel_idx) && channel_phase_current > current_capacity_available) {
                if (print_debug_info)
                    Serial.printf(PSTR("DEBUG: Not available capacity for channel %d to "
                                       "get up, %f\n"),
                                  channel_idx, current_capacity_available);
                s.ch[channel_idx].wannabe_up = false;
                s.ch[channel_idx].wannabe_profile = CH_PROFILE_DOWN;
                chstate_transit[channel_idx] = CH_STATE_BYLMGMT_NOCAPACITY;
                continue; // cannot switch on
            }
            if (time(nullptr) - load_manager_overload_last_ts < s.load_manager_reswitch_moratorium_m * 60) {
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

        if (is_forced) {
            s.ch[channel_idx].wannabe_profile = s.ch[channel_idx].force_state_profile;
            s.ch[channel_idx].wannabe_up = (s.ch[channel_idx].wannabe_profile == CH_PROFILE_UP); // still support wannabe_up, TODO: use only
                                                                                                 // profiles
            chstate_transit[channel_idx] = CH_STATE_BYFORCE;
            Serial.println("CH_STATE_BYFORCE");
        } else if (!ch_is_profile_based(channel_idx)) {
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
        for (int rule_idx = 0; rule_idx < CHANNEL_RULES_MAX; rule_idx++) {
            s.ch[channel_idx].rules[rule_idx].rule_active = false;
        }

        if (!ch_in_wannabe_state(channel_idx) && is_forced) {
#ifdef LOAD_MGMT_ENABLED
            if (s.ch[channel_idx].wannabe_profile == CH_PROFILE_UP) {
                current_capacity_available -= channel_phase_current;
            }
#endif

            Serial.print("forcing to a new state:");
            Serial.println(s.ch[channel_idx].wannabe_profile);
            continue; // forced, not checking channel rules
        } else if (is_forced) {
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

        for (int rule_idx = 0; rule_idx < CHANNEL_RULES_MAX; rule_idx++) {
            if (print_debug_info)
                Serial.printf("rule_idx: %d\n", rule_idx);
            nof_valid_statements = 0;
            one_or_more_failed = false;
            // now loop the statement until end or false statement
            for (int statement_idx = 0; statement_idx < RULE_STATEMENTS_MAX; statement_idx++) {
                statement_st *statement = &s.ch[channel_idx].rules[rule_idx].statements[statement_idx];
                if (statement->variable_id != -1) // statement defined
                {
                    nof_valid_statements++;
                    statement_true = vars.is_statement_true(statement, false, channel_idx);
                    if (print_debug_info)
                        Serial.printf("statement_idx %d, variable_id: %d, %s\n", statement_idx, statement->variable_id,
                                      statement_true ? "true" : "false");

                    if (!statement_true) {
                        one_or_more_failed = true;
                        break;
                    }
                }
            } // statement loop

            if (!(nof_valid_statements == 0) && !one_or_more_failed) { // rule matches
                if (print_debug_info)
                    Serial.printf("the rule is matching\n");

                if (ch_is_profile_based(channel_idx)) {
                    if (print_debug_info)
                        Serial.printf("DEBUG ch %d set wannabe_profile <- rule "
                                      "(%d) profile %d\n",
                                      channel_idx, rule_idx, s.ch[channel_idx].rules[rule_idx].profile);
                    s.ch[channel_idx].wannabe_profile = s.ch[channel_idx].rules[rule_idx].profile; // set
                } else {
                    s.ch[channel_idx].wannabe_up = s.ch[channel_idx].rules[rule_idx].on; // set
                }

                chstate_transit[channel_idx] = CH_STATE_BYRULE;
                s.ch[channel_idx].rules[rule_idx].rule_active = true;
#ifdef LOAD_MGMT_ENABLED
                // TODO BATTERY: do we estimate capacity available?, we do not
                // know
                if (s.ch[channel_idx].is_up != s.ch[channel_idx].wannabe_up)
                //  if (s.ch[channel_idx].profile !=
                //  s.ch[channel_idx].wannabe_profile)
                {
                    current_capacity_available -= channel_phase_current;
                }
#endif
                if (!s.ch[channel_idx].rules[rule_idx].rule_active) {
                    // report debug change
                    if (print_debug_info)
                        Serial.printf("channel_idx %d, rule_idx %d matches, "
                                      "channel wannabe_up: %s, "
                                      "tested %d rules.\n",
                                      channel_idx, rule_idx, s.ch[channel_idx].wannabe_up ? "true" : "false",
                                      nof_valid_statements);
                }
                nof_matching_rules++;
                break; // no more rule testing
            }
        } // rules/rule loop
        //
        // no rules match, using default value
        if (print_debug_info)
            Serial.printf("nof_matching_rules %d\n", nof_matching_rules);
        if (nof_matching_rules == 0) {
            chstate_transit[channel_idx] = CH_STATE_BYDEFAULT;
            if (ch_is_profile_based(channel_idx)) {
                if (print_debug_info)
                    Serial.printf("DEBUG ch %d set wannabe_profile <- rule "
                                  "default profile %d\n",
                                  channel_idx, s.ch[channel_idx].default_profile);
                s.ch[channel_idx].wannabe_profile = s.ch[channel_idx].default_profile; // set
            } else {
                s.ch[channel_idx].wannabe_up = s.ch[channel_idx].default_state; // set
            }
        }
        yield();
    } // channel loop

    /* experimental code  VARIABLE_BEEN_UP_AGO_HOURS_0
     */
}

 bool channel_actuator_retry_needed_now(int channel_idx)
 {
     time_t retry_delay;
     if (s.ch[channel_idx].actuator_synced)
        return false;

     if (s.ch[channel_idx].actuator_retry_cnt < 2)
         retry_delay = 60;
     else if (s.ch[channel_idx].actuator_retry_cnt < 3)
         retry_delay = 180;
     else if (s.ch[channel_idx].actuator_retry_cnt < 5)
         retry_delay = 600;
     else
         retry_delay = 900;
     return (s.ch[channel_idx].actuator_last_try_ts + retry_delay < time(nullptr));
 }

 /**
  * @brief Set relays up and down
  * @details  MAX_CHANNELS_SWITCHED_AT_TIME defines how many channel can be
  * switched at time \n
  *
  *
  */
 void set_relays(bool grid_protection_delay_used)
 {
     // check if random delay is used (optional way:we could also limit
     // rise_count?)
     if (grid_protection_delay_used && (time(nullptr) < (current_period_start_ts + grid_protection_delay_interval))) {
         Serial.printf(PSTR("Grid protection delay %lld of %lld secs, %lld left\n"),
                       (long long)grid_protection_delay_interval,
                       (long long)(current_period_start_ts + grid_protection_delay_interval - time(nullptr)),
                       (long long)(current_period_start_ts + grid_protection_delay_interval - time(nullptr)));
         return;
     }

     int rise_count = 0;
     int drop_count = 0;
     int change_profile_count = 0;
     for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++) {
         if (s.ch[channel_idx].type == CH_TYPE_UNDEFINED)
             continue;
#ifdef BATTERY_ENABLED // proto, merge later
         // handle two_way ie battery profile change only on rise phase
         if (ch_is_profile_based(channel_idx)) {
             if (!ch_in_wannabe_state(channel_idx)) {
                 rise_count++;
                 change_profile_count++;
             }
         } else {
             if (!s.ch[channel_idx].is_up && s.ch[channel_idx].wannabe_up)
                 rise_count++;
             if (s.ch[channel_idx].is_up && !s.ch[channel_idx].wannabe_up)
                 drop_count++;

             /* if (s.ch[channel_idx].profile !=
              s.ch[channel_idx].wannabe_profile)
              {
                if (ch_consuming_profile(s.ch[channel_idx].wannabe_profile)) == 1)
                  {
                    rise_count++;
                  }
                else if
                {
                  drop_count++;
                }
              }
                */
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

     for (int drop_rise = DROP_CHANNEL; drop_rise <= RISE_CHANNEL; drop_rise++) { // first round 0 drops, second round 1 rises
         is_rise = (drop_rise == RISE_CHANNEL);
         oper_count = is_rise ? rise_count : drop_count;
         switchings_to_todo = min(oper_count, MAX_CHANNELS_SWITCHED_AT_TIME);

#ifdef LOAD_MGMT_ENABLED
         // overload, drop all channels marked, and change profiles
         /* if (load_manager_capacity_a < 0 && (drop_rise == RISE_CHANNEL))
            switchings_to_todo = drop_count;*/
         if (load_manager_capacity_a < 0) {
             switchings_to_todo = (drop_rise == DROP_CHANNEL) ? drop_count : change_profile_count;
         }

#endif

         for (int i = 0; i < switchings_to_todo; i++) {
             int ch_to_switch = get_channel_to_switch_prio(is_rise); // return in priority order

             if (ch_is_profile_based(ch_to_switch)) {
                 Serial.printf("Switching ch %d from %d -> %d\n", ch_to_switch, s.ch[ch_to_switch].profile,
                               s.ch[ch_to_switch].wannabe_profile);

                 s.ch[ch_to_switch].profile = s.ch[ch_to_switch].wannabe_profile; // set even if communication
                                                                                  // error to prevent blocking
                 s.ch[ch_to_switch].is_up = ch_is_active(ch_to_switch);           // for activity statistics
             } else {
                 Serial.printf("Switching ch %d  (%d) from %s -> %s\n", ch_to_switch, s.ch[ch_to_switch].relay_id,
                               s.ch[ch_to_switch].is_up ? "HIGH" : "LOW", is_rise ? "HIGH" : "LOW");
                 s.ch[ch_to_switch].is_up = is_rise;
                 s.ch[ch_to_switch].profile = drop_rise;
             }
             apply_relay_state(ch_to_switch, false);
         }
     } // drop / rise
     // retry unsuccesfull actuator swithch
     for (int channel_idx = 0; channel_idx < CHANNEL_COUNT; channel_idx++) {
         if (channel_actuator_retry_needed_now(channel_idx)) {
             Serial.printf("Reapplying ch %d  (%d), profile  %d , retries %d \n", 
                channel_idx, s.ch[channel_idx].relay_id,
                s.ch[channel_idx].profile, s.ch[channel_idx].actuator_retry_cnt);
             apply_relay_state(channel_idx,false); // do something    ;
         }
     }
 }
