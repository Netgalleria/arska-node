#!/usr/bin/env bash
set -e

# HUOM: Ei --auto-test-lippua -> ei koskaan ikuista looppia!
OPTS="--model ollama_chat/qwen3-coder:30b --no-restore-chat-history --map-tokens 0 --yes-always --auto-commits"

echo "=== [8/10] src/ota_elering.cpp ==="
aider $OPTS src/ota_elering.cpp \
  --message "Fix warnings: 1) Lines 80 and 82 -Wformat-truncation: increase target buffer size so '3A' will not truncate. 2) Line 200 -Wunused-value: fix or remove statement with no effect. 3) Line 231 -Wformat: cast time_t to (long long) and use %lld instead of %lu. 4) Line 522 -Wunused-but-set-variable: remove unused variable 'content_len' or cast to (void)content_len."

echo "=== [9/10] src/forecast_prices.cpp & src/timeseries.cpp ==="
aider $OPTS src/forecast_prices.cpp \
  --message "Fix warnings: 1) Line 706: remove or (void)cast unused variable 'save_on'. 2) Lines 801, 813, 906, 921: cast all time_t format arguments to (long long) and use %lld instead of %lu, %ld, or %d."

aider $OPTS src/timeseries.cpp \
  --message "Fix all -Wformat warnings in printf/snprintf calls (around lines 127, 159, 209, 244 and any remaining lines): cast time_t arguments to (long long) and use %lld; use %zu for size_t; use %ld for long int."

echo "=== [10/10] src/main.cpp ==="
aider $OPTS src/main.cpp \
  --message "Fix warnings in src/main.cpp: 1) Line 344 -Wformat-overflow: enlarge buffer so 'Z (' does not overflow. 2) Lines 814, 842, 1066, 1101, 1106, 1136, 1769, 2727: cast time_t arguments to (long long) and use %lld. 3) Lines 2131 and 2133: cast uint32_t arguments to (unsigned int) for %d/%X or use %lu/%lX. 4) Lines 1493 and 1831: remove or (void)cast unused variables 'json_ch_profiles' and 'create_wifi_ap'."

echo "=== FINAL CHECK ==="
pio run -t clean
PLATFORMIO_BUILD_FLAGS="-Wall -Wextra -Wno-missing-field-initializers -Wreturn-type" pio run 2>&1 | tee warnings_after.txt
echo "=== REMAINING OWN WARNINGS ==="
grep -E "^(src/|include/)" warnings_after.txt | sort -u || echo "ZERO WARNINGS!"
