//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef _LIBCPP___ALGORITHM_INDIRECT_SORT_H
#define _LIBCPP___ALGORITHM_INDIRECT_SORT_H

#include <__algorithm/iterator_operations.h>
#include <__config>
#include <__cstddef/size_t.h>
#include <__iterator/iterator_traits.h>
#include <__memory/addressof.h>
#include <__type_traits/is_trivially_destructible.h>
#include <__utility/move.h>

#if !defined(_LIBCPP_HAS_NO_PRAGMA_SYSTEM_HEADER)
#  pragma GCC system_header
#endif

_LIBCPP_PUSH_MACROS
#include <__undef_macros>

_LIBCPP_BEGIN_NAMESPACE_STD

// Vimbrowser: stable_sort() generates several kilobytes of code for every pair
// of element type and comparator, which includes every flat_map and flat_set.
// This stable sort only compares through a function pointer, and orders indices
// instead of elements. The algorithm then exists once, in algorithm.cpp, and
// every element gets moved directly to its final place.

// Whether stable_sort() sorts these elements through their indices. That isn't
// slower when moving an element takes some work, like for strings and structs
// that have them. Numbers, plain structs and all kinds of pointers get their
// own code.
template <class _Tp>
inline const bool __use_indirect_sort = !is_trivially_destructible<_Tp>::value && sizeof(_Tp) > sizeof(void*);

// Whether the element at the first index goes before the one at the second.
using __indirect_less _LIBCPP_NODEBUG = bool (*)(void* __range, size_t, size_t);
// Moves the element at __order[i] to i, for each i below __size. Overwrites
// __order.
using __indirect_permute _LIBCPP_NODEBUG = void (*)(void* __range, size_t* __order, size_t __size);

_LIBCPP_EXPORTED_FROM_ABI void
__sort_indices(void* __range, size_t __size, __indirect_less __less, __indirect_permute __permute);

template <class _RandomAccessIterator>
struct __indirect_range {
  _RandomAccessIterator __first_;
  void* __comp_;

  _LIBCPP_HIDE_FROM_ABI _RandomAccessIterator __at(size_t __index) const {
    return __first_ + static_cast<typename iterator_traits<_RandomAccessIterator>::difference_type>(__index);
  }
};

template <class _Compare, class _RandomAccessIterator>
_LIBCPP_HIDE_FROM_ABI bool __indirect_compare(void* __ptr, size_t __lhs, size_t __rhs) {
  auto& __range = *static_cast<__indirect_range<_RandomAccessIterator>*>(__ptr);
  return (*static_cast<_Compare*>(__range.__comp_))(*__range.__at(__lhs), *__range.__at(__rhs));
}

template <class _AlgPolicy, class _RandomAccessIterator>
_LIBCPP_HIDE_FROM_ABI void __indirect_move(void* __ptr, size_t* __order, size_t __size) {
  using _Ops    = _IterOps<_AlgPolicy>;
  auto& __range = *static_cast<__indirect_range<_RandomAccessIterator>*>(__ptr);
  for (size_t __start = 0; __start != __size; ++__start) {
    size_t __next = __order[__start];
    if (__next == __start)
      continue;
    // Follow the cycle of elements that take each other's places.
    typename iterator_traits<_RandomAccessIterator>::value_type __first(_Ops::__iter_move(__range.__at(__start)));
    size_t __hole = __start;
    do {
      *__range.__at(__hole) = _Ops::__iter_move(__range.__at(__next));
      __order[__hole]       = __hole;
      __hole                = __next;
      __next                = __order[__hole];
    } while (__next != __start);
    *__range.__at(__hole) = std::move(__first);
    __order[__hole]       = __hole;
  }
}

template <class _AlgPolicy, class _RandomAccessIterator, class _Compare>
_LIBCPP_HIDE_FROM_ABI void
__indirect_sort(_RandomAccessIterator __first, _RandomAccessIterator __last, _Compare& __comp) {
  __indirect_range<_RandomAccessIterator> __range = {
      __first, const_cast<void*>(static_cast<const volatile void*>(std::addressof(__comp)))};
  std::__sort_indices(
      std::addressof(__range),
      static_cast<size_t>(__last - __first),
      &std::__indirect_compare<_Compare, _RandomAccessIterator>,
      &std::__indirect_move<_AlgPolicy, _RandomAccessIterator>);
}

_LIBCPP_END_NAMESPACE_STD

_LIBCPP_POP_MACROS

#endif // _LIBCPP___ALGORITHM_INDIRECT_SORT_H
