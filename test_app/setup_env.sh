#!/usr/bin/bash
# Test app environment: ESP-IDF tools and build/flash commands.
# Must be sourced (bash or zsh): source test_app/setup_env.sh
#
#   fastbuild   build + flash, logs in maxicom
#   fullbuild   same, after an idf.py fullclean
#   flashlog    flash only, logs in maxicom
#
# ESP-IDF is in ~/cots/esp-idf, unless IDF_PATH is already set.
# The port is /dev/ttyUSB0, unless ESPPORT is already set.

if ! (return 0 2>/dev/null); then
  echo "This script must be sourced: source ${0}"
  exit 1
fi

# BASH_SOURCE is empty in zsh, where $0 is the sourced file
LEDFX_TEST_APP=$(cd -- "$(dirname -- "${BASH_SOURCE[0]:-$0}")" &>/dev/null && pwd)

source "${IDF_PATH:-$HOME/cots/esp-idf}/export.sh" || return 1

export ESPPORT="${ESPPORT:-/dev/ttyUSB0}" # read by idf.py

function alarm {
  printf '\a'
}

# Flash with idf.py while maxicom keeps the logs: it gives the port up for the
# flash, takes it back, then resets the board to show the whole boot log.
# The body is in ( ), a subshell: its traps end with it, not with your terminal
flashlog() (
  maxicom cli detach || exit 1

  # Popup in maxicom, taken away when the subshell ends, whatever the reason
  trap 'maxicom cli narrate off' EXIT
  maxicom cli narrate "Flashing"

  # With this trap, Ctrl-C stops idf.py only, so the port is still given back
  trap : INT
  if ! idf.py flash; then
    maxicom cli attach
    exit 1
  fi

  # board-reset comes from the esp32 profile, and loading it twice is an error
  if ! maxicom cli profile | grep -qw esp32; then
    maxicom cli 'profile load esp32' || echo "flashlog: esp32 profile not loaded"
  fi
  maxicom cli 'attach; board-reset'
)

function fastbuild {
  idf.py build && alarm && flashlog
}

function fullbuild {
  idf.py fullclean && fastbuild
}

cd "$LEDFX_TEST_APP"
