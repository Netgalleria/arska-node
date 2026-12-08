#include "arska_common.h"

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
          Serial.printf("DEBUG:  %02X <> %02X\n", (int)device_address[1], (int)s.sensors[k].address[1]);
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
          snprintf(s.sensors[first_free_slot].id_str, sizeof(s.sensors[first_free_slot].id_str), "sensor %d", j + 1);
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
    if (s.sensors[j].address[0] != 0)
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
