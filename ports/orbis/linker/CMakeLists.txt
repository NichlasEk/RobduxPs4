get_filename_component(_root "../../.." ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
find_program(RUSTC rustc REQUIRED)
find_package(ZLIB REQUIRED)
# Reuse Cordial's patch overlay, including RELR support. No submodule mutations.
execute_process(COMMAND "${RUSTC}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare.rs"
  -o "${CMAKE_CURRENT_BINARY_DIR}/prepare-linker" COMMAND_ERROR_IS_FATAL ANY)
set(_overlay "${CMAKE_CURRENT_BINARY_DIR}/mcpelauncher-linker")
execute_process(COMMAND "${CMAKE_CURRENT_BINARY_DIR}/prepare-linker" "${_root}" "${_overlay}"
  COMMAND_ERROR_IS_FATAL ANY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/prepare.rs" "${_root}/patches/apply.rs"
  "${_root}/patches/0001-map-engine-text-read-only.patch"
  "${_root}/patches/0005-parse-relr-dynamic-tags.patch"
  "${_root}/patches/0006-link-guest-arch-objects.patch")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/patches/0001-orbis-host.patch"
  "${CMAKE_CURRENT_SOURCE_DIR}/patches/0002-orbis-fragment-range.patch"
  "${CMAKE_CURRENT_SOURCE_DIR}/patches/0003-orbis-loader-lock.patch"
  "${CMAKE_CURRENT_SOURCE_DIR}/patches/0004-reject-native-tls.patch"
  "${CMAKE_CURRENT_SOURCE_DIR}/patches/0005-orbis-library-identity.patch"
  "${CMAKE_CURRENT_SOURCE_DIR}/patches/0006-orbis-archive-snapshot.patch")
add_subdirectory("${_overlay}" objects)
# The loader's bare -lz cannot find a cross library outside the SDK. Keep an
# explicit imported dependency so host headers/libraries cannot slip in.
get_target_property(_libs linker LINK_LIBRARIES)
list(REMOVE_ITEM _libs z)
set_target_properties(linker PROPERTIES LINK_LIBRARIES "${_libs}"
  INTERFACE_LINK_LIBRARIES "${_libs}")
