// SPDX-License-Identifier: GPL-3.0-only
// Native runtime font services and retained asset storage.

module;

#include <zlib.h>

module engrave.api.internal;

import loia;
import engrave.base;
import engrave.draw;
import engrave.fs;

namespace engrave::runtime {
namespace {
namespace efs = engrave::fs;

struct SoundFontRecord {
    RuntimeSoundFontInfo info;
    loia::u64 size = 0;
    bool managed = false;
    bool retired = false;
    bool budgeted = true;

    bool remove() const {
        const auto directory = efs::parent_path(info.path);
        if (efs::is_symlink(directory) || efs::is_symlink(info.path)) return false;
        if (managed && efs::is_regular_file(info.path)) loia::ignore = efs::set_read_only(info.path, false);
        if (!efs::remove(info.path).is_ok()) return false;
        if (managed) loia::ignore = efs::remove(directory); // only if empty
        return true;
    }
};

struct FontRecord {
    RuntimeFontInfo info;
    engrave::base::draw::FontDataKey key;
    loia::Arc<const loia::Vec<loia::u8>> bytes;
};
} // namespace

struct RuntimeCacheStore {
    loia::Vec<SoundFontRecord> retained_sound_fonts;
    loia::Vec<SoundFontRecord> pending_sound_fonts;
    loia::Vec<loia::String> font_paths;
    loia::u64 next_sound_font_id = 1;

    bool leased() const { return leases_ != 0; }

    explicit RuntimeCacheStore(loia::String root) : root_(loia::move(root)) {}

    loia::Expected<void, loia::String> ensure_directory() {
        if (owned_) return {};
        loia::String base_dir = root_;
        if (base_dir.empty()) {
            auto temp = engrave::fs::temp_directory_path();
            if (!temp || temp->empty()) {
                return loia::Unexpected(loia::String("Failed to resolve the temporary directory for runtime fonts"));
            }
            base_dir = loia::move(*temp);
        }

        auto rng = loia::Xoshiro256::from_os().value_or(loia::Xoshiro256(reinterpret_cast<loia::usize>(this)));
        for (int attempt = 0; attempt < 64; ++attempt) {
            static loia::Atomic<loia::u64> sequence{0};
            const loia::String name = loia::format("musescore-runtime-fonts-{}-{}-{}", rng.next_u32(), rng.next_u32(),
                                                   sequence.fetch_add(1, loia::MemoryOrder::Relaxed));
            const loia::String candidate = engrave::fs::join(base_dir, name);

            auto created = engrave::fs::create_directory(candidate);
            if (!created.is_ok()) {
                return loia::Unexpected(
                    loia::format("Failed to create runtime font cache directory '{}': {}", candidate, created.error().message));
            }
            if (!*created) {
                continue; // Never adopt a pre-existing path; try fresh randomness.
            }

            auto absolute = engrave::fs::absolute(candidate);
            if (!absolute || absolute->empty() || !engrave::fs::is_absolute(*absolute)) {
                loia::ignore = engrave::fs::remove(candidate);
                return loia::Unexpected(loia::String("Failed to resolve the runtime font cache directory path"));
            }

            dir_ = loia::move(*absolute);
            owned_ = true;
            return {};
        }

        return loia::Unexpected(loia::String("Failed to create a unique runtime font cache directory"));
    }

    ~RuntimeCacheStore() noexcept { loia::ignore = clear(); }

    loia::Expected<void, loia::String> clear() {
        if (!owned_) return {};
        // The last lease may outlive RuntimeAssets. Only unlink files that this
        // store created, never walk a cache tree containing foreign entries.
        if (efs::is_symlink(dir_)) return loia::Unexpected(loia::String("Runtime cache directory was replaced"));
        for (const auto &font : pending_sound_fonts) font.remove();
        for (const auto &font : retained_sound_fonts) font.remove();
        for (const auto &path : font_paths) loia::ignore = efs::remove(path);
        if (auto removed = efs::remove(dir_); !removed.is_ok()) {
            return loia::Unexpected(loia::format("Failed to remove the owned runtime resource cache: {}", removed.error().message));
        }
        owned_ = false;
        dir_.clear();
        return {};
    }

    void retain() { ++leases_; }

    void release() noexcept {
        if (--leases_ == 0 && shutdown_pending_) {
            if (auto cleared = clear(); !cleared) {
                loia::eprintln("Runtime resource cleanup: {}", cleared.error());
            }
        }
    }

