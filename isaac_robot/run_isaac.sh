#!/usr/bin/env bash
set -euo pipefail
project_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
isaac_install="${ISAAC_SIM_ROOT:-/home/dhqg/isaacsim/isaac-sim-standalone-6.1.0-linux-x86_64}"
exec "$isaac_install/python.sh" --no-ros-env "$project_dir/teach_repeat.py" "$@"
