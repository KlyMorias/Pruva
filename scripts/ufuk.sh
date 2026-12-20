#!/bin/bash
# Regenerate the bundled film from its ray tracer and original score.
# Run from the project directory after 'make out/Kiyida.wav'.
set -euo pipefail
OUT_DIR=$1
g++ -O3 -ffast-math -std=c++17 -fopenmp scripts/ufuk.cpp -o "$OUT_DIR/ufuk"
"$OUT_DIR/ufuk" 0 270 15 448 4 |
    ffmpeg -nostdin -loglevel error -y -f rawvideo -video_size 448x252 -framerate 15 -pixel_format rgb24 -i - \
        -i "$OUT_DIR/Kiyida.wav" -fflags +bitexact -flags:v +bitexact -flags:a +bitexact \
        -c:v mjpeg -q:v 4 -threads:v 1 -pix_fmt yuvj420p -c:a pcm_s16le "$OUT_DIR/Ufuk.avi"
ffmpeg -nostdin -loglevel error -y -i "$OUT_DIR/Ufuk.avi" -frames:v 1 -threads:v 1 -pix_fmt rgb24 media/Ufuk.png
mv "$OUT_DIR/Ufuk.avi" media/Ufuk.avi
