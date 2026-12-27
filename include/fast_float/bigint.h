#ifndef FASTFLOAT_BIGINT_H
#define FASTFLOAT_BIGINT_H

#include <algorithm>
#include <cstdint>
#include <climits>
#include <cstring>

#include "float_common.h"

namespace fast_float {

// the limb width: we want efficient multiplication of double the bits in
// limb, or for 64-bit limbs, at least 64-bit multiplication where we can
// extract the high and low parts efficiently. this is every 64-bit
// architecture except for sparc, which emulates 128-bit multiplication.
// we might have platforms where `CHAR_BIT` is not 8, so let's avoid
// doing `8 * sizeof(limb)`.
#if defined(FASTFLOAT_64BIT) && !defined(__sparc)
#define FASTFLOAT_64BIT_LIMB 1
typedef uint64_t limb;
FASTFLOAT_INLINE_VARIABLE limb_t limb_bits = 64;
#else
#define FASTFLOAT_32BIT_LIMB
typedef uint32_t limb;
FASTFLOAT_INLINE_VARIABLE limb_t limb_bits = 32;
#endif

typedef span<limb> limb_span;

// FASTFLOAT_CONSTEXPR20 TODO HedgehogInTheCPP
// number of bits in a bigint. this needs to be at least the number
// of bits required to store the largest bigint, which is
// `log2(10**(digits + max_exp))`, or `log2(10**(767 + 342))`, or
// ~3600 bits, so we round to 4000.
typedef uint_fast16_t bigint_bits_t;
FASTFLOAT_INLINE_VARIABLE bigint_bits_t bigint_bits = 4000;
FASTFLOAT_INLINE_VARIABLE limb_t bigint_limbs = bigint_bits / limb_bits;

// vector-like type that is allocated on the stack. the entire
// buffer is pre-allocated, and only the length changes.
template <limb_t S> struct stackvec {
  FASTFLOAT_NO_UNIQUE_ADDRESS limb _data[S];
  // we never need more than 150 limbs
  FASTFLOAT_NO_UNIQUE_ADDRESS limb_t _size{0};

  // user-provided, so that value-initialization (stackvec()) does not zero
  // data: only the first length limbs are ever read.
  FASTFLOAT_CONSTEXPR20 stackvec() noexcept {}

  stackvec(stackvec const &) = delete;
  stackvec &operator=(stackvec const &) = delete;
  stackvec(stackvec &&) = delete;
  stackvec &operator=(stackvec &&other) = delete;

  // create stack vector from existing limb span.
  FASTFLOAT_CONSTEXPR20 stackvec(limb_span s) noexcept {
    FASTFLOAT_ASSUME(try_extend(s));
  }

  FASTFLOAT_NODISCARD constexpr limb &operator[](limb_t index) noexcept {
    FASTFLOAT_ASSUME(index < _size);
    return _data[index];
  }

  FASTFLOAT_NODISCARD constexpr const limb &
  operator[](limb_t index) const noexcept {
    FASTFLOAT_ASSUME(index < _size);
    return _data[index];
  }

  // index from the end of the container
  FASTFLOAT_NODISCARD constexpr const limb &
  rindex(limb_t index) const noexcept {
    FASTFLOAT_ASSUME(index < _size);
    auto rindex = _size - index - 1;
    return _data[rindex];
  }

  // set the length, without bounds checking.
  constexpr void set_size(limb_t size) noexcept { _size = size; }

  FASTFLOAT_NODISCARD constexpr limb_t size() const noexcept { return _size; }

  FASTFLOAT_NODISCARD constexpr bool empty() const noexcept {
    return _size == 0;
  }

  FASTFLOAT_NODISCARD constexpr limb_t capacity() const noexcept { return S; }

  FASTFLOAT_NODISCARD constexpr auto data() const noexcept { return _data; }

  FASTFLOAT_NODISCARD constexpr auto data() noexcept { return _data; }

  FASTFLOAT_NODISCARD constexpr auto end() noexcept { return _data + _size; }

  // append item to vector, without bounds checking
  constexpr void push_unchecked(limb value) noexcept {
    _data[_size] = value;
    ++_size;
  }

  // append item to vector, returning if item was added
  FASTFLOAT_NODISCARD constexpr bool try_push(limb value) noexcept {
    if (size() < capacity()) {
      push_unchecked(value);
      return true;
    } else {
      return false;
    }
  }

  // add items to the vector, from a span, without bounds checking
  FASTFLOAT_CONSTEXPR20 void extend_unchecked(limb_span s) noexcept {
    std::copy_n(s.data(), s.size(), end());
    set_size(size() + static_cast<limb_t>(s.size()));
  }

  // try to add items to the vector, returning if items were added
  FASTFLOAT_NODISCARD FASTFLOAT_CONSTEXPR20 bool
  try_extend(limb_span s) noexcept {
    if (size() + s.size() <= capacity()) {
      extend_unchecked(s);
      return true;
    } else {
      return false;
    }
  }

  // resize the vector, without bounds checking
  // if the new size is longer than the vector, assign value to each
  // appended item.
  FASTFLOAT_CONSTEXPR20
  void resize_unchecked(limb_t size, limb value) noexcept {
    if (size > _size) {
      auto const count = size - _size;
      ::std::fill(end(), end() + count, value);
    }
    set_size(size);
  }

  // try to resize the vector, returning if the vector was resized.
  FASTFLOAT_NODISCARD FASTFLOAT_CONSTEXPR20 bool
  try_resize(limb_t size, limb value) noexcept {
    if (size > capacity()) {
      return false;
    } else {
      resize_unchecked(size, value);
      return true;
    }
  }

  // check if any limbs are non-zero after the given index.
  // this needs to be done in reverse order, since the index
  // is relative to the most significant limbs.
  FASTFLOAT_NODISCARD constexpr bool nonzero(limb_t index) const noexcept {
    while (index < size()) {
      if (rindex(index) != 0) {
        return true;
      }
      ++index;
    }
    return false;
  }

  // normalize the big integer, so most-significant zero limbs are removed.
  constexpr void normalize() noexcept {
    while (_size > 0 && rindex(0) == 0) {
      --_size;
    }
  }
};

FASTFLOAT_NODISCARD fastfloat_inline constexpr uint64_t
empty_hi64(bool &truncated) noexcept {
  truncated = false;
  return 0;
}

FASTFLOAT_NODISCARD fastfloat_inline FASTFLOAT_CONSTEXPR20 uint64_t
uint64_hi64(uint64_t r0, bool &truncated) noexcept {
  truncated = false;
  auto const shl = leading_zeroes(r0);
  return r0 << shl;
}

FASTFLOAT_NODISCARD fastfloat_inline FASTFLOAT_CONSTEXPR20 uint64_t
uint64_hi64(uint64_t r0, uint64_t r1, bool &truncated) noexcept {
  auto const shl = leading_zeroes(r0);
  if (shl == 0) {
    truncated = r1 != 0;
    return r0;
  } else {
    limb_t shr = 64 - shl;
    truncated = (r1 << shl) != 0;
    return (r0 << shl) | (r1 >> shr);
  }
}

FASTFLOAT_NODISCARD fastfloat_inline FASTFLOAT_CONSTEXPR20 uint64_t
uint32_hi64(uint32_t r0, bool &truncated) noexcept {
  return uint64_hi64(r0, truncated);
}

FASTFLOAT_NODISCARD fastfloat_inline FASTFLOAT_CONSTEXPR20 uint64_t
uint32_hi64(uint32_t r0, uint32_t r1, bool &truncated) noexcept {
  uint64_t x0 = r0;
  uint64_t x1 = r1;
  return uint64_hi64((x0 << 32) | x1, truncated);
}

FASTFLOAT_NODISCARD fastfloat_inline FASTFLOAT_CONSTEXPR20 uint64_t
uint32_hi64(uint32_t r0, uint32_t r1, uint32_t r2, bool &truncated) noexcept {
  uint64_t x0 = r0;
  uint64_t x1 = r1;
  uint64_t x2 = r2;
  return uint64_hi64(x0, (x1 << 32) | x2, truncated);
}

// add two small integers, checking for overflow.
// we want an efficient operation. for msvc, where
// we don't have built-in intrinsics, this is still
// pretty fast.
FASTFLOAT_NODISCARD fastfloat_inline FASTFLOAT_CONSTEXPR20 limb
scalar_add(limb x, limb y, bool &overflow) noexcept {
  limb z;
// gcc and clang
#if FASTFLOAT_HAS_BUILTIN(__builtin_add_overflow)
  if (!is_constant_evaluated()) {
    overflow = __builtin_add_overflow(x, y, &z);
    return z;
  }
#endif

  // generic, this still optimizes correctly on MSVC.
  z = x + y;
  overflow = z < x;
  return z;
}

// multiply two small integers, getting both the high and low bits.
FASTFLOAT_NODISCARD fastfloat_inline FASTFLOAT_CONSTEXPR20 limb
scalar_mul(limb x, limb y, limb &carry) noexcept {
#ifdef FASTFLOAT_64BIT_LIMB
#if defined(__SIZEOF_INT128__)
  // GCC and clang both define it as an extension.
  __uint128_t z = __uint128_t(x) * __uint128_t(y) + __uint128_t(carry);
  carry = limb(z >> limb_bits);
  return limb(z);
#else
  // fallback, no native 128-bit integer multiplication with carry.
  // on msvc, this optimizes identically, somehow.
  value128 z = full_multiplication(x, y);
  bool overflow;
  z.low = scalar_add(z.low, carry, overflow);
  z.high += uint64_t(overflow); // cannot overflow
  carry = z.high;
  return z.low;
#endif
#else
  uint64_t z = uint64_t(x) * uint64_t(y) + uint64_t(carry);
  carry = limb(z >> limb_bits);
  return limb(z);
#endif
}

// add scalar value to bigint starting from offset.
// used in grade school multiplication
template <limb_t size>
FASTFLOAT_NODISCARD fastfloat_inline FASTFLOAT_CONSTEXPR20 bool
small_add_from(stackvec<size> &vec, limb carry, limb_t start) noexcept {
  bool overflow FASTFLOAT_INDETERMINATE;
  while (carry != 0 && start < vec.size()) {
    vec[start] = scalar_add(vec[start], carry, overflow);
    carry = limb(overflow);
    ++start;
  }
  if (carry != 0) {
    FASTFLOAT_TRY(vec.try_push(carry));
  }
  return true;
}

// add scalar value to bigint.
template <limb_t size>
FASTFLOAT_NODISCARD fastfloat_inline FASTFLOAT_CONSTEXPR20 bool
small_add(stackvec<size> &vec, limb y) noexcept {
  return small_add_from(vec, y, 0);
}

// multiply bigint by scalar value.
template <limb_t size>
FASTFLOAT_NODISCARD fastfloat_inline FASTFLOAT_CONSTEXPR20 bool
small_mul(stackvec<size> &vec, limb y) noexcept {
  limb carry = 0;
  for (limb_t index = 0; index != vec.size(); ++index) {
    vec[index] = scalar_mul(vec[index], y, carry);
  }
  if (carry != 0) {
    FASTFLOAT_TRY(vec.try_push(carry));
  }
  return true;
}

// add bigint to bigint starting from index.
// used in grade school multiplication
template <limb_t size>
FASTFLOAT_NODISCARD fastfloat_inline FASTFLOAT_CONSTEXPR20 bool
large_add_from(stackvec<size> &x, limb_span y, limb_t start) noexcept {
  // the effective x buffer is from `xstart..x.length()`, so exit early
  // if we can't get that current range.
  if (x.size() < start ||
      y.size() > static_cast<uint_fast16_t>(x.size() - start)) {
    FASTFLOAT_TRY(x.try_resize(static_cast<limb_t>(y.size()) + start, 0));
  }

  bool carry = false;
  for (limb_t index = 0; index != y.size(); ++index) {
    limb xi = x[index + start];
    limb const yi = y[index];
    bool c1 = false;
    bool c2 = false;
    xi = scalar_add(xi, yi, c1);
    if (carry) {
      xi = scalar_add(xi, 1, c2);
    }
    x[index + start] = xi;
    carry = c1 | c2;
  }

  // handle overflow
  if (carry) {
    FASTFLOAT_TRY(small_add_from(x, 1, static_cast<limb_t>(y.size()) + start));
  }
  return true;
}

// add bigint to bigint.
template <limb_t size>
FASTFLOAT_NODISCARD fastfloat_inline FASTFLOAT_CONSTEXPR20 bool
large_add_from(stackvec<size> &x, limb_span y) noexcept {
  return large_add_from(x, y, 0);
}

// grade-school multiplication algorithm
template <limb_t size>
FASTFLOAT_NODISCARD fastfloat_inline FASTFLOAT_CONSTEXPR20 bool
long_mul(stackvec<size> &x, limb_span y) noexcept {
  auto xs = limb_span(x.data(), x.size());
  FASTFLOAT_INDETERMINATE stackvec<size> z(xs);
  auto zs = limb_span(z.data(), z.size());

  if (!y.empty()) {
    limb y0 = y[0];
    FASTFLOAT_TRY(small_mul(x, y0));
    for (limb_t index = 1; index != y.size(); ++index) {
      limb const yi = y[index];
      FASTFLOAT_INDETERMINATE stackvec<size> zi;
      if (yi != 0) {
        // re-use the same buffer throughout
        zi.set_size(0);
        FASTFLOAT_TRY(zi.try_extend(zs));
        FASTFLOAT_TRY(small_mul(zi, yi));
        auto zis = limb_span(zi.data(), zi.size());
        FASTFLOAT_TRY(large_add_from(x, zis, index));
      }
    }
  }

  x.normalize();
  return true;
}

// grade-school multiplication algorithm
template <limb_t size>
FASTFLOAT_NODISCARD fastfloat_inline FASTFLOAT_CONSTEXPR20 bool
large_mul(stackvec<size> &x, limb_span y) noexcept {
  if (y.size() == 1) {
    FASTFLOAT_TRY(small_mul(x, y[0]));
  } else {
    FASTFLOAT_TRY(long_mul(x, y));
  }
  return true;
}

template <typename = void> struct pow5_tables {
#ifdef FASTFLOAT_64BIT_LIMB
  static constexpr limb_t small_step = 27;
#else
  static constexpr limb_t small_step = 13;
#endif
  static constexpr limb_t large_step = 135;
  static constexpr limb small_power_of_5[small_step + 1] = {
      1U,
      5U,
      25U,
      125U,
      625U,
      3125U,
      15625U,
      78125U,
      390625U,
      1953125U,
      9765625U,
      48828125U,
      244140625U,
      1220703125U,
#ifdef FASTFLOAT_64BIT_LIMB
      6103515625UL,
      30517578125UL,
      152587890625UL,
      762939453125UL,
      3814697265625UL,
      19073486328125UL,
      95367431640625UL,
      476837158203125UL,
      2384185791015625UL,
      11920928955078125UL,
      59604644775390625UL,
      298023223876953125UL,
      1490116119384765625UL,
      7450580596923828125UL,
#endif
  };
#ifdef FASTFLOAT_64BIT_LIMB
  constexpr static limb large_power_of_5[] = {
      1414648277510068013UL, 9180637584431281687UL, 4539964771860779200UL,
      10482974169319127550UL, 198276706040285095UL};
#else
  constexpr static limb large_power_of_5[] = {
      4279965485U, 329373468U,  4020270615U, 2137533757U, 4287402176U,
      1057042919U, 1071430142U, 2440757623U, 381945767U,  46164893U};
#endif
};

#if FASTFLOAT_DETAIL_MUST_DEFINE_CONSTEXPR_VARIABLE

template <typename T> constexpr limb_t pow5_tables<T>::large_step;

template <typename T> constexpr uint64_t pow5_tables<T>::small_power_of_5[];

template <typename T> constexpr limb pow5_tables<T>::large_power_of_5[];

#endif

// big integer type. implements a small subset of big integer
// arithmetic, using simple algorithms since asymptotically
// faster algorithms are slower for a small number of limbs.
// all operations assume the big-integer is normalized.
struct bigint : pow5_tables<> {
  // storage of the limbs, in little-endian order.
  stackvec<bigint_limbs> vec;

