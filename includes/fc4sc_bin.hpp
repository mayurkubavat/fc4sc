/******************************************************************************

   Copyright 2003-2018 AMIQ Consulting s.r.l.
   Copyright 2020 NVIDIA Corporation

   Licensed under the Apache License, Version 2.0 (the "License");
   you may not use this file except in compliance with the License.
   You may obtain a copy of the License at

       http://www.apache.org/licenses/LICENSE-2.0

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
   See the License for the specific language governing permissions and
   limitations under the License.

******************************************************************************/
/******************************************************************************
   Original Authors: Teodor Vasilache and Dragos Dospinescu,
                     AMIQ Consulting s.r.l. (contributors@amiq.com)

               Date: 2018-Feb-20
******************************************************************************/

/*!
 \file bin.hpp
 \brief Template functions for bin implementations

 This file contains the template implementation of
 bins and illegal bins
 */

#ifndef FC4SC_BIN_HPP
#define FC4SC_BIN_HPP

#include <iostream>
#include <deque>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <algorithm>
#include <vector>
#include <sstream>
#include <memory>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>

#include "fc4sc_base.hpp"

namespace fc4sc
{
// forward declarations
template <typename T> class coverpoint;
template <typename T> class binsof;
template <typename T> class bin;

/*!
 * \brief Writes a value of an integral type in decimal, in full: a char
 * type as a number, and a 64-bit value without truncation
 */
template <typename T>
inline std::string to_decimal(const T& value)
{
  return fc4sc_type_traits<T>::to_ucis_integer(value);
}

template <typename T>
static std::vector<interval_t<T>> reunion(const bin<T>& lhs, const bin<T>& rhs);

template <typename T>
static std::vector<interval_t<T>> reunion(const bin<T>& lhs, const std::vector<interval_t<T>>& rhs);

template <typename T>
static std::vector<interval_t<T>> intersection(const bin<T>& lhs, const bin<T>& rhs);

template <typename T>
static std::vector<interval_t<T>> intersection(const bin<T>& lhs, const std::vector<interval_t<T>>& rhs);

/*!
 * \brief Maximum number of intervals a wildcard pattern may expand to
 */
static const uint64_t wildcard_max_intervals = 1 << 16;

/*!
 * \brief Maximum size of a wildcard pattern written as a sized literal
 */
static const uint64_t wildcard_max_size = 1 << 16;

/*!
 *  \brief Parses a wildcard pattern into the bits to match and their values
 *  \param pattern The pattern, see \link fc4sc::wildcard \endlink
 *  \param width Number of bits of the coverpoint type
 *  \param type_signed Whether the coverpoint type is signed
 *  \param value Returns the values of the bits to match
 *  \param care Returns a mask of the bits to match
 */
inline void parse_wildcard(const std::string& pattern, unsigned int width,
                           bool type_signed, uint64_t& value, uint64_t& care)
{
  const std::string error = "Invalid wildcard pattern \"" + pattern + "\": ";
  std::string digits = pattern;
  unsigned int digit_bits = 1;
  size_t size = 0;
  bool literal = false;
  bool is_signed = false;

  size_t quote = pattern.find('\'');
  if (quote != std::string::npos) {
    literal = true;
    size_t base = quote + 1;
    if (base < pattern.size() && (pattern[base] == 's' || pattern[base] == 'S')) {
      is_signed = true;
      ++base;
    }
    if (base >= pattern.size())
      throw std::invalid_argument(error + "missing base");
    switch (pattern[base]) {
      case 'b': case 'B': digit_bits = 1; break;
      case 'o': case 'O': digit_bits = 3; break;
      case 'h': case 'H': digit_bits = 4; break;
      default: throw std::invalid_argument(error + "base must be 'b, 'o or 'h");
    }
    if (quote > 0) {
      if (pattern.find_first_not_of("0123456789") < quote)
        throw std::invalid_argument(error + "bad size");
      for (size_t i = 0; i < quote; ++i) {
        size = size * 10 + (pattern[i] - '0');
        if (size > wildcard_max_size)
          throw std::invalid_argument(error + "size is larger than 65536");
      }
      if (size == 0)
        throw std::invalid_argument(error + "bad size");
    }
    digits = pattern.substr(base + 1);
  }

  // bits of the pattern, LSB first: 0, 1 or 2 for a don't care bit
  std::vector<int> bits;
  for (auto it = digits.rbegin(); it != digits.rend(); ++it)
  {
    const char c = *it;
    if (c == '_') continue;
    int digit;
    if (c == 'x' || c == 'X' || c == 'z' || c == 'Z' || c == '?') {
      digit = -1;
    }
    else if (c >= '0' && c <= '9') {
      digit = c - '0';
    }
    else if (c >= 'a' && c <= 'f') {
      digit = c - 'a' + 10;
    }
    else if (c >= 'A' && c <= 'F') {
      digit = c - 'A' + 10;
    }
    else {
      throw std::invalid_argument(error + "bad digit '" + c + "'");
    }
    if (digit >= (1 << digit_bits))
      throw std::invalid_argument(error + "bad digit '" + c + "'");
    for (unsigned int i = 0; i < digit_bits; ++i)
      bits.push_back((digit < 0) ? 2 : ((digit >> i) & 1));
  }
  if (bits.empty())
    throw std::invalid_argument(error + "no digits");

  if (size > 0) {
    // as for SystemVerilog literals: a pattern shorter than its size is
    // extended with zeros, or with don't care bits if its leftmost bit is one
    int ext = (bits.back() == 2) ? 2 : 0;
    while (bits.size() < size) bits.push_back(ext);
    while (bits.size() > size) {
      if (bits.back() == 1)
        throw std::invalid_argument(error + "digits do not fit in the size");
      bits.pop_back();
    }
  }

  if (bits.size() < width) {
    if (literal && size == 0 && bits.back() == 2) {
      // an unsized literal whose leftmost bit is x is extended with x
      bits.resize(width, 2);
    }
    else if (is_signed && type_signed && size > 0) {
      // a sized signed literal is sign extended to a signed type; with an
      // unsigned type, the comparison is unsigned and it is zero extended
      bits.resize(width, bits.back());
    }
  }

  value = 0;
  // bits above the pattern are zero, so they must be matched
  care = (width >= 64) ? ~uint64_t(0) : ((uint64_t(1) << width) - 1);
  for (size_t i = 0; i < bits.size(); ++i)
  {
    if (i >= width) {
      // bits above the type must be zero or don't care
      if (bits[i] == 1)
        throw std::invalid_argument(error + "wider than the coverpoint type");
      continue;
    }
    if (bits[i] == 2)
      care &= ~(uint64_t(1) << i);
    else if (bits[i] == 1)
      value |= (uint64_t(1) << i);
  }
}

/*!
 *  \brief Returns the values which match a wildcard pattern, as intervals
 *  \param pattern Binary digits, MSB first, where x, X, z, Z and ? are
 *  don't care bits and _ is ignored, as in "1??0" or "10_xx". The pattern may
 *  also be written as a SystemVerilog literal with a 'b, 'o or 'h base and an
 *  optional size, as in "4'b1??0" or "'h3?", where an x digit is a don't care
 *  digit. As for SystemVerilog literals, an unsized literal whose leftmost
 *  digit is x is extended with don't care bits, and a sized signed literal
 *  ('sb, 'so or 'sh) is sign extended to a signed type. Other bits above the
 *  pattern are zero. Bits of the pattern above the type must be zero or
 *  don't care.
 *  \returns The matching values, as sorted and disjoint intervals
 *
 *    The SystemVerilog "wildcard bins b = { 4'b11?? };" is written
 *  bin<T>("b", wildcard<T>("4'b11??")), and the same works for illegal_bin
 *  and ignore_bin.
 */
template <typename T>
std::vector<interval_t<T>> wildcard(const std::string& pattern)
{
  typedef fc4sc_type_traits<T> traits;
  static_assert(traits::supports_wildcard,
                "Type does not support wildcard patterns!");
  const unsigned int width = traits::bit_width;
  static_assert(traits::bit_width <= 64,
                "Wildcard patterns require bit width <= 64!");

  uint64_t value, care;
  parse_wildcard(pattern, width, traits::is_signed, value, care);

  // the don't care bits at the bottom make one block of consecutive values,
  // all combinations of the other don't care bits give the blocks to match
  unsigned int low = 0;
  while (low < width && !((care >> low) & 1)) ++low;

  std::vector<unsigned int> free_bits;
  for (unsigned int i = low; i < width; ++i)
    if (!((care >> i) & 1)) free_bits.push_back(i);

  if (free_bits.size() >= 64 || (uint64_t(1) << free_bits.size()) > wildcard_max_intervals)
    throw std::invalid_argument("Wildcard pattern \"" + pattern + "\" matches too many intervals");

  const uint64_t mask = (width >= 64) ? ~uint64_t(0) : ((uint64_t(1) << width) - 1);
  const uint64_t block = (low >= width) ? mask : ((uint64_t(1) << low) - 1);
  const uint64_t sign = uint64_t(1) << (width - 1);

  std::vector<interval_t<T>> intervals;
  for (uint64_t comb = 0; comb < (uint64_t(1) << free_bits.size()); ++comb)
  {
    uint64_t start = value & care;
    for (size_t i = 0; i < free_bits.size(); ++i)
      if ((comb >> i) & 1) start |= (uint64_t(1) << free_bits[i]);

    const uint64_t lo = start & mask;
    const uint64_t hi = (lo + block) & mask;
    if (traits::is_signed && lo < sign && hi >= sign) {
      // the block crosses from positive to negative values
      intervals.push_back(interval(traits::from_bits_u64(lo), traits::from_bits_u64(sign - 1)));
      intervals.push_back(interval(traits::from_bits_u64(sign), traits::from_bits_u64(hi)));
    }
    else {
      intervals.push_back(interval(traits::from_bits_u64(lo), traits::from_bits_u64(hi)));
    }
  }

  std::sort(intervals.begin(), intervals.end(), [](const interval_t<T>& a, const interval_t<T>& b) {
    return traits::less(a.first, b.first);
  });

  // merge the intervals which are next to each other
  std::vector<interval_t<T>> merged;
  for (auto &intv : intervals)
  {
    if (!merged.empty() && !traits::equal(merged.back().second, traits::max_value()) &&
        traits::equal(traits::next(merged.back().second), intv.first))
      merged.back().second = intv.second;
    else
      merged.push_back(intv);
  }
  return merged;
}

/*!
 *  \brief Returns the values which match a wildcard pattern
 *  \param pattern The pattern, see \link fc4sc::wildcard \endlink
 *  \returns The matching values, sorted
 *
 *    The SystemVerilog "wildcard bins b[] = { 4'b11?? };", which has a bin
 *  for each matching value, is written
 *  bin_array<T>("b", wildcard_values<T>("4'b11??")).
 */
template <typename T>
std::vector<T> wildcard_values(const std::string& pattern)
{
  typedef fc4sc_type_traits<T> traits;
  std::vector<T> values;
  for (auto &intv : wildcard<T>(pattern))
  {
    for (T v = intv.first; ; v = traits::next(v))
    {
      if (values.size() >= wildcard_max_intervals)
        throw std::invalid_argument("Wildcard pattern \"" + pattern + "\" matches too many values");
      values.push_back(v);
      if (traits::equal(v, intv.second)) break;
    }
  }
  return values;
}

/*!
 * \brief Maximum number of values a with clause may test
 */
static const uint64_t with_max_values = 1 << 20;

/*!
 *  \brief Returns the values of intervals which satisfy a predicate, for the
 *  with clause of a bin, see \link fc4sc::bin::with \endlink
 *  \param intervals The values to test
 *  \param pred Predicate called with each value, which returns true for the
 *  values to keep
 *  \param bin_name Name of the bin, for the error message
 *  \returns The values kept, in the order of the intervals, from the lowest
 *  value of each interval to its highest value
 *
 *  Throws std::invalid_argument if the intervals have more than
 *  with_max_values values in all.
 */
template <typename T, typename F>
std::vector<T> with_values(const std::vector<interval_t<T>>& intervals, F pred,
                           const std::string& bin_name, uint64_t* total_tested = nullptr)
{
  typedef fc4sc_type_traits<T> traits;
  std::vector<T> values;
  uint64_t local_count = 0;
  uint64_t& count = (total_tested != nullptr) ? *total_tested : local_count;
  for (auto intv : intervals)
  {
    intv = traits::validate_interval(intv.first, intv.second);
    if (!traits::is_discrete && !traits::equal(intv.first, intv.second))
      throw std::invalid_argument("The with clause of bin \"" + bin_name +
                                  "\" is not supported on non-discrete intervals");
    for (T v = intv.first; ; v = traits::next(v))
    {
      if (++count > with_max_values)
        throw std::invalid_argument("The with clause of bin \"" + bin_name +
                                    "\" has more than 1048576 values to test");
      if (pred(v)) values.push_back(v);
      if (traits::equal(v, intv.second)) break;
    }
  }
  return values;
}

/*!
 *  \brief Returns the values as sorted and disjoint intervals
 */
template <typename T>
std::vector<interval_t<T>> values_to_intervals(std::vector<T> values)
{
  typedef fc4sc_type_traits<T> traits;
  for (size_t i = 0; i < values.size(); ++i)
    values[i] = traits::validate_point(static_cast<T>(values[i]));
  std::sort(values.begin(), values.end(), typename traits::less_comp());
  values.erase(std::unique(values.begin(), values.end(),
      [](const T& a, const T& b) { return traits::equal(a, b); }), values.end());
  std::vector<interval_t<T>> intervals;
  for (const T& v : values)
  {
    if (!intervals.empty() && traits::is_discrete &&
        !traits::equal(intervals.back().second, traits::max_value()) &&
        traits::equal(traits::next(intervals.back().second), v))
      intervals.back().second = v;
    else
      intervals.push_back(interval_t<T>(v, v));
  }
  return intervals;
}

namespace detail {

template <typename T>
inline std::vector<interval_t<T>> normalize_uncovered_intervals(
    const std::vector<interval_t<T>>& raw,
    bool merge_adjacent) {
  typedef fc4sc_type_traits<T> traits;
  std::vector<interval_t<T>> sorted;
  sorted.reserve(raw.size());
  for (const auto& iv : raw) {
    sorted.push_back(traits::validate_interval(iv.first, iv.second));
  }
  if (sorted.empty()) return sorted;

  std::sort(sorted.begin(), sorted.end(), [](const interval_t<T>& a, const interval_t<T>& b) {
    if (!traits::equal(a.first, b.first))
      return traits::less(a.first, b.first);
    return traits::less(a.second, b.second);
  });

  std::vector<interval_t<T>> out;
  out.push_back(sorted[0]);
  const T tmax = traits::max_value();

  for (size_t i = 1; i < sorted.size(); ++i) {
    interval_t<T>& back = out.back();
    const interval_t<T>& cur = sorted[i];
    const bool overlaps = !traits::less(back.second, cur.first);
    const bool adjacent = merge_adjacent &&
        traits::is_discrete &&
        !traits::equal(back.second, tmax) &&
        traits::equal(traits::next(back.second), cur.first) &&
        fc4sc_interval_merge_traits<T>::can_merge_adjacent(back.first, cur.second);
    if (overlaps || adjacent) {
      if (traits::less(back.second, cur.second))
        back.second = cur.second;
    } else {
      out.push_back(cur);
    }
  }
  return out;
}

template <typename T>
inline std::vector<interval_t<T>> subtract_excluded_intervals(
    const std::vector<interval_t<T>>& src,
    const std::vector<interval_t<T>>& excl_norm,
    bool merge_adjacent) {
  typedef fc4sc_type_traits<T> traits;
  if (src.empty()) return std::vector<interval_t<T>>();
  if (excl_norm.empty()) return normalize_uncovered_intervals<T>(src, merge_adjacent);

  const T tmin = traits::min_value();
  const T tmax = traits::max_value();
  std::vector<interval_t<T>> kept;

  for (const auto& raw_iv : src) {
    interval_t<T> iv = traits::validate_interval(raw_iv.first, raw_iv.second);
    T cur = iv.first;
    const T b = iv.second;
    bool done = false;

    for (const auto& ex : excl_norm) {
      if (traits::less(ex.second, cur)) continue;
      if (traits::less(b, ex.first)) break;
      if (traits::less(cur, ex.first)) {
        if (!traits::equal(ex.first, tmin)) {
          T left_hi = traits::prev(ex.first);
          if (!traits::less(left_hi, cur)) {
            kept.push_back(interval(cur, left_hi));
          }
        }
      }
      if (!traits::less(ex.second, b)) {
        done = true;
        break;
      }
      if (traits::equal(ex.second, tmax)) {
        done = true;
        break;
      }
      cur = traits::next(ex.second);
    }
    if (!done && !traits::less(b, cur)) {
      kept.push_back(interval(cur, b));
    }
  }

  return normalize_uncovered_intervals<T>(kept, merge_adjacent);
}

} // namespace detail

/*!
 * \brief Defines a class for bin data model
 * \tparam T Type of values in this bin
 */
template <class T>
class bin_data_model : public bin_base_data_model
{
public:

