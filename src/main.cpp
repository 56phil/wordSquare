/*******************************************************************************
 main.cpp
 word-square

 Command line front end for the unique-character word grid search. It reads a
 list of five-letter words, scores them by letter frequency, searches for five
 words that use 25 distinct letters, and writes the solutions out.

 The search itself lives in word_square.cpp; this file owns argument parsing,
 progress output, checkpointing, and result storage.
*******************************************************************************/

#include "word_square.hpp"

#ifdef __APPLE__
#include <ApplicationServices/ApplicationServices.h>
#endif
#include <array>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <ncurses.h>
#include <string>
#include <unistd.h>

using namespace std::chrono;
using namespace word_square;

namespace {

const char* const defaultInputPath("/Users/prh/code/txt/td/words.txt");
const char* const defaultCheckpointPath("checkpoint.dat");

struct Options {
  SortOrder sortOrder = SortOrder::None;
  std::string inputPath = defaultInputPath;
  std::string outputPath; // empty means "<timestamp>results.txt"
  std::string duplessPath;
  std::string checkpointPath = defaultCheckpointPath;
};

/*******************************************************************************
 printUsage
 *******************************************************************************/
void printUsage(std::ostream& out, const char* program) {
  out << "Usage: " << program << " [options]\n"
      << "\n"
      << "Reads five-letter words, keeps those with unique letters, and looks\n"
      << "for groups of five words whose 25 letters are all different. Every\n"
      << "solution is printed and written to the results file.\n"
      << "\n"
      << "  -s, --sort N         word order: 0 none, 1 score ascending,\n"
      << "                       2 score descending, 3 word ascending,\n"
      << "                       4 word descending (default 0)\n"
      << "  -i, --input FILE     word list to read (default "
      << defaultInputPath << ")\n"
      << "  -o, --output FILE    results file (default "
         "<timestamp>results.txt)\n"
      << "  -d, --dupless FILE   write the kept words to FILE\n"
      << "  -c, --checkpoint F   checkpoint file (default "
      << defaultCheckpointPath << ")\n"
      << "  -h, --help           show this help and exit\n";
}

/*******************************************************************************
 parseInteger
 *******************************************************************************/
bool parseInteger(const std::string& text, int& value) {
  const char* first = text.data();
  const char* last = first + text.size();
  auto result = std::from_chars(first, last, value);
  return result.ec == std::errc() && result.ptr == last;
}

/*******************************************************************************
 printSortOrder
 *******************************************************************************/
void printSortOrder(const std::string& timestamp, SortOrder order) {
  switch (order) {
  case SortOrder::ScoreAscending:
    std::cout << timestamp << " \tAscendiing by score.\n";
    break;
  case SortOrder::ScoreDescending:
    std::cout << timestamp << " \tDescending by score.\n";
    break;
  case SortOrder::WordAscending:
    std::cout << timestamp << " \tAscendiing by content.\n";
    break;
  case SortOrder::WordDescending:
    std::cout << timestamp << " \tDescending by content.\n";
    break;
  case SortOrder::None:
    std::cout << timestamp << " \tNo sorting performed.\n";
    break;
  }
}

/*******************************************************************************
 readOptions
 *******************************************************************************/
bool readOptions(int argc, char** argv, Options& options) {
  bool endOfOptions = false;
  auto needValue = [&](int& index, std::string& value) {
    if (index + 1 >= argc) {
      return false;
    }
    value = argv[++index];
    return true;
  };

  for (int i = 1; i < argc; ++i) {
    const std::string argument = argv[i];
    if (!endOfOptions && argument == "--") {
      endOfOptions = true;
      continue;
    }
    if (endOfOptions || argument.empty() || argument.front() != '-') {
      std::cerr << "Unexpected argument: " << argument << '\n';
      return false;
    }
    if (argument == "-h" || argument == "--help") {
      printUsage(std::cout, argv[0]);
      std::exit(0);
    }

    std::string value;
    if (argument == "-s" || argument == "--sort") {
      int sortValue = 0;
      if (!needValue(i, value) || !parseInteger(value, sortValue)) {
        std::cerr << "Option " << argument << " wants an integer value.\n";
        return false;
      }
      const auto order = sortOrderFromInt(sortValue);
      if (!order) {
        std::cerr << "Sort order must be 0, 1, 2, 3, or 4.\n";
        return false;
      }
      options.sortOrder = *order;
      continue;
    }
    if (argument == "-i" || argument == "--input") {
      if (!needValue(i, options.inputPath)) {
        std::cerr << "Option " << argument << " wants a file name.\n";
        return false;
      }
      continue;
    }
    if (argument == "-o" || argument == "--output") {
      if (!needValue(i, options.outputPath)) {
        std::cerr << "Option " << argument << " wants a file name.\n";
        return false;
      }
      continue;
    }
    if (argument == "-d" || argument == "--dupless") {
      if (!needValue(i, options.duplessPath)) {
        std::cerr << "Option " << argument << " wants a file name.\n";
        return false;
      }
      continue;
    }
    if (argument == "-c" || argument == "--checkpoint") {
      if (!needValue(i, options.checkpointPath)) {
        std::cerr << "Option " << argument << " wants a file name.\n";
        return false;
      }
      continue;
    }

    std::cerr << "Unknown argument: " << argument << '\n';
    return false;
  }
  return true;
}

} // namespace