  FASTFLOAT_CONSTEXPR20 bigint() noexcept : vec() {}

  bigint(bigint const &) = delete;
  bigint &operator=(bigint const &) = delete;
  bigint(bigint &&) = delete;
  bigint &operator=(bigint &&other) = delete;

  FASTFLOAT_CONSTEXPR20 bigint(uint64_t value) noexcept : vec() {
#ifdef FASTFLOAT_64BIT_LIMB
    vec.push_unchecked(value);
#else
    vec.push_unchecked(uint32_t(value));
    vec.push_unchecked(uint32_t(value >> 32));
#endif
    vec.normalize();
  }

  // get the high 64 bits from the vector, and if bits were truncated.
  // this is to get the significant digits for the float.
  FASTFLOAT_NODISCARD FASTFLOAT_CONSTEXPR20 uint64_t
  hi64(bool &truncated) const noexcept {
#ifdef FASTFLOAT_64BIT_LIMB
    switch (vec.size()) {
    case 0:
      return empty_hi64(truncated);
    case 1:
      return uint64_hi64(vec.rindex(0), truncated);
    default:
      uint64_t result = uint64_hi64(vec.rindex(0), vec.rindex(1), truncated);
      truncated |= vec.nonzero(2);
      return result;
    }
#else
    switch (vec.size()) {
    case 0:
      return empty_hi64(truncated);
    case 1:
      return uint32_hi64(vec.rindex(0), truncated);
    case 2:
      return uint32_hi64(vec.rindex(0), vec.rindex(1), truncated);
    default:
      uint64_t result =
          uint32_hi64(vec.rindex(0), vec.rindex(1), vec.rindex(2), truncated);
      truncated |= vec.nonzero(3);
      return result;
    }
#endif
  }

