set(_shim "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/epoll-shim")
set(_include "${CMAKE_CURRENT_BINARY_DIR}/include")
file(MAKE_DIRECTORY "${_include}/sys")
set(POLLRDHUP_VALUE 0x2000)
configure_file("${_shim}/include/sys/epoll.h" "${_include}/sys/epoll.h" @ONLY)
file(WRITE "${_include}/epoll_shim_export.h" "#define EPOLL_SHIM_EXPORT\n")
# Keep the pinned submodule pristine. Apply the narrow close callback extension
# to a build-local copy, preserving upstream ownership locks around fclose.
find_program(CORDIAL_PATCH patch REQUIRED)
set(_context "${CMAKE_CURRENT_BINARY_DIR}/epoll_shim_ctx.c")
configure_file("${_shim}/src/epoll_shim_ctx.c" "${_context}" COPYONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/close-callback.patch")
execute_process(COMMAND "${CORDIAL_PATCH}" --silent --batch --fuzz=0 "${_context}"
  "${CMAKE_CURRENT_SOURCE_DIR}/close-callback.patch" RESULT_VARIABLE _patched)
if(NOT _patched EQUAL 0)
  message(FATAL_ERROR "Pinned epoll close callback patch failed")
endif()
configure_file("${_shim}/include/sys/timerfd.h" "${_include}/sys/timerfd.h" COPYONLY)
foreach(_file timerfd.c timerfd_ctx.c)
  configure_file("${_shim}/src/${_file}" "${CMAKE_CURRENT_BINARY_DIR}/${_file}" COPYONLY)
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/timer-monotonic.patch")
execute_process(COMMAND "${CORDIAL_PATCH}" --silent --batch --fuzz=0 -p0
  -d "${CMAKE_CURRENT_BINARY_DIR}" -i "${CMAKE_CURRENT_SOURCE_DIR}/timer-monotonic.patch"
  RESULT_VARIABLE _timer_patched)
if(NOT _timer_patched EQUAL 0)
  message(FATAL_ERROR "Pinned timer adaptation failed")
endif()
add_library(cordial_epoll_native STATIC
  epoll_impl.c "${_shim}/src/epollfd_ctx.c"
  "${_context}" "${_shim}/src/kqueue_event.c"
  "${_shim}/src/timespec_util.c" "${_shim}/src/compat_kqueue1.c"
  direct.c lock.c ownership.c timer_monitor.c
  "${CMAKE_CURRENT_BINARY_DIR}/timerfd.c" "${CMAKE_CURRENT_BINARY_DIR}/timerfd_ctx.c")
target_compile_definitions(cordial_epoll_native PRIVATE
  timerfd_create=cordial_shim_timerfd_create timerfd_settime=cordial_shim_timerfd_settime timerfd_gettime=cordial_shim_timerfd_gettime
  QUIRK_EVFILT_TIMER_DISALLOWS_ONESHOT_TIMEOUT_ZERO
  _GNU_SOURCE errno_t=int HAVE_TIMERFD EPOLL_SHIM_DISABLE_WRAPPER_MACROS COMPAT_ENABLE_KQUEUE1
  epoll_create=cordial_shim_epoll_create epoll_create1=cordial_shim_epoll_create1
  epoll_ctl=cordial_shim_epoll_ctl epoll_wait=cordial_shim_epoll_wait epoll_pwait=cordial_shim_epoll_pwait)
target_compile_options(cordial_epoll_native PRIVATE
  "-include${CMAKE_CURRENT_SOURCE_DIR}/config.h" "-include${_shim}/src/compat_kqueue1.h")
target_include_directories(cordial_epoll_native PRIVATE
  "${_include}" "${_shim}/external/tree-macros/include" "${_shim}/external/queue-macros/include" "${_shim}/src")
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_epoll_native PRIVATE CORDIAL_ORBIS=1)
  target_include_directories(cordial_epoll_native PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
else()
  target_sources(cordial_epoll_native PRIVATE host_nested.cpp)
  target_compile_definitions(cordial_epoll_native PRIVATE kevent=cordial_host_kevent fstat=cordial_host_fstat ioctl=cordial_host_ioctl)
  set(CORDIAL_KQUEUE_BUILD "${CMAKE_SOURCE_DIR}/../../build/libkqueue-build" CACHE PATH "Pinned host libkqueue build")
  target_include_directories(cordial_epoll_native PRIVATE "${CORDIAL_KQUEUE_BUILD}/include" "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(cordial_epoll_native PUBLIC "${CORDIAL_KQUEUE_BUILD}/libkqueue.a" Threads::Threads)
endif()
add_executable(epoll_native_probe probe.cpp)
target_link_libraries(epoll_native_probe PRIVATE cordial_epoll_native)
target_link_options(epoll_native_probe PRIVATE "-Wl,--wrap=cordial_shim_epoll_ctl")
if(CORDIAL_ORBIS)
  target_link_libraries(epoll_native_probe PRIVATE c++ c++abi m)
  orbis_executable(epoll_native_probe)
else()
  add_test(NAME native_epoll_candidate COMMAND epoll_native_probe)
  set_tests_properties(native_epoll_candidate PROPERTIES TIMEOUT 10)
endif()

add_executable(timer_native_probe timer_probe.cpp)
target_link_libraries(timer_native_probe PRIVATE cordial_epoll_native)
target_link_options(timer_native_probe PRIVATE "-Wl,--wrap=cordial_shim_timerfd_settime")
if(CORDIAL_ORBIS)
  target_compile_definitions(timer_native_probe PRIVATE CORDIAL_ORBIS=1)
  target_link_libraries(timer_native_probe PRIVATE c++ c++abi m)
  orbis_executable(timer_native_probe)
else()
  add_test(NAME native_monotonic_timer COMMAND timer_native_probe)
  set_tests_properties(native_monotonic_timer PROPERTIES TIMEOUT 10)
endif()

# Timer integration through nested queue readiness.
add_executable(timer_epoll_probe timer_probe.cpp)
target_compile_definitions(timer_epoll_probe PRIVATE TIMER_EPOLL_TEST=1)
target_link_libraries(timer_epoll_probe PRIVATE cordial_epoll_native)
target_link_options(timer_epoll_probe PRIVATE "-Wl,--wrap=cordial_shim_timerfd_settime")
if(CORDIAL_ORBIS)
  target_compile_definitions(timer_epoll_probe PRIVATE CORDIAL_ORBIS=1)
  target_link_libraries(timer_epoll_probe PRIVATE c++ c++abi m)
  orbis_executable(timer_epoll_probe)
else()
  add_test(NAME native_timer_epoll COMMAND timer_epoll_probe)
  set_tests_properties(native_timer_epoll PROPERTIES TIMEOUT 10)
endif()
