#!/bin/sh
# Build the test lab (configurable test table + player model on the real physics engine).
cd "$(dirname "$0")/../.." || exit 1
g++ -std=gnu++17 -O2 -Wno-unused-parameter -Wno-unused-variable -o tools/study/lab tools/study/lab.cpp src/engine/physics.cpp -lm