    loia::Expected<void, loia::String> shutdown() {
        shutdown_pending_ = true;
        if (leases_ == 0) return clear();
        return {};
    }

    RuntimeCacheStore(const RuntimeCacheStore &) = delete;
    RuntimeCacheStore &operator=(const RuntimeCacheStore &) = delete;
    RuntimeCacheStore(RuntimeCacheStore &&) = delete;
    RuntimeCacheStore &operator=(RuntimeCacheStore &&) = delete;

    loia::Expected<loia::StrView, loia::String> dir() {
        if (auto ensured = ensure_directory(); !ensured) return loia::Unexpected(loia::move(ensured.error()));
        return dir_.view();
    }

private:
    loia::String root_;
    loia::String dir_;
    bool owned_ = false;
    loia::usize leases_ = 0;
    bool shutdown_pending_ = false;
};

struct RuntimeResourceLease {
    explicit RuntimeResourceLease(loia::Arc<RuntimeCacheStore> cache) : cache_(loia::move(cache)) { cache_->retain(); }

    ~RuntimeResourceLease() noexcept { cache_->release(); }

    RuntimeResourceLease(const RuntimeResourceLease &) = delete;
    RuntimeResourceLease &operator=(const RuntimeResourceLease &) = delete;

private:
    loia::Arc<RuntimeCacheStore> cache_;
};

namespace {

namespace draw = engrave::base::draw;

constexpr loia::u64 k_max_font_file_bytes = 64ull * 1024ull * 1024ull;
constexpr loia::u64 k_max_sound_font_file_bytes = 128ull * 1024ull * 1024ull;
constexpr loia::usize k_max_retained_fonts = 32;
constexpr loia::usize k_max_retained_sound_fonts = 32;
constexpr loia::usize k_max_retained_bytes = 256ull * 1024ull * 1024ull;

struct TempFileGuard {
    explicit TempFileGuard(loia::String path) : path_(loia::move(path)) {}

    ~TempFileGuard() {
        if (committed_ || path_.empty()) {
            return;
        }
        loia::ignore = efs::remove(path_);
    }

    TempFileGuard(const TempFileGuard &) = delete;
    TempFileGuard &operator=(const TempFileGuard &) = delete;

