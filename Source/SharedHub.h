// SharedHub.h — cross-instance audio hub (shared memory), no JUCE dependency.
// Every "Send" instance writes a mono copy of its track into one slot.
// The "Analyzer" instance reads all slots. Works across threads AND processes
// (hosts that sandbox plugins in separate processes), Windows + Linux (+ macOS).
#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>

#if defined(_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#else
 #include <fcntl.h>
 #include <sys/mman.h>
 #include <sys/stat.h>
 #include <unistd.h>
#endif

namespace msa
{
constexpr int      kMaxSlots   = 32;
constexpr int      kRing       = 32768;           // samples per slot (power of two)
constexpr int      kNameLen    = 48;
constexpr uint32_t kMagic      = 0x4D534131;      // "MSA1"
constexpr int64_t  kStaleMs    = 1500;            // no heartbeat => track considered inactive
constexpr int64_t  kReclaimMs  = 10000;           // no heartbeat => slot may be taken over

inline int64_t nowMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

struct Slot
{
    std::atomic<uint64_t> owner { 0 };       // 0 = free
    std::atomic<int64_t>  heartbeat { 0 };   // nowMs() of last audio block
    std::atomic<uint64_t> writePos { 0 };    // total samples ever written
    std::atomic<uint32_t> sampleRate { 0 };
    std::atomic<uint32_t> colour { 0 };      // ARGB, 0 = automatic
    char                  name[kNameLen] {};
    float                 ring[kRing] {};
};

struct HubData
{
    std::atomic<uint32_t> magic { 0 };
    Slot                  slots[kMaxSlots];
};

static_assert (std::atomic<uint64_t>::is_always_lock_free, "need lock-free 64-bit atomics");
static_assert (std::atomic<uint32_t>::is_always_lock_free, "need lock-free 32-bit atomics");

class Hub
{
public:
    Hub()  { open(); }
    ~Hub() { close(); }
    Hub (const Hub&) = delete;
    Hub& operator= (const Hub&) = delete;

    bool ok() const { return data_ != nullptr; }
    HubData* data() const { return data_; }

    // ---- sender side ----------------------------------------------------
    int claim (uint64_t id)
    {
        if (! ok()) return -1;
        const int64_t t = nowMs();
        for (int i = 0; i < kMaxSlots; ++i)           // 1) a free slot
        {
            uint64_t expected = 0;
            Slot& s = data_->slots[i];
            if (s.owner.compare_exchange_strong (expected, id))
            {
                s.heartbeat.store (t); s.writePos.store (0); s.name[0] = 0; s.colour.store (0);
                return i;
            }
        }
        for (int i = 0; i < kMaxSlots; ++i)           // 2) a long-dead slot
        {
            Slot& s = data_->slots[i];
            uint64_t cur = s.owner.load();
            if (cur != 0 && t - s.heartbeat.load() > kReclaimMs
                && s.owner.compare_exchange_strong (cur, id))
            {
                s.heartbeat.store (t); s.writePos.store (0); s.name[0] = 0; s.colour.store (0);
                return i;
            }
        }
        return -1;
    }

    bool owns (int slot, uint64_t id) const
    {
        return ok() && slot >= 0 && slot < kMaxSlots && data_->slots[slot].owner.load() == id;
    }

    void release (int slot, uint64_t id)
    {
        if (! owns (slot, id)) return;
        uint64_t expected = id;
        data_->slots[slot].owner.compare_exchange_strong (expected, 0);
    }

    void setMeta (int slot, const char* name, uint32_t argb, uint32_t sampleRate)
    {
        if (! ok() || slot < 0 || slot >= kMaxSlots) return;
        Slot& s = data_->slots[slot];
        std::strncpy (s.name, name, kNameLen - 1);
        s.name[kNameLen - 1] = 0;
        s.colour.store (argb);
        s.sampleRate.store (sampleRate);
    }

    /** Append n mono samples. Real-time safe (no allocation, no locks). */
    void push (int slot, const float* mono, int n)
    {
        if (! ok() || slot < 0 || slot >= kMaxSlots || n <= 0) return;
        Slot& s = data_->slots[slot];
        if (n > kRing) { mono += n - kRing; n = kRing; }
        uint64_t w = s.writePos.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i)
            s.ring[(w + (uint64_t) i) & (kRing - 1)] = mono[i];
        s.writePos.store (w + (uint64_t) n, std::memory_order_release);
        s.heartbeat.store (nowMs(), std::memory_order_relaxed);
    }

    // ---- analyzer side --------------------------------------------------
    bool isActive (int slot) const
    {
        if (! ok()) return false;
        const Slot& s = data_->slots[slot];
        return s.owner.load() != 0 && nowMs() - s.heartbeat.load() < kStaleMs
               && s.writePos.load() > 0;
    }

    /** Copy the most recent n samples. false if not enough data yet. */
    bool readLatest (int slot, float* dst, int n) const
    {
        if (! ok() || n > kRing) return false;
        const Slot& s = data_->slots[slot];
        const uint64_t w = s.writePos.load (std::memory_order_acquire);
        if (w < (uint64_t) n) return false;
        const uint64_t start = w - (uint64_t) n;
        for (int i = 0; i < n; ++i)
            dst[i] = s.ring[(start + (uint64_t) i) & (kRing - 1)];
        return true;
    }

    void readName (int slot, char* out /* kNameLen */) const
    {
        std::memcpy (out, data_->slots[slot].name, kNameLen);
        out[kNameLen - 1] = 0;
    }

private:
    HubData* data_ = nullptr;
   #if defined(_WIN32)
    HANDLE handle_ = nullptr;
   #else
    int fd_ = -1;
   #endif

    void open()
    {
        const size_t size = sizeof (HubData);
       #if defined(_WIN32)
        handle_ = CreateFileMappingA (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE,
                                      (DWORD) ((uint64_t) size >> 32), (DWORD) (size & 0xffffffffu),
                                      "Local\\MultiSpectrumHub_v1");
        if (handle_ == nullptr) return;
        void* p = MapViewOfFile (handle_, FILE_MAP_ALL_ACCESS, 0, 0, size);
        if (p == nullptr) { CloseHandle (handle_); handle_ = nullptr; return; }
       #else
        fd_ = shm_open ("/multispectrum_hub_v1", O_CREAT | O_RDWR, 0666);
        if (fd_ < 0) return;
        struct stat st {};
        if (fstat (fd_, &st) == 0 && (size_t) st.st_size < size)
            if (ftruncate (fd_, (off_t) size) != 0) { ::close (fd_); fd_ = -1; return; }
        void* p = mmap (nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
        if (p == MAP_FAILED) { ::close (fd_); fd_ = -1; return; }
       #endif
        auto* d = static_cast<HubData*> (p);
        uint32_t m = d->magic.load();
        if (m == 0) { uint32_t z = 0; d->magic.compare_exchange_strong (z, kMagic); m = d->magic.load(); }
        if (m != kMagic) { unmap (p); return; }   // incompatible version
        data_ = d;
    }

    void unmap (void* p)
    {
       #if defined(_WIN32)
        UnmapViewOfFile (p); CloseHandle (handle_); handle_ = nullptr;
       #else
        munmap (p, sizeof (HubData)); ::close (fd_); fd_ = -1;
       #endif
    }

    void close()
    {
        if (data_ != nullptr) { unmap (data_); data_ = nullptr; }
    }
};
} // namespace msa
