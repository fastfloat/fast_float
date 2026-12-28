// We read digits eight characters at a time, and the last characters of the
// input in a single step. Check every length of the integer and fractional
// parts, with every kind of character after the digits or among them, against
// strtod. The buffers have the exact size so that sanitizers catch any
// out-of-bounds read.
#include "fast_float/fast_float.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

static size_t checks = 0;

template <typename UC>
static void check_one(std::vector<uint32_t> const &input, size_t expected_len,
                      double expected) {
  std::unique_ptr<UC[]> const buffer(new UC[input.size()]);
  for (size_t i = 0; i < input.size(); i++) {
    buffer[i] = UC(input[i]);
  }
  UC const *const first = buffer.get();
  double value = -1;
  auto const r = fast_float::from_chars(first, first + input.size(), value);
  checks++;
  if (r.ec != std::errc() || size_t(r.ptr - first) != expected_len ||
      value != expected) {
    std::printf("mismatch: sizeof(UC)=%zu consumed=%td expected=%zu "
                "value=%.17g expected=%.17g input=",
                sizeof(UC), r.ptr - first, expected_len, value, expected);
    for (uint32_t c : input) {
      std::printf(c < 0x7f ? "%c" : "<%x>", c);
    }
    std::printf("\n");
    std::exit(EXIT_FAILURE);
  }
}

// The number is followed by the given code units, the first of which cannot
// continue it.
static void check(std::string const &number,
                  std::vector<uint32_t> const &suffix) {
  double const expected = std::strtod(number.c_str(), nullptr);
  std::vector<uint32_t> input(number.begin(), number.end());
  input.insert(input.end(), suffix.begin(), suffix.end());
  bool ascii = true;
  bool sixteen = true;
  for (uint32_t c : suffix) {
    ascii = ascii && c < 256;
    sixteen = sixteen && c < 65536;
  }
  if (ascii) {
    check_one<char>(input, number.size(), expected);
  }
  if (sixteen) {
    check_one<char16_t>(input, number.size(), expected);
  }
  check_one<char32_t>(input, number.size(), expected);
}

int main() {
  // The neighbours of the digits, bytes above 0x7f, and code units whose low
  // byte is a digit.
  uint32_t const enders[] = {'/',   ':',    ',',    ' ',    'x',    0,
                             0x7f,  0x80,   0xb0,   0xb9,   0xff,   0x130,
                             0x139, 0x3030, 0x7f35, 0x8030, 0xff39, 0x10030};
  std::string const digits[] = {
      "123456789012345678901234567", "999999999999999999999999999",
      "000000000000000000000000000", "100000000000000000000000001"};
  for (std::string const &d : digits) {
    for (size_t integer = 1; integer <= 25; integer++) {
      for (size_t fraction = 0; fraction <= 25; fraction++) {
        std::string number = d.substr(0, integer);
        if (fraction > 0) {
          number += '.';
          number += d.substr(0, fraction);
        }
        check(number, {});
        check(number + "e-5", {});
        for (uint32_t ender : enders) {
          // Digits after the ender must be ignored.
          std::vector<uint32_t> suffix{ender};
          for (size_t after = 0; after <= 9; after++) {
            check(number, suffix);
            suffix.push_back(uint32_t('1' + after % 9));
          }
        }
      }
    }
  }
  std::printf("%zu checks: ok\n", checks);
  return EXIT_SUCCESS;
}
