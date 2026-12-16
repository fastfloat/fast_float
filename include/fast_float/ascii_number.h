#ifndef FASTFLOAT_ASCII_NUMBER_H
#define FASTFLOAT_ASCII_NUMBER_H

#include <cctype>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <type_traits>

#include "float_common.h"

#ifdef FASTFLOAT_SSE2
#include <emmintrin.h>
#endif

#ifdef FASTFLOAT_NEON
#include <arm_neon.h>
#endif

namespace fast_float {

template <typename UC> fastfloat_really_inline constexpr bool has_simd_opt() {
#ifdef FASTFLOAT_HAS_SIMD
  return std::is_same<UC, char16_t>::value;
#else
  return false;
#endif
}

// Next function can be micro-optimized, but compilers are entirely
// able to optimize it well.
template <typename UC>
fastfloat_really_inline constexpr bool is_integer(UC c) noexcept {
  // UC can be signed (wchar_t is a signed int on Linux and macOS), and the
  // subtraction is then promoted to int and overflows for code units near the
  // bottom of the range. Subtracting in the unsigned type wraps instead, which
  // selects the same code units, as ch_to_digit already does.
  using UnsignedUC = typename std::make_unsigned<UC>::type;
  return static_cast<UnsignedUC>(static_cast<UnsignedUC>(c) -
                                 static_cast<UnsignedUC>(UC('0'))) <= 9u;
}

fastfloat_really_inline constexpr uint64_t byteswap(uint64_t val) {
  return (val & 0xFF00000000000000) >> 56 | (val & 0x00FF000000000000) >> 40 |
         (val & 0x0000FF0000000000) >> 24 | (val & 0x000000FF00000000) >> 8 |
         (val & 0x00000000FF000000) << 8 | (val & 0x0000000000FF0000) << 24 |
         (val & 0x000000000000FF00) << 40 | (val & 0x00000000000000FF) << 56;
}

fastfloat_really_inline constexpr uint32_t byteswap_32(uint32_t val) {
  return (val >> 24) | ((val >> 8) & 0x0000FF00u) | ((val << 8) & 0x00FF0000u) |
         (val << 24);
}

// Read 8 UC into a u64. Truncates UC if not char.
template <typename UC>
fastfloat_really_inline FASTFLOAT_CONSTEXPR20 uint64_t
read8_to_u64(UC const *chars) {
  if (cpp20_and_in_constexpr() || !std::is_same<UC, char>::value) {
    uint64_t val = 0;
    for (int i = 0; i < 8; ++i) {
      val |= uint64_t(uint8_t(*chars)) << (i * 8);
      ++chars;
    }
    return val;
  }
  uint64_t val;
  ::memcpy(&val, chars, sizeof(uint64_t));
#if FASTFLOAT_IS_BIG_ENDIAN == 1
  // Need to read as-if the number was in little-endian order.
  val = byteswap(val);
#endif
  return val;
}

// Read 4 UC into a u32. Truncates UC if not char.
template <typename UC>
fastfloat_really_inline FASTFLOAT_CONSTEXPR20 uint32_t
read4_to_u32(UC const *chars) {
  if (cpp20_and_in_constexpr() || !std::is_same<UC, char>::value) {
    uint32_t val = 0;
    for (int i = 0; i < 4; ++i) {
      val |= uint32_t(uint8_t(*chars)) << (i * 8);
      ++chars;
    }
    return val;
  }
  uint32_t val;
  ::memcpy(&val, chars, sizeof(uint32_t));
#if FASTFLOAT_IS_BIG_ENDIAN == 1
  val = byteswap_32(val);
#endif
  return val;
}
#ifdef FASTFLOAT_SSE2

fastfloat_really_inline uint64_t simd_read8_to_u64(__m128i const data) {
  FASTFLOAT_SIMD_DISABLE_WARNINGS
  __m128i const packed = _mm_packus_epi16(data, data);
#ifdef FASTFLOAT_64BIT
  return uint64_t(_mm_cvtsi128_si64(packed));
#else
  uint64_t value;
  // Visual Studio + older versions of GCC don't support _mm_storeu_si64
  _mm_storel_epi64(reinterpret_cast<__m128i *>(&value), packed);
  return value;
#endif
  FASTFLOAT_SIMD_RESTORE_WARNINGS
}

fastfloat_really_inline uint64_t simd_read8_to_u64(char16_t const *chars) {
  FASTFLOAT_SIMD_DISABLE_WARNINGS
  return simd_read8_to_u64(
      _mm_loadu_si128(reinterpret_cast<__m128i const *>(chars)));
  FASTFLOAT_SIMD_RESTORE_WARNINGS
}

#elif defined(FASTFLOAT_NEON)

fastfloat_really_inline uint64_t simd_read8_to_u64(uint16x8_t const data) {
  FASTFLOAT_SIMD_DISABLE_WARNINGS
  uint8x8_t utf8_packed = vmovn_u16(data);
  return vget_lane_u64(vreinterpret_u64_u8(utf8_packed), 0);
  FASTFLOAT_SIMD_RESTORE_WARNINGS
}

fastfloat_really_inline uint64_t simd_read8_to_u64(char16_t const *chars) {
  FASTFLOAT_SIMD_DISABLE_WARNINGS
  return simd_read8_to_u64(
      vld1q_u16(reinterpret_cast<uint16_t const *>(chars)));
  FASTFLOAT_SIMD_RESTORE_WARNINGS
}

#endif // FASTFLOAT_SSE2

// MSVC SFINAE is broken pre-VS2017
#if defined(_MSC_VER) && _MSC_VER <= 1900
template <typename UC>
#else
template <typename UC, FASTFLOAT_ENABLE_IF(!has_simd_opt<UC>()) = 0>
#endif
// dummy for compile
uint64_t simd_read8_to_u64(UC const *) {
  return 0;
}

// credit  @aqrit
fastfloat_really_inline FASTFLOAT_CONSTEXPR14 uint32_t
parse_eight_digits_unrolled(uint64_t val) {
  uint64_t const mask = 0x000000FF000000FF;
  uint64_t const mul1 = 0x000F424000000064; // 100 + (1000000ULL << 32)
  uint64_t const mul2 = 0x0000271000000001; // 1 + (10000ULL << 32)
  val -= 0x3030303030303030;
  val = (val * 10) + (val >> 8); // val = (val * 2561) >> 8;
  val = (((val & mask) * mul1) + (((val >> 16) & mask) * mul2)) >> 32;
  return uint32_t(val);
}

// Same as parse_eight_digits_unrolled(uint64_t), but each byte already holds
// the value of its digit (0..9) instead of its ASCII code. Zero bytes act as
// leading zeros.
fastfloat_really_inline FASTFLOAT_CONSTEXPR14 uint32_t
parse_eight_digit_values_unrolled(uint64_t val) {
  uint64_t const mask = 0x000000FF000000FF;
  uint64_t const mul1 = 0x000F424000000064; // 100 + (1000000ULL << 32)
  uint64_t const mul2 = 0x0000271000000001; // 1 + (10000ULL << 32)
  val = (val * 10) + (val >> 8);            // val = (val * 2561) >> 8;
  val = (((val & mask) * mul1) + (((val >> 16) & mask) * mul2)) >> 32;
  return uint32_t(val);
}

// Call this if chars are definitely 8 digits.
template <typename UC>
fastfloat_really_inline FASTFLOAT_CONSTEXPR20 uint32_t
parse_eight_digits_unrolled(UC const *chars) noexcept {
  if (cpp20_and_in_constexpr() || !has_simd_opt<UC>()) {
    return parse_eight_digits_unrolled(read8_to_u64(chars)); // truncation okay
  }
  return parse_eight_digits_unrolled(simd_read8_to_u64(chars));
}

// credit @aqrit
fastfloat_really_inline constexpr bool
is_made_of_eight_digits_fast(uint64_t val) noexcept {
  return !((((val + 0x4646464646464646) | (val - 0x3030303030303030)) &
            0x8080808080808080));
}

fastfloat_really_inline constexpr bool
is_made_of_four_digits_fast(uint32_t val) noexcept {
  return !((((val + 0x46464646) | (val - 0x30303030)) & 0x80808080));
}

fastfloat_really_inline FASTFLOAT_CONSTEXPR14 uint32_t
parse_four_digits_unrolled(uint32_t val) noexcept {
  val -= 0x30303030;
  val = (val * 10) + (val >> 8);
  return (((val & 0x00FF00FF) * 0x00640001) >> 16) & 0xFFFF;
}

#ifdef FASTFLOAT_HAS_SIMD

// Call this if chars might not be 8 digits.
// Using this style (instead of is_made_of_eight_digits_fast() then
// parse_eight_digits_unrolled()) ensures we don't load SIMD registers twice.
fastfloat_really_inline FASTFLOAT_CONSTEXPR20 bool
simd_parse_if_eight_digits_unrolled(char16_t const *chars,
                                    uint64_t &i) noexcept {
  if (cpp20_and_in_constexpr()) {
    return false;
  }
#ifdef FASTFLOAT_SSE2
  FASTFLOAT_SIMD_DISABLE_WARNINGS
  __m128i const data =
      _mm_loadu_si128(reinterpret_cast<__m128i const *>(chars));

  // (x - '0') <= 9
  // http://0x80.pl/articles/simd-parsing-int-sequences.html
  __m128i const t0 = _mm_add_epi16(data, _mm_set1_epi16(32720));
  __m128i const t1 = _mm_cmpgt_epi16(t0, _mm_set1_epi16(-32759));

  if (_mm_movemask_epi8(t1) == 0) {
    i = i * 100000000 + parse_eight_digits_unrolled(simd_read8_to_u64(data));
    return true;
  } else
    return false;
  FASTFLOAT_SIMD_RESTORE_WARNINGS
#elif defined(FASTFLOAT_NEON)
  FASTFLOAT_SIMD_DISABLE_WARNINGS
  uint16x8_t const data = vld1q_u16(reinterpret_cast<uint16_t const *>(chars));

  // (x - '0') <= 9
  // http://0x80.pl/articles/simd-parsing-int-sequences.html
  uint16x8_t const t0 = vsubq_u16(data, vmovq_n_u16('0'));
  uint16x8_t const mask = vcltq_u16(t0, vmovq_n_u16('9' - '0' + 1));

  if (vminvq_u16(mask) == 0xFFFF) {
    i = i * 100000000 + parse_eight_digits_unrolled(simd_read8_to_u64(data));
    return true;
  } else
    return false;
  FASTFLOAT_SIMD_RESTORE_WARNINGS
#else
  static_cast<void>(chars);
  static_cast<void>(i);
  return false;
#endif // FASTFLOAT_SSE2
}

#endif // FASTFLOAT_HAS_SIMD

// MSVC SFINAE is broken pre-VS2017
#if defined(_MSC_VER) && _MSC_VER <= 1900
template <typename UC>
#else
template <typename UC, FASTFLOAT_ENABLE_IF(!has_simd_opt<UC>()) = 0>
#endif
// dummy for compile
bool simd_parse_if_eight_digits_unrolled(UC const *, uint64_t &) {
  return 0;
}

template <typename UC, FASTFLOAT_ENABLE_IF(!std::is_same<UC, char>::value) = 0>
fastfloat_really_inline FASTFLOAT_CONSTEXPR20 void
loop_parse_if_eight_digits(UC const *&p, UC const *const pend, uint64_t &i) {
  if (!has_simd_opt<UC>()) {
    return;
  }
  while ((std::distance(p, pend) >= 8) &&
         simd_parse_if_eight_digits_unrolled(
             p, i)) { // in rare cases, this will overflow, but that's ok
    p += 8;
  }
}

fastfloat_really_inline FASTFLOAT_CONSTEXPR20 void
loop_parse_if_eight_digits(char const *&p, char const *const pend,
                           uint64_t &i) {
  // optimizes better than parse_if_eight_digits_unrolled() for UC = char.
  while ((std::distance(p, pend) >= 8) &&
         is_made_of_eight_digits_fast(read8_to_u64(p))) {
    i = i * 100000000 +
        parse_eight_digits_unrolled(read8_to_u64(
            p)); // in rare cases, this will overflow, but that's ok
    p += 8;
  }
  // Consume a remaining 4-7 digit run in a single SWAR step instead of
  // byte-by-byte (reuses the existing 4-digit helpers). The parsed result is
  // identical either way. Historically gated to clang because gcc regressed on
  // short remainders, but that verdict predates the span-elision restructure;
  // with the leaner hot path the 4-digit step now wins on gcc as well.
  if ((pend - p) >= 4) {
    uint32_t const val4 = read4_to_u32(p);
    if (is_made_of_four_digits_fast(val4)) {
      i = i * 10000 +
          parse_four_digits_unrolled(val4); // may overflow, that's ok
      p += 4;
    }
  }
}

// Entry k of int_luts::digit_weights. The 64-bit constants of the integer
// kernels come from here (the 32-bit ones stay immediates). On x86, read
// through a volatile value, each stays a memory operand instead of a
// register. Elsewhere a volatile read is one more load per use.
fastfloat_really_inline FASTFLOAT_CONSTEXPR20 uint64_t
from_table(size_t k) noexcept {
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) ||             \
    defined(_M_IX86)
  if (!cpp20_and_in_constexpr()) {
    return static_cast<uint64_t const volatile &>(int_luts<>::digit_weights[k]);
  }
#endif
  return int_luts<>::digit_weights[k];
}

