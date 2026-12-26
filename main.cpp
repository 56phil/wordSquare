/*******************************************************************************
This program is designed to generate a grid of unique characters using words
from a text file. The grid is of size SOLUTION_SIZE x 5, where SOLUTION_SIZE is
a constant defined in the program.

The program reads in a list of words from a specified text file, validates them,
and then uses them to construct potential solutions. Each solution is a
collection of words that together contain all unique characters. The words are
scored based on the frequency of their constituent characters in the input file,
and the solutions are scored as the sum of their words' scores.

The program uses a recursive search algorithm to explore all possible
combinations of words to form solutions. It ensures that each solution contains
unique characters and meets the size requirements.

The program also includes functionality for handling data validation errors and
solution exceptions, and for outputting the identified solutions to a storage
file.

The program is written in C++ and makes use of several standard libraries,
including <algorithm>, <cctype>, <chrono>, <fstream>, <iomanip>, <ios>,
<iostream>, <set>, <sstream>, <tring>, <unordered_map>, <unordered_set>, and
<vector>.
*******************************************************************************/

#include <ApplicationServices/ApplicationServices.h>
#include <ncurses.h>

#include <algorithm>
#include <boost/archive/text_iarchive.hpp>
#include <boost/archive/text_oarchive.hpp>
#include <boost/serialization/unordered_set.hpp>
#include <boost/serialization/vector.hpp>
#include <cctype>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <ios>
#include <iostream>
#include <sstream>
/* #include <stdexcept> */
#include <string>
#include <unordered_map>
#include <unordered_set>
/* #include <utility> */
#include <vector>

using namespace std::chrono;

const int SOLUTION_SIZE(5); // number of letters in word, words in solution
const auto START_TIME(steady_clock::now());

typedef unsigned long ul;
typedef std::unordered_map<int, ul> mChar;

class DataValidationException : public std::exception {
public:
  explicit DataValidationException(const std::string &errorMessage)
      : errorMessage(errorMessage) {}

  const char *what() const noexcept override { return errorMessage.c_str(); }

private:
  std::string errorMessage;
};

class SolutionException : public std::exception {
public:
  explicit SolutionException(const std::string &errorMessage)
      : errorMessage(errorMessage) {}

  const char *what() const noexcept override { return errorMessage.c_str(); }

private:
  std::string errorMessage;
};

/*******************************************************************************
 Word class.
 *******************************************************************************/
class Word {
private:
  int score;
  std::string word;

public:
  Word() { reset(); }
  Word(std::string _word) {
    reset();
    if (_word.size() != SOLUTION_SIZE) {
      throw DataValidationException("Must have exactly five letters.");
    }

    std::unordered_set<int> letters;
    for (auto c : _word) {
      if (!isprint(c)) {
        throw DataValidationException("All characters must be letters.");
      }
      if (letters.count(c) > 0) {
        throw DataValidationException("All letters in word must be unique.");
      }
      letters.insert(c);
    }
    word = _word;
  }

  ~Word() { reset(); }

  void setScore(mChar &fm) {
    score = 0;
    for (auto c : word) {
      score += fm[c];
    }
  }

  void reset() {
    word.clear();
    score = 0;
  }

  std::string getWord() const { return word; }

  int getScore() const { return score; }

  bool operator==(const Word &other) const {
    return word == other.word && score == other.score;
  }
  bool operator<(const Word &other) const {
    return word < other.word && score < other.score;
  }

  friend class boost::serialization::access;
  template <class Archive>
  void serialize(Archive &ar, const unsigned int version) {
    ar & word;
    ar & score;
  }
};

namespace std {
template <> struct hash<Word> {
  std::size_t operator()(const Word &w) const {
    std::size_t h1 = std::hash<std::string>()(w.getWord());
    std::size_t h2 = std::hash<int>()(w.getScore());
    return h1 ^ h2;
  }
};
} // namespace std

namespace std {
template <> struct hash<unordered_set<Word>> {
  size_t operator()(const unordered_set<Word> &set) const {
    size_t seed = set.size();
    for (const auto &elem : set) {
      seed ^= hash<Word>{}(elem) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
    }
    return seed;
  }
};
} // namespace std

// struct SetHash {
//   template <class T1> std::size_t operator()(const std::set<T1> &set) const {
//     std::size_t size = set.size();
//     std::size_t hash = 0;
//     for (auto &item : set) {
//       hash ^= std::hash<T1>{}(item) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
//     }
//     return hash;
//   }
// };
typedef std::unordered_set<Word> sWord;
typedef std::vector<Word> vWord;
typedef std::unordered_set<std::string> usString;

