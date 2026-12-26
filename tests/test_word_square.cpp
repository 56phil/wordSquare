/*******************************************************************************
 test_word_square.cpp
 word-square

 Unit tests for word validation, scoring, solution bookkeeping, serialization,
 storage round trips, and the tiny solver search. No ncurses interaction and no
 full-corpus search.
*******************************************************************************/

#include "word_square.hpp"

#include <boost/archive/text_iarchive.hpp>
#include <boost/archive/text_oarchive.hpp>
#include <boost/serialization/unordered_set.hpp>
#include <boost/serialization/vector.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

using namespace word_square;
using namespace std::chrono;

std::filesystem::path uniquePath(const std::string& stem) {
  static int counter = 0;
  const auto directory =
      std::filesystem::temp_directory_path() / "word_square_tests";
  std::filesystem::create_directories(directory);
  return directory / (stem + "-" + std::to_string(++counter) + ".tmp");
}

class TempFile {
public:
  TempFile(const std::string& stem, const std::string& contents)
      : path_(uniquePath(stem)) {
    std::ofstream out(path_);
    out << contents;
  }
  ~TempFile() {
    std::error_code ignored;
    std::filesystem::remove(path_, ignored);
  }

  TempFile(const TempFile&) = delete;
  TempFile& operator=(const TempFile&) = delete;

  const std::filesystem::path& path() const {
    return path_;
  }

private:
  std::filesystem::path path_;
};

CharFrequencies corpusFrequencies(const std::vector<std::string>& corpus) {
  CharFrequencies frequencies = initialFrequencies();
  for (const auto& text : corpus) {
    augmentFrequencies(frequencies, text);
  }
  return frequencies;
}

WordList makeWords(const std::vector<std::string>& texts,
                   const CharFrequencies& frequencies) {
  WordList words;
  for (const auto& text : texts) {
    Word word(text);
    word.setScore(frequencies);
    words.push_back(word);
  }
  return words;
}

} // namespace

TEST_CASE("Word accepts five unique printable letters", "[word]") {
  const Word word("abcde");
  CHECK(word.text() == "abcde");
  CHECK(word.score() == 0);
}

TEST_CASE("Word rejects malformed input", "[word]") {
  CHECK_THROWS_AS(Word("abcd"), DataValidationException);
  CHECK_THROWS_AS(Word("abcdef"), DataValidationException);
  CHECK_THROWS_AS(Word("aabcd"), DataValidationException);
  CHECK_THROWS_AS(Word("abc\te"), DataValidationException);
  CHECK_THROWS_AS(Word(""), DataValidationException);
}

TEST_CASE("Word scores from letter frequencies", "[word][score]") {
  const CharFrequencies frequencies = corpusFrequencies({"abcde", "abcdf"});
  CHECK(frequencies.at('a') == 2);
  CHECK(frequencies.at('f') == 1);
  CHECK(frequencies.at('z') == 0);

  Word word("abcdf");
  word.setScore(frequencies);
  CHECK(word.score() == 9); // a,b,c,d twice plus f once

  word.reset();
  CHECK(word.text().empty());
  CHECK(word.score() == 0);
}

TEST_CASE("initialFrequencies covers the alphabet", "[word][score]") {
  const CharFrequencies frequencies = initialFrequencies();
  CHECK(frequencies.size() == 26);
  CHECK(frequencies.at('a') == 0);
  CHECK(frequencies.at('z') == 0);
}

TEST_CASE("Solution accepts disjoint words only", "[solution]") {
  Solution solution;
  CHECK(solution.isEmpty());
  CHECK_FALSE(solution.isFull());
  CHECK(solution.canAddWord(Word("abcde")));

  solution.addWord(Word("abcde"));
  CHECK_FALSE(solution.canAddWord(Word("abcdf")));
  CHECK(solution.canAddWord(Word("fghij")));

  solution.addWord(Word("fghij"));
  solution.addWord(Word("klmno"));
  solution.addWord(Word("pqrst"));
  CHECK_FALSE(solution.isFull());

  solution.addWord(Word("uvwxy"));
  CHECK(solution.isFull());
  CHECK(solution.size() == 5);
  CHECK(solution.key().size() == 25);
  CHECK_FALSE(solution.canAddWord(Word("bcdef")));
  CHECK_THROWS_AS(solution.addWord(Word("bcdef")), SolutionException);

  solution.removeWord(Word("uvwxy"));
  CHECK_FALSE(solution.isFull());
  CHECK(solution.canAddWord(Word("uvxyz")));

  solution.reset();
  CHECK(solution.isEmpty());
  CHECK(solution.key().empty());
  CHECK(solution.score() == 0);
  CHECK(solution.duration() == 0);
}

