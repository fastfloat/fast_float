#ifndef BENCHMARK_HINTS_H
#define BENCHMARK_HINTS_H

template <
    fast_float::performance_hints Hints = fast_float::performance_hints::none,
    typename CharT, typename Value>
Value findmax_fastfloat(std::vector<std::basic_string<CharT>> &s) {
  Value answer = 0;
  Value x FASTFLOAT_INDETERMINATE;
  for (auto &st : s) {
    auto [p, ec] =
        fast_float::from_chars<Hints>(st.data(), st.data() + st.size(), x);

    if (p == st.data()) {
      throw std::runtime_error("bug in findmax_fastfloat");
    }
    answer = answer > x ? answer : x;
  }
  return answer;
}

constexpr fast_float::performance_hints unpredictable_sign =
    fast_float::performance_hints::unpredictable_sign;
constexpr fast_float::performance_hints assume_nearest =
    fast_float::performance_hints::assume_round_to_nearest;

template double
findmax_fastfloat<unpredictable_sign, double, char>(std::vector<std::string> &);
template double findmax_fastfloat<unpredictable_sign, double, char16_t>(
    std::vector<std::u16string> &);
template double
findmax_fastfloat<assume_nearest, double, char>(std::vector<std::string> &);
template double findmax_fastfloat<assume_nearest, double, char16_t>(
    std::vector<std::u16string> &);
template double
findmax_fastfloat<assume_nearest, float, char>(std::vector<std::string> &);
template double findmax_fastfloat<assume_nearest, float, char16_t>(
    std::vector<std::u16string> &);

#endif BENCHMARK_HINTS_H
