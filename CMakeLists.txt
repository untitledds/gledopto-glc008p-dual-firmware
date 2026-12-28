# We will always be building Release in order to enable all needed optimizations
# Debug symbols will be still present in the ELF file
SET(CMAKE_BUILD_TYPE Release)

# Prepare the toolchain for Telink 8251/8258 microcontroller
include(cmake/TelinkSDK.cmake)

# Main project settings

CMAKE_MINIMUM_REQUIRED(VERSION 3.8)
PROJECT(z03mmc C)
ENABLE_LANGUAGE(ASM)

FIND_PACKAGE(Python3 COMPONENTS Interpreter)
IF(Python3_Interpreter_FOUND)
    EXECUTE_PROCESS(
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/gen_effects.py
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        RESULT_VARIABLE EFFECT_GEN_RESULT
    )
    IF(NOT EFFECT_GEN_RESULT EQUAL 0)
        MESSAGE(FATAL_ERROR "tools/gen_effects.py failed")
    ENDIF()
ELSE()
    MESSAGE(WARNING "Python3 not found; using committed generated_effects.* / quirk")
ENDIF()

ADD_SUBDIRECTORY(src)
