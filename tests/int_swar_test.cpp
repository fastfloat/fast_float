// Integer parsing reads eight bytes at once when they are available and has a
// separate path for 0 to 7 digits. Compare fast_float::from_chars with
// std::from_chars on every digit count, on every byte that may follow the
// digits, and on every truncation of the input, so that both the eight-byte
// path and the byte-by-byte path are exercised at each length.
#include "fast_float/fast_float.h"

#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <random>
#include <string>
#include <system_error>
#include <vector>

static size_t checks = 0;

template <typename T> static void check(std::string const &s) {
  char const *const first = s.data();
  for (size_t len = 0; len <= s.size(); len++) {
    char const *const last = first + len;
    T a = 7, b = 7;
    auto const ra = fast_float::from_chars(first, last, a);
    auto const rb = std::from_chars(first, last, b);
    checks++;
    bool const ok = ra.ec == rb.ec && ra.ptr == rb.ptr &&
                    (ra.ec == std::errc() ? a == b : a == T(7));
    if (!ok) {
      std::printf("mismatch: sizeof(T)=%zu signed=%d input='%.*s'\r\n"
                  "  fast_float: ec=%d ptr=%td value=%lld\r\n"
                  "  std:        ec=%d ptr=%td value=%lld\r\n",
                  sizeof(T), int(std::is_signed<T>::value), int(len), first,
                  int(ra.ec), ra.ptr - first, static_cast<long long>(a),
                  int(rb.ec), rb.ptr - first, static_cast<long long>(b));
      std::exit(EXIT_FAILURE);
    }
  }
}

static void check_all_types(std::string const &s) {
  check<uint64_t>(s);
  check<int64_t>(s);
  check<uint32_t>(s);
  check<int32_t>(s);
  check<uint16_t>(s);
  check<int16_t>(s);
  check<uint8_t>(s);
  check<int8_t>(s);
}

template <typename T> static void check_exact(std::string const &s, int base) {
  auto const buffer(std::make_unique<char[]>(s.size()));
  auto const wide(std::make_unique<char16_t[]>(s.size()));
  for (size_t i = 0; i < s.size(); i++) {
    buffer[i] = s[i];
    wide[i] = char16_t(static_cast<unsigned char>(s[i]));
  }
  auto const *const first = buffer.get();
  T a = 7, b = 7, c = 7;
  auto const ra = fast_float::from_chars(first, first + s.size(), a, base);
  auto const rb = std::from_chars(first, first + s.size(), b, base);
  auto const rc =
      fast_float::from_chars(wide.get(), wide.get() + s.size(), c, base);
  checks++;
  if (ra.ec != rb.ec || ra.ptr != rb.ptr || a != b || rc.ec != rb.ec ||
      rc.ptr - wide.get() != rb.ptr - first || c != b) {
    std::printf("mismatch: sizeof(T)=%zu signed=%d base=%d input='%s'\r\n",
                sizeof(T), int(std::is_signed<T>::value), base, s.c_str());
    std::exit(EXIT_FAILURE);
  }
}

static void check_exact_all_types(std::string const &s, int base = 10) {
  check_exact<uint64_t>(s, base);
  check_exact<int64_t>(s, base);
  check_exact<uint32_t>(s, base);
  check_exact<int32_t>(s, base);
  check_exact<uint16_t>(s, base);
  check_exact<int16_t>(s, base);
  check_exact<uint8_t>(s, base);
  check_exact<int8_t>(s, base);
}

static std::string to_base(uint64_t v, int base) {
  std::string s;
  do {
    s.insert(s.begin(),
             "0123456789abcdefghijklmnopqrstuvwxyz"[v % uint64_t(base)]);
    v /= uint64_t(base);
  } while (v != 0);
  return s;
}

