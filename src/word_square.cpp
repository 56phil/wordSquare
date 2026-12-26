/*******************************************************************************
 word_square.cpp
 word-square

 Implementation of the word, solution, storage, and search primitives.
*******************************************************************************/

#include "word_square.hpp"

#include <algorithm>
#include <array>
#include <boost/archive/text_iarchive.hpp>
#include <boost/archive/text_oarchive.hpp>
#include <boost/serialization/unordered_set.hpp>
#include <boost/serialization/vector.hpp>
#include <cctype>
#include <ctime>
#include <fstream>
#include <functional>
#include <iomanip>
#include <sstream>
#include <utility>

namespace word_square {

namespace {

const std::string& alphabet() {
  static const std::string letters("abcdefghijklmnopqrstuvwxyz");
  return letters;
}

} // namespace

/*******************************************************************************
 Word.
*******************************************************************************/
std::size_t WordHash::operator()(const Word& word) const noexcept {
  const std::size_t textHash = std::hash<std::string>()(word.text());
  const std::size_t scoreHash = std::hash<int>()(word.score());
  constexpr std::size_t golden = 0x9e3779b9U;
  return textHash ^ (scoreHash + golden + (textHash << 6U) + (textHash >> 2U));
}

Word::Word(std::string text) {
  if (text.size() != static_cast<std::size_t>(solutionSize)) {
    throw DataValidationException("Must have exactly five letters.");
  }

  std::unordered_set<int> letters;
  for (auto c : text) {
    if (std::isprint(static_cast<unsigned char>(c)) == 0) {
      throw DataValidationException("All characters must be letters.");
    }
    if (letters.count(c) > 0) {
      throw DataValidationException("All letters in word must be unique.");
    }
    letters.insert(c);
  }
  text_ = std::move(text);
}

void Word::setScore(const CharFrequencies& frequencies) {
  score_ = 0;
  for (auto c : text_) {
    auto it = frequencies.find(c);
    if (it != frequencies.end()) {
      score_ += static_cast<int>(it->second);
    }
  }
}

/*******************************************************************************
 Solution.
*******************************************************************************/
bool Solution::canAddWord(const Word& word) const {
  for (auto c : word.text()) {
    if (letters_.count(c) > 0) {
      return false;
    }
  }
  return words_.size() < static_cast<std::size_t>(solutionSize);
}

void Solution::addWord(const Word& word) {
  if (words_.size() >= static_cast<std::size_t>(solutionSize)) {
    throw SolutionException(" Solution size error.");
  }
  for (auto c : word.text()) {
    letters_.insert(c);
  }
  words_.insert(word);
  if (isFull()) {
    rebuildKey();
  }
}

void Solution::removeWord(const Word& word) {
  for (auto c : word.text()) {
    letters_.erase(c);
  }
  words_.erase(word);
}

void Solution::setScore() {
  score_ = 0;
  for (const auto& word : words_) {
    score_ += word.score();
  }
}

void Solution::setDuration(std::chrono::steady_clock::duration elapsed) {
  duration_ = static_cast<Count>(
      std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count());
}

std::string Solution::formatSolution() const {
  std::vector<std::string> texts;
  texts.reserve(words_.size());
  for (const auto& word : words_) {
    texts.push_back(word.text());
  }
  std::ranges::sort(texts);

  std::stringstream stream;
  stream << score_;
  for (const auto& text : texts) {
    stream << ' ' << text;
  }
  stream << ' ' << duration_ << '\n';
  return stream.str();
}

void Solution::reset() {
  letters_.clear();
  words_.clear();
  key_.clear();
  score_ = 0;
  duration_ = 0;
}

void Solution::rebuildKey() {
  // Sort first so permutations of the same five words share one key.
  std::vector<std::string> texts;
  texts.reserve(words_.size());
  for (const auto& word : words_) {
    texts.push_back(word.text());
  }
  std::ranges::sort(texts);

  key_.clear();
  for (const auto& text : texts) {
    key_ += text;
  }
}

/*******************************************************************************
 Sorting.
*******************************************************************************/
std::optional<SortOrder> sortOrderFromInt(int value) {
  switch (value) {
  case 0:
    return SortOrder::None;
  case 1:
    return SortOrder::ScoreAscending;
  case 2:
    return SortOrder::ScoreDescending;
  case 3:
    return SortOrder::WordAscending;
  case 4:
    return SortOrder::WordDescending;
  default:
    return std::nullopt;
  }
}

/*******************************************************************************
 Frequencies.
*******************************************************************************/
CharFrequencies initialFrequencies() {
  CharFrequencies frequencies;
  for (char c : alphabet()) {
    frequencies[c] = 0;
  }
  return frequencies;
}

void makeLowercase(std::string& text) {
  std::ranges::transform(text, text.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
}

void augmentFrequencies(CharFrequencies& frequencies, const std::string& text) {
  for (auto c : text) {
    frequencies[c]++;
  }
}

/*******************************************************************************
 Reading and writing.
*******************************************************************************/
ReadResult readWordsFromStorage(const std::string& path, WordList& words,
                                CharFrequencies& frequencies, SortOrder order) {
  ReadResult result;
  frequencies = initialFrequencies();

  std::ifstream input(path);
  if (!input.is_open()) {
    return result;
  }
  result.opened = true;

  std::string element;
  std::unordered_set<std::string> lines;
  while (input >> element) {
    result.linesRead++;
    makeLowercase(element);
    lines.insert(element);
    augmentFrequencies(frequencies, element);
  }
  input.close();

  for (const auto& line : lines) {
    try {
      Word word(line);
      word.setScore(frequencies);
      words.emplace_back(std::move(word));
    } catch (const DataValidationException& error) {
      result.rejected.emplace_back(line, error.what());
    }
  }

  switch (order) {
  case SortOrder::ScoreAscending:
    std::ranges::sort(words, std::less<>{}, &Word::score);
    break;
  case SortOrder::ScoreDescending:
    std::ranges::sort(words, std::greater<>{}, &Word::score);
    break;
  case SortOrder::WordAscending:
    std::ranges::sort(words, std::less<>{}, &Word::text);
    break;
  case SortOrder::WordDescending:
    std::ranges::sort(words, std::greater<>{}, &Word::text);
    break;
  case SortOrder::None:
    break;
  }

  return result;
}

bool writeWordsWithoutDupeLetters(const std::string& path,
                                  const WordList& words) {
  std::ofstream output(path);
  if (!output.is_open()) {
    return false;
  }
  for (const auto& word : words) {
    output << word.text() << '\n';
  }
  output.close();
  return true;
}

bool writeResultsToStorage(const std::string& path,
                           const SolutionList& solutions) {
  std::ofstream output(path);
  if (!output.is_open()) {
    return false;
  }
  for (const auto& solution : solutions) {
    output << solution.formatSolution();
  }
  output << '\n';
  output.close();
  return true;
}

bool fileExists(const std::string& path) {
  std::ifstream file(path);
  return file.good();
}

void saveCheckpoint(const std::string& path, const WordList& words,
                    const SolutionList& solutions) {
  std::ofstream output(path);
  boost::archive::text_oarchive archive(output);
  archive << words;
  archive << solutions;
}

bool loadCheckpoint(const std::string& path, SolutionList& solutions,
                    WordList& words) {
  if (!fileExists(path)) {
    return false;
  }
  std::ifstream input(path);
  boost::archive::text_iarchive archive(input);
  archive >> words;
  archive >> solutions;
  return true;
}

/*******************************************************************************
 Search.
*******************************************************************************/
void recursiveSearch(const WordList& words, Solution& current,
                     SolutionList& solutions, KeySet& keys,
                     std::chrono::steady_clock::time_point startTime,
                     const SolutionSink& sink) {
  if (current.isFull() && keys.count(current.key()) == 0) {
    keys.insert(current.key());
    current.setScore();
    current.setDuration(std::chrono::steady_clock::now() - startTime);
    solutions.push_back(current);
    if (sink) {
      sink(current);
    }
    return;
  }

  for (const auto& word : words) {
    if (current.canAddWord(word)) {
      current.addWord(word);
      recursiveSearch(words, current, solutions, keys, startTime, sink);
      current.removeWord(word);
    }
  }
}

/*******************************************************************************
 Formatting.
*******************************************************************************/
void formatDuration(std::string& text,
                    std::chrono::steady_clock::time_point start,
                    std::chrono::steady_clock::time_point end, bool fancy) {
  auto elapsed = end - start;
  auto seconds =
      std::chrono::duration_cast<std::chrono::seconds>(elapsed).count();
  const long secsInDay(86'400);
  const long secsInHour(3'600);
  long days = seconds / secsInDay;
  seconds -= days * secsInDay;
  long hours = seconds / secsInHour;
  seconds -= hours * secsInHour;
  long mins = seconds / 60;
  seconds -= mins * 60;

  std::stringstream stream;
  if (!fancy) {
    stream << days << 'd' << std::setw(2) << std::setfill('0') << hours << ':'
           << std::setw(2) << mins << ':' << std::setw(2) << seconds;
  } else {
    stream << "Job took ";
    if (days > 0) {
      stream << days << " day" << (days > 1 ? "s " : " ");
    }
    if (hours > 0) {
      stream << hours << " hour" << (hours > 1 ? "s " : " ");
    }
    if (mins > 0) {
      stream << mins << " minute" << (mins > 1 ? "s and " : " and ");
    }
    stream << seconds << " second" << (seconds == 1 ? "." : "s.");
  }
  text = stream.str();
}

void makeTimestamp(std::string& text, bool doDate, bool doTime) {
  const std::time_t rawtime = std::time(nullptr);
  std::tm timeinfo{};
  localtime_r(&rawtime, &timeinfo);

  std::array<char, 80> buffer{};
  std::stringstream stream;
  if (doDate) {
    std::strftime(buffer.data(), buffer.size(), "%Y%m%d", &timeinfo);
    stream << buffer.data();
    if (doTime) {
      stream << "T";
    }
  }
  if (doTime) {
    std::strftime(buffer.data(), buffer.size(), "%H%M%S", &timeinfo);
    stream << buffer.data();
  }
  text = stream.str();
}

void prependFilenameWithTimestamp(const std::string& timestamp,
                                  std::string& path) {
  auto position = path.find_last_of('/');
  if (position == std::string::npos) {
    path = timestamp + "-" + path;
  } else {
    path = path.substr(0, position + 1) + timestamp + "-" +
           path.substr(position + 1);
  }
}

} // namespace word_square
