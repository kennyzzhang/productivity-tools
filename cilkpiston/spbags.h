#ifndef SPBAGS_H
#define SPBAGS_H

#include <iostream>
#include <cassert>
#include <cstdint>
#include <vector>

#define NO_REFCNT

class spbags_t {
public:
  using val_t = int32_t;
  class bag_t {
    friend class spbags_t;
    public:
    using rank_t = uint32_t;
    using refcnt_t = uint32_t;

    class ref_t {
      public:
      friend class spbags_t;
      friend class bag_t;
      bag_t* ptr;

      ref_t() : ref_t(nullptr) {}

      public:
      ref_t(bag_t* ptr) : ptr(ptr) {
#ifndef NO_REFCNT
//        if (ptr == nullptr) std::cout << "Ref " << this << " is constructed as null" << std::endl;
        if (ptr == nullptr) return;
        ptr->refcnt++;
//        std::cout << "Ref " << this << ": Inc refcnt " << ptr << " to " << ptr->refcnt << std::endl;
#endif
      }

      ref_t(const ref_t& other) : ref_t(other.ptr) {
//        std::cout << "Ref " << this << ": copied from " << &other << std::endl;
      }

      ref_t(ref_t&& other) : ptr(other.ptr) {
#ifndef NO_REFCNT
//        std::cout << "Ref " << this << ": moved from " << &other << std::endl;
        other.ptr = nullptr;
#endif
      }

      __attribute__((always_inline))
      ~ref_t() {
#ifndef NO_REFCNT
//        if (ptr == nullptr) std::cout << "Ref " << this << " is null, destroying" << std::endl;
        if (ptr == nullptr) return;
//        std::cout << "Ref " << this << ": Dec refcnt " << ptr << " from " << ptr->refcnt << std::endl;
        if (--ptr->refcnt == 0) {
          delete ptr;
        }
#endif
      }

      ref_t& operator=(const ref_t& other) {
#ifndef NO_REFCNT
//        std::cout << "Ref " << this << ": copy assigned from " << &other << std::endl;
        ref_t other_copy(other);
        std::swap(ptr, other_copy.ptr);
#endif
        return *this;
      }

      ref_t& operator=(ref_t&& other) {
#ifndef NO_REFCNT
//        std::cout << "Ref " << this << ": move assigned from " << &other << std::endl;
        ref_t nonsense;
        std::swap(ptr, nonsense.ptr);
        std::swap(ptr, other.ptr);
#endif
        return *this;
      }
    };
//private:

    union parent_t {
      struct {
        uintptr_t parent_raw : 63;
        unsigned root : 1;
      } is;
      ref_t other;
      struct {
        val_t depth : 32;
        rank_t rank : 32;
      } root_info;
      parent_t() {
        new (&other) ref_t();
      }
      ~parent_t() {}
    } parent;
#ifndef NO_REFCNT
    refcnt_t refcnt = 0;
#endif

    bag_t() : parent() {
      parent.root_info.depth = 0;
      parent.root_info.rank = 1 << 31;
//      std::cout << "constructing bag " << this << std::endl;
    }

    bag_t(const bag_t& other) = delete;
    bag_t(bag_t&& other) = delete;

    ~bag_t() {
//      std::cout << "destructing bag " << this << std::endl;
      if (!parent.is.root) {
        parent.other.~ref_t();
      }
    }

    bag_t& find() {
      if (parent.is.root) return *this;
      // TODO: don't path split if this pointer change doesn't actually do anything
      if (parent.other.ptr->parent.is.root) return *parent.other.ptr;
      ref_t next_ref(parent.other.ptr->parent.other.ptr);
      parent.other.~ref_t();
      new (&parent.other) ref_t(std::move(next_ref));
      return parent.other.ptr->find();
    }

    void union_into(bag_t& other) {
      bag_t* this_ref = &find();
      bag_t* other_ref = &other.find();
      assert(this_ref != other_ref);
      assert(this_ref->parent.is.root);
      assert(other_ref->parent.is.root);

      val_t other_depth = other_ref->parent.root_info.depth;

      auto [root_ref, child_ref] = std::make_tuple(this_ref, other_ref);
      if (root_ref->parent.root_info.rank < child_ref->parent.root_info.rank) {
        std::swap(root_ref, child_ref);
      }
      if (root_ref->parent.root_info.rank == child_ref->parent.root_info.rank) {
        root_ref->parent.root_info.rank++;
      }
      root_ref->parent.root_info.depth = other_depth;
      new (&child_ref->parent.other) ref_t(root_ref);
    }
  };
public:
  using iterator = bag_t::ref_t;

  std::vector<bag_t::ref_t> stack;
  val_t endval;

//private:
  //private member functions

public:
  spbags_t() : stack(), endval(0) {
    stack.emplace_back(new bag_t());
  }

  val_t get_endval() {
    return endval;
  }

  void advance() {
    stack.emplace_back(new bag_t());
    stack.back().ptr->parent.root_info.depth = ++endval;
  }

  void retreat() {
    bag_t::ref_t old = std::move(stack.back());
    stack.pop_back();
    old.ptr->union_into(*stack.back().ptr);
    --endval;
  }

  iterator end() {
    return stack.back();
  }

  val_t lca(iterator beg) const {
    return beg.ptr->find().parent.root_info.depth;
  }

  void erase(iterator it) {
    // TODO: garbage collection
  }
};

#endif // SPBAGS_H