// The bytes of int_luts::digit_weights at byte offset i, the first byte least
// significant, as read8_to_u64 and read4_to_u32 read characters.
template <typename V> fastfloat_really_inline V from_table_bytes(size_t i) {
  V v;
  ::memcpy(&v, reinterpret_cast<char const *>(int_luts<>::digit_weights) + i,
           sizeof(v));
#if FASTFLOAT_IS_BIG_ENDIAN == 1
  v = sizeof(V) == 8 ? V(byteswap(uint64_t(v))) : V(byteswap_32(uint32_t(v)));
#endif
  return v;
}

// Whether a number of this magnitude and sign does not fit in T: the bound is
// max(T), or -min(T) = max(T) + 1 when negative.
template <typename T>
fastfloat_really_inline FASTFLOAT_CONSTEXPR14 bool
overflows(uint64_t magnitude, bool negative) noexcept {
#ifndef __clang__
  // A sign-bit test: GCC otherwise builds the bound as a 64-bit constant.
  FASTFLOAT_IF_CONSTEXPR17(std::is_signed<T>::value && sizeof(T) == 8) {
    return ((magnitude & (magnitude - uint64_t(negative))) >> 63) != 0;
  }
#endif
  return magnitude >
         uint64_t((std::numeric_limits<T>::max)()) + uint64_t(negative);
}

// The value of eight digit values (0..9), the first byte most significant.
fastfloat_really_inline FASTFLOAT_CONSTEXPR20 uint64_t
value_of_eight_digits(uint64_t v) noexcept {
  v = (v * 2561) >> 8;
  v = ((v & from_table(k_00ff)) * 6553601) >> 16;
  return ((v & from_table(k_0000ffff)) * from_table(k_10000_1)) >> 32;
}

#ifdef FASTFLOAT_64BIT
// The value of the first n (0 to 7) digit values (0..9) in values, the first
// byte most significant. The bytes past n may hold anything: their weight in
// the table is 0.
fastfloat_really_inline FASTFLOAT_CONSTEXPR14 uint32_t
value_of_leading_digits(uint64_t values, size_t n) noexcept {
  uint64_t const *const lut = int_luts<>::digit_weights + n;
  uint64_t const pairs = values * 2561;
  uint64_t const mask = lut[leading_masks];
  return uint32_t(((pairs & mask) * lut[leading_weights_low] +
                   ((pairs >> 16) & mask) * lut[leading_weights_high]) >>
                  40);
}

// The value of n digits (1 to 3) held in 16-bit lanes.
fastfloat_really_inline FASTFLOAT_CONSTEXPR14 uint32_t value_of_digit_lanes(
    uint64_t lanes, uint64_t const *weights, size_t n) noexcept {
  return uint32_t((lanes * weights[n]) >> 48);
}

// The first three bytes of values in 16-bit lanes.
fastfloat_really_inline uint64_t digit_lanes(uint32_t values) noexcept {
#ifdef __clang__
  return uint64_t(values & 0xFFu) | (uint64_t(values & 0xFF00u) << 8) |
         (uint64_t(values & 0xFF0000u) << 16);
#else
  // Masked in 32 bits: GCC otherwise masks with a 64-bit constant.
  uint64_t third = values & 0xFF0000u;
  FASTFLOAT_OPAQUE(third);
  return uint64_t(values & 0xFFu) | (uint64_t(values & 0xFF00u) << 8) |
         (third << 16);
#endif
}