  // compare two big integers, returning the large value.
  // assumes both are normalized. if the return value is
  // negative, other is larger, if the return value is
  // positive, this is larger, otherwise they are equal.
  // the limbs are stored in little-endian order, so we
  // must compare the limbs in ever order.
  FASTFLOAT_NODISCARD FASTFLOAT_CONSTEXPR20 int
  compare(bigint const &other) const noexcept {
    if (vec.size() > other.vec.size()) {
      return 1;
    } else if (vec.size() < other.vec.size()) {
      return -1;
    } else {
      for (auto index = vec.size(); index != 0; --index) {
        auto const xi = vec[index - 1];
        auto const yi = other.vec[index - 1];
        if (xi > yi) {
          return 1;
        } else if (xi < yi) {
          return -1;
        }
      }
      return 0;
    }
  }

  // shift left each limb n bits, carrying over to the new limb
  // returns true if we were able to shift all the digits.
  FASTFLOAT_NODISCARD FASTFLOAT_CONSTEXPR20 bool
  shl_bits(limb_t const shl) noexcept {
    // Internally, for each item, we shift left by n, and add the previous
    // right shifted limb-bits.
    // For example, we transform (for u8) shifted left 2, to:
    //      b10100100 b01000010
    //      b10 b10010001 b00001000
    FASTFLOAT_ASSUME(shl != 0);
    FASTFLOAT_ASSUME(shl < sizeof(limb) * 8);

    limb_t const shr = limb_bits - shl;
    limb prev = 0;
    for (limb_t index = 0; index != vec.size(); ++index) {
      auto xi = vec[index];
      vec[index] = (xi << shl) | (prev >> shr);
      prev = xi;
    }

    limb carry = prev >> shr;
    if (carry != 0) {
      return vec.try_push(carry);
    }
    return true;
  }

