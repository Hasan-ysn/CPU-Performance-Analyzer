# CPU Performance Analyzer - COE380 ALU Capabilities
# Native Win32 / GDI desktop application written in C11.
#
# Benchmark build rules (see docs/Benchmark_Methodology.md):
#   * normal optimisation (-O2 / /O2), auto-vectorisation allowed
#   * NO link-time / whole-program optimisation (operations cannot be
#     inlined into the timing loop across translation units)
#   * NO fast-math (IEEE-conforming results, division stays a division)

cmake_minimum_required(VERSION 3.16)
project(CPU_Performance_Analyzer VERSION 1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)       # never use LTO for the benchmark

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(CPA_NATIVE_ARCH "Also allow AVX/AVX2 code generation (-march=native or /arch:AVX2)" OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# ---------------------------------------------------------------- flags
if(MSVC)
    set(CPA_OPT_FLAGS_LIST /O2 /fp:precise)
    if(CPA_NATIVE_ARCH)
        list(APPEND CPA_OPT_FLAGS_LIST /arch:AVX2)
    endif()
    # Replace the default configuration flags so /O2 is used everywhere and
    # /GL (whole-program optimisation) or /RTC1 (incompatible with /O2) never appear.
    set(CMAKE_C_FLAGS_RELEASE        "/DNDEBUG")
    set(CMAKE_C_FLAGS_RELWITHDEBINFO "/Zi /DNDEBUG")
    set(CMAKE_C_FLAGS_MINSIZEREL     "/DNDEBUG")
    set(CMAKE_C_FLAGS_DEBUG          "/Zi")
    add_compile_options(/utf-8 /W3 ${CPA_OPT_FLAGS_LIST})
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    set(CPA_ASM_FILE ${CMAKE_SOURCE_DIR}/assembly/benchmark_ops_msvc.asm)
else()
    set(CPA_OPT_FLAGS_LIST -O2 -fno-lto)
    if(CPA_NATIVE_ARCH)
        list(APPEND CPA_OPT_FLAGS_LIST -march=native)
    endif()
    set(CMAKE_C_FLAGS_RELEASE        "-DNDEBUG")
    set(CMAKE_C_FLAGS_RELWITHDEBINFO "-g -DNDEBUG")
    set(CMAKE_C_FLAGS_MINSIZEREL     "-DNDEBUG")
    set(CMAKE_C_FLAGS_DEBUG          "-g")
    add_compile_options(-Wall -Wextra ${CPA_OPT_FLAGS_LIST})
    set(CPA_ASM_FILE ${CMAKE_SOURCE_DIR}/assembly/benchmark_ops.s)
endif()
string(JOIN " " CPA_OPT_FLAGS_STR ${CPA_OPT_FLAGS_LIST})
set(CPA_OPT_FLAGS_STR "${CPA_OPT_FLAGS_STR} (no LTO, no fast-math)")
message(STATUS "Benchmark compile flags: ${CPA_OPT_FLAGS_STR}")

# ---------------------------------------------------------------- libraries
# The operations live in their own library so they are a separate
# translation unit from the timing loop.
add_library(cpa_ops STATIC src/benchmark/benchmark_ops.c)

add_library(cpa_core STATIC
    src/benchmark/benchmark.c
    src/benchmark/timer.c
    src/results/results.c
    src/system/cpu_info.c
    src/system/assembly_info.c
    src/cpu_simulator/cpu_model.c
    src/cpu_simulator/cpu_trace.c
)
target_link_libraries(cpa_core PUBLIC cpa_ops)
target_compile_definitions(cpa_core PRIVATE
    "CPA_BUILD_TYPE=\"$<CONFIG>\""
    "CPA_OPT_FLAGS=\"${CPA_OPT_FLAGS_STR}\""
)
if(WIN32)
    target_link_libraries(cpa_core PUBLIC advapi32)
else()
    target_link_libraries(cpa_core PUBLIC m)
endif()

# ---------------------------------------------------------------- assembly
# Compile benchmark_ops.c a second time to an assembly listing with exactly
# the benchmark flags. The GUI reads this file (CPU Details page).
if(MSVC)
    add_custom_command(
        OUTPUT  ${CPA_ASM_FILE}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_SOURCE_DIR}/assembly
        COMMAND ${CMAKE_C_COMPILER} /nologo /c ${CPA_OPT_FLAGS_LIST} /FAs /Fa${CPA_ASM_FILE}
                /Fo${CMAKE_BINARY_DIR}/benchmark_ops_asm.obj ${CMAKE_SOURCE_DIR}/src/benchmark/benchmark_ops.c
        DEPENDS src/benchmark/benchmark_ops.c src/benchmark/benchmark_ops.h
        COMMENT "Generating MSVC assembly listing of benchmark_ops.c"
        VERBATIM)
