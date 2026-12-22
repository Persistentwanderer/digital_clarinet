cmake_minimum_required(VERSION 3.16)
project(clarinet_dsp VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CLARINET_BUILD_AUDITION "Build real-time miniaudio playback app" ON)
option(CLARINET_ENABLE_SANITIZERS "Enable ASan + UBSan for Debug/Test builds" OFF)
option(CLARINET_TARGET_T113_NEON "Enable ARMv7-A Cortex-A7 NEON tuning for Allwinner T113-S3" OFF)

# --- Core allocation-free DSP static library ---
add_library(clarinet_dsp STATIC
    src/clarinet_model.cpp
)
target_include_directories(clarinet_dsp PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_compile_options(clarinet_dsp PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic>
)

if(CLARINET_TARGET_T113_NEON)
    target_compile_options(clarinet_dsp PUBLIC
        -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -O3 -ffast-math
    )
endif()

if(CLARINET_ENABLE_SANITIZERS)
    target_compile_options(clarinet_dsp PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(clarinet_dsp PUBLIC -fsanitize=address,undefined)
endif()

# --- Offline WAV regression tests & CPU benchmark ---
enable_testing()
add_executable(clarinet_offline_test
    tests/offline_test.cpp
)
target_link_libraries(clarinet_offline_test PRIVATE clarinet_dsp)
add_test(NAME clarinet_offline_wav_tests COMMAND clarinet_offline_test ${CMAKE_CURRENT_BINARY_DIR}/wav_out)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/wav_out)

# --- Real-time macOS / Linux miniaudio audition app ---
if(CLARINET_BUILD_AUDITION)
    set(MINIAUDIO_LOCAL_HEADER "${CMAKE_CURRENT_SOURCE_DIR}/third_party/miniaudio.h")
    if(EXISTS "${MINIAUDIO_LOCAL_HEADER}")
        set(MINIAUDIO_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
    else()
        include(FetchContent)
        FetchContent_Declare(
            miniaudio
            GIT_REPOSITORY https://github.com/mackron/miniaudio.git
            GIT_TAG        0.11.21
            GIT_SHALLOW    TRUE
        )
        FetchContent_MakeAvailable(miniaudio)
        set(MINIAUDIO_INCLUDE_DIR "${miniaudio_SOURCE_DIR}")
    endif()

    add_executable(clarinet_audition
        apps/audition_main.cpp
    )
    target_include_directories(clarinet_audition PRIVATE "${MINIAUDIO_INCLUDE_DIR}")
    target_link_libraries(clarinet_audition PRIVATE clarinet_dsp)

    if(APPLE)
        find_library(COREAUDIO_LIB CoreAudio REQUIRED)
        find_library(AUDIOUNIT_LIB AudioUnit REQUIRED)
        find_library(COREFOUNDATION_LIB CoreFoundation REQUIRED)
        target_link_libraries(clarinet_audition PRIVATE
            ${COREAUDIO_LIB} ${AUDIOUNIT_LIB} ${COREFOUNDATION_LIB}
        )
    elseif(UNIX)
        find_package(Threads REQUIRED)
        target_link_libraries(clarinet_audition PRIVATE Threads::Threads dl m)
    endif()

    if(CLARINET_TARGET_T113_NEON)
        set_target_properties(clarinet_audition PROPERTIES OUTPUT_NAME "clarinet-dsp")
    endif()
    install(TARGETS clarinet_audition RUNTIME DESTINATION bin)
endif()
