cmake_minimum_required(VERSION 3.18)
project(KPuppy C CXX)
set(NATIVE ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(DEPS ${NATIVE}/build/android)

set(SDL_STATIC OFF)
add_subdirectory(${DEPS}/SDL2 SDL2)

file(GLOB SOURCES CONFIGURE_DEPENDS ${NATIVE}/src/*.c)
list(REMOVE_ITEM SOURCES ${NATIVE}/src/video.c) # LG's
# video_fake.c: a film is made up, for now
add_library(main SHARED ${SOURCES} android.c ${NATIVE}/test/video_fake.c ${NATIVE}/homeplus/render.c ${NATIVE}/homeplus/gfx.c ${NATIVE}/third_party/cJSON.c)
set_target_properties(main PROPERTIES C_STANDARD 11)
target_compile_definitions(main PRIVATE _GNU_SOURCE KPUPPY_ID="${KPUPPY_ID}" KPUPPY_VERSION="${KPUPPY_VERSION}" KPUPPY_CLIENT_SECRET="${KPUPPY_CLIENT_SECRET}")
target_compile_options(main PRIVATE -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
target_include_directories(main PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${NATIVE}/src ${NATIVE}/homeplus ${NATIVE}/third_party ${DEPS}/openssl/${ANDROID_ABI}/include)
target_link_libraries(main PRIVATE SDL2 ${DEPS}/openssl/${ANDROID_ABI}/lib/libssl.a ${DEPS}/openssl/${ANDROID_ABI}/lib/libcrypto.a jnigraphics log m)