// Parses the len (1 to 3) characters at p if they are all digits, without
// branches and without reading outside [p, p + len): p[0], p[len / 2] and
// p[len - 1] go in 16-bit lanes, and the weights of the repeated lanes are 0.
// Returns false if a character is not a digit (value is then meaningless).
template <typename UC, typename V>
fastfloat_really_inline bool parse_one_to_three_digits(UC const *p, size_t len,
                                                       V &value) noexcept {
  uint64_t const tail = static_cast<uint8_t>(p[len - 1]);
  uint64_t const middle = uint64_t(static_cast<uint8_t>(p[len / 2])) << 16;
  uint64_t const head =
      (uint64_t(static_cast<uint8_t>(p[0])) << 32) ^ from_table(k_0030_x3);
  uint64_t head_tail = head ^ tail;
  // middle is ready last; keep compilers from regrouping the XORs.
  FASTFLOAT_OPAQUE(head_tail);
  uint64_t const lanes = head_tail ^ middle;
  V v = value_of_digit_lanes(
      lanes, int_luts<>::digit_weights + one_to_three_weights, len);
  // The multiply does not wait for the digit test, and the range test of the
  // caller stays a compare.
  FASTFLOAT_OPAQUE(v);
  value = v;
  return ((lanes + from_table(k_0006_x3)) & from_table(k_fff0_x3)) == 0;
}

// Parses the len (4 to 7) characters at p if they are all digits
// Returns false if a character is not a digit.
template <typename UC, typename V>
fastfloat_really_inline bool parse_four_to_seven_digits(UC const *p, size_t len,
                                                        V &value) noexcept {
  uint64_t const head = read4_to_u32(p);
  uint64_t const tail = read4_to_u32(p + len - 4);
  uint64_t const head_values = head ^ from_table(k_30);
  uint64_t const values = head_values ^ (tail << 32);
  if (((values + from_table(k_76)) | values) & from_table(k_80)) {
    return false;
  }
  uint64_t const *const lut = int_luts<>::digit_weights + len;
  uint64_t const lead = (values & 0xFF) * lut[four_to_seven_lead_weights];
  uint64_t const pairs = values * 2561;
  uint64_t m = lut[four_to_seven_pair_masks];
  m &= pairs;
  FASTFLOAT_OPAQUE(m);
  value =
      V((m * lut[four_to_seven_pair_weights] + (lead + (pairs >> 16))) >> 40);
  return true;
}

// The value of four digit values (0..9), the first byte most significant.
fastfloat_really_inline FASTFLOAT_CONSTEXPR14 uint32_t
value_of_four_digits(uint32_t v) noexcept {
  v = (v * 2561) >> 8;
  return ((v & 0x00FF00FF) * 0x00640001) >> 16;
}

// The number of digits (0 to 8) at the start of eight bytes.
fastfloat_really_inline size_t leading_digit_count(uint64_t w) noexcept {
  uint64_t const non_digits =
      ((w + from_table(k_46)) | (w - from_table(k_30))) & from_table(k_80);
  return non_digits == 0 ? 8 : size_t(countr_zero_64(non_digits) >> 3);
}
#endif

enum class parse_error {
  no_error,
  // [JSON-only] The minus sign must be followed by an integer.
  missing_integer_after_sign,
  // A sign must be followed by an integer or dot.
  missing_integer_or_dot_after_sign,
  // [JSON/JavaScript-only] The integer part must not have leading zeros.
  leading_zeros_in_integer_part,
  // [JSON-only] The integer part must have at least one digit.
  no_digits_in_integer_part,
  // [JSON-only] If there is a decimal point, there must be digits in the
  // fractional part.
  no_digits_in_fractional_part,
  // The mantissa must have at least one digit.
  no_digits_in_mantissa,
  // Scientific notation requires an exponential part.
  missing_exponential_part,
  // [JavaScript-only, sloppy mode] The integer part is a legacy octal literal
  // (a leading zero followed by octal digits only), which is not a decimal
  // number. Parse it in base 8 instead.
  legacy_octal_integer_part,
};

template <typename UC> struct parsed_number_string_t {
  int64_t exponent{0};
  uint64_t mantissa{0};
  UC const *lastmatch{nullptr};
  // The field order matters: placing 'error' next to the booleans avoids
  // padding, keeping the struct at 64 bytes on 64-bit systems instead of 72.
  // See https://github.com/fastfloat/fast_float/issues/418
  parse_error error{parse_error::no_error};
  bool negative{false};
  bool valid{false};
  bool too_many_digits{false};
  // contains the range of the significant digits
  span<UC const> integer{};  // non-nullable
  span<UC const> fraction{}; // nullable
};

using byte_span = span<char const>;
using parsed_number_string = parsed_number_string_t<char>;

template <typename UC>
fastfloat_really_inline FASTFLOAT_CONSTEXPR20 parsed_number_string_t<UC>
report_parse_error(UC const *p, parse_error error) {
  parsed_number_string_t<UC> answer;
  answer.valid = false;
  answer.lastmatch = p;
  answer.error = error;
  return answer;
}

// Parses short inputs such as "-12.5" or "731" in a few bitwise operations,
// without any branch that depends on the content: the sign, the position of
// the decimal point and the number of digits are often unpredictable. The input
// [p, pend) must have between 1 and 8 characters. It must be made only of
// digits, with at most one decimal point and an optional leading sign, and have
// at least one digit; otherwise we return false and the caller falls back to
// the general parser (which handles exponents, errors, infinity, etc.).
template <typename UC>
fastfloat_really_inline bool
parse_short_number(UC const *p, UC const *pend, UC decimal_point,
                   bool allow_plus, uint64_t &mantissa, int64_t &exponent,
                   bool &negative) noexcept {
  if (!std::is_same<UC, char>::value) {
    return false;
  }
  uint64_t const ones = 0x0101010101010101;
  uint64_t const high = 0x8080808080808080;
  uint32_t const n = uint32_t(pend - p); // in [1, 8]
  // We load the n characters in w (first character in the least significant
  // byte), padded with zeros, using at most three loads and no loop.
  uint64_t w;
  if (n >= 4) {
    uint32_t lo, hi;
    ::memcpy(&lo, p, 4);
    ::memcpy(&hi, pend - 4, 4); // overlaps lo when n < 8
#if FASTFLOAT_IS_BIG_ENDIAN == 1
    lo = byteswap_32(lo);
    hi = byteswap_32(hi);
#endif
    w = uint64_t(lo) | (uint64_t(hi) << (8 * (n - 4)));
  } else {
    w = uint64_t(uint8_t(p[0])) |
        (uint64_t(uint8_t(p[n / 2])) << (8 * (n / 2))) |
        (uint64_t(uint8_t(p[n - 1])) << (8 * (n - 1)));
  }
  // Per byte, the high bit tells us whether it is one of our n characters.
  uint64_t const in_range = (~uint64_t(0) >> (64 - 8 * n)) & high;
  // Setting the high bit of each byte prevents borrows between bytes.
  // Bytes that already have it set, such as 0xB0..0xB9, are not digits.
  uint64_t const ascii = high & ~w;
  uint64_t const x = w | high;
  uint64_t const digits =
      ((x - 0x30 * ones) & ~(x - 0x3a * ones) & ascii) & in_range;
  uint64_t const z = w ^ (uint64_t(uint8_t(decimal_point)) * ones);
  uint64_t const dot = ~(((z & ~high) + ~high) | z) & high & in_range;
  uint8_t const first = uint8_t(w);
  bool const has_sign =
      (first == uint8_t('-')) || (allow_plus && first == uint8_t('+'));
  // the high bit of the last decimal point (or 0 if there is none)
  int const lz = leading_zeroes(dot | 1);
  int const last_dot_bit = 63 - lz;
  // We need at least one digit, at most one decimal point (once the last
  // one is shifted to the top bit, no other remains), and nothing else.
  if (((digits | dot | (uint64_t(has_sign) << 7)) ^ in_range) |
      ((dot << lz) & 0x7fffffffffffffff) | uint64_t(digits == 0)) {
    return false;
  }
  negative = (first == uint8_t('-'));
  // We remove the decimal point: the bytes after it move down by one.
  uint64_t const before_dot = (dot >> 7) - 1; // all ones if there is no dot
  uint64_t c = (w & before_dot) | ((w >> 8) & ~before_dot);
  // The sign becomes a leading zero.
  c ^= uint64_t(has_sign) * (first ^ uint8_t('0'));
  uint32_t const length = n - uint32_t(dot != 0); // in [1, 8]
  // The digit values, right-aligned so that the missing leading digits are
  // zeros: the bytes after the last digit are shifted out.
  uint64_t d = (c ^ 0x3030303030303030) << (8 * (8 - length));
  // as in parse_eight_digits_unrolled, after the subtraction of '0'
  d = (d * 10) + (d >> 8);
  mantissa = (((d & 0x000000FF000000FF) * (100 + (1000000ULL << 32))) +
              (((d >> 16) & 0x000000FF000000FF) * (1 + (10000ULL << 32)))) >>
             32;
  // minus the number of digits after the decimal point
  exponent = (dot != 0) ? -int64_t(n - 1 - uint32_t(last_dot_bit) / 8) : 0;
  return true;
}

