// SPDX-License-Identifier: MIT
#pragma once
#include <atomic>
#include <chrono>
#include "Interface/Context/Context.h"
#include <FEXCore/Utils/LogManager.h>
#include <FEXCore/Utils/SHMStats.h>
#include <FEXCore/Utils/WritePriorityMutex.h>

#include <FEXCore/fextl/map.h>
#include <FEXCore/fextl/memory_resource.h>
#include <FEXCore/fextl/robin_map.h>
#include <FEXCore/fextl/robin_set.h>
#include <FEXCore/fextl/vector.h>
#include <FEXCore/fextl/memory_resource.h>

#include <cstdint>
#include <span>
#include <stddef.h>
#include <utility>
#include <mutex>

namespace FEXCore {
#if defined(FEX_IOS_HOST) && defined(ARCHITECTURE_arm64ec)
extern bool BcdFold;
#endif
// A process-lifetime setting, established before the first compiled block.
static inline uint64_t BcdLookupIndex(uint64_t A, uint64_t Mask) {
#if defined(FEX_IOS_HOST) && defined(ARCHITECTURE_arm64ec)
  if(BcdFold) A ^= A >> 17;
#endif
  return A & Mask;
}
struct LookupCacheBaseLockToken {
protected:
  // Protected constructor - only derived classes can construct
  LookupCacheBaseLockToken() = default;
};

struct LookupCacheWriteLockToken : public LookupCacheBaseLockToken {
private:
  // Only constructible by GuestToHostMap
  friend struct GuestToHostMap;
  /* iOS-Madeira ml452 (#74): manual RAII instead of lock_guard so a token
   * constructed while this thread ALREADY write-owns the mutex no-ops (the
   * fault-handler re-entry chain: outer swap holds L'-write → nested compile
   * → nested swap re-acquires — the write→write self-park that stalled
   * ml449/ml451 runs).  Pairing is per-token: unlock iff this token locked. */
  /* ml453: nested-aware acquire DISABLED — the ml452 grant let the nested
   * emission reach its buffer-full branch, whose ClearCodeCache swap loops
   * against the outer emission's state: 196k tail refusals + 65k AV retries
   * in 2 minutes, phys to 4085MB (jetsam kill).  The self-park it replaced is
   * the lesser harm until the re-entry path (ra=0x1369f718c, task #69) gets a
   * nested-safe buffer-full strategy. */
  LookupCacheWriteLockToken(FEXCore::Utils::WritePriorityMutex::Mutex& Mutex)
    : LockRef {Mutex}
    , Locked {(Mutex.lock(), true)} {}
  FEXCore::Utils::WritePriorityMutex::Mutex& LockRef;
  bool Locked;

public:
  ~LookupCacheWriteLockToken() {
    if (Locked) {
      LockRef.unlock();
    }
  }
  LookupCacheWriteLockToken(const LookupCacheWriteLockToken&) = delete;
  LookupCacheWriteLockToken& operator=(const LookupCacheWriteLockToken&) = delete;
};

struct LookupCacheReadLockToken : public LookupCacheBaseLockToken {
private:
  // Only constructible by GuestToHostMap
  friend struct GuestToHostMap;
  LookupCacheReadLockToken(FEXCore::Utils::WritePriorityMutex::Mutex& Mutex)
    : Lock {Mutex} {}
  std::shared_lock<FEXCore::Utils::WritePriorityMutex::Mutex> Lock;
};

struct GuestToHostMap {
  FEXCore::Utils::WritePriorityMutex::Mutex Lock {};

  [[nodiscard]]
  LookupCacheWriteLockToken AcquireWriteLock() {
    return LookupCacheWriteLockToken {Lock};
  }

  [[nodiscard]]
  LookupCacheReadLockToken AcquireReadLock() {
    return LookupCacheReadLockToken {Lock};
  }

  struct BlockLinkTag {
    uint64_t GuestDestination;
    FEXCore::Context::ExitFunctionLinkData* HostLink;

    bool operator<(const BlockLinkTag& other) const {
      if (GuestDestination < other.GuestDestination) {
        return true;
      } else if (GuestDestination == other.GuestDestination) {
        return HostLink < other.HostLink;
      } else {
        return false;
      }
    }
  };

