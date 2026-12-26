# C++ Program: Unique Character Grid

This C++ program generates a 5x5 grid with 25 unique characters using words
from a text file. It finds groups of five five-letter words where all 25
letters are different, scores each word by the frequency of its letters in the
input file, and writes the solutions out in a formatted manner.

## Requirements

| Tool | Version | Notes |
| --- | --- | --- |
| C++ compiler | C++20 | `clang++` or `g++` |
| [Boost](https://www.boost.org/) | 1.7x+ | `serialization` component; `brew install boost` |
| Curses | system | `libcurses` from the SDK; `apt install libncurses-dev` on Linux |
| CMake | 3.20+ | `brew install cmake` |
| Ninja | any | used by the presets; `brew install ninja` |
| [Catch2](https://github.com/catchorg/Catch2) | 3.x | optional: fetched automatically when not installed |
| `clang-format`, `clang-tidy` | any | optional: enable the format/tidy targets |

On Apple systems the front end also links the `ApplicationServices`
framework; on other platforms that framework is skipped. Boost's
`serialization` library is the only compiled dependency.

## Build and run

```sh
cmake --preset release
cmake --build --preset release
./build/release/word-square --input words.txt --output solutions.txt
```

`--input` defaults to `/Users/prh/code/txt/td/words.txt`; the original
hard-coded default is kept. A timestamp is inserted before the file name of
every output file, so `--output solutions.txt` writes
`<timestamp>-solutions.txt` in the current directory.

```sh
word-square [options]

  -s, --sort N         word order: 0 none, 1 score ascending, 2 score
                       descending, 3 word ascending, 4 word descending (0)
  -i, --input FILE     word list to read
  -o, --output FILE    results file (default <timestamp>results.txt)
  -d, --dupless FILE   write the kept words to FILE
  -c, --checkpoint F   checkpoint file (default checkpoint.dat)
  -h, --help           show this help and exit
```

Each solution is printed as it is found and appended to the results file. A
checkpoint is saved after every solution; the next run resumes from it when the
file exists. The process exits with status 0 on success, 2 on a usage error, and
42 when the input file yields no usable words.

Presets are defined in `CMakePresets.json`:

| Preset | Purpose |
| --- | --- |
| `debug` | `-g`, no optimisation |
| `release` | `-O3` (CMake default release flags) |
| `asan` | debug with AddressSanitizer and UBSan |
| `ci` | release with warnings as errors |

Without Ninja, configure a single directory by hand:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/word-square --input words.txt
```

## Tests

[`Catch2`](https://github.com/catchorg/Catch2) v3 drives the unit tests. CMake
uses an installed copy when available and otherwise fetches v3.8.1. Sanitizer
builds always compile Catch2 from source, because a prebuilt Catch2 that was
not instrumented with ASan reports spurious container-overflow errors.

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

The suite covers word validation, frequency scoring, solution bookkeeping, the
result formatting, `Boost.Serialization` round trips for words, solutions, and
checkpoints, fingerprint rebuilding after a restore, word-list parsing and
sorting from a temporary file, duration and timestamp formatting, and a
five-word search over a tiny in-memory list. No test opens ncurses, touches the
real word corpus, or runs a full search.

The sanitizer preset runs the same suite under ASan/UBSan:

```sh
cmake --preset asan
cmake --build --preset asan
ctest --preset asan
```

## Tooling

| Command | Effect |
| --- | --- |
| `cmake --build --preset debug --target format` | rewrite sources with `.clang-format` |
| `cmake --build --preset debug --target format-check` | fail on unformatted sources |
| `cmake --build --preset debug --target tidy` | run `.clang-tidy` over `src/` |

The format and tidy targets are only created when `clang-format` and
`clang-tidy` are found. Homebrew's LLVM is keg-only, so its tools live in
`/opt/homebrew/opt/llvm/bin`; CMake looks there as well.

`.editorconfig`, `.clang-format` and `.clang-tidy` keep editors and CI
consistent.

## Editor support

CMake writes `compile_commands.json` into each preset build directory
(`build/release/compile_commands.json`, ...). Point clangd at it, for example
with a symlink at the repository root:

```sh
ln -sf build/release/compile_commands.json compile_commands.json
```

The symlink is git-ignored, as is the obsolete `compile_flags.txt` that predates
the CMake build.

## Continuous integration

`.github/workflows/ci.yml` runs on every push and pull request on
`macos-latest`: install Boost, Ninja, LLVM and a pinned clang-format, configure
the `ci` preset, build, run `ctest`, check formatting, and run clang-tidy.

## Project layout

```text
CMakeLists.txt          targets, dependencies, tooling targets
CMakePresets.json       debug / release / asan / ci presets
src/
  word_square.hpp       words, solutions, storage, search, formatting
  word_square.cpp
  main.cpp              argument parsing, progress output, checkpointing
tests/
  test_word_square.cpp  unit tests
  run_smoke.cmake       bounded end-to-end run of the CLI
  data/tiny_words.txt   eight-word fixture for that run
.github/workflows/ci.yml
```

## How it works

| Component | Role |
| --- | --- |
| `word_square::Word` | Validates a five-letter word (printable, unique letters) and holds its frequency score. |
| `word_square::Solution` | Keeps up to five words whose letters are disjoint, sums their scores, and formats `"<score> <word>... <milliseconds>"`. |
| `Solution::key()` | The five words sorted and concatenated, so permutations of one grid collapse to a single solution. |
| `readWordsFromStorage` | Reads whitespace-separated words, lowercases them, counts letter frequencies, keeps the valid ones, and sorts the list. |
| `recursiveSearch` | Depth-first search for five words with 25 distinct letters; reports each new solution through a callback. |
| `saveCheckpoint` / `loadCheckpoint` | `Boost.Serialization` text archives of the word list and the solutions. |
| `formatDuration` | `1d02:03:04` or `Job took 1 day 2 hours 3 minutes and 4 seconds.` |

Letter frequencies are counted over every token in the file, including the
tokens that are later rejected, matching the original program.

## Notes

- The search is exhaustive: with a large word list it is effectively unbounded.
  Use a small list, or let a checkpoint accumulate progress across runs.
- Checkpoints store the word list and the solutions; the per-solution
  fingerprints are rebuilt on restore, so a resumed run keeps de-duplicating
  against the solutions it already found.
- Feel free to explore the source code for more details and customization
  options.
