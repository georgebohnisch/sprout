cmake_minimum_required(VERSION 3.16)
project(ClassicMCP LANGUAGES C CXX)
set(MONOCYPHER "${CMAKE_CURRENT_SOURCE_DIR}/../scratch/monocypher-4.0.3/src" CACHE PATH "Monocypher source")
add_application(ClassicMCP main.c network.c controls.c files.c screen.c
                "${MONOCYPHER}/monocypher.c" app.r CREATOR CMCP)
target_include_directories(ClassicMCP PRIVATE "${MONOCYPHER}")
target_compile_options(ClassicMCP PRIVATE -O2 -Wall -Wextra -Wno-multichar -fno-strict-aliasing)
target_link_libraries(ClassicMCP OpenTransportLib OpenTptInternetLib)
