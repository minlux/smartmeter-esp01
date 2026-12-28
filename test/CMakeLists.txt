# Host-Tests fuer die plattformunabhaengigen SML-Module (main/sml), ohne SDK.
#
#   cmake -S test -B build-test && cmake --build build-test && ctest --test-dir build-test --output-on-failure
#
# Aufzeichnungen (Rohdaten, binaer) in test/data/*.bin werden automatisch mitgetestet:
# jede Datei muss mindestens einen gueltigen Frame enthalten, und jeder gueltige Frame
# muss sich parsen lassen.
cmake_minimum_required(VERSION 3.16)
project(smartmeter_test C)

set(CMAKE_C_STANDARD 99)
add_compile_options(-Wall -Wextra -Werror)

set(SML_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../main/sml)

add_executable(test_sml_framer test_sml_framer.c ${SML_DIR}/sml_framer.c)
target_include_directories(test_sml_framer PRIVATE ${SML_DIR})

add_executable(test_sml_parser test_sml_parser.c ${SML_DIR}/sml_parser.c ${SML_DIR}/sml_framer.c)
target_include_directories(test_sml_parser PRIVATE ${SML_DIR})
target_compile_definitions(test_sml_parser PRIVATE TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")

enable_testing()
add_test(NAME sml_framer COMMAND test_sml_framer)
add_test(NAME sml_parser COMMAND test_sml_parser)

file(GLOB DUMPS ${CMAKE_CURRENT_SOURCE_DIR}/data/*.bin)
foreach(dump ${DUMPS})
    get_filename_component(name ${dump} NAME_WE)
    add_test(NAME sml_framer_dump_${name} COMMAND test_sml_framer ${dump})
    add_test(NAME sml_parser_dump_${name} COMMAND test_sml_parser ${dump})
endforeach()
