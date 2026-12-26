# The metadata policy test needs headers only, not a Vulkan runtime or donor.
if(NOT CORDIAL_ORBIS)
  add_executable(profile_groups_test profile_groups_test.c)
  add_test(NAME profile_groups COMMAND profile_groups_test)
  find_path(CORDIAL_VULKAN_HEADER_DIR vulkan/vulkan.h)
  if(CORDIAL_VULKAN_HEADER_DIR)
    add_executable(mrt_state_test mrt_state_test.c ps4gl/ps4gl.c ps4gl/ps4gl-buffer-memory.c)
    target_include_directories(mrt_state_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    target_compile_options(mrt_state_test PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(mrt_state_test PRIVATE -Wl,--gc-sections)
    add_test(NAME mrt_framebuffer_state COMMAND mrt_state_test)
    add_executable(native_vertex_test native_vertex_test.c ps4gl/ps4gl.c ps4gl/ps4gl-buffer-memory.c)
    target_include_directories(native_vertex_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    target_compile_options(native_vertex_test PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(native_vertex_test PRIVATE -Wl,--gc-sections)
    add_test(NAME native_vertex COMMAND native_vertex_test)
    add_executable(object_lookup_test object_lookup_test.c ps4gl/ps4gl.c ps4gl/ps4gl-buffer-memory.c)
    target_include_directories(object_lookup_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    target_compile_options(object_lookup_test PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(object_lookup_test PRIVATE -Wl,--gc-sections)
    add_test(NAME object_lookup COMMAND object_lookup_test)
    add_executable(cpu_packed_recycle_test cpu_packed_recycle_test.c ps4gl/ps4gl.c)
    target_include_directories(cpu_packed_recycle_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    target_compile_options(cpu_packed_recycle_test PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(cpu_packed_recycle_test PRIVATE -Wl,--gc-sections)
    add_test(NAME cpu_packed_recycle COMMAND cpu_packed_recycle_test)
    add_executable(sync_token_test sync_token_test.c)
    target_include_directories(sync_token_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    add_test(NAME sync_tokens COMMAND sync_token_test)
    add_executable(pipeline_order_test pipeline_order_test.c)
    target_include_directories(pipeline_order_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    add_test(NAME pipeline_order COMMAND pipeline_order_test)
    add_executable(texture_transition_test texture_transition_test.c)
    target_include_directories(texture_transition_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    add_test(NAME texture_transition COMMAND texture_transition_test)
    add_executable(frame_overlap_test frame_overlap_test.c ps4gl/ps4gl-frame.c)
    target_include_directories(frame_overlap_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    target_compile_options(frame_overlap_test PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(frame_overlap_test PRIVATE -Wl,--gc-sections)
    add_test(NAME frame_overlap COMMAND frame_overlap_test)
    add_executable(frame_submission_test frame_submission_test.c ps4gl/ps4gl-frame.c)
    target_include_directories(frame_submission_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    add_test(NAME frame_submission COMMAND frame_submission_test)
    add_executable(recording_retirement_test recording_retirement_test.c ps4gl/ps4gl-vulkan.c)
    target_include_directories(recording_retirement_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    target_compile_options(recording_retirement_test PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(recording_retirement_test PRIVATE -Wl,--gc-sections)
    add_test(NAME recording_retirement COMMAND recording_retirement_test)
    add_executable(query_recording_test query_recording_test.c)
    target_include_directories(query_recording_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    add_test(NAME query_recording COMMAND query_recording_test)
    add_executable(target_recording_test target_recording_test.c)
    target_include_directories(target_recording_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    target_compile_options(target_recording_test PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(target_recording_test PRIVATE -Wl,--gc-sections)
    add_test(NAME target_recording COMMAND target_recording_test)
    add_executable(texture_recording_test texture_recording_test.c)
    target_include_directories(texture_recording_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    add_test(NAME texture_recording COMMAND texture_recording_test)
    add_executable(packed_recording_test packed_recording_test.c)
    target_include_directories(packed_recording_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    add_test(NAME packed_recording COMMAND packed_recording_test)
    add_executable(texture_frame_index_test texture_frame_index_test.c)
    target_include_directories(texture_frame_index_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    add_test(NAME texture_frame_index COMMAND texture_frame_index_test)
    add_executable(texture_cache_policy_test texture_cache_policy_test.c)
    target_include_directories(texture_cache_policy_test PRIVATE "${CORDIAL_VULKAN_HEADER_DIR}")
    add_test(NAME texture_cache_policy COMMAND texture_cache_policy_test)
  endif()
endif()
# Optional first integration of the user's existing PS4 graphics stack.
# Source wrapper is pinned in-tree; compiler build artifacts stay external/local.
set(CORDIAL_SCUMMVM_ROOT "" CACHE PATH "Existing ScummVM-PS4 compiler checkout/build root")
if(NOT CORDIAL_SCUMMVM_ROOT)
  return()
endif()
set(_glslang "${CORDIAL_SCUMMVM_ROOT}/.tools/glslang")
execute_process(COMMAND git -C "${_glslang}" rev-parse HEAD
  OUTPUT_VARIABLE _revision OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE _git_result)
if(NOT _git_result EQUAL 0 OR NOT _revision STREQUAL "fa9c3deb49e035a8abcabe366f26aac010f6cbfb")
  message(FATAL_ERROR "The reused GLSL compiler requires the recorded ScummVM glslang revision")
endif()
add_library(cordial_buffer_memory STATIC ps4gl/ps4gl-buffer-memory.c)
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_buffer_memory PRIVATE __ORBIS__)
endif()
add_executable(buffer_memory_probe buffer_memory_probe.c)
target_link_libraries(buffer_memory_probe PRIVATE cordial_buffer_memory)
if(CORDIAL_ORBIS)
  target_compile_definitions(buffer_memory_probe PRIVATE __ORBIS__)
  orbis_executable(buffer_memory_probe)
else()
  add_test(NAME graphics_buffer_memory COMMAND buffer_memory_probe)
endif()
add_library(cordial_shader STATIC ps4gl/ps4gl-glsl.c)
if(CORDIAL_ORBIS)
  set(_cache_compiler_libraries "${CORDIAL_SCUMMVM_ROOT}/build/glslang-orbis/libglslang-ps4.a")
else()
  set(_cache_compiler_root "${CORDIAL_SCUMMVM_ROOT}/build/glslang-host")
  set(_cache_compiler_libraries)
  foreach(_library glslang/libglslang.a SPIRV/libSPIRV.a
      glslang/libMachineIndependent.a glslang/libGenericCodeGen.a
      glslang/OSDependent/Unix/libOSDependent.a glslang/libglslang-default-resource-limits.a)
    list(APPEND _cache_compiler_libraries "${_cache_compiler_root}/${_library}")
  endforeach()
endif()
set(_cache_compiler_identity "")
foreach(_library IN LISTS _cache_compiler_libraries)
  file(SHA256 "${_library}" _library_hash)
  string(APPEND _cache_compiler_identity "${_library_hash}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_library}")
endforeach()
# Invalidate for compiler/translation changes, not for wall-clock build time.
foreach(_source ps4gl-glsl.c ps4gl-glsl.h ps4gl-legacy.inc ps4gl-stage-interface.h
    ps4gl-bindings.h ps4gl-compile-cache.h)
  set(_path "${CMAKE_CURRENT_SOURCE_DIR}/ps4gl/${_source}")
  file(SHA256 "${_path}" _source_hash)
  string(APPEND _cache_compiler_identity "${_source_hash}")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_path}")
endforeach()
string(SHA256 _cache_compiler_identity "${_cache_compiler_identity}")
target_compile_definitions(cordial_shader PRIVATE PS4GL_COMPILER_ID="${_cache_compiler_identity}")
if(CORDIAL_ORBIS)
  target_compile_definitions(cordial_shader PRIVATE CORDIAL_ORBIS=1)
else()
  target_link_libraries(cordial_shader PUBLIC pthread)
endif()
if(NOT CORDIAL_ORBIS)
  add_executable(compile_cache_test compile_cache_test.c)
  target_compile_options(compile_cache_test PRIVATE -UNDEBUG)
  add_test(NAME shader_compile_cache COMMAND compile_cache_test)
  add_executable(compiler_worker_test compiler_worker_test.c)
  target_compile_options(compiler_worker_test PRIVATE -UNDEBUG)
  target_link_libraries(compiler_worker_test PRIVATE pthread)
  add_test(NAME shader_compiler_worker COMMAND compiler_worker_test)
endif()
target_include_directories(cordial_shader PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ps4gl" PRIVATE "${_glslang}")
add_executable(shader_probe shader_probe.c)
target_link_libraries(shader_probe PRIVATE cordial_shader)
set_target_properties(shader_probe PROPERTIES LINKER_LANGUAGE CXX)
if(CORDIAL_ORBIS)
  target_link_libraries(shader_probe PRIVATE "${CORDIAL_SCUMMVM_ROOT}/build/glslang-orbis/libglslang-ps4.a" c++ c++abi m)
  orbis_executable(shader_probe)
else()
  set(_host "${CORDIAL_SCUMMVM_ROOT}/build/glslang-host")
  target_link_libraries(shader_probe PRIVATE
    "${_host}/glslang/libglslang.a" "${_host}/SPIRV/libSPIRV.a"
    "${_host}/glslang/libMachineIndependent.a" "${_host}/glslang/libGenericCodeGen.a"
    "${_host}/glslang/OSDependent/Unix/libOSDependent.a"
    "${_host}/glslang/libglslang-default-resource-limits.a" pthread m)
  add_executable(shader_cache_probe shader_cache_probe.c ps4gl/ps4gl-glsl.c)
  target_include_directories(shader_cache_probe PRIVATE "${_glslang}")
  target_compile_options(shader_cache_probe PRIVATE -UNDEBUG)
  target_compile_definitions(shader_cache_probe PRIVATE
    "PS4GL_CACHE_ROOT=getenv(\"CORDIAL_TEST_CACHE_ROOT\")"
    PS4GL_COMPILER_ID="${_cache_compiler_identity}")
  get_target_property(_cache_test_libraries shader_probe LINK_LIBRARIES)
  list(REMOVE_ITEM _cache_test_libraries cordial_shader)
  target_link_libraries(shader_cache_probe PRIVATE ${_cache_test_libraries})
  set_target_properties(shader_cache_probe PROPERTIES LINKER_LANGUAGE CXX)
  add_test(NAME complete_shader_cache COMMAND shader_cache_probe)
  add_test(NAME session_shader_cache COMMAND shader_cache_probe --session)
  add_test(NAME disk_only_shader_cache COMMAND shader_cache_probe --disk)
  set_tests_properties(complete_shader_cache session_shader_cache PROPERTIES TIMEOUT 30)
  add_test(NAME reused_glsl_compiler COMMAND shader_probe)
  add_test(NAME background_glsl_compiler COMMAND shader_probe --worker)
  set_tests_properties(background_glsl_compiler PROPERTIES TIMEOUT 30)
  set_tests_properties(reused_glsl_compiler PROPERTIES TIMEOUT 30)
endif()

if(NOT CORDIAL_ORBIS AND CORDIAL_VULKAN_HEADER_DIR)
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  set(_swapchain_donor "${CORDIAL_SCUMMVM_ROOT}/.tools/opengnm-stack")
  set(_swapchain_host_source "${CMAKE_CURRENT_BINARY_DIR}/swapchain-host/vk_ps4_swapchain.c")
  add_custom_command(OUTPUT "${_swapchain_host_source}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/swapchain-host"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare-vertex-driver.py"
      "${_swapchain_donor}/vulkan-ps4/src/vk_ps4_swapchain.c" "${_swapchain_host_source}"
    DEPENDS prepare-vertex-driver.py vertex-driver-origin.json swapchain-ownership.h "${_swapchain_donor}/vulkan-ps4/src/vk_ps4_swapchain.c" VERBATIM)
  add_executable(swapchain_ownership_test swapchain_ownership_test.c "${_swapchain_host_source}")
  target_include_directories(swapchain_ownership_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${_swapchain_donor}/vulkan-ps4/include" "${_swapchain_donor}/opengnm/include" "${_swapchain_donor}/Vulkan-Headers/include")
  target_compile_options(swapchain_ownership_test PRIVATE -ffunction-sections -fdata-sections)
  target_compile_definitions(swapchain_ownership_test PRIVATE clock_gettime=cordial_test_clock_gettime nanosleep=cordial_test_nanosleep)
  target_link_options(swapchain_ownership_test PRIVATE -Wl,--gc-sections)
  add_test(NAME swapchain_ownership COMMAND swapchain_ownership_test)
  set_tests_properties(swapchain_ownership PROPERTIES TIMEOUT 10)
  set(_sync_host_source "${CMAKE_CURRENT_BINARY_DIR}/swapchain-host/vk_ps4_sync.c")
  add_custom_command(OUTPUT "${_sync_host_source}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/swapchain-host"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare-vertex-driver.py"
      "${_swapchain_donor}/vulkan-ps4/src/vk_ps4_sync.c" "${_sync_host_source}"
    DEPENDS prepare-vertex-driver.py vertex-driver-origin.json "${_swapchain_donor}/vulkan-ps4/src/vk_ps4_sync.c" VERBATIM)
  set(_queue_host_source "${CMAKE_CURRENT_BINARY_DIR}/swapchain-host/vk_ps4_queue.c")
  add_custom_command(OUTPUT "${_queue_host_source}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare-vertex-driver.py"
      "${_swapchain_donor}/vulkan-ps4/src/vk_ps4_queue.c" "${_queue_host_source}"
    DEPENDS prepare-vertex-driver.py vertex-driver-origin.json "${_swapchain_donor}/vulkan-ps4/src/vk_ps4_queue.c" VERBATIM)
  add_executable(queue_packet_test queue_packet_test.c "${_queue_host_source}" "${_sync_host_source}")
  target_include_directories(queue_packet_test PRIVATE "${_swapchain_donor}/vulkan-ps4/include"
    "${_swapchain_donor}/vulkan-ps4/src" "${_swapchain_donor}/opengnm/include" "${_swapchain_donor}/Vulkan-Headers/include")
  target_compile_options(queue_packet_test PRIVATE -ffunction-sections -fdata-sections)
  target_link_options(queue_packet_test PRIVATE -Wl,--gc-sections)
  add_test(NAME queue_packet COMMAND queue_packet_test)
  add_executable(fence_state_test fence_state_test.c "${_sync_host_source}")
  target_include_directories(fence_state_test PRIVATE "${_swapchain_donor}/vulkan-ps4/include"
    "${_swapchain_donor}/opengnm/include" "${_swapchain_donor}/Vulkan-Headers/include")
  target_compile_options(fence_state_test PRIVATE -ffunction-sections -fdata-sections)
  target_link_options(fence_state_test PRIVATE -Wl,--gc-sections)
  add_test(NAME fence_state COMMAND fence_state_test)
  set_tests_properties(fence_state PROPERTIES TIMEOUT 10)
  set(_command_host_source "${CMAKE_CURRENT_BINARY_DIR}/swapchain-host/vk_ps4_command.c")
  add_custom_command(OUTPUT "${_command_host_source}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/swapchain-host"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare-vertex-driver.py"
      "${_swapchain_donor}/vulkan-ps4/src/vk_ps4_command.c" "${_command_host_source}"
    DEPENDS prepare-vertex-driver.py vertex-driver-origin.json "${_swapchain_donor}/vulkan-ps4/src/vk_ps4_command.c" VERBATIM)
  set(_gnm_host_source "${CMAKE_CURRENT_BINARY_DIR}/swapchain-host/drawcommandbuffer.c")
  add_custom_command(OUTPUT "${_gnm_host_source}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/swapchain-host"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare-vertex-driver.py"
      "${_swapchain_donor}/opengnm/src/drawcommandbuffer.c" "${_gnm_host_source}"
    DEPENDS prepare-vertex-driver.py vertex-driver-origin.json "${_swapchain_donor}/opengnm/src/drawcommandbuffer.c" VERBATIM)
  add_executable(depth_clear_command_test depth_clear_command_test.c "${_command_host_source}" "${_gnm_host_source}")
  target_include_directories(depth_clear_command_test PRIVATE "${_swapchain_donor}/vulkan-ps4/include"
    "${_swapchain_donor}/vulkan-ps4/src" "${_swapchain_donor}/opengnm/include"
    "${_swapchain_donor}/opengnm/src" "${_swapchain_donor}/Vulkan-Headers/include")
  target_compile_options(depth_clear_command_test PRIVATE -ffunction-sections -fdata-sections)
  target_link_options(depth_clear_command_test PRIVATE -Wl,--gc-sections -lm)
  add_test(NAME depth_clear_command COMMAND depth_clear_command_test)
  set_tests_properties(depth_clear_command PROPERTIES TIMEOUT 10)
endif()

if(CORDIAL_ORBIS)
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  set(_native "${CORDIAL_SCUMMVM_ROOT}/.tools/opengnm-stack")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/vertex-driver-origin.json" "${_native}/vulkan-ps4/libvulkan_ps4.a")
  file(READ "${CMAKE_CURRENT_SOURCE_DIR}/vertex-driver-origin.json" _vertex_origin)
  string(JSON _expected_archive GET "${_vertex_origin}" donor_archive_sha256)
  file(SHA256 "${_native}/vulkan-ps4/libvulkan_ps4.a" _actual_archive)
  if(NOT _actual_archive STREQUAL _expected_archive)
    message(FATAL_ERROR "Vertex donor archive changed; review source/archive ABI before updating origin")
  endif()
  # Reuse donor command handling with a bounded integer-format addition.
  # Keep both its source and archive untouched: replace selected members in our copy.
  set(_vertex_source "${CMAKE_CURRENT_BINARY_DIR}/vk_ps4_command.c")
  add_custom_command(OUTPUT "${_vertex_source}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare-vertex-driver.py"
      "${_native}/vulkan-ps4/src/vk_ps4_command.c" "${_vertex_source}"
    DEPENDS prepare-vertex-driver.py vertex-driver-origin.json "${_native}/vulkan-ps4/src/vk_ps4_command.c" VERBATIM)
  set(_pipeline_source "${CMAKE_CURRENT_BINARY_DIR}/vk_ps4_pipeline.c")
  add_custom_command(OUTPUT "${_pipeline_source}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare-vertex-driver.py"
      "${_native}/vulkan-ps4/src/vk_ps4_pipeline.c" "${_pipeline_source}"
    DEPENDS prepare-vertex-driver.py vertex-driver-origin.json "${_native}/vulkan-ps4/src/vk_ps4_pipeline.c" VERBATIM)
  set(_swapchain_source "${CMAKE_CURRENT_BINARY_DIR}/vk_ps4_swapchain.c")
  add_custom_command(OUTPUT "${_swapchain_source}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare-vertex-driver.py"
      "${_native}/vulkan-ps4/src/vk_ps4_swapchain.c" "${_swapchain_source}"
    DEPENDS prepare-vertex-driver.py vertex-driver-origin.json swapchain-ownership.h "${_native}/vulkan-ps4/src/vk_ps4_swapchain.c" VERBATIM)
  set(_sync_source "${CMAKE_CURRENT_BINARY_DIR}/vk_ps4_sync.c")
  add_custom_command(OUTPUT "${_sync_source}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare-vertex-driver.py"
      "${_native}/vulkan-ps4/src/vk_ps4_sync.c" "${_sync_source}"
    DEPENDS prepare-vertex-driver.py vertex-driver-origin.json "${_native}/vulkan-ps4/src/vk_ps4_sync.c" VERBATIM)
  set(_queue_source "${CMAKE_CURRENT_BINARY_DIR}/vk_ps4_queue.c")
  add_custom_command(OUTPUT "${_queue_source}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare-vertex-driver.py"
      "${_native}/vulkan-ps4/src/vk_ps4_queue.c" "${_queue_source}"
    DEPENDS prepare-vertex-driver.py vertex-driver-origin.json "${_native}/vulkan-ps4/src/vk_ps4_queue.c" VERBATIM)
  set(_instance_source "${CMAKE_CURRENT_BINARY_DIR}/vk_ps4_instance.c")
  add_custom_command(OUTPUT "${_instance_source}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare-vertex-driver.py"
      "${_native}/vulkan-ps4/src/vk_ps4_instance.c" "${_instance_source}"
    DEPENDS prepare-vertex-driver.py vertex-driver-origin.json "${_native}/vulkan-ps4/src/vk_ps4_instance.c" VERBATIM)
  add_library(cordial_vertex_driver OBJECT "${_vertex_source}" "${_pipeline_source}" "${_swapchain_source}" "${_sync_source}" "${_queue_source}" "${_instance_source}")
  target_compile_options(cordial_vertex_driver PRIVATE -O2)
  target_compile_definitions(cordial_vertex_driver PRIVATE ORBIS __ORBIS__ __PS4__ VK_USE_PLATFORM_PS4 VK_PS4_HAVE_PSBC=1)
  target_include_directories(cordial_vertex_driver PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${_native}/vulkan-ps4/include"
    "${_native}/vulkan-ps4/src" "${_native}/opengnm/include" "${_native}/Vulkan-Headers/include"
    "${_native}/opengnm-psbc/libpsbc" "${_native}/opengnm-psbc/include")
  set(_vertex_archive "${CMAKE_CURRENT_BINARY_DIR}/libvulkan_vertex.a")
  add_custom_command(OUTPUT "${_vertex_archive}"
    COMMAND "${CMAKE_COMMAND}" -E copy "${_native}/vulkan-ps4/libvulkan_ps4.a" "${_vertex_archive}"
    COMMAND "${CMAKE_AR}" d "${_vertex_archive}" vk_ps4_command.orbis.o vk_ps4_pipeline.orbis.o vk_ps4_swapchain.orbis.o vk_ps4_sync.orbis.o vk_ps4_queue.orbis.o vk_ps4_instance.orbis.o
    COMMAND "${CMAKE_AR}" r "${_vertex_archive}" $<TARGET_OBJECTS:cordial_vertex_driver>
    DEPENDS cordial_vertex_driver $<TARGET_OBJECTS:cordial_vertex_driver> "${_native}/vulkan-ps4/libvulkan_ps4.a" COMMAND_EXPAND_LISTS VERBATIM)
  add_custom_target(cordial_vertex_archive DEPENDS "${_vertex_archive}")
  # Correct the per-MRT blend register stride in a private pinned GNM archive.
  file(SHA256 "${_native}/opengnm/libopengnm.a" _gnm_actual)
  file(READ "${CMAKE_CURRENT_SOURCE_DIR}/vertex-driver-origin.json" _gnm_origin)
  string(JSON _gnm_expected GET "${_gnm_origin}" gnm_archive_sha256)
  if(NOT _gnm_actual STREQUAL _gnm_expected)
    message(FATAL_ERROR "GNM donor archive changed; review before rebuilding")
  endif()
  set(_gnm_source "${CMAKE_CURRENT_BINARY_DIR}/drawcommandbuffer.c")
  add_custom_command(OUTPUT "${_gnm_source}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare-vertex-driver.py"
      "${_native}/opengnm/src/drawcommandbuffer.c" "${_gnm_source}"
    DEPENDS prepare-vertex-driver.py vertex-driver-origin.json "${_native}/opengnm/src/drawcommandbuffer.c" VERBATIM)
  add_library(cordial_gnm_driver OBJECT "${_gnm_source}")
  target_compile_options(cordial_gnm_driver PRIVATE -O2)
  target_compile_definitions(cordial_gnm_driver PRIVATE ORBIS __ORBIS__ __PS4__)
  target_include_directories(cordial_gnm_driver PRIVATE "${_native}/opengnm/include" "${_native}/opengnm/src")
  set(_gnm_archive "${CMAKE_CURRENT_BINARY_DIR}/libopengnm-mrt.a")
  add_custom_command(OUTPUT "${_gnm_archive}"
    COMMAND "${CMAKE_COMMAND}" -E copy "${_native}/opengnm/libopengnm.a" "${_gnm_archive}"
    COMMAND "${CMAKE_AR}" d "${_gnm_archive}" drawcommandbuffer.o
    COMMAND "${CMAKE_AR}" r "${_gnm_archive}" $<TARGET_OBJECTS:cordial_gnm_driver>
    DEPENDS cordial_gnm_driver $<TARGET_OBJECTS:cordial_gnm_driver> "${_native}/opengnm/libopengnm.a" COMMAND_EXPAND_LISTS VERBATIM)
  add_custom_target(cordial_gnm_archive DEPENDS "${_gnm_archive}")
  add_library(cordial_etc2 STATIC third_party/detex/decompress-etc.c
    third_party/detex/decompress-eac.c third_party/detex/clamp.c)
  target_compile_options(cordial_etc2 PRIVATE -O2)
  add_library(cordial_gl STATIC gl_bridge.c egl_bridge.c gl_provider.cpp ps4gl/ps4gl.c ps4gl/ps4gl-vulkan.c
    flip-defer.c ps4gl/ps4gl-frame.c ps4gl/ps4gl-present-trace.c ps4gl/ps4gl-display.c ps4gl/ps4gl-mip-vulkan.c ps4gl/ps4gl-offset-vulkan.c)
  add_dependencies(cordial_gl cordial_vertex_archive cordial_gnm_archive)
  target_link_options(cordial_gl INTERFACE "-Wl,--wrap=sceVideoOutSubmitFlip,--wrap=sceKernelWaitEqueue")
  target_compile_definitions(cordial_gl PRIVATE __ORBIS__ __PS4__ _GNU_SOURCE)
  target_include_directories(cordial_gl PRIVATE "${_native}/vulkan-ps4/include" "${_native}/opengnm/include"
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ps4gl" "${_native}/Vulkan-Headers/include")
  target_link_libraries(cordial_gl PRIVATE cordial_menu_profile cordial_shader cordial_window cordial_buffer_memory cordial_etc2)
  target_compile_definitions(client_probe PRIVATE CORDIAL_NATIVE_GL)
  target_include_directories(client_probe PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(client_probe PRIVATE cordial_gl)
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_gl_guest.so"
    COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
      -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
      -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
      "${CMAKE_CURRENT_SOURCE_DIR}/gl_guest.c"
      "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libGLESv2.so"
      -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_gl_guest.so"
    DEPENDS gl_guest.c VERBATIM)
  add_custom_target(gl_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_gl_guest.so")
  add_executable(gl_probe gl_probe.cpp)
  add_dependencies(gl_probe gl_guest)
  target_compile_definitions(gl_probe PRIVATE _GNU_SOURCE)
  target_include_directories(gl_probe PRIVATE "${CMAKE_BINARY_DIR}/linker/mcpelauncher-linker/include"
    "${CMAKE_SOURCE_DIR}/linker/include")
  target_link_libraries(gl_probe PRIVATE cordial_gl linker)
  set(_volume_compiler "${CMAKE_CURRENT_BINARY_DIR}/libpsbc-volume.a")
  set(_psbc_donor "${CORDIAL_SCUMMVM_ROOT}/build/scummvm-2026.4.0-vulkan/bridge/libpsbc-scummvm.a")
  add_custom_command(OUTPUT "${_volume_compiler}"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare-volume-compiler.py"
      "${_native}" "${_psbc_donor}" "${_volume_compiler}" "${OO_PS4_TOOLCHAIN}"
    DEPENDS prepare-volume-compiler.py volume-compiler-origin.json "${_psbc_donor}"
      "${_native}/opengnm-psbc/src/amd/common/nir/ac_nir_lower_tex_coords.c"
      "${_native}/opengnm-psbc/libpsbc/psbc_compile.c"
      "${_native}/opengnm-psbc/libpsbc/psbc_compile.h"
      "${_native}/opengnm-psbc/Makefile" "${_native}/opengnm-psbc/Makefile.orbis"
      "${_native}/opengnm-psbc/config.orbis.mak" VERBATIM)
  add_custom_target(volume_compiler DEPENDS "${_volume_compiler}")
  add_dependencies(cordial_gl volume_compiler)
  target_link_libraries(cordial_gl PUBLIC cordial_shader
    -Wl,--whole-archive "${_vertex_archive}" "${_gnm_archive}"
    -Wl,--no-whole-archive
    "${_volume_compiler}"
    "${CORDIAL_SCUMMVM_ROOT}/build/glslang-orbis/libglslang-ps4.a"
    c++ c++abi unwind m SceGnmDriver SceVideoOut SceSysmodule SceSystemService SceUserService)
  orbis_executable(gl_probe)
endif()

if(CORDIAL_ORBIS)
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_egl_guest.so"
    COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
      -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
      -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
      "${CMAKE_CURRENT_SOURCE_DIR}/egl_guest.c" "${CMAKE_CURRENT_SOURCE_DIR}/gl_guest.c"
      "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libGLESv2.so"
      "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libEGL.so"
      -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_egl_guest.so"
    DEPENDS egl_guest.c gl_guest.c VERBATIM)
  add_custom_target(egl_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_egl_guest.so")
  add_executable(egl_probe egl_probe.cpp)
  add_dependencies(egl_probe egl_guest)
  target_compile_definitions(egl_probe PRIVATE _GNU_SOURCE)
  target_include_directories(egl_probe PRIVATE "${CMAKE_BINARY_DIR}/linker/mcpelauncher-linker/include"
    "${CMAKE_SOURCE_DIR}/linker/include")
  target_link_libraries(egl_probe PRIVATE cordial_gl linker)
  orbis_executable(egl_probe)
endif()

if(CORDIAL_ORBIS)
  target_compile_definitions(window_probe PRIVATE CORDIAL_NATIVE_GL)
  target_include_directories(window_probe PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(window_probe PRIVATE cordial_gl)
  add_dependencies(window_probe egl_guest)
endif()

if(CORDIAL_ORBIS)
  add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/libcordial_renderbuffer_guest.so"
    COMMAND "${CLANG}" --target=x86_64-linux-android26 "--sysroot=${CORDIAL_ANDROID_SYSROOT}"
      -fuse-ld=lld -fPIC -fno-stack-protector -fno-builtin -shared -nostdlib
      -Wl,-z,max-page-size=16384,--hash-style=both,--pack-dyn-relocs=android
      "${CMAKE_CURRENT_SOURCE_DIR}/renderbuffer_guest.c"
      "${CMAKE_CURRENT_SOURCE_DIR}/renderbuffer_depth_guest.c"
      "${CMAKE_CURRENT_SOURCE_DIR}/renderbuffer_rgb_guest.c"
      "${CMAKE_CURRENT_SOURCE_DIR}/mipmap_generation_guest.c"
      "${CMAKE_CURRENT_SOURCE_DIR}/mipmap_cube_guest.c" "${CMAKE_CURRENT_SOURCE_DIR}/compressed_subimage_guest.c"
      "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libGLESv3.so"
      "${CORDIAL_ANDROID_SYSROOT}/usr/lib/x86_64-linux-android/26/libc.so"
      -Wl,--no-undefined -o "${CMAKE_CURRENT_BINARY_DIR}/libcordial_renderbuffer_guest.so"
    DEPENDS compressed_subimage_guest.c renderbuffer_guest.c renderbuffer_depth_guest.c renderbuffer_rgb_guest.c mipmap_generation_guest.c mipmap_cube_guest.c VERBATIM)
  add_custom_target(renderbuffer_guest ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/libcordial_renderbuffer_guest.so")
  add_executable(renderbuffer_probe renderbuffer_probe.cpp mipmap_upload_test.c)
  add_dependencies(renderbuffer_probe renderbuffer_guest)
  target_compile_definitions(renderbuffer_probe PRIVATE _GNU_SOURCE)
  target_include_directories(renderbuffer_probe PRIVATE "${CMAKE_BINARY_DIR}/linker/mcpelauncher-linker/include" "${CMAKE_SOURCE_DIR}/linker/include")
  target_link_libraries(renderbuffer_probe PRIVATE cordial_gl linker cordial_guest_mutex)
  orbis_executable(renderbuffer_probe)
endif()

if(CORDIAL_ORBIS)
  add_executable(shader_pair_probe shader_pair_probe.cpp)
  target_link_libraries(shader_pair_probe PRIVATE cordial_gl)
  target_include_directories(shader_pair_probe PRIVATE "${_native}/opengnm-psbc/libpsbc")
  orbis_executable(shader_pair_probe)
  add_executable(integer_vertex_probe integer_vertex_probe.cpp)
  target_link_libraries(integer_vertex_probe PRIVATE cordial_gl)
  target_include_directories(integer_vertex_probe PRIVATE "${_native}/opengnm/include")
  orbis_executable(integer_vertex_probe)
endif()
