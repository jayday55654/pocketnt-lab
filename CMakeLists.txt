cmake_minimum_required(VERSION 3.22)
project(pocketnt_lab VERSION 0.3.1 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(ANDROID)
  # Item 2: require Android NDK r27+ and 16 KB ELF LOAD alignment flags.
  set(POCKETNT_NDK_MAJOR "${ANDROID_NDK_MAJOR}")
  if(NOT POCKETNT_NDK_MAJOR AND DEFINED CMAKE_ANDROID_NDK)
    file(STRINGS "${CMAKE_ANDROID_NDK}/source.properties" _pocketnt_ndk_rev
      REGEX "^Pkg\\.Revision")
    if(_pocketnt_ndk_rev MATCHES "([0-9]+)\\.")
      set(POCKETNT_NDK_MAJOR "${CMAKE_MATCH_1}")
    endif()
  endif()
  if(NOT POCKETNT_NDK_MAJOR OR POCKETNT_NDK_MAJOR LESS 27)
    message(FATAL_ERROR
      "PocketNT Lab needs Android NDK r27 or newer (found '${POCKETNT_NDK_MAJOR}'). Set ANDROID_NDK_HOME to NDK r27+.")
  endif()
  add_link_options("-Wl,-z,max-page-size=16384" "-Wl,-z,common-page-size=16384")
endif()
include(FetchContent)
set(ZSTD_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_CONTRIB OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_STATIC ON CACHE BOOL "" FORCE)
set(ZSTD_LEGACY_SUPPORT OFF CACHE BOOL "" FORCE)
FetchContent_Declare(zstd
  URL https://github.com/facebook/zstd/releases/download/v1.6.0/zstd-1.6.0.tar.gz
  URL_HASH SHA256=2ba599ae2a257976278e7e71e998433a387bfd18aa7b78678229fd5d84f5e9b8
  SOURCE_SUBDIR build/cmake
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(_pocketnt_build_type_was_empty FALSE)
if(NOT CMAKE_BUILD_TYPE)
  set(_pocketnt_build_type_was_empty TRUE)
endif()
FetchContent_MakeAvailable(zstd)
if(_pocketnt_build_type_was_empty)
  unset(CMAKE_BUILD_TYPE CACHE)
  unset(CMAKE_BUILD_TYPE)
endif()
unset(_pocketnt_build_type_was_empty)
add_library(pocketnt_path_gate STATIC src/path-gate/path_gate.cpp)
target_include_directories(pocketnt_path_gate PUBLIC src/path-gate)
add_library(pocketnt_m4 STATIC
  src/m4/bcn_decode.cpp
  src/m4/gfx_runtime.cpp
  src/m4/gpu_compat.cpp
  src/m4/mem_budget.cpp
  src/m4/shader_cache.cpp)
target_include_directories(pocketnt_m4 PUBLIC src/m4)
target_link_libraries(pocketnt_m4 PRIVATE pocketnt_path_gate)
add_library(pocketnt_win32_compat STATIC
  src/win32-compat/case_path.cpp
  src/win32-compat/registry_stub.cpp)
target_include_directories(pocketnt_win32_compat PUBLIC src/win32-compat)
if(ANDROID)
  add_library(pocketnt_ui SHARED
    src/app-ui/ui_model.cpp
    src/app-ui/ui_render.cpp
    src/app-ui/ui_android.cpp
    src/app-ui/get_programs.cpp)
else()
  add_library(pocketnt_ui STATIC
    src/app-ui/ui_model.cpp
    src/app-ui/ui_render.cpp
    src/app-ui/get_programs.cpp)
endif()
target_include_directories(pocketnt_ui PUBLIC src/app-ui)
target_link_libraries(pocketnt_ui PRIVATE pocketnt_path_gate pocketnt_m4)
add_library(pocketnt_input STATIC
  src/input/input_layer.cpp
  src/input/xinput_android.cpp)
target_include_directories(pocketnt_input PUBLIC src/input)
add_library(pocketnt_m5 STATIC
  src/m5/audio_probe.cpp
  src/m5/net_probe.cpp
  src/m5/xaudio2_aaudio.cpp)
target_include_directories(pocketnt_m5 PUBLIC src/m5)
target_link_libraries(pocketnt_m5 PUBLIC ${CMAKE_DL_LIBS})
if(ANDROID)
  target_compile_options(pocketnt_ui PRIVATE -Os -g0 -ffunction-sections -fdata-sections)
  target_link_options(pocketnt_ui PRIVATE -Wl,--gc-sections -Wl,--strip-debug)
endif()
if(ANDROID)
  add_library(pocketnt_m3_bootstrap SHARED
    src/m3-bootstrap/m3_bootstrap.cpp
    src/m3-bootstrap/m3_wcp.cpp
    src/m3-bootstrap/m3_launch.cpp
    src/m3-bootstrap/wow64_config.cpp)
else()
  add_library(pocketnt_m3_bootstrap STATIC
    src/m3-bootstrap/m3_bootstrap.cpp
    src/m3-bootstrap/m3_wcp.cpp
    src/m3-bootstrap/m3_launch.cpp
    src/m3-bootstrap/wow64_config.cpp)
endif()
target_include_directories(pocketnt_m3_bootstrap PUBLIC src/m3-bootstrap)
target_link_libraries(pocketnt_m3_bootstrap PRIVATE pocketnt_path_gate libzstd_static pocketnt_win32_compat)
if(ANDROID)
  add_library(pocketnt_session SHARED src/m5/launch_session.cpp)
else()
  add_library(pocketnt_session STATIC src/m5/launch_session.cpp)
endif()
target_include_directories(pocketnt_session PUBLIC src/m5)
target_link_libraries(pocketnt_session PUBLIC pocketnt_m3_bootstrap pocketnt_m4 pocketnt_input pocketnt_m5 PRIVATE pocketnt_win32_compat pocketnt_kernel_shim)
add_library(pocketnt_kernel_shim STATIC
  src/kernel-shim/page_guard.cpp
  src/kernel-shim/page_map.cpp)
target_include_directories(pocketnt_kernel_shim PUBLIC src/kernel-shim)
add_library(pocketnt_cpu_gate STATIC src/cpu-gate/cpu_gate.cpp)
target_include_directories(pocketnt_cpu_gate PUBLIC src/cpu-gate)
add_library(pocketnt_gpu_vk SHARED
  src/gpu-vk/vk_probe.cpp
  src/gpu-vk/vk_triangle.cpp
  src/gpu-vk/vk_surface.cpp
  src/gpu-vk/vk_icd_loader.cpp
  src/gpu-vk/elf_check.cpp
  src/gpu-vk/turnip_zip.cpp
  src/gpu-vk/vk_report.cpp
  src/gpu-vk/hwnd_bridge.cpp)
target_include_directories(pocketnt_gpu_vk PUBLIC src/gpu-vk PRIVATE src/cpu-gate)
target_link_libraries(pocketnt_gpu_vk PRIVATE pocketnt_kernel_shim)
if(ANDROID)
  target_sources(pocketnt_gpu_vk PRIVATE src/gpu-vk/hwnd_bridge_android.cpp)
  target_compile_definitions(pocketnt_gpu_vk PRIVATE POCKETNT_HAVE_VULKAN=1)
  find_library(log-lib log)
  find_library(z-lib z)
  find_library(android-lib android)
  target_link_libraries(pocketnt_gpu_vk PRIVATE ${android-lib} ${log-lib} ${z-lib})
  target_compile_definitions(pocketnt_gpu_vk PRIVATE POCKETNT_HAVE_ZLIB=1)
  if(ANDROID_ABI STREQUAL "arm64-v8a")
    include(FetchContent)
    FetchContent_Declare(adrenotools
      GIT_REPOSITORY https://github.com/bylaws/libadrenotools.git
      GIT_TAG 8fae8ce254dfc1344527e05301e43f37dea2df80
      GIT_SUBMODULES_RECURSE TRUE
      GIT_PROGRESS FALSE)
    FetchContent_MakeAvailable(adrenotools)
    target_compile_definitions(pocketnt_gpu_vk PRIVATE POCKETNT_HAVE_ADRENOTOOLS=1)
    target_link_libraries(pocketnt_gpu_vk PRIVATE adrenotools)
    add_dependencies(pocketnt_gpu_vk adrenotools main_hook hook_impl)
    foreach(hook_target main_hook hook_impl file_redirect_hook gsl_alloc_hook)
      if(TARGET ${hook_target})
        set_target_properties(${hook_target} PROPERTIES
          LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/adrenohooks")
      endif()
    endforeach()
  endif()
  add_executable(pocketnt_probe tests/device_probe.cpp)
  target_link_libraries(pocketnt_probe PRIVATE pocketnt_gpu_vk pocketnt_cpu_gate pocketnt_m5 ${log-lib})
  if(ANDROID_ABI STREQUAL "x86_64")
    add_library(pocketnt_bad_icd SHARED tests/bad_icd.c)
    add_library(pocketnt_bad_icd_4k SHARED tests/bad_icd.c)
    target_link_options(pocketnt_bad_icd_4k PRIVATE
      "-Wl,-z,max-page-size=4096" "-Wl,-z,common-page-size=4096")
  endif()
  set(native_app_glue_dir ${ANDROID_NDK}/sources/android/native_app_glue)
  add_library(pocketnt_app SHARED app/main.cpp ${native_app_glue_dir}/android_native_app_glue.c)
  target_include_directories(pocketnt_app PRIVATE ${native_app_glue_dir})
  target_link_libraries(pocketnt_app PRIVATE pocketnt_gpu_vk pocketnt_cpu_gate pocketnt_kernel_shim pocketnt_m3_bootstrap pocketnt_session pocketnt_ui pocketnt_input android ${log-lib})
  target_compile_options(pocketnt_app PRIVATE -Os -g0 -ffunction-sections -fdata-sections)
  target_link_options(pocketnt_app PRIVATE "-u" "ANativeActivity_onCreate" -Wl,--gc-sections -Wl,--strip-debug)
else()
  enable_testing()
  add_library(pocketnt_stub_icd SHARED tests/stub_icd.c)
  target_link_options(pocketnt_stub_icd PRIVATE
    "-Wl,-z,max-page-size=16384" "-Wl,-z,common-page-size=16384")
  add_library(pocketnt_stub_icd_4k SHARED tests/stub_icd.c)
  target_link_options(pocketnt_stub_icd_4k PRIVATE
    "-Wl,-z,max-page-size=4096" "-Wl,-z,common-page-size=4096")
  add_library(pocketnt_bad_icd SHARED tests/bad_icd.c)
  target_link_options(pocketnt_bad_icd PRIVATE
    "-Wl,-z,max-page-size=16384" "-Wl,-z,common-page-size=16384")
  add_test(NAME toolchain_check
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/host_toolchain_check.sh
      ${CMAKE_CURRENT_SOURCE_DIR}
      $<TARGET_FILE:pocketnt_stub_icd>
      $<TARGET_FILE:pocketnt_bad_icd>)
  add_executable(pocketnt_vk_host_check tests/host_vk_check.cpp)
  add_dependencies(pocketnt_vk_host_check pocketnt_gpu_vk pocketnt_stub_icd
    pocketnt_stub_icd_4k pocketnt_bad_icd)
  target_link_libraries(pocketnt_vk_host_check PRIVATE ${CMAKE_DL_LIBS})
  add_test(NAME vk_host_check
    COMMAND pocketnt_vk_host_check
      $<TARGET_FILE:pocketnt_gpu_vk>
      $<TARGET_FILE:pocketnt_stub_icd>
      $<TARGET_FILE:pocketnt_stub_icd_4k>
      $<TARGET_FILE:pocketnt_bad_icd>)
  add_executable(pocketnt_icd_loader_check tests/host_icd_loader_check.cpp)
  add_dependencies(pocketnt_icd_loader_check pocketnt_gpu_vk)
  target_link_libraries(pocketnt_icd_loader_check PRIVATE pocketnt_gpu_vk ${CMAKE_DL_LIBS})
  add_test(NAME icd_loader_check COMMAND pocketnt_icd_loader_check)
  add_executable(pocketnt_cpu_gate_check tests/host_cpu_gate_check.cpp)
  target_link_libraries(pocketnt_cpu_gate_check PRIVATE pocketnt_cpu_gate)
  add_test(NAME cpu_gate_check COMMAND pocketnt_cpu_gate_check)
  add_executable(pocketnt_device_report_check tests/host_device_report_check.cpp)
  target_include_directories(pocketnt_device_report_check PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/gpu-vk
    ${CMAKE_CURRENT_SOURCE_DIR}/src/cpu-gate)
  target_link_libraries(pocketnt_device_report_check PRIVATE pocketnt_cpu_gate pocketnt_gpu_vk)
  add_test(NAME device_report_check
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/check-device-report.sh
      $<TARGET_FILE:pocketnt_device_report_check>
      ${CMAKE_CURRENT_SOURCE_DIR}/tests/device_report_schema.py)
  add_executable(pocketnt_m3_bootstrap_check tests/host_m3_bootstrap_check.cpp)
  target_link_libraries(pocketnt_m3_bootstrap_check PRIVATE
    pocketnt_m3_bootstrap pocketnt_path_gate libzstd_static)
  add_test(NAME m3_bootstrap_check COMMAND pocketnt_m3_bootstrap_check)
  add_executable(pocketnt_m3_launch_check tests/host_m3_launch_check.cpp)
  target_link_libraries(pocketnt_m3_launch_check PRIVATE
    pocketnt_m3_bootstrap pocketnt_path_gate libzstd_static)
  add_test(NAME m3_launch_check COMMAND pocketnt_m3_launch_check)
  add_executable(pocketnt_gpu_compat_check tests/host_gpu_compat_check.cpp)
  target_link_libraries(pocketnt_gpu_compat_check PRIVATE pocketnt_m4)
  add_test(NAME gpu_compat_check COMMAND pocketnt_gpu_compat_check)
  add_executable(pocketnt_input_layer_check tests/host_input_layer_check.cpp)
  target_link_libraries(pocketnt_input_layer_check PRIVATE pocketnt_input)
  add_test(NAME input_layer_check COMMAND pocketnt_input_layer_check)
  add_executable(pocketnt_m5_readiness_check tests/host_m5_readiness_check.cpp)
  target_link_libraries(pocketnt_m5_readiness_check PRIVATE pocketnt_m5)
  add_test(NAME m5_readiness_check COMMAND pocketnt_m5_readiness_check)
  add_executable(pocketnt_launch_session_check tests/host_launch_session_check.cpp)
  target_link_libraries(pocketnt_launch_session_check PRIVATE pocketnt_session)
  add_test(NAME launch_session_check COMMAND pocketnt_launch_session_check)
  add_executable(pocketnt_get_programs_check tests/host_get_programs_check.cpp)
  target_link_libraries(pocketnt_get_programs_check PRIVATE
    pocketnt_ui pocketnt_path_gate pocketnt_m4)
  add_test(NAME get_programs_check
    COMMAND pocketnt_get_programs_check ${CMAKE_CURRENT_SOURCE_DIR})
  add_executable(pocketnt_bcn_decode_check tests/host_bcn_decode_check.cpp)
  target_link_libraries(pocketnt_bcn_decode_check PRIVATE pocketnt_m4)
  add_test(NAME bcn_decode_check COMMAND pocketnt_bcn_decode_check)
  add_executable(pocketnt_mem_budget_check tests/host_mem_budget_check.cpp)
  target_link_libraries(pocketnt_mem_budget_check PRIVATE pocketnt_m4)
  add_test(NAME mem_budget_check COMMAND pocketnt_mem_budget_check)
  add_executable(pocketnt_shader_cache_check tests/host_shader_cache_check.cpp)
  target_link_libraries(pocketnt_shader_cache_check PRIVATE pocketnt_m4)
  add_test(NAME shader_cache_check COMMAND pocketnt_shader_cache_check)
  add_executable(pocketnt_win32_compat_check tests/host_win32_compat_check.cpp)
  target_link_libraries(pocketnt_win32_compat_check PRIVATE pocketnt_win32_compat)
  add_test(NAME win32_compat_check COMMAND pocketnt_win32_compat_check)
  add_executable(pocketnt_page_map_check tests/host_page_map_check.cpp)
  target_link_libraries(pocketnt_page_map_check PRIVATE pocketnt_kernel_shim)
  add_test(NAME page_map_check COMMAND pocketnt_page_map_check)
  add_executable(pocketnt_hwnd_bridge_check tests/host_hwnd_bridge_check.cpp)
  target_link_libraries(pocketnt_hwnd_bridge_check PRIVATE pocketnt_gpu_vk)
  add_test(NAME hwnd_bridge_check
    COMMAND pocketnt_hwnd_bridge_check ${CMAKE_CURRENT_SOURCE_DIR})
  add_executable(pocketnt_gfx_runtime_check tests/host_gfx_runtime_check.cpp)
  target_link_libraries(pocketnt_gfx_runtime_check PRIVATE pocketnt_m4)
  add_test(NAME gfx_runtime_check COMMAND pocketnt_gfx_runtime_check)
  add_executable(pocketnt_wow64_config_check tests/host_wow64_config_check.cpp)
  target_link_libraries(pocketnt_wow64_config_check PRIVATE
    pocketnt_m3_bootstrap pocketnt_path_gate libzstd_static)
  add_test(NAME wow64_config_check COMMAND pocketnt_wow64_config_check)
  add_executable(pocketnt_xinput_xaudio_check tests/host_xinput_xaudio_check.cpp)
  target_link_libraries(pocketnt_xinput_xaudio_check PRIVATE
    pocketnt_m5 pocketnt_input)
  add_test(NAME xinput_xaudio_check COMMAND pocketnt_xinput_xaudio_check)
  add_executable(pocketnt_runtime_manifest_check tests/host_runtime_manifest_check.cpp)
  add_test(NAME runtime_manifest_check
    COMMAND pocketnt_runtime_manifest_check ${CMAKE_CURRENT_SOURCE_DIR})
  add_executable(pocketnt_ui_model_check tests/host_ui_model_check.cpp)
  target_link_libraries(pocketnt_ui_model_check PRIVATE
    pocketnt_ui pocketnt_path_gate pocketnt_m4)
  add_test(NAME ui_model_check
    COMMAND pocketnt_ui_model_check ${CMAKE_CURRENT_SOURCE_DIR})
endif()
