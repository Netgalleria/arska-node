#!/usr/bin/env bash
set -u

cd /home/olli/projects/arska-node || exit 1

MODEL="ollama_chat/qwen3-coder:30b"
LOG="aider_nightly.log"
: > "$LOG"

run_batch() {
  local name="$1"
  local file="$2"
  local prompt="$3"

  echo "============================================================" | tee -a "$LOG"
  echo "[$(date '+%Y-%m-%d %H:%M:%S')] STARTING: $name" | tee -a "$LOG"
  echo "============================================================" | tee -a "$LOG"

  aider \
    --model "$MODEL" \
    --no-restore-chat-history \
    --map-tokens 0 \
    --yes-always \
    --auto-commits \
    --test-cmd "pio run" \
    --auto-test \
    --message "$prompt" \
    "$file" >> "$LOG" 2>&1

  local status=$?
  echo "[$(date '+%Y-%m-%d %H:%M:%S')] FINISHED: $name (exit=$status)" | tee -a "$LOG"
}

run_batch "Batch 1: forecast_prices.cpp (crash fix + time_t)" \
  "src/forecast_prices.cpp" \
  "Fix ALL compiler warnings in src/forecast_prices.cpp:
1. Fix all -Wformat warnings where 64-bit time_t (long long int) is passed to printf/snprintf with %d, %ld, or %lu (including Query period in get_price_data_entsoe which causes a crash when followed by %s): cast every time_t argument to (long long) and use %lld.
2. In get_renewable_forecast(), initialize actual_data explicitly at declaration (-Wmaybe-uninitialized).
3. Remove or cleanly use the unused save_on variable (-Wunused-but-set-variable).
Do not change any HTTPS, XML, or JSON parsing logic."

run_batch "Batch 2: han_p1.cpp (64-bit time_t format)" \
  "src/han_p1.cpp" \
  "Fix all remaining -Wformat warnings in src/han_p1.cpp (in parse_han_message and anywhere else) where 64-bit time_t is passed to printf/snprintf with %lu or %ld: cast time_t arguments to (long long) and use %lld. Preserve all ISR attributes and UART logic."

run_batch "Batch 3: channel_stats.cpp (time_t + snprintf)" \
  "src/channel_stats.cpp" \
  "Fix all compiler warnings in src/channel_stats.cpp:
1. In add_period_variables_to_influx_buffer(), cast 64-bit time_t to (long long) and use %lld instead of %lu.
2. In write_buffer_to_influx(), widen the destination char buffer for snprintf so -Wformat-truncation cannot occur."

run_batch "Batch 4: channels.cpp (remaining format/truncation)" \
  "src/channels.cpp" \
  "Fix any remaining -Wformat or -Wformat-truncation warnings in src/channels.cpp:
1. Cast any 64-bit time_t arguments (e.g. in calculate_channel_states) to (long long) with %lld.
2. Widen the snprintf destination buffer in switch_http_relay() to prevent -Wformat-truncation.
Preserve all #ifdef blocks and relay logic."

echo "============================================================" | tee -a "$LOG"
echo "[$(date '+%Y-%m-%d %H:%M:%S')] RUNNING FINAL WARNING CHECK" | tee -a "$LOG"
PLATFORMIO_BUILD_FLAGS="-Wall -Wextra -Wreturn-type" pio run -t clean >> "$LOG" 2>&1
PLATFORMIO_BUILD_FLAGS="-Wall -Wextra -Wreturn-type" pio run 2>&1 | grep "^src/" | tee warnings_after.txt | tee -a "$LOG"
echo "[$(date '+%Y-%m-%d %H:%M:%S')] ALL DONE" | tee -a "$LOG"
