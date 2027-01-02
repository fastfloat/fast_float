#if defined(__linux__) || (__APPLE__ && __aarch64__)
#define USING_COUNTERS
#endif
#include "counters/event_counter.h"
#include <algorithm>
#include "fast_float/fast_float.h"
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctype.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <stdio.h>
#include <string>
#include <string_view>
#include <vector>
#include <locale.h>

template <typename CharT>
double
findmax_fastfloat64(std::vector<std::basic_string_view<CharT>> const &s) {
  double answer = 0;
  double x = 0;
  for (auto &st : s) {
    auto [p, ec] = fast_float::from_chars(st.data(), st.data() + st.size(), x);
    if (p == st.data()) {
      throw std::runtime_error("bug in findmax_fastfloat");
    }
    answer = answer > x ? answer : x;
  }
  return answer;
}

template <typename CharT>
double
findmax_fastfloat32(std::vector<std::basic_string_view<CharT>> const &s) {
  float answer = 0;
  float x = 0;
  for (auto &st : s) {
    auto [p, ec] = fast_float::from_chars(st.data(), st.data() + st.size(), x);
    if (p == st.data()) {
      throw std::runtime_error("bug in findmax_fastfloat");
    }
    answer = answer > x ? answer : x;
  }
  return answer;
}

// Defined in benchmark_hints.cpp: the same loops, with performance hints. They
// are in their own translation unit: with them, this file would hold many more
// instantiations of the parser, and GCC would stop inlining it into the loops
// above.
template <fast_float::performance_hints Hints, typename T, typename CharT>
double
findmax_fastfloat_hints(std::vector<std::basic_string_view<CharT>> const &s);

constexpr fast_float::performance_hints unpredictable_sign =
    fast_float::performance_hints::unpredictable_sign;
constexpr fast_float::performance_hints assume_nearest =
    fast_float::performance_hints::assume_round_to_nearest;

counters::event_collector collector{};

#ifdef USING_COUNTERS
template <class T, class CharT>
std::vector<counters::event_count>
time_it_ns(std::vector<std::basic_string_view<CharT>> const &lines,
           T const &function, size_t repeat) {
  std::vector<counters::event_count> aggregate;
  bool printed_bug = false;
  for (size_t i = 0; i < repeat; i++) {
    collector.start();
    double ts = function(lines);
    if (ts == 0 && !printed_bug) {
      printf("bug\n");
      printed_bug = true;
    }
    aggregate.push_back(collector.end());
  }
  return aggregate;
}