  // move the limbs left by `n` limbs.
  FASTFLOAT_NODISCARD FASTFLOAT_CONSTEXPR20 bool shl_limbs(limb_t n) noexcept {
    FASTFLOAT_ASSUME(n != 0);
    if (n + vec.size() > vec.capacity()) {
      // we can't shift more than the capacity of the vector.
      return false;
    } else if (!vec.empty()) {
      // move limbs
      std::copy_backward(vec.data(), vec.end(), vec.end() + n);
      // fill in empty limbs
      ::std::fill(vec.data(), vec.data() + n, 0);
      vec.set_size(n + vec.size());
      return true;
    } else {
      return true;
    }
  }

  // move the limbs left by `n` bits.
  FASTFLOAT_NODISCARD FASTFLOAT_CONSTEXPR20 bool shl(bigint_bits_t n) noexcept {
    auto const rem = static_cast<limb_t>(n % limb_bits);
    auto const div = static_cast<limb_t>(n / limb_bits);
    if (rem != 0) {
      FASTFLOAT_TRY(shl_bits(rem));
    }
    if (div != 0) {
      FASTFLOAT_TRY(shl_limbs(div));
    }
    return true;
  }

  // get the number of leading zeros in the bigint.
  FASTFLOAT_NODISCARD FASTFLOAT_CONSTEXPR20 bigint_bits_t
  ctlz() const noexcept {
    if (vec.empty()) {
      // empty vector, no bits, no zeros.
      return 0;
    } else {
#ifdef FASTFLOAT_64BIT_LIMB
      return leading_zeroes(vec.rindex(0));
#else
      // no use defining a specialized leading_zeroes for a 32-bit type.
      uint64_t r0 = vec.rindex(0);
      return leading_zeroes(r0 << 32);
#endif
    }
  }

