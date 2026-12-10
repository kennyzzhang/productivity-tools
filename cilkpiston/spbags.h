#ifndef SPBAGS_H
#define SPBAGS_H

#include <iostream>
#include <cassert>
#include <cstdint>
#include <vector>

class spbags_t {
public:
  using val_t = int32_t;
  class bag_t {
    friend class spbags_t;
    public:
    using rank_t = uint32_t;
    using refcnt_t = uint32_t;

    class ref_t {
      friend class spbags_t;
      friend class bag_t;
      bag_t* ptr;

      ref_t() : ref_t(nullptr) {}

      public:
      ref_t(bag_t* ptr) : ptr(ptr) {
//        if (ptr == nullptr) std::cout << "Ref " << this << " is constructed as null" << std::endl;
        if (ptr == nullptr) return;
        ptr->refcnt++;
//        std::cout << "Ref " << this << ": Inc refcnt " << ptr << " to " << ptr->refcnt << std::endl;
      }

      ref_t(const ref_t& other) : ref_t(other.ptr) {
//        std::cout << "Ref " << this << ": copied from " << &other << std::endl;
      }

      ref_t(ref_t&& other) : ptr(other.ptr) {
//        std::cout << "Ref " << this << ": moved from " << &other << std::endl;
        other.ptr = nullptr;
      }

      __attribute__((always_inline))
      ~ref_t() {
//        if (ptr == nullptr) std::cout << "Ref " << this << " is null, destroying" << std::endl;
        if (ptr == nullptr) return;
//        std::cout << "Ref " << this << ": Dec refcnt " << ptr << " from " << ptr->refcnt << std::endl;
        if (--ptr->refcnt == 0) {
          delete ptr;
        }
      }

      ref_t& operator=(const ref_t& other) {
//        std::cout << "Ref " << this << ": copy assigned from " << &other << std::endl;
        ref_t other_copy(other);
        std::swap(ptr, other_copy.ptr);
        return *this;
      }

      ref_t& operator=(ref_t&& other) {
//        std::cout << "Ref " << this << ": move assigned from " << &other << std::endl;
        ref_t nonsense;
        std::swap(ptr, nonsense.ptr);
        std::swap(ptr, other.ptr);
        return *this;
      }
    };
private:

    union parent_t {
      ref_t other;
      bag_t* check_selfref;
      parent_t() {
        new (&other) ref_t();
      }
      ~parent_t() {}
    } parent;
    val_t depth;
    rank_t rank;
    refcnt_t refcnt;

    bag_t() : parent(), depth(0), rank(0), refcnt(0) {
      new (&parent.check_selfref) bag_t*(this);
//      std::cout << "constructing bag " << this << std::endl;
    }

    bag_t(const bag_t& other) = delete;
    bag_t(bag_t&& other) = delete;

    ~bag_t() {
//      std::cout << "destructing bag " << this << std::endl;
      if (parent.check_selfref != this) {
        parent.other.~ref_t();
      }
    }

    bag_t& find() {
      if (parent.check_selfref == this) return *this;
      // TODO: don't path split if this pointer change doesn't actually do anything
      ref_t next_ref(parent.other.ptr->parent.other.ptr);
      parent.other.~ref_t();
      new (&parent.other) ref_t(std::move(next_ref));
      return parent.other.ptr->find();
    }

    void union_into(bag_t& other) {
      bag_t* this_ref = &find();
      bag_t* other_ref = &other.find();
      assert(this_ref != other_ref);
      assert(this_ref->parent.check_selfref == this_ref);
      assert(other_ref->parent.check_selfref == other_ref);

      val_t other_depth = other_ref->depth;

      auto [root_ref, child_ref] = std::make_tuple(this_ref, other_ref);
      if (root_ref->rank < child_ref->rank) {
        std::swap(root_ref, child_ref);
      }
      new (&child_ref->parent.other) ref_t(root_ref);
      if (root_ref->rank == child_ref->rank) {
        root_ref->rank++;
      }
      root_ref->depth = other_depth;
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
    stack.back().ptr->depth = ++endval;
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
    return beg.ptr->find().depth;
  }

  void erase(iterator it) {
    // TODO: garbage collection
  }
};

#endif // SPBAGS_H
