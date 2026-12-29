cmake_minimum_required(VERSION 3.16)
project(cvt LANGUAGES CXX)

find_package(SDL2 REQUIRED CONFIG)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(cvt
    src/main.cpp
    src/rom_image.cpp
    src/program_memory.cpp
    src/machine_bus.cpp src/input.cpp
    src/ppu.cpp
    src/renderer.cpp
    src/input_script.cpp
    src/frame_capture.cpp
    src/xop1_audio.cpp
    src/xop2_pcm_audio.cpp
    src/xop2_audio.cpp
    src/audio_output.cpp
    src/sdl_video.cpp
    src/cpu6502.cpp
)
target_include_directories(cvt PRIVATE src)
target_link_libraries(cvt PRIVATE SDL2::SDL2)
target_compile_options(cvt PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-O3;-Wall;-Wextra;-Wpedantic>
)

# cvt_survey is the headless strict-oracle harness; the digest guard below
# needs it in the default test build.
add_executable(cvt_survey
    bench/gameplay_survey.cpp
    src/rom_image.cpp
    src/program_memory.cpp
    src/machine_bus.cpp src/input.cpp
    src/ppu.cpp
    src/renderer.cpp
    src/frame_capture.cpp
    src/cpu6502.cpp
    src/xop1_audio.cpp src/xop2_audio.cpp src/xop2_pcm_audio.cpp
)
target_include_directories(cvt_survey PRIVATE src)
target_compile_options(cvt_survey PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-O3;-Wall;-Wextra;-Wpedantic>
)

include(CTest)
if(BUILD_TESTING)
    add_executable(cvt_cpu_test tests/cpu6502_test.cpp src/cpu6502.cpp)
    target_include_directories(cvt_cpu_test PRIVATE src)
    target_compile_options(cvt_cpu_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_cpu_test COMMAND cvt_cpu_test)

    add_executable(cvt_program_memory_test
        tests/program_memory_test.cpp src/program_memory.cpp)
    target_include_directories(cvt_program_memory_test PRIVATE src)
    target_compile_options(cvt_program_memory_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_program_memory_test COMMAND cvt_program_memory_test)
    add_executable(cvt_flash_device_test tests/flash_device_test.cpp)
    target_include_directories(cvt_flash_device_test PRIVATE src)
    target_compile_options(cvt_flash_device_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_flash_device_test COMMAND cvt_flash_device_test)
    add_executable(cvt_board_memory_test tests/board_memory_test.cpp
        src/machine_bus.cpp src/input.cpp src/ppu.cpp src/program_memory.cpp
        src/cpu6502.cpp)
    target_include_directories(cvt_board_memory_test PRIVATE src)
    target_compile_options(cvt_board_memory_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_board_memory_test COMMAND cvt_board_memory_test)
    add_executable(cvt_machine_bus_test
        tests/machine_bus_test.cpp src/machine_bus.cpp src/input.cpp src/ppu.cpp
        src/program_memory.cpp src/cpu6502.cpp)
    target_include_directories(cvt_machine_bus_test PRIVATE src)
    target_compile_options(cvt_machine_bus_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_machine_bus_test COMMAND cvt_machine_bus_test)

    add_executable(cvt_ppu_test
        tests/ppu_test.cpp src/machine_bus.cpp src/input.cpp src/ppu.cpp
        src/program_memory.cpp)
    target_include_directories(cvt_ppu_test PRIVATE src)
    target_compile_options(cvt_ppu_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_ppu_test COMMAND cvt_ppu_test)

    add_executable(cvt_video_memory_test
        tests/video_memory_test.cpp src/machine_bus.cpp src/input.cpp src/ppu.cpp
        src/program_memory.cpp)
    target_include_directories(cvt_video_memory_test PRIVATE src)
    target_compile_options(cvt_video_memory_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_video_memory_test COMMAND cvt_video_memory_test)

    add_executable(cvt_dma_test
        tests/dma_test.cpp src/machine_bus.cpp src/input.cpp src/ppu.cpp
        src/program_memory.cpp)
    target_include_directories(cvt_dma_test PRIVATE src)
    target_compile_options(cvt_dma_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_dma_test COMMAND cvt_dma_test)

    add_executable(cvt_clock_test
        tests/clock_test.cpp src/machine_bus.cpp src/input.cpp src/ppu.cpp
        src/program_memory.cpp)
    target_include_directories(cvt_clock_test PRIVATE src)
    target_compile_options(cvt_clock_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_clock_test COMMAND cvt_clock_test)
endif()

if(BUILD_TESTING)
    add_executable(cvt_timer_test
        tests/timer_test.cpp src/machine_bus.cpp src/input.cpp src/ppu.cpp
        src/program_memory.cpp)
    target_include_directories(cvt_timer_test PRIVATE src)
    target_compile_options(cvt_timer_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_timer_test COMMAND cvt_timer_test)
endif()

if(BUILD_TESTING)
    add_executable(cvt_scramble_test
        tests/opcode_scramble_test.cpp src/machine_bus.cpp src/input.cpp src/ppu.cpp
        src/program_memory.cpp)
    target_include_directories(cvt_scramble_test PRIVATE src)
    target_compile_options(cvt_scramble_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_scramble_test COMMAND cvt_scramble_test)
endif()