// Assuming that you use no more than 19 digits, this will
// parse an ASCII string.
//
// store_spans is a *runtime* flag (not a template parameter, deliberately: a
// template would create a second instantiation of this whole function and the
// extra icache pressure wipes out the gain). When false, the integer/fraction
// spans (read only by the rare digit_comp slow path) are not materialized,
// which keeps the fat parsed_number_string_t off the hot path. The caller
// re-parses with store_spans=true if the slow path is actually reached.
//
// branchless_sign is set with performance_hints::unpredictable_sign. It is a
// template parameter so that the sign skip is chosen at compile time: given an
// ordinary if, GCC turns the skip back into a branch on the sign.
template <bool basic_json_fmt, bool basic_javascript_fmt, typename UC,
          bool branchless_sign = false>
fastfloat_really_inline FASTFLOAT_CONSTEXPR20 parsed_number_string_t<UC>
parse_number_string_impl(UC const *p, UC const *pend,
                         parse_options_t<UC> options,
                         bool store_spans) noexcept {
  chars_format const fmt = detail::adjust_for_feature_macros(options.format);
  UC const decimal_point = options.decimal_point;

  parsed_number_string_t<UC> answer;
  answer.valid = false;
  answer.too_many_digits = false;
  // assume p < pend, so dereference without checks;
  answer.negative = (*p == UC('-'));
  // C++17 20.19.3.(7.1) explicitly forbids '+' sign here
  bool const has_sign =
      (*p == UC('-')) || (uint64_t(fmt & chars_format::allow_leading_plus) &&
                          !basic_json_fmt && *p == UC('+'));
  FASTFLOAT_IF_CONSTEXPR17(branchless_sign && !basic_json_fmt &&
                           !basic_javascript_fmt) {
    uint64_t const c =
        uint64_t(static_cast<typename std::make_unsigned<UC>::type>(*p));
    uint64_t skip = (((c ^ uint64_t('-')) - 1) >> 63);
    if (uint64_t(fmt & chars_format::allow_leading_plus)) {
      skip |= (((c ^ uint64_t('+')) - 1) >> 63);
    }
    p += skip;
  }
  else if (has_sign) {
    ++p;
    if (p == pend) {
      return report_parse_error<UC>(
          p, parse_error::missing_integer_or_dot_after_sign);
    }
    FASTFLOAT_IF_CONSTEXPR17(basic_json_fmt) {
      if (!is_integer(*p)) { // a sign must be followed by an integer
        return report_parse_error<UC>(p,
                                      parse_error::missing_integer_after_sign);
      }
    }
    else {
      if (!is_integer(*p) &&
          (*p !=
           decimal_point)) { // a sign must be followed by an integer or the dot
        return report_parse_error<UC>(
            p, parse_error::missing_integer_or_dot_after_sign);
      }
    }
  }
  UC const *const start_digits = p;

  uint64_t i = 0; // an unsigned int avoids signed overflows (which are bad)

  // Straight-line unroll of the integer-part scan: most integer parts are
  // 1-5 digits, so peeling the first iterations eliminates the loop back-edge
  // for the common case. Semantics are identical to the original `while` loop:
  // i = 10*i + digit, advancing p.
  if ((p != pend) && is_integer(*p)) {
    i = uint64_t(*p - UC('0'));
    ++p;
    if ((p != pend) && is_integer(*p)) {
      i = 10 * i + uint64_t(*p - UC('0'));
      ++p;
      if ((p != pend) && is_integer(*p)) {
        i = 10 * i + uint64_t(*p - UC('0'));
        ++p;
        if ((p != pend) && is_integer(*p)) {
          i = 10 * i + uint64_t(*p - UC('0'));
          ++p;
          if ((p != pend) && is_integer(*p)) {
            i = 10 * i + uint64_t(*p - UC('0'));
            ++p;
            while ((p != pend) && is_integer(*p)) {
              // a multiplication by 10 is cheaper than an arbitrary integer
              // multiplication
              i = 10 * i +
                  uint64_t(*p - UC('0')); // might overflow, handled later
              ++p;
            }
          }
        }
      }
    }
  }
  UC const *const end_of_integer_part = p;
  int64_t digit_count = int64_t(end_of_integer_part - start_digits);
  if (store_spans) {
    answer.integer = span<UC const>(start_digits, size_t(digit_count));
  }
  FASTFLOAT_IF_CONSTEXPR17(basic_json_fmt) {
    // at least 1 digit in integer part, without leading zeros
    if (digit_count == 0) {
      return report_parse_error<UC>(p, parse_error::no_digits_in_integer_part);
    }
    if ((start_digits[0] == UC('0') && digit_count > 1)) {
      return report_parse_error<UC>(start_digits,
                                    parse_error::leading_zeros_in_integer_part);
    }
  }
  else FASTFLOAT_IF_CONSTEXPR17(basic_javascript_fmt) {
    // ECMAScript DecimalIntegerLiteral is "0" or a non-zero digit followed by
    // digits: no leading zeros. Unlike JSON, the integer part may be empty
    // (".5"); the no_digits_in_mantissa check below still rejects ".".
    if ((digit_count > 1) && (start_digits[0] == UC('0'))) {
      if (!uint64_t(fmt & detail::basic_javascript_sloppy_fmt)) {
        return report_parse_error<UC>(
            start_digits, parse_error::leading_zeros_in_integer_part);
      }
      // Sloppy mode (Annex B): a NonOctalDecimalIntegerLiteral has a leading
      // zero and at least one digit that is 8 or 9 ("08.5" is 8.5). With
      // octal digits only, it is a LegacyOctalIntegerLiteral ("0775"), which
      // is not a decimal number: report it so the caller can parse it in
      // base 8.
      bool has_non_octal_digit = false;
      for (UC const *q = start_digits; q != end_of_integer_part; ++q) {
        has_non_octal_digit |= (*q >= UC('8'));
      }
      if (!has_non_octal_digit) {
        return report_parse_error<UC>(start_digits,
                                      parse_error::legacy_octal_integer_part);
      }
    }
  }

  int64_t exponent = 0;
  bool const has_decimal_point = (p != pend) && (*p == decimal_point);
  if (has_decimal_point) {
    ++p;
    UC const *before = p;
    // can occur at most twice without overflowing, but let it occur more, since
    // for integers with many digits, digit parsing is the primary bottleneck.
    loop_parse_if_eight_digits(p, pend, i);

    while ((p != pend) && is_integer(*p)) {
      uint8_t digit = uint8_t(*p - UC('0'));
      ++p;
      i = i * 10 + digit; // in rare cases, this will overflow, but that's ok
    }
    exponent = before - p;
    if (store_spans) {
      answer.fraction = span<UC const>(before, size_t(p - before));
    }
    digit_count -= exponent;
  }
  FASTFLOAT_IF_CONSTEXPR17(basic_json_fmt) {
    // at least 1 digit in fractional part
    if (has_decimal_point && exponent == 0) {
      return report_parse_error<UC>(p,
                                    parse_error::no_digits_in_fractional_part);
    }
  }
  else if (digit_count == 0) { // we must have encountered at least one integer!
    // Without a digit or a dot after the sign, we report the sign.
    if (has_sign && !has_decimal_point) {
      return report_parse_error<UC>(
          start_digits, parse_error::missing_integer_or_dot_after_sign);
    }
    return report_parse_error<UC>(p, parse_error::no_digits_in_mantissa);
  }
  int64_t exp_number = 0; // explicit exponential part
  if ((uint64_t(fmt & chars_format::scientific) && (p != pend) &&
       ((UC('e') == *p) || (UC('E') == *p))) ||
      (uint64_t(fmt & detail::basic_fortran_fmt) && (p != pend) &&
       ((UC('+') == *p) || (UC('-') == *p) || (UC('d') == *p) ||
        (UC('D') == *p)))) {
    UC const *location_of_e = p;
    if ((UC('e') == *p) || (UC('E') == *p) || (UC('d') == *p) ||
        (UC('D') == *p)) {
      ++p;
    }
    bool neg_exp = false;
    if ((p != pend) && (UC('-') == *p)) {
      neg_exp = true;
      ++p;
    } else if ((p != pend) &&
               (UC('+') ==
                *p)) { // '+' on exponent is allowed by C++17 20.19.3.(7.1)
      ++p;
    }
    if ((p == pend) || !is_integer(*p)) {
      if (!uint64_t(fmt & chars_format::fixed)) {
        // The exponential part is invalid for scientific notation, so it must
        // be a trailing token for fixed notation. However, fixed notation is
        // disabled, so report a scientific notation error.
        return report_parse_error<UC>(p, parse_error::missing_exponential_part);
      }
      // Otherwise, we will be ignoring the 'e'.
      p = location_of_e;
    } else {
      // We stop accumulating at 2^59: the digits of the significand shift the
      // exponent by one per digit, so by much less than 2^59 for any string
      // that fits in memory, and they cannot bring such an exponent back into
      // range. Stopping earlier would be wrong: a long run of zeros such as
      // 0.000...0001e300000000 must keep its whole exponent.
      while ((p != pend) && is_integer(*p)) {
        uint8_t digit = uint8_t(*p - UC('0'));
        if (exp_number < (int64_t(1) << 59)) {
          exp_number = 10 * exp_number + digit;
        }
        ++p;
      }
      if (neg_exp) {
        exp_number = -exp_number;
      }
      exponent += exp_number;
    }
  } else {
    // If it scientific and not fixed, we have to bail out.
    if (uint64_t(fmt & chars_format::scientific) &&
        !uint64_t(fmt & chars_format::fixed)) {
      return report_parse_error<UC>(p, parse_error::missing_exponential_part);
    }
  }
  answer.lastmatch = p;
  answer.valid = true;

  // If we frequently had to deal with long strings of digits,
  // we could extend our code by using a 128-bit integer instead
  // of a 64-bit integer. However, this is uncommon.
  //
  // We can deal with up to 19 digits.
  if (digit_count > 19) { // this is uncommon
    // It is possible that the integer had an overflow.
    // We have to handle the case where we have 0.0000somenumber.
    // We need to be mindful of the case where we only have zeroes...
    // E.g., 0.000000000...000.
    UC const *start = start_digits;
    while ((start != pend) && (*start == UC('0') || *start == decimal_point)) {
      if (*start == UC('0')) {
        digit_count--;
      }
      start++;
    }

    if (digit_count > 19) {
      answer.too_many_digits = true;
      // The truncation recompute below reads the integer/fraction spans. When
      // store_spans is false we didn't materialize them, so just flag
      // too_many_digits; the caller re-parses with store_spans=true to obtain
      // the corrected mantissa/exponent before taking the slow path.
      if (store_spans) {
        // Let us start again, this time, avoiding overflows.
        // We don't need to call if is_integer, since we use the
        // pre-tokenized spans from above.
        i = 0;
        p = answer.integer.ptr;
        UC const *int_end = p + answer.integer.len();
        uint64_t const minimal_nineteen_digit_integer{1000000000000000000};
        while ((i < minimal_nineteen_digit_integer) && (p != int_end)) {
          i = i * 10 + uint64_t(*p - UC('0'));
          ++p;
        }
        if (i >= minimal_nineteen_digit_integer) { // We have a big integer
          exponent = end_of_integer_part - p + exp_number;
        } else { // We have a value with a fractional component.
          p = answer.fraction.ptr;
          UC const *frac_end = p + answer.fraction.len();
          while ((i < minimal_nineteen_digit_integer) && (p != frac_end)) {
            i = i * 10 + uint64_t(*p - UC('0'));
            ++p;
          }
          exponent = answer.fraction.ptr - p + exp_number;
        }
        // We have now corrected both exponent and i, to a truncated value
      }
    }
  }
  answer.exponent = exponent;
  answer.mantissa = i;
  return answer;
}

