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

include("${ROOT}/native/kit/common.cmake")
option(CLASSIC_MCP "Build the provisioned private LAN endpoint" OFF)
if(CLASSIC_MCP)
    target_compile_definitions(tls PUBLIC CLASSIC_MCP=1)
    set(APP Sprout)
    set(JENT "${ROOT}/scratch/jitterentropy")
    add_library(jitter STATIC ${JENT}/src/jitterentropy-base.c ${JENT}/src/jitterentropy-gcd.c
        ${JENT}/src/jitterentropy-health.c ${JENT}/src/jitterentropy-noise.c
        ${JENT}/src/jitterentropy-sha3.c ${JENT}/src/jitterentropy-timer.c)
    target_include_directories(jitter SYSTEM PUBLIC ${JENT})
    # The noise source requires an unoptimized translation unit.
    target_compile_options(jitter PRIVATE -O0 -fno-lto -include errno.h)
    set(CN "${ROOT}/scratch/classicnet")
    set(MONO "${ROOT}/scratch/classic/monocypher-4.0.3/src")
    set(START ../classic/confirm.r ../classic/bootstrap.c ../classic/network.c ../classic/volume.c ../classic/appearance.c
        ../classic/updates.c ../classic/release.c ../classic/download.c ../classic/json_view.c
        ${CN}/src/cn_http.c ${CN}/src/cn_request.c
        ../classic/script.c ../classic/dictionary.c ../classic/terminology.c
        ../classic/inventory.c ../classic/inventory_mac.c
        ../classic/waits.c ../classic/capture.c ../classic/developer.c ../classic/resource_map.c
        ../classic/journal.c ../classic/journal_mac.c ../classic/main.c ../classic/identity.c ../classic/auth.c ../classic/activity.c
        ../classic/windows.c ../classic/preferences.c ../classic/log_window.c ../classic/startup.c ${MONO}/monocypher.c)
    set(CREATOR_CODE McPk)
else()
    set(APP SecureMac)
    set(START main.c identity.c ${OLD}/screen.c)
    set(CREATOR_CODE McSc)
endif()
add_application(${APP} ${START} https.c inspect.c file_tools.c system.c ../transport.c ../http.c ../rpc.c ${KIT_SOURCES} secure.r CREATOR ${CREATOR_CODE})
target_include_directories(${APP} PRIVATE ${YY} ${KIT} ${Z} ${OLD})
target_compile_definitions(${APP} PRIVATE KIT_HTTPS=1 ${KIT_JSON_DEFINES})
target_link_libraries(${APP} kit_z tls OpenTransportLib OpenTptInternetLib)
if(CLASSIC_MCP)
    # Retro68 tracks the Rez file but not the version header it includes.
    add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/confirm.r.rsrc.bin" APPEND
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../classic/version.h")
    target_include_directories(${APP} PRIVATE ${MONO} ${CN}/include ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(${APP} AppearanceLib MenusLib jitter)
    # Built only by the isolated guest regression, never linked into Sprout.
    add_application(DialogTest ../../tests/classic_dialog.c ../../tests/classic_dialog.r CREATOR SpDt)
    target_link_libraries(DialogTest AppearanceLib)
    add_application(ScreenTest ../../tests/classic_screen.c ../../tests/classic_screen.r CREATOR SpSc)
    target_compile_definitions(${APP} PRIVATE CLASSIC_MCP=1)
    if(SPROUT_UPDATE_LAB)
        set_source_files_properties(../transport.c PROPERTIES COMPILE_DEFINITIONS SPROUT_UPDATE_LAB=1)
    endif()
endif()
add_application(ToolTarget ../bench/target.c target.r CREATOR McTg)
target_compile_definitions(ToolTarget PRIVATE SECURE_FIXTURE=1)
foreach(app ${APP} ToolTarget)
    target_compile_options(${app} PRIVATE -std=gnu11 -Os -Wall -Wextra -Wno-multichar -fno-strict-aliasing)
endforeach()
