#!/usr/bin/env bash
set -u

cd /home/olli/projects/arska-node || exit 1

MODEL="ollama_chat/qwen3-coder:30b"
LOG="aider_nightly.log"

: > "$LOG"

run_batch() {
  local name="$1"
  local files="$2"
  local prompt="$3"

  echo "============================================================" | tee -a "$LOG"
  echo "[$(date '+%Y-%m-%d %H:%M:%S')] STARTING: $name" | tee -a "$LOG"
  echo "============================================================" | tee -a "$LOG"

  # shellcheck disable=SC2086
  aider \
    --model "$MODEL" \
    --yes-always \
    --auto-commits \
    --test-cmd "pio run" \
    --auto-test \
    --message "$prompt" \
    $files >> "$LOG" 2>&1

  local status=$?
  echo "[$(date '+%Y-%m-%d %H:%M:%S')] FINISHED: $name (exit=$status)" | tee -a "$LOG"
}

run_batch "Batch 2: channels.cpp" \
  "include/arska_common.h src/channels.cpp" \
  "Fix all compiler warnings in src/channels.cpp:
1. Line 112 (read_channel_stats_modbus): Fix the malformed format string (unknown conversion type character ')')—escape literal % as %% or supply the missing specifier so format arguments match.
2. Line 813 (set_relays): Fix the mismatched %ld / %d specifiers and supply the missing argument so every format placeholder matches its argument type.
3. Line 604 (calculate_channel_states): Cast time_t to long (%ld) to fix -Wformat.
Preserve all #ifdef blocks and relay logic."

run_batch "Batch 3: ota_elering.cpp & sensors_temp.cpp" \
  "include/arska_common.h src/ota_elering.cpp src/sensors_temp.cpp" \
  "Fix all compiler warnings in src/ota_elering.cpp and src/sensors_temp.cpp:
1. In src/ota_elering.cpp line 200 (get_price_data_elering), inspect the 'statement has no effect [-Wunused-value]' warning and fix the intended assignment or logic.
2. In src/ota_elering.cpp lines 80 and 82, enlarge the destination char buffer from 30 bytes (e.g. to 64 bytes) so snprintf URL encoding cannot truncate.
3. In src/sensors_temp.cpp line 88 (scan_sensors), fix the stray % before \n in the format string so the arguments match cleanly."

run_batch "Batch 4: han_p1.cpp & modbus_inverters.cpp" \
  "include/arska_common.h src/han_p1.cpp src/modbus_inverters.cpp" \
  "Fix all compiler warnings in src/han_p1.cpp and src/modbus_inverters.cpp:
1. In src/han_p1.cpp line 119 (get_han_ts), inspect the '&' vs comparison precedence warning (-Wparentheses), verify the intended bitwise vs logical operation, and add explicit parentheses.
2. In src/modbus_inverters.cpp line 362 (read_inverter_sma_data), add explicit parentheses around && inside || to clarify precedence.
3. In src/modbus_inverters.cpp line 304, fix the %d vs long int format specifier (%ld)."

run_batch "Batch 5: forecast_prices.cpp" \
  "include/arska_common.h src/forecast_prices.cpp" \
  "Fix all compiler warnings in src/forecast_prices.cpp:
1. Line 371 (get_renewable_forecast): Initialize actual_data explicitly at declaration so it can never be read uninitialized.
2. Lines 681 and 908 (get_price_data_entsoe): Fix %d format specifiers for time_t / long int arguments using (long) casts and %ld.
3. Line 707: Remove or use the unused save_on variable cleanly without changing function behavior."

echo "============================================================" | tee -a "$LOG"
echo "[$(date '+%Y-%m-%d %H:%M:%S')] RUNNING FINAL WARNING CHECK" | tee -a "$LOG"
pio run -t clean >> "$LOG" 2>&1
pio run 2>&1 | grep "^src/" | tee warnings_after.txt | tee -a "$LOG"
echo "[$(date '+%Y-%m-%d %H:%M:%S')] ALL DONE" | tee -a "$LOG"