static void check_limits() {
  uint64_t const limits[] = {0,
                             uint64_t(std::numeric_limits<int8_t>::max()),
                             uint64_t(std::numeric_limits<uint8_t>::max()),
                             uint64_t(std::numeric_limits<int16_t>::max()),
                             uint64_t(std::numeric_limits<uint16_t>::max()),
                             uint64_t(std::numeric_limits<int32_t>::max()),
                             uint64_t(std::numeric_limits<uint32_t>::max()),
                             uint64_t(std::numeric_limits<int64_t>::max()),
                             std::numeric_limits<uint64_t>::max()};
  char const *const signs[] = {"", "-"};
  char const *const suffixes[] = {"", ",", ",12345678901234567890"};
  for (int base = 2; base <= 36; base++) {
    std::string const longest =
        to_base((std::numeric_limits<uint64_t>::max)(), base);
    uint64_t smallest = 1;
    for (size_t i = 1; i < longest.size(); i++) {
      smallest *= uint64_t(base);
    }
    std::vector<std::string> inputs;
    for (uint64_t limit : limits) {
      for (uint64_t delta = 0; delta < 3; delta++) {
        inputs.push_back(to_base(limit - delta, base));
        inputs.push_back(to_base(limit + delta, base));
      }
    }
    for (uint64_t delta = 0; delta < 3; delta++) {
      inputs.push_back(to_base(smallest + delta, base));
      inputs.push_back(to_base(smallest - 1 - delta, base));
    }
    for (int lead = 1; lead < base; lead++) {
      std::string const digit = to_base(uint64_t(lead), base);
      std::string const top = to_base(uint64_t(base - 1), base);
      for (size_t n = longest.size() - 1; n <= longest.size(); n++) {
        std::string zeros = digit, tops = digit;
        for (size_t i = 0; i < n; i++) {
          zeros += "0";
          tops += top;
        }
        inputs.push_back(zeros);
        inputs.push_back(tops);
      }
      inputs.push_back(digit + longest.substr(1));
    }
    inputs.push_back(longest.substr(0, longest.size() - 1) +
                     to_base(uint64_t(base - 1), base));
    for (std::string const &input : inputs) {
      for (size_t zeros = 0; zeros <= 24; zeros += (base == 10 ? 1 : 8)) {
        for (char const *sign : signs) {
          for (char const *suffix : suffixes) {
            check_exact_all_types(
                sign + std::string(zeros, '0') + input + suffix, base);
          }
        }
      }
    }
  }
}

static void check_random_digits() {
  std::mt19937_64 rng(1234);
  for (int r = 0; r < 100000; r++) {
    std::string s = (rng() % 4 == 0) ? "-" : "";
    size_t const len = 1 + size_t(rng() % 25);
    for (size_t j = 0; j < len; j++) {
      s.push_back(char('0' + rng() % 10));
    }
    check_exact_all_types(s);
    size_t const extra = 1 + size_t(rng() % 20);
    for (size_t j = 0; j < extra; j++) {
      s.push_back(char(rng() & 0xFF));
    }
    check_exact_all_types(s);
  }
}

int main() {
  check_all_types("x");
  check_all_types("-x");
  check_all_types("000x");
  check_limits();
  check_random_digits();
  char const *const suffixes[] = {"",     ",",    "]",  ".5",       "e3",
                                  "/",    ":",    " ",  "x",        "\x80",
                                  "\xff", "\x7f", "/:", "123456789"};
  char const *const prefixes[] = {"", "-", "+", "0", "-0", "00"};
  char const *const patterns[] = {
      "12345678901234567890123", "99999999999999999999999",
      "00000000000000000000000", "10000000000000000000000",
      "18446744073709551615999", "92233720368547758079999"};
  for (char const *pattern : patterns) {
    for (size_t n = 0; n <= 23; n++) {
      for (char const *suffix : suffixes) {
        for (char const *prefix : prefixes) {
          check_all_types(std::string(prefix) + std::string(pattern, n) +
                          suffix + "zzzzzzzz");
        }
      }
    }
  }
  // Every byte value right after 0 to 9 digits.
  for (size_t k = 0; k <= 9; k++) {
    for (int c = 0; c < 256; c++) {
      std::string s("98765432109", k);
      s.push_back(static_cast<char>(c));
      s += "1234567";
      check_all_types(s);
    }
  }
  std::mt19937_64 rng(42);
  char const alphabet[] = "0123456789-+,.e";
  for (int r = 0; r < 100000; r++) {
    std::string s;
    size_t const len = size_t(rng() % 14);
    for (size_t j = 0; j < len; j++) {
      s.push_back(alphabet[rng() % (sizeof(alphabet) - 1)]);
    }
    check_all_types(s);
  }
  std::printf("int_swar_test: %zu checks passed\n", checks);
  return EXIT_SUCCESS;
}