void pretty_print(double volume, size_t number_of_floats, std::string name,
                  std::vector<counters::event_count> events) {
  double volumeMB = volume / (1024. * 1024.);
  double average_ns{0};
  double min_ns{DBL_MAX};
  double cycles_min{DBL_MAX};
  double instructions_min{DBL_MAX};
  double cycles_avg{0};
  double instructions_avg{0};
  double branches_min{0};
  double branches_avg{0};
  double branch_misses_min{0};
  double branch_misses_avg{0};
  for (counters::event_count e : events) {
    double ns = e.elapsed_ns();
    average_ns += ns;
    min_ns = min_ns < ns ? min_ns : ns;

    double cycles = e.cycles();
    cycles_avg += cycles;
    cycles_min = cycles_min < cycles ? cycles_min : cycles;

    double instructions = e.instructions();
    instructions_avg += instructions;
    instructions_min =
        instructions_min < instructions ? instructions_min : instructions;

    double branches = e.branches();
    branches_avg += branches;
    branches_min = branches_min < branches ? branches_min : branches;

    double branch_misses = e.branch_misses();
    branch_misses_avg += branch_misses;
    branch_misses_min =
        branch_misses_min < branch_misses ? branch_misses_min : branch_misses;
  }
  cycles_avg /= events.size();
  instructions_avg /= events.size();
  average_ns /= events.size();
  branches_avg /= events.size();
  branch_misses_avg /= events.size();
  printf("%-40s: %8.2f MB/s (+/- %.1f %%) ", name.data(),
         volumeMB * 1000000000 / min_ns,
         (average_ns - min_ns) * 100.0 / average_ns);
  printf("%8.2f Mfloat/s  ", number_of_floats * 1000 / min_ns);
  if (instructions_min > 0) {
    printf(" %8.2f i/B %8.2f i/f (+/- %.1f %%) ", instructions_min / volume,
           instructions_min / number_of_floats,
           (instructions_avg - instructions_min) * 100.0 / instructions_avg);

    printf(" %8.2f c/B %8.2f c/f (+/- %.1f %%) ", cycles_min / volume,
           cycles_min / number_of_floats,
           (cycles_avg - cycles_min) * 100.0 / cycles_avg);
    printf(" %8.2f i/c ", instructions_min / cycles_min);
    printf(" %8.2f b/f ", branches_avg / number_of_floats);
    printf(" %8.2f bm/f ", branch_misses_avg / number_of_floats);
    printf(" %8.2f GHz ", cycles_min / min_ns);
  }
  printf("\n");
}
#else
template <class T, class CharT>
std::pair<double, double>
time_it_ns(std::vector<std::basic_string_view<CharT>> const &lines,
           T const &function, size_t repeat) {
  std::chrono::high_resolution_clock::time_point t1, t2;
  double average = 0;
  double min_value = DBL_MAX;
  bool printed_bug = false;
  for (size_t i = 0; i < repeat; i++) {
    t1 = std::chrono::high_resolution_clock::now();
    double ts = function(lines);
    if (ts == 0 && !printed_bug) {
      printf("bug\n");
      printed_bug = true;
    }
    t2 = std::chrono::high_resolution_clock::now();
    double dif =
        std::chrono::duration_cast<std::chrono::nanoseconds>(t2 - t1).count();
    average += dif;
    min_value = min_value < dif ? min_value : dif;
  }
  average /= repeat;
  return std::make_pair(min_value, average);
}

void pretty_print(double volume, size_t number_of_floats, std::string name,
                  std::pair<double, double> result) {
  double volumeMB = volume / (1024. * 1024.);
  printf("%-40s: %8.2f MB/s (+/- %.1f %%) ", name.data(),
         volumeMB * 1000000000 / result.first,
         (result.second - result.first) * 100.0 / result.second);
  printf("%8.2f Mfloat/s  ", number_of_floats * 1000 / result.first);
  printf(" %8.2f ns/f \n", double(result.first) / number_of_floats);
}
#endif

// this is okay, all chars are ASCII
inline std::u16string widen(std::string line) {
  std::u16string u16line;
  u16line.resize(line.size());
  for (size_t i = 0; i < line.size(); ++i) {
    u16line[i] = char16_t(line[i]);
  }
  return u16line;
}

std::vector<std::u16string> widen(const std::vector<std::string> &lines) {
  std::vector<std::u16string> u16lines;
  u16lines.reserve(lines.size());
  for (auto const &line : lines) {
    u16lines.push_back(widen(line));
  }
  return u16lines;
}

// We time the parsing of views rather than of std::string instances: the cost
// of std::string::data() and std::string::size() depends on the standard
// library (e.g., on how it stores short strings), and it is not what we want to
// measure. The views are valid as long as the strings are neither modified nor
// destroyed.
template <typename CharT>
std::vector<std::basic_string_view<CharT>>
as_views(std::vector<std::basic_string<CharT>> const &strings) {
  return std::vector<std::basic_string_view<CharT>>(strings.begin(),
                                                    strings.end());
}