    void commit() noexcept { committed_ = true; }

private:
    loia::String path_;
    bool committed_ = false;
};

loia::Expected<loia::Vec<loia::u8>, loia::String> read_resource_file(loia::StrView input_source_path, loia::u64 limit, loia::StrView kind) {
    if (input_source_path.empty() || input_source_path.contains('\0')) {
        return loia::Unexpected(loia::format("{} path is empty or contains NUL", kind));
    }

    if (!efs::is_regular_file(input_source_path)) {
        return loia::Unexpected(loia::format("{} path is not a regular file: {}", kind, input_source_path));
    }

    auto size = efs::file_size(input_source_path);
    if (!size) {
        return loia::Unexpected(loia::format("Failed to read {} file size: {}", kind, input_source_path));
    }
    if (*size == 0 || *size > limit) {
        return loia::Unexpected(loia::format("{} file is empty or exceeds {} bytes: {}", kind, limit, input_source_path));
    }

    auto file = efs::File::open(input_source_path, efs::OpenMode::Read);
    if (!file) {
        return loia::Unexpected(loia::format("Failed to open {} file: {}", kind, input_source_path));
    }

    loia::Vec<loia::u8> bytes(static_cast<loia::usize>(*size));
    loia::usize total = 0;
    while (total < bytes.size()) {
        const loia::Span<loia::u8> slice(bytes.data() + total, bytes.size() - total);
        auto n = file->read(slice);
        if (!n || *n == 0) {
            return loia::Unexpected(loia::format("Failed to read the complete {} file: {}", kind, input_source_path));
        }
        total += *n;
    }
    loia::u8 extra = 0;
    auto trailing = file->read(loia::Span<loia::u8>(&extra, 1));
    if (!trailing || *trailing != 0) {
        return loia::Unexpected(loia::format("Failed to read the complete {} file: {}", kind, input_source_path));
    }
    return bytes;
}

// Core startup checks only the RIFF container. Full validation belongs to audio.
loia::Expected<void, loia::String> validate_sound_font_header(loia::Span<const loia::u8> bytes, loia::StrView input_source_path) {
    if (bytes.size() < 12 || loia::mem_cmp(bytes.data(), "RIFF", 4) != 0 || loia::mem_cmp(bytes.data() + 8, "sfbk", 4) != 0) {
        return loia::Unexpected(loia::format("Invalid SoundFont file: {}", input_source_path));
    }
    return {};
}

loia::String content_fingerprint(loia::Span<const loia::u8> bytes) {
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, reinterpret_cast<const Bytef *>(bytes.data()), static_cast<uInt>(bytes.size()));
    return loia::format("crc32:{:08x}:{}", static_cast<loia::u32>(crc), bytes.size());
}

constexpr loia::usize k_stream_chunk_bytes = 64u * 1024u;

struct StreamSoundFontSummary {
    loia::u64 size = 0;
    loia::u32 crc = 0;
    loia::String fingerprint;
};

loia::Expected<StreamSoundFontSummary, loia::String> inspect_sound_font_stream(loia::StrView input_source_path, bool enforce_limits) {
    if (input_source_path.empty() || input_source_path.contains('\0')) {
        return loia::Unexpected(loia::String("SoundFont path is empty or contains NUL"));
    }
    if (!efs::is_regular_file(input_source_path)) {
        return loia::Unexpected(loia::format("SoundFont path is not a regular file: {}", input_source_path));
    }
    auto size = efs::file_size(input_source_path);
    if (!size) {
        return loia::Unexpected(loia::format("Failed to read SoundFont file size: {}", input_source_path));
    }
    if (*size == 0 || (enforce_limits && *size > k_max_sound_font_file_bytes)) {
        return loia::Unexpected(
            loia::format("SoundFont file is empty or exceeds {} bytes: {}", k_max_sound_font_file_bytes, input_source_path));
    }
    auto file = efs::File::open(input_source_path, efs::OpenMode::Read);
    if (!file) {
        return loia::Unexpected(loia::format("Failed to open SoundFont file: {}", input_source_path));
    }

    loia::Vec<loia::u8> buffer(k_stream_chunk_bytes);
    loia::Array<loia::u8, 12> header{};
    loia::usize header_bytes = 0;
    loia::u64 total = 0;
    uLong crc = crc32(0L, Z_NULL, 0);
    while (total < *size) {
        const loia::usize want = static_cast<loia::usize>(loia::min<loia::u64>(buffer.size(), *size - total));
        auto n = file->read(loia::Span<loia::u8>(buffer.data(), want));
        if (!n || *n == 0) {
            return loia::Unexpected(loia::format("Failed to read the complete SoundFont file: {}", input_source_path));
        }
        if (header_bytes < header.size()) {
            const loia::usize copy_n = loia::min<loia::usize>(header.size() - header_bytes, *n);
            loia::mem_copy(header.data() + header_bytes, buffer.data(), copy_n);
            header_bytes += copy_n;
        }
        crc = crc32(crc, reinterpret_cast<const Bytef *>(buffer.data()), static_cast<uInt>(*n));
        total += *n;
    }
    loia::u8 extra = 0;
    auto trailing = file->read(loia::Span<loia::u8>(&extra, 1));
    if (!trailing || *trailing != 0) {
        return loia::Unexpected(loia::format("Failed to read the complete SoundFont file: {}", input_source_path));
    }
    if (auto valid = validate_sound_font_header(loia::Span<const loia::u8>(header.data(), header_bytes), input_source_path); !valid) {
        return loia::Unexpected(loia::move(valid.error()));
    }
    const auto crc_u32 = static_cast<loia::u32>(crc);
    return StreamSoundFontSummary{total, crc_u32, loia::format("crc32:{:08x}:{}", crc_u32, total)};
}

bool files_equal_stream(loia::StrView path_a, loia::StrView path_b, loia::u64 expected_size) {
    if (!efs::is_regular_file(path_a) || !efs::is_regular_file(path_b)) return false;
    const auto size_a = efs::file_size(path_a);
    const auto size_b = efs::file_size(path_b);
    if (!size_a || !size_b || *size_a != expected_size || *size_b != expected_size) return false;
    auto file_a = efs::File::open(path_a, efs::OpenMode::Read);
    auto file_b = efs::File::open(path_b, efs::OpenMode::Read);
    if (!file_a || !file_b) return false;

    loia::Vec<loia::u8> buf_a(k_stream_chunk_bytes);
    loia::Vec<loia::u8> buf_b(k_stream_chunk_bytes);
    loia::u64 remaining = expected_size;
    while (remaining > 0) {
        const loia::usize want = static_cast<loia::usize>(loia::min<loia::u64>(buf_a.size(), remaining));
        loia::usize got_a = 0;
        while (got_a < want) {
            auto n = file_a->read(loia::Span<loia::u8>(buf_a.data() + got_a, want - got_a));
            if (!n || *n == 0) return false;
            got_a += *n;
        }
        loia::usize got_b = 0;
        while (got_b < want) {
            auto n = file_b->read(loia::Span<loia::u8>(buf_b.data() + got_b, want - got_b));
            if (!n || *n == 0) return false;
            got_b += *n;
        }
        if (loia::mem_cmp(buf_a.data(), buf_b.data(), want) != 0) return false;
        remaining -= want;
    }
    loia::u8 extra = 0;
    auto tail_a = file_a->read(loia::Span<loia::u8>(&extra, 1));
    auto tail_b = file_b->read(loia::Span<loia::u8>(&extra, 1));
    return tail_a && *tail_a == 0 && tail_b && *tail_b == 0;
}

loia::Expected<void, loia::String> copy_sound_font_stream(loia::StrView source_path, loia::StrView destination, loia::u64 expected_size,
                                                          loia::u32 expected_crc) {
    auto src = efs::File::open(source_path, efs::OpenMode::Read);
    if (!src) return loia::Unexpected(loia::format("Failed to open SoundFont file: {}", source_path));
    auto dst = efs::File::open(destination, efs::OpenMode::CreateNew);
    if (!dst) return loia::Unexpected(loia::String("Failed to create retained SoundFont"));

    loia::Vec<loia::u8> buffer(k_stream_chunk_bytes);
    loia::u64 total = 0;
    uLong crc = crc32(0L, Z_NULL, 0);
    while (total < expected_size) {
        const loia::usize want = static_cast<loia::usize>(loia::min<loia::u64>(buffer.size(), expected_size - total));
        auto n = src->read(loia::Span<loia::u8>(buffer.data(), want));
        if (!n || *n == 0) {
            return loia::Unexpected(loia::format("Failed to read the complete SoundFont file: {}", source_path));
        }
        const loia::Span<const loia::u8> chunk(buffer.data(), *n);
        if (!dst->write_all(chunk)) {
            return loia::Unexpected(loia::String("Failed to write or protect retained SoundFont"));
        }
        crc = crc32(crc, reinterpret_cast<const Bytef *>(buffer.data()), static_cast<uInt>(*n));
        total += *n;
    }
    loia::u8 extra = 0;
    auto trailing = src->read(loia::Span<loia::u8>(&extra, 1));
    if (!trailing || *trailing != 0 || static_cast<loia::u32>(crc) != expected_crc) {
        return loia::Unexpected(loia::format("SoundFont file changed during staging: {}", source_path));
    }
    if (!dst->close()) {
        return loia::Unexpected(loia::String("Failed to write or protect retained SoundFont"));
    }
    return {};
}

} // namespace

