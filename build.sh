#!/usr/bin/env bash
set -e

cd /d/Tuya/DuckyClaw/TuyaOpen

# Skip platform update prompts
mkdir -p .cache && touch .cache/.dont_prompt_update_platform

# Source SDK environment (this cd's into TuyaOpen/)
. ./export.sh

# Now cd to the APP directory (must be after export.sh because export.sh cd's)
cd /d/Tuya/DuckyClaw/TuyaOpen/apps/tuya.ai/your_chat_bot

# Run tos.py build from the app directory
python3 /d/Tuya/DuckyClaw/TuyaOpen/tos.py build
