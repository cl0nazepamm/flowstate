# Writes the core's build stamp header: cmake -DOUT=<file> -P write_stamp.cmake
string(TIMESTAMP _now "%Y-%m-%d %H:%M:%S")
file(WRITE "${OUT}" "#pragma once\n#define FLOWSTATE_CORE_BUILD_TIME \"${_now}\"\n")
