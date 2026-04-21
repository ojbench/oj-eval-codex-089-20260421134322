// Buddy Allocator implemented via a binary buddy tree without STL

namespace sjtu {

class BuddyAllocator {
public:
  BuddyAllocator(int ram_size, int min_block_size)
      : ram_size_(ram_size), min_bsize_(min_block_size) {
    // Convert to unit count (units of min_block_size)
    units_ = (min_block_size == 0) ? 0 : (ram_size_ / min_bsize_);
    // Tree size ~ 4 * units is safe
    tree_size_ = units_ > 0 ? (units_ << 2) : 0;
    status_ = (char *)operator new[](tree_size_);
    max_free_ = (int *)operator new[](tree_size_ * sizeof(int));
    // Initialize all nodes to 0; set root as FREE with max_free equal to units
    for (int i = 0; i < tree_size_; ++i) {
      status_[i] = 0; // 0 = unspecified/empty
      max_free_[i] = 0;
    }
    if (tree_size_ > 0) {
      status_[1] = STATUS_FREE;
      max_free_[1] = units_;
    }
  }

  ~BuddyAllocator() {
    if (status_)
      operator delete[](status_);
    if (max_free_)
      operator delete[](max_free_);
  }

  int malloc(int size) {
    if (!valid_size(size) || units_ == 0)
      return -1;
    int need = size / min_bsize_;
    if (max_free_[1] < need)
      return -1;
    int addr_units = alloc_first_fit(1, 0, units_, need);
    if (addr_units < 0)
      return -1;
    return addr_units * min_bsize_;
  }

  int malloc_at(int addr, int size) {
    if (!valid_size(size) || units_ == 0)
      return -1;
    if (addr < 0 || addr + size > ram_size_)
      return -1;
    if (addr % size != 0)
      return -1;
    int need = size / min_bsize_;
    int addr_units = addr / min_bsize_;
    if (alloc_at(1, 0, units_, need, addr_units))
      return addr;
    return -1;
  }

  void free_at(int addr, int size) {
    if (!valid_size(size) || units_ == 0)
      return;
    if (addr < 0 || addr + size > ram_size_)
      return;
    if (addr % size != 0)
      return;
    int need = size / min_bsize_;
    int addr_units = addr / min_bsize_;
    dealloc_at(1, 0, units_, need, addr_units);
  }

private:
  // Node states
  static constexpr char STATUS_FREE = 1;
  static constexpr char STATUS_FULL = 2;
  static constexpr char STATUS_PART = 3;

  int ram_size_{};
  int min_bsize_{};
  int units_{};     // total units (power of two per constraints)
  int tree_size_{}; // size of arrays
  char *status_{};
  int *max_free_{};

  static inline int left(int i) { return i << 1; }
  static inline int right(int i) { return (i << 1) | 1; }

  bool valid_size(int size) const {
    if (size <= 0 || size < min_bsize_ || size > ram_size_)
      return false;
    if (size % min_bsize_ != 0)
      return false;
    int x = size / min_bsize_;
    return (x & (x - 1)) == 0;
  }

  void ensure_children_free(int i, int len_half) {
    int l = left(i), r = right(i);
    if (status_[l] == 0) {
      status_[l] = STATUS_FREE;
      max_free_[l] = len_half;
    }
    if (status_[r] == 0) {
      status_[r] = STATUS_FREE;
      max_free_[r] = len_half;
    }
  }

  void pull_up(int i, int len) {
    int l = left(i), r = right(i);
    // If children not initialized, treat missing child as FREE
    char sl = status_[l] ? status_[l] : STATUS_FREE;
    char sr = status_[r] ? status_[r] : STATUS_FREE;
    int ml = (sl == STATUS_FREE) ? (len >> 1) : max_free_[l];
    int mr = (sr == STATUS_FREE) ? (len >> 1) : max_free_[r];
    if (sl == STATUS_FREE && sr == STATUS_FREE) {
      status_[i] = STATUS_FREE;
      max_free_[i] = len;
    } else if (sl == STATUS_FULL && sr == STATUS_FULL) {
      status_[i] = STATUS_FULL;
      max_free_[i] = 0;
    } else {
      status_[i] = STATUS_PART;
      max_free_[i] = ml > mr ? ml : mr;
    }
  }

  int alloc_first_fit(int i, int base, int len, int need) {
    if (status_[i] == STATUS_FULL)
      return -1;
    if (max_free_[i] < need)
      return -1;
    if (len == need) {
      if (status_[i] == STATUS_FREE) {
        status_[i] = STATUS_FULL;
        max_free_[i] = 0;
        return base;
      }
      // If PARTIAL at exact len, cannot allocate exact block here
    }
    // Split if necessary
    int half = len >> 1;
    if (status_[i] == STATUS_FREE) {
      // split into two free halves
      ensure_children_free(i, half);
      status_[i] = STATUS_PART;
      max_free_[i] = half; // both halves free
    } else {
      ensure_children_free(i, half);
    }
    int res = alloc_first_fit(left(i), base, half, need);
    if (res >= 0) {
      pull_up(i, len);
      return res;
    }
    res = alloc_first_fit(right(i), base + half, half, need);
    if (res >= 0) {
      pull_up(i, len);
      return res;
    }
    // No allocation possible
    pull_up(i, len);
    return -1;
  }

  bool alloc_at(int i, int base, int len, int need, int target_base) {
    if (status_[i] == STATUS_FULL)
      return false;
    if (len == need) {
      if (status_[i] == STATUS_FREE) {
        status_[i] = STATUS_FULL;
        max_free_[i] = 0;
        return true;
      }
      return false;
    }
    int half = len >> 1;
    if (status_[i] == STATUS_FREE) {
      ensure_children_free(i, half);
      status_[i] = STATUS_PART;
      max_free_[i] = half;
    } else {
      ensure_children_free(i, half);
    }
    bool ok;
    if (target_base < base + half) {
      ok = alloc_at(left(i), base, half, need, target_base);
    } else {
      ok = alloc_at(right(i), base + half, half, need, target_base);
    }
    if (ok) {
      pull_up(i, len);
      return true;
    }
    // no change
    return false;
  }

  void dealloc_at(int i, int base, int len, int need, int target_base) {
    if (len == need) {
      // Free this exact node
      status_[i] = STATUS_FREE;
      max_free_[i] = len;
      // Children can be left uninitialized; treat as free lazily
      return;
    }
    int half = len >> 1;
    ensure_children_free(i, half); // in case they were not initialized
    if (target_base < base + half) {
      dealloc_at(left(i), base, half, need, target_base);
    } else {
      dealloc_at(right(i), base + half, half, need, target_base);
    }
    pull_up(i, len);
  }
};

} // namespace sjtu
