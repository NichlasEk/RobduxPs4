cmake_minimum_required(VERSION 3.20)
project(cordial_orbis_bringup LANGUAGES C CXX)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
option(CORDIAL_LINKER_AUDIT "Compile the Android loader to expose remaining port blockers" OFF)
add_library(cordial_orbis_vm STATIC vm.c)
target_compile_options(cordial_orbis_vm PRIVATE -Wall -Wextra -Werror)
target_include_directories(cordial_orbis_vm PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
add_executable(vm_probe vm_probe.c)
target_compile_options(vm_probe PRIVATE -Wall -Wextra -Werror)
target_link_libraries(vm_probe PRIVATE cordial_orbis_vm)
function(orbis_executable target)
  # Private musl state is used to retain allocator locking for native threads.
  # A different SDK must be audited before its layout can be touched.
  file(SHA256 "${OO_PS4_TOOLCHAIN}/lib/libc.a" _libc_sha256)
  if(NOT _libc_sha256 STREQUAL "dd3f25830490bc0aab6a87a1bce890a502e2ec874ac8c3169e37210c4e49aef7")
    message(FATAL_ERROR "Unaudited Orbis libc.a: native-thread locking bootstrap requires a layout audit")
  endif()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${OO_PS4_TOOLCHAIN}/lib/libc.a" "${OO_PS4_TOOLCHAIN}/link.x")
  target_sources(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/runtime/libc_threads.c")
  target_compile_definitions(${target} PRIVATE CORDIAL_ORBIS=1)
  # Orphan .data.* initialisers were zero at runtime in packaged probes. Fold
  # them into .data to preserve SDK standard streams (otherwise all fd fields are 0).
  file(READ "${OO_PS4_TOOLCHAIN}/link.x" _link_script)
  string(FIND "${_link_script}" "*(.data)" _data_match)
  if(_data_match EQUAL -1)
    message(FATAL_ERROR "Unaudited SDK link.x: expected standalone .data input rule")
  endif()
  string(REPLACE "*(.data)" "*(.data .data.*)" _link_script "${_link_script}")
  file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/orbis-data-link.x" CONTENT "${_link_script}" @ONLY)
  set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${CMAKE_BINARY_DIR}/orbis-data-link.x")
  target_link_options(${target} PRIVATE -nostdlib -fuse-ld=lld
    "-Wl,-pie,--no-dynamic-linker,--script=${CMAKE_BINARY_DIR}/orbis-data-link.x,--eh-frame-hdr"
    "-L${OO_PS4_TOOLCHAIN}/lib")
  # Android-loader executables wrap SDK lstat callers and import the real kernel
  # entry. Other standalone probes retain their existing SDK link policy.
  get_target_property(_native_dependencies ${target} LINK_LIBRARIES)
  if("linker" IN_LIST _native_dependencies)
    add_dependencies(${target} cordial_native_libc)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    find_program(CORDIAL_READELF NAMES llvm-readelf readelf REQUIRED)
    set(_binding_check "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/linker/check-native-lstat.py")
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${_binding_check}")
    add_custom_command(TARGET ${target} POST_BUILD
      COMMAND "${Python3_EXECUTABLE}" "${_binding_check}" "$<TARGET_FILE:${target}>" "${CORDIAL_READELF}"
      VERBATIM)

    target_link_libraries(${target} PRIVATE "${OO_PS4_TOOLCHAIN}/lib/crt1.o"
      "${CMAKE_BINARY_DIR}/linker/libc-native-stat.a" kernel)
  else()
    target_link_libraries(${target} PRIVATE "${OO_PS4_TOOLCHAIN}/lib/crt1.o" c kernel)
  endif()
  set_target_properties(${target} PROPERTIES SUFFIX .elf)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/${target}"
    COMMAND "${CMAKE_COMMAND}" -E env "OO_PS4_TOOLCHAIN=${OO_PS4_TOOLCHAIN}"
      "${OO_PS4_TOOLCHAIN}/bin/linux/create-fself"
      "-in=$<TARGET_FILE:${target}>"
      "-out=${CMAKE_CURRENT_BINARY_DIR}/${target}/${target}.oelf"
      --eboot "${CMAKE_CURRENT_BINARY_DIR}/${target}/eboot.bin" --paid 0x3800000000000011
    VERBATIM)
endfunction()

# Exercise Cordial's actual JNI dependency without GTK, D-Bus, or Rust std.
# No generated missing-method wrappers or nonzero fallback objects in this probe.
set(JNIVM_ENABLE_DEBUG OFF CACHE BOOL "JNI code generation" FORCE)
set(JNIVM_ENABLE_RETURN_NON_ZERO OFF CACHE BOOL "JNI fallback objects" FORCE)
add_subdirectory(../../third_party/libjnivm libjnivm EXCLUDE_FROM_ALL)
include(runtime/jni-dispatch.cmake)
# With JNI_DEBUG off, vm.h instantiates unordered_map<string,...> before
# including string. GCC 16's library rejects the incomplete hash specialisation;
# make the header available without modifying the pinned submodule.
target_compile_options(jnivm PRIVATE -include string)
add_library(cordial_framework STATIC runtime/framework.cpp runtime/framework_test.cpp runtime/web_bridge.cpp runtime/session.cpp)
target_link_libraries(cordial_framework PUBLIC jnivm)
if(NOT CORDIAL_ORBIS)
  add_executable(session_test runtime/session_test.cpp)
  target_link_libraries(session_test PRIVATE cordial_framework)
  add_test(NAME persistent_session_boundary COMMAND session_test)
endif()

add_executable(jni_probe jni_probe.cpp)
target_link_libraries(jni_probe PRIVATE jnivm cordial_framework)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_orbis_vm PUBLIC CORDIAL_ORBIS=1)
  orbis_executable(vm_probe)
  add_executable(direct_memory_probe direct_memory_probe.c)
  target_compile_options(direct_memory_probe PRIVATE -Wall -Wextra -Werror)
  orbis_executable(direct_memory_probe)
  target_link_libraries(jni_probe PRIVATE c++ c++abi m)
  orbis_executable(jni_probe)
