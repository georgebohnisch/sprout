# Both the native application and offline harness use the same Toolbox code.
set(KIT "${ROOT}/native/kit")
set(YY "${ROOT}/scratch/yyjson-0.11.1/src")
set(OLD "${ROOT}/guest")
set(Z "${ZLIB_SOURCE}")
set(KIT_SOURCES ${KIT}/schema.c ${KIT}/text.c ${KIT}/png.c ${KIT}/binary.c
    ${KIT}/glue.c ${KIT}/transfer.c ${YY}/yyjson.c ${OLD}/controls.c ${OLD}/files.c)
set(KIT_JSON_DEFINES YYJSON_DISABLE_INCR_READER=1 YYJSON_DISABLE_FAST_FP_CONV=1
    YYJSON_DISABLE_UTILS=1 YYJSON_DISABLE_NON_STANDARD=1 YYJSON_DISABLE_UNALIGNED_MEMORY_ACCESS=1)
add_library(kit_z STATIC ${Z}/adler32.c ${Z}/crc32.c ${Z}/deflate.c ${Z}/trees.c ${Z}/zutil.c)
target_compile_options(kit_z PRIVATE -Os -fno-strict-aliasing)
