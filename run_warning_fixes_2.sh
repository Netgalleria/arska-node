#!/usr/bin/env bash
set -euo pipefail

ENV_NAME="esp32-generic-6ch"
BASE_COMMIT="83488b8b~1"

# 1. Palautetaan koodi tilaan ennen edellisiä varoituskorjauksia
echo "=== Palautetaan tila: $BASE_COMMIT ==="
git reset --hard "$BASE_COMMIT"

# 2. Varmistetaan GCC 14 yhteensopivuus yhteisessä headerissa (include/arska_common.h)
if ! grep -q "#include <array>" include/arska_common.h; then
    echo "=== Lisätään #include <array> tiedostoon include/arska_common.h ==="
    sed -i '1i #include <array>' include/arska_common.h
    git add include/arska_common.h
    git commit -m "fix: include <array> in arska_common.h for GCC 14 compatibility"
fi

# 3. Ajetaan puhdas käännös ympäristölle esp32-generic-6ch
echo "=== Käännetään ympäristö: $ENV_NAME ==="
BUILD_LOG="build_warnings.log"

pio run -e "$ENV_NAME" -t clean > /dev/null
pio run -e "$ENV_NAME" 2>&1 | tee "$BUILD_LOG" || true

# Tarkistetaan ettei käännös kaatunut virheeseen (error:)
if grep -q ": error:" "$BUILD_LOG"; then
    echo "VIRHE: Käännös epäonnistui! Tarkista $BUILD_LOG ennen Aider-ajoa."
    exit 1
fi

# 4. Poimitaan yksilölliset tiedostot (src/ kansiosta), ohitetaan src/main.cpp
FILES_WITH_WARNINGS=$(grep -E "^src/.*:[0-9]+:[0-9]+: warning:" "$BUILD_LOG" | cut -d':' -f1 | grep -v "^src/main\.cpp$" | sort -u || true)

if [ -z "$FILES_WITH_WARNINGS" ]; then
    echo "Ei varoituksia muissa src/-tiedostoissa (main.cpp ohitettu)! Valmista."
    rm -f "$BUILD_LOG"
    exit 0
fi

echo "=== Varoituksia löytyi seuraavista tiedostoista (main.cpp ohitettu) ==="
echo "$FILES_WITH_WARNINGS"

# 5. Tiukka ohjeistus paikalliselle mallille
STRICT_PROMPT="Fix ONLY the compiler warnings shown in the build output for this file. \
CRITICAL RULES: \
1. Do NOT alter runtime behavior, logic, or control flow. \
2. Do NOT change operator precedence — if adding parentheses for -Wparentheses, preserve the exact existing C++ evaluation order (&& binds tighter than ||). \
3. Do NOT remove or modify hardware attributes (like IRAM_ATTR) or timing/delays (like delay()). \
4. For format specifier warnings, cast variables or use standard macros (like PRIu32) rather than changing types or logic. \
5. If a warning cannot be fixed without changing runtime behavior, leave that line untouched."

# 6. Ajetaan Aider tiedosto kerrallaan
for FILE in $FILES_WITH_WARNINGS; do
    echo "=== Käsitellään tiedosto: $FILE ==="
    FILE_WARNINGS=$(grep -E "^${FILE}:[0-9]+:[0-9]+: warning:" "$BUILD_LOG")

    aider --model ollama_chat/qwen3-coder:30b \
          --map-tokens 0 \
          --yes-always \
          --auto-commits \
          --message "${STRICT_PROMPT}

Compiler warnings for ${FILE}:
${FILE_WARNINGS}" \
          "$FILE"
done

rm -f "$BUILD_LOG"
echo "=== Yöajo valmis! Tarkista muutokset komennolla: git diff $BASE_COMMIT ==="

