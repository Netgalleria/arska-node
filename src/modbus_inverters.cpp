#include "arska_common.h"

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
    Serial.printf("buf[0] %ld, buf[1] %ld \n", (long)buf[0], (long)buf[1]);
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

  Serial.printf("set_mbus_register_value %ld %ld (trans %u)\n", (long)reg_offset, value, trans);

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
    if (total_energy_new > 0 && (abs(total_energy_new - inverter_total_value_last) < 1000 || inverter_total_value_last == 0))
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
