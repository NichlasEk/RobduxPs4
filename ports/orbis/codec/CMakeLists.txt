set(CORDIAL_FFMPEG_ROOT "/opt/pacbrew/ps4/openorbis/usr" CACHE PATH "Native PS4 FFmpeg installation")
add_library(cordial_codec_backend INTERFACE)
if(CORDIAL_ORBIS)
  find_package(ZLIB REQUIRED)
  target_include_directories(cordial_codec_backend INTERFACE "${CORDIAL_FFMPEG_ROOT}/include")
  target_link_libraries(cordial_codec_backend INTERFACE
    "${CORDIAL_FFMPEG_ROOT}/lib/libavcodec.a" "${CORDIAL_FFMPEG_ROOT}/lib/libswresample.a"
    "${CORDIAL_FFMPEG_ROOT}/lib/libavutil.a" "${CORDIAL_FFMPEG_ROOT}/lib/libbz2.a" ZLIB::ZLIB m)
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(CODEC REQUIRED IMPORTED_TARGET libavcodec libavutil)
  target_link_libraries(cordial_codec_backend INTERFACE PkgConfig::CODEC)
endif()
add_executable(codec_backend_probe backend_probe.c)
target_link_libraries(codec_backend_probe PRIVATE cordial_codec_backend)
if(CORDIAL_ORBIS)
  orbis_executable(codec_backend_probe)
else()
  add_test(NAME codec_backend COMMAND codec_backend_probe)
endif()

add_library(cordial_codec STATIC adapter.cpp)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_codec PRIVATE CORDIAL_ORBIS=1)
endif()
target_link_libraries(cordial_codec PUBLIC cordial_codec_backend cordial_media)
find_program(CODEC_CLANG clang REQUIRED)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_codec_guest.so"
  COMMAND "${CODEC_CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libmediandk.so"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_codec_guest.so"
  DEPENDS guest.c fixture.h VERBATIM)
add_custom_target(codec_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_codec_guest.so")
add_executable(codec_probe probe.cpp)
add_dependencies(codec_probe codec_guest)
target_compile_definitions(codec_probe PRIVATE _GNU_SOURCE)
target_link_libraries(codec_probe PRIVATE cordial_codec linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(codec_probe PRIVATE "${CMAKE_BINARY_DIR}/linker/mcpelauncher-linker/include" "${CMAKE_CURRENT_SOURCE_DIR}/../linker/include")
  target_link_libraries(codec_probe PRIVATE c++ c++abi m)
  orbis_executable(codec_probe)
else()
  find_package(Threads REQUIRED)
  target_link_libraries(codec_probe PRIVATE Threads::Threads m)
  add_test(NAME android_media_codec COMMAND codec_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_codec_guest.so")
  set_tests_properties(android_media_codec PROPERTIES TIMEOUT 20)
endif()

target_link_libraries(client_probe PRIVATE cordial_codec)