struct RuntimeAssets::Impl {
    loia::ThreadId owner = loia::this_thread::id();
    bool installed = true;
    loia::Optional<loia::Arc<RuntimeCacheStore>> cache_store;
    loia::Optional<loia::Box<draw::FontRegistry>> registry;
    loia::Vec<FontRecord> retained_fonts;
    loia::Vec<FontRecord> active_fonts;
    loia::Optional<loia::Box<draw::CairoFontCache>> cairo_fonts;
    loia::Optional<loia::Box<draw::FontEngine>> engine;
    int next_font_id = 1;

    void check_owner() const noexcept {
        if (!installed) {
            loia::panic("Runtime font services are not installed");
        }
        if (loia::this_thread::id() != owner) {
            loia::panic("Runtime font services called from a non-owner thread");
        }
    }

    loia::u64 retained_resource_bytes() const {
        loia::u64 result = 0;
        for (const auto &font : retained_fonts) result += font.bytes->size();
        for (const auto &font : (*cache_store)->retained_sound_fonts) {
            if (font.budgeted) result += font.size;
        }
        for (const auto &font : (*cache_store)->pending_sound_fonts) {
            if (font.budgeted) result += font.size;
        }
        return result;
    }

    loia::usize budgeted_sound_font_count() const {
        loia::usize count = 0;
        for (const auto &font : (*cache_store)->retained_sound_fonts) {
            if (font.budgeted) ++count;
        }
        for (const auto &font : (*cache_store)->pending_sound_fonts) {
            if (font.budgeted) ++count;
        }
        return count;
    }