  // Use a monotonic buffer resource to allocate both the std::pmr::map and its members.
  // This allows us to quickly clear the block link map by clearing the monotonic allocator.
  // If we had allocated the block link map without the MBR, then clearing the map would require slowly
  // walking each block member and destructing objects.
  //
  // This makes `BlockLinks` look like a raw pointer that could memory leak, but since it is backed by the MBR, it won't.
  fextl::pmr::named_monotonic_page_buffer_resource BlockLinks_mbr;
  using BlockLinksMapType = std::pmr::map<BlockLinkTag, FEXCore::Context::BlockDelinkerFunc>;
  fextl::unique_ptr<std::pmr::polymorphic_allocator<std::byte>> BlockLinks_pma;
  BlockLinksMapType* BlockLinks;

  struct BlockEntry {
    uint64_t HostCode;
    fextl::vector<uint64_t> CodePages;
  };

  fextl::robin_map<uint64_t, BlockEntry> BlockList;

  fextl::map<uint64_t, fextl::vector<uint64_t>> CodePages;

  GuestToHostMap();

  // Adds to Guest -> Host code mapping
  const BlockEntry& AddBlockMapping(uint64_t Address, std::span<const uint64_t> CodePages, void* HostCode, const LookupCacheWriteLockToken&) {
    // This may replace an existing mapping
    // NOTE: Generally no previous entry should exist, however there is one exception:
    //       If the backend updates the active thread's CodeBuffer, the new associated LookupCache
    //       may already contain the block address. Since is comparatively rare, we'll just leak
    //       one of the two blocks in this case.
    return BlockList
      .insert_or_assign(Address, BlockEntry {(uintptr_t)HostCode, fextl::vector<uint64_t>(CodePages.begin(), CodePages.end())})
      .first->second;
  }

  const BlockEntry* FindBlock(uint64_t Address, const LookupCacheReadLockToken&) {
    auto HostCode = BlockList.find(Address);
    if (HostCode == BlockList.end()) {
      return nullptr;
    }
    return &HostCode->second;
  }

  bool Erase(uint64_t Address, const LookupCacheWriteLockToken&) {
    // Sever any links to this block
    auto lower = BlockLinks->lower_bound({Address, nullptr});
    auto upper = BlockLinks->upper_bound({Address, reinterpret_cast<FEXCore::Context::ExitFunctionLinkData*>(UINTPTR_MAX)});
    for (auto it = lower; it != upper; it = BlockLinks->erase(it)) {
      it->second(it->first.HostLink);
    }

    // Remove from BlockList
    return BlockList.erase(Address) != 0;
  }

  void InvalidateRange(uint64_t Start, uint64_t Length) {
    auto lk = AcquireWriteLock();

    auto lower = CodePages.lower_bound(Start >> 12);
    auto upper = CodePages.upper_bound((Start + Length - 1) >> 12);

    for (auto it = lower; it != upper; it++) {
      for (const auto& Entry : it->second) {
        Erase(Entry, lk);
      }
    }
    CodePages.erase(lower, upper);
  }

  void AddBlockLink(uint64_t GuestDestination, FEXCore::Context::ExitFunctionLinkData* HostLink,
                    const FEXCore::Context::BlockDelinkerFunc& delinker, const LookupCacheWriteLockToken&) {
    BlockLinks->insert({{GuestDestination, HostLink}, delinker});
  }

  bool AddBlockExecutableRange(const std::ranges::input_range auto& Addresses, uint64_t Start, uint64_t Length, const LookupCacheWriteLockToken&) {
    bool rv = false;

    for (auto CurrentPage = Start >> 12, EndPage = (Start + Length - 1) >> 12; CurrentPage <= EndPage; CurrentPage++) {
      auto& CodePage = CodePages[CurrentPage];
      rv |= CodePage.empty();
      CodePage.insert(CodePage.end(), Addresses.begin(), Addresses.end());
    }

    return rv;
  }