/********************************************************************************
 main
 gets: argc, argv (options parsed explicitly)
 returns: 0 on success, 2 on a usage error, 42 when no usable words were found
 ********************************************************************************/
int main(int argc, char* argv[]) {
  Options options;
  if (!readOptions(argc, argv, options)) {
    printUsage(std::cerr, argv[0]);
    return 2;
  }

  const auto startTime = steady_clock::now();
  std::string timestamp;
  makeTimestamp(timestamp);
  std::cout << timestamp << " \tStarting search. This will take some time.";

  CharFrequencies freqMap; // frequencies of each letter
  SolutionList solutions;  // all identified solutions
  WordList words;          // valid Word objects from the input file
  KeySet keys;             // solution fingerprints

  std::string outputPath = options.outputPath.empty()
                               ? std::string("results.txt")
                               : options.outputPath;
  prependFilenameWithTimestamp(timestamp, outputPath);

  std::array<char, 1024> cwd{};
  if (getcwd(cwd.data(), cwd.size()) != nullptr) {
    std::cout << "Current working directory: " << cwd.data() << '\n';
  } else {
    std::cout << "getcwd() error\n";
  }

  if (loadCheckpoint(options.checkpointPath, solutions, words)) {
    for (auto& solution : solutions) {
      solution.rebuildKey();
      keys.insert(solution.key());
    }
  } else {
    const ReadResult read = readWordsFromStorage(options.inputPath, words,
                                                 freqMap, options.sortOrder);
    solutions.clear();
    if (read.opened) {
      for (const auto& rejected : read.rejected) {
        std::string errorTimestamp;
        makeTimestamp(errorTimestamp);
        std::cout << "Data validation error: \t" << rejected.first << " \t"
                  << rejected.second << '\n';
      }
      std::string sortTimestamp;
      makeTimestamp(sortTimestamp);
      printSortOrder(sortTimestamp, options.sortOrder);
      std::cout << '\n';
      std::cout.flush();
      std::string summaryTimestamp;
      makeTimestamp(summaryTimestamp);
      std::cout << summaryTimestamp << " \tLines read: " << read.linesRead
                << " \tValidation errors: " << read.rejected.size()
                << " \tunique letter words kept: " << words.size() << '\n';
    } else {
      std::string errorTimestamp;
      makeTimestamp(errorTimestamp);
      std::cout << errorTimestamp << " \t" << options.inputPath
                << " did not open.\n";
    }
  }

  if (!options.duplessPath.empty()) {
    std::string duplessPath = options.duplessPath;
    std::string duplessTimestamp;
    makeTimestamp(duplessTimestamp);
    prependFilenameWithTimestamp(duplessTimestamp, duplessPath);
    if (writeWordsWithoutDupeLetters(duplessPath, words)) {
      std::cout << duplessTimestamp << " \t" << words.size()
                << " Strings written to file successfully.\n";
    } else {
      std::cout << duplessTimestamp << " \tFailed to open " << duplessPath
                << ".\n";
    }
  }

  if (words.empty()) {
    return 42;
  }

  Solution currentSolution;
  const auto sink = [&](const Solution& solution) {
    std::string lineTimestamp;
    makeTimestamp(lineTimestamp);
    std::cout << lineTimestamp << std::setw(7) << std::right << solutions.size()
              << ". " << solution.formatSolution();
    std::cout.flush();
    saveCheckpoint(options.checkpointPath, words, solutions);
  };
  recursiveSearch(words, currentSolution, solutions, keys, startTime, sink);

  if (!writeResultsToStorage(outputPath, solutions)) {
    std::string errorTimestamp;
    makeTimestamp(errorTimestamp);
    std::cout << errorTimestamp << " \tFailed to open " << outputPath << ".\n";
  }

  std::string durationText;
  formatDuration(durationText, startTime, steady_clock::now(), true);
  std::string stopTimestamp;
  makeTimestamp(stopTimestamp);
  std::cout << '\n' << stopTimestamp << " \t" << durationText << '\n';

  std::string summaryTimestamp;
  makeTimestamp(summaryTimestamp);
  std::cout << summaryTimestamp
            << " \tString search complete. Solutions identified: "
            << solutions.size() << ".";
  std::cout.flush();
  return 0;
}
