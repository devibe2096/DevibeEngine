#!/bin/bash
# Devibe Engine (macOS): run all automated tests (normal + memory checker).
cd "$(dirname "$0")" && ./scripts/dev.sh test
read -r -p "Enter で閉じます"