  void ClearCache(const LookupCacheWriteLockToken&);
};

#if defined(FEX_IOS_HOST) && defined(ARCHITECTURE_arm64ec)
extern bool BcdSecond;
extern unsigned BcdGrowth;
extern uint32_t BcdEntries;
extern uint32_t BcdIndexWidth;
// An early change from N to 2*N rows costs N additional slots. Charge
// each early promotion only once. Never credit a shrink or a destroyed thread.
// Exhaustion leaves every normal time-based promotion and shrink unchanged.
// The budget is per loaded module, not a cap on total memory or table size.
inline std::atomic<uint32_t> BcdRemainingRows {1U << 20};
static_assert(std::atomic<uint32_t>::is_always_lock_free);
static inline bool BcdCanGrow(uint64_t rows) {
  if (rows < 8192 || rows > 65536 || (rows & (rows-1))) return false;
  uint32_t left = BcdRemainingRows.load(std::memory_order_relaxed);
  while (rows <= left) {
    if (BcdRemainingRows.compare_exchange_strong(left, left - static_cast<uint32_t>(rows), std::memory_order_relaxed)) {
      return true;
    }
  }
  return false;
}
static inline bool BcdBurst(unsigned policy, uint64_t count, uint64_t entries, int64_t period,
                            uint64_t inc, uint64_t dec) {
  if (!policy || policy>7 || inc!=250 || dec!=50 || count<inc ||
      period<0 || period>=1000000000 || entries<8192 || entries>=131072 ||
      (entries&(entries-1))) return false;
  if (policy==6 && entries>=32768) return false;
  if (policy==7 && entries>=65536) return false;
  const uint64_t goal = policy==5 ? entries/4 : policy==4 ? entries/16 :
                        policy==3 ? 8192u : policy==2 ? 2048u : 512u;
  return count>=goal;
}
extern unsigned BcdReadMode;
uintptr_t BcdSharedData();
// A small, independently indexed backup to the direct-mapped dispatch cache.
// It is never persisted. Per owner thread, same lifetime, lock and invalidation
// as the L1. The guest tag is compared in full in the dispatcher on every hit.
struct alignas(64) BcdSecondary {
  static constexpr size_t Order = 13;
  struct Slot { uintptr_t Guest, Host; };
  static_assert(sizeof(Slot)==16 && offsetof(Slot,Guest)==0 && offsetof(Slot,Host)==8);
  static constexpr size_t Mask = (1U << Order) - 1;
  Slot Table[Mask+1] {};
  static constexpr size_t Index(uintptr_t A) { return (A ^ (A >> Order)) & Mask; }
  void Publish(uintptr_t Guest, uintptr_t Host) {
    if (!Guest || !Host) return;
    auto &v=Table[Index(Guest)];
    __atomic_store_n(&v.Guest, uintptr_t{0}, __ATOMIC_RELEASE);
    __atomic_store_n(&v.Host, Host, __ATOMIC_RELEASE);
    __atomic_store_n(&v.Guest, Guest, __ATOMIC_RELEASE);
  }
  void Forget(uintptr_t Guest) {
    auto &v=Table[Index(Guest)];
    if (__atomic_load_n(&v.Guest, __ATOMIC_RELAXED) == Guest)
      __atomic_store_n(&v.Guest, uintptr_t{0}, __ATOMIC_RELEASE);
  }
  void Reset() {
    for (auto &v : Table) __atomic_store_n(&v.Guest, uintptr_t{0}, __ATOMIC_RELEASE);
  }
};
static_assert(offsetof(BcdSecondary, Table)==0);

#endif
#if defined(FEX_IOS_HOST) && defined(ARCHITECTURE_arm64ec)
// SPDX-License-Identifier: GPL-3.0-only
// A hint for the *membership* (page,address), not a translation or a pointer.
// The full page number follows from Address for the common same-page case.
// If a block touches multiple pages all other page associations are inserted
// into the authoritative tree normally. Existing LookupCache lock discipline.
struct alignas(64) BcdMembership {
  static constexpr unsigned Order = 13;
  struct alignas(16) Row { uint64_t First, Second; };
  Row Table[1u << Order] {};
  static constexpr unsigned Index(uint64_t A) {
    return static_cast<unsigned>((A * 0x9e3779b97f4a7c15ULL) >> (64 - Order));
  }
  void Forget(uint64_t A, uint64_t Page) {
    if ((A >> 12) != Page) return;
    Row& R = Table[Index(A)];
    if (R.First == A) R.First = 0;
    if (R.Second == A) R.Second = 0;
  }
  void Reset() { for (Row& R : Table) R = {}; }
  template<class ReverseMap>
  bool Register(ReverseMap& Reverse, uint64_t A, uint64_t Page) {
    if (!A || (A >> 12) != Page) {
      Reverse[Page].insert(A);
      return true;
    }
    Row& R = Table[Index(A)];
    if (R.First == A || R.Second == A) return false;
    Reverse[Page].insert(A);
    if (R.First) R.Second = R.First;
    R.First = A;
    return true;
  }
};
static_assert(sizeof(BcdMembership) == 128 * 1024);
#endif
class LookupCache {
public:
  struct LookupCacheEntry {
    uintptr_t HostCode;
    uintptr_t GuestCode;
  };

  LookupCache(FEXCore::Context::ContextImpl* CTX);
  ~LookupCache();
#if defined(FEX_IOS_HOST) && defined(ARCHITECTURE_arm64ec)
  uintptr_t GetBcdSecondary() const { return reinterpret_cast<uintptr_t>(BcdAlt); }
#endif