/*******************************************************************************
 Solution class.
 *******************************************************************************/
class Solution {
private:
  sWord wordCollection;
  int score;
  ul dur;
  std::string key;
  std::unordered_set<int> letters; // all letters in solution

  void removeContentsFromLetters(std::string lttrs) {
    for (auto c : lttrs) {
      letters.erase(c);
    }
  }

public:
  Solution() { reset(); }
  ~Solution() { reset(); }

  bool canAddWord(Word aWord) {
    for (auto c : aWord.getWord()) {
      if (letters.count(c) > 0) {
        return false;
      }
    }
    return wordCollection.size() < SOLUTION_SIZE;
  }

  bool isEmpty() { return wordCollection.empty(); }

  bool isFull() { return wordCollection.size() == SOLUTION_SIZE; }

  sWord getWordCollection() { return wordCollection; }

  void setDur() {
    auto tmp(steady_clock::now() - START_TIME);
    dur = duration_cast<milliseconds>(tmp).count();
  }

  void makeKey() {
    key.clear();
    for (auto wrd : wordCollection) {
      key += wrd.getWord();
    }
  }

  std::string formatSolution() {
    std::vector<std::string> vString;
    vString.clear();
    for (auto aWord : this->wordCollection) {
      vString.push_back(aWord.getWord());
    }
    std::sort(vString.begin(), vString.end());
    std::stringstream sst;
    sst << this->score;
    for (auto s : vString) {
      sst << ' ' << s;
    }
    sst << ' ' << this->dur << std::endl;
    return sst.str();
  }

  ul getCollectionSize() { return wordCollection.size(); }

  int getScore() const { return score; }

  std::string getKey() { return key; }

  void addWord(Word aWord) {
    if (wordCollection.size() >= SOLUTION_SIZE) {
      throw SolutionException(" Solution size error.");
    }
    for (auto lttr : aWord.getWord()) {
      letters.insert(lttr);
    };
    wordCollection.insert(aWord);
    if (isFull()) {
      makeKey();
    }
  }

  void removeWord(Word aWord) {
    for (auto lttr : aWord.getWord()) {
      letters.erase(lttr);
    }
    wordCollection.erase(aWord);
  }

  void reset() {
    letters.clear();
    wordCollection.clear();
    key.clear();
    score = 0;
    dur = 0;
  }

  ul scoreWord(std::string wrd, mChar freqMap) {
    ul sum(0);
    for (auto c : wrd) {
      sum += freqMap[c];
    }
    return sum;
  }

  void setScore() {
    score = 0;
    for (auto aWord : wordCollection) {
      score += aWord.getScore();
    }
  }

  friend class boost::serialization::access;
  template <class Archive>
  void serialize(Archive &ar, const unsigned int version) {
    ar & wordCollection;
    ar & score;
    ar & dur;
  }
};
typedef std::vector<Solution> vSol;

/*******************************************************************************
 prototypes
 *******************************************************************************/
bool fileExists(const std::string &);
bool loadCheckpoint(vSol &, vWord &);
std::string intName(ul);
std::string teenName(ul);
std::string tensName(ul);
void augmentFreqMap(mChar &, const std::string &);
void augmentSolutions(const std::string &, vSol &, Solution &, usString &);
void formatDuration(std::string &, const steady_clock::time_point &,
                    const steady_clock::time_point &, const bool & = false);
void getData(const std::string &);
void initialization(const int &, char *[], vWord &, mChar &, vSol &,
                    usString &);
void makeLowercase(std::string &str);
void makeTimestamp(std::string &, bool = true, bool = true);
void prependFNwithTS(std::string &, std::string &);
void readWordsFromStorage(const std::string &, vWord &, mChar &, int);
void recursiveSearch(vWord &, Solution &, vSol &, usString &);
void setCheckpoint(vSol &, vWord &);
void termination(const steady_clock::time_point &, vSol &);
void writeResultsToStorage(const vSol &);
void writeWordsWithoutDupeLetters(const std::string &, vWord &);

/********************************************************************************
 main
 gets: argc (unused)
 argv (unused)
 returns: int
 objective:
 method:
 ********************************************************************************/