void process(std::vector<std::string> const &strings, size_t volume) {
  std::vector<std::string_view> const lines = as_views(strings);
  size_t repeat = 1000;
  double volumeMB = volume / (1024. * 1024.);
  std::cout << "ASCII volume = " << volumeMB << " MB " << std::endl;
  pretty_print(volume, lines.size(), "fastfloat (64)",
               time_it_ns(lines, findmax_fastfloat64<char>, repeat));
  pretty_print(
      volume, lines.size(), "fastfloat (64, unpredictable sign)",
      time_it_ns(lines,
                 findmax_fastfloat_hints<unpredictable_sign, double, char>,
                 repeat));
  pretty_print(volume, lines.size(), "fastfloat (64, assume nearest)",
               time_it_ns(lines,
                          findmax_fastfloat_hints<assume_nearest, double, char>,
                          repeat));
  pretty_print(volume, lines.size(), "fastfloat (32)",
               time_it_ns(lines, findmax_fastfloat32<char>, repeat));
  pretty_print(volume, lines.size(), "fastfloat (32, assume nearest)",
               time_it_ns(lines,
                          findmax_fastfloat_hints<assume_nearest, float, char>,
                          repeat));

  std::vector<std::u16string> const strings16 = widen(strings);
  std::vector<std::u16string_view> const lines16 = as_views(strings16);
  volume = 2 * volume;
  volumeMB = volume / (1024. * 1024.);
  std::cout << "UTF-16 volume = " << volumeMB << " MB " << std::endl;
  pretty_print(volume, lines.size(), "fastfloat (64)",
               time_it_ns(lines16, findmax_fastfloat64<char16_t>, repeat));
  pretty_print(
      volume, lines.size(), "fastfloat (64, unpredictable sign)",
      time_it_ns(lines16,
                 findmax_fastfloat_hints<unpredictable_sign, double, char16_t>,
                 repeat));
  pretty_print(
      volume, lines.size(), "fastfloat (64, assume nearest)",
      time_it_ns(lines16,
                 findmax_fastfloat_hints<assume_nearest, double, char16_t>,
                 repeat));
  pretty_print(volume, lines.size(), "fastfloat (32)",
               time_it_ns(lines16, findmax_fastfloat32<char16_t>, repeat));
  pretty_print(
      volume, lines.size(), "fastfloat (32, assume nearest)",
      time_it_ns(lines16,
                 findmax_fastfloat_hints<assume_nearest, float, char16_t>,
                 repeat));
}

void fileload(std::string filename) {
  std::ifstream inputfile(filename);
  if (!inputfile) {
    std::cerr << "can't open " << filename << std::endl;
    return;
  }
  std::cout << "#### " << std::endl;
  std::cout << "# reading " << filename << std::endl;
  std::cout << "#### " << std::endl;
  std::string line;
  std::vector<std::string> lines;
  lines.reserve(10000); // let us reserve plenty of memory.
  size_t volume = 0;
  while (getline(inputfile, line)) {
    volume += line.size();
    lines.push_back(line);
  }
  std::cout << "# read " << lines.size() << " lines " << std::endl;
  process(lines, volume);
}

// Prices with two decimals and a random sign, e.g., "-731271.51", as in a
// column of gains and losses. The sign is unpredictable, unlike in canada.txt
// (where it alternates) or mesh.txt (where there is none). Inspired by
// https://simonwillison.net/2026/Nov/8/sqlite-parse-number-c-vs-rust/
void process_prices(size_t count) {
  std::mt19937_64 gen(1234); // fixed seed: the same data on every run
  std::uniform_real_distribution<double> dis(-1e6, 1e6);
  std::vector<std::string> lines;
  lines.reserve(count);
  size_t volume = 0;
  char buffer[64];
  for (size_t i = 0; i < count; i++) {
    int len = std::snprintf(buffer, sizeof(buffer), "%.2f", dis(gen));
    lines.emplace_back(buffer, size_t(len));
    volume += size_t(len);
  }
  std::cout << "#### " << std::endl;
  std::cout << "# " << count << " prices (random sign, two decimals)"
            << std::endl;
  std::cout << "#### " << std::endl;
  process(lines, volume);
}

int main(int argc, char **argv) {
  if (collector.has_events()) {
    std::cout << "# Using hardware counters" << std::endl;
  } else {
#if defined(__linux__) || (__APPLE__ && __aarch64__)
    std::cout << "# Hardware counters not available, try to run in privileged "
                 "mode (e.g., sudo)."
              << std::endl;
#endif
  }
  if (argc > 1) {
    fileload(argv[1]);
    return EXIT_SUCCESS;
  }
  fileload(std::string(BENCHMARK_DATA_DIR) + "/canada.txt");
  fileload(std::string(BENCHMARK_DATA_DIR) + "/mesh.txt");
  process_prices(100000);
  return EXIT_SUCCESS;
}