  // Swaps out the underlying GuestToHostMap and clears all associated caches.
  // This interface requires the previous CodeBuffer to be provided despite not using it. This ensures the shared write lock is still valid.
  void ChangeGuestToHostMapping([[maybe_unused]] CPU::CodeBuffer& Prev, GuestToHostMap& NewMap, const LookupCacheWriteLockToken& lk) {
    ClearThreadLocalCaches(lk);
    Shared = &NewMap;
  }

  uintptr_t FindBlock(FEXCore::Core::InternalThreadState* Thread, uint64_t Address) {
    // Try L1, no lock needed
    auto& L1Entry = reinterpret_cast<LookupCacheEntry*>(L1Pointer)[BcdLookupIndex(Address, L1PointerMask)];
    if (L1Entry.GuestCode == Address) {
      return L1Entry.HostCode;
    }

    // L2 and L3 need to be locked
    uintptr_t HostPtr {};
    {
      std::optional<FEXCore::SHMStats::AccumulationBlock<uint64_t>> LockTime(
        Thread->ThreadStats ? &Thread->ThreadStats->AccumulatedCacheReadLockTime : nullptr);
      auto lk = Shared->AcquireReadLock();
      LockTime.reset();

      if (!DisableL2Cache()) {
        // Try L2
        const auto PageIndex = (Address & (VirtualMemSize - 1)) >> 12;
        const auto PageOffset = Address & (0x0FFF);

        const auto Pointers = reinterpret_cast<uintptr_t*>(PagePointer);
        auto LocalPagePointer = Pointers[PageIndex];

        // Do we a page pointer for this address?
        if (LocalPagePointer) {
          // Find there pointer for the address in the blocks
          auto BlockPointers = reinterpret_cast<LookupCacheEntry*>(LocalPagePointer);

          if (BlockPointers[PageOffset].GuestCode == Address) {
            L1Entry.GuestCode = Address;
            L1Entry.HostCode = BlockPointers[PageOffset].HostCode;
            HostPtr = L1Entry.HostCode;
          }
        }
      }

      if (!HostPtr) {
        // Try L3
        auto Entry = Shared->FindBlock(Address, lk);
        if (Entry) {
          CacheBlockMapping(Address, *Entry, false, lk);
          HostPtr = Entry->HostCode;
        }
      }
    }

    if (HostPtr && DynamicL1Cache()
#if defined(FEX_IOS_HOST) && defined(ARCHITECTURE_arm64ec)
        && !BcdEntries
#endif
       ) {
      UpdateDynamicL1Stats(Thread, Address, HostPtr);
    }

    FEXCORE_PROFILE_INSTANT_INCREMENT(Thread, AccumulatedCacheMissCount, 1);

    return HostPtr;
  }