  // get the number of bits in the bigint.
  FASTFLOAT_NODISCARD FASTFLOAT_CONSTEXPR20 bigint_bits_t
  bit_length() const noexcept {
    return limb_bits * vec.size() - ctlz();
  }

  FASTFLOAT_NODISCARD FASTFLOAT_CONSTEXPR20 bool mul(limb y) noexcept {
    return small_mul(vec, y);
  }

  FASTFLOAT_NODISCARD FASTFLOAT_CONSTEXPR20 bool add(limb y) noexcept {
    return small_add(vec, y);
  }

  // multiply as if by 2 raised to a power.
  FASTFLOAT_NODISCARD FASTFLOAT_CONSTEXPR20 bool
  pow2(am_pow_t const exp) noexcept {
    FASTFLOAT_ASSUME(exp >= 0);
    return shl(static_cast<fast_float::bigint_bits_t>(exp));
  }

  // multiply as if by 5 raised to a power.
  FASTFLOAT_NODISCARD FASTFLOAT_CONSTEXPR20 bool pow5(am_pow_t exp) noexcept {
    FASTFLOAT_ASSUME(exp >= 0);
    // multiply by a power of 5
    limb_t const large_length = sizeof(large_power_of_5) / sizeof(limb);
    limb_span const large = limb_span(large_power_of_5, large_length);
    while (exp >= large_step) {
      FASTFLOAT_TRY(large_mul(vec, large));
      exp -= large_step;
    }
    FASTFLOAT_CONSTEXPR20 auto max_native = small_power_of_5[small_step];
    while (exp >= small_step) {
      FASTFLOAT_TRY(small_mul(vec, max_native));
      exp -= small_step;
    }
    if (exp != 0) {
#if defined(__clang__)
      // Work around clang bug https://godbolt.org/z/zedh7rrhc
      // This is similar to
      // https://github.com/llvm/llvm-project/issues/47746, except
      // the workaround described there don't work here
      FASTFLOAT_TRY(small_mul(vec, limb((static_cast<void>(small_power_of_5[0]),
                                         small_power_of_5[exp]))));
#else
      FASTFLOAT_TRY(small_mul(vec, limb(small_power_of_5[exp])));
#endif
    }

    return true;
  }

  // multiply as if by 10 raised to a power.
  FASTFLOAT_NODISCARD FASTFLOAT_CONSTEXPR20 bool pow10(am_pow_t exp) noexcept {
    FASTFLOAT_ASSUME(exp >= 0);
    FASTFLOAT_TRY(pow5(exp));
    return pow2(exp);
  }
};

} // namespace fast_float

#endif