    RuntimeFontInfo reactivate_retained(const FontRecord &retained);
};

RuntimeFontInfo RuntimeAssets::Impl::reactivate_retained(const FontRecord &retained) {
    RuntimeFontInfo result = retained.info;

    loia::usize index = active_fonts.size();
    bool already_active = false;
    for (loia::usize i = 0; i < active_fonts.size(); ++i) {
        if (active_fonts[i].key == retained.key) {
            index = i;
            already_active = active_fonts[i].info.id == retained.info.id;
            break;
        }
    }

    if (already_active) {
        return result;
    }

    if (index < active_fonts.size()) {
        active_fonts[index] = retained;
    } else {
        active_fonts.push_back(retained);
    }

    (*registry)->set_runtime_font(retained.key, retained.bytes);
    return result;
}

RuntimeAssets::RuntimeAssets(loia::StrView cache_root) : impl_(loia::make_box<Impl>()) {
    if (!cache_root.empty()) {
        loia::ignore = efs::create_directories(cache_root);
    }
    impl_->cache_store = loia::make_arc<RuntimeCacheStore>(loia::String(cache_root));
    impl_->registry = loia::make_box<draw::FontRegistry>();
    impl_->cairo_fonts = loia::make_box<draw::CairoFontCache>(**impl_->registry);
    impl_->engine = loia::make_box<draw::FontEngine>(**impl_->registry);
}

RuntimeAssets::~RuntimeAssets() {
    if (!impl_->installed) return;
    if (auto closed = shutdown(); !closed) {
        loia::eprintln("Runtime resource cleanup: {}", closed.error());
    }
}

draw::FontRegistry &RuntimeAssets::fonts_database() { return **impl_->registry; }

draw::FontEngine &RuntimeAssets::font_engine() { return **impl_->engine; }

draw::CairoFontCache &RuntimeAssets::cairo_fonts() { return **impl_->cairo_fonts; }

loia::Expected<void, loia::String> RuntimeAssets::shutdown() {
    if (!impl_->installed) return {};
    impl_->check_owner();
    // Release the face caches and retained files explicitly; leases keep the
    // cache directory until the last one is released.
    impl_->cairo_fonts.reset();
    if (impl_->engine) {
        (*impl_->engine)->clear_loaded_faces();
    }
    if (auto cleared = (*impl_->cache_store)->shutdown(); !cleared) {
        return cleared;
    }
    impl_->retained_fonts.clear();
    impl_->active_fonts.clear();
    impl_->installed = false;
    return {};
}

loia::Optional<loia::Arc<const RuntimeResourceLease>> RuntimeAssets::retain() {
    impl_->check_owner();
    return loia::make_arc<RuntimeResourceLease>(*impl_->cache_store);
}

loia::Expected<RuntimeFontInfo, loia::String> RuntimeAssets::add_font(loia::StrView source_path) {
    auto staged = stage_font(source_path);
    if (!staged) return staged;
    return impl_->reactivate_retained(impl_->retained_fonts[staged->id - 1]);
}

loia::Expected<loia::Vec<RuntimeFontInfo>, loia::String> RuntimeAssets::add_fonts(loia::Span<const loia::String> files) {
    auto &d = *impl_;
    const auto before = d.retained_fonts.size();
    loia::Vec<RuntimeFontInfo> staged;
    for (const auto &file : files) {
        auto font = stage_font(file);
        if (!font) {
            while (d.retained_fonts.size() > before) {
                loia::ignore = efs::remove(d.retained_fonts.back().info.path);
                (*d.cache_store)->font_paths.pop_back();
                d.retained_fonts.pop_back();
                --d.next_font_id;
            }
            return loia::Unexpected(loia::move(font.error()));
        }
        staged.push_back(loia::move(*font));
    }
    for (const auto &font : staged) d.reactivate_retained(d.retained_fonts[font.id - 1]);
    return staged;
}

