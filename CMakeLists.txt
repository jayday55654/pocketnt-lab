cmake_minimum_required(VERSION 3.22)
project(pocketnt_lab VERSION 0.2.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(ANDROID)
  add_link_options("-Wl,-z,max-page-size=16384" "-Wl,-z,common-page-size=16384")
endif()
add_library(pocketnt_kernel_shim STATIC src/kernel-shim/page_guard.cpp)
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
  src/gpu-vk/vk_report.cpp)
target_include_directories(pocketnt_gpu_vk PUBLIC src/gpu-vk PRIVATE src/cpu-gate)
target_link_libraries(pocketnt_gpu_vk PRIVATE pocketnt_kernel_shim)
if(ANDROID)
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
  target_link_libraries(pocketnt_probe PRIVATE pocketnt_gpu_vk pocketnt_cpu_gate ${log-lib})
  if(ANDROID_ABI STREQUAL "x86_64")
    add_library(pocketnt_bad_icd SHARED tests/bad_icd.c)
    add_library(pocketnt_bad_icd_4k SHARED tests/bad_icd.c)
    target_link_options(pocketnt_bad_icd_4k PRIVATE
      "-Wl,-z,max-page-size=4096" "-Wl,-z,common-page-size=4096")
  endif()
  set(native_app_glue_dir ${ANDROID_NDK}/sources/android/native_app_glue)
  add_library(pocketnt_app SHARED app/main.cpp ${native_app_glue_dir}/android_native_app_glue.c)
  target_include_directories(pocketnt_app PRIVATE ${native_app_glue_dir})
  target_link_libraries(pocketnt_app PRIVATE pocketnt_gpu_vk pocketnt_cpu_gate pocketnt_kernel_shim android ${log-lib})
  target_link_options(pocketnt_app PRIVATE "-u" "ANativeActivity_onCreate")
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
endif()
