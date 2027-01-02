#!/usr/bin/env bash
set -euo pipefail
python3 src/pc_gaming/feature_engine.py --manifest config/gaming-features.json --profile profiles/default-pc.env --emit-env .tmp/pc-runtime.env --strict
echo "POCKET_PC_GAMING_VERIFY: OK"
