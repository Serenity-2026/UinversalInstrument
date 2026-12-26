cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME UinversalInstrument)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)
# 收集 Freertos 顶层的内核源码,让构建系统在后续构建时重新检查匹配结果.
file(GLOB freertos_sources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Freertos/*.c"
)
# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE    
    # Add user sources here
    Core/Src/KeyTask.c
    Core/Src/SignalGenerator.c
    Core/Src/WaveformCapture.c
    Drivers/Key/Src/Key.c
    Drivers/Dmm/Src/Dmm.c
    Drivers/LCD/Src/LCD.c
    Drivers/LCD/Src/RunModePanel.c
    Drivers/LCD/Src/ScalePanel.c
    Drivers/LCD/Src/CursorPanel.c
    Drivers/LCD/Src/WaveformDisplay.c
    Drivers/LCD/Src/GeneratorPanel.c
    Core/Src/MonitorTask.c
    Core/Src/PrintUtil.c
    Core/Src/BuzzerTask.c
    Core/Src/LCDTask.c
    Core/Src/GateKeeperTask.c

    ${freertos_sources}
    Freertos/portable/ARM_CM3/port.c
    Freertos/portable/MemMang/heap_4.c
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
    Core/Inc
    Drivers/Key/Inc
    Drivers/Dmm/Inc
    Drivers/LCD/Inc
    Freertos/Include
    Freertos/portable/ARM_CM3
)
# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
)
target_link_options(${CMAKE_PROJECT_NAME} PRIVATE -u _printf_float)
add_custom_command(TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
    COMMAND "${CMAKE_SIZE}" -B "$<TARGET_FILE:${CMAKE_PROJECT_NAME}>"
    COMMENT "Print firmware section sizes"
    VERBATIM
)