  // the type of bin (default/ignore/illegal)
  bin_t bin_type;

  /*! Storage for hit counts corresponding to intervals */
  std::vector<uint64_t> interval_hits;

  /*! Storage for the values. All are converted to intervals */
  std::vector<interval_t<T>> intervals;

  /*! Name of the bin */
  std::string name;

  // the type of bin (default/ignore/illegal)
  //bin_t bin_type;
  bin_t& get_bin_type() override
  {
    return bin_type;
  }

  /*! Storage for hit counts corresponding to intervals */
  //std::vector<uint64_t> interval_hits;
  std::vector<uint64_t>& get_interval_hits() override
  {
    return interval_hits;
  }

  /*! Name of the bin */
  //std::string name;
  std::string& get_name() override
  {
    return name;
  }

  /* function to introspect the bin's intervals */
  std::vector<interval_t<int>> get_intervals_to_int() const override
  {
    std::vector<interval_t<int>> intervals_int;
    for(auto inter_it : intervals)
    {
      intervals_int.push_back({fc4sc_type_traits<T>::to_int(inter_it.first),
                               fc4sc_type_traits<T>::to_int(inter_it.second)});
    }
    return intervals_int;
  }

  /* function to introspect the bin's intervals, the values in full */
  std::vector<interval_t<std::string>> get_intervals_decimal() const override
  {
    std::vector<interval_t<std::string>> intervals_dec;
    for (auto &intv : intervals)
      intervals_dec.push_back(interval_t<std::string>(to_decimal(intv.first), to_decimal(intv.second)));
    return intervals_dec;
  }

  std::vector<xml_user_attr> get_user_attrs() const override
  {
    std::vector<xml_user_attr> attrs;
    if (!fc4sc_type_traits<T>::has_xml_display_attrs) return attrs;
    for (size_t i = 0; i < intervals.size(); ++i)
      fc4sc_type_traits<T>::append_range_user_attrs(intervals[i].first, intervals[i].second, i, attrs);
    return attrs;
  }

  void accept_visitor(covVisitorBase& visitor) override
  {
    visitor.visit(*this);
  }

};

/*!
 * \brief Defines a class for default bins
 * \tparam T Type of values in this bin
 */
template <class T>
class bin : public bin_base
{
private:
  static_assert(fc4sc_type_traits<T>::is_supported, "Type is not supported by fc4sc!");
  friend binsof<T>;
  friend coverpoint<T>;

  // These constructors are private, making the only public constructor be
  // the one which receives a name as the first argument. This forces the user
  // to give a name for each instantiated bin.

  /*!
   *  \brief Takes a value and wraps it in a pair
   *  \param value Value associated with the bin
   *  \param args Rest of arguments
   */
  template <typename... Args>
  bin(T value, Args... args) : bin(args...) {
    const T v = fc4sc_type_traits<T>::validate_point(value);
    bin_data->intervals.push_back(interval(v, v));
    bin_data->interval_hits.push_back(0);
  }

  /*!
   *  \brief Adds a list of values to the bin, as the SystemVerilog
   *  set_covergroup_expression
   *  \param values New values associated with the bin
   *  \param args Rest of arguments
   */
  template <typename... Args>
  bin(const std::vector<T>& values, Args... args) : bin(args...) {
    for (const T& value : values)
    {
      const T v = fc4sc_type_traits<T>::validate_point(value);
      bin_data->intervals.push_back(interval(v, v));
      bin_data->interval_hits.push_back(0);
    }
  }

  /*!
   *  \brief Adds a new intervals to the bin
   *  \param intervals New vector of intervals associated with the bin
   *  \param args Rest of arguments
   */
  template <typename... Args>
  bin(std::vector<interval_t<T>> intervals_vec, Args... args) : bin(args...) {
    for(auto intv : intervals_vec)
    {
      bin_data->intervals.push_back(fc4sc_type_traits<T>::validate_interval(intv.first, intv.second));
      bin_data->interval_hits.push_back(0);
    }
  }

  /*!
   *  \brief Adds a new interval to the bin
   *  \param interval New interval associated with the bin
   *  \param args Rest of arguments
   */
  template <typename... Args>
  bin(interval_t<T> intv, Args... args) : bin(args...) {
    bin_data->intervals.push_back(fc4sc_type_traits<T>::validate_interval(intv.first, intv.second));
    bin_data->interval_hits.push_back(0);
  }

protected:
  /*! Default Constructor */
  bin() { }

  /*! Pointer to this object's data */
  bin_data_model<T>* bin_data = new bin_data_model<T>;

  /*! For ensuring the object's data has not been deallocated */
  std::weak_ptr<bool> valid_data = bin_data->valid;

  // the type of bin (default/ignore/illegal)
  //bin_t bin_type;
  bin_t& bin_type() override
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    return bin_data->bin_type;
  }

  /*! Storage for hit counts corresponding to intervals */
  //std::vector<uint64_t> interval_hits;
  std::vector<uint64_t>& interval_hits() override
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    return bin_data->interval_hits;
  }

  /*! Storage for the values. All are converted to intervals */
  //std::vector<interval_t<T>> intervals;
  std::vector<interval_t<T>>& intervals()
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    return bin_data->intervals;
  }

  /*! Name of the bin */
  //std::string name;
  std::string& name() override
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    return bin_data->name;
  }

  /*!
   *  \brief Comparator class for sorting vector of intervals
   */
  struct IntervalComp {
    bool operator() (const fc4sc::interval_t<T>& a, const fc4sc::interval_t<T>& b) const {
      return fc4sc_type_traits<T>::less(a.first, b.first);
    }
  };

  /*!
   *  \brief Checks and merges overlapping intervals
   */
  void remove_interval_overlap()
  {
    typedef fc4sc_type_traits<T> traits;
    if (bin_data->intervals.empty()) return;
    sort(bin_data->intervals.begin(),bin_data->intervals.end(),IntervalComp());
    auto intrv_end = bin_data->intervals.begin();
    for (auto intrv = std::next(intrv_end); intrv != bin_data->intervals.end(); intrv++)
    {
      if(!traits::less(intrv_end->second, intrv->first)) {
        // an interval inside the one before it does not shorten that one
        if(traits::less(intrv_end->second, intrv->second))
          intrv_end->second = intrv->second;
	std::cerr << "Warning: Merging overlapping intervals "
	          << "("  << traits::to_string(intrv_end->first) << "," << traits::to_string(intrv_end->second) << ")"
		  << " and "
		  << "(" << traits::to_string(intrv->first) << "," << traits::to_string(intrv->second) << ")"
	          << " within bin \"" << this->bin_data->name << "\"\n";
      }
      else {
        *(++intrv_end) = *intrv;
      }
    }
    bin_data->intervals.erase(++intrv_end,bin_data->intervals.end());
  }

  /*!
   *  \brief Keeps the values of the bin which satisfy a predicate
   */
  template <typename F>
  void apply_with(F pred)
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    bin_data->intervals = values_to_intervals(with_values(bin_data->intervals, pred, bin_data->name));
    bin_data->interval_hits.assign(bin_data->intervals.size(), 0);
  }

  /*!
   *  \brief Checks if the bin has no values, as after a with clause which
   *  kept none. An empty bin is not added to a coverpoint: its data is
   *  deleted and a warning is printed.
   *  \returns true if the bin is empty
   */
  bool drop_if_empty()
  {
    if (!bin_data->intervals.empty()) return false;
    std::cerr << "Warning: bin \"" << bin_data->name
              << "\" has no values and is not added to the coverpoint\n";
    delete bin_data;
    bin_data = nullptr;
    return true;
  }

