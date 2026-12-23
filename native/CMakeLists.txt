cmake_minimum_required(VERSION 3.16)
project(NativeLab LANGUAGES C CXX)
set(YYJSON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../scratch/yyjson-0.11.1/src")
add_application(NativeLab main.c transport.c http.c rpc.c "${YYJSON_DIR}/yyjson.c"
                lab.r CREATOR McLb)
target_include_directories(NativeLab PRIVATE "${YYJSON_DIR}" "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(NativeLab PRIVATE YYJSON_DISABLE_INCR_READER=1
    YYJSON_DISABLE_FAST_FP_CONV=1 YYJSON_DISABLE_UTILS=1 YYJSON_DISABLE_NON_STANDARD=1 YYJSON_DISABLE_UNALIGNED_MEMORY_ACCESS=1)
target_compile_options(NativeLab PRIVATE -std=gnu11 -Os -Wall -Wextra -Wno-multichar -fno-strict-aliasing)
target_link_libraries(NativeLab OpenTransportLib OpenTptInternetLib)