int main(int argc, char *argv[]) {
  int rc(0);
  auto startTime = steady_clock::now();
  std::string timestamp("");
  makeTimestamp(timestamp);
  std::cout << timestamp << " \tStarting search. This will take some time.";

  mChar freqMap;  // frequencies of each letter
  vSol solutions; // all identified solutions
  vWord words;    // Word objects from input file
  usString keys;  // a collection of solution fingerprints

  freqMap.clear();
  solutions.clear();
  words.clear();
  keys.clear();

  initialization(argc, argv, words, freqMap, solutions, keys);

  Solution currentSolution; // temporary woekspace
  currentSolution.reset();

  if (words.size() > 0) {
    recursiveSearch(words, currentSolution, solutions, keys);
    termination(startTime, solutions);
  } else {
    rc = 42;
  }

  return rc;
}

/********************************************************************************
 pushCurrentsolutionOnSolutions
 gets:  mChar address
        Solution address
        vSol address
        mChar address
        mWord address
        sSol address
 returns: nothing
 objective: 1) score currentSolution 2) put on the vector 3) display solution
            4) get current solution ready for next one.
 method:  add solution key to keys to ensure no other permutations are
 identified. add current solution to solutions. Display solution,
 ********************************************************************************/
void pushCurrentSolutionOnSolutions(Solution &cs, vSol &solutions) {
  cs.setScore();
  cs.setDur();
  solutions.emplace_back(cs);
  std::string timestamp("");
  makeTimestamp(timestamp);
  std::cout << timestamp << std::setw(7) << std::right << solutions.size()
            << ". " << cs.formatSolution();
}

/********************************************************************************
 recursiveSearch
 gets:  mWord address   all Word objectss that may compose a solution
        Solution        current solution
        vSol address    solution vector
        sSol address    one five word set foreach solution
 returns: nothing
 objective: find five word sets where all letters are unique.
 method:  add a word (five letter string) to the current Solution. When there
 are five strings in the current Solution, give it to the solution vector.
 ********************************************************************************/
void recursiveSearch(vWord &words, Solution &cs, vSol &solutions,
                     usString &keys) {
  if (cs.isFull() && keys.count(cs.getKey()) == 0) {
    keys.insert(cs.getKey());
    pushCurrentSolutionOnSolutions(cs, solutions);
    setCheckpoint(solutions, words);
    return;
  }

  for (auto &aWord : words) { // foreach word in vector
    if (cs.canAddWord(aWord)) {
      cs.addWord(aWord);
      recursiveSearch(words, cs, solutions, keys);
      cs.removeWord(aWord);
    }
  }
}

/********************************************************************************
 augmentFreqMap
 gets: mChar address
       string address
 returns: nothing
 objective: accumulate letter occurences
 method: using each letter from word, increment the counter associated with
 that character,
 ********************************************************************************/

void augmentFreqMap(mChar &freqMap, const std::string &aString) {
  for (auto c : aString) {
    freqMap[c]++;
  }
}

/*******************************************************************************
 initialization
 gets: argc, argv, Word vector address
 returns: nothing (fills in word vector)
 objective: read input file (a bunch of five letter words) and builds the Word
 vector method:  initialize the frequency map open input file for each line
 read: augment the frequency map instanciate a set represnting the W in
 the word if all five letters are unique: instanciate word object (set,
 string, score) emplace object on vector now that the letter frequencies are
 built: traverse the Word vector scoring all words sort the Word objects by
 score, ascending
 ********************************************************************************/

void initialization(const int &argc, char *argv[], vWord &words, mChar &freqMap,
                    vSol &solutions, usString &keys) {
  std::string timeStamp("");
  makeTimestamp(timeStamp);

  int sortParameter(0); // default: no sort
  if (argc > 1)
    sortParameter = atoi(argv[1]);

  std::string iFilePath("/Users/prh/code/txt/td/words.txt"); // default fp
  if (argc >= 3) {
    iFilePath = argv[2];
  }

  std::string oFilePath(
      "/home/p/code/txt/out/wordsolutionSize.txt"); // default fp
  if (argc >= 4) {
    oFilePath = argv[3];
  }
  prependFNwithTS(timeStamp, oFilePath);

  std::string dupelessFilePath(""); // no default for dupeless fp
  if (argc >= 5) {
    dupelessFilePath = argv[4];
  }

  char cwd[1024];
  if (getcwd(cwd, sizeof(cwd)) != NULL) {
    std::cout << "Current working directory: " << cwd << std::endl;
  } else {
    std::cout << "getcwd() error" << std::endl;
  }

  if (loadCheckpoint(solutions, words)) {
    for (auto cs : solutions) {
      keys.insert(cs.getKey());
    }
  } else {
    readWordsFromStorage(iFilePath, words, freqMap, sortParameter);
    solutions.clear();
  }

  if (argc >= 5) {
    prependFNwithTS(timeStamp, dupelessFilePath);
    writeWordsWithoutDupeLetters(dupelessFilePath, words);
  }
}

