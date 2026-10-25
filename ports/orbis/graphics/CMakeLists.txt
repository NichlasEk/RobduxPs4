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
add_library(cordial_shader STATIC ps4gl/ps4gl-glsl.c)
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
  add_test(NAME reused_glsl_compiler COMMAND shader_probe)
  set_tests_properties(reused_glsl_compiler PROPERTIES TIMEOUT 30)
endif()
