#!/bin/sh
# No hardware, app startup, network access, private configuration or Keychain.
set -eu
cd "$(dirname "$0")/.."
umask 077
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
python3 -B tests/test_config.py
python3 -B tests/test_agora.py
cc -std=c11 -Wall -Wextra -Werror -Itests/fakes tests/mic_button.c -o "$out/mic_button"
"$out/mic_button"
for board in cores3 ad35-s3 esp-mosaico; do
    flag="-DBRIDGE_BOARD_PROFILE=\"firmware/boards/$board/board_profile.h\""
    cc -std=c11 -Wall -Wextra -Werror "$flag" tests/board_test.c -o "$out/board"
    "$out/board" "$board"
    cc -std=c11 -Wall -Wextra -Werror "$flag" -Itests/fakes firmware/wifi_store.c tests/wifi_store.c -o "$out/wifi"
    "$out/wifi"
done
for unit in profile preview rx_diag rx_probe test_log touch_trace mosaico; do
    cc -std=c11 -Wall -Wextra -Werror tests/"$unit".c -o "$out/$unit"
    "$out/$unit"
done
for unit in token_test config_test menu_test test duration screen_test; do
    c++ -std=c++17 -pthread -Wall -Wextra -Werror tests/"$unit".cpp -o "$out/$unit"
    case "$unit" in
        token_test|config_test) "$out/$unit" "$out" ;;
        *) "$out/$unit" ;;
    esac
done
