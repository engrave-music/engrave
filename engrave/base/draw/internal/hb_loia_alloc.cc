// HarfBuzz custom allocator bridge routed through loia.alloc.
//
// Each allocation is prefixed with a default_align-sized header recording the
// total byte count so loia::realloc_bytes and loia::free_bytes always receive
// exact sizes, supporting both system_alloc and strict sized custom allocators
// under -nostdlib++ and ASan.

import loia.alloc;
import loia.core;

namespace {

struct alignas(loia::default_align) AllocHeader {
    loia::usize total_bytes;
};

static_assert(sizeof(AllocHeader) == loia::default_align);
static_assert(alignof(AllocHeader) == loia::default_align);

loia::Atomic<loia::u64> allocation_count{0};

constexpr loia::usize max_payload = (~loia::usize(0)) - sizeof(AllocHeader);

} // namespace

namespace engrave::base::draw {

loia::u64 hb_allocation_count() noexcept { return allocation_count.load(loia::MemoryOrder::Relaxed); }

} // namespace engrave::base::draw

extern "C" {

void *hb_malloc_impl(loia::usize size) {
    allocation_count.fetch_add(1, loia::MemoryOrder::Relaxed);
    if (size > max_payload) {
        return nullptr;
    }
    // Reserve at least 1 payload byte so the returned pointer (hdr + 1) lies
    // strictly inside the underlying allocation; LeakSanitizer treats a
    // one-past-the-end pointer (total == sizeof(AllocHeader)) as unreachable.
    const loia::usize alloc_payload = size == 0 ? 1 : size;
    const loia::usize total = sizeof(AllocHeader) + alloc_payload;
    void *raw = loia::alloc_bytes(total, loia::default_align);
    if (raw == nullptr) {
        return nullptr;
    }
    auto *hdr = static_cast<AllocHeader *>(raw);
    hdr->total_bytes = total;
    return hdr + 1;
}

void *hb_calloc_impl(loia::usize nmemb, loia::usize size) {
    if (nmemb != 0 && size > max_payload / nmemb) {
        return nullptr;
    }
    const loia::usize payload = nmemb * size;
    void *ptr = hb_malloc_impl(payload);
    if (ptr != nullptr) {
        loia::mem_set(ptr, 0, payload == 0 ? 1 : payload);
    }
    return ptr;
}

void *hb_realloc_impl(void *ptr, loia::usize size) {
    if (ptr == nullptr) {
        return hb_malloc_impl(size);
    }
    auto *old_hdr = static_cast<AllocHeader *>(ptr) - 1;
    const loia::usize old_total = old_hdr->total_bytes;
    if (size == 0) {
        loia::free_bytes(old_hdr, old_total, loia::default_align);
        return nullptr;
    }
    if (size > max_payload) {
        return nullptr;
    }
    const loia::usize new_total = sizeof(AllocHeader) + size;
    void *raw = loia::realloc_bytes(old_hdr, old_total, new_total, loia::default_align);
    if (raw == nullptr) {
        return nullptr;
    }
    auto *new_hdr = static_cast<AllocHeader *>(raw);
    new_hdr->total_bytes = new_total;
    return new_hdr + 1;
}

void hb_free_impl(void *ptr) {
    if (ptr == nullptr) {
        return;
    }
    auto *hdr = static_cast<AllocHeader *>(ptr) - 1;
    loia::free_bytes(hdr, hdr->total_bytes, loia::default_align);
}

} // extern "C"
