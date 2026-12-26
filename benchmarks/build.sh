#!/bin/sh
set -eu
cd "$(dirname "$0")"
: "${ORTOOLS_ROOT:?Set ORTOOLS_ROOT to the extracted OR-Tools C++ SDK}"
"${CXX:-c++}" -std=c++17 -O2 -DNDEBUG -DOR_PROTO_DLL= -I"$ORTOOLS_ROOT/include" job_shop.cpp \
    -L"$ORTOOLS_ROOT/lib" -Wl,-rpath,"$ORTOOLS_ROOT/lib" -lortools -lprotobuf -o job_shop
