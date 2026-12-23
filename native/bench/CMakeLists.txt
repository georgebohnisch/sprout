cmake_minimum_required(VERSION 3.16)
project(ToolBench LANGUAGES C CXX)
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(KIT "${ROOT}/native/kit")
set(YY "${ROOT}/scratch/yyjson-0.11.1/src")
set(OLD "${ROOT}/guest")
set(Z "${ZLIB_SOURCE}")
add_library(kit_z STATIC ${Z}/adler32.c ${Z}/crc32.c ${Z}/deflate.c ${Z}/trees.c
    ${Z}/zutil.c ${Z}/inflate.c ${Z}/inffast.c ${Z}/inftrees.c ${Z}/uncompr.c)
target_compile_options(kit_z PRIVATE -Os -fno-strict-aliasing)
add_application(ToolBench bench.c cases.c ${KIT}/schema.c ${KIT}/text.c ${KIT}/png.c
    ${KIT}/binary.c ${KIT}/glue.c ${KIT}/transfer.c ${YY}/yyjson.c
    ${OLD}/controls.c ${OLD}/files.c ${OLD}/screen.c bench.r CREATOR McKt)
target_include_directories(ToolBench PRIVATE ${YY} ${KIT} ${Z} ${OLD})
target_compile_definitions(ToolBench PRIVATE KIT_OFFLINE=1 YYJSON_DISABLE_INCR_READER=1
    YYJSON_DISABLE_FAST_FP_CONV=1 YYJSON_DISABLE_UTILS=1 YYJSON_DISABLE_NON_STANDARD=1
    YYJSON_DISABLE_UNALIGNED_MEMORY_ACCESS=1)
target_link_libraries(ToolBench kit_z)
add_application(ToolTarget target.c target.r CREATOR McTg)
foreach(app ToolBench ToolTarget)
    target_compile_options(${app} PRIVATE -std=gnu11 -Os -Wall -Wextra -Wno-multichar -fno-strict-aliasing)
endforeach()