  void UpdateDynamicL1Stats(FEXCore::Core::InternalThreadState* Thread, uint64_t GuestAddress, uint64_t HostCode) {
    // If host pointer was found in L2 or L3, then add it to the counter.
    // Keeping track not L1 misses, but specifically L2/L3 hits.
    ++L2L3CacheHits;
#ifdef FEX_IOS_HOST
    {   /* ml1124: process-wide L1-miss rate (every 2^20 misses, with the time) */
      static std::atomic<uint64_t> IosL1Misses {0};
      static std::atomic<int64_t> IosL1LastNs {0};
      const uint64_t M = IosL1Misses.fetch_add(1, std::memory_order_relaxed) + 1;
      if ((M & 0xfffff) == 0) {
        const int64_t Now = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        const int64_t Last = IosL1LastNs.exchange(Now, std::memory_order_relaxed);
        if (Last) LogMan::Msg::EFmt("[l1-miss] ml1124 {} L1 misses total, {:.0f}/s over the last 2^20", M, 1048576.0 * 1e9 / double(Now - Last));
      }
    }
#endif

#ifdef FEX_IOS_HOST
    /* ml1059: this runs on EVERY L1 miss, and system_clock::now() is a call through a
     * GetProcAddress'd kernelbase pointer. On iOS such a pointer names the image's
     * non-executable backing, so each call is an exec fault -> Mach exception ->
     * redirect to the pool copy: measured as the exception thread pinned at 32-54%
     * CPU and the hottest guest threads stalling a kernel round trip per lookup miss
     * (>= 1.38M redirects at this one pc in a 10-minute run). The heuristic only
     * needs a coarse rate, so look at the clock once per 256 hits; the hit COUNT
     * stays exact. */
    if (L2L3CacheHits & 0xff) return;
#endif
    const auto CurrentTime = std::chrono::system_clock::now();
    const auto Period = CurrentTime - LastPeriod;
    bool BcdQuick=false;
#if defined(FEX_IOS_HOST) && defined(ARCHITECTURE_arm64ec)
    if (BcdGrowth && BcdSecond && BcdFold && BcdAlt && DisableL2Cache() && Period<SamplePeriod && CurrentTime>=LastPeriod) {
      static_assert(sizeof(LookupCacheEntry) == 16);
      BcdQuick=BcdBurst(BcdGrowth,L2L3CacheHits,CurrentL1Entries,
                        std::chrono::duration_cast<std::chrono::nanoseconds>(Period).count(),
                        DynamicL1CacheIncreaseCountHeuristic(),DynamicL1CacheDecreaseCountHeuristic()) &&
               BcdCanGrow(CurrentL1Entries);
    }
#endif
    if (Period >= SamplePeriod || BcdQuick) {
      // If larger than the sample period then check if we need to increase L1 cache size.
      const double AveragePerSecond = static_cast<double>(L2L3CacheHits) /
                                      (BcdQuick ? 1000.0 : static_cast<double>(std::chrono::duration_cast<std::chrono::milliseconds>(Period).count())) * 1000.0;

      if (BcdQuick || AveragePerSecond >= DynamicL1CacheIncreaseCountHeuristic()) {
        if (CurrentL1Entries < MAX_L1_ENTRIES) {
          // Entries whose address has the new mask bit set would be unreachable by InvalidateCache
          FEXCore::Allocator::VirtualDontNeed(reinterpret_cast<void*>(L1Pointer), CurrentL1Entries * sizeof(LookupCacheEntry), false);

          CurrentL1Entries <<= 1;
          L1PointerMask = CurrentL1Entries - 1;

          // Update the thread's L1 pointer mask to increase how much cache it uses.
          // Since we're in C-code, this is safe to update here.
          Thread->CurrentFrame->State.L1Mask = GetScaledL1PointerMask();

          // If L1 was just shrunk, then we just removed our cached entry. Add it back.
          if (!BcdQuick) AddL1Entry(GuestAddress, HostCode);
        }
      } else if (AveragePerSecond < DynamicL1CacheDecreaseCountHeuristic()) {
        if (CurrentL1Entries > MIN_L1_ENTRIES) {
          CurrentL1Entries >>= 1;
          L1PointerMask = CurrentL1Entries - 1;

          // Madvise the entries that we are dropping. Gives the memory back to the OS.
          LookupCacheEntry* FirstZeroL1Entry = &reinterpret_cast<LookupCacheEntry*>(L1Pointer)[CurrentL1Entries];
          size_t ZeroMemorySize = (MAX_L1_ENTRIES - CurrentL1Entries) * sizeof(LookupCacheEntry);
          FEXCore::Allocator::VirtualDontNeed(FirstZeroL1Entry, ZeroMemorySize, false);

          // Update the thread's L1 pointer mask to increase how much cache it uses.
          // Since we're in C-code, this is safe to update here.
          Thread->CurrentFrame->State.L1Mask = GetScaledL1PointerMask();
        }
      }

      // Update Last period to start again.
      LastPeriod = CurrentTime;
      L2L3CacheHits = 0;
    }
  }

  GuestToHostMap* Shared = nullptr;

  // Appends a list of Block {Address} to CodePages [Start, Start + Length)
  // Returns true if new pages are marked as containing code
  bool AddBlockExecutableRange(FEXCore::Core::InternalThreadState* Thread, auto& Addresses, uint64_t Start, uint64_t Length) {
    std::optional<FEXCore::SHMStats::AccumulationBlock<uint64_t>> LockTime(
      Thread->ThreadStats ? &Thread->ThreadStats->AccumulatedCacheWriteLockTime : nullptr);
    auto lk = Shared->AcquireWriteLock();
    LockTime.reset();

    return Shared->AddBlockExecutableRange(Addresses, Start, Length, lk);
  }

  // Adds to Guest -> Host code mapping
  void AddBlockMapping(FEXCore::Core::InternalThreadState* Thread, uint64_t Address, std::span<const uint64_t> CodePages, void* HostCode) {
    std::optional<FEXCore::SHMStats::AccumulationBlock<uint64_t>> LockTime(
      Thread->ThreadStats ? &Thread->ThreadStats->AccumulatedCacheWriteLockTime : nullptr);
    auto lk = Shared->AcquireWriteLock();
    LockTime.reset();

    const auto& Entry = Shared->AddBlockMapping(Address, CodePages, HostCode, lk);

    // There is no need to update L1 or L2, they will get updated on first lookup
    // However, adding to L1 here increases performance
    CacheBlockMapping(Address, Entry, true, lk);
  }