loia::Expected<RuntimeFontInfo, loia::String> RuntimeAssets::stage_font(loia::StrView source_path) {
    Impl &d = *impl_;
    d.check_owner();

    auto loaded_bytes = read_resource_file(source_path, ::engrave::runtime::k_max_font_file_bytes, "Font");
    if (!loaded_bytes) return loia::Unexpected(loia::move(loaded_bytes.error()));
    loia::Vec<loia::u8> bytes = loia::move(*loaded_bytes);

    for (const FontRecord &retained : d.retained_fonts) {
        if (retained.bytes->size() == bytes.size() && loia::mem_cmp(retained.bytes->data(), bytes.data(), bytes.size()) == 0) {
            return retained.info;
        }
    }

    auto parsed_result = draw::inspect_font_bytes(bytes, source_path);
    if (!parsed_result) return loia::Unexpected(loia::move(parsed_result.error()));
    const draw::ParsedFontMeta &parsed = *parsed_result;

    const loia::usize retained_bytes = d.retained_resource_bytes();
    if (d.retained_fonts.size() >= ::engrave::runtime::k_max_retained_fonts) {
        return loia::Unexpected(loia::String("Maximum number of retained runtime fonts (32) exceeded"));
    }
    if (bytes.size() > ::engrave::runtime::k_max_retained_bytes ||
        retained_bytes > ::engrave::runtime::k_max_retained_bytes - bytes.size()) {
        return loia::Unexpected(loia::String("Retained runtime resource bytes exceed the 256 MiB limit"));
    }

    const engrave::base::draw::FontDataKey key(engrave::base::draw::Font::FontFamily(engrave::base::text_ops::from_utf8(parsed.family)),
                                               parsed.bold, parsed.italic);

    // Non-cryptographic content identity only; this is not a security hash.
    const loia::String content_hash_value = content_fingerprint(bytes);

    const int font_id = d.next_font_id;
    static loia::Atomic<loia::u64> file_sequence{0};
    const loia::String file_name = loia::format("font_{}_{}.ttf", font_id, file_sequence.fetch_add(1, loia::MemoryOrder::Relaxed));
    auto cache_dir = (*d.cache_store)->dir();
    if (!cache_dir) return loia::Unexpected(loia::move(cache_dir.error()));
    const loia::String destination = efs::join(*cache_dir, file_name);
    auto file = efs::File::open(destination, efs::OpenMode::CreateNew);
    if (!file) return loia::Unexpected(loia::format("Failed to create cached runtime font: {}", destination));
    TempFileGuard cache_file_guard(destination);
    auto wrote = file->write_all(bytes);
    auto closed = file->close();
    if (!wrote || !closed) {
        return loia::Unexpected(loia::format("Failed to write cached runtime font: {}", destination));
    }

    auto absolute_destination = efs::absolute(destination);
    if (!absolute_destination || absolute_destination->empty() || !efs::is_absolute(*absolute_destination)) {
        return loia::Unexpected(loia::String("Failed to resolve the cached runtime font path"));
    }
    const loia::String retained_path = loia::move(*absolute_destination);

    auto shared_bytes = loia::make_arc<const loia::Vec<loia::u8>>(loia::move(bytes));

    FontRecord record{
        .info =
            RuntimeFontInfo{
                .id = font_id,
                .family = parsed.family,
                .bold = parsed.bold,
                .italic = parsed.italic,
                .path = retained_path,
                .content_hash = content_hash_value,
            },
        .key = key,
        .bytes = loia::move(shared_bytes),
    };

    d.retained_fonts.push_back(record);
    d.next_font_id = font_id + 1;
    (*d.cache_store)->font_paths.push_back(retained_path);
    cache_file_guard.commit();
    return record.info;
}

loia::Vec<RuntimeFontInfo> RuntimeAssets::fonts() const {
    const Impl &d = *impl_;
    d.check_owner();

    loia::Vec<RuntimeFontInfo> result;
    result.reserve(d.active_fonts.size());
    for (const FontRecord &record : d.active_fonts) {
        result.push_back(record.info);
    }
    return result;
}

