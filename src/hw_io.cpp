#include "arska_common.h"

#define LED_TIMER_INTERVAL_US 100000 // 100ms

void led_write_color(bool show)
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
  // Serial.printf("on_led_timer  %d, %lu\n",led_tick_count_cyclic,millis());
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
void io_tasks(uint8_t state)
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