TEST_CASE("Solution sums word scores", "[solution][score]") {
  const CharFrequencies frequencies = corpusFrequencies({"abcde", "abcdf"});
  const WordList words = makeWords({"abcde", "abcdf"}, frequencies);

  Solution solution;
  solution.addWord(words.at(0));
  solution.addWord(words.at(1));
  solution.setScore();
  CHECK(solution.score() == words.at(0).score() + words.at(1).score());
  CHECK(solution.score() == 9 + 9); // each word uses four doubled letters
}

TEST_CASE("formatSolution sorts words and reports score and duration",
          "[solution][format]") {
  const CharFrequencies frequencies = corpusFrequencies({"abcde", "fghij"});
  const WordList words = makeWords({"fghij", "abcde"}, frequencies);

  Solution solution;
  solution.addWord(words.at(0));
  solution.addWord(words.at(1));
  solution.setScore();
  solution.setDuration(milliseconds(1234));

  CHECK(solution.duration() == 1234);
  CHECK(solution.formatSolution() ==
        std::to_string(solution.score()) + " abcde fghij 1234\n");
}

TEST_CASE("Words and solutions survive a text archive round trip",
          "[serialization]") {
  const CharFrequencies frequencies = corpusFrequencies({"abcde", "fghij"});
  const WordList words = makeWords({"abcde", "fghij"}, frequencies);

  Solution solution;
  solution.addWord(words.at(0));
  solution.addWord(words.at(1));
  solution.setScore();
  solution.setDuration(milliseconds(42));
  const SolutionList solutions{solution};

  std::stringstream stream;
  {
    boost::archive::text_oarchive archive(stream);
    archive << words;
    archive << solutions;
  }

  WordList restoredWords;
  SolutionList restoredSolutions;
  {
    boost::archive::text_iarchive archive(stream);
    archive >> restoredWords;
    archive >> restoredSolutions;
  }

  REQUIRE(restoredWords.size() == words.size());
  CHECK(restoredWords.at(0).text() == "abcde");
  CHECK(restoredWords.at(1).text() == "fghij");
  CHECK(restoredWords.at(0).score() == words.at(0).score());

  REQUIRE(restoredSolutions.size() == 1);
  CHECK(restoredSolutions.at(0).score() == solution.score());
  CHECK(restoredSolutions.at(0).duration() == 42);
  CHECK(restoredSolutions.at(0).words() == solution.words());
  CHECK(restoredSolutions.at(0).formatSolution() == solution.formatSolution());
}

TEST_CASE("Checkpoints round trip through a file", "[serialization][storage]") {
  const CharFrequencies frequencies = corpusFrequencies({"abcde", "fghij"});
  const WordList words = makeWords({"abcde", "fghij"}, frequencies);

  Solution solution;
  solution.addWord(words.at(0));
  solution.addWord(words.at(1));
  solution.setScore();
  solution.setDuration(milliseconds(5));
  const SolutionList solutions{solution};

  const auto path = uniquePath("checkpoint");
  std::error_code ignored;
  std::filesystem::remove(path, ignored);

  SolutionList emptySolutions;
  WordList emptyWords;
  CHECK_FALSE(loadCheckpoint(path.string(), emptySolutions, emptyWords));

  saveCheckpoint(path.string(), words, solutions);
  CHECK(fileExists(path.string()));

  SolutionList restoredSolutions;
  WordList restoredWords;
  REQUIRE(loadCheckpoint(path.string(), restoredSolutions, restoredWords));
  CHECK(restoredWords.size() == 2);
  CHECK(restoredSolutions.size() == 1);
  CHECK(restoredSolutions.at(0).formatSolution() == solution.formatSolution());

  std::filesystem::remove(path, ignored);
}

