#!/bin/sh
# Build the flow study (bare table, real engine physics).
cd "$(dirname "$0")/../.." || exit 1
g++ -std=gnu++17 -O2 -Wno-unused-parameter -o tools/study/study tools/study/study.cpp src/engine/physics.cpp -lm
