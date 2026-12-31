cmake_minimum_required(VERSION 3.20)

if(CMAKE_VERSION VERSION_GREATER_EQUAL "4.0")
  set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
endif()

set(ENABLE_CJSON_TEST OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

include(FetchContent)

FetchContent_Declare(
  cJSON
  GIT_REPOSITORY https://github.com/DaveGamble/cJSON.git
  GIT_TAG v1.7.18
)
FetchContent_MakeAvailable(cJSON)

add_library(engine_core
  src/protocol.c
  src/scanner.c
  src/search.c
  src/analyzer.c
  src/duplicate.c
  src/scheduler.c
  src/process_manager.c
  src/thread_manager.c
  src/aggregator.c
  src/cancel.c
  src/platform/platform_${CMAKE_SYSTEM_NAME}.c
)

target_include_directories(engine_core PUBLIC include PRIVATE "${cjson_SOURCE_DIR}")
target_compile_features(engine_core PUBLIC c_std_11)
target_link_libraries(engine_core PUBLIC cjson)

if(MSVC)
  target_compile_options(engine_core PRIVATE /W4)
else()
  target_compile_options(engine_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ThreadSanitizer : detecte les acces concurrents mal proteges entre threads.
# CORRECTION : il etait active en permanence sous Linux. Il ralentit beaucoup
# le moteur, et les tests (lies a engine_core sans l'option de lien) ne
# compilaient plus. Il est maintenant optionnel, a activer pour deboguer :
#   cmake -S . -B build-tsan -DPFIE_TSAN=ON
option(PFIE_TSAN "Compiler avec ThreadSanitizer (Linux, debogage)" OFF)
if(PFIE_TSAN AND UNIX AND NOT APPLE)
    # PUBLIC : les tests et file_engine, lies a engine_core, recoivent aussi l'option.
    target_compile_options(engine_core PUBLIC -fsanitize=thread -g)
    target_link_options(engine_core PUBLIC -fsanitize=thread)
endif()

add_executable(file_engine src/main.c)
target_compile_features(file_engine PUBLIC c_std_11)
target_link_libraries(file_engine PRIVATE engine_core)

if(MSVC)
  target_compile_options(file_engine PRIVATE /W4)
else()
  target_compile_options(file_engine PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(test_protocol tests/test_protocol.c)
target_link_libraries(test_protocol PRIVATE engine_core)

add_test(NAME protocol COMMAND test_protocol)

add_executable(test_scanner tests/test_scanner.c)
target_link_libraries(test_scanner PRIVATE engine_core)
target_compile_definitions(test_scanner PRIVATE FIXTURES_DIR="${PROJECT_SOURCE_DIR}/tests/fixtures")
add_test(NAME scanner COMMAND test_scanner)

add_executable(test_search tests/test_search.c)
target_link_libraries(test_search PRIVATE engine_core)
target_compile_definitions(test_search PRIVATE FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures")
add_test(NAME search COMMAND test_search)

# Test du drapeau d'annulation (commande "cancel").
add_executable(test_cancel tests/test_cancel.c)
target_link_libraries(test_cancel PRIVATE engine_core)
add_test(NAME cancel COMMAND test_cancel)

# Test du scheduler (repartition des fichiers entre processus).
# Chaque test doit avoir un nom de cible et un nom de test uniques.
add_executable(test_scheduler tests/test_scheduler.c)
target_link_libraries(test_scheduler PRIVATE engine_core)
add_test(NAME scheduler COMMAND test_scheduler)

# Test de la couche platform (processus ouvriers et tuyaux).
add_executable(test_platform tests/test_platform.c)
target_link_libraries(test_platform PRIVATE engine_core)
add_test(NAME platform COMMAND test_platform)

# Tests ajoutes sur main (doublons et analyse).
add_executable(test_duplicate tests/test_duplicate.c)
target_link_libraries(test_duplicate PRIVATE engine_core)
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/test-tmp/duplicate")
target_compile_definitions(test_duplicate PRIVATE TEST_TMP_DIR="${CMAKE_BINARY_DIR}/test-tmp/duplicate" )
add_test(NAME duplicate COMMAND test_duplicate)

add_executable(test_analyzer tests/test_analyzer.c)
target_link_libraries(test_analyzer PRIVATE engine_core)
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/test-tmp/analyzer")
target_compile_definitions(test_analyzer PRIVATE TEST_TMP_DIR="${CMAKE_BINARY_DIR}/test-tmp/analyzer" )
add_test(NAME analyzer COMMAND test_analyzer)

add_executable(test_thread_manager tests/test_thread_manager.c)
target_link_libraries(test_thread_manager PRIVATE engine_core)
add_test(NAME thread_manager COMMAND test_thread_manager)

add_executable(test_aggregator tests/test_aggregator.c)
target_link_libraries(test_aggregator PRIVATE engine_core)
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/test-tmp/aggregator")
target_compile_definitions(test_aggregator PRIVATE TEST_TMP_DIR="${CMAKE_BINARY_DIR}/test-tmp/aggregator")
add_test(NAME aggregator COMMAND test_aggregator)

# Test du process manager : vrais processus ouvriers (relances avec --worker
# sous Windows, crees par fork sous Linux). Memes resultats qu'avec les threads seuls.
add_executable(test_process_manager tests/test_process_manager.c)
target_link_libraries(test_process_manager PRIVATE engine_core)
target_compile_definitions(test_process_manager PRIVATE FIXTURES_DIR="${PROJECT_SOURCE_DIR}/tests/fixtures")
add_test(NAME process_manager COMMAND test_process_manager)
