#ifndef SPARSE_TABLE_H
#define SPARSE_TABLE_H

#include <cstdint>
#include <array>
#include <limits>
#include <list>
#include <ostream>
#include <vector>

class sparse_table_t {
public:
  using idx_t = uint64_t;
  using val_t = int32_t;
private:

  static constexpr val_t INFTY = std::numeric_limits<val_t>::max();

  struct leftblock_t {
    idx_t blockidx;
    val_t blockmin;
    unsigned refcnt; // TODO: implement garbage collection

//    leftblock_t() : blockidx(0), smqbitarray(0), endval(0),
//      blockmin(INFTY), refcnt(0) {}
  };

public:
  using iterator = std::list<leftblock_t>::iterator;

private:
  std::list<leftblock_t> leftblocks;
  idx_t lastblockidx;
  std::vector<std::list<leftblock_t>::iterator> to_update;
  std::array<val_t, 64> rightblockmins;
  val_t endval;

  val_t rightblockmin_from_diff(idx_t blockidx_diff) const {
    blockidx_diff++;
    int idx = 63 - __builtin_clzll(blockidx_diff);
    return rightblockmins[idx];
  }

  void extend_leftblocks() {
    // TODO: inherit this value of lastblock from advance/retreat?
    leftblocks.push_back((struct leftblock_t){
      .blockidx = lastblockidx,
      .blockmin = endval,
      .refcnt = 0,
      });

    if ((lastblockidx & lastblockidx + 1) == 0) {
      to_update.push_back(leftblocks.begin());
    }

    val_t prevrightblockmin = rightblockmins[0] = endval;
    for (size_t i = 0; i < to_update.size(); i++) {
      // TODO: if handling garbage collection, do more complex update
      prevrightblockmin = to_update[i]->blockmin = rightblockmins[i + 1] =
        std::min(prevrightblockmin, to_update[i]->blockmin);
      to_update[i]++;
    }
  }

public:
  sparse_table_t() : leftblocks({{
      .blockidx = 0,
      .blockmin = 0,
      .refcnt = 0,
      }}),
    lastblockidx(0),
    to_update(),
    endval(0) {
    std::fill(rightblockmins.begin(), rightblockmins.end(), INFTY);
  }

  val_t get_endval() {
    return endval;
  }

  void advance() {
    lastblockidx++;
    endval++;
    extend_leftblocks();
  }

  void retreat() {
    lastblockidx++;
    endval--;
    extend_leftblocks();
  }

  iterator end() {
    return std::prev(leftblocks.end());
  }


  val_t lca(iterator beg) const;

  void erase(iterator it) {
    //TODO: garbage collection
  }

  friend std::ostream& operator<<(std::ostream& os, const sparse_table_t& x);
  friend std::ostream& operator<<(std::ostream& os, const sparse_table_t::leftblock_t& x);
};

inline sparse_table_t::val_t sparse_table_t::lca(iterator beg) const {
  const leftblock_t& leftblock = *beg;

  val_t ret = INFTY;

  ret = std::min(ret, leftblock.blockmin);

  idx_t blockidx_diff = lastblockidx - leftblock.blockidx;

  ret = std::min(ret, rightblockmin_from_diff(blockidx_diff));

  return ret;
}

inline std::ostream& operator<<(std::ostream& os, const sparse_table_t::leftblock_t& x) {
  os << x.blockidx << ":" << x.blockmin;
  return os;
}

inline std::ostream& operator<<(std::ostream& os, const sparse_table_t& x) {
  for (auto& leftblock : x.leftblocks) {
    os << leftblock << std::endl;
  }
  os << std::endl;
  for (auto val : x.rightblockmins) {
    os << val << ", ";
  }
  os << std::endl;
  return os;
}

#endif // SPARSE_TABLE_H
