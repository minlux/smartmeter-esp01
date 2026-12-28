# The following lines of boilerplate have to be in your project's
# CMakeLists in this exact order for cmake to work correctly
cmake_minimum_required(VERSION 3.25)

# (Not part of the boilerplate)
# This example uses an extra component for common functions such as Wi-Fi and Ethernet connection.
# set(EXTRA_COMPONENT_DIRS $ENV{IDF_PATH}/examples/common_components/protocol_examples_common)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)


# Version is defined here — single source of truth.
# Must be set BEFORE project() so main/CMakeLists.txt can use the variables
# in target_compile_definitions (component subdirs are processed during the
# include above, before project() would otherwise set PROJECT_VERSION_*).
set(APP_VERSION_MAJOR   1)
set(APP_VERSION_MINOR   0)
set(APP_VERSION_RELEASE 0)
set(APP_VERSION_BUILD   0)

project(
    smartmeter              # project name
    VERSION ${APP_VERSION_MAJOR}.${APP_VERSION_MINOR}.${APP_VERSION_RELEASE}.${APP_VERSION_BUILD}
    LANGUAGES C CXX ASM     # used languages
)

# Signed image for OTA updates: build/smartmeter.signed.bin (see sign_firmware.py)
idf_build_get_property(python PYTHON)
add_custom_target(signed_project_binary ALL
    COMMAND ${python} ${CMAKE_SOURCE_DIR}/sign_firmware.py ${CMAKE_BINARY_DIR}/${PROJECT_BIN}
    VERBATIM
)
add_dependencies(signed_project_binary gen_project_binary)

#cmake_policy(SET CMP0115 OLD)   #suppress warning


#add_subdirectory(main)         #this is added automatically
#add_subdirectory(components)   #this is added automatically
#add_subdirectory(dev/bla)      #template