public:

  /* function to introspect the bin's intervals */
  std::vector<interval_t<int>> get_intervals_to_int() const override
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    std::vector<interval_t<int>> intervals_int;
    for(auto inter_it : bin_data->intervals)
    {
      intervals_int.push_back({fc4sc_type_traits<T>::to_int(inter_it.first),
                               fc4sc_type_traits<T>::to_int(inter_it.second)});
    }
    return intervals_int;
  }

  /* function to introspect the bin's intervals, the values in full */
  std::vector<interval_t<std::string>> get_intervals_decimal() const override
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    return bin_data->get_intervals_decimal();
  }

  /* Virtual function used to register this bin inside a coverpoint */
  virtual void add_to_cvp(coverpoint<T> &cvp)
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    if (!cvp.cvp_data->in_ensure_bins_) {
      cvp.prepare_explicit_bin();
      cvp.record_bin_spec(*this);
    }
    if (drop_if_empty()) return;
    remove_interval_overlap();
    cvp.insert_intervals(cvp.regular_interval_map,*this,cvp.bins.size());
    cvp.bins.push_back(*this);
    cvp.cvp_data->bins_data.push_back(this->bin_data);
    cvp.update_default_bins();
  }

  /*!
   *  \brief Takes the bin name
   *  \param bin_name Name of the bin
   *  \param args Rest of arguments
   */
  template<typename ...Args>
  explicit bin(const std::string &bin_name, Args... args) : bin(args...) {
    static_assert(forbid_type<std::string, Args...>::value, "Bin constructor accepts only 1 name argument!");
    this->bin_data->name = bin_name;
    this->bin_data->bin_type = bin_t::default_;
  }

  /*!
   *  \brief Takes the bin name
   *  \param bin_name Name of the bin
   *  \param args Rest of arguments
   */
  template<typename ...Args>
  explicit bin(const char *bin_name, Args... args) : bin(std::string(bin_name), args...) {}

  /*! Default Destructor */
  virtual ~bin() = default;

  /*!
   *  \brief Keeps the values of the bin which satisfy a predicate, as the
   *  SystemVerilog with clause of a bin
   *  \param pred Callable taking a value of type T and returning true for
   *  the values to keep, as the with_covergroup_expression where the value
   *  is item
   *  \returns A copy of this bin, which shares its data
   *
   *    The SystemVerilog "bins even = {[0:255]} with (item % 2 == 0);" is
   *  written bin<int>("even", interval(0, 255)).with([](int v) { return
   *  v % 2 == 0; }), and the same works for illegal_bin, ignore_bin and
   *  bin_array. The predicate is called once for each value of the bin
   *  when the bin is constructed, so the bin may not have more than
   *  with_max_values values, and std::invalid_argument is thrown otherwise.
   *  A bin left without values is not added to its coverpoint.
   */
  template <typename F>
  bin<T> with(F pred)
  {
    apply_with(pred);
    return *this;
  }

  uint64_t get_hitcount() const override
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    uint64_t hitsum = 0;
    for (auto hitcount : bin_data->interval_hits)
      hitsum += hitcount;
    return hitsum;
  }

  /*!
   * \brief Samples the given value and interval index and increments hit counts
   * \param val Current sampled value
   * \param interval index
   */
  uint64_t sample(const T &val, unsigned int interval_index)
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    if(fc4sc_type_traits<T>::in_interval(
           val, this->bin_data->intervals[interval_index].first,
           this->bin_data->intervals[interval_index].second)) {
      this->bin_data->interval_hits[interval_index]++;
      return 1;
    }
    else {
      return 0;
    }
  }

  /*!
   * \brief Finds if the given value is contained in the bin
   * \param val Value to search for
   * \returns true if found, false otherwise
   */
  bool contains(const T &val) const
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    for (size_t i = 0; i < bin_data->intervals.size(); ++i)
      if (fc4sc_type_traits<T>::in_interval(
              val, bin_data->intervals[i].first, bin_data->intervals[i].second))
        return true;

    return false;
  }

  bool is_empty() const
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    return bin_data->intervals.empty();
  }

  const bin_t& bin_type() const override
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    return bin_data->bin_type;
  }

  const std::vector<uint64_t>& interval_hits() const override
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    return bin_data->interval_hits;
  }

  const std::string& name() const override
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    return bin_data->name;
  }

  std::vector<interval_t<T>> get_uncovered_intervals(unsigned int at_least = 1) const
  {
    if(valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    if (bin_data->bin_type != bin_t::default_ || bin_data->is_transition_bin())
      return std::vector<interval_t<T>>();
    if (at_least == 0 || get_hitcount() >= at_least)
      return std::vector<interval_t<T>>();
    return detail::normalize_uncovered_intervals<T>(bin_data->intervals, true);
  }

  friend std::vector<interval_t<T>> reunion<T>(const bin<T>& lhs, const std::vector<interval_t<T>>& rhs);
  friend std::vector<interval_t<T>> intersection<T>(const bin<T>& lhs, const std::vector<interval_t<T>>& rhs);
  friend std::vector<interval_t<T>> reunion<T>(const bin<T>& lhs, const bin<T>& rhs);
  friend std::vector<interval_t<T>> intersection<T>(const bin<T>& lhs, const bin<T>& rhs);
};

/*!
 * \brief Defines a class for illegal bins
 * \tparam T Type of values in this bin
 */
template <class T>
class illegal_bin final : public bin<T>
{
  static_assert(fc4sc_type_traits<T>::is_supported, "Type is not supported by fc4sc!");
  friend class coverpoint<T>;
protected:
  
  illegal_bin() = delete;

public:
  /*!
   *  \brief Forward to parent constructor
   */
  template <typename... Args>
  explicit illegal_bin(Args... args) : bin<T>::bin(args...) {
    this->bin_data->bin_type = bin_t::illegal_;
  }

  virtual ~illegal_bin() = default;

  /*!
   *  \brief Keeps the values of the bin which satisfy a predicate, see
   *  \link fc4sc::bin::with \endlink
   */
  template <typename F>
  illegal_bin<T> with(F pred)
  {
    this->apply_with(pred);
    return *this;
  }