TEST_CASE("rebuildKey restores a loaded fingerprint", "[serialization]") {
  const std::vector<std::string> texts{"abcde", "fghij", "klmno", "pqrst",
                                       "uvwxy"};
  const CharFrequencies frequencies = corpusFrequencies(texts);
  const WordList words = makeWords(texts, frequencies);

  Solution solution;
  for (const auto& word : words) {
    solution.addWord(word);
  }
  REQUIRE(solution.isFull());
  const std::string key = solution.key();

  const auto path = uniquePath("checkpoint-key");
  const SolutionList saved{solution};
  saveCheckpoint(path.string(), words, saved);

  SolutionList loaded;
  WordList loadedWords;
  REQUIRE(loadCheckpoint(path.string(), loaded, loadedWords));
  REQUIRE(loaded.size() == 1);
  CHECK(loaded.at(0).key().empty()); // fingerprints are not archived
  loaded.at(0).rebuildKey();
  CHECK(loaded.at(0).key() == key);

  std::error_code ignored;
  std::filesystem::remove(path, ignored);
}

TEST_CASE("readWordsFromStorage keeps unique-letter words",
          "[storage][parse]") {
  const TempFile input("words", "abcde\nAbcdf\nabcde\nbad\n");

  WordList words;
  CharFrequencies frequencies;
  const ReadResult result = readWordsFromStorage(
      input.path().string(), words, frequencies, SortOrder::WordAscending);

  CHECK(result.opened);
  CHECK(result.linesRead == 4);
  REQUIRE(result.rejected.size() == 1);
  CHECK(result.rejected.at(0).first == "bad");

  REQUIRE(words.size() == 2);
  CHECK(words.at(0).text() == "abcde");
  CHECK(words.at(1).text() == "abcdf");
  CHECK(words.at(0).score() == 17); // a,b,c,d counted four times, e twice
  CHECK(words.at(1).score() == 16); // a,b,c,d counted four times, f once
  CHECK(frequencies.at('a') == 4);  // "bad" still feeds the frequency map
}

TEST_CASE("readWordsFromStorage sorts by score", "[storage][parse]") {
  const TempFile input("sorted", "abcde\nabcdf\n");

  WordList words;
  CharFrequencies frequencies;
  const ReadResult result = readWordsFromStorage(
      input.path().string(), words, frequencies, SortOrder::ScoreDescending);

  REQUIRE(result.opened);
  REQUIRE(words.size() == 2);
  CHECK(words.at(0).score() >= words.at(1).score());
}

TEST_CASE("readWordsFromStorage reports a missing file", "[storage][parse]") {
  WordList words;
  CharFrequencies frequencies;
  const ReadResult result = readWordsFromStorage(
      (uniquePath("missing")).string(), words, frequencies, SortOrder::None);

  CHECK_FALSE(result.opened);
  CHECK(result.linesRead == 0);
  CHECK(words.empty());
  CHECK(result.rejected.empty());
  CHECK(frequencies.size() == 26);
}

TEST_CASE("sortOrderFromInt maps the documented values", "[sort]") {
  REQUIRE(sortOrderFromInt(0).has_value());
  CHECK(*sortOrderFromInt(0) == SortOrder::None);
  CHECK(*sortOrderFromInt(1) == SortOrder::ScoreAscending);
  CHECK(*sortOrderFromInt(2) == SortOrder::ScoreDescending);
  CHECK(*sortOrderFromInt(3) == SortOrder::WordAscending);
  CHECK(*sortOrderFromInt(4) == SortOrder::WordDescending);
  CHECK_FALSE(sortOrderFromInt(5).has_value());
  CHECK_FALSE(sortOrderFromInt(-1).has_value());
}

TEST_CASE("writeWordsWithoutDupeLetters writes one word per line",
          "[storage]") {
  const CharFrequencies frequencies = corpusFrequencies({"abcde", "fghij"});
  const WordList words = makeWords({"abcde", "fghij"}, frequencies);

  const auto path = uniquePath("dupless");
  REQUIRE(writeWordsWithoutDupeLetters(path.string(), words));

  std::ifstream input(path);
  std::string line;
  std::vector<std::string> lines;
  while (std::getline(input, line)) {
    lines.push_back(line);
  }
  input.close();
  std::error_code ignored;
  std::filesystem::remove(path, ignored);

  REQUIRE(lines.size() == 2);
  CHECK(lines.at(0) == "abcde");
  CHECK(lines.at(1) == "fghij");
  CHECK_FALSE(writeWordsWithoutDupeLetters(
      (uniquePath("no-dir") / "words.txt").string(), words));
}