// Cold instantiation of the parser: the ECMAScript integer-part rule costs two
// error returns plus the Annex B octal scan, and parse_number_string_impl is
// force-inlined, so an inlined javascript body would enlarge the frame of every
// caller that never asks for it. Out of line, it costs those callers nothing.
template <typename UC>
fastfloat_never_inline FASTFLOAT_CONSTEXPR20 parsed_number_string_t<UC>
parse_number_string_javascript(UC const *p, UC const *pend,
                               parse_options_t<UC> options,
                               bool store_spans) noexcept {
  return parse_number_string_impl<false, true, UC>(p, pend, options,
                                                   store_spans);
}

// Public entry point, behaviour unchanged: chars_format::javascript is still
// honoured, it is just selected here once instead of being re-tested inside the
// parser loop. Callers that have already ruled the format out (see
// from_chars_float_advanced) should call parse_number_string_impl directly so
// that not even this test reaches their hot path.
template <bool basic_json_fmt, typename UC>
fastfloat_really_inline FASTFLOAT_CONSTEXPR20 parsed_number_string_t<UC>
parse_number_string(UC const *p, UC const *pend, parse_options_t<UC> options,
                    bool store_spans = true) noexcept {
  // JSON and JavaScript are mutually exclusive, so only the non-JSON
  // instantiation has to look at the flag.
  FASTFLOAT_IF_CONSTEXPR17(!basic_json_fmt) {
    // We have to disable -Wc++20-extensions for the [[unlikely]] attribute
    // See comment for @jwakely at
    // https://github.com/fastfloat/fast_float/pull/387#discussion_r3366943539
#ifdef __clang__
#pragma clang diagnostic push
#if (!defined(__APPLE_CC__) && __clang_major__ >= 10) || (__clang_major__ >= 13)
#pragma clang diagnostic ignored "-Wc++20-extensions"
#endif
#endif
    if fastfloat_unlikely (uint64_t(options.format &
                                    detail::basic_javascript_fmt)) {
      return parse_number_string_javascript<UC>(p, pend, options, store_spans);
    }
#ifdef __clang__
#pragma clang diagnostic pop
#endif
  }
  return parse_number_string_impl<basic_json_fmt, false, UC>(p, pend, options,
                                                             store_spans);
}

// The end of the digits at p. Out of line: inlined, Clang merges it with the
// leading zero loop at a cost to every integer.
template <typename UC>
fastfloat_never_inline FASTFLOAT_CONSTEXPR20 UC const *
end_of_digits(UC const *p, UC const *const pend) noexcept {
  while (p != pend && is_integer(*p)) {
    p++;
  }
  return p;
}