  /*!
   * \brief Samples the given value and interval index and increments hit counts
   * \param val Current sampled value
   * \param interval index
   */
  uint64_t sample(const T &val, unsigned int interval_index)
  {
    if(this->valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    if(fc4sc_type_traits<T>::in_interval(
           val, this->bin_data->intervals[interval_index].first,
           this->bin_data->intervals[interval_index].second)) {
      // construct exception to be thrown
      illegal_bin_sample_exception e;
      e.update_bin_info(this->bin_data->name, fc4sc_type_traits<T>::to_string(val));
      this->bin_data->interval_hits[interval_index]++;
      throw e;
    }
    else {
      return 0;
    }
  }

  /* Virtual function used to register this bin inside a coverpoint */
  virtual void add_to_cvp(coverpoint<T> &cvp) override
  {
    if(this->valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    if (this->drop_if_empty()) return;
    cvp.invalidate_auto_bins();
    bin<T>::remove_interval_overlap();
    cvp.insert_intervals(cvp.illegal_interval_map,*this,cvp.illegal_bins.size());
    cvp.illegal_bins.push_back(*this);
    cvp.cvp_data->illegal_bins_data.push_back(this->bin_data);
    cvp.update_default_bins();
  }

};

template <class T>
class ignore_bin final : public bin<T>
{
  static_assert(fc4sc_type_traits<T>::is_supported, "Type is not supported by fc4sc!");
protected:

  ignore_bin() = delete;

public:
  /*!
   *  \brief Forward to parent constructor
   */
  template <typename... Args>
  explicit ignore_bin(Args... args) : bin<T>::bin(args...) {
    this->bin_data->bin_type = bin_t::ignore_;
  }

  virtual ~ignore_bin() = default;

  /*!
   *  \brief Keeps the values of the bin which satisfy a predicate, see
   *  \link fc4sc::bin::with \endlink
   */
  template <typename F>
  ignore_bin<T> with(F pred)
  {
    this->apply_with(pred);
    return *this;
  }

  /* Virtual function used to register this bin inside a coverpoint */
  virtual void add_to_cvp(coverpoint<T> &cvp) override
  {
    if(this->valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    if (this->drop_if_empty()) return;
    cvp.invalidate_auto_bins();
    bin<T>::remove_interval_overlap();
    cvp.insert_intervals(cvp.ignore_interval_map,*this,cvp.ignore_bins.size());
    cvp.ignore_bins.push_back(*this);
    cvp.cvp_data->ignore_bins_data.push_back(this->bin_data);
    cvp.update_default_bins();
  }

};


template <typename T>
inline T add_offset(T lo, uint64_t offset)
{
  return fc4sc_type_traits<T>::add_offset(lo, offset);
}

template <class T>
class bin_array final : public bin<T>
{
  static_assert(fc4sc_type_traits<T>::is_supported, "Type is not supported by fc4sc!");
  friend class coverpoint<T>;
protected:

  uint64_t count = 0;
  bool sparse = false;

  /*!
   * The bin array has a list of values, one in each interval, which are
   * distributed among count bins, as after a with clause
   */
  bool distribute = false;

  std::string orig_name_;
  std::vector<interval_t<T>> orig_intervals_;
  std::vector<T> orig_values_;
  uint64_t orig_count_ = 0;
  bool orig_sparse_ = false;
  bool orig_from_values_ = false;
  std::vector<std::function<bool(const T&)>> with_preds_;

  bin_array() = delete;

public:
  /*!
   * \brief Constructs an bin_array which will split an interval into multiple
   * equal parts. The number of sub-intervals is specified via the count argument
   */
  explicit bin_array(const std::string &name, uint64_t count, interval_t<T> intv) :
    bin<T>(name, intv), count(count), sparse(false),
    orig_name_(name), orig_count_(count), orig_sparse_(false), orig_from_values_(false)
  {
    orig_intervals_.push_back(fc4sc_type_traits<T>::validate_interval(intv.first, intv.second));
  }

  /*!
   * \brief Constructs an bin_array from a vector of intervals where each
   * interval will be nested by a bin
   */
  explicit bin_array(const std::string &name, std::vector<interval_t<T>>&& intvs) :
    count(intvs.size()), sparse(true),
    orig_name_(name), orig_count_(intvs.size()), orig_sparse_(true), orig_from_values_(false)
  {
    this->bin_data->name = name;
    this->bin_data->bin_type = bin_t::default_;
    for (const auto& iv : intvs) {
      this->bin_data->intervals.push_back(fc4sc_type_traits<T>::validate_interval(iv.first, iv.second));
    }
    orig_intervals_ = this->bin_data->intervals;
  }

  /*!
   * \brief Constructs an bin_array from a vector of intervals ref where each
   * interval will be nested by a bin
   */
  explicit bin_array(const std::string &name, std::vector<interval_t<T>>& intvs) :
    count(intvs.size()), sparse(true),
    orig_name_(name), orig_count_(intvs.size()), orig_sparse_(true), orig_from_values_(false)
  {
    this->bin_data->name = name;
    this->bin_data->bin_type = bin_t::default_;
    for (const auto& iv : intvs) {
      this->bin_data->intervals.push_back(fc4sc_type_traits<T>::validate_interval(iv.first, iv.second));
    }
    orig_intervals_ = this->bin_data->intervals;
  }

  /*!
   * \brief Constructs an bin_array from a vector of values where each
   * values will be nested by a bin
   */
  explicit bin_array(const std::string &name, const std::vector<T>& vals) :
    count(vals.size()), sparse(true),
    orig_name_(name), orig_values_(vals), orig_count_(vals.size()), orig_sparse_(true), orig_from_values_(true)
  {
    this->bin_data->name = name;
    this->bin_data->bin_type = bin_t::default_;
    this->bin_data->intervals.clear();
    this->bin_data->intervals.reserve(this->count);
    for (size_t i = 0; i < orig_values_.size(); ++i) {
      const T v = fc4sc_type_traits<T>::validate_point(static_cast<T>(orig_values_[i]));
      orig_values_[i] = v;
      this->bin_data->intervals.push_back(fc4sc::interval(v, v));
    }
    orig_intervals_ = this->bin_data->intervals;
  }

  /*!
   * \brief Constructs a bin_array of count bins, among which the values are
   * distributed as for the SystemVerilog "bins b[count] = set_covergroup_expression;":
   * the first values.size() / count values are in the first bin, the next ones
   * in the next bin, and the last bin has the remaining values. If there are
   * fewer values than bins, the bins left without values are not created.
   *
   * The values are deduced as a std::vector<T>, so that a braced pair, as in
   * bin_array<int>("b", 4, {0, 15}), keeps selecting the interval constructor.
   * Give the values as std::vector<T>{...}.
   */
  template <typename V, typename = typename std::enable_if<std::is_same<V, std::vector<T>>::value>::type>
  explicit bin_array(const std::string &name, uint64_t count, const V& values) :
    bin_array(name, values)
  {
    if (count == 0)
      throw std::invalid_argument("Bin array \"" + name + "\" needs at least one bin");
    this->count = count;
    this->sparse = false;
    this->distribute = true;
    this->orig_count_ = count;
    this->orig_sparse_ = false;
  }

  virtual ~bin_array() = default;

  /*!
   *  \brief Keeps the values of the bin array which satisfy a predicate, as
   *  the SystemVerilog with clause, see \link fc4sc::bin::with \endlink
   */
  template <typename F>
  bin_array<T> with(F pred)
  {
    if(this->valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    std::function<bool(const T&)> fn(pred);
    with_preds_.push_back(fn);
    auto values = with_values(this->bin_data->intervals, pred, this->bin_data->name);
    this->bin_data->intervals.clear();
    for (const T& v : values)
      this->bin_data->intervals.push_back(interval(v, v));
    this->bin_data->interval_hits.clear();
    if (this->sparse)
      this->count = values.size();
    else
      this->distribute = true;
    return *this;
  }

  void add_to_cvp_with_mode(coverpoint<T> &cvp, bool distribute_first)
  {
    typedef fc4sc_type_traits<T> traits;
    if (!this->orig_sparse_ && this->orig_count_ == 0)
      throw std::invalid_argument("Bin array \"" + this->orig_name_ + "\" needs at least one bin");

    const bool prev_guard = cvp.cvp_data->in_ensure_bins_;
    cvp.cvp_data->in_ensure_bins_ = true;
    try {
      if (distribute_first && !with_preds_.empty() && !this->orig_sparse_) {
        auto matches_all = [&](const T& v) -> bool {
          for (const auto& pred : with_preds_) {
            if (!pred(v)) return false;
          }
          return true;
        };
        if (this->orig_from_values_) {
          const uint64_t nvals = this->orig_values_.size();
          const uint64_t per_bin = nvals / this->orig_count_;
          for (uint64_t i = 0; i < this->orig_count_; ++i) {
            uint64_t first = i * per_bin;
            uint64_t last = (i == this->orig_count_ - 1) ? nvals : first + per_bin;
            if (per_bin == 0) {
              if (i >= nvals) break;
              first = i;
              last = i + 1;
            }
            std::vector<T> kept;
            for (uint64_t k = first; k < last; ++k) {
              if (matches_all(this->orig_values_[k]))
                kept.push_back(this->orig_values_[k]);
            }
            if (!kept.empty()) {
              std::stringstream ss;
              ss << this->orig_name_ << "[" << i << "]";
              bin<T>(ss.str(), values_to_intervals(kept)).add_to_cvp(cvp);
            }
          }
        } else {
          const T lo = this->orig_intervals_[0].first;
          const T hi = this->orig_intervals_[0].second;
          auto buckets = traits::split_interval(lo, hi, this->orig_count_, true);
          uint64_t total_tested = 0;
          for (size_t i = 0; i < buckets.size(); ++i) {
            std::vector<interval_t<T>> one(1, buckets[i]);
            auto kept = with_values(one, matches_all, this->orig_name_, &total_tested);
            if (!kept.empty()) {
              std::stringstream ss;
              ss << this->orig_name_ << "[" << i << "]";
              bin<T>(ss.str(), values_to_intervals(kept)).add_to_cvp(cvp);
            }
          }
        }
        if (this->bin_data != nullptr && this->valid_data.use_count() > 0) {
          delete this->bin_data;
          this->bin_data = nullptr;
        }
      } else if (this->distribute) {
        auto& values = this->bin_data->intervals;
        const uint64_t per_bin = values.size() / this->count;
        std::stringstream ss;
        for (uint64_t i = 0; i < this->count; ++i) {
          uint64_t first = i * per_bin;
          uint64_t last = (i == this->count - 1) ? values.size() : first + per_bin;
          if (per_bin == 0) {
            if (i >= values.size()) break;
            first = i;
            last = i + 1;
          }
          std::vector<T> bin_values;
          for (uint64_t k = first; k < last; ++k)
            bin_values.push_back(values[k].first);
          ss << this->bin_data->name << "[" << i << "]";
          bin<T>(ss.str(), values_to_intervals(bin_values)).add_to_cvp(cvp);
          ss.str(std::string());
        }
        if (this->bin_data != nullptr && this->valid_data.use_count() > 0) {
          delete this->bin_data;
          this->bin_data = nullptr;
        }
      } else if (this->sparse) {
        std::stringstream ss;
        for (size_t i = 0; i < this->bin_data->intervals.size(); ++i) {
          ss << this->bin_data->name << "[" << i << "]";
          bin<T>(ss.str(), this->bin_data->intervals[i]).add_to_cvp(cvp);
          ss.str(std::string());
        }
        if (this->bin_data != nullptr && this->valid_data.use_count() > 0) {
          delete this->bin_data;
          this->bin_data = nullptr;
        }
      } else {
        const T lo = this->bin_data->intervals[0].first;
        const T hi = this->bin_data->intervals[0].second;
        uint64_t dist = 0;
        if (traits::is_discrete && traits::try_distance_u64(lo, hi, dist) && this->count - 1 > dist) {
          this->bin<T>::add_to_cvp(cvp);
        } else {
          auto parts = traits::split_interval(lo, hi, this->count, false);
          if (parts.size() == 1 && this->count > 1) {
            this->bin<T>::add_to_cvp(cvp);
          } else {
            std::stringstream ss;
            for (size_t i = 0; i < parts.size(); ++i) {
              ss << this->bin_data->name << "[" << i << "]";
              bin<T>(ss.str(), parts[i]).add_to_cvp(cvp);
              ss.str(std::string());
            }
            if (this->bin_data != nullptr && this->valid_data.use_count() > 0) {
              delete this->bin_data;
              this->bin_data = nullptr;
            }
          }
        }
      }
    } catch (...) {
      cvp.cvp_data->in_ensure_bins_ = prev_guard;
      throw;
    }
    cvp.cvp_data->in_ensure_bins_ = prev_guard;
  }

  /* Virtual function used to register this bin inside a coverpoint */
  virtual void add_to_cvp(coverpoint<T> &cvp) override
  {
    if (!this->sparse && this->count == 0)
      throw std::invalid_argument("Bin array \"" + this->orig_name_ + "\" needs at least one bin");
    if (!cvp.cvp_data->in_ensure_bins_) {
      cvp.prepare_explicit_bin();
      if (!with_preds_.empty()) cvp.has_with_bin_array_ = true;
      cvp.record_bin_array_spec(*this);
    }
    const bool df = cvp.cvp_data->type_option().distribute_first;
    add_to_cvp_with_mode(cvp, df);
  }
};

/*!
 * \brief Maximum number of value sequences a transition may expand to
 */
static const uint64_t trans_max_sequences = 1 << 16;

/*!
 * \brief Maximum number of values in all the value sequences of a transition
 */
static const uint64_t trans_max_values = 1 << 20;

/*!
 * \brief Maximum number of values a transition with goto or nonconsecutive
 * repetitions may match in a row, counting a gap of other values as one
 */
static const uint64_t trans_max_positions = 1 << 12;

/*!
 * \brief Kind of repetition of a transition step
 */
enum trans_repeat_kind
{
  /*! [*n], see \link fc4sc::repeat \endlink */
  trans_consecutive,
  /*! [->n], see \link fc4sc::goto_repeat \endlink */
  trans_goto,
  /*! [=n], see \link fc4sc::nonconsecutive_repeat \endlink */
  trans_nonconsecutive
};

/*!
 * \brief Repetition of a transition step, see \link fc4sc::repeat \endlink,
 * \link fc4sc::goto_repeat \endlink and \link fc4sc::nonconsecutive_repeat \endlink
 * \tparam S Type of the repeated step
 */
template <typename S>
struct trans_repeat_t
{
  S step;
  uint64_t min;
  uint64_t max;
  trans_repeat_kind kind;
};

/*!
 *  \brief Repeats a step of a transition, as the SystemVerilog step [*n]
 *  \param step Value, interval, vector of values or vector of intervals
 *  \param count Number of consecutive repetitions, at least 1
 */
template <typename S>
trans_repeat_t<S> repeat(S step, uint64_t count)
{
  return trans_repeat_t<S>{step, count, count, trans_consecutive};
}

/*!
 *  \brief Repeats a step of a transition, as the SystemVerilog step [*min:max]
 *  \param step Value, interval, vector of values or vector of intervals
 *  \param min Minimum number of consecutive repetitions, which may be 0:
 *  (1 => 2 [*0:1] => 3) matches 1 => 3 and 1 => 2 => 3
 *  \param max Maximum number of consecutive repetitions
 */
template <typename S>
trans_repeat_t<S> repeat(S step, uint64_t min, uint64_t max)
{
  return trans_repeat_t<S>{step, min, max, trans_consecutive};
}

/*!
 *  \brief Goto repetition of a step of a transition, as the SystemVerilog
 *  step [->n]: the step takes count values of the step, not necessarily
 *  consecutive, and ends with the last of them. (1 => 3 [-> 2] => 5) is
 *  1 => ... => 3 => ... => 3 => 5, where each ... is any number of values,
 *  none of them 3.
 *  \param step Value, interval, vector of values or vector of intervals
 *  \param count Number of values of the step, at least 1
 */
template <typename S>
trans_repeat_t<S> goto_repeat(S step, uint64_t count)
{
  return trans_repeat_t<S>{step, count, count, trans_goto};
}

/*!
 *  \brief Goto repetition of a step of a transition, as the SystemVerilog
 *  step [->min:max], see \link fc4sc::goto_repeat \endlink
 */
template <typename S>
trans_repeat_t<S> goto_repeat(S step, uint64_t min, uint64_t max)
{
  return trans_repeat_t<S>{step, min, max, trans_goto};
}

/*!
 *  \brief Nonconsecutive repetition of a step of a transition, as the
 *  SystemVerilog step [=n]: as the goto repetition, but the step may also
 *  be followed by values which are not of the step. (1 => 3 [= 2] => 5) is
 *  1 => ... => 3 => ... => 3 => ... => 5, where each ... is any number of
 *  values, none of them 3.
 *  \param step Value, interval, vector of values or vector of intervals
 *  \param count Number of values of the step, at least 1
 */
template <typename S>
trans_repeat_t<S> nonconsecutive_repeat(S step, uint64_t count)
{
  return trans_repeat_t<S>{step, count, count, trans_nonconsecutive};
}

/*!
 *  \brief Nonconsecutive repetition of a step of a transition, as the
 *  SystemVerilog step [=min:max], see \link fc4sc::nonconsecutive_repeat \endlink
 */
template <typename S>
trans_repeat_t<S> nonconsecutive_repeat(S step, uint64_t min, uint64_t max)
{
  return trans_repeat_t<S>{step, min, max, trans_nonconsecutive};
}

/*!
 * \brief Automaton of a transition with goto or nonconsecutive repetitions,
 * whose value sequences cannot be listed, as the number of values between
 * the repeated values has no limit
 * \tparam T Type of the values
 *
 *   Each position of the automaton matches one sampled value: a value of
 * a step, or a value which is not of a step, in the gaps of the goto and
 * nonconsecutive repetitions. A transition may start at every sample, and
 * each start is followed as a thread with the positions it reached.
 *
 *   A match of a bin is not counted if the same values are a match of an
 * ignored transition (IEEE 1800-2017 19.5.6), whatever their number. Each
 * thread also follows the ignored transitions with goto or nonconsecutive
 * repetitions from its start, given as the exclusions, so that it knows if
 * its values are one of them. The threads which started within the last
 * window samples are kept apart, as their lengths are compared with the
 * ignored value sequences; older threads with the same positions in all
 * the automatons match the same values from then on, and only the latest
 * of them, which is the shortest match, is kept.
 */
template <typename T>
class trans_pattern
{
public:

  struct position
  {
    /*! The values of the step */
    std::vector<interval_t<T>> values;
    /*! The position matches the values which are not of the step */
    bool negated;
    /*! The positions which may match the next value */
    std::vector<size_t> follow;
  };

  std::vector<position> positions;

  /*! The positions which may match the first value */
  std::vector<size_t> first;

  /*! The positions which may match the last value */
  std::vector<bool> last;

  /*! The shortest value sequence of the transition, for the reports */
  std::vector<T> shortest;

  /*! The transition written as in SystemVerilog, for the messages */
  std::string text;

  /*! A match in progress */
  struct thread
  {
    /*! Number of the sample which started it */
    uint64_t start;
    /*! The positions it reached in this automaton, then in each exclusion */
    std::vector<std::vector<bool>> active;
    /*! It is a match of this transition which ends with the last sample */
    bool accepted;
    /*! Its values are a match of one of the exclusions */
    bool excluded;
  };

  /*! The matches in progress, the oldest first */
  std::vector<thread> threads;

  /*! Number of the last sample */
  uint64_t last_sample = 0;

  /*! Clears the matches in progress, as after an ignored value */
  void reset()
  {
    threads.clear();
  }

  /*!
   * \brief Matches a sampled value
   * \param value The value
   * \param sample Number of the sample, from 1, which grows by one with
   * each sample
   * \param exclusions The ignored transitions with goto or nonconsecutive
   * repetitions, whose matches are not matches of this transition
   * \param window Number of the last samples whose threads are not merged
   */
  void step(const T& value, uint64_t sample,
            const std::vector<const trans_pattern<T>*>& exclusions, size_t window)
  {
    last_sample = sample;
    std::vector<thread> next;
    next.reserve(threads.size() + 1);
    for (auto &t : threads)
    {
      if (t.active.size() != exclusions.size() + 1) continue;
      thread n{t.start, std::vector<std::vector<bool>>(), false, false};
      n.active.push_back(advance(t.active[0], value));
      if (!any(n.active[0])) continue;
      for (size_t k = 0; k < exclusions.size(); ++k)
        n.active.push_back(exclusions[k]->advance(t.active[k + 1], value));
      next.push_back(std::move(n));
    }
    thread n{sample, std::vector<std::vector<bool>>(), false, false};
    n.active.push_back(begin(value));
    if (any(n.active[0])) {
      for (size_t k = 0; k < exclusions.size(); ++k)
        n.active.push_back(exclusions[k]->begin(value));
      next.push_back(std::move(n));
    }

    threads.clear();
    for (auto &t : next)
    {
      bool merged = false;
      if (sample - t.start >= window)
        for (auto &kept : threads)
          if (sample - kept.start >= window && kept.active == t.active) {
            kept.start = std::max(kept.start, t.start);
            merged = true;
            break;
          }
      if (merged) continue;
      t.accepted = accepts(t.active[0]);
      for (size_t k = 0; k < exclusions.size(); ++k)
        t.excluded = t.excluded || exclusions[k]->accepts(t.active[k + 1]);
      threads.push_back(std::move(t));
    }
  }

  /*!
   * \brief Finds the matches which end with the last sample
   * \param excluded Lengths of the last values which are not to be
   * matched, or nullptr
   * \param matched Returns the lengths of the matches, up to max_length,
   * if not nullptr
   * \param max_length Longest length returned in matched
   * \returns Length of the shortest match which is not excluded, or 0
   */
  size_t match(const std::vector<size_t>* excluded, std::vector<size_t>* matched,
               size_t max_length) const
  {
    size_t shortest = 0;
    for (auto &t : threads)
    {
      if (!t.accepted) continue;
      const size_t length = static_cast<size_t>(last_sample - t.start + 1);
      if (matched != nullptr && length <= max_length) matched->push_back(length);
      if (t.excluded) continue;
      if (excluded != nullptr &&
          std::find(excluded->begin(), excluded->end(), length) != excluded->end()) continue;
      if (shortest == 0 || length < shortest) shortest = length;
    }
    return shortest;
  }

  /*! The values of the steps */
  std::vector<interval_t<T>> step_values() const
  {
    std::vector<interval_t<T>> values;
    for (auto &pos : positions)
      if (!pos.negated)
        values.insert(values.end(), pos.values.begin(), pos.values.end());
    return values;
  }

private:

  static bool any(const std::vector<bool>& active)
  {
    return std::find(active.begin(), active.end(), true) != active.end();
  }

  /*! The positions which a match starting with a value reaches */
  std::vector<bool> begin(const T& value) const
  {
    std::vector<bool> next(positions.size(), false);
    for (auto q : first)
      if (matches(q, value))
        next[q] = true;
    return next;
  }

  /*! The positions which a match reaches with the next value */
  std::vector<bool> advance(const std::vector<bool>& active, const T& value) const
  {
    std::vector<bool> next(positions.size(), false);
    for (size_t p = 0; p < active.size(); ++p)
    {
      if (!active[p]) continue;
      for (auto q : positions[p].follow)
        if (!next[q] && matches(q, value))
          next[q] = true;
    }
    return next;
  }

  /*! A match which reached the positions is a match of the transition */
  bool accepts(const std::vector<bool>& active) const
  {
    for (size_t p = 0; p < active.size(); ++p)
      if (active[p] && last[p])
        return true;
    return false;
  }

  bool matches(size_t p, const T& value) const
  {
    bool in = false;
    for (auto &intv : positions[p].values)
      in = in || fc4sc_type_traits<T>::in_interval(value, intv.first, intv.second);
    return in != positions[p].negated;
  }
};

/*!
 * \brief Builds the automaton of a transition, by the positions of its
 * values (Glushkov construction)
 */
template <typename T>
class trans_pattern_builder
{
public:

  /*! The positions which match the first and the last values of a part */
  struct part
  {
    bool nullable;
    std::vector<size_t> first;
    std::vector<size_t> last;
  };

  trans_pattern<T> pattern;

  part empty() const
  {
    return part{true, std::vector<size_t>(), std::vector<size_t>()};
  }

  part value(const std::vector<interval_t<T>>& values, bool negated)
  {
    if (pattern.positions.size() >= trans_max_positions)
      throw std::invalid_argument("Transition has too many repetitions");
    pattern.positions.push_back(typename trans_pattern<T>::position{values, negated, std::vector<size_t>()});
    const size_t p = pattern.positions.size() - 1;
    return part{false, std::vector<size_t>(1, p), std::vector<size_t>(1, p)};
  }

  part concat(const part& a, const part& b)
  {
    for (auto l : a.last)
    {
      auto& follow = pattern.positions[l].follow;
      follow.insert(follow.end(), b.first.begin(), b.first.end());
    }
    part c;
    c.nullable = a.nullable && b.nullable;
    c.first = a.first;
    if (a.nullable) c.first.insert(c.first.end(), b.first.begin(), b.first.end());
    c.last = b.last;
    if (b.nullable) c.last.insert(c.last.end(), a.last.begin(), a.last.end());
    return c;
  }

  part star(const part& a)
  {
    concat(a, a);
    part c = a;
    c.nullable = true;
    return c;
  }

  part optional(const part& a)
  {
    part c = a;
    c.nullable = true;
    return c;
  }

  /*! One repetition of a step */
  part once(const std::vector<interval_t<T>>& values, trans_repeat_kind kind)
  {
    if (kind == trans_consecutive)
      return value(values, false);
    // a gap of other values, then a value of the step
    part p = concat(star(value(values, true)), value(values, false));
    if (kind == trans_nonconsecutive)
      p = concat(p, star(value(values, true)));
    return p;
  }

  /*! A step repeated min to max times */
  part repeated(const std::vector<interval_t<T>>& values, trans_repeat_kind kind,
                uint64_t min, uint64_t max)
  {
    part p = empty();
    for (uint64_t n = 0; n < min; ++n)
      p = concat(p, once(values, kind));
    // the optional repetitions, as (x (x (x)?)?)?
    std::vector<part> extra;
    for (uint64_t n = min; n < max; ++n)
      extra.push_back(once(values, kind));
    part tail = empty();
    for (size_t i = extra.size(); i > 0; --i)
      tail = optional(concat(extra[i - 1], tail));
    return concat(p, tail);
  }

  /*! Completes the automaton of the whole transition */
  void finish(const part& whole)
  {
    pattern.first = whole.first;
    pattern.last.assign(pattern.positions.size(), false);
    for (auto l : whole.last)
      pattern.last[l] = true;
    for (auto &pos : pattern.positions)
    {
      std::sort(pos.follow.begin(), pos.follow.end());
      pos.follow.erase(std::unique(pos.follow.begin(), pos.follow.end()), pos.follow.end());
    }
    std::sort(pattern.first.begin(), pattern.first.end());
    pattern.first.erase(std::unique(pattern.first.begin(), pattern.first.end()), pattern.first.end());
    pattern.reset();
  }
};

/*!
 * \brief A transition: a list of steps, where each step is a set of values,
 * which a coverpoint must take in consecutive samples
 * \tparam T Type of the values
 *
 *   Each argument is a step and can be a value, an interval, a vector of
 * values or a vector of intervals. A step given to \link fc4sc::repeat \endlink
 * is repeated. The SystemVerilog transition (1 => [3:4] => 5,7) is written
 * trans<int>(1, interval(3,4), std::vector<int>{5,7}), and (1 => 2 [*2:3])
 * is written trans<int>(1, fc4sc::repeat(2, 2, 3)).
 */
template <typename T>
class trans
{
  static_assert(fc4sc_type_traits<T>::is_supported, "Type is not supported by fc4sc!");

  struct step_t
  {
    std::vector<interval_t<T>> values;
    uint64_t min;
    uint64_t max;
    trans_repeat_kind kind;
  };

  std::vector<step_t> steps;

  static std::vector<interval_t<T>> to_set(T value)
  {
    const T v = fc4sc_type_traits<T>::validate_point(value);
    return std::vector<interval_t<T>>{interval(v, v)};
  }

  static std::vector<interval_t<T>> to_set(interval_t<T> intv)
  {
    return std::vector<interval_t<T>>{
        fc4sc_type_traits<T>::validate_interval(intv.first, intv.second)};
  }

  static std::vector<interval_t<T>> to_set(const std::vector<interval_t<T>>& intvs)
  {
    std::vector<interval_t<T>> set;
    for (auto &intv : intvs)
      set.push_back(to_set(intv)[0]);
    return set;
  }

  static std::vector<interval_t<T>> to_set(const std::vector<T>& values)
  {
    std::vector<interval_t<T>> set;
    for (const T& value : values) {
      const T v = fc4sc_type_traits<T>::validate_point(value);
      set.push_back(interval(v, v));
    }
    return set;
  }

  void add() {}

  template <typename S, typename... Args>
  void add(const trans_repeat_t<S>& rep, Args... args)
  {
    if (rep.max == 0 || rep.min > rep.max)
      throw std::invalid_argument("Transition repetition must be [*n] or [*min:max] with 0 <= min <= max and max > 0");
    if (rep.kind != trans_consecutive && rep.min == 0)
      throw std::invalid_argument("Goto and nonconsecutive repetitions must be [->n] or [=n] with n > 0");
    steps.push_back(step_t{to_set(rep.step), rep.min, rep.max, rep.kind});
    add(args...);
  }

  template <typename S, typename... Args>
  void add(const S& step, Args... args)
  {
    steps.push_back(step_t{to_set(step), 1, 1, trans_consecutive});
    add(args...);
  }

  /*! Writes a value as a number, also for the char types */
  static std::string to_text(T value)
  {
    return fc4sc_type_traits<T>::to_string(value);
  }

  /*! Adds n to count and checks that count stays within the limit */
  static void add_count(uint64_t& count, uint64_t n)
  {
    if (n > trans_max_sequences || count + n > trans_max_sequences)
      throw std::invalid_argument("Transition expands to too many value sequences");
    count += n;
  }

  /*! Multiplies count by n and checks that count stays within the limit */
  static void mul_count(uint64_t& count, uint64_t n)
  {
    if (n > trans_max_sequences || (n != 0 && count > trans_max_sequences / n))
      throw std::invalid_argument("Transition expands to too many value sequences");
    count *= n;
  }

  /*! Adds n to a number of values and checks that it stays within the limit */
  static void add_values(uint64_t& count, uint64_t n)
  {
    if (n > trans_max_values || count + n > trans_max_values)
      throw std::invalid_argument("Transition expands to too many values");
    count += n;
  }

  /*! Multiplies a number of values by n and checks that it stays within the limit */
  static void mul_values(uint64_t& count, uint64_t n)
  {
    if (n != 0 && count > trans_max_values / n)
      throw std::invalid_argument("Transition expands to too many values");
    count *= n;
  }

  /*! Number of values in a step */
  static uint64_t values_count(const std::vector<interval_t<T>>& set)
  {
    uint64_t count = 0;
    for (auto &intv : set)
    {
      add_count(count, fc4sc_type_traits<T>::interval_count(intv.first, intv.second, trans_max_sequences));
    }
    return count;
  }

public:

  /*!
   *  \brief Takes the steps of the transition
   *  \param args Steps of the transition, see \link fc4sc::trans \endlink
   */
  template <typename... Args>
  explicit trans(Args... args)
  {
    add(args...);
    validate_steps();
  }

  /*!
   *  \brief Constructs a transition from a runtime vector of repeated steps
   */
  template <typename S>
  explicit trans(const std::vector<trans_repeat_t<S>>& step_list)
  {
    for (const auto& s : step_list)
      add(s);
    validate_steps();
  }

  /*!
   *  \brief Creates a runtime builder for transitions with dynamic step counts
   */
  struct builder {
    trans<T> result{empty_tag{}};

    template <typename S>
    builder& add_step(const S& step) {
      result.add(step);
      return *this;
    }

    trans<T> build() {
      result.validate_steps();
      return std::move(result);
    }
  };

private:
  struct empty_tag {};
  explicit trans(empty_tag) {}

  void validate_steps() const
  {
    if (steps.empty())
      throw std::invalid_argument("Transition needs at least one step");
    bool empty = true;
    for (auto &step : steps)
      empty = empty && (step.min == 0);
    if (empty)
      throw std::invalid_argument("Transition must match at least one value");
  }

public:

  /*!
   *  \brief Checks if the transition has goto or nonconsecutive repetitions,
   *  which match value sequences of any length: the transition is then
   *  matched by its automaton, see pattern(), and has no list of sequences
   */
  bool is_pattern() const
  {
    for (auto &step : steps)
      if (step.kind != trans_consecutive)
        return true;
    return false;
  }

  /*!
   *  \brief Returns the transition written as in SystemVerilog
   */
  std::string text() const
  {
    std::string out;
    for (size_t s = 0; s < steps.size(); ++s)
    {
      const step_t& step = steps[s];
      if (s > 0) out += " => ";
      for (size_t i = 0; i < step.values.size(); ++i)
      {
        if (i > 0) out += ",";
        if (fc4sc_type_traits<T>::equal(step.values[i].first, step.values[i].second))
          out += to_text(step.values[i].first);
        else
          out += "[" + to_text(step.values[i].first) + ":" + to_text(step.values[i].second) + "]";
      }
      if (step.kind == trans_consecutive && step.min == 1 && step.max == 1)
        continue;
      out += (step.kind == trans_goto) ? " [->" : (step.kind == trans_nonconsecutive) ? " [=" : " [*";
      out += std::to_string(step.min);
      if (step.max != step.min)
        out += ":" + std::to_string(step.max);
      out += "]";
    }
    return out;
  }

  /*!
   *  \brief Returns the automaton which matches this transition, for a
   *  transition with goto or nonconsecutive repetitions
   *
   *  Throws std::invalid_argument if the transition has more than
   *  trans_max_positions values in a row, where a gap of other values in a
   *  goto or nonconsecutive repetition counts as one.
   */
  trans_pattern<T> pattern() const
  {
    uint64_t positions = 0;
    for (auto &step : steps)
    {
      const uint64_t per_step = (step.kind == trans_consecutive) ? 1 :
                                (step.kind == trans_goto) ? 2 : 3;
      if (step.max > trans_max_positions)
        throw std::invalid_argument("Transition has too many repetitions");
      positions += per_step * step.max;
      if (positions > trans_max_positions)
        throw std::invalid_argument("Transition has too many repetitions");
    }
    trans_pattern_builder<T> builder;
    auto whole = builder.empty();
    for (auto &step : steps)
    {
      whole = builder.concat(whole, builder.repeated(step.values, step.kind, step.min, step.max));
      for (uint64_t n = 0; n < step.min; ++n)
        builder.pattern.shortest.push_back(step.values[0].first);
    }
    builder.finish(whole);
    builder.pattern.text = text();
    return builder.pattern;
  }

  /*!
   *  \brief Returns all the value sequences which match this transition
   *
   *  Throws std::invalid_argument if there are more than trans_max_sequences
   *  sequences, or more than trans_max_values values in all of them, or if
   *  the transition has goto or nonconsecutive repetitions.
   */
  std::vector<std::vector<T>> sequences() const
  {
    if (is_pattern())
      throw std::invalid_argument("Transition with goto or nonconsecutive repetitions has no list of value sequences");

    // count the sequences and their values before building them
    uint64_t count = 1;
    uint64_t length = 0;
    std::vector<std::vector<T>> step_values;
    for (auto &step : steps)
    {
      const uint64_t values = values_count(step.values);
      if (step.min > trans_max_values)
        throw std::invalid_argument("Transition expands to too many values");

      // sequences of the step: sum of values^n, and their values: sum of n*values^n
      uint64_t power = 1;
      for (uint64_t n = 1; n < step.min; ++n)
        mul_count(power, values);
      uint64_t step_count = 0;
      uint64_t step_length = 0;
      for (uint64_t n = step.min; n <= step.max; ++n)
      {
        // [*0] adds one sequence without values
        if (n > 0) mul_count(power, values);
        add_count(step_count, power);
        add_values(step_length, n * power);
      }

      uint64_t new_length = length;
      mul_values(new_length, step_count);
      uint64_t step_part = count;
      mul_values(step_part, step_length);
      add_values(new_length, step_part);
      mul_count(count, step_count);
      length = new_length;

      step_values.push_back(std::vector<T>());
      for (auto &intv : step.values)
      {
        fc4sc_type_traits<T>::enumerate_interval(intv.first, intv.second, step_values.back());
      }
    }

    // the step lists of all the repetition counts
    std::vector<std::vector<const std::vector<T>*>> lists(1);
    for (size_t s = 0; s < steps.size(); ++s)
    {
      std::vector<std::vector<const std::vector<T>*>> new_lists;
      for (auto &list : lists)
      {
        for (uint64_t n = steps[s].min; n <= steps[s].max; ++n)
        {
          new_lists.push_back(list);
          new_lists.back().insert(new_lists.back().end(), n, &step_values[s]);
        }
      }
      lists.swap(new_lists);
    }

    // all the value combinations of each step list
    std::vector<std::vector<T>> result;
    result.reserve(count);
    for (auto &list : lists)
    {
      std::vector<size_t> index(list.size(), 0);
      std::vector<T> seq(list.size());
      for (size_t i = 0; i < list.size(); ++i)
        seq[i] = (*list[i])[0];
      bool more = true;
      while (more)
      {
        result.push_back(seq);
        // next combination, the last step changes first
        more = false;
        for (size_t i = list.size(); i > 0 && !more; --i)
        {
          const size_t p = i - 1;
          if (++index[p] == list[p]->size())
            index[p] = 0;
          else
            more = true;
          seq[p] = (*list[p])[index[p]];
        }
      }
    }
    return result;
  }
};

/*!
 * \brief Defines a class for the data model of transition bins
 * \tparam T Type of values in this bin
 */
template <class T>
class transition_bin_data_model : public bin_data_model<T>
{
public:
  bool is_transition_bin() const override
  {
    return true;
  }

  /*! The value sequences of this bin. interval_hits holds their hit counts */
  std::vector<std::vector<T>> sequences;

  /*!
   * The transitions with goto or nonconsecutive repetitions, matched by
   * their automaton. Their hit counts are in interval_hits after the hit
   * counts of the sequences.
   */
  std::vector<trans_pattern<T>> patterns;

  /*
   * function to introspect the bin's sequences: the sequences, then the
   * shortest sequence of each transition with goto or nonconsecutive
   * repetitions
   */
  std::vector<std::vector<int>> get_sequences_to_int() const override
  {
    std::vector<std::vector<int>> sequences_int;
    for (auto &seq : sequences)
    {
      sequences_int.push_back(std::vector<int>());
      for (const T& value : seq)
        sequences_int.back().push_back(fc4sc_type_traits<T>::to_int(value));
    }
    for (auto &pattern : patterns)
    {
      sequences_int.push_back(std::vector<int>());
      for (const T& value : pattern.shortest)
        sequences_int.back().push_back(fc4sc_type_traits<T>::to_int(value));
    }
    return sequences_int;
  }

  /* the sequences of get_sequences_to_int(), the values in full */
  std::vector<std::vector<std::string>> get_sequences_decimal() const override
  {
    std::vector<std::vector<std::string>> sequences_dec;
    for (auto &seq : sequences)
    {
      sequences_dec.push_back(std::vector<std::string>());
      for (const T& value : seq)
        sequences_dec.back().push_back(to_decimal(value));
    }
    for (auto &pattern : patterns)
    {
      sequences_dec.push_back(std::vector<std::string>());
      for (const T& value : pattern.shortest)
        sequences_dec.back().push_back(to_decimal(value));
    }
    return sequences_dec;
  }

  std::vector<xml_user_attr> get_user_attrs() const override
  {
    std::vector<xml_user_attr> attrs = bin_data_model<T>::get_user_attrs();
    if (!fc4sc_type_traits<T>::has_xml_display_attrs) return attrs;
    size_t idx = 0;
    for (auto &seq : sequences)
      fc4sc_type_traits<T>::append_seq_user_attrs(seq, idx++, attrs);
    for (auto &pattern : patterns)
      fc4sc_type_traits<T>::append_seq_user_attrs(pattern.shortest, idx++, attrs);
    return attrs;
  }

  /*! Returns the sequence or the transition with a hit count, for the messages */
  std::string sequence_text(size_t index) const
  {
    if (index >= sequences.size())
      return patterns[index - sequences.size()].text;
    std::string out;
    for (size_t i = 0; i < sequences[index].size(); ++i) {
      if (i > 0) out += " => ";
      out += fc4sc_type_traits<T>::to_string(sequences[index][i]);
    }
    return out;
  }

  /*! The values of the steps of the transitions with goto or nonconsecutive repetitions */
  std::vector<interval_t<T>> get_pattern_values() const
  {
    std::vector<interval_t<T>> values;
    for (auto &pattern : patterns)
    {
      auto step_values = pattern.step_values();
      values.insert(values.end(), step_values.begin(), step_values.end());
    }
    return values;
  }

  /*! Clears the matches in progress of the transitions with goto or nonconsecutive repetitions */
  void reset_patterns()
  {
    for (auto &pattern : patterns)
      pattern.reset();
  }

  /*!
   * \brief Matches a sampled value with the transitions with goto or
   * nonconsecutive repetitions, before sample() is called
   * \param value The sampled value
   * \param sample Number of the sample, which grows by one with each sample
   * \param exclusions The ignored transitions with goto or nonconsecutive
   * repetitions of the coverpoint, none for an ignore bin
   * \param window Length of the longest value sequence of the coverpoint
   */
  void step_patterns(const T& value, uint64_t sample,
                     const std::vector<const trans_pattern<T>*>& exclusions, size_t window)
  {
    for (auto &pattern : patterns)
      pattern.step(value, sample, exclusions, window);
  }

  struct TrieKeyComp {
    bool operator()(const std::pair<size_t, T>& a, const std::pair<size_t, T>& b) const {
      if (a.first != b.first) return a.first < b.first;
      return fc4sc_type_traits<T>::less(a.second, b.second);
    }
  };

  /*!
   * Trie of the sequences, read from their last value to their first:
   * the child of a node for a value, by the node and the value
   */
  std::map<std::pair<size_t, T>, size_t, TrieKeyComp> trie;

  /*! Index of the sequence which ends at a node of the trie, or -1 */
  std::vector<int> trie_sequence;

  /*! Builds the trie of the sequences, after they are all added */
  void build_index()
  {
    trie.clear();
    trie_sequence.assign(1, -1);
    for (size_t i = 0; i < sequences.size(); ++i)
    {
      size_t node = 0;
      for (auto it = sequences[i].rbegin(); it != sequences[i].rend(); ++it)
      {
        auto edge = trie.insert(std::make_pair(std::make_pair(node, *it), trie_sequence.size()));
        if (edge.second) trie_sequence.push_back(-1);
        node = edge.first->second;
      }
      // the first of equal sequences gets the hits
      if (trie_sequence[node] < 0) trie_sequence[node] = static_cast<int>(i);
    }
  }

  /*!
   * \brief Checks if the last sampled values end with one of the sequences
   * of this bin. Increments the hit count of the shortest such sequence.
   * \param history The last sampled values, the oldest first
   * \param max_length Length of the longest sequence which may be hit
   * \param excluded Lengths of the last values which are not to be hit, as
   * they are an ignored sequence, or nullptr
   * \param matched Returns the lengths of all the sequences which end with
   * this sample, if not nullptr
   * \returns Index of the sequence which was hit, or -1
   *
   * The history is read once from the newest value backwards, so the time
   * depends on the length of the longest sequence only.
   */
  int sample(const std::deque<T>& history, size_t max_length,
             const std::vector<size_t>* excluded = nullptr,
             std::vector<size_t>* matched = nullptr)
  {
    max_length = std::min(max_length, history.size());
    int hit = -1;
    size_t hit_length = 0;
    size_t node = 0;
    for (size_t length = 1; length <= max_length; ++length)
    {
      auto edge = trie.find(std::make_pair(node, history[history.size() - length]));
      if (edge == trie.end()) break;
      node = edge->second;
      const int seq = trie_sequence[node];
      if (seq < 0) continue;
      if (matched != nullptr) matched->push_back(length);
      if (hit < 0 && (excluded == nullptr ||
          std::find(excluded->begin(), excluded->end(), length) == excluded->end())) {
        hit = seq;
        hit_length = length;
        if (matched == nullptr && patterns.empty()) break;
      }
    }
    // the transitions with goto or nonconsecutive repetitions, matched by
    // step_patterns(): a shorter match is counted instead
    for (size_t i = 0; i < patterns.size(); ++i)
    {
      const size_t length = patterns[i].match(excluded, matched, max_length);
      if (length == 0) continue;
      if (hit < 0 || length < hit_length) {
        hit = static_cast<int>(sequences.size() + i);
        hit_length = length;
      }
    }
    if (hit >= 0) this->interval_hits[hit]++;
    return hit;
  }
};

/*!
 * \brief Defines a class for transition bins
 * \tparam T Type of values in this bin
 *
 *   A transition bin is hit when the values of consecutive samples of the
 * coverpoint match one of its transitions. The SystemVerilog
 * "bins b = (1 => 2 => 3), (5 => 6);" is written
 * transition_bin<int>("b", trans<int>(1, 2, 3), trans<int>(5, 6)).
 * The bin is hit at most once per sample: if several of its sequences end
 * with a sample, the shortest one is counted. A transition which has a
 * value of an ignore or illegal bin in it is not hit.
 *
 *   If a sample hits a value bin and transition bins of the same
 * coverpoint, a cross of the coverpoint counts each of them, as for bins
 * with overlapping values. In a dynamic covergroup, transition bins are
 * created with create_transition_bin() of the coverpoint factory.
 */
template <class T>
class transition_bin : public bin<T>
{
  static_assert(fc4sc_type_traits<T>::is_supported, "Type is not supported by fc4sc!");
  friend class coverpoint<T>;

protected:

  /*! Creates a bin for each sequence instead of one bin for all */
  bool array = false;

  transition_bin() = delete;

  transition_bin_data_model<T>* trans_data()
  {
    return static_cast<transition_bin_data_model<T>*>(this->bin_data);
  }

  void add_trans() {}

  template <typename... Args>
  void add_trans(const std::vector<trans<T>>& trs, Args... args)
  {
    for (const auto& tr : trs)
      add_trans(tr);
    add_trans(args...);
  }

  template <typename... Args>
  void add_trans(const trans<T>& tr, Args... args)
  {
    auto data = trans_data();
    if (tr.is_pattern()) {
      if (data->patterns.size() >= trans_max_sequences)
        throw std::invalid_argument("Transition bin \"" + this->bin_data->name + "\" has too many transitions");
      // the hit counts of the sequences come first
      data->patterns.push_back(tr.pattern());
      data->interval_hits.push_back(0);
      add_trans(args...);
      return;
    }
    uint64_t values = 0;
    for (auto &seq : data->sequences)
      values += seq.size();
    for (auto &seq : tr.sequences())
    {
      if (data->sequences.size() >= trans_max_sequences)
        throw std::invalid_argument("Transition bin \"" + this->bin_data->name + "\" has too many value sequences");
      values += seq.size();
      if (values > trans_max_values)
        throw std::invalid_argument("Transition bin \"" + this->bin_data->name + "\" has too many values");
      data->interval_hits.insert(data->interval_hits.begin() + data->sequences.size(), 0);
      data->sequences.push_back(seq);
    }
    add_trans(args...);
  }

  /* Registers a single transition bin inside a coverpoint */
  void add_single_to_cvp(coverpoint<T> &cvp)
  {
    switch (this->bin_data->bin_type)
    {
      case bin_t::illegal_:
        cvp.trans_illegal_bins.push_back(cvp.illegal_bins.size());
        cvp.illegal_bins.push_back(illegal_bin<T>(static_cast<bin<T>&>(*this)));
        cvp.cvp_data->illegal_bins_data.push_back(this->bin_data);
        break;
      case bin_t::ignore_:
        cvp.trans_ignore_bins.push_back(cvp.ignore_bins.size());
        cvp.ignore_bins.push_back(ignore_bin<T>(static_cast<bin<T>&>(*this)));
        cvp.cvp_data->ignore_bins_data.push_back(this->bin_data);
        break;
      default:
        cvp.trans_bins.push_back(cvp.bins.size());
        cvp.bins.push_back(*this);
        cvp.cvp_data->bins_data.push_back(this->bin_data);
        break;
    }
    trans_data()->build_index();
    trans_data()->reset_patterns();
    for (auto &seq : trans_data()->sequences)
      cvp.trans_depth = std::max<size_t>(cvp.trans_depth, seq.size());
    // the automatons do not need the history, but the transitions are
    // sampled when trans_depth is not 0
    if (!trans_data()->patterns.empty())
      cvp.trans_depth = std::max<size_t>(cvp.trans_depth, 1);
  }

public:

  /*!
   *  \brief Takes the bin name and its transitions
   *  \param bin_name Name of the bin
   *  \param args Transitions of the bin, see \link fc4sc::trans \endlink
   */
  template <typename... Args>
  explicit transition_bin(const std::string &bin_name, Args... args) : bin<T>(bin_name, std::vector<interval_t<T>>())
  {
    auto data = new transition_bin_data_model<T>;
    data->name = bin_name;
    data->bin_type = bin_t::default_;
    delete this->bin_data;
    this->bin_data = data;
    this->valid_data = data->valid;
    add_trans(args...);
    if (data->sequences.empty() && data->patterns.empty())
      throw std::invalid_argument("Transition bin \"" + bin_name + "\" needs at least one transition");
  }

  virtual ~transition_bin() = default;

  /*! A with clause does not apply to this bin, as in SystemVerilog */
  template <typename F>
  bin<T> with(F pred) = delete;

  /* Virtual function used to register this bin inside a coverpoint */
  virtual void add_to_cvp(coverpoint<T> &cvp) override
  {
    if(this->valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    if (!cvp.cvp_data->in_ensure_bins_) {
      if (this->bin_data->bin_type == bin_t::default_) {
        cvp.prepare_explicit_bin();
        cvp.record_transition_spec(*this);
      } else {
        cvp.invalidate_auto_bins();
      }
    }
    if (!array) {
      add_single_to_cvp(cvp);
      return;
    }
    // one bin for each sequence, and for each transition with goto or
    // nonconsecutive repetitions
    std::stringstream ss;
    auto& sequences = trans_data()->sequences;
    auto& patterns = trans_data()->patterns;
    for (size_t i = 0; i < sequences.size() + patterns.size(); ++i) {
      ss << this->bin_data->name << "[" << i << "]";
      transition_bin<T> single(ss.str());
      single.bin_data->bin_type = this->bin_data->bin_type;
      if (i < sequences.size())
        single.trans_data()->sequences.push_back(sequences[i]);
      else
        single.trans_data()->patterns.push_back(patterns[i - sequences.size()]);
      single.trans_data()->interval_hits.push_back(0);
      single.add_single_to_cvp(cvp);
      ss.str(std::string()); // clear the stringstream
    }
  }

private:

  /*! Creates a bin without transitions, to be filled by add_to_cvp */
  explicit transition_bin(const std::string &bin_name) : bin<T>(bin_name, std::vector<interval_t<T>>())
  {
    auto data = new transition_bin_data_model<T>;
    data->name = bin_name;
    data->bin_type = bin_t::default_;
    delete this->bin_data;
    this->bin_data = data;
    this->valid_data = data->valid;
  }
};

/*!
 * \brief Defines a class for arrays of transition bins, with a bin for each
 * value sequence of the transitions, as the SystemVerilog "bins b[] = (...);"
 * \tparam T Type of values in this bin
 */
template <class T>
class transition_bin_array final : public transition_bin<T>
{
public:
  template <typename... Args>
  explicit transition_bin_array(const std::string &bin_name, Args... args) :
    transition_bin<T>(bin_name, args...)
  {
    this->array = true;
  }

  virtual ~transition_bin_array() = default;
};

/*!
 * \brief Defines a class for illegal transition bins: sampling one of their
 * transitions throws, as for \link fc4sc::illegal_bin \endlink
 * \tparam T Type of values in this bin
 */
template <class T>
class illegal_transition_bin final : public transition_bin<T>
{
public:
  template <typename... Args>
  explicit illegal_transition_bin(const std::string &bin_name, Args... args) :
    transition_bin<T>(bin_name, args...)
  {
    this->bin_data->bin_type = bin_t::illegal_;
  }

  virtual ~illegal_transition_bin() = default;
};

/*!
 * \brief Defines a class for ignore transition bins: the value sequences of
 * their transitions are excluded from the other transition bins
 * \tparam T Type of values in this bin
 */
template <class T>
class ignore_transition_bin final : public transition_bin<T>
{
public:
  template <typename... Args>
  explicit ignore_transition_bin(const std::string &bin_name, Args... args) :
    transition_bin<T>(bin_name, args...)
  {
    this->bin_data->bin_type = bin_t::ignore_;
  }

  virtual ~ignore_transition_bin() = default;
};

/*!
 * \brief Defines a class for the data model of default bins
 * \tparam T Type of values in this bin
 *
 *   The intervals of a default bin are the values which are in no other
 * bin of its coverpoint. interval_hits holds their hit counts.
 */
template <class T>
class default_bin_data_model : public bin_data_model<T>
{
public:

  /*! Whether the bin has a bin for each value, as "bins b[] = default;" */
  bool array = false;

  /*!
   * Whether the bin is a default sequence bin, as "bins b = default sequence;",
   * with one interval of all the values, whose hit count is the number of
   * samples which end no transition of the transition bins
   */
  bool sequence = false;

  /*! Hit count of each value, for a bin array */
  std::map<T, uint64_t, typename fc4sc_type_traits<T>::map_less_comp> value_hits;

  /*! Writes a value in decimal, a char type as a number */
  static std::string to_decimal(T value)
  {
    return fc4sc::to_decimal(value);
  }

  std::vector<std::tuple<std::string, std::string, uint64_t>> get_unhit_array_range() const
  {
    std::vector<std::tuple<std::string, std::string, uint64_t>> ranges;
    if (array && value_hits.empty() && !this->intervals.empty()) {
      const std::string first = to_decimal(this->intervals[0].first);
      ranges.push_back(std::make_tuple(first, first, uint64_t(0)));
    }
    return ranges;
  }

  std::vector<std::tuple<std::string, std::string, uint64_t>> get_default_ranges() const
  {
    std::vector<std::tuple<std::string, std::string, uint64_t>> ranges;
    if (array) {
      for (auto &hit : value_hits)
        ranges.push_back(std::make_tuple(to_decimal(hit.first), to_decimal(hit.first), hit.second));
    }
    else {
      for (size_t i = 0; i < this->intervals.size(); ++i)
        ranges.push_back(std::make_tuple(to_decimal(this->intervals[i].first),
                                         to_decimal(this->intervals[i].second),
                                         this->interval_hits[i]));
    }
    return ranges;
  }

  bool is_value_array() const
  {
    return array;
  }

  /*! Adds hits to a value of a default bin array, the value written in decimal */
  bool add_value_hits(const std::string& value, uint64_t count)
  {
    if (!array || value.empty()) return false;
    T v{};
    if (!fc4sc_type_traits<T>::from_ucis_integer(value, v) || to_decimal(v) != value)
      return false;
    for (size_t i = 0; i < this->intervals.size(); ++i)
    {
      if (!fc4sc_type_traits<T>::in_interval(v, this->intervals[i].first, this->intervals[i].second)) continue;
      uint64_t& hits = this->interval_hits[i];
      uint64_t& value_hits_v = value_hits[v];
      const uint64_t max = std::numeric_limits<uint64_t>::max();
      hits = (hits > max - count) ? max : hits + count;
      value_hits_v = (value_hits_v > max - count) ? max : value_hits_v + count;
      return true;
    }
    return false;
  }
};

template <class T>
class default_bin : public bin<T>
{
  static_assert(fc4sc_type_traits<T>::is_supported, "Type is not supported by fc4sc!");
  friend class coverpoint<T>;

protected:

  default_bin() = delete;

  default_bin_data_model<T>* default_data()
  {
    return static_cast<default_bin_data_model<T>*>(this->bin_data);
  }

  /*!
   * \brief Sets the values of this bin
   * \param values The values which are in no other bin, as sorted and
   * disjoint intervals
   */
  void set_values(const std::vector<interval_t<T>>& values)
  {
    if (default_data()->sequence) return;
    this->bin_data->intervals = values;
    this->bin_data->interval_hits.assign(values.size(), 0);
    default_data()->value_hits.clear();
  }

  /*!
   * \brief Samples a value, which hits the bin if it is in no other bin
   * \param val Current sampled value
   */
  void sample_default(const T &val)
  {
    if (default_data()->sequence) return;
    auto& intervals = this->bin_data->intervals;
    auto it = std::upper_bound(intervals.begin(), intervals.end(), val,
      [](const T& v, const interval_t<T>& intv) { return fc4sc_type_traits<T>::less(v, intv.first); });
    if (it == intervals.begin()) return;
    --it;
    if (fc4sc_type_traits<T>::less(it->second, val)) return;
    this->bin_data->interval_hits[it - intervals.begin()]++;
    if (default_data()->array)
      default_data()->value_hits[val]++;
  }

public:

  /*!
   *  \brief Takes the bin name
   *  \param bin_name Name of the bin
   */
  explicit default_bin(const std::string &bin_name) : bin<T>(bin_name, std::vector<interval_t<T>>())
  {
    auto data = new default_bin_data_model<T>;
    data->name = bin_name;
    data->bin_type = bin_t::default_bin_;
    delete this->bin_data;
    this->bin_data = data;
    this->valid_data = data->valid;
  }

  virtual ~default_bin() = default;

  /*! A with clause does not apply to this bin, as in SystemVerilog */
  template <typename F>
  bin<T> with(F pred) = delete;

  /* Virtual function used to register this bin inside a coverpoint */
  virtual void add_to_cvp(coverpoint<T> &cvp) override
  {
    if(this->valid_data.use_count() == 0) {
      std::cerr << "Error: coverage data has been deleted\n";
      throw std::runtime_error("Error: coverage data has been deleted");
    }
    if (!cvp.cvp_data->in_ensure_bins_)
      cvp.prepare_explicit_bin();
    cvp.default_bins.push_back(*this);
    cvp.cvp_data->default_bins_data.push_back(this->bin_data);
    cvp.update_default_bins();
  }
};

/*!
 * \brief Defines a class for default bin arrays, with a bin for each value
 * which is in no other bin, as the SystemVerilog "bins others[] = default;"
 * \tparam T Type of values in this bin
 *
 *   The hit count of each value is in the value_hits of the bin data, and
 * the UCIS XML file has a bin for each value hit, named as others[5] for
 * the value 5.
 */
template <class T>
class default_bin_array final : public default_bin<T>
{
public:
  explicit default_bin_array(const std::string &bin_name) : default_bin<T>(bin_name)
  {
    this->default_data()->array = true;
  }

  virtual ~default_bin_array() = default;
};

/*!
 * \brief Defines a class for default sequence bins
 * \tparam T Type of values in this bin
 *
 *   The SystemVerilog "bins others = default sequence;" is written
 * default_sequence_bin<int>("others"). The bin is hit by each sample which
 * ends no transition of the transition bins, ignore transition bins and
 * illegal transition bins of its coverpoint, and by each sample of a
 * coverpoint without transition bins. A sample of a value of an ignore or
 * illegal bin does not hit it. As a default bin, it is not counted in the
 * coverage of its coverpoint, a cross of the coverpoint does not see it,
 * and the UCIS XML file has it as an ignore bin, with one range of all the
 * values of the coverpoint type.
 */
template <class T>
class default_sequence_bin final : public default_bin<T>
{
public:
  explicit default_sequence_bin(const std::string &bin_name) : default_bin<T>(bin_name)
  {
    this->default_data()->sequence = true;
    T lo{}, hi{};
    fc4sc_type_traits<T>::auto_bin_bounds(lo, hi);
    this->bin_data->intervals.assign(1, interval(lo, hi));
    this->bin_data->interval_hits.assign(1, 0);
  }

  virtual ~default_sequence_bin() = default;
};

/*
 * Bin wrapper class used when constructing coverpoint via the COVERPOINT macro.
 * Under the hood, the macro instantiates a coverpoint using std::initializer_list
 * as argument. Because the std::initializer_list is limited to one type only,
 * we cannot directly pass any type of bin we want to the coverpoint. In order to
 * do that, we use this class which offers implicit cast from any type of bin and
 * stores it internally as a dynamically allocated object.
 */
template <class T>
class bin_wrapper final {
private:
  friend class coverpoint<T>;

  std::unique_ptr<bin<T>> bin_h;
  bin<T> *get_bin() const { return bin_h.get(); }

public:
  bin_wrapper(bin_wrapper && r) { bin_h = std::move(r.bin_h); }
  bin_wrapper() = delete;
  bin_wrapper(bin_wrapper &) = delete;
  bin_wrapper& operator=(bin_wrapper &) = delete;
  bin_wrapper& operator=(bin_wrapper &&) = delete;
public:
  ~bin_wrapper() = default;
  // Implicit cast to other bin types.
  bin_wrapper(bin<T>        && r) noexcept : bin_h(new bin<T>        (std::move(r))) {}
  bin_wrapper(bin_array<T>  && r) noexcept : bin_h(new bin_array<T>  (std::move(r))) {}
  bin_wrapper(illegal_bin<T>&& r) noexcept : bin_h(new illegal_bin<T>(std::move(r))) {}
  bin_wrapper(ignore_bin<T> && r) noexcept : bin_h(new ignore_bin<T> (std::move(r))) {}
  bin_wrapper(transition_bin<T> && r) noexcept : bin_h(new transition_bin<T>(std::move(r))) {}
  bin_wrapper(default_bin<T> && r) noexcept : bin_h(new default_bin<T>(std::move(r))) {}
};

} // namespace fc4sc

#endif /* FC4SC_BIN_HPP */
