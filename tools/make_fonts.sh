#!/bin/sh
# Regenerates the handwritten screen fonts in src/fonts/ from the TTFs in fonts/.
#   Gaegu      - left side (temperatures, conditions, labels) and the message screens
#   Comic Neue - the 5-day forecast column
#   LucasHand  - the big temperature numbers (built from assets/handwriting/sample.png
#                by tools/build_hand_font.py)
set -e
cd "$(dirname "$0")/.."
T=tools/ttf2gfx.py
SMALL_LEFT=${SMALL_LEFT:-fonts/Gaegu-Bold.ttf}
FORECAST=${FORECAST:-fonts/ComicNeue-Bold.ttf}
python3 $T fonts/LucasHand.otf     --cap 33 --name HandNumXL    > src/fonts/HandNumXL.h
python3 $T fonts/LucasHand.otf     --cap 25 --name HandNumL     > src/fonts/HandNumL.h
python3 $T fonts/Gaegu-Bold.ttf    --cap 16 --name HandTitle    > src/fonts/HandTitle.h
python3 $T fonts/Gaegu-Bold.ttf    --cap 13 --name HandBold     > src/fonts/HandBold.h
python3 $T fonts/Gaegu-Regular.ttf --cap 13 --name HandText     > src/fonts/HandText.h
python3 $T "$SMALL_LEFT"           --cap 10 --name HandSmall    > src/fonts/HandSmall.h
python3 $T "$FORECAST"             --cap 9  --name HandForecast > src/fonts/HandForecast.h
echo "fonts written to src/fonts/"