// We have to disable -Wc++20-extensions for the [[likely]] and [[unlikely]]
// attributes, see issue 427.
#ifdef __clang__
#pragma clang diagnostic push
#if (!defined(__APPLE_CC__) && __clang_major__ >= 10) || (__clang_major__ >= 13)
#pragma clang diagnostic ignored "-Wc++20-extensions"
#endif
#endif
template <typename T, typename UC>
fastfloat_really_inline FASTFLOAT_CONSTEXPR20 from_chars_result_t<UC>
parse_int_string(UC const *p, UC const *pend, T &value,
                 parse_options_t<UC> options) {
  chars_format const fmt = detail::adjust_for_feature_macros(options.format);
  int const base = options.base;

  from_chars_result_t<UC> answer;

  UC const *const first = p;

  bool const negative = (*p == UC('-'));
#ifdef FASTFLOAT_VISUAL_STUDIO
#pragma warning(push)
#pragma warning(disable : 4127)
#endif
  if (!std::is_signed<T>::value && negative) {
#ifdef FASTFLOAT_VISUAL_STUDIO
#pragma warning(pop)
#endif
    answer.ec = std::errc::invalid_argument;
    answer.ptr = first;
    return answer;
  }
  // Skip the sign without a branch: mixed signs mispredict.
  size_t skip = size_t(negative);
  if (uint64_t(fmt & chars_format::allow_leading_plus)) {
    skip |= size_t(*p == UC('+'));
  }
  p += skip;

  UC const *const start_num = p;

#ifdef FASTFLOAT_64BIT
  // 8 and 16-bit signed types, 1 to 7 digits with eight bytes to read. The
  // words at first and first + 1 load at once and the sign picks one, so
  // neither load waits for it; one guard and one branch. Wider types take the
  // step below: there, failing this test on their 8 or more digits would cost
  // every such integer.
  FASTFLOAT_IF_CONSTEXPR17((std::is_signed<T>::value && sizeof(T) <= 2 &&
                            std::is_same<UC, char>::value)) {
    if (base == 10 && pend - first >= 9 && !cpp20_and_in_constexpr()) {
      // Clang otherwise merges them into one load from a chosen address.
      uint64_t w0 = read8_to_u64(first);
      uint64_t w1 = read8_to_u64(first + 1);
      FASTFLOAT_OPAQUE2(w0, w1);
      // The sign tested again on w0, so that GCC selects on the compare
      // instead of on a materialized flag.
      uint8_t const c = uint8_t(w0);
      uint64_t take_w1 = uint64_t(c == '-');
      if (uint64_t(fmt & chars_format::allow_leading_plus)) {
        take_w1 |= uint64_t(c == '+');
      }
      uint64_t const val = w0 ^ ((w0 ^ w1) & (uint64_t(0) - take_w1));
      uint64_t const values = val - from_table(k_30);
      uint64_t const non_digits =
          ((val + from_table(k_46)) | values) & from_table(k_80);
      // The lowest mark past byte 0: a digit first, and a non-digit later.
      if fastfloat_likely ((non_digits & (uint64_t(0) - non_digits)) > 0x80) {
        size_t const n = size_t(countr_zero_64(non_digits) >> 3);
        uint64_t const i = value_of_leading_digits(values, n);
        answer.ptr = p + n;
        uint64_t const neg = uint64_t(negative);
        if (i > uint64_t((std::numeric_limits<T>::max)()) + neg) {
          answer.ec = std::errc::result_out_of_range;
          return answer;
        }
        answer.ec = std::errc();
        value = T((i ^ (uint64_t(0) - neg)) + neg);
        return answer;
      }
    }
  }
#endif

  // Leading zeros are skipped only before the digit loop at the end: the
  // one-step paths below take them as '0' digits, which add nothing to the
  // value, and a test here mispredicts on the integer 0.
  bool has_leading_zeros = false;

  UC const *start_digits = p;

  FASTFLOAT_IF_CONSTEXPR17(
      (std::is_same<T, std::uint8_t>::value && sizeof(UC) == 1)) {
    if (base == 10) {
      const size_t len = static_cast<size_t>(pend - p);
      if (len == 0) {
        if (has_leading_zeros) {
          value = 0;
          answer.ec = std::errc();
          answer.ptr = p;
        } else {
          answer.ec = std::errc::invalid_argument;
          answer.ptr = first;
        }
        return answer;
      }

#ifdef FASTFLOAT_64BIT
      // 1 to 3 characters, all digits.
      if fastfloat_unlikely (len <= 3 && !cpp20_and_in_constexpr()) {
        uint32_t v;
        if fastfloat_likely (parse_one_to_three_digits(p, len, v)) {
          answer.ptr = pend;
          if fastfloat_unlikely (v > 255) {
            answer.ec = std::errc::result_out_of_range;
            return answer;
          }
          value = static_cast<T>(v);
          answer.ec = std::errc();
          return answer;
        }
      }
#endif

      uint32_t digits;

#if FASTFLOAT_HAS_IS_CONSTANT_EVALUATED && FASTFLOAT_HAS_BIT_CAST
      if (std::is_constant_evaluated()) {
        uint8_t str[4]{};
        for (size_t j = 0; j < 4 && j < len; ++j) {
          str[j] = static_cast<uint8_t>(p[j]);
        }
        digits = std::bit_cast<uint32_t>(str);
#if FASTFLOAT_IS_BIG_ENDIAN
        digits = byteswap_32(digits);
#endif
      }
#else
      if (false) {
      }
#endif
      else if (len >= 4) {
        ::memcpy(&digits, p, 4);
#if FASTFLOAT_IS_BIG_ENDIAN
        digits = byteswap_32(digits);
#endif
      } else {
        uint32_t b0 = static_cast<uint8_t>(p[0]);
        uint32_t b1 = (len > 1) ? static_cast<uint8_t>(p[1]) : 0xFFu;
        uint32_t b2 = (len > 2) ? static_cast<uint8_t>(p[2]) : 0xFFu;
        uint32_t b3 = 0xFFu;
        digits = b0 | (b1 << 8) | (b2 << 16) | (b3 << 24);
      }

      // The digit values, in the bytes before the first non-digit.
      uint32_t const values = digits - 0x30303030u;
      uint32_t magic = ((digits + 0x46464646u) | values) & 0x80808080u;
      uint32_t tz =
          static_cast<uint32_t>(countr_zero_32(magic)); // 7, 15, 23, 31, or 32
      // The bytes past len are 0xFF, so nd never passes len.
      uint32_t const nd = tz >> 3;
      if (nd == 0) {
        if (has_leading_zeros) {
          value = 0;
          answer.ec = std::errc();
          answer.ptr = p;
          return answer;
        }
        answer.ec = std::errc::invalid_argument;
        answer.ptr = first;
        return answer;
      }
      // 4 digits or more: past 255, unless they start with '0' (leading zeros
      // are skipped by the loop at the end).
      if (nd > 3 && *p != UC('0')) {
        const UC *q = p + nd;
        size_t rem = len - nd;
        while (rem) {
          if (*q < UC('0') || *q > UC('9'))
            break;
          ++q;
          --rem;
        }
        answer.ec = std::errc::result_out_of_range;
        answer.ptr = q;
        return answer;
      }

      if (nd <= 3) {
#ifdef FASTFLOAT_64BIT
        if (!cpp20_and_in_constexpr()) {
          uint32_t const v = value_of_digit_lanes(
              digit_lanes(values),
              int_luts<>::digit_weights + digit_lanes_weights, nd);
          answer.ptr = p + nd;
          if fastfloat_unlikely (v > 255) {
            answer.ec = std::errc::result_out_of_range;
            return answer;
          }
          value = static_cast<T>(v);
          answer.ec = std::errc();
          return answer;
        }
#endif
        digits ^= 0x30303030u;
        digits <<= ((4 - nd) * 8);

        uint32_t check = ((digits >> 24) & 0xff) | ((digits >> 8) & 0xff00) |
                         ((digits << 8) & 0xff0000);
        if (check > 0x00020505) {
          answer.ec = std::errc::result_out_of_range;
          answer.ptr = p + nd;
          return answer;
        }
        value = static_cast<uint8_t>((0x640a01 * digits) >> 24);
        answer.ec = std::errc();
        answer.ptr = p + nd;
        return answer;
      }
    }
  }

  FASTFLOAT_IF_CONSTEXPR17(
      (std::is_same<T, std::uint16_t>::value && sizeof(UC) == 1)) {
    if (base == 10) {
      const size_t len = size_t(pend - p);
      if (len == 0) {
        if (has_leading_zeros) {
          value = 0;
          answer.ec = std::errc();
          answer.ptr = p;
        } else {
          answer.ec = std::errc::invalid_argument;
          answer.ptr = first;
        }
        return answer;
      }

      if (len >= 4) {
#ifdef FASTFLOAT_64BIT
        // 4 to 7 characters, all digits.
        if (len < 8 && !cpp20_and_in_constexpr()) {
          uint32_t v;
          if fastfloat_likely (parse_four_to_seven_digits(p, len, v)) {
            answer.ptr = pend;
            if (v > 65535) {
              answer.ec = std::errc::result_out_of_range;
              return answer;
            }
            // T: before C++17 this block compiles for every T.
            value = T(v);
            answer.ec = std::errc();
            return answer;
          }
        }
#endif
        uint32_t digits = read4_to_u32(p);
        // Four digits, the first not '0' (a borrow from byte 0 then marks
        // it): leading zeros are skipped by the loop at the end.
        uint32_t const marks = (digits + 0x46464646u) | (digits - 0x30303031u);
        if ((marks & 0x80808080u) == 0) {
          uint32_t v = parse_four_digits_unrolled(digits);
          if (len >= 5 && is_integer(p[4])) {
            v = v * 10 + uint32_t(p[4] - '0');
            if (len >= 6 && is_integer(p[5])) {
              answer.ec = std::errc::result_out_of_range;
              answer.ptr = end_of_digits(p + 5, pend);
              return answer;
            }
            if (v > 65535) {
              answer.ec = std::errc::result_out_of_range;
              answer.ptr = p + 5;
              return answer;
            }
            value = uint16_t(v);
            answer.ec = std::errc();
            answer.ptr = p + 5;
            return answer;
          }
          // 4 digits
          value = uint16_t(v);
          answer.ec = std::errc();
          answer.ptr = p + 4;
          return answer;
        }
#ifdef FASTFLOAT_64BIT
        // 1 to 3 digits, then another character.
        uint32_t const values = digits - 0x30303030u;
        uint32_t const nd =
            uint32_t(countr_zero_32(((digits + 0x46464646u) | values) &
                                    0x80808080u)) >>
            3;
        if (nd - 1 < 3) {
          value = T(value_of_digit_lanes(
              digit_lanes(values),
              int_luts<>::digit_weights + digit_lanes_weights, nd));
          answer.ec = std::errc();
          answer.ptr = p + nd;
          return answer;
        }
#endif
      }
    }
  }

  uint64_t i = 0;
  bool digits_done = false;
#ifdef FASTFLOAT_64BIT
  // An integer given alone, all digits, in one step without loops: 1 to 3
  // characters for 8 and 16-bit types, up to the digits of T for wider ones.
  // Anything else falls through to the code below.
  FASTFLOAT_IF_CONSTEXPR17(sizeof(UC) == 1 && sizeof(T) <= 2) {
    size_t const len = size_t(pend - p);
    if (base == 10 && len - 1 < 3 && !cpp20_and_in_constexpr()) {
      uint32_t v;
      if fastfloat_likely (parse_one_to_three_digits(p, len, v)) {
        answer.ptr = pend;
        if (sizeof(T) == 1 && v > uint32_t((std::numeric_limits<T>::max)()) +
                                      uint32_t(negative)) {
          answer.ec = std::errc::result_out_of_range;
          return answer;
        }
        value = negative ? T(uint64_t(0) - v) : T(v);
        answer.ec = std::errc();
        return answer;
      }
    }
  }
  FASTFLOAT_IF_CONSTEXPR17(sizeof(UC) == 1 && sizeof(T) > 2) {
    size_t const len = size_t(pend - p);
    constexpr size_t max_len = size_t(std::numeric_limits<T>::digits10) + 1;
    if fastfloat_unlikely (base == 10 && len - 1 < max_len &&
                           !cpp20_and_in_constexpr()) {
      uint64_t v;
      bool all_digits;
      if (len < 8) {
        all_digits = len < 4 ? parse_one_to_three_digits(p, len, v)
                             : parse_four_to_seven_digits(p, len, v);
      } else if (max_len <= 16 || len <= 16) {
        // head = p[0..7] and tail = p[len - 8..len - 1], with its first
        // 16 - len bytes masked to zero: v = head * 10^(len - 8) + tail.
        uint64_t const head = read8_to_u64(p);
        uint64_t const head_values = head - from_table(k_30);
        uint64_t non_digits = (head + from_table(k_46)) | head_values;
        v = value_of_eight_digits(head_values) *
            int_luts<>::digit_weights[head_weights + len];
        uint64_t const tail = read8_to_u64(p + len - 8);
        uint64_t const tail_values = tail - from_table(k_30);
        non_digits |= (tail + from_table(k_46)) | tail_values;
        v += value_of_eight_digits(
            tail_values & from_table_bytes<uint64_t>(8 * byte_window + len));
        FASTFLOAT_OPAQUE2(v, non_digits);
        all_digits = (non_digits & from_table(k_80)) == 0;
      } else {
        // head = p[0..7], middle = p[8..11] and tail = p[len - 8..len - 1],
        // with the bytes of tail that repeat middle masked to zero:
        //   v = head * 10^(len - 8) + middle * 10^(len - 12) + tail mod 2^64.
        UC const *q = p;
        FASTFLOAT_OPAQUE(q);
        uint64_t const *const lut = int_luts<>::digit_weights + len;
        uint64_t const head = read8_to_u64(q);
        uint64_t const head_values = head - from_table(k_30);
        uint64_t non_digits = (head + from_table(k_46)) | head_values;
        v = value_of_eight_digits(head_values) * lut[head_weights];
        uint64_t const tail = read8_to_u64(q + len - 8);
        uint64_t const tail_values = tail - from_table(k_30);
        non_digits |= (tail + from_table(k_46)) | tail_values;
        v +=
            value_of_eight_digits(tail_values & from_table_bytes<uint64_t>(
                                                    8 * byte_window - 4 + len));
        uint32_t const middle = read4_to_u32(q + 8);
        uint32_t const middle_values = middle - 0x30303030;
        non_digits |= uint64_t((middle + 0x46464646) | middle_values);
        v += uint64_t(value_of_four_digits(
                 middle_values &
                 from_table_bytes<uint32_t>(8 * byte_window + 4 + len))) *
             lut[middle_weights];
        FASTFLOAT_IF_CONSTEXPR17(max_len == 20) {
          // Only 20 digits may pass 2^64: always from a leading 2 on, and with
          // a leading 1 the value wraps at most once, to below 10^19. Such
          // input is marked as a non-digit and left to the loop below, which
          // reports it.
          uint64_t at_20 = uint64_t(0) - uint64_t(len == 20);

          FASTFLOAT_OPAQUE(at_20);
          non_digits |=
              uint64_t(0) - (((uint64_t(uint8_t(*p)) - uint64_t('1')) |
                              uint64_t(v < from_table(k_1e19))) &
                             at_20);
        }
        // Compute v before the test below, so the loads die early.
        FASTFLOAT_OPAQUE2(v, non_digits);
        all_digits = (non_digits & from_table(k_80)) == 0;
      }
      if fastfloat_likely (all_digits) {
        answer.ptr = pend;
        if fastfloat_unlikely (overflows<T>(v, negative)) {
          answer.ec = std::errc::result_out_of_range;
          return answer;
        }
        value = negative ? T(uint64_t(0) - v) : T(v);
        answer.ec = std::errc();
        return answer;
      }
    }
  }
#endif
  FASTFLOAT_IF_CONSTEXPR17((std::is_same<UC, char>::value)) {
    if (base == 10 && (pend - p) >= 8) {
      // Load eight bytes and mark the high bit of every byte that is not a
      // digit. Borrows and carries only move upwards, so the bytes up to and
      // including the first non-digit are marked correctly, and that is all
      // the trailing-zero count looks at. With 0 to 7 digits, every digit
      // count then takes the same instructions: no loop to mispredict.
      // Prior work: simdjson (PR 3079) and jsonifier (str_to_i.hpp).
      UC const *q = p;
      if (!cpp20_and_in_constexpr()) {
        FASTFLOAT_OPAQUE(q);
      }
      uint64_t val;
      FASTFLOAT_IF_CONSTEXPR17(std::is_signed<T>::value) {
        // Load the words at first and first + 1 at once and pick one, so the
        // load does not wait for the sign test.
        if (p == start_num && pend - first >= 9 && !cpp20_and_in_constexpr()) {
          // Clang otherwise merges them into one load from a chosen address.
          uint64_t w0 = read8_to_u64(first);
          uint64_t w1 = read8_to_u64(first + 1);
          FASTFLOAT_OPAQUE2(w0, w1);
          uint8_t const c = uint8_t(w0);
          uint64_t skipped = uint64_t(c == '-');
          if (uint64_t(fmt & chars_format::allow_leading_plus)) {
            skipped |= uint64_t(c == '+');
          }
          val = w0 ^ ((w0 ^ w1) & (uint64_t(0) - skipped));
        } else {
          val = read8_to_u64(q);
        }
      }
      else {
        val = read8_to_u64(q);
      }
      uint64_t const values = val - from_table(k_30);
      uint64_t const non_digits =
          ((val + from_table(k_46)) | values) & from_table(k_80);
      if (non_digits != 0) {
        uint32_t const n = uint32_t(countr_zero_64(non_digits)) >> 3;
#ifdef FASTFLOAT_64BIT
        // 1 to 7 digits: done. Testing the first byte does not wait for n.
        if ((non_digits & 0x80) == 0) {
          i = value_of_leading_digits(values, n);
          answer.ptr = p + n;
          FASTFLOAT_IF_CONSTEXPR17(sizeof(T) < 4) {
            if (overflows<T>(i, negative)) {
              answer.ec = std::errc::result_out_of_range;
              return answer;
            }
          }
          answer.ec = std::errc();
          value = negative ? T(uint64_t(0) - i) : T(i);
          return answer;
        }
#else
        if (n != 0) {
          // Shifting the digits to the top discards the other bytes and
          // shifts in leading zeros.
          i = parse_eight_digit_values_unrolled(values << (64 - 8 * n));
          p += n;
        }
#endif
        digits_done = true;
      } else {
#ifdef FASTFLOAT_64BIT
        // Eight digits or more: count them, and parse up to 20 at once.
        FASTFLOAT_IF_CONSTEXPR17(sizeof(T) == 8) {
          if (pend - p >= 24 && !cpp20_and_in_constexpr()) {
            size_t n = 8 + leading_digit_count(read8_to_u64(q + 8));
            if (n == 16) {
              n += leading_digit_count(read8_to_u64(q + 16));
            }
            // 20 digits only for uint64_t: never valid for int64_t.
            constexpr size_t max_n =
                size_t(std::numeric_limits<T>::digits10) + 1;
            if (n <= max_n) {
              // head = q[0..7], middle = q[8..11] (q[n - 4..n - 1] below 12
              // digits) and tail = q[n - 8..n - 1], with the bytes of middle
              // and tail that repeat earlier digits masked to zero:
              //   i = head * 10^(n - 8) + middle * 10^max(n - 12, 0) + tail.
              uint64_t const *const lut = int_luts<>::digit_weights + n;
              uint64_t const head_values = read8_to_u64(q) - from_table(k_30);
              uint64_t v =
                  value_of_eight_digits(head_values) * lut[head_weights];
              uint64_t const tail_values =
                  read8_to_u64(q + n - 8) - from_table(k_30);
              v += value_of_eight_digits(
                  tail_values &
                  from_table_bytes<uint64_t>(8 * byte_window - 4 + n));
              uint32_t const middle_values =
                  read4_to_u32(q + (n < 12 ? n - 4 : 8)) - 0x30303030;
              v += uint64_t(value_of_four_digits(
                       middle_values &
                       from_table_bytes<uint32_t>(8 * byte_window + 4 + n))) *
                   lut[middle_weights];
              // 20 digits past 2^64 (see the kernels above) are left to the
              // loop below, which reports them. Overflow is rare, but n == 20
              // is not: an opaque mask, so that only the overflow branches.
              uint64_t wraps = 0;
              FASTFLOAT_IF_CONSTEXPR17(max_n == 20) {
                uint64_t at_20 = uint64_t(0) - uint64_t(n == 20);
                FASTFLOAT_OPAQUE(at_20);
                wraps = ((uint64_t(uint8_t(*q)) - uint64_t('1')) |
                         uint64_t(v < from_table(k_1e19))) &
                        at_20;
              }
              if fastfloat_likely (wraps == 0) {
                i = v;
                p += n;
                digits_done = true;
              }
            }
          }
        }
        // 32-bit types: the digits after the first eight in one more step.
        FASTFLOAT_IF_CONSTEXPR17(sizeof(T) == 4) {
          if (pend - p >= 16 && !cpp20_and_in_constexpr()) {
            uint64_t const next = read8_to_u64(q + 8);
            uint64_t const next_values = next - from_table(k_30);
            uint64_t const next_non_digits =
                ((next + from_table(k_46)) | next_values) & from_table(k_80);
            if (next_non_digits != 0) {
              size_t const n = size_t(countr_zero_64(next_non_digits) >> 3);
              i = value_of_eight_digits(values) *
                      int_luts<>::digit_weights[head_weights + 8 + n] +
                  value_of_leading_digits(next_values, n);
              p += 8 + n;
              digits_done = true;
            }
          }
        }
        if (!digits_done)
#endif
        {
          i = value_of_eight_digits(values);
          p += 8;
        }
      }
    }
  }
  if (!digits_done) {
    // The leading zeros, from the start again: the steps above may have taken
    // some as digits. Integers without them fall through instead of entering
    // the loop: a plain while costs GCC a jump into the loop and a spill.
    if (start_num != pend && *start_num == UC('0')) {
      p = start_num;
      i = 0;
      do {
        ++p;
      } while (p != pend && *p == UC('0'));
      has_leading_zeros = true;
      start_digits = p;
    }
    if (base == 10) {
      FASTFLOAT_IF_CONSTEXPR17((std::is_same<UC, char>::value)) {
        // loop_parse_if_eight_digits with its constants from the table.
        while ((std::distance(p, pend) >= 8) &&
               (((read8_to_u64(p) + from_table(k_46)) |
                 (read8_to_u64(p) - from_table(k_30))) &
                from_table(k_80)) == 0) {
          i = i * 100000000 +
              value_of_eight_digits(read8_to_u64(p) - from_table(k_30));
          p += 8;
        }
        if ((pend - p) >= 4) {
          uint32_t const val4 = read4_to_u32(p);
          if (is_made_of_four_digits_fast(val4)) {
            i = i * 10000 + parse_four_digits_unrolled(val4);
            p += 4;
          }
        }
      }
      else {
        loop_parse_if_eight_digits(p, pend, i);
      }
    }
#ifdef __clang__
    // Clang adds a range test to the loop below.
    if (base == 10) {
      while (p != pend) {
        uint32_t const digit = uint32_t(*p) - uint32_t('0');
        if (digit > 9) {
          break;
        }
        i = 10 * i + digit; // might overflow, checked below
        ++p;
      }
    } else
#endif
      while (p != pend) {
        uint8_t digit = ch_to_digit(*p);
        if (digit >= base) {
          break;
        }
        i = uint64_t(base) * i + digit; // might overflow, check this later
        p++;
      }
  }

  size_t digit_count = size_t(p - start_digits);

  if (digit_count == 0) {
    if (has_leading_zeros) {
      value = 0;
      answer.ec = std::errc();
      answer.ptr = p;
    } else {
      answer.ec = std::errc::invalid_argument;
      answer.ptr = first;
    }
    return answer;
  }

  answer.ptr = p;

  // check u64 overflow
  size_t max_digits = max_digits_u64(base);
  if (digit_count > max_digits) {
    answer.ec = std::errc::result_out_of_range;
    return answer;
  }
  // this check can be eliminated for all other types, but they will all require
  // a max_digits(base) equivalent
  // The one-step paths above leave out 20 digits past 2^64.
  if (!digits_done && digit_count == max_digits) {
    // At the max_digits boundary the accumulator `i` may have wrapped around
    // 2^64. A plain `i < min_safe_u64(base)` test is not sufficient: for any
    // base whose max_digits-length range exceeds 2^64 (base 10 reaches
    // ~5.4 * 2^64 at 20 digits) the value can wrap a whole multiple of 2^64 and
    // land back above min_safe, slipping through. Decide exactly in O(1) using
    // the leading digit, following the approach used in simdjson:
    //   ms   == min_safe_u64(base) == base^(max_digits-1), the smallest
    //           max_digits-length value.
    //   dmax == the largest leading digit whose number can still fit in u64.
    // The leading-digit band [d*ms, (d+1)*ms) has width ms < 2^64, so within
    // the single band where d == dmax the value straddles 2^64 at most once,
    // and a single threshold separates wrapped from non-wrapped values. A
    // leading digit above dmax always overflows; below dmax always fits.
    uint64_t const ms = min_safe_u64(base);
    uint64_t const dmax = (std::numeric_limits<uint64_t>::max)() / ms;
    uint64_t const lead = ch_to_digit(*start_digits);
    if (lead > dmax || (lead == dmax && (base == 10 ? i < from_table(k_1e19)
                                                    : i < dmax * ms))) {
      answer.ec = std::errc::result_out_of_range;
      return answer;
    }
  }

  // check other types overflow
  if (!std::is_same<T, uint64_t>::value) {
    if (overflows<T>(i, negative)) {
      answer.ec = std::errc::result_out_of_range;
      return answer;
    }
  }

  if (negative) {
#ifdef FASTFLOAT_VISUAL_STUDIO
#pragma warning(push)
#pragma warning(disable : 4146)
#endif
    // this weird workaround is required because:
    // - converting unsigned to signed when its value is greater than signed max
    // is UB pre-C++23.
    // - reinterpret_casting (~i + 1) would work, but it is not constexpr
    // this is always optimized into a neg instruction (note: T is an integer
    // type)
    value = T(-(std::numeric_limits<T>::max)() -
              T(i - uint64_t((std::numeric_limits<T>::max)())));
#ifdef FASTFLOAT_VISUAL_STUDIO
#pragma warning(pop)
#endif
  } else {
    value = T(i);
  }

  answer.ec = std::errc();
  return answer;
}
#ifdef __clang__
#pragma clang diagnostic pop
#endif

} // namespace fast_float

#endif