loia::Expected<RuntimeSoundFontInfo, loia::String> RuntimeAssets::stage_sound_font(loia::StrView source_path, bool managed,
                                                                                   bool enforce_limits) {
    Impl &d = *impl_;
    d.check_owner();
    auto summary_res = inspect_sound_font_stream(source_path, enforce_limits);
    if (!summary_res) return loia::Unexpected(loia::move(summary_res.error()));
    const StreamSoundFontSummary &summary = *summary_res;
    auto &store = **d.cache_store;
    const auto basename = efs::filename(source_path);
    loia::u64 content_id = 0;
    const loia::Vec<SoundFontRecord> *batches[] = {&store.retained_sound_fonts, &store.pending_sound_fonts};
    for (const auto *records : batches) {
        for (const auto &record : *records) {
            const auto &info = record.info;
            if (record.size != summary.size || info.content_hash != summary.fingerprint) continue;
            const bool same_file_name = managed == record.managed && (!managed || efs::filename(info.path) == basename);
            if (content_id && !same_file_name) continue;
            // A missing former selection cannot satisfy a new request, even if
            // the caller supplied the same bytes. Rollback checks it separately.
            if (!files_equal_stream(source_path, info.path, summary.size)) continue;
            content_id = info.content_id;
            if (same_file_name) return info;
        }
    }
    if (enforce_limits) {
        if (d.budgeted_sound_font_count() >= ::engrave::runtime::k_max_retained_sound_fonts) {
            return loia::Unexpected(loia::String("Maximum number of retained SoundFonts (32) exceeded"));
        }
        if (summary.size > ::engrave::runtime::k_max_retained_bytes ||
            d.retained_resource_bytes() > ::engrave::runtime::k_max_retained_bytes - summary.size) {
            return loia::Unexpected(loia::String("Retained runtime resource bytes exceed the 256 MiB limit"));
        }
    }
    auto cache_dir = store.dir();
    if (!cache_dir) return loia::Unexpected(loia::move(cache_dir.error()));
    const auto id = store.next_sound_font_id++;
    loia::String directory;
    loia::String destination;
    if (managed) {
        directory = efs::join(*cache_dir, loia::format("sf_{}", id));
        auto created = efs::create_directory(directory);
        if (!created.is_ok() || !*created) return loia::Unexpected(loia::String("Failed to create private SoundFont directory"));
        destination = efs::join(directory, basename);
    } else {
        const auto ext = efs::extension(source_path);
        const bool sf3 = ext.size() == 4 && (ext[1] == 's' || ext[1] == 'S') && (ext[2] == 'f' || ext[2] == 'F') && ext[3] == '3';
        destination = efs::join(*cache_dir, loia::format("soundfont_{}{}", id - 1, sf3 ? ".sf3" : ".sf2"));
    }

    SoundFontRecord record{
        {destination, summary.fingerprint, id, content_id ? content_id : id}, summary.size, managed, false, enforce_limits};
    auto copied = copy_sound_font_stream(source_path, destination, summary.size, summary.crc);
    if (!copied || (managed && !efs::set_read_only(destination, true))) {
        record.remove();
        if (managed) loia::ignore = efs::remove(directory);
        return loia::Unexpected(copied ? loia::String("Failed to write or protect retained SoundFont") : loia::move(copied.error()));
    }
    store.pending_sound_fonts.push_back(record);
    return record.info;
}

void RuntimeAssets::publish_sound_fonts() {
    impl_->check_owner();
    auto &store = **impl_->cache_store;
    for (auto &record : store.pending_sound_fonts) store.retained_sound_fonts.push_back(loia::move(record));
    store.pending_sound_fonts.clear();
}

void RuntimeAssets::discard_sound_fonts() {
    impl_->check_owner();
    auto &store = **impl_->cache_store;
    for (const auto &record : store.pending_sound_fonts) record.remove();
    store.pending_sound_fonts.clear();
}

void RuntimeAssets::select_sound_fonts(loia::FnRef<bool(loia::u64)> selected) {
    impl_->check_owner();
    // Retirement lives on the retained record, so A -> B -> A cancels A's
    // retirement and both count against the budget until physically removed.
    for (auto &record : (*impl_->cache_store)->retained_sound_fonts) {
        if (record.managed) record.retired = !selected(record.info.id);
    }
}

void RuntimeAssets::drain_sound_fonts(loia::FnRef<bool(loia::u64, loia::StrView)> evict) {
    impl_->check_owner();
    auto &store = **impl_->cache_store;
    if (store.leased()) return;
    loia::ignore = store.retained_sound_fonts.erase_if(
        [&](const SoundFontRecord &record) { return record.retired && evict(record.info.id, record.info.path) && record.remove(); });
}

loia::Expected<RuntimeSoundFontInfo, loia::String> RuntimeAssets::freeze_sound_font(loia::StrView source_path) {
    auto staged = stage_sound_font(source_path, false);
    if (staged) publish_sound_fonts();
    return staged;
}

} // namespace engrave::runtime