else()
    add_custom_command(
        OUTPUT  ${CPA_ASM_FILE}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_SOURCE_DIR}/assembly
        COMMAND ${CMAKE_C_COMPILER} -std=c11 ${CPA_OPT_FLAGS_LIST} -S -masm=intel
                -o ${CPA_ASM_FILE} ${CMAKE_SOURCE_DIR}/src/benchmark/benchmark_ops.c
        DEPENDS src/benchmark/benchmark_ops.c src/benchmark/benchmark_ops.h
        COMMENT "Generating Intel-syntax assembly of benchmark_ops.c"
        VERBATIM)
endif()
add_custom_target(assembly ALL DEPENDS ${CPA_ASM_FILE})

# ---------------------------------------------------------------- application
if(WIN32)
    add_executable(CPUPerformanceAnalyzer WIN32
        src/main.c
        src/gui/gui.c
        src/gui/dashboard.c
        src/gui/benchmark_page.c
        src/gui/monitor.c
        src/gui/results_page.c
        src/gui/cpu_details_page.c
        src/graphics/theme.c
        src/graphics/chart.c
    )
    get_filename_component(CPA_ASM_NAME "${CPA_ASM_FILE}" NAME)
    target_compile_definitions(CPUPerformanceAnalyzer PRIVATE
        UNICODE _UNICODE
        "CPA_ASM_PATH=\"assembly/${CPA_ASM_NAME}\""
        "CPA_RESULTS_DIR=\"results\""
    )
    target_link_libraries(CPUPerformanceAnalyzer PRIVATE cpa_core user32 gdi32 comdlg32 shell32 advapi32)
    if(MINGW)
        # self-contained .exe: no libgcc / libwinpthread DLLs needed at run time
        target_link_options(CPUPerformanceAnalyzer PRIVATE -static)
    endif()
    add_dependencies(CPUPerformanceAnalyzer assembly)
    add_custom_command(TARGET CPUPerformanceAnalyzer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:CPUPerformanceAnalyzer>/assembly"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CPA_ASM_FILE}" "$<TARGET_FILE_DIR:CPUPerformanceAnalyzer>/assembly/${CPA_ASM_NAME}"
        VERBATIM)
else()
    message(STATUS "Not a Windows build: only the portable engine and the unit tests are built.")
endif()

# ---------------------------------------------------------------- tests
enable_testing()
add_executable(test_benchmark tests/test_benchmark.c)
target_link_libraries(test_benchmark PRIVATE cpa_core)
add_dependencies(test_benchmark assembly)
add_test(NAME test_benchmark COMMAND test_benchmark ${CPA_ASM_FILE})

add_executable(test_cpu_model tests/test_cpu_model.c)
target_link_libraries(test_cpu_model PRIVATE cpa_core)
add_test(NAME test_cpu_model COMMAND test_cpu_model)

if(MINGW)
    target_link_options(test_benchmark PRIVATE -static)
    target_link_options(test_cpu_model PRIVATE -static)
endif()