TEST_CASE("writeResultsToStorage writes formatted solutions", "[storage]") {
  const CharFrequencies frequencies = corpusFrequencies({"abcde", "fghij"});
  const WordList words = makeWords({"abcde", "fghij"}, frequencies);

  Solution solution;
  solution.addWord(words.at(0));
  solution.addWord(words.at(1));
  solution.setScore();
  const SolutionList solutions{solution};

  const auto path = uniquePath("results");
  REQUIRE(writeResultsToStorage(path.string(), solutions));

  std::ifstream input(path);
  std::stringstream buffer;
  buffer << input.rdbuf();
  input.close();
  std::error_code ignored;
  std::filesystem::remove(path, ignored);

  CHECK(buffer.str().find(solution.formatSolution()) != std::string::npos);
}

TEST_CASE("makeLowercase folds ASCII text", "[text]") {
  std::string text("AbC-dE 42");
  makeLowercase(text);
  CHECK(text == "abc-de 42");
}

TEST_CASE("formatDuration renders compact and verbose text", "[format][time]") {
  const steady_clock::time_point start = steady_clock::time_point{};
  const steady_clock::time_point end =
      start + seconds(86'400 + 2 * 3'600 + 3 * 60 + 4);

  std::string text;
  formatDuration(text, start, end);
  CHECK(text == "1d02:03:04");

  formatDuration(text, start, end, true);
  CHECK(text == "Job took 1 day 2 hours 3 minutes and 4 seconds.");

  formatDuration(text, start, start + seconds(1), true);
  CHECK(text == "Job took 1 second.");

  formatDuration(text, start, start, true);
  CHECK(text == "Job took 0 seconds.");
}

TEST_CASE("makeTimestamp produces fixed width stamps", "[format][time]") {
  std::string stamp;
  makeTimestamp(stamp);
  REQUIRE(stamp.size() == 15);
  CHECK(stamp.at(8) == 'T');
  CHECK(stamp.find_first_not_of("0123456789T") == std::string::npos);

  makeTimestamp(stamp, true, false);
  REQUIRE(stamp.size() == 8);
  CHECK(stamp.find_first_not_of("0123456789") == std::string::npos);

  makeTimestamp(stamp, false, true);
  REQUIRE(stamp.size() == 6);
  CHECK(stamp.find_first_not_of("0123456789") == std::string::npos);
}

TEST_CASE("prependFilenameWithTimestamp keeps directories", "[format]") {
  std::string path("words.txt");
  prependFilenameWithTimestamp("20240102T030405", path);
  CHECK(path == "20240102T030405-words.txt");

  path = "/tmp/out/words.txt";
  prependFilenameWithTimestamp("20240102T030405", path);
  CHECK(path == "/tmp/out/20240102T030405-words.txt");
}

TEST_CASE("recursiveSearch finds the single five-word grid", "[search]") {
  const std::vector<std::string> texts{"abcde", "fghij", "klmno",
                                       "pqrst", "uvwxy", "abcdf"};
  const CharFrequencies frequencies = corpusFrequencies(texts);
  const WordList words = makeWords(texts, frequencies);

  Solution current;
  SolutionList solutions;
  KeySet keys;
  int reported = 0;
  recursiveSearch(words, current, solutions, keys, steady_clock::now(),
                  [&reported](const Solution&) { ++reported; });

  REQUIRE(solutions.size() == 1);
  CHECK(reported == 1);
  CHECK(solutions.at(0).size() == 5);

  const std::string& key = solutions.at(0).key();
  REQUIRE(key.size() == 25);
  for (const char letter : std::string("abcdefghijklmnopqrstuvwxy")) {
    CHECK(key.find(letter) != std::string::npos);
  }
  for (auto c : key) {
    CHECK(key.find(c) == key.rfind(c));
  }
  CHECK(keys.size() == 1);
  CHECK(current.isEmpty());
}

TEST_CASE("recursiveSearch needs five disjoint words", "[search]") {
  const std::vector<std::string> texts{"abcde", "fghij", "klmno", "pqrst"};
  const CharFrequencies frequencies = corpusFrequencies(texts);
  const WordList words = makeWords(texts, frequencies);

  Solution current;
  SolutionList solutions;
  KeySet keys;
  recursiveSearch(words, current, solutions, keys, steady_clock::now());

  CHECK(solutions.empty());
  CHECK(keys.empty());
}
