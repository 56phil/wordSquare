cmake_minimum_required(VERSION 3.20)

project(word_square VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(WORD_SQUARE_WERROR "Treat compiler warnings as errors" OFF)
option(WORD_SQUARE_SANITIZE "Build with AddressSanitizer and UBSan" OFF)

function(enable_project_warnings target)
  if(CMAKE_CXX_COMPILER_ID MATCHES "AppleClang|Clang|GNU")
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
    if(WORD_SQUARE_WERROR)
      target_compile_options(${target} PRIVATE -Werror)
    endif()
  endif()
endfunction()

# --- Dependencies -----------------------------------------------------------

if(APPLE)
  list(APPEND CMAKE_PREFIX_PATH /opt/homebrew)
endif()

if(POLICY CMP0167)
  # Use Boost's own config package instead of the removed FindBoost module.
  cmake_policy(SET CMP0167 NEW)
endif()

find_package(Boost REQUIRED COMPONENTS serialization)
find_package(Curses REQUIRED)

set(WORD_SQUARE_PLATFORM_LIBRARIES ${CURSES_LIBRARIES})
if(APPLE)
  find_library(APPLICATION_SERVICES_FRAMEWORK ApplicationServices REQUIRED)
  list(APPEND WORD_SQUARE_PLATFORM_LIBRARIES
    ${APPLICATION_SERVICES_FRAMEWORK})
endif()

if(WORD_SQUARE_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

# --- Targets ----------------------------------------------------------------

add_library(word_square_core STATIC src/word_square.cpp)
target_include_directories(word_square_core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(word_square_core PUBLIC Boost::serialization)
enable_project_warnings(word_square_core)

add_executable(word-square src/main.cpp)
target_include_directories(word-square PRIVATE ${CURSES_INCLUDE_DIRS})
target_link_libraries(word-square PRIVATE
  word_square_core ${WORD_SQUARE_PLATFORM_LIBRARIES})
enable_project_warnings(word-square)

include(GNUInstallDirs)
install(TARGETS word-square RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# --- Tests ------------------------------------------------------------------

include(CTest)
if(BUILD_TESTING)
  # A prebuilt Catch2 is used normally. Sanitizer builds compile Catch2 from
  # source instead: a system Catch2 that was built without ASan produces
  # spurious container-overflow reports when its vectors are copied.
  if(NOT WORD_SQUARE_SANITIZE)
    find_package(Catch2 3 QUIET)
  endif()
  if(NOT Catch2_FOUND)
    include(FetchContent)
    FetchContent_Declare(Catch2
      GIT_REPOSITORY https://github.com/catchorg/Catch2.git
      GIT_TAG v3.8.1)
    FetchContent_MakeAvailable(Catch2)
  endif()

  add_executable(word_square_tests tests/test_word_square.cpp)
  target_link_libraries(word_square_tests PRIVATE
    word_square_core Catch2::Catch2WithMain)
  enable_project_warnings(word_square_tests)

  include(Catch)
  catch_discover_tests(word_square_tests)

  add_test(NAME cli_help COMMAND word-square --help)
  set_tests_properties(cli_help PROPERTIES
    PASS_REGULAR_EXPRESSION "Usage: .*--checkpoint")

  add_test(NAME cli_unknown_argument COMMAND word-square --no-such-flag)
  set_tests_properties(cli_unknown_argument PROPERTIES WILL_FAIL TRUE)

  add_test(NAME cli_bad_sort_order COMMAND word-square --sort 9)
  set_tests_properties(cli_bad_sort_order PROPERTIES WILL_FAIL TRUE)

  add_test(NAME cli_sort_wants_value COMMAND word-square --sort)
  set_tests_properties(cli_sort_wants_value PROPERTIES WILL_FAIL TRUE)

  add_test(NAME cli_missing_input
    COMMAND word-square --input ${CMAKE_CURRENT_BINARY_DIR}/no-such-words.txt)
  set_tests_properties(cli_missing_input PROPERTIES
    PASS_REGULAR_EXPRESSION "no-such-words.txt did not open")

  add_test(NAME cli_tiny_search
    COMMAND ${CMAKE_COMMAND}
      -DWORD_SQUARE_EXE=$<TARGET_FILE:word-square>
      -DWORDS_FILE=${CMAKE_CURRENT_SOURCE_DIR}/tests/data/tiny_words.txt
      -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/smoke
      -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_smoke.cmake)
endif()

# --- Tooling ----------------------------------------------------------------

set(FORMAT_SOURCES
  ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/word_square.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/word_square.hpp
  ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_word_square.cpp)

find_program(CLANG_FORMAT_EXE NAMES clang-format
  HINTS /opt/homebrew/opt/llvm/bin)
if(CLANG_FORMAT_EXE)
  add_custom_target(format
    COMMAND ${CLANG_FORMAT_EXE} -i ${FORMAT_SOURCES}
    COMMENT "Formatting C++ sources")
  add_custom_target(format-check
    COMMAND ${CLANG_FORMAT_EXE} --dry-run --Werror ${FORMAT_SOURCES}
    COMMENT "Checking C++ formatting")
endif()

find_program(CLANG_TIDY_EXE NAMES clang-tidy
  HINTS /opt/homebrew/opt/llvm/bin)
if(CLANG_TIDY_EXE)
  add_custom_target(tidy
    COMMAND ${CLANG_TIDY_EXE} -p ${CMAKE_BINARY_DIR} --quiet
      ${CMAKE_CURRENT_SOURCE_DIR}/src/word_square.cpp
      ${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Running clang-tidy"
    USES_TERMINAL)
endif()