/*******************************************************************************
 prependFNwithTS
 gets:  string address
        string address
 returns: nothing
 objective: make a timestamp the first part of the file name.
 method: find position of filename
         when entire string os file name, place time stamp in front of file
 name otherwise, insert timestamp after last '/'
 ********************************************************************************/

void prependFNwithTS(std::string &ts, std::string &fp) {
  auto p(fp.find_last_of("/"));
  if (p == std::string::npos) {
    fp = ts + "-" + fp;
  } else {
    fp = fp.substr(0, p + 1) + ts + "-" + fp.substr(p + 1);
  }
}

/*******************************************************************************
 readWordsFromStorage
 gets:  string address
        vWord address
        mChar address
 returns: nothing
 objective: get the word list from storage
 fill the vector with new Word objects
 method:  initializes frequency map
 opens input file
 for each line:
   call Word consructor to validate word
   insert valid word into unordered set
 close file
 for each word:
   set the score using the frequency map
   insert key/value (word/score) pair into words
 ********************************************************************************/

void readWordsFromStorage(const std::string &inFilePath, vWord &words,
                          mChar &freqMap, int sortParameter) {
  const std::string alphabet("abcdefghijklmnopqrstuvwxyz");
  std::string element;
  for (char c : alphabet) {
    freqMap[c] = 0;
  }

  std::string timestamp("");
  int linesRead(0);
  int rejects(0);
  std::ifstream fin(inFilePath);
  if (fin.is_open()) {
    std::unordered_set<std::string> lines;
    while (fin >> element) {
      linesRead++;
      makeLowercase(element);
      lines.insert(element);
      augmentFreqMap(freqMap, element);
    }
    fin.close();

    for (auto &l : lines) {
      try {
        Word tmp(l);
        tmp.setScore(freqMap);
        words.emplace_back(tmp);
      } catch (const DataValidationException &e) {
        rejects++;
        std::cout << "Data validation error: \t" << l << " \t" << e.what()
                  << std::endl;
      }
    }

    makeTimestamp(timestamp);

    switch (sortParameter) {
    case 1:
      std::sort(words.begin(), words.end(), [](const Word &a, const Word &b) {
        return a.getScore() < b.getScore();
      });
      std::cout << timestamp << " \tAscendiing by score.\n";
      break;

    case 2:
      std::sort(words.begin(), words.end(), [](const Word &a, const Word &b) {
        return a.getScore() > b.getScore();
      });
      std::cout << timestamp << " \tDescending by score.\n";
      break;

    case 3:
      std::sort(words.begin(), words.end(), [](const Word &a, const Word &b) {
        return a.getWord() < b.getWord();
      });
      std::cout << timestamp << " \tAscendiing by content." << std::endl;
      break;

    case 4:
      std::sort(words.begin(), words.end(), [](const Word &a, const Word &b) {
        return a.getWord() > b.getWord();
      });
      std::cout << timestamp << " \tDescending by content.\n";
      break;

    default:
      std::cout << timestamp << " \tNo sorting performed.\n";
      break;
    }

    std::cout << std::endl;
    std::cout.flush();

    makeTimestamp(timestamp);
    std::cout << timestamp << " \tLines read: " << linesRead
              << " \tValidation errors: " << rejects
              << " \tunique letter words kept: " << words.size() << '\n';
  } else {
    makeTimestamp(timestamp);
    std::cout << timestamp << " \t" << inFilePath << " did not open.\n";
  }
}

/*******************************************************************************
 writeWordsWithoutDupeLetters
 gets:  string address
 sWord address
 returns: nothing
 objective:  put a list of solutionSize letter words with no duplicate letters
 to storage
 method:  opens outfile for each word: write a record close file when last
 word is written.
 ********************************************************************************/

void writeWordsWithoutDupeLetters(const std::string &fp, vWord &words) {
  std::ofstream outputFile(fp);
  std::string timestamp("");

  if (outputFile.is_open()) {
    for (auto &aWord : words) {
      outputFile << aWord.getWord() << '\n';
    }

    outputFile.close();

    makeTimestamp(timestamp);
    std::cout << timestamp << " \t" << words.size()
              << " Strings written to file successfully.\n";
  } else {
    std::cout << timestamp << " \tFailed to open " << fp << ".\n";
  }
}

/*******************************************************************************
 writeResultsToStorage
 gets: vSol address
 returns: nothing
 objective: put solutions out to storage
 method:  builds file name
 opens outfile
 for  each solution:
      calculate solution score
      write a record
 close file
 ********************************************************************************/