else()
  enable_testing()
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  add_test(NAME persistent_session_store COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_session_store.py")
  add_test(NAME apk_asset_staging COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/stage_assets_test.py")
  add_test(NAME vm_roundtrip COMMAND vm_probe)
  add_test(NAME jni_roundtrip COMMAND jni_probe)
endif()

add_library(cordial_window STATIC runtime/window.cpp)

if(CORDIAL_LINKER_AUDIT)
  add_subdirectory(linker)
endif()

add_subdirectory(graphics)

if(CORDIAL_LINKER_AUDIT)
  add_subdirectory(codec)
endif()

# PCM output foundation for the WebRTC JNI bridge. No microphone or engine hooks.
add_library(cordial_audio_output STATIC runtime/audio_output.cpp runtime/audio_output_test.cpp)
target_compile_options(cordial_audio_output PRIVATE -Wall -Wextra -Werror)
add_executable(audio_output_probe audio_output_probe.cpp)
target_link_libraries(audio_output_probe PRIVATE cordial_audio_output)
if(CORDIAL_ORBIS)
  target_sources(cordial_audio_output PRIVATE runtime/audio_output_orbis.cpp)
  target_compile_definitions(cordial_audio_output PUBLIC CORDIAL_ORBIS=1)
  target_link_libraries(audio_output_probe PRIVATE SceAudioOut c++ c++abi m)
  orbis_executable(audio_output_probe)
else()
  add_test(NAME audio_output_boundary COMMAND audio_output_probe)
endif()

add_library(cordial_webrtc_audio STATIC runtime/webrtc_audio.cpp runtime/webrtc_audio_test.cpp)
target_link_libraries(cordial_webrtc_audio PUBLIC jnivm cordial_audio_output)
add_executable(webrtc_audio_probe webrtc_audio_probe.cpp)
target_link_libraries(webrtc_audio_probe PRIVATE cordial_webrtc_audio)
if(CORDIAL_ORBIS)
  target_link_libraries(webrtc_audio_probe PRIVATE SceAudioOut c++ c++abi m)
  orbis_executable(webrtc_audio_probe)
else()
  add_test(NAME webrtc_audio_jni COMMAND webrtc_audio_probe)
endif()

if(CORDIAL_ORBIS)
  add_executable(native_heap_probe runtime/native_heap_probe.c runtime/native_heap.c)
  orbis_executable(native_heap_probe)
  target_sources(native_heap_probe PRIVATE runtime/native_large_heap.c)
  target_link_options(native_heap_probe PRIVATE "-Wl,--wrap=__mmap,--wrap=__munmap,--wrap=__mremap")
endif()
if(NOT CORDIAL_ORBIS)
  add_executable(native_heap_test runtime/native_heap_test.c)
  target_compile_options(native_heap_test PRIVATE -UNDEBUG)
  add_test(NAME native_heap_growth COMMAND native_heap_test)
  add_executable(native_heap_guard_test runtime/native_heap_guard_test.c)
  target_compile_options(native_heap_guard_test PRIVATE -UNDEBUG)
  target_link_libraries(native_heap_guard_test PRIVATE pthread)
  add_test(NAME native_heap_guards COMMAND native_heap_guard_test)
endif()
if(NOT CORDIAL_ORBIS)
  add_executable(diagnostic_report_test runtime/diagnostic_report_test.cpp)
  add_executable(client_bundle_test runtime/client_bundle_test.cpp)
  target_compile_options(client_bundle_test PRIVATE -UNDEBUG)
  add_test(NAME client_bundle_selection COMMAND client_bundle_test)
  target_compile_options(diagnostic_report_test PRIVATE -UNDEBUG)
  target_link_libraries(diagnostic_report_test PRIVATE pthread)
  add_test(NAME concurrent_diagnostic_records COMMAND diagnostic_report_test)
endif()

if(NOT CORDIAL_ORBIS)
  add_executable(web_bridge_test runtime/web_bridge_test.cpp)
  target_link_libraries(web_bridge_test PRIVATE cordial_framework)
  target_compile_options(web_bridge_test PRIVATE -UNDEBUG)
  add_test(NAME web_bridge_transport COMMAND web_bridge_test)
  add_test(NAME firefox_bridge_policy COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/firefox/test_host.py")
endif()

add_library(cordial_fmod_audio STATIC runtime/fmod_audio.cpp)
target_link_libraries(cordial_fmod_audio PUBLIC jnivm cordial_audio_output)
add_executable(fmod_audio_probe fmod_audio_probe.cpp)
target_link_libraries(fmod_audio_probe PRIVATE cordial_fmod_audio)
if(CORDIAL_ORBIS)
  target_link_libraries(fmod_audio_probe PRIVATE SceAudioOut c++ c++abi m)
  orbis_executable(fmod_audio_probe)
else()
  add_test(NAME fmod_audio_jni COMMAND fmod_audio_probe)
endif()
