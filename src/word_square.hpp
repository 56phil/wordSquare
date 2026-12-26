/*******************************************************************************
 word_square.hpp
 word-square

 Words, solutions, and checkpoint storage for the unique-character word grid
 search. The command line front end in main.cpp drives these building blocks;
 tests/test_word_square.cpp exercises them without touching ncurses or running
 a full search.
*******************************************************************************/

#ifndef WORD_SQUARE_WORD_SQUARE_HPP
#define WORD_SQUARE_WORD_SQUARE_HPP

#include <boost/serialization/access.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace word_square {

// Number of letters in a word and of words in a solution.
constexpr int solutionSize = 5;

using Count = unsigned long;
using CharFrequencies = std::unordered_map<int, Count>;
using WordList = std::vector<class Word>;
using SolutionList = std::vector<class Solution>;
using KeySet = std::unordered_set<std::string>;

class DataValidationException : public std::runtime_error {
public:
  explicit DataValidationException(const std::string& message)
      : std::runtime_error(message) {}
};

class SolutionException : public std::runtime_error {
public:
  explicit SolutionException(const std::string& message)
      : std::runtime_error(message) {}
};

/*******************************************************************************
 Word: one validated five-letter word with a frequency score.
*******************************************************************************/
class Word {
public:
  Word() = default;
  explicit Word(std::string text);
  ~Word() = default;

  [[nodiscard]] const std::string& text() const {
    return text_;
  }
  [[nodiscard]] int score() const {
    return score_;
  }

  // Sum of the letter frequencies of this word's letters.
  void setScore(const CharFrequencies& frequencies);

  void reset() {
    text_.clear();
    score_ = 0;
  }

  bool operator==(const Word& other) const {
    return text_ == other.text_ && score_ == other.score_;
  }
  bool operator!=(const Word& other) const {
    return !(*this == other);
  }
  bool operator<(const Word& other) const {
    if (text_ != other.text_) {
      return text_ < other.text_;
    }
    return score_ < other.score_;
  }

private:
  friend class boost::serialization::access;
  template <class Archive>
  void serialize(Archive& ar, const unsigned int /*version*/) {
    ar & text_;
    ar & score_;
  }

  std::string text_;
  int score_ = 0;
};

struct WordHash {
  std::size_t operator()(const Word& word) const noexcept;
};

using WordSet = std::unordered_set<Word, WordHash>;

/*******************************************************************************
 Solution: up to five words whose letters are all distinct.
*******************************************************************************/
class Solution {
public:
  Solution() = default;
  ~Solution() = default;

  [[nodiscard]] bool canAddWord(const Word& word) const;
  [[nodiscard]] bool isEmpty() const {
    return words_.empty();
  }
  [[nodiscard]] bool isFull() const {
    return words_.size() == static_cast<std::size_t>(solutionSize);
  }
  [[nodiscard]] std::size_t size() const {
    return words_.size();
  }

  [[nodiscard]] const WordSet& words() const {
    return words_;
  }
  [[nodiscard]] int score() const {
    return score_;
  }
  [[nodiscard]] Count duration() const {
    return duration_;
  }
  [[nodiscard]] const std::string& key() const {
    return key_;
  }

  void addWord(const Word& word);
  void removeWord(const Word& word);

  // Total score of the words currently in the solution.
  void setScore();
  // Elapsed milliseconds recorded for the solution.
  void setDuration(std::chrono::steady_clock::duration elapsed);
  // "<score> <word>... <milliseconds>" with the words sorted.
  [[nodiscard]] std::string formatSolution() const;

  // Recomputes the fingerprint from the words already in the solution.
  void rebuildKey();

  void reset();

private:
  friend class boost::serialization::access;
  template <class Archive>
  void serialize(Archive& ar, const unsigned int /*version*/) {
    ar & words_;
    ar & score_;
    ar & duration_;
  }

  WordSet words_;
  int score_ = 0;
  Count duration_ = 0;
  std::string key_;
  std::unordered_set<int> letters_;
};

/*******************************************************************************
 Sorting of a word list.
*******************************************************************************/
enum class SortOrder : std::uint8_t {
  None = 0,
  ScoreAscending = 1,
  ScoreDescending = 2,
  WordAscending = 3,
  WordDescending = 4
};

std::optional<SortOrder> sortOrderFromInt(int value);

// Fills every lowercase letter with a zero count.
CharFrequencies initialFrequencies();

void makeLowercase(std::string& text);
void augmentFrequencies(CharFrequencies& frequencies, const std::string& text);

/*******************************************************************************
 Reading and writing.
*******************************************************************************/
struct ReadResult {
  bool opened = false;
  int linesRead = 0;
  // Rejected words with the validation message for each.
  std::vector<std::pair<std::string, std::string>> rejected;
};

// Reads whitespace-separated words, keeps the valid ones, scores them, and
// sorts them by `order`.
ReadResult readWordsFromStorage(const std::string& path, WordList& words,
                                CharFrequencies& frequencies, SortOrder order);

// Writes one word per line; false when the file cannot be opened.
bool writeWordsWithoutDupeLetters(const std::string& path,
                                  const WordList& words);

// Writes one formatted solution per line; false when the file cannot be opened.
bool writeResultsToStorage(const std::string& path,
                           const SolutionList& solutions);

bool fileExists(const std::string& path);
void saveCheckpoint(const std::string& path, const WordList& words,
                    const SolutionList& solutions);
// True when a checkpoint was read into `solutions` and `words`.
bool loadCheckpoint(const std::string& path, SolutionList& solutions,
                    WordList& words);

/*******************************************************************************
 Search.
*******************************************************************************/
using SolutionSink = std::function<void(const Solution&)>;

// Depth-first search for five words with 25 distinct letters. `startTime` is
// the reference point for each solution's duration; every new solution is
// appended to `solutions` and passed to `sink`.
void recursiveSearch(const WordList& words, Solution& current,
                     SolutionList& solutions, KeySet& keys,
                     std::chrono::steady_clock::time_point startTime,
                     const SolutionSink& sink = {});

/*******************************************************************************
 Formatting helpers.
*******************************************************************************/
void formatDuration(std::string& text,
                    std::chrono::steady_clock::time_point start,
                    std::chrono::steady_clock::time_point end,
                    bool fancy = false);

// "YYYYMMDDTHHMMSS" (or a subset of date and time).
void makeTimestamp(std::string& text, bool doDate = true, bool doTime = true);

// Inserts a timestamp before the file name part of a path.
void prependFilenameWithTimestamp(const std::string& timestamp,
                                  std::string& path);

} // namespace word_square

#endif // WORD_SQUARE_WORD_SQUARE_HPP