if(BUILD_TESTING)
    add_executable(cvt_legacy_mapper_test
        tests/legacy_mapper_test.cpp src/machine_bus.cpp src/input.cpp src/ppu.cpp
        src/program_memory.cpp)
    target_include_directories(cvt_legacy_mapper_test PRIVATE src)
    target_compile_options(cvt_legacy_mapper_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_legacy_mapper_test COMMAND cvt_legacy_mapper_test)
endif()

if(BUILD_TESTING)
    add_executable(cvt_trace_test tests/trace_writer_test.cpp)
    target_include_directories(cvt_trace_test PRIVATE src)
    target_compile_options(cvt_trace_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_trace_test COMMAND cvt_trace_test)
endif()

if(BUILD_TESTING)
    add_executable(cvt_input_test
        tests/input_test.cpp src/machine_bus.cpp src/input.cpp src/ppu.cpp
        src/program_memory.cpp)
    target_include_directories(cvt_input_test PRIVATE src)
    target_compile_options(cvt_input_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_input_test COMMAND cvt_input_test)
endif()

if(BUILD_TESTING)
    add_executable(cvt_renderer_test
        tests/renderer_test.cpp src/renderer.cpp src/machine_bus.cpp
        src/input.cpp src/ppu.cpp src/program_memory.cpp)
    target_include_directories(cvt_renderer_test PRIVATE src)
    target_compile_options(cvt_renderer_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_renderer_test COMMAND cvt_renderer_test)
endif()

if(BUILD_TESTING)
    add_executable(cvt_ppu_status_test
        tests/ppu_status_test.cpp src/machine_bus.cpp src/input.cpp
        src/ppu.cpp src/program_memory.cpp)
    target_include_directories(cvt_ppu_status_test PRIVATE src)
    target_compile_options(cvt_ppu_status_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_ppu_status_test COMMAND cvt_ppu_status_test)
endif()

if(BUILD_TESTING)
    add_executable(cvt_temporal_renderer_test
        tests/temporal_renderer_test.cpp src/renderer.cpp src/machine_bus.cpp
        src/input.cpp src/ppu.cpp src/program_memory.cpp)
    target_include_directories(cvt_temporal_renderer_test PRIVATE src)
    target_compile_options(cvt_temporal_renderer_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_temporal_renderer_test COMMAND cvt_temporal_renderer_test)
endif()

if(BUILD_TESTING)
    add_executable(cvt_xop1_audio_test
        tests/xop1_audio_test.cpp src/xop1_audio.cpp src/machine_bus.cpp
        src/input.cpp src/ppu.cpp src/program_memory.cpp)
    target_include_directories(cvt_xop1_audio_test PRIVATE src)
    target_compile_options(cvt_xop1_audio_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_xop1_audio_test COMMAND cvt_xop1_audio_test)
endif()

if(BUILD_TESTING)
    add_executable(cvt_audio_output_level_test
        tests/audio_output_level_test.cpp)
    target_include_directories(cvt_audio_output_level_test PRIVATE src)
    target_compile_options(cvt_audio_output_level_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_audio_output_level_test COMMAND cvt_audio_output_level_test)
endif()

if(BUILD_TESTING)
    add_executable(cvt_xop2_pcm_audio_test
        tests/xop2_pcm_audio_test.cpp src/xop2_pcm_audio.cpp)
    target_include_directories(cvt_xop2_pcm_audio_test PRIVATE src)
    target_compile_options(cvt_xop2_pcm_audio_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_xop2_pcm_audio_test COMMAND cvt_xop2_pcm_audio_test)
endif()

if(BUILD_TESTING)
    add_executable(cvt_xop2_audio_test
        tests/xop2_audio_test.cpp src/xop2_audio.cpp src/xop1_audio.cpp)
    target_include_directories(cvt_xop2_audio_test PRIVATE src)
    target_compile_options(cvt_xop2_audio_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_xop2_audio_test COMMAND cvt_xop2_audio_test)

    add_executable(cvt_pcm_timing_test
        tests/pcm_timing_test.cpp src/machine_bus.cpp src/input.cpp
        src/ppu.cpp src/program_memory.cpp)
    target_include_directories(cvt_pcm_timing_test PRIVATE src)
    target_compile_options(cvt_pcm_timing_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_pcm_timing_test COMMAND cvt_pcm_timing_test)
endif()


if(BUILD_TESTING)
    add_executable(cvt_envelope_test
        tests/envelope_test.cpp src/machine_bus.cpp src/input.cpp src/ppu.cpp
        src/program_memory.cpp src/cpu6502.cpp)
    target_include_directories(cvt_envelope_test PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/bench)
    target_compile_options(cvt_envelope_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_envelope COMMAND cvt_envelope_test)
endif()



if(BUILD_TESTING)
    add_executable(cvt_input_script_test
        tests/input_script_test.cpp src/input_script.cpp)
    target_include_directories(cvt_input_script_test PRIVATE src)
    target_compile_options(cvt_input_script_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_input_script_test COMMAND cvt_input_script_test)

    add_executable(cvt_frame_capture_test
        tests/frame_capture_test.cpp src/frame_capture.cpp)
    target_include_directories(cvt_frame_capture_test PRIVATE src)
    target_compile_options(cvt_frame_capture_test PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-O2;-UNDEBUG;-Wall;-Wextra;-Wpedantic>
    )
    add_test(NAME cvt_frame_capture_test COMMAND cvt_frame_capture_test)
endif()