target_link_libraries(linker PUBLIC ZLIB::ZLIB)
add_library(cordial_loader_io STATIC io.c)
target_link_libraries(cordial_loader_io PUBLIC cordial_menu_profile)
target_compile_options(cordial_loader_io PRIVATE -Wall -Wextra -Werror)
get_target_property(_defs linker COMPILE_DEFINITIONS)
list(REMOVE_ITEM _defs "PATH_MAX=256")
list(APPEND _defs "PATH_MAX=4096")
set_target_properties(linker PROPERTIES COMPILE_DEFINITIONS "${_defs}")
# Comes after upstream's include/: its cdefs wrapper uses include_next.
if(CORDIAL_ORBIS)
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libc-native-stat.a"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare-native-libc.py"
      "${OO_PS4_TOOLCHAIN}/lib/libc.a" "${CMAKE_CURRENT_BINARY_DIR}/libc-native-stat.a" "${CMAKE_AR}"
    DEPENDS "${OO_PS4_TOOLCHAIN}/lib/libc.a" prepare-native-libc.py VERBATIM)
  add_custom_target(cordial_native_libc DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libc-native-stat.a")
  target_sources(linker PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/lock.cpp")
  target_compile_definitions(cordial_loader_io PRIVATE CORDIAL_ORBIS=1)
  target_sources(cordial_loader_io PRIVATE stdio_write.c)
  target_sources(cordial_loader_io PRIVATE ../runtime/native_network.c ../runtime/native_resolver.c)
  target_link_libraries(cordial_loader_io PUBLIC SceNet)
  foreach(_call kqueue socket close fcntl connect bind listen shutdown getsockname getpeername getsockopt setsockopt accept send recv sendto recvfrom read write sendmsg recvmsg readv writev _read _readv poll getaddrinfo freeaddrinfo gethostbyname_r)
    target_link_options(cordial_loader_io INTERFACE "LINKER:--wrap=${_call}")
  endforeach()
  target_link_options(cordial_loader_io INTERFACE "LINKER:--wrap=lstat" "LINKER:--wrap=__stdio_write")
  target_link_libraries(linker PUBLIC cordial_loader_io)
  target_compile_definitions(linker PRIVATE CORDIAL_ORBIS=1)
  target_include_directories(linker PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_compile_options(linker PRIVATE "SHELL:-include '${CMAKE_CURRENT_SOURCE_DIR}/orbis_compat.h'")
endif()

add_executable(loader_probe probe.cpp)
find_program(CLANG clang REQUIRED)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/link-stubs/libcordial_probe.so"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/link-stubs"
  COMMAND "${CLANG}" --target=x86_64-linux-android23 -fuse-ld=lld -fPIC -shared -nostdlib
    -Wl,-soname,libcordial_probe.so "${CMAKE_CURRENT_SOURCE_DIR}/imports.c"
    -o "${CMAKE_CURRENT_BINARY_DIR}/link-stubs/libcordial_probe.so"
  DEPENDS imports.c VERBATIM)
foreach(packing relr android)
  if(packing STREQUAL "relr")
    set(guest_name libcordial_guest.so)
  else()
    set(guest_name libcordial_guest_android.so)
  endif()
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${guest_name}"
    COMMAND "${CLANG}" --target=x86_64-linux-android23 -fuse-ld=lld -fPIC
      -shared -nostdlib -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=${packing}
      -Wl,-soname,libcordial_guest.so "${CMAKE_CURRENT_SOURCE_DIR}/guest.c"
      "-L${CMAKE_CURRENT_BINARY_DIR}/link-stubs" -lcordial_probe -Wl,--no-undefined
      -o "${CMAKE_CURRENT_BINARY_DIR}/${guest_name}"
    DEPENDS guest.c "${CMAKE_CURRENT_BINARY_DIR}/link-stubs/libcordial_probe.so" VERBATIM)
  add_custom_target(cordial_guest_${packing} ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/${guest_name}")
  add_dependencies(loader_probe cordial_guest_${packing})
endforeach()
target_link_libraries(loader_probe PRIVATE linker)
target_compile_definitions(loader_probe PRIVATE _GNU_SOURCE)
if(CORDIAL_ORBIS)
  target_include_directories(loader_probe PRIVATE "${_overlay}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(loader_probe PRIVATE c++ c++abi m)
  orbis_executable(loader_probe)
else()
  find_package(Threads REQUIRED)
  target_link_libraries(loader_probe PRIVATE Threads::Threads)
  add_test(NAME loader_fixture COMMAND loader_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_guest.so")
  add_test(NAME loader_android_packed COMMAND loader_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_guest_android.so")
  set_tests_properties(loader_fixture loader_android_packed PROPERTIES TIMEOUT 20)
  add_executable(loader_io_test io_test.c)
  target_link_libraries(loader_io_test PRIVATE cordial_loader_io)
  add_test(NAME loader_file_mapping COMMAND loader_io_test)
endif()

# Standalone port capability gate; does not affect the desktop Cargo build.
target_compile_definitions(linker PRIVATE CORDIAL_REJECT_NATIVE_TLS=1)
add_library(cordial_emutls STATIC ../third_party/compiler-rt/emutls.c)
target_compile_definitions(cordial_emutls PRIVATE __emutls_get_address=cordial_emutls_get_address)
add_executable(tls_probe tls_probe.cpp)
target_compile_definitions(tls_probe PRIVATE _GNU_SOURCE)
target_link_libraries(tls_probe PRIVATE linker cordial_emutls)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/link-stubs/libcordial_tls_runtime.so"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/link-stubs"
  COMMAND "${CLANG}" --target=x86_64-linux-android23 -fuse-ld=lld -fPIC -shared -nostdlib
    -Wl,-soname,libcordial_tls_runtime.so "${CMAKE_CURRENT_SOURCE_DIR}/tls_imports.c"
    -o "${CMAKE_CURRENT_BINARY_DIR}/link-stubs/libcordial_tls_runtime.so"
  DEPENDS tls_imports.c VERBATIM)
foreach(mode emulated native)
  if(mode STREQUAL "emulated")
    set(tls_flag -femulated-tls "-L${CMAKE_CURRENT_BINARY_DIR}/link-stubs" -lcordial_tls_runtime -Wl,--no-undefined)
  else()
    set(tls_flag -fno-emulated-tls)
  endif()
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_tls_${mode}.so"
    COMMAND "${CLANG}" --target=x86_64-linux-android23 -fuse-ld=lld -fPIC
      -shared -nostdlib ${tls_flag} -Wl,-z,max-page-size=16384,--hash-style=both
      "${CMAKE_CURRENT_SOURCE_DIR}/tls_guest.c"
      -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_tls_${mode}.so"
    DEPENDS tls_guest.c "${CMAKE_CURRENT_BINARY_DIR}/link-stubs/libcordial_tls_runtime.so" VERBATIM)
  add_custom_target(tls_${mode} ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_tls_${mode}.so")
  add_dependencies(tls_probe tls_${mode})
endforeach()
if(CORDIAL_ORBIS)
  target_include_directories(tls_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(tls_probe PRIVATE c++ c++abi m)
  orbis_executable(tls_probe)
else()
  find_package(Threads REQUIRED)
  target_link_libraries(tls_probe PRIVATE Threads::Threads)
  add_test(NAME loader_tls COMMAND tls_probe
    "${CMAKE_CURRENT_BINARY_DIR}/libcordial_tls_emulated.so"
    "${CMAKE_CURRENT_BINARY_DIR}/libcordial_tls_native.so")
  set_tests_properties(loader_tls PROPERTIES TIMEOUT 20)
endif()

if(NOT CORDIAL_ORBIS)
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  execute_process(COMMAND "${Python3_EXECUTABLE}" -c "import elftools"
    RESULT_VARIABLE _elftools_result OUTPUT_QUIET ERROR_QUIET)
  if(_elftools_result EQUAL 0)
    add_test(NAME elf_preflight COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_CURRENT_SOURCE_DIR}/../inspect-test.py"
      "${CMAKE_CURRENT_BINARY_DIR}/libcordial_tls_emulated.so"
      "${CMAKE_CURRENT_BINARY_DIR}/libcordial_tls_native.so")
  else()
    message(STATUS "pyelftools unavailable: ELF preflight test omitted")
  endif()
endif()

set(CORDIAL_ANDROID_SYSROOT "/opt/android-ndk/toolchains/llvm/prebuilt/linux-x86_64/sysroot"
  CACHE PATH "Android NDK sysroot for real Bionic ABI fixtures")
if(NOT EXISTS "${CORDIAL_ANDROID_SYSROOT}/usr/include/pthread.h")
  message(FATAL_ERROR "Set CORDIAL_ANDROID_SYSROOT to an Android NDK sysroot")
endif()
set_source_files_properties(../third_party/dlmalloc/malloc.c PROPERTIES
  COMPILE_DEFINITIONS "ONLY_MSPACES=1;USE_LOCKS=0;HAVE_MORECORE=0;HAVE_MREMAP=0;NO_MALLOC_STATS=1")
if(CORDIAL_ORBIS)
  set_property(SOURCE ../third_party/dlmalloc/malloc.c APPEND PROPERTY COMPILE_DEFINITIONS "malloc_getpagesize=16384")
endif()
set(_gdtoa_dir "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/bionic/gdtoa")
set(_gdtoa_sources)
foreach(name strtorQ strtodg misc gethex hexnan sum gmisc smisc ulp hd_init)
  list(APPEND _gdtoa_sources "${_gdtoa_dir}/${name}.c")
endforeach()
add_library(cordial_binary128_parse STATIC ${_gdtoa_sources} ../runtime/binary128_parse.cpp)
target_compile_options(cordial_binary128_parse PRIVATE -fno-strict-aliasing -fno-fast-math)
add_library(cordial_powl_object OBJECT ../third_party/bionic/powl/e_powl.c)
target_compile_options(cordial_powl_object PRIVATE -mlong-double-128 -O2 -fno-builtin -fno-fast-math -fno-strict-aliasing)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
find_program(CORDIAL_OBJCOPY NAMES llvm-objcopy objcopy REQUIRED)
set(_powl_object "${CMAKE_CURRENT_BINARY_DIR}/cordial_powl.o")
add_custom_command(OUTPUT "${_powl_object}"
  COMMAND "${CORDIAL_OBJCOPY}" "--redefine-syms=${CMAKE_CURRENT_SOURCE_DIR}/../third_party/bionic/powl/rename-symbols.txt" $<TARGET_OBJECTS:cordial_powl_object> "${_powl_object}"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../tools/check-pow-object.py" "${_powl_object}" "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/bionic/powl/rename-symbols.txt"
  DEPENDS ../tools/check-pow-object.py cordial_powl_object $<TARGET_OBJECTS:cordial_powl_object> ../third_party/bionic/powl/rename-symbols.txt VERBATIM)
set_source_files_properties("${_powl_object}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
add_library(cordial_binary128_fma STATIC "${_powl_object}" ../third_party/softfloat/f128_add.c ../third_party/softfloat/f128_div.c ../third_party/softfloat/f128_eq.c ../third_party/softfloat/f128_lt_quiet.c ../third_party/softfloat/f128_mul.c ../third_party/softfloat/f128_mulAdd.c ../third_party/softfloat/f128_roundToInt.c ../third_party/softfloat/f128_sqrt.c ../third_party/softfloat/f128_sub.c ../third_party/softfloat/f128_to_i32_r_minMag.c ../third_party/softfloat/i32_to_f128.c ../third_party/softfloat/s_add256M.c ../third_party/softfloat/s_addMagsF128.c ../third_party/softfloat/s_approxRecipSqrt32_1.c ../third_party/softfloat/s_approxRecipSqrt_1Ks.c ../third_party/softfloat/s_mulAddF128.c ../third_party/softfloat/s_normRoundPackToF128.c ../third_party/softfloat/s_normSubnormalF128Sig.c ../third_party/softfloat/s_propagateNaNF128UI.c ../third_party/softfloat/s_roundPackToF128.c ../third_party/softfloat/s_shiftRightJam128.c ../third_party/softfloat/s_shiftRightJam128Extra.c ../third_party/softfloat/s_shiftRightJam256M.c ../third_party/softfloat/s_sub256M.c ../third_party/softfloat/s_subMagsF128.c ../third_party/softfloat/softfloat_raiseFlags.c ../third_party/softfloat/softfloat_state.c ../runtime/binary128_fma.cpp ../runtime/binary128_power.cpp)
target_include_directories(cordial_binary128_fma PRIVATE ../third_party/softfloat)
target_compile_definitions(cordial_binary128_fma PRIVATE SOFTFLOAT_FAST_INT64 INLINE_LEVEL=5 SOFTFLOAT_ROUND_ODD SOFTFLOAT_FAST_DIV32TO16 SOFTFLOAT_FAST_DIV64TO32)
target_compile_options(cordial_binary128_fma PRIVATE -O2 -fno-strict-aliasing -fno-fast-math)
if(NOT CORDIAL_ORBIS)
  foreach(_variant host orbis)
    add_executable(wake_pipe_${_variant}_test ../runtime/wake_pipe_test.cpp)
    target_compile_options(wake_pipe_${_variant}_test PRIVATE -UNDEBUG)
    target_link_options(wake_pipe_${_variant}_test PRIVATE
      "-Wl,--wrap=pipe,--wrap=fcntl,--wrap=close")
    if(_variant STREQUAL "orbis")
      target_compile_definitions(wake_pipe_${_variant}_test PRIVATE CORDIAL_ORBIS=1)
    endif()
    add_test(NAME wake_pipe_${_variant} COMMAND wake_pipe_${_variant}_test)
  endforeach()
endif()
add_library(cordial_guest_mutex STATIC ../runtime/unicode.cpp ../runtime/utf8.cpp ../third_party/bionic/utf8/wchar.cpp ../third_party/bionic/utf8/mbrtoc32.cpp ../third_party/bionic/utf8/c32rtomb.cpp ../runtime/heap.cpp ../third_party/dlmalloc/malloc.c ../runtime/mutex.cpp ../runtime/thread.cpp ../runtime/rwlock.cpp ../runtime/providers.cpp ../runtime/locale.cpp ../runtime/hostname.cpp ../runtime/uname.cpp ../runtime/properties.cpp ../runtime/numbers.cpp ../runtime/ctype.cpp ../runtime/clocks.cpp ../runtime/scheduler.cpp ../runtime/semaphores.cpp ../runtime/resolver.cpp ../runtime/addrinfo.cpp ../runtime/sockets.cpp ../runtime/messages.cpp ../runtime/ioctl.cpp ../runtime/poll.cpp ../runtime/wide_memory.cpp ../runtime/process_control.cpp ../runtime/futex.cpp ../runtime/random.cpp ../runtime/error_strings.cpp ../runtime/errno.cpp ../runtime/getopt.c ../runtime/calendar.cpp ../runtime/stack.cpp ../runtime/descriptors.cpp ../runtime/directories.cpp ../runtime/auxiliary.cpp ../runtime/paths.cpp ../runtime/stat.cpp ../runtime/mapping.cpp ../runtime/finalizers.cpp ../runtime/math.cpp ../runtime/fortify.cpp)
target_link_libraries(cordial_guest_mutex PUBLIC cordial_binary128_parse cordial_binary128_fma)
# Optimised locale wcsxfrm_l was folded to SDK wcslen, whose implementation
# uses 16-bit units despite the headers declaring 32-bit wchar_t. Keep both
# Android wide-code-unit implementations independent of SDK builtin lowering.
set_source_files_properties(../runtime/wide_memory.cpp ../runtime/locale.cpp PROPERTIES COMPILE_OPTIONS "-fno-builtin")
# The math bridge changes MXCSR around each native operation. Without strict
# FP semantics O2 moved ldexp after the restoring destructor, reviving DAZ/FTZ.
set_source_files_properties(../runtime/math.cpp PROPERTIES COMPILE_OPTIONS "-ffp-model=strict;-fno-builtin")
target_compile_definitions(cordial_guest_mutex PRIVATE _GNU_SOURCE)
target_link_libraries(cordial_guest_mutex PUBLIC cordial_loader_io)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_guest_mutex PRIVATE CORDIAL_ORBIS=1)
  target_link_libraries(cordial_guest_mutex PUBLIC SceRandom)
endif()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/link-stubs/libcordial_mutex.so"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/link-stubs"
  COMMAND "${CLANG}" --target=x86_64-linux-android23 -fuse-ld=lld -fPIC -shared -nostdlib
    -Wl,-soname,libcordial_mutex.so "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/mutex_imports.c"
    -o "${CMAKE_CURRENT_BINARY_DIR}/link-stubs/libcordial_mutex.so"
  DEPENDS ../runtime/mutex_imports.c VERBATIM)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_mutex_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 -D_GNU_SOURCE "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/mutex_guest.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/math_guest.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/math_trig_guest.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/math_power_guest.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/getopt_guest.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/calendar_guest.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/environment_guest.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/locale_guest.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/hostname_guest.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/uname_guest.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/memory_guest.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/fortify_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libm.so"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    "-L${CMAKE_CURRENT_BINARY_DIR}/link-stubs" -lcordial_mutex -Wl,--no-undefined
    -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_mutex_guest.so"
  DEPENDS ../runtime/uname_guest.c ../runtime/hostname_guest.c ../runtime/locale_guest.c ../runtime/environment_guest.c ../runtime/calendar_guest.c ../runtime/getopt_guest.c ../runtime/mutex_guest.c ../runtime/math_guest.c ../runtime/math_trig_guest.c ../runtime/math_power_guest.c ../runtime/memory_guest.c ../runtime/fortify_guest.c "${CMAKE_CURRENT_BINARY_DIR}/link-stubs/libcordial_mutex.so" VERBATIM)
add_custom_target(mutex_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_mutex_guest.so")
add_executable(mutex_probe ../runtime/mutex_probe.cpp)
target_link_options(mutex_probe PRIVATE "-Wl,--wrap=malloc")
add_dependencies(mutex_probe mutex_guest)
target_compile_definitions(mutex_probe PRIVATE _GNU_SOURCE)
target_link_libraries(mutex_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(mutex_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(mutex_probe PRIVATE c++ c++abi m)
  orbis_executable(mutex_probe)
else()
  target_link_libraries(mutex_probe PRIVATE Threads::Threads m)
  add_test(NAME bionic_mutex COMMAND mutex_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_mutex_guest.so")
  set_tests_properties(bionic_mutex PROPERTIES TIMEOUT 20)
  add_test(NAME bionic_fortify_bounds COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/fortify-test.py"
    "$<TARGET_FILE:mutex_probe>" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_mutex_guest.so")
  set_tests_properties(bionic_fortify_bounds PROPERTIES TIMEOUT 30)
endif()

# Optional real-client diagnostic. No proprietary input is built or staged by default.
add_executable(client_probe client_probe.cpp)
target_compile_definitions(client_probe PRIVATE _GNU_SOURCE)
target_link_libraries(client_probe PRIVATE linker cordial_guest_mutex jnivm cordial_framework cordial_webrtc_audio cordial_fmod_audio)
if(CORDIAL_ORBIS)
  if(CORDIAL_NETWORK_PROBE)
    target_sources(client_probe PRIVATE ../network_compare_probe.c ../network_guest_probe.cpp)
    target_compile_definitions(client_probe PRIVATE CORDIAL_NETWORK_PROBE)
    target_link_libraries(client_probe PRIVATE SceHttp SceSsl)
    set_source_files_properties(../network_compare_probe.c PROPERTIES COMPILE_DEFINITIONS CORDIAL_NETWORK_EMBEDDED)
  endif()
  target_sources(client_probe PRIVATE ../package/weekend/menu.cpp ../runtime/native_heap.c ../runtime/native_allocation_profile.c ../runtime/native_heap_guard.c ../runtime/memory_read_probe.c ../runtime/raw_syscall_probe.cpp)
  target_link_options(client_probe PRIVATE "-Wl,--wrap=malloc,--wrap=_Znwm,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=malloc_usable_size,--wrap=memalign,--wrap=__memalign,--wrap=posix_memalign,--wrap=aligned_alloc")
  target_sources(client_probe PRIVATE ../runtime/native_large_heap.c)
  target_link_options(client_probe PRIVATE "-Wl,--wrap=__mmap,--wrap=__munmap,--wrap=__mremap")
  target_link_libraries(client_probe PRIVATE ZLIB::ZLIB SceSaveData SceAudioOut ScePad SceUserService SceImeDialog SceSysmodule)
  target_include_directories(client_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(client_probe PRIVATE c++ c++abi m)
  orbis_executable(client_probe)
else()
  target_link_libraries(client_probe PRIVATE Threads::Threads m)
  add_executable(jni_call_trace_test ../runtime/jni_call_trace_test.cpp)
  target_include_directories(jni_call_trace_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../../third_party/libjnivm/include")
  target_link_libraries(jni_call_trace_test PRIVATE Threads::Threads)
  target_compile_options(jni_call_trace_test PRIVATE -UNDEBUG)
  add_test(NAME jni_call_trace COMMAND jni_call_trace_test)
endif()

find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_library(cordial_format STATIC ../runtime/format.cpp ../runtime/scan.cpp)
target_compile_definitions(cordial_format PRIVATE _GNU_SOURCE)
target_link_libraries(cordial_format PRIVATE cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_format PRIVATE CORDIAL_ORBIS=1)
endif()
add_library(cordial_android STATIC ../runtime/android.cpp ../runtime/looper.cpp ../runtime/surface.cpp)
target_compile_definitions(cordial_android PRIVATE _GNU_SOURCE)
target_include_directories(cordial_android PRIVATE "${_overlay}/core/libziparchive/include" "${_overlay}/core/base/include")
target_link_libraries(cordial_android PRIVATE ZLIB::ZLIB cordial_guest_mutex cordial_window jnivm)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_android PRIVATE CORDIAL_ORBIS=1)
  target_include_directories(cordial_android PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
endif()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cordial-assets.apk"
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/android-fixture.py"
    "${CMAKE_CURRENT_BINARY_DIR}/cordial-assets.apk"
  DEPENDS ../runtime/android-fixture.py VERBATIM)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/link-stubs/libcordial_android_probe.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 -fuse-ld=lld -fPIC -shared -nostdlib
    -Wl,-soname,libcordial_android_probe.so "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/android_imports.c"
    -o "${CMAKE_CURRENT_BINARY_DIR}/link-stubs/libcordial_android_probe.so"
  DEPENDS ../runtime/android_imports.c VERBATIM)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_android_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 -D_GNU_SOURCE "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/android_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libandroid.so"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    "-L${CMAKE_CURRENT_BINARY_DIR}/link-stubs" -lcordial_android_probe -Wl,--no-undefined
    -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_android_guest.so"
  DEPENDS ../runtime/android_guest.c "${CMAKE_CURRENT_BINARY_DIR}/link-stubs/libcordial_android_probe.so" VERBATIM)
add_custom_target(android_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_android_guest.so"
  "${CMAKE_CURRENT_BINARY_DIR}/cordial-assets.apk")
add_executable(android_probe ../runtime/android_probe.cpp)
add_dependencies(android_probe android_guest)
target_compile_definitions(android_probe PRIVATE _GNU_SOURCE)
target_link_libraries(android_probe PRIVATE cordial_android linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(android_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(android_probe PRIVATE c++ c++abi m)
  orbis_executable(android_probe)
else()
  target_link_libraries(android_probe PRIVATE Threads::Threads m)
  add_test(NAME android_assets_config COMMAND android_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_android_guest.so"
    "${CMAKE_CURRENT_BINARY_DIR}/cordial-assets.apk")
  set_tests_properties(android_assets_config PROPERTIES TIMEOUT 20)
endif()

target_link_libraries(client_probe PRIVATE cordial_android linker)

add_library(cordial_log STATIC ../runtime/log.cpp)
target_link_libraries(cordial_log PRIVATE cordial_format)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_log_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/log_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/liblog.so"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_log_guest.so"
  DEPENDS ../runtime/log_guest.c VERBATIM)
add_custom_target(log_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_log_guest.so")
add_executable(log_probe ../runtime/log_probe.cpp)
target_compile_definitions(log_probe PRIVATE _GNU_SOURCE)
add_dependencies(log_probe log_guest)
target_link_libraries(log_probe PRIVATE cordial_log linker)
if(CORDIAL_ORBIS)
  target_include_directories(log_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(log_probe PRIVATE c++ c++abi m)
  orbis_executable(log_probe)
else()
  target_link_libraries(log_probe PRIVATE Threads::Threads m)
  add_test(NAME android_log COMMAND log_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_log_guest.so"
    "${CMAKE_CURRENT_BINARY_DIR}/android-log-output.txt")
  set_tests_properties(android_log PROPERTIES TIMEOUT 20)
  add_test(NAME android_log_assert COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/log-test.py"
    "$<TARGET_FILE:log_probe>" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_log_guest.so")
  set_tests_properties(android_log_assert PROPERTIES TIMEOUT 30)
endif()

target_link_libraries(client_probe PRIVATE cordial_log)

add_library(cordial_dl STATIC ../runtime/dl.cpp)
target_link_libraries(client_probe PRIVATE cordial_dl)
target_compile_definitions(cordial_dl PRIVATE _GNU_SOURCE)
target_link_libraries(cordial_dl PRIVATE linker)
if(CORDIAL_ORBIS)
  target_include_directories(cordial_dl PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
endif()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_dl_next.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 -fuse-ld=lld -fPIC -shared -nostdlib
    -Wl,-soname,libcordial_dl_next.so,-z,max-page-size=16384,--hash-style=both
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/dl_next_guest.c"
    -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_dl_next.so"
  DEPENDS ../runtime/dl_next_guest.c VERBATIM)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_dl_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/dl_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libdl.so"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    "${CMAKE_CURRENT_BINARY_DIR}/libcordial_dl_next.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_dl_guest.so"
  DEPENDS ../runtime/dl_guest.c "${CMAKE_CURRENT_BINARY_DIR}/libcordial_dl_next.so" VERBATIM)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_dl_decoy.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 -fuse-ld=lld -fPIC -shared -nostdlib
    -Wl,-soname,libcordial_dl_decoy.so,-z,max-page-size=16384,--hash-style=both
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/dl_decoy_guest.c"
    -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_dl_decoy.so"
  DEPENDS ../runtime/dl_decoy_guest.c VERBATIM)
add_custom_target(dl_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_dl_guest.so"
  "${CMAKE_CURRENT_BINARY_DIR}/libcordial_dl_decoy.so")
add_executable(dl_probe ../runtime/dl_probe.cpp)
add_dependencies(dl_probe dl_guest)
target_compile_definitions(dl_probe PRIVATE _GNU_SOURCE)
target_link_libraries(dl_probe PRIVATE cordial_dl linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(dl_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(dl_probe PRIVATE c++ c++abi m)
  orbis_executable(dl_probe)
else()
  target_link_libraries(dl_probe PRIVATE Threads::Threads m)
  add_test(NAME android_dl COMMAND dl_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_dl_guest.so"
    "${CMAKE_CURRENT_BINARY_DIR}/libcordial_dl_next.so" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_dl_decoy.so")
  set_tests_properties(android_dl PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_asset_audit.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -O2 -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/asset_audit_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libandroid.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_asset_audit.so"
  DEPENDS ../runtime/asset_audit_guest.c VERBATIM)
add_custom_target(asset_audit_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_asset_audit.so")
add_executable(asset_audit ../runtime/asset_audit.cpp)
add_dependencies(asset_audit asset_audit_guest)
target_compile_definitions(asset_audit PRIVATE _GNU_SOURCE)
target_link_libraries(asset_audit PRIVATE cordial_android linker)
if(CORDIAL_ORBIS)
  target_include_directories(asset_audit PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(asset_audit PRIVATE c++ c++abi m)
  orbis_executable(asset_audit)
else()
  target_link_libraries(asset_audit PRIVATE Threads::Threads m)
endif()

if(NOT CORDIAL_ORBIS)
  add_test(NAME android_asset_audit COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/asset-audit-test.py"
    "$<TARGET_FILE:asset_audit>" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_asset_audit.so")
  set_tests_properties(android_asset_audit PROPERTIES TIMEOUT 30)
endif()

add_library(cordial_media STATIC ../runtime/media.cpp)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_media_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/media_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libmediandk.so"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_media_guest.so"
  DEPENDS ../runtime/media_guest.c VERBATIM)
add_custom_target(media_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_media_guest.so")
add_executable(media_probe ../runtime/media_probe.cpp)
add_dependencies(media_probe media_guest)
target_compile_definitions(media_probe PRIVATE _GNU_SOURCE)
target_link_libraries(media_probe PRIVATE cordial_media linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(media_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(media_probe PRIVATE c++ c++abi m)
  orbis_executable(media_probe)
else()
  target_link_libraries(media_probe PRIVATE Threads::Threads m)
  add_test(NAME android_media_format COMMAND media_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_media_guest.so")
  set_tests_properties(android_media_format PROPERTIES TIMEOUT 20)
endif()

target_link_libraries(client_probe PRIVATE cordial_media)

# Opaque stdio handles are tested separately before joining the client libc table.
add_library(cordial_stdio STATIC ../runtime/stdio.cpp)
target_link_libraries(cordial_stdio PRIVATE cordial_format)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_stdio PRIVATE CORDIAL_ORBIS=1)
endif()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_stdio_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/stdio_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_stdio_guest.so"
  DEPENDS ../runtime/stdio_guest.c VERBATIM)
add_custom_target(stdio_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_stdio_guest.so")
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_stdio_legacy_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android21 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/stdio_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/21/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_stdio_legacy_guest.so"
  DEPENDS ../runtime/stdio_guest.c VERBATIM)
add_custom_target(stdio_legacy_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_stdio_legacy_guest.so")
add_executable(stdio_probe ../runtime/stdio_probe.cpp)
add_dependencies(stdio_probe stdio_guest stdio_legacy_guest)
target_compile_definitions(stdio_probe PRIVATE _GNU_SOURCE)
target_link_libraries(stdio_probe PRIVATE cordial_stdio linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(stdio_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(stdio_probe PRIVATE c++ c++abi m)
  orbis_executable(stdio_probe)
else()
  target_link_libraries(stdio_probe PRIVATE Threads::Threads m)
  add_test(NAME android_stdio COMMAND stdio_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_stdio_guest.so" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_stdio_legacy_guest.so")
  set_tests_properties(android_stdio PROPERTIES TIMEOUT 20)
endif()

target_link_libraries(client_probe PRIVATE cordial_stdio)

add_executable(signal_probe ../runtime/signal_probe.cpp)
if(CORDIAL_ORBIS)
  target_link_libraries(signal_probe PRIVATE c++ c++abi m)
  orbis_executable(signal_probe)
else()
  target_link_libraries(signal_probe PRIVATE Threads::Threads)
  add_test(NAME native_signal_mask COMMAND signal_probe)
endif()

add_executable(signal_action_probe ../runtime/signal_action_probe.cpp)
if(CORDIAL_ORBIS)
  target_link_libraries(signal_action_probe PRIVATE c++ c++abi m)
  orbis_executable(signal_action_probe)
else()
  target_link_libraries(signal_action_probe PRIVATE Threads::Threads)
  add_test(NAME native_signal_action COMMAND signal_action_probe)
  set_tests_properties(native_signal_action PROPERTIES TIMEOUT 10)
endif()

add_executable(signal_fault_probe ../runtime/signal_fault_probe.cpp)
if(CORDIAL_ORBIS)
  target_link_libraries(signal_fault_probe PRIVATE c++ c++abi m)
  orbis_executable(signal_fault_probe)
else()
  target_link_libraries(signal_fault_probe PRIVATE Threads::Threads)
  add_test(NAME native_signal_fault COMMAND signal_fault_probe)
  set_tests_properties(native_signal_fault PROPERTIES TIMEOUT 10)
endif()

# Assembly owns the returns-twice boundary; no C++ setjmp wrapper frame survives.
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/cordial_jump.o"
  COMMAND "${CLANG}" -c -fPIC "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/jump.S"
    -o "${CMAKE_CURRENT_BINARY_DIR}/cordial_jump.o"
  DEPENDS ../runtime/jump.S VERBATIM)
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/cordial_jump.o" PROPERTIES GENERATED TRUE EXTERNAL_OBJECT TRUE)
add_library(cordial_jump STATIC ../runtime/jump.cpp "${CMAKE_CURRENT_BINARY_DIR}/cordial_jump.o")
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_jump PRIVATE CORDIAL_ORBIS=1)
endif()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_jump_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/jump_guest.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/jump_register_guest.S"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_jump_guest.so"
  DEPENDS ../runtime/jump_guest.c ../runtime/jump_register_guest.S VERBATIM)
add_custom_target(jump_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_jump_guest.so")
add_executable(jump_probe ../runtime/jump_probe.cpp)
target_compile_definitions(jump_probe PRIVATE _GNU_SOURCE)
add_dependencies(jump_probe jump_guest)
target_link_libraries(jump_probe PRIVATE cordial_jump linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(jump_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(jump_probe PRIVATE c++ c++abi m)
  orbis_executable(jump_probe)
else()
  target_link_libraries(jump_probe PRIVATE Threads::Threads m)
  add_test(NAME android_nonlocal_jumps COMMAND jump_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_jump_guest.so")
  set_tests_properties(android_nonlocal_jumps PROPERTIES TIMEOUT 20)
endif()

target_link_libraries(client_probe PRIVATE cordial_jump)

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_stack_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -O2 -fstack-protector-all -mstack-protector-guard=global
    -shared -nostdlib -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/stack_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_stack_guest.so"
  DEPENDS ../runtime/stack_guest.c VERBATIM)
add_custom_target(stack_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_stack_guest.so")
add_executable(stack_probe ../runtime/stack_probe.cpp)
target_compile_definitions(stack_probe PRIVATE _GNU_SOURCE)
add_dependencies(stack_probe stack_guest)
target_link_libraries(stack_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(stack_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_compile_definitions(stack_probe PRIVATE CORDIAL_ORBIS=1)
  target_link_libraries(stack_probe PRIVATE c++ c++abi m)
  orbis_executable(stack_probe)
else()
  target_link_libraries(stack_probe PRIVATE Threads::Threads m)
  add_test(NAME android_stack_guard COMMAND stack_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_stack_guest.so")
  add_test(NAME android_stack_corruption COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/stack-test.py"
    "$<TARGET_FILE:stack_probe>" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_stack_guest.so")
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_descriptors_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 -D_GNU_SOURCE "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/descriptors_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_descriptors_guest.so"
  DEPENDS ../runtime/descriptors_guest.c VERBATIM)
add_custom_target(descriptors_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_descriptors_guest.so")
add_executable(descriptors_probe ../runtime/descriptors_probe.cpp)
target_link_options(descriptors_probe PRIVATE -Wl,--wrap=sysconf)
target_compile_definitions(descriptors_probe PRIVATE _GNU_SOURCE)
add_dependencies(descriptors_probe descriptors_guest)
target_link_libraries(descriptors_probe PRIVATE linker cordial_guest_mutex cordial_stdio)
target_link_options(descriptors_probe PRIVATE "-Wl,--wrap=writev" "-Wl,--wrap=pipe")
if(CORDIAL_ORBIS)
  target_include_directories(descriptors_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_compile_definitions(descriptors_probe PRIVATE CORDIAL_ORBIS=1)
  target_link_libraries(descriptors_probe PRIVATE c++ c++abi m)
  orbis_executable(descriptors_probe)
else()
  target_link_libraries(descriptors_probe PRIVATE Threads::Threads m)
  add_test(NAME android_descriptors COMMAND descriptors_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_descriptors_guest.so")
  add_test(NAME android_descriptors_readonly COMMAND descriptors_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_descriptors_guest.so" --readonly)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_directories_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 -D_GNU_SOURCE "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/directories_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_directories_guest.so"
  DEPENDS ../runtime/directories_guest.c VERBATIM)
add_custom_target(directories_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_directories_guest.so")
add_executable(directories_probe ../runtime/directories_probe.cpp)
target_compile_definitions(directories_probe PRIVATE _GNU_SOURCE)
add_dependencies(directories_probe directories_guest)
target_link_libraries(directories_probe PRIVATE linker cordial_guest_mutex cordial_stdio)
if(CORDIAL_ORBIS)
  target_include_directories(directories_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_compile_definitions(directories_probe PRIVATE CORDIAL_ORBIS=1)
  target_link_libraries(directories_probe PRIVATE c++ c++abi m)
  orbis_executable(directories_probe)
else()
  target_link_libraries(directories_probe PRIVATE Threads::Threads m)
  target_link_options(directories_probe PRIVATE -Wl,--wrap=syscall)
  add_test(NAME android_directories COMMAND directories_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_directories_guest.so")
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_messages_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 -D_GNU_SOURCE "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/messages_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_messages_guest.so"
  DEPENDS ../runtime/messages_guest.c VERBATIM)
add_custom_target(messages_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_messages_guest.so")
add_executable(messages_probe ../runtime/messages_probe.cpp)
target_compile_definitions(messages_probe PRIVATE _GNU_SOURCE)
add_dependencies(messages_probe messages_guest)
target_link_libraries(messages_probe PRIVATE linker cordial_guest_mutex cordial_stdio)
if(CORDIAL_ORBIS)
  target_include_directories(messages_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_compile_definitions(messages_probe PRIVATE CORDIAL_ORBIS=1)
  target_link_libraries(messages_probe PRIVATE c++ c++abi m)
  orbis_executable(messages_probe)
else()
  target_link_libraries(messages_probe PRIVATE Threads::Threads m)
  target_link_options(messages_probe PRIVATE "-Wl,--wrap=write")
  add_test(NAME android_messages COMMAND messages_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_messages_guest.so")
  set_tests_properties(android_messages PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_auxiliary_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 -D_GNU_SOURCE "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/auxiliary_guest.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/properties_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_auxiliary_guest.so"
  DEPENDS ../runtime/auxiliary_guest.c ../runtime/properties_guest.c VERBATIM)
add_custom_target(auxiliary_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_auxiliary_guest.so")
add_executable(auxiliary_probe ../runtime/auxiliary_probe.cpp)
target_compile_definitions(auxiliary_probe PRIVATE _GNU_SOURCE)
add_dependencies(auxiliary_probe auxiliary_guest)
target_link_libraries(auxiliary_probe PRIVATE linker cordial_guest_mutex cordial_stdio)
if(CORDIAL_ORBIS)
  target_include_directories(auxiliary_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_compile_definitions(auxiliary_probe PRIVATE CORDIAL_ORBIS=1)
  target_link_libraries(auxiliary_probe PRIVATE c++ c++abi m)
  orbis_executable(auxiliary_probe)
else()
  target_link_libraries(auxiliary_probe PRIVATE Threads::Threads m)
  add_test(NAME android_auxiliary COMMAND auxiliary_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_auxiliary_guest.so")
  add_test(NAME android_auxiliary_entropy COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/auxiliary-test.py"
    "$<TARGET_FILE:auxiliary_probe>" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_auxiliary_guest.so")
endif()

foreach(_variant IN ITEMS a b)
  if(_variant STREQUAL "a")
    set(_base 10)
  else()
    set(_base 20)
  endif()
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_finalizers_${_variant}.so"
    COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
      -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -fno-exceptions -fno-rtti
      -shared -nostdlib -DBASE=${_base}
      -Wl,--gc-sections,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
      "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/crtbegin_so.o"
      "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/finalizers_guest.cpp"
      "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
      "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/crtend_so.o"
      -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_finalizers_${_variant}.so"
    DEPENDS ../runtime/finalizers_guest.cpp VERBATIM)
endforeach()
add_custom_target(finalizers_guest ALL DEPENDS
  "${CMAKE_CURRENT_BINARY_DIR}/libcordial_finalizers_a.so" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_finalizers_b.so")
add_executable(finalizers_probe ../runtime/finalizers_probe.cpp)
target_compile_definitions(finalizers_probe PRIVATE _GNU_SOURCE)
add_dependencies(finalizers_probe finalizers_guest)
target_link_libraries(finalizers_probe PRIVATE linker cordial_guest_mutex)
target_link_options(finalizers_probe PRIVATE "-Wl,--wrap=malloc")
if(CORDIAL_ORBIS)
  target_include_directories(finalizers_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_compile_definitions(finalizers_probe PRIVATE CORDIAL_ORBIS=1)
  target_link_libraries(finalizers_probe PRIVATE c++ c++abi m)
  orbis_executable(finalizers_probe)
else()
  target_link_libraries(finalizers_probe PRIVATE Threads::Threads m)
  add_test(NAME android_cpp_finalizers COMMAND finalizers_probe
    "${CMAKE_CURRENT_BINARY_DIR}/libcordial_finalizers_a.so" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_finalizers_b.so")
  set_tests_properties(android_cpp_finalizers PROPERTIES TIMEOUT 20)
  add_test(NAME android_abort COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/abort-test.py" "$<TARGET_FILE:finalizers_probe>"
    "${CMAKE_CURRENT_BINARY_DIR}/libcordial_finalizers_a.so" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_finalizers_b.so")
  set_tests_properties(android_abort PROPERTIES TIMEOUT 20)
  add_test(NAME android_immediate_exit COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/exit-test.py" "$<TARGET_FILE:finalizers_probe>"
    "${CMAKE_CURRENT_BINARY_DIR}/libcordial_finalizers_a.so" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_finalizers_b.so")
  set_tests_properties(android_immediate_exit PROPERTIES TIMEOUT 20)
endif()

# Establish real native readiness and wake primitives before Android ALooper.
add_executable(looper_backend_probe ../runtime/looper_backend_probe.cpp)
target_compile_definitions(looper_backend_probe PRIVATE _GNU_SOURCE)
if(CORDIAL_ORBIS)
  target_link_libraries(looper_backend_probe PRIVATE c++ c++abi m)
  orbis_executable(looper_backend_probe)
else()
  target_link_libraries(looper_backend_probe PRIVATE Threads::Threads)
  add_test(NAME native_looper_backend COMMAND looper_backend_probe)
  set_tests_properties(native_looper_backend PROPERTIES TIMEOUT 10)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_looper_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/looper_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libandroid.so"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_looper_guest.so"
  DEPENDS ../runtime/looper_guest.c VERBATIM)
add_custom_target(looper_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_looper_guest.so")
add_executable(looper_probe ../runtime/looper_probe.cpp)
target_compile_definitions(looper_probe PRIVATE _GNU_SOURCE)
add_dependencies(looper_probe looper_guest)
target_link_libraries(looper_probe PRIVATE cordial_android linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(looper_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(looper_probe PRIVATE c++ c++abi m)
  orbis_executable(looper_probe)
else()
  target_link_libraries(looper_probe PRIVATE Threads::Threads m)
  add_test(NAME android_looper COMMAND looper_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_looper_guest.so")
  set_tests_properties(android_looper PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_window_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -fno-exceptions -fno-rtti -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/window_guest.cpp"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libandroid.so"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_window_guest.so"
  DEPENDS ../runtime/window_guest.cpp VERBATIM)
add_custom_target(window_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_window_guest.so")
add_executable(window_probe ../runtime/window_probe.cpp)
target_compile_definitions(window_probe PRIVATE _GNU_SOURCE)
add_dependencies(window_probe window_guest)
target_link_libraries(window_probe PRIVATE cordial_android cordial_window jnivm linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(window_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(window_probe PRIVATE c++ c++abi m)
  orbis_executable(window_probe)
else()
  target_link_libraries(window_probe PRIVATE Threads::Threads m)
  add_test(NAME android_native_window COMMAND window_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_window_guest.so")
  set_tests_properties(android_native_window PROPERTIES TIMEOUT 20)
endif()

foreach(_format_api IN ITEMS 21 26)
  if(_format_api EQUAL 21)
    set(_format_name libcordial_format_legacy_guest.so)
  else()
    set(_format_name libcordial_format_guest.so)
  endif()
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${_format_name}"
    COMMAND "${CLANG}" --target=x86_64-linux-android${_format_api} "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
      -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
      -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
      "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/format_guest.c"
      "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/${_format_api}/libc.so"
      -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/${_format_name}"
    DEPENDS ../runtime/format_guest.c VERBATIM)
endforeach()
add_custom_target(format_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_format_guest.so" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_format_legacy_guest.so")
add_executable(format_probe ../runtime/format_probe.cpp)
target_compile_definitions(format_probe PRIVATE _GNU_SOURCE)
add_dependencies(format_probe format_guest)
target_link_libraries(format_probe PRIVATE cordial_stdio linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(format_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(format_probe PRIVATE c++ c++abi m)
  orbis_executable(format_probe)
else()
  target_link_libraries(format_probe PRIVATE Threads::Threads m)
  add_test(NAME android_formatted_output COMMAND format_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_format_guest.so" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_format_legacy_guest.so")
  add_test(NAME android_format_fatal COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/format-test.py" "$<TARGET_FILE:format_probe>" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_format_guest.so" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_format_legacy_guest.so")
  set_tests_properties(android_formatted_output android_format_fatal PROPERTIES TIMEOUT 20)
endif()

foreach(_scan_api IN ITEMS 21 26)
  if(_scan_api EQUAL 21)
    set(_scan_name libcordial_scan_legacy_guest.so)
  else()
    set(_scan_name libcordial_scan_guest.so)
  endif()
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${_scan_name}"
    COMMAND "${CLANG}" --target=x86_64-linux-android${_scan_api} "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
      -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
      -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
      "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/scan_guest.c"
      "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/${_scan_api}/libc.so"
      -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/${_scan_name}"
    DEPENDS ../runtime/scan_guest.c VERBATIM)
endforeach()
add_custom_target(scan_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_scan_guest.so" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_scan_legacy_guest.so")
add_executable(scan_probe ../runtime/scan_probe.cpp)
target_compile_definitions(scan_probe PRIVATE _GNU_SOURCE)
add_dependencies(scan_probe scan_guest)
target_link_libraries(scan_probe PRIVATE cordial_stdio linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(scan_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(scan_probe PRIVATE c++ c++abi m)
  orbis_executable(scan_probe)
else()
  target_link_libraries(scan_probe PRIVATE Threads::Threads m)
  add_test(NAME android_scanned_input COMMAND scan_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_scan_guest.so" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_scan_legacy_guest.so")
  set_tests_properties(android_scanned_input PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_numbers_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/numbers_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libm.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_numbers_guest.so"
  DEPENDS ../runtime/numbers_guest.c ../runtime/quad_parse_vectors.inc ../runtime/quad_fma_vectors.inc ../runtime/quad_pow_vectors.inc VERBATIM)
add_custom_target(numbers_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_numbers_guest.so")
add_executable(numbers_probe ../runtime/numbers_probe.cpp)
target_link_options(numbers_probe PRIVATE -Wl,--wrap=malloc)
target_compile_definitions(numbers_probe PRIVATE _GNU_SOURCE)
add_dependencies(numbers_probe numbers_guest)
target_link_libraries(numbers_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(numbers_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(numbers_probe PRIVATE c++ c++abi m)
  orbis_executable(numbers_probe)
else()
  target_link_libraries(numbers_probe PRIVATE Threads::Threads m)
  add_test(NAME android_numeric_conversion COMMAND numbers_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_numbers_guest.so")
  set_tests_properties(android_numeric_conversion PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_clocks_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/clocks_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_clocks_guest.so"
  DEPENDS ../runtime/clocks_guest.c VERBATIM)
add_custom_target(clocks_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_clocks_guest.so")
add_executable(clocks_probe ../runtime/clocks_probe.cpp)
target_compile_definitions(clocks_probe PRIVATE _GNU_SOURCE)
add_dependencies(clocks_probe clocks_guest)
target_link_libraries(clocks_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(clocks_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(clocks_probe PRIVATE c++ c++abi m)
  orbis_executable(clocks_probe)
else()
  target_link_libraries(clocks_probe PRIVATE Threads::Threads m)
  add_test(NAME android_clocks COMMAND clocks_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_clocks_guest.so")
  set_tests_properties(android_clocks PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_error_strings_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/error_strings_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_error_strings_guest.so"
  DEPENDS ../runtime/error_strings_guest.c VERBATIM)
add_custom_target(error_strings_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_error_strings_guest.so")
add_executable(error_strings_probe ../runtime/error_strings_probe.cpp)
target_compile_definitions(error_strings_probe PRIVATE _GNU_SOURCE)
add_dependencies(error_strings_probe error_strings_guest)
target_link_libraries(error_strings_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(error_strings_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(error_strings_probe PRIVATE c++ c++abi m)
  orbis_executable(error_strings_probe)
else()
  target_link_libraries(error_strings_probe PRIVATE Threads::Threads m)
  add_test(NAME android_error_strings COMMAND error_strings_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_error_strings_guest.so")
  add_test(NAME android_error_table COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/generate-error-strings.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/bionic/bionic_errdefs.h" "${CLANG}" "${CORDIAL_ANDROID_SYSROOT}"
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/bionic/error_strings.inc" --check)
  set_tests_properties(android_error_strings android_error_table PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_detach_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/detach_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_detach_guest.so"
  DEPENDS ../runtime/detach_guest.c VERBATIM)
add_custom_target(detach_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_detach_guest.so")
add_executable(detach_probe ../runtime/detach_probe.cpp)
target_compile_definitions(detach_probe PRIVATE _GNU_SOURCE)
add_dependencies(detach_probe detach_guest)
target_link_libraries(detach_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(detach_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(detach_probe PRIVATE c++ c++abi m)
  orbis_executable(detach_probe)
else()
  target_link_libraries(detach_probe PRIVATE Threads::Threads m)
  add_test(NAME android_detach COMMAND detach_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_detach_guest.so")
  set_tests_properties(android_detach PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_scheduler_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/scheduler_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_scheduler_guest.so"
  DEPENDS ../runtime/scheduler_guest.c VERBATIM)
add_custom_target(scheduler_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_scheduler_guest.so")
add_executable(scheduler_probe ../runtime/scheduler_probe.cpp)
target_compile_definitions(scheduler_probe PRIVATE _GNU_SOURCE)
add_dependencies(scheduler_probe scheduler_guest)
target_link_libraries(scheduler_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(scheduler_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(scheduler_probe PRIVATE c++ c++abi m)
  target_link_options(scheduler_probe PRIVATE "-Wl,--wrap=scePthreadYield" "-Wl,--wrap=scePthreadGetschedparam" "-Wl,--wrap=scePthreadSetschedparam" "-Wl,--wrap=sceKernelGetCurrentCpu")
  orbis_executable(scheduler_probe)
else()
  target_link_options(scheduler_probe PRIVATE "-Wl,--wrap=sched_yield" "-Wl,--wrap=pthread_getschedparam" "-Wl,--wrap=sched_setscheduler" "-Wl,--wrap=pthread_setschedparam" "-Wl,--wrap=sched_getcpu")
  target_link_libraries(scheduler_probe PRIVATE Threads::Threads m)
  add_test(NAME android_scheduler COMMAND scheduler_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_scheduler_guest.so")
  set_tests_properties(android_scheduler PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_random_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/random_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_random_guest.so"
  DEPENDS ../runtime/random_guest.c ../third_party/bionic/random_vectors.inc VERBATIM)
add_custom_target(random_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_random_guest.so")
add_executable(random_probe ../runtime/random_probe.cpp)
target_compile_definitions(random_probe PRIVATE _GNU_SOURCE)
add_dependencies(random_probe random_guest)
target_link_libraries(random_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(random_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_options(random_probe PRIVATE "-Wl,--wrap=sceRandomGetRandomNumber")
  target_link_libraries(random_probe PRIVATE c++ c++abi m)
  orbis_executable(random_probe)
else()
  target_link_options(random_probe PRIVATE "-Wl,--wrap=getentropy")
  target_link_libraries(random_probe PRIVATE Threads::Threads m)
  add_test(NAME android_random COMMAND random_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_random_guest.so")
  add_test(NAME android_random_vectors COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/generate-random-vectors.py" "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/bionic/random.c" "${CLANG}" "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/bionic/random_vectors.inc" --check)
  set_tests_properties(android_random android_random_vectors PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_block_io_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/block_io_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_block_io_guest.so"
  DEPENDS ../runtime/block_io_guest.c VERBATIM)
add_custom_target(block_io_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_block_io_guest.so")
add_executable(block_io_probe ../runtime/block_io_probe.cpp)
target_compile_definitions(block_io_probe PRIVATE _GNU_SOURCE)
add_dependencies(block_io_probe block_io_guest)
target_link_libraries(block_io_probe PRIVATE cordial_stdio linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(block_io_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(block_io_probe PRIVATE c++ c++abi m)
  orbis_executable(block_io_probe)
else()
  target_link_libraries(block_io_probe PRIVATE Threads::Threads m)
  add_test(NAME android_block_io COMMAND block_io_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_block_io_guest.so")
  add_test(NAME android_block_io_fatal COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/block-io-test.py" "$<TARGET_FILE:block_io_probe>" "${CMAKE_CURRENT_BINARY_DIR}/libcordial_block_io_guest.so")
  set_tests_properties(android_block_io android_block_io_fatal PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_process_control_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/process_control_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_process_control_guest.so"
  DEPENDS ../runtime/process_control_guest.c VERBATIM)
add_custom_target(process_control_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_process_control_guest.so")
add_executable(process_control_probe ../runtime/process_control_probe.cpp)
target_compile_definitions(process_control_probe PRIVATE _GNU_SOURCE)
add_dependencies(process_control_probe process_control_guest)
target_link_libraries(process_control_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(process_control_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(process_control_probe PRIVATE c++ c++abi m)
  orbis_executable(process_control_probe)
else()
  target_link_options(process_control_probe PRIVATE "-Wl,--wrap=getpriority" "-Wl,--wrap=sysinfo")
  target_link_libraries(process_control_probe PRIVATE Threads::Threads m)
  add_test(NAME android_process_control COMMAND process_control_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_process_control_guest.so")
  set_tests_properties(android_process_control PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_semaphores_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/semaphores_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_semaphores_guest.so"
  DEPENDS ../runtime/semaphores_guest.c VERBATIM)
add_custom_target(semaphores_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_semaphores_guest.so")
add_executable(semaphores_probe ../runtime/semaphores_probe.cpp)
target_compile_definitions(semaphores_probe PRIVATE _GNU_SOURCE)
add_dependencies(semaphores_probe semaphores_guest)
target_link_libraries(semaphores_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(semaphores_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(semaphores_probe PRIVATE c++ c++abi m)
  orbis_executable(semaphores_probe)
else()
  target_link_libraries(semaphores_probe PRIVATE Threads::Threads m)
  add_test(NAME android_semaphores COMMAND semaphores_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_semaphores_guest.so")
  set_tests_properties(android_semaphores PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_wide_memory_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/wide_memory_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_wide_memory_guest.so"
  DEPENDS ../runtime/wide_memory_guest.c VERBATIM)
add_custom_target(wide_memory_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_wide_memory_guest.so")
add_executable(wide_memory_probe ../runtime/wide_memory_probe.cpp)
target_compile_definitions(wide_memory_probe PRIVATE _GNU_SOURCE)
add_dependencies(wide_memory_probe wide_memory_guest)
target_link_libraries(wide_memory_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(wide_memory_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(wide_memory_probe PRIVATE c++ c++abi m)
  orbis_executable(wide_memory_probe)
else()
  target_link_libraries(wide_memory_probe PRIVATE Threads::Threads m)
  add_test(NAME android_wide_memory COMMAND wide_memory_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_wide_memory_guest.so")
  set_tests_properties(android_wide_memory PROPERTIES TIMEOUT 20)
endif()

if(CORDIAL_ORBIS)
  add_executable(dns_backend_probe ../runtime/dns_backend_probe.cpp)
  target_link_libraries(dns_backend_probe PRIVATE linker SceNet SceSysmodule c++ c++abi m)
  orbis_executable(dns_backend_probe)
endif()

if(CORDIAL_ORBIS)
  target_link_libraries(cordial_guest_mutex PUBLIC SceNet SceSysmodule)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_resolver_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/resolver_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_resolver_guest.so"
  DEPENDS ../runtime/resolver_guest.c VERBATIM)
add_custom_target(resolver_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_resolver_guest.so")
add_executable(resolver_probe ../runtime/resolver_probe.cpp)
target_compile_definitions(resolver_probe PRIVATE _GNU_SOURCE)
add_dependencies(resolver_probe resolver_guest)
target_link_libraries(resolver_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(resolver_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(resolver_probe PRIVATE c++ c++abi m)
  orbis_executable(resolver_probe)
else()
  target_link_libraries(resolver_probe PRIVATE Threads::Threads m)
  target_link_options(resolver_probe PRIVATE "-Wl,--wrap=gethostbyname_r")
  add_test(NAME android_resolver COMMAND resolver_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_resolver_guest.so")
  set_tests_properties(android_resolver PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_sockets_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/sockets_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_sockets_guest.so"
  DEPENDS ../runtime/sockets_guest.c VERBATIM)
add_custom_target(sockets_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_sockets_guest.so")
add_executable(sockets_probe ../runtime/sockets_probe.cpp)
target_compile_definitions(sockets_probe PRIVATE _GNU_SOURCE)
add_dependencies(sockets_probe sockets_guest)
target_link_libraries(sockets_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(sockets_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(sockets_probe PRIVATE c++ c++abi m)
  orbis_executable(sockets_probe)
else()
  target_link_libraries(sockets_probe PRIVATE Threads::Threads m)
  add_test(NAME android_sockets COMMAND sockets_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_sockets_guest.so")
  set_tests_properties(android_sockets PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_ioctl_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/ioctl_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_ioctl_guest.so"
  DEPENDS ../runtime/ioctl_guest.c VERBATIM)
add_custom_target(ioctl_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_ioctl_guest.so")
add_executable(ioctl_probe ../runtime/ioctl_probe.cpp)
target_compile_definitions(ioctl_probe PRIVATE _GNU_SOURCE)
add_dependencies(ioctl_probe ioctl_guest)
target_link_libraries(ioctl_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(ioctl_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(ioctl_probe PRIVATE c++ c++abi m)
  orbis_executable(ioctl_probe)
else()
  target_link_libraries(ioctl_probe PRIVATE Threads::Threads m)
  add_test(NAME android_ioctl COMMAND ioctl_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_ioctl_guest.so")
  set_tests_properties(android_ioctl PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_poll_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/poll_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_poll_guest.so"
  DEPENDS ../runtime/poll_guest.c VERBATIM)
add_custom_target(poll_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_poll_guest.so")
add_executable(poll_probe ../runtime/poll_probe.cpp)
target_compile_definitions(poll_probe PRIVATE _GNU_SOURCE)
add_dependencies(poll_probe poll_guest)
target_link_libraries(poll_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(poll_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(poll_probe PRIVATE c++ c++abi m)
  orbis_executable(poll_probe)
else()
  target_link_libraries(poll_probe PRIVATE Threads::Threads m)
  add_test(NAME android_poll COMMAND poll_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_poll_guest.so")
  set_tests_properties(android_poll PROPERTIES TIMEOUT 20)
endif()

add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_addrinfo_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/addrinfo_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_addrinfo_guest.so"
  DEPENDS ../runtime/addrinfo_guest.c VERBATIM)
add_custom_target(addrinfo_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_addrinfo_guest.so")
add_executable(addrinfo_probe ../runtime/addrinfo_probe.cpp)
target_compile_definitions(addrinfo_probe PRIVATE _GNU_SOURCE)
add_dependencies(addrinfo_probe addrinfo_guest)
target_link_libraries(addrinfo_probe PRIVATE linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(addrinfo_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(addrinfo_probe PRIVATE c++ c++abi m)
  orbis_executable(addrinfo_probe)
else()
  target_link_libraries(addrinfo_probe PRIVATE Threads::Threads m)
  target_link_options(addrinfo_probe PRIVATE "-Wl,--wrap=getaddrinfo,--wrap=freeaddrinfo,--wrap=calloc,--wrap=malloc,--wrap=free")
  add_test(NAME android_addrinfo COMMAND addrinfo_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_addrinfo_guest.so")
  set_tests_properties(android_addrinfo PROPERTIES TIMEOUT 20)
endif()

add_library(cordial_signals STATIC ../runtime/signals.cpp)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_signals PRIVATE CORDIAL_ORBIS=1)
endif()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_signals_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/signals_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_signals_guest.so"
  DEPENDS ../runtime/signals_guest.c VERBATIM)
add_custom_target(signals_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_signals_guest.so")
add_executable(signals_probe ../runtime/signals_probe.cpp)
target_compile_definitions(signals_probe PRIVATE _GNU_SOURCE)
add_dependencies(signals_probe signals_guest)
target_link_libraries(signals_probe PRIVATE cordial_signals cordial_jump linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_include_directories(signals_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(signals_probe PRIVATE c++ c++abi m)
  orbis_executable(signals_probe)
else()
  target_link_libraries(signals_probe PRIVATE Threads::Threads m)
  add_test(NAME android_signals COMMAND signals_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_signals_guest.so")
  set_tests_properties(android_signals PROPERTIES TIMEOUT 20)
endif()

target_link_libraries(client_probe PRIVATE cordial_signals)

# Explicit terminal records; never link the SDK tcgetattr passthrough for Android.
add_library(cordial_terminals STATIC ../runtime/terminals.cpp)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_terminals PRIVATE CORDIAL_ORBIS=1)
endif()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_terminals_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android28 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/terminals_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/28/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_terminals_guest.so"
  DEPENDS ../runtime/terminals_guest.c VERBATIM)
add_custom_target(terminals_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_terminals_guest.so")
add_executable(terminals_probe ../runtime/terminals_probe.cpp)
target_compile_definitions(terminals_probe PRIVATE _GNU_SOURCE)
add_dependencies(terminals_probe terminals_guest)
target_link_libraries(terminals_probe PRIVATE cordial_terminals linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_compile_definitions(terminals_probe PRIVATE CORDIAL_ORBIS=1)
  target_include_directories(terminals_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(terminals_probe PRIVATE c++ c++abi m)
  orbis_executable(terminals_probe)
else()
  target_link_libraries(terminals_probe PRIVATE Threads::Threads m)
  add_test(NAME android_terminals COMMAND terminals_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_terminals_guest.so")
  set_tests_properties(android_terminals PROPERTIES TIMEOUT 20)
endif()

target_link_libraries(cordial_guest_mutex PUBLIC cordial_terminals)

add_library(cordial_socketpairs STATIC ../runtime/socketpairs.cpp)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_socketpairs PRIVATE CORDIAL_ORBIS=1)
endif()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_socketpairs_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/socketpairs_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_socketpairs_guest.so"
  DEPENDS ../runtime/socketpairs_guest.c VERBATIM)
add_custom_target(socketpairs_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_socketpairs_guest.so")
add_executable(socketpairs_probe ../runtime/socketpairs_probe.cpp)
target_compile_definitions(socketpairs_probe PRIVATE _GNU_SOURCE)
add_dependencies(socketpairs_probe socketpairs_guest)
target_link_libraries(socketpairs_probe PRIVATE cordial_socketpairs linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_compile_definitions(socketpairs_probe PRIVATE CORDIAL_ORBIS=1)
  target_include_directories(socketpairs_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(socketpairs_probe PRIVATE c++ c++abi m)
  orbis_executable(socketpairs_probe)
else()
  target_link_libraries(socketpairs_probe PRIVATE Threads::Threads m)
  target_link_options(socketpairs_probe PRIVATE "-Wl,--wrap=fcntl")
  add_test(NAME android_socketpairs COMMAND socketpairs_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_socketpairs_guest.so")
  set_tests_properties(android_socketpairs PROPERTIES TIMEOUT 20)
endif()

target_link_libraries(cordial_guest_mutex PUBLIC cordial_socketpairs)

add_library(cordial_inet STATIC ../runtime/inet.cpp)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_inet PRIVATE CORDIAL_ORBIS=1)
endif()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_inet_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/inet_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_inet_guest.so"
  DEPENDS ../runtime/inet_guest.c VERBATIM)
add_custom_target(inet_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_inet_guest.so")
add_executable(inet_probe ../runtime/inet_probe.cpp)
target_compile_definitions(inet_probe PRIVATE _GNU_SOURCE)
add_dependencies(inet_probe inet_guest)
target_link_libraries(inet_probe PRIVATE cordial_inet linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_compile_definitions(inet_probe PRIVATE CORDIAL_ORBIS=1)
  target_include_directories(inet_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(inet_probe PRIVATE c++ c++abi m)
  orbis_executable(inet_probe)
else()
  target_link_libraries(inet_probe PRIVATE Threads::Threads m)
  add_test(NAME android_inet COMMAND inet_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_inet_guest.so")
  set_tests_properties(android_inet PROPERTIES TIMEOUT 20)
endif()

target_link_libraries(cordial_guest_mutex PUBLIC cordial_inet)

add_library(cordial_file_times STATIC ../runtime/file_times.cpp)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_file_times PRIVATE CORDIAL_ORBIS=1)
endif()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_file_times_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/file_times_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_file_times_guest.so"
  DEPENDS ../runtime/file_times_guest.c VERBATIM)
add_custom_target(file_times_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_file_times_guest.so")
add_executable(file_times_probe ../runtime/file_times_probe.cpp)
target_compile_definitions(file_times_probe PRIVATE _GNU_SOURCE)
add_dependencies(file_times_probe file_times_guest)
target_link_libraries(file_times_probe PRIVATE cordial_file_times linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_compile_definitions(file_times_probe PRIVATE CORDIAL_ORBIS=1)
  target_include_directories(file_times_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(file_times_probe PRIVATE c++ c++abi m)
  orbis_executable(file_times_probe)
else()
  target_link_libraries(file_times_probe PRIVATE Threads::Threads m)
  add_test(NAME android_file_times COMMAND file_times_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_file_times_guest.so")
  set_tests_properties(android_file_times PROPERTIES TIMEOUT 20)
endif()

target_link_libraries(cordial_guest_mutex PUBLIC cordial_file_times)

add_library(cordial_event_counter STATIC ../runtime/event_counter.cpp)
# Event counters call the runtime errno/network providers. Declare this reverse
# static dependency so CMake rescans the archive cycle for narrow consumers.
target_link_libraries(cordial_event_counter PRIVATE cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_event_counter PRIVATE CORDIAL_ORBIS=1)
endif()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_event_counter_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/event_counter_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libandroid.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_event_counter_guest.so"
  DEPENDS ../runtime/event_counter_guest.c VERBATIM)
add_custom_target(event_counter_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_event_counter_guest.so")
add_executable(event_counter_probe ../runtime/event_counter_probe.cpp)
target_compile_definitions(event_counter_probe PRIVATE _GNU_SOURCE)
add_dependencies(event_counter_probe event_counter_guest)
target_link_libraries(event_counter_probe PRIVATE cordial_event_counter cordial_android cordial_stdio linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_compile_definitions(event_counter_probe PRIVATE CORDIAL_ORBIS=1)
  target_include_directories(event_counter_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(event_counter_probe PRIVATE c++ c++abi m)
  orbis_executable(event_counter_probe)
else()
  target_link_libraries(event_counter_probe PRIVATE Threads::Threads m)
  add_test(NAME android_event_counter COMMAND event_counter_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_event_counter_guest.so")
  set_tests_properties(android_event_counter PROPERTIES TIMEOUT 20)
endif()

# Managed counters use the same descriptor entry points as ordinary guest I/O.
target_link_libraries(cordial_guest_mutex PUBLIC cordial_event_counter)

add_library(cordial_realpath STATIC ../runtime/realpath.cpp)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_realpath PRIVATE CORDIAL_ORBIS=1)
endif()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_realpath_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/realpath_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_realpath_guest.so"
  DEPENDS ../runtime/realpath_guest.c VERBATIM)
add_custom_target(realpath_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_realpath_guest.so")
add_executable(realpath_probe ../runtime/realpath_probe.cpp)
target_compile_definitions(realpath_probe PRIVATE _GNU_SOURCE)
add_dependencies(realpath_probe realpath_guest)
target_link_libraries(realpath_probe PRIVATE cordial_realpath linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_compile_definitions(realpath_probe PRIVATE CORDIAL_ORBIS=1)
  target_include_directories(realpath_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(realpath_probe PRIVATE c++ c++abi m)
  orbis_executable(realpath_probe)
else()
  target_link_libraries(realpath_probe PRIVATE Threads::Threads m)
  add_test(NAME android_realpath COMMAND realpath_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_realpath_guest.so")
  set_tests_properties(android_realpath PROPERTIES TIMEOUT 20)
endif()

target_link_libraries(cordial_guest_mutex PUBLIC cordial_realpath)

# Native prerequisite for Android epoll; Linux epoll cannot stand in for kqueue.
if(CORDIAL_ORBIS)
  add_executable(kqueue_backend_probe ../runtime/kqueue_backend_probe.cpp)
  target_include_directories(kqueue_backend_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(kqueue_backend_probe PRIVATE c++ c++abi m)
  orbis_executable(kqueue_backend_probe)
endif()

# Native epoll backend, shared by libc and the standalone regression probe.
add_subdirectory(../epoll epoll)

add_library(cordial_epoll_android STATIC ../runtime/epoll_android.cpp)
target_link_libraries(cordial_epoll_android PUBLIC cordial_epoll_native cordial_event_counter)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_epoll_android PRIVATE CORDIAL_ORBIS=1)
endif()
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_epoll_guest.so"
  COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
    -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
    -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/epoll_guest.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/../runtime/timer_guest.c"
    "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
    -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_epoll_guest.so"
  DEPENDS ../runtime/epoll_guest.c ../runtime/timer_guest.c VERBATIM)
add_custom_target(epoll_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_epoll_guest.so")
add_executable(epoll_probe ../runtime/epoll_probe.cpp)
target_compile_definitions(epoll_probe PRIVATE _GNU_SOURCE)
add_dependencies(epoll_probe epoll_guest)
target_link_libraries(epoll_probe PRIVATE cordial_epoll_android cordial_stdio linker cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_compile_definitions(epoll_probe PRIVATE CORDIAL_ORBIS=1)
  target_include_directories(epoll_probe PRIVATE "${_overlay}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(epoll_probe PRIVATE c++ c++abi m)
  orbis_executable(epoll_probe)
else()
  target_link_libraries(epoll_probe PRIVATE Threads::Threads m)
  add_test(NAME android_epoll_candidate COMMAND epoll_probe "${CMAKE_CURRENT_BINARY_DIR}/libcordial_epoll_guest.so")
  set_tests_properties(android_epoll_candidate PROPERTIES TIMEOUT 15)
endif()

# Shared libc now owns epoll and all guest close operations.
target_link_libraries(cordial_guest_mutex PUBLIC cordial_epoll_android)

add_library(cordial_activity STATIC ../runtime/activity.cpp ../runtime/app_params.cpp ../runtime/activity_input.cpp ../runtime/activity_test.cpp)
target_link_libraries(cordial_activity PUBLIC cordial_android cordial_window jnivm cordial_framework)
if(CORDIAL_ORBIS)
  target_link_libraries(cordial_activity PRIVATE SceSaveData)
endif()
target_link_libraries(client_probe PRIVATE cordial_activity)
add_executable(activity_probe ../runtime/activity_probe.cpp)
target_link_libraries(activity_probe PRIVATE cordial_activity)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_activity PRIVATE CORDIAL_ORBIS=1)
  target_link_libraries(activity_probe PRIVATE c++ c++abi m)
  orbis_executable(activity_probe)
else()
  target_link_libraries(activity_probe PRIVATE Threads::Threads m)
  add_test(NAME activity_boundary COMMAND activity_probe)
endif()

add_library(cordial_client_bootstrap STATIC ../runtime/client_bootstrap.cpp ../runtime/client_bootstrap_test.cpp)
target_link_libraries(cordial_client_bootstrap PUBLIC jnivm)
target_link_libraries(client_probe PRIVATE cordial_client_bootstrap)
add_executable(bootstrap_probe ../runtime/bootstrap_probe.cpp)
target_link_libraries(bootstrap_probe PRIVATE cordial_client_bootstrap)
if(CORDIAL_ORBIS)
  target_link_libraries(bootstrap_probe PRIVATE c++ c++abi m)
  orbis_executable(bootstrap_probe)
else()
  target_link_libraries(bootstrap_probe PRIVATE Threads::Threads m)
  add_test(NAME client_bootstrap_boundary COMMAND bootstrap_probe)
endif()

add_executable(file_mapping_probe ../runtime/file_mapping_probe.cpp)
target_link_libraries(file_mapping_probe PRIVATE cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_link_libraries(file_mapping_probe PRIVATE c++ c++abi m)
  orbis_executable(file_mapping_probe)
else()
  target_link_libraries(file_mapping_probe PRIVATE Threads::Threads m)
  add_test(NAME shared_file_mapping COMMAND file_mapping_probe)
endif()

if(CORDIAL_ORBIS)
  add_executable(direct_mapping_probe ../runtime/direct_mapping_probe.cpp)
  target_link_libraries(direct_mapping_probe PRIVATE cordial_guest_mutex c++ c++abi m)
  orbis_executable(direct_mapping_probe)
else()
  add_executable(direct_backing_test ../runtime/direct_backing_test.cpp)
  target_compile_options(direct_backing_test PRIVATE -UNDEBUG)
  add_test(NAME direct_backing_ownership COMMAND direct_backing_test)
endif()

add_executable(futex_probe ../runtime/futex_probe.cpp ../runtime/futex_test.cpp)
target_link_libraries(futex_probe PRIVATE cordial_guest_mutex)
if(CORDIAL_ORBIS)
  target_link_libraries(futex_probe PRIVATE c++ c++abi m)
  orbis_executable(futex_probe)
else()
  target_link_libraries(futex_probe PRIVATE Threads::Threads)
  add_test(NAME android_futex COMMAND futex_probe)
endif()
