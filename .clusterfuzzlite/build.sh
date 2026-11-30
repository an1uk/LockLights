#!/bin/bash -eu
# Builds the libFuzzer target for the update-check parsers (src/parse.c).
# $CC, $CFLAGS, $CXX, $CXXFLAGS, $LIB_FUZZING_ENGINE and $OUT come from
# ClusterFuzzLite and set up the sanitizers and fuzzing engine.
$CC $CFLAGS -I"$SRC/locklights/src" -c "$SRC/locklights/src/parse.c" -o parse.o
$CC $CFLAGS -I"$SRC/locklights/src" -c "$SRC/locklights/fuzz/fuzz_parsers.c" -o fuzz_parsers.o
$CXX $CXXFLAGS $LIB_FUZZING_ENGINE fuzz_parsers.o parse.o -o "$OUT/fuzz_parsers"
