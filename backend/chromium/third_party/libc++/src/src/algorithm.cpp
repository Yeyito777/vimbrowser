//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include <__algorithm/indirect_sort.h>
#include <algorithm>
#include <bit>
#include <memory>
#include <utility>

_LIBCPP_BEGIN_NAMESPACE_STD

template <class Comp, class RandomAccessIterator>
void __sort(RandomAccessIterator first, RandomAccessIterator last, Comp comp) {
  if (first == last) // log(0) is undefined, so don't try computing the depth
    return;

  auto depth_limit = 2 * std::__bit_log2(static_cast<size_t>(last - first));

  // Only use bitset partitioning for arithmetic types.  We should also check
  // that the default comparator is in use so that we are sure that there are no
  // branches in the comparator.
  std::__introsort<_ClassicAlgPolicy,
                   ranges::less,
                   RandomAccessIterator,
                   __use_branchless_sort<ranges::less, RandomAccessIterator>>(first, last, ranges::less{}, depth_limit);
}

// clang-format off
template void __sort<__less<char>&, char*>(char*, char*, __less<char>&);
#if _LIBCPP_HAS_WIDE_CHARACTERS
template void __sort<__less<wchar_t>&, wchar_t*>(wchar_t*, wchar_t*, __less<wchar_t>&);
#endif
template void __sort<__less<signed char>&, signed char*>(signed char*, signed char*, __less<signed char>&);
template void __sort<__less<unsigned char>&, unsigned char*>(unsigned char*, unsigned char*, __less<unsigned char>&);
template void __sort<__less<short>&, short*>(short*, short*, __less<short>&);
template void __sort<__less<unsigned short>&, unsigned short*>(unsigned short*, unsigned short*, __less<unsigned short>&);
template void __sort<__less<int>&, int*>(int*, int*, __less<int>&);
template void __sort<__less<unsigned>&, unsigned*>(unsigned*, unsigned*, __less<unsigned>&);
template void __sort<__less<long>&, long*>(long*, long*, __less<long>&);
template void __sort<__less<unsigned long>&, unsigned long*>(unsigned long*, unsigned long*, __less<unsigned long>&);
template void __sort<__less<long long>&, long long*>(long long*, long long*, __less<long long>&);
template void __sort<__less<unsigned long long>&, unsigned long long*>(unsigned long long*, unsigned long long*, __less<unsigned long long>&);
template void __sort<__less<float>&, float*>(float*, float*, __less<float>&);
template void __sort<__less<double>&, double*>(double*, double*, __less<double>&);
template void __sort<__less<long double>&, long double*>(long double*, long double*, __less<long double>&);
// clang-format on

void __sort_indices(void* range, size_t size, __indirect_less less, __indirect_permute permute) {
  // Many ranges are sorted already.
  size_t sorted = 1;
  while (sorted < size && !less(range, sorted, sorted - 1))
    ++sorted;
  if (sorted >= size)
    return;

  constexpr size_t local_size = 64;
  [[clang::uninitialized]] size_t local[local_size * 2];
  unique_ptr<size_t[]> allocated;
  size_t* order = local;
  if (size > local_size) {
    allocated.reset(new size_t[size * 2]);
    order = allocated.get();
  }
  size_t* other = order + size;

  // Insertion sort of short runs.
  constexpr size_t run = 8;
  for (size_t i = 0; i != size; ++i) {
    size_t hole = i;
    if (i >= sorted) {
      const size_t start = i - i % run;
      while (hole != start && less(range, i, order[hole - 1])) {
        order[hole] = order[hole - 1];
        --hole;
      }
    }
    order[hole] = i;
  }

  // Merge neighbors until there is one run left.
  for (size_t width = run; width < size; width *= 2) {
    for (size_t begin = 0; begin < size; begin += width * 2) {
      const size_t middle = std::min(begin + width, size);
      const size_t end    = std::min(middle + width, size);
      size_t left         = begin;
      size_t right        = middle;
      size_t out          = begin;
      if (middle != end && less(range, order[middle], order[middle - 1])) {
        while (left != middle && right != end)
          other[out++] = less(range, order[right], order[left]) ? order[right++] : order[left++];
      }
      out = std::copy(order + left, order + middle, other + out) - other;
      std::copy(order + right, order + end, other + out);
    }
    std::swap(order, other);
  }
  permute(range, order, size);
}

_LIBCPP_END_NAMESPACE_STD
