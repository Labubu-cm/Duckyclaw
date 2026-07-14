#!/usr/bin/env bash
set -e
cd /d/Tuya/DuckyClaw/TuyaOpen

# Skip platform update prompts
mkdir -p .cache && touch .cache/.dont_prompt_update_platform

# Source SDK environment
. ./export.sh

# cd to app dir
cd /d/Tuya/DuckyClaw/TuyaOpen/apps/tuya.ai/ble_test

# Run tos.py build
python3 /d/Tuya/DuckyClaw/TuyaOpen/tos.py build