  // Invalidates L1/L2 for a given guest block
  void InvalidateCache(uint64_t Address, const LookupCacheWriteLockToken& lk) {
#if defined(FEX_IOS_HOST) && defined(ARCHITECTURE_arm64ec)
    if (BcdAlt) BcdAlt->Forget(Address);
#endif
    // Do L1
#if defined(_WIN32)
    // A dynamic L1 changes size, and an entry stays at the index the size of its time gave it: check
    // the index under every size up to the current one. Missed, the entry came back to life when the
    // cache returned to that size and sent the address to its old translation (HotSpot, rewriting
    // code it runs, failed one launch in three). Entries past the current size were decommitted when
    // the cache shrank.
    for (size_t Entries = DynamicL1Cache() ? MIN_L1_ENTRIES : L1PointerMask + 1; Entries <= L1PointerMask + 1; Entries <<= 1) {
      auto& L1Entry = reinterpret_cast<LookupCacheEntry*>(L1Pointer)[BcdLookupIndex(Address, Entries - 1)];
#else
    {
      auto& L1Entry = reinterpret_cast<LookupCacheEntry*>(L1Pointer)[BcdLookupIndex(Address, L1PointerMask)];
#endif
      if (L1Entry.GuestCode == Address) {
        L1Entry.GuestCode = 0;
        // Leave L1Entry.HostCode as is, so that concurrent lookups won't read a null pointer
        // This is a soft guarantee for cross thread invalidation, as atomics are not used
        // and it hasn't been thoroughly tested
      }
    }

    if (!DisableL2Cache()) {
      // Do full map
      Address = Address & (VirtualMemSize - 1);
      uint64_t PageOffset = Address & (0x0FFF);
      Address >>= 12;

      uintptr_t* Pointers = reinterpret_cast<uintptr_t*>(PagePointer);
      uint64_t LocalPagePointer = Pointers[Address];
      if (!LocalPagePointer) {
        // Page for this code didn't even exist, nothing to do
        return;
      }

      // Page exists, just set the offset to zero
      auto BlockPointers = reinterpret_cast<LookupCacheEntry*>(LocalPagePointer);
      BlockPointers[PageOffset].GuestCode = 0;
      BlockPointers[PageOffset].HostCode = 0;
    }
  }

  // Invalidates all L1/L2 entries for all guest block that intersect the given range
  bool InvalidateCacheRange(uint64_t Start, uint64_t Length) {
    auto lk = Shared->AcquireWriteLock();

    auto lower = CachedCodePages.lower_bound(Start >> 12);
    auto upper = CachedCodePages.upper_bound((Start + Length - 1) >> 12);

    for (auto it = lower; it != upper; it++) {
      for (const auto& Entry : it->second) {
#if defined(FEX_IOS_HOST) && defined(ARCHITECTURE_arm64ec)
        if (BcdRecent) BcdRecent->Forget(Entry, it->first);
#endif
        InvalidateCache(Entry, lk);
      }
    }
    bool ret = upper != lower;
    CachedCodePages.erase(lower, upper);
    return ret;
  }

  void AddBlockLink(uint64_t GuestDestination, FEXCore::Context::ExitFunctionLinkData* HostLink,
                    const FEXCore::Context::BlockDelinkerFunc& delinker, const LookupCacheWriteLockToken& lk) {
    Shared->AddBlockLink(GuestDestination, HostLink, delinker, lk);
  }

  void ClearCache(const LookupCacheWriteLockToken&);
  void ClearL2Cache(const LookupCacheBaseLockToken&);
  void ClearThreadLocalCaches(const LookupCacheWriteLockToken&);

  uintptr_t GetL1Pointer() const {
    return L1Pointer;
  }
  uintptr_t GetScaledL1PointerMask() const {
    return L1PointerMask << FEXCore::ilog2(sizeof(LookupCache::LookupCacheEntry));
  }
  uintptr_t GetPagePointer() const {
    // ml606: publish NULL when there is no L2 region. The JIT never loads
    // Pointers.L2Pointer in this mode (Dispatcher.cpp:279), so a null here is
    // inert — and if anything ever does dereference it, it faults at 0 rather
    // than wandering into whatever now lives at the old address.
    return L2Enabled ? PagePointer : 0;
  }
  uintptr_t GetVirtualMemorySize() const {
    return VirtualMemSize;
  }

  // This needs to be taken before reads or writes to L2, L3, CodePages,
  // and before writes to L1. Concurrent access from a thread that this LookupCache doesn't belong to
  // may only happen during cross thread invalidation (::Erase).
  // All other operations must be done from the owning thread.
  // Some care is taken so that L1 lookups can be done without locks, and even tearing is unlikely to lead to a crash.
  // This approach has not been fully vetted yet.
  // Also note that L1 lookups might be inlined in the JIT Dispatcher and/or block ends.
  auto AcquireWriteLock() {
    return Shared->AcquireWriteLock();
  }

private:
#if defined(FEX_IOS_HOST) && defined(ARCHITECTURE_arm64ec)
  BcdSecondary *BcdAlt {};
#endif
  void AddL1Entry(uint64_t GuestAddress, uint64_t HostCode) {
    auto& L1Entry = reinterpret_cast<LookupCacheEntry*>(L1Pointer)[BcdLookupIndex(GuestAddress, L1PointerMask)];
    L1Entry.GuestCode = GuestAddress;
    L1Entry.HostCode = HostCode;
#if defined(FEX_IOS_HOST) && defined(ARCHITECTURE_arm64ec)
    if (BcdAlt) BcdAlt->Publish(GuestAddress, HostCode);
#endif
  }

  void CacheBlockMapping(uint64_t Address, const GuestToHostMap::BlockEntry& Entry, bool L1Only, const LookupCacheBaseLockToken& lk) {
    for (const auto& CodePage : Entry.CodePages) {
#if defined(FEX_IOS_HOST) && defined(ARCHITECTURE_arm64ec)
      if (BcdRecent) {
        BcdRecent->Register(CachedCodePages, Address, CodePage >> 12);
        continue;
      }
#endif
      CachedCodePages[CodePage >> 12].insert(Address);
    }

    // Do L1
    AddL1Entry(Address, Entry.HostCode);

    if (!DisableL2Cache() && !L1Only) {
      // Do ful map
      auto FullAddress = Address;
      Address = Address & (VirtualMemSize - 1);

      uint64_t PageOffset = Address & (0x0FFF);
      Address >>= 12;

      uintptr_t* Pointers = reinterpret_cast<uintptr_t*>(PagePointer);
      uint64_t LocalPagePointer = Pointers[Address];
      if (!LocalPagePointer) {
        // We don't have a page pointer for this address
        // Allocate one now if we can
        uintptr_t NewPageBacking = AllocateBackingForPage();
        if (!NewPageBacking) {
          // Couldn't allocate, clear L2 and retry
          ClearL2Cache(lk);
          CacheBlockMapping(FullAddress, Entry, false, lk);
          return;
        }
        Pointers[Address] = NewPageBacking;
        LocalPagePointer = NewPageBacking;
      }

      // Add the new pointer to the page block
      auto BlockPointers = reinterpret_cast<LookupCacheEntry*>(LocalPagePointer);

      // This silently replaces existing mappings
      BlockPointers[PageOffset].GuestCode = FullAddress;
      BlockPointers[PageOffset].HostCode = Entry.HostCode;
    }
  }

  uintptr_t AllocateBackingForPage() {
    uintptr_t NewBase = AllocateOffset;
    uintptr_t NewEnd = AllocateOffset + SIZE_PER_PAGE;

    if (NewEnd >= CODE_SIZE) {
      // We ran out of block backing space. Need to clear the block cache and tell the JIT cores to clear their caches as well
      // Tell whatever is calling this that it needs to do it.
      return 0;
    }

    AllocateOffset = NewEnd;
    return PageMemory + NewBase;
  }

  // Maps from a page index to all blocks in the page that have at some point been fetched into L1/L2
  fextl::map<uint64_t, fextl::robin_set<uint64_t>> CachedCodePages;
#if defined(FEX_IOS_HOST) && defined(ARCHITECTURE_arm64ec)
  BcdMembership *BcdRecent {};
#endif

  uintptr_t PagePointer;
  uintptr_t PageMemory;
  uintptr_t L1Pointer;
  uintptr_t L1PointerMask;

  size_t TotalCacheSize;

  // iOS-Madeira ml606: L1-ONLY LAYOUT when the L2 cache is disabled.
  //
  // The full layout is [L2 page table][CODE_SIZE arena][L1] contiguous — on iOS
  // 16MB + 32MB + 2MB = 50MB per guest thread, and FEX_IOS_HOST COMMITS it all
  // up front (the auto-commit-on-AV path doesn't work here). DisableL2Cache
  // defaults to TRUE and Dispatcher.cpp:279 emits `b(&NoBlock)` instead of any
  // L2 lookup when it is set, so on the shipping config those 48MB per thread
  // were allocated, committed and scrubbed but never read. ml605 had ~100 live
  // caches when it was jetsam-killed at 4080/4096MB with fex=1234MB dirty.
  //
  // L2Enabled is snapshotted ONCE here. Do not re-consult the config later:
  // Dispatcher and each LookupCache would otherwise sample it independently and
  // could disagree, which would emit an L2 lookup against an L1-only allocation.
  //
  // AllocationBase/AllocationSize describe what was ACTUALLY mapped, so the
  // destructor and the clear paths stay correct in both layouts rather than
  // operating on PagePointer/TotalCacheSize which only describe the full one.
  bool L2Enabled;
  uintptr_t AllocationBase;
  size_t AllocationSize;

  // Start with 8k entries in L1 to give 128KB of L1 cache to each thread.
  // Max out at 1 million entries to give each thread 16MB of L1 cache maximum.
  constexpr static size_t MIN_L1_ENTRIES = 8 * 1024;        // Must be a power of 2
#ifdef FEX_IOS_HOST
  /* iOS-Madeira ml363: cap the dynamic-L1 growth ceiling at 128K entries (2MB)
   * instead of 1M (16MB). A hot thread's L1 inserts hash-scatter across the
   * whole array, so a few thousand cached blocks dirty nearly every 16KB page
   * of whatever the ceiling allows — ml362 [phys-map] measured ~29MB dirty
   * per thread cache with ~40 guest threads ≈ 1GB against the 4096MB jetsam
   * limit, even with construction memsets removed (zero-scrub stale=0 on all
   * 42 threads). 2MB bounds that at ~80MB fleet-wide; hot threads fall back
   * to L2 more often (hit rate was 77% at the 8K MINIMUM, so the ceiling cut
   * is expected to cost little). Also shrinks each per-thread allocation by
   * 14MB ([TI-IC] lookupcache-alloc size drops 0x6000000 → 0x5200000, which
   * doubles as the deploy marker). */
  constexpr static size_t MAX_L1_ENTRIES = 128 * 1024; // Must be a power of 2
#else
  constexpr static size_t MAX_L1_ENTRIES = 1 * 1024 * 1024; // Must be a power of 2
#endif

#ifdef FEX_IOS_HOST
  /* iOS-Madeira: halve the per-thread block-backing arena — it's committed
   * upfront on iOS (see LookupCache.cpp) and 128MB × ~19 threads was OOM-ing
   * the process. 64MB still backs 1024 guest code pages per thread; on
   * overflow AllocateBackingForPage returns 0 → clean ClearCodeCache.
   *
   * ml387: halved again 64→32MB — VA, not footprint, is now the wall: the
   * guest band hit 38MB free with ~50 live lookupcaches at 82MB each
   * (0x5200000). 32MB still backs 512 guest code pages per thread; overflow
   * remains a clean ClearCodeCache. New [TI-IC] lookupcache-alloc marker:
   * 0x3200000. */
  constexpr static size_t CODE_SIZE = 32 * 1024 * 1024;
#else
  constexpr static size_t CODE_SIZE = 128 * 1024 * 1024;
#endif
  constexpr static size_t SIZE_PER_PAGE = FEXCore::Utils::FEX_PAGE_SIZE * sizeof(LookupCacheEntry);
  constexpr static size_t MAX_L1_SIZE = MAX_L1_ENTRIES * sizeof(LookupCacheEntry);

  size_t AllocateOffset {};

  FEXCore::Context::ContextImpl* ctx;
  uint64_t VirtualMemSize {};

  size_t CurrentL1Entries = MIN_L1_ENTRIES;
  uint64_t L2L3CacheHits {};
  std::chrono::time_point<std::chrono::system_clock> LastPeriod {};
  constexpr static std::chrono::seconds SamplePeriod {1};
  FEX_CONFIG_OPT(DynamicL1CacheIncreaseCountHeuristic, DYNAMICL1CACHEINCREASECOUNTHEURISTIC);
  FEX_CONFIG_OPT(DynamicL1CacheDecreaseCountHeuristic, DYNAMICL1CACHEDECREASECOUNTHEURISTIC);

  FEX_CONFIG_OPT(DynamicL1Cache, DYNAMICL1CACHE);
  FEX_CONFIG_OPT(DisableL2Cache, DISABLEL2CACHE);
};
} // namespace FEXCore
