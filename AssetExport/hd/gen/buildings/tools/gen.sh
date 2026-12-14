#!/bin/bash
# gen.sh <sheet>... : 15 credits each
cd "$(dirname "$0")/.."
for s in "$@"; do (tripo generate image-to-image inputs/$s.png --model banana_pro -p aspect_ratio=$(python -c "import json;print(json.load(open('inputs/layout.json'))['$s']['ar'])") -p size=2K --prompt "$(cat tools/prompt_$s.txt)" --name c2b-$s -o out/$s --yes --no-open 2>&1 | tail -1 | cut -c1-200 | sed "s/^/$s: /") & sleep 2; done; wait; tripo balance
