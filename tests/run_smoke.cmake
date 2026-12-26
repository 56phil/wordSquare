# Bounded end-to-end run of the CLI against tests/data/tiny_words.txt.
# Usage: cmake -DWORD_SQUARE_EXE=... -DWORDS_FILE=... -DWORK_DIR=... -P run_smoke.cmake
file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}")

execute_process(
  COMMAND "${WORD_SQUARE_EXE}"
          --input "${WORDS_FILE}"
          --output "${WORK_DIR}/results.txt"
          --checkpoint "${WORK_DIR}/checkpoint.dat"
  RESULT_VARIABLE rc
  OUTPUT_VARIABLE out
  ERROR_VARIABLE err)

if(NOT rc EQUAL 0)
  message(FATAL_ERROR "word-square exited with ${rc}\n${out}\n${err}")
endif()

foreach(needle
    "Lines read: 8"
    "Validation errors: 2"
    "unique letter words kept: 6"
    "Solutions identified: 1")
  string(FIND "${out}" "${needle}" found)
  if(found EQUAL -1)
    message(FATAL_ERROR "missing '${needle}' in output:\n${out}")
  endif()
endforeach()

file(GLOB results "${WORK_DIR}/*-results.txt")
if(NOT results)
  message(FATAL_ERROR "no results file was written in ${WORK_DIR}")
endif()
