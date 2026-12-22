cmake_minimum_required(VERSION 3.16)
project(SecureMac LANGUAGES C CXX)
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(M "${ROOT}/scratch/mbedtls-4.1.2")
set(P "${M}/tf-psa-crypto")
file(GLOB crypto_sources
    "${M}/library/*.c" "${P}/core/*.c" "${P}/extras/*.c"
    "${P}/platform/*.c" "${P}/utilities/*.c" "${P}/drivers/builtin/src/*.c")
add_library(tls STATIC ${crypto_sources})
target_include_directories(tls SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${M}/include
    ${P}/include ${P}/drivers/builtin/include)
target_include_directories(tls PRIVATE ${M}/library ${P}/core ${P}/dispatch
    ${P}/platform ${P}/extras ${P}/utilities ${P}/drivers/builtin/src)
target_compile_definitions(tls PUBLIC MBEDTLS_CONFIG_FILE="tls_config.h"
    TF_PSA_CRYPTO_CONFIG_FILE="crypto_config.h")
target_compile_options(tls PRIVATE -O2 -fno-strict-aliasing)
file(GLOB protocol "${M}/library/*.c")
set_source_files_properties(${protocol} PROPERTIES COMPILE_OPTIONS "-Os")

set(KIT "${ROOT}/native/kit")
set(YY "${ROOT}/scratch/yyjson-0.11.1/src")
set(OLD "${ROOT}/guest")
set(Z "${ZLIB_SOURCE}")
add_library(kit_z STATIC ${Z}/adler32.c ${Z}/crc32.c ${Z}/deflate.c ${Z}/trees.c
    ${Z}/zutil.c ${Z}/inflate.c ${Z}/inffast.c ${Z}/inftrees.c ${Z}/uncompr.c)
target_compile_options(kit_z PRIVATE -Os -fno-strict-aliasing)
add_application(SecureMac main.c identity.c https.c inspect.c file_tools.c system.c ../transport.c ../http.c ../rpc.c ${KIT}/schema.c ${KIT}/text.c ${KIT}/png.c
    ${KIT}/binary.c ${KIT}/glue.c ${KIT}/transfer.c ${YY}/yyjson.c
    ${OLD}/controls.c ${OLD}/files.c ${OLD}/screen.c secure.r CREATOR McSc)
target_include_directories(SecureMac PRIVATE ${YY} ${KIT} ${Z} ${OLD})
target_compile_definitions(SecureMac PRIVATE KIT_HTTPS=1 YYJSON_DISABLE_INCR_READER=1
    YYJSON_DISABLE_FAST_FP_CONV=1 YYJSON_DISABLE_UTILS=1 YYJSON_DISABLE_NON_STANDARD=1
    YYJSON_DISABLE_UNALIGNED_MEMORY_ACCESS=1)
target_link_libraries(SecureMac kit_z tls OpenTransportLib OpenTptInternetLib)
add_application(ToolTarget ../bench/target.c target.r CREATOR McTg)
target_compile_definitions(ToolTarget PRIVATE SECURE_FIXTURE=1)
foreach(app SecureMac ToolTarget)
    target_compile_options(${app} PRIVATE -std=gnu11 -Os -Wall -Wextra -Wno-multichar -fno-strict-aliasing)
endforeach()
