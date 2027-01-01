# The iPad's and the iPhone's app, made into an Xcode project:
#   native/ios/deps.sh iphoneos && cmake -G Xcode -S native/ios -B native/build/ios/app -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos -DCMAKE_OSX_ARCHITECTURES=arm64
# SDL2 has no scenes, without which an app built with iOS 27's SDK doesn't start: docs/development.md says what to do after Xcode 27.
cmake_minimum_required(VERSION 3.24)
set(CMAKE_OSX_DEPLOYMENT_TARGET 16.0)
if(CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator")
    set(CMAKE_Swift_COMPILER_TARGET ${CMAKE_OSX_ARCHITECTURES}-apple-ios16.0-simulator)
else()
    set(CMAKE_Swift_COMPILER_TARGET ${CMAKE_OSX_ARCHITECTURES}-apple-ios16.0)
endif()
project(KPuppy C OBJC Swift)
set(NATIVE ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(DEPS ${NATIVE}/build/ios)

file(READ ${NATIVE}/webos/appinfo.json APPINFO) # the version is the TV app's
string(JSON KPUPPY_ID GET ${APPINFO} id)
string(JSON KPUPPY_VERSION GET ${APPINFO} version)
set(BUNDLE_ID ${KPUPPY_ID} CACHE STRING "Apple's name for the app, which has to be nobody else's")

if(CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator") # (it may be a path by now)
    set(SSL ${DEPS}/openssl/iphonesimulator)
    set(PLATFORM iPhoneSimulator)
else()
    set(SSL ${DEPS}/openssl/iphoneos)
    set(PLATFORM iPhoneOS)
endif()

set(CMAKE_POLICY_DEFAULT_CMP0077 NEW) # else SDL's own choices win over these
set(SDL_SHARED OFF)
set(SDL_STATIC ON)
set(SDL_TEST OFF)
add_subdirectory(${DEPS}/SDL2 SDL2 EXCLUDE_FROM_ALL)

file(GLOB SOURCES CONFIGURE_DEPENDS ${NATIVE}/src/*.c ${NATIVE}/platform/ios/*.m ${NATIVE}/platform/ios/*.swift)
add_executable(KPuppy MACOSX_BUNDLE ${SOURCES} ${NATIVE}/platform/tell.c ${NATIVE}/platform/tell_my.c ${NATIVE}/platform/tell_film.c ${NATIVE}/homeplus/render.c ${NATIVE}/homeplus/gfx.c ${NATIVE}/third_party/cJSON.c)
set(OURS $<COMPILE_LANGUAGE:C,OBJC>)
target_compile_definitions(KPuppy PRIVATE $<${OURS}:_GNU_SOURCE> $<${OURS}:GLES_SILENCE_DEPRECATION> $<${OURS}:KPUPPY_ID="${KPUPPY_ID}"> $<${OURS}:KPUPPY_VERSION="${KPUPPY_VERSION}">
    $<${OURS}:KPUPPY_CLIENT_SECRET="$ENV{KPUPPY_CLIENT_SECRET}"> $<${OURS}:KPUPPY_SHARED="$ENV{KPUPPY_SHARED}">)
target_compile_options(KPuppy PRIVATE $<${OURS}:-O2> $<${OURS}:-Wall> $<${OURS}:-Wextra> $<${OURS}:-Wno-unused-parameter> $<${OURS}:-Wno-missing-field-initializers> $<$<COMPILE_LANGUAGE:OBJC>:-fobjc-arc>
    "$<$<COMPILE_LANGUAGE:Swift>:SHELL:-parse-as-library -import-objc-header ${NATIVE}/platform/ios/bridge.h>") # (main() is SDL's)
target_include_directories(KPuppy PRIVATE ${NATIVE}/src ${NATIVE}/platform ${NATIVE}/homeplus ${NATIVE}/third_party ${SSL}/include)
target_link_libraries(KPuppy PRIVATE SDL2::SDL2main SDL2::SDL2-static ${SSL}/lib/libssl.a ${SSL}/lib/libcrypto.a
    "-framework AVFoundation" "-framework AVKit" "-framework CoreMedia" "-framework ImageIO" "-framework MediaPlayer" "-framework Network" "-framework QuartzCore" "-framework UIKit")
set_target_properties(KPuppy PROPERTIES
    C_STANDARD 11
    OBJC_STANDARD 11
    Swift_LANGUAGE_VERSION 5
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER ${BUNDLE_ID}
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
    XCODE_ATTRIBUTE_CODE_SIGN_STYLE Automatic)
add_custom_command(TARGET KPuppy POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${NATIVE}/assets $<TARGET_BUNDLE_CONTENT_DIR:KPuppy>/assets
    COMMAND sips -z 152 152 ${NATIVE}/webos/largeIcon.png --out "$<TARGET_BUNDLE_CONTENT_DIR:KPuppy>/icon@2x~ipad.png" >/dev/null
    COMMAND sips -z 120 120 ${NATIVE}/webos/largeIcon.png --out "$<TARGET_BUNDLE_CONTENT_DIR:KPuppy>/icon@2x.png" >/dev/null
    COMMAND sips -z 180 180 ${NATIVE}/webos/largeIcon.png --out "$<TARGET_BUNDLE_CONTENT_DIR:KPuppy>/icon@3x.png" >/dev/null)
