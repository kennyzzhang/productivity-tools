#pragma once

#pragma GCC visibility push(default)

#include <atomic>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <typeinfo>

using size_t = std::size_t;

#include "shadowmem.h"

template <typename T, size_t N>
class fillable_array {
  union allow_uninitialized_t {
    allow_uninitialized_t () : allow_uninitialized() {}
    ~allow_uninitialized_t () {}
    struct {} allow_uninitialized;
    T data[N];
  } arr;
  static_assert(sizeof(arr.data) == sizeof(T[N]));
  static_assert(alignof(arr.data) == alignof(T[N]));

public:
  template <typename... Args>
  fillable_array(Args... args) {
    for (auto it = std::begin(arr.data); it != std::end(arr.data); it++) {
      new (it) T (args...);
    }
  }

  ~fillable_array() {
    for (auto it = std::begin(arr.data); it != std::end(arr.data); it++) {
      it->~T();
    }
  }

  operator T*() {
    return arr.data;
  }
};

template <typename Value>
class lazy_alloc_ptr {
  std::atomic<Value*> ptr{nullptr};

public:
  ~lazy_alloc_ptr() {
    Value* p = ptr.load(std::memory_order_relaxed);
    if (p != nullptr) delete p;
  }

  template <typename... Args>
  Value& get_or_construct(Args... args) {
    Value* p = ptr.load(std::memory_order_acquire);
    if (__builtin_expect(p != nullptr, true)) return *p;

    Value* new_val = new Value(args...);
    if (ptr.compare_exchange_strong(p, new_val, std::memory_order_release, std::memory_order_acquire)) {
      return *new_val;
    } else {
      delete new_val;
      return *p;
    }
  }
};

template <typename Value, int... Widths>
class page_table;

template <typename Value, int Width>
class page_table<Value, Width> {
  fillable_array<Value, 1 << Width> table;

public:
  template <typename... Args>
  page_table(Args... args) : table(args...) {}

  template <typename... Args>
  __attribute__((always_inline))
  Value& get_or_construct(uintptr_t idx, Args... args) {
    return table[idx];
  }

  template <typename Fn, typename... Args>
  __attribute__((always_inline))
  void for_each(uintptr_t& idx, uintptr_t endidx, uintptr_t granularity, Fn&& fn, Args... args) {
    uintptr_t tableidx = idx & ((1 << Width) - 1);
    do {
      fn(idx * granularity, table[tableidx]);
      idx++;
      tableidx = idx & ((1 << Width) - 1);
    } while (tableidx && idx < endidx);
  }

};

template <typename Value, int Width, int... NextWidths>
class page_table<Value, Width, NextWidths...> {
  lazy_alloc_ptr<page_table<Value, NextWidths...>> table[1 << Width] = {};

public:
  template <typename... Args>
  page_table(Args... args) {}

  template <typename... Args>
  __attribute__((always_inline))
  Value& get_or_construct(uintptr_t idx, Args... args) {
    constexpr int nextlevels = (NextWidths + ...);
    uintptr_t tableidx = idx >> nextlevels;
    assert(tableidx >> Width == 0 && "Table index out of bounds") ;

    uintptr_t nextidx = idx & (((uintptr_t)1 << nextlevels) - 1);
    return table[tableidx].get_or_construct(args...)
      .get_or_construct(nextidx, args...);
  }

  template <typename Fn, typename... Args>
  __attribute__((always_inline))
  void for_each(uintptr_t& idx, uintptr_t endidx, uintptr_t granularity, Fn&& fn, Args... args) {
    constexpr int nextlevels = (NextWidths + ...);

    uintptr_t tableidx = (idx >> nextlevels) & ((1 << Width) - 1);
    do {
      table[tableidx].get_or_construct(args...).for_each(idx, endidx, granularity, std::forward<Fn>(fn), args...);
      tableidx = (idx >> nextlevels) & ((1 << Width) - 1);
    } while (tableidx && idx < endidx);
  }
};

template <int...> struct IndexWidths {};

template <typename Value, size_t Granularity, typename IndexWidthsPack, typename ConstructorArgsPack = std::tuple<>> class shadowmem_pagetable;

template <typename Value, size_t Granularity, int... Widths, typename... Args>
class shadowmem_pagetable<Value, Granularity, IndexWidths<Widths...>, std::tuple<Args...>> : shadowmem<shadowmem_pagetable<Value, Granularity, IndexWidths<Widths...>, std::tuple<Args...>>> {
  using base = shadowmem<shadowmem_pagetable<Value, Granularity, IndexWidths<Widths...>, std::tuple<Args...>>>;
  std::tuple<Args...> args;
  page_table<Value, Widths...> pt;

public:
  static constexpr uintptr_t vmem_shadow_granularity = Granularity;

  shadowmem_pagetable(Args... args) : args(args...), pt(args...) {
    int total_width = (Widths + ...);
    if (vmem_shadow_granularity << total_width < (uintptr_t)1 << 48) {
      std::clog << "Warning: total page table width (0";
      ((std::clog << " + " << Widths) , ...);
      std::clog << " = " << total_width
        << ") with granularity " << vmem_shadow_granularity
        << "is less than assumed 48-bit pointer width." << std::endl;
    }
  }

  inline Value& addr_to_shadow(uintptr_t addr) const {
    assert(false && "There's a reason why for_each exists. So we can abstract away the looping over addresses. Cilkprace as written now can not use shadowmem_pagetable.");
    return std::apply(&decltype(pt)::template get_or_construct<Args...>,
        std::tuple_cat(std::forward_as_tuple(*const_cast<std::remove_const_t<decltype(pt)>*>(&pt), addr), args));
  }

  template <typename Fn>
  __attribute__((always_inline))
  void for_each(uintptr_t beg, uintptr_t end, Fn&& fn) {
    uintptr_t beg_idx = base::floordivgrain(beg);
    uintptr_t end_idx = base::ceildivgrain(end);

    std::apply(&decltype(pt)::template for_each<Fn, Args...>,
        std::tuple_cat(std::forward_as_tuple(pt, beg_idx, end_idx, Granularity, std::forward<Fn>(fn)), args));
  }
};

#pragma GCC visibility pop