void writeResultsToStorage(const vSol &solutions) {
  std::string timestamp;
  makeTimestamp(timestamp);
  timestamp += "results.txt";
  std::ofstream ofx(timestamp);
  for (auto solution : solutions) {
    ofx << solution.formatSolution();
  }
  ofx << std::endl;
  ofx.close();
}

/*******************************************************************************
 formatSteadyClockDuration
 gets:  string
 time_point
 time_point
 returns: nothing
 objective: The string is filled in with the two given time points
 ********************************************************************************/

void formatDuration(std::string &durStr, const steady_clock::time_point &start,
                    const steady_clock::time_point &end, const bool &fancy) {
  auto dur(end - start);
  auto durationInSeconds(duration_cast<seconds>(dur).count());
  const int secsInDay(86'400);
  const int secsInHour(3'600);
  long days(durationInSeconds / (secsInDay));
  durationInSeconds -= days * secsInDay;
  long hours(durationInSeconds / secsInHour);
  durationInSeconds -= hours * secsInHour;
  long mins(durationInSeconds / 60);
  durationInSeconds -= mins * 60;
  std::stringstream sst;
  if (!fancy) {
    sst << days << 'd' << std::setw(2) << std::setfill('0') << hours << ':'
        << std::setw(2) << mins << ':' << std::setw(2) << durationInSeconds;
  } else {
    sst << "Job took ";
    if (days > 0) {
      sst << days << " day" << (days > 1 ? "s " : " ");
    }

    if (hours > 0) {
      sst << hours << " hour" << (hours > 1 ? "s " : " ");
    }

    if (mins > 0) {
      sst << mins << " minute" << (mins > 1 ? "s and " : " and ");
    }

    sst << durationInSeconds << " second"
        << (durationInSeconds == 1 ? "." : "s.");
  }

  durStr = sst.str();
}

/*******************************************************************************
 termination
 gets:  string (scratch)
 vSol (solutionsg)
 returns: nothing
 objective: do whatever needs to be done to wrap things up.
 method: results get written to storage
 alerts operator that this job ended normally.
 ********************************************************************************/

void termination(const steady_clock::time_point &startTime, vSol &solutions) {
  writeResultsToStorage(solutions);
  auto stopTime = steady_clock::now();
  std::string durStr("");
  formatDuration(durStr, startTime, stopTime, true);
  std::string timestamp("");
  makeTimestamp(timestamp);
  std::cout << '\n' << timestamp << " \t" << durStr << '\n';

  makeTimestamp(timestamp);
  std::cout << timestamp << " \tString search complete. Solutions identified: "
            << solutions.size() << ".";
}

/*******************************************************************************
 formatTime
 gets: string address
 bool (date switch)
 bool (time switch)
 returns: nothing (fills in tms)
 objective: provide formatted date or time
 method:
 ********************************************************************************/

void makeTimestamp(std::string &tms, bool doDate, bool doTime) {
  time_t rawtime;
  struct tm *timeinfo;
  char buffer[1024];

  time(&rawtime);
  timeinfo = localtime(&rawtime);

  std::stringstream sst;

  if (doDate) {
    strftime(buffer, 80, "%Y%m%d", timeinfo);
    sst << buffer;
    if (doTime)
      sst << "T";
  }

  if (doTime) {
    strftime(buffer, 80, "%H%M%S", timeinfo);
    sst << buffer;
  }
  tms = sst.str();
}

void makeLowercase(std::string &str) {
  std::transform(str.begin(), str.end(), str.begin(),
                 [](unsigned char c) { return std::tolower(c); });
}

void setCheckpoint(vSol &solutions, vWord &words) {
  std::ofstream ofs("checkpoint.dat");
  boost::archive::text_oarchive oa(ofs);
  oa << words;
  oa << solutions;
  ofs.close();
}

bool fileExists(const std::string &filename) {
  std::ifstream file(filename);
  return file.good();
}

bool loadCheckpoint(vSol &solutions, vWord &words) {
  std::string icpfs("checkpoint.dat");
  if (fileExists(icpfs)) {
    std::ifstream ifs(icpfs);
    boost::archive::text_iarchive ia(ifs);
    ia >> words;
    ia >> solutions;
    ifs.close();
    return true;
  }
  return false;
}

// void moveCursor(float x, float y) {
//     CGPoint newLoc;
//     newLoc.x = x;
//     newLoc.y = y;
//     CGWarpMouseCursorPosition(newLoc);
// }
