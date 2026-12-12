// SPDX-License-Identifier: GPL-3.0-only
// Native runtime font services and retained asset storage.

module;

#include <ft2build.h>
#include FT_FREETYPE_H
#include <zlib.h>

module muse.draw;

import loia;
import muse.global;
import engrave.fs;

namespace music {
namespace {
namespace efs = engrave::fs;

struct SoundFontRecord {
    RuntimeSoundFontInfo info;
    loia::usize size = 0;
    bool managed = false;
    bool retired = false;

    bool remove() const {
        const auto directory = efs::parent_path(info.path);
        if (efs::is_symlink(directory) || efs::is_symlink(info.path)) return false;
        if (managed && efs::is_regular_file(info.path)) loia::ignore = efs::set_read_only(info.path, false);
        if (!efs::remove(info.path).is_ok()) return false;
        if (managed) loia::ignore = efs::remove(directory); // only if empty
        return true;
    }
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

namespace draw = muse::draw;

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

struct ParsedFont {
    loia::String family;
    bool bold = false;
    bool italic = false;
};

struct FreeTypeLibraryGuard {
    FT_Library library = nullptr;

    ~FreeTypeLibraryGuard() {
        if (library) {
            FT_Done_FreeType(library);
        }
    }
};

struct FreeTypeFaceGuard {
    FT_Face face = nullptr;

    ~FreeTypeFaceGuard() {
        if (face) {
            FT_Done_Face(face);
        }
    }
};

loia::Expected<ParsedFont, loia::String> validate_font(loia::Span<const loia::u8> bytes, loia::StrView input_source_path) {
    FT_Library library = nullptr;
    const FT_Error init_error = FT_Init_FreeType(&library);
    FreeTypeLibraryGuard library_guard{library};
    if (init_error != 0) {
        return loia::Unexpected(loia::format("Failed to initialize FreeType for font validation: {}", input_source_path));
    }

    FT_Face face = nullptr;
    const FT_Error face_error =
        FT_New_Memory_Face(library, reinterpret_cast<const FT_Byte *>(bytes.data()), static_cast<FT_Long>(bytes.size()), 0, &face);
    FreeTypeFaceGuard face_guard{face};
    if (face_error != 0 || !face) {
        return loia::Unexpected(loia::format("FreeType could not parse the font: {}", input_source_path));
    }

    if (face->num_faces != 1) {
        return loia::Unexpected(loia::format("Multi-face font files are not supported: {}", input_source_path));
    }
    if (!FT_IS_SCALABLE(face)) {
        return loia::Unexpected(loia::format("Font is not scalable: {}", input_source_path));
    }
    if (FT_Select_Charmap(face, FT_ENCODING_UNICODE) != 0) {
        return loia::Unexpected(loia::format("Font has no Unicode character map: {}", input_source_path));
    }
    if (!face->family_name || face->family_name[0] == '\0') {
        return loia::Unexpected(loia::format("Font has no family name: {}", input_source_path));
    }

    ParsedFont parsed;
    parsed.family = face->family_name;
    parsed.bold = (face->style_flags & FT_STYLE_FLAG_BOLD) != 0;
    parsed.italic = (face->style_flags & FT_STYLE_FLAG_ITALIC) != 0;
    return parsed;
}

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

loia::Box<draw::FontsEngine> create_engine(music::RuntimeFontsDatabase &database) { return loia::make_box<draw::FontsEngine>(database); }

} // namespace

struct RuntimeAssets::Impl {
    RuntimeFontsOwner owner;
    loia::Optional<loia::Arc<RuntimeCacheStore>> cache_store;
    loia::Optional<loia::Box<RuntimeFontsDatabase>> database;
    loia::Optional<loia::Box<draw::CairoFontCache>> cairo_fonts;
    loia::Optional<loia::Box<RuntimeFontsEngine>> proxy_engine;
    loia::Optional<loia::Box<draw::FontProvider>> provider;
    int next_font_id = 1;
    loia::Vec<FontRecord> retained_fonts;

    loia::usize retained_resource_bytes() const {
        loia::usize result = 0;
        for (const auto &font : retained_fonts) result += font.bytes ? (*font.bytes)->size() : 0;
        for (const auto &font : (*cache_store)->retained_sound_fonts) result += font.size;
        for (const auto &font : (*cache_store)->pending_sound_fonts) result += font.size;
        return result;
    }

    RuntimeFontInfo reactivate_retained(const FontRecord &retained);
};

RuntimeFontInfo RuntimeAssets::Impl::reactivate_retained(const FontRecord &retained) {
    RuntimeFontInfo result = retained.info;

    const loia::Arc<const ActiveTable> current = (*database)->active_table();
    loia::usize index = current->size();
    bool already_active = false;
    for (loia::usize i = 0; i < current->size(); ++i) {
        if ((*current)[i].key == retained.key) {
            index = i;
            already_active = (*current)[i].info.id == retained.info.id;
            break;
        }
    }

    if (already_active) {
        return result;
    }

    auto next = loia::make_arc<ActiveTable>(*current);
    if (index < next->size()) {
        (*next)[index] = retained;
    } else {
        next->push_back(retained);
    }

    auto new_engine = create_engine(**database);

    loia::Arc<const ActiveTable> published = loia::move(next);
    (*proxy_engine)->set_engine(loia::move(new_engine));
    (*database)->publish(published);
    return result;
}

RuntimeAssets::RuntimeAssets(loia::StrView cache_root) : impl_(loia::make_box<Impl>()) {
    if (!cache_root.empty()) {
        loia::ignore = efs::create_directories(cache_root);
    }
    impl_->cache_store = loia::make_arc<RuntimeCacheStore>(loia::String(cache_root));
    impl_->database = loia::make_box<RuntimeFontsDatabase>(loia::make_arc<ActiveTable>());
    impl_->cairo_fonts = loia::make_box<draw::CairoFontCache>(**impl_->database);
    impl_->proxy_engine = loia::make_box<RuntimeFontsEngine>(impl_->owner, *impl_->cache_store, create_engine(**impl_->database));
    impl_->provider = loia::make_box<draw::FontProvider>(**impl_->database, **impl_->proxy_engine);
}

RuntimeAssets::~RuntimeAssets() {
    if (!impl_->owner.installed) return;
    if (auto closed = shutdown(); !closed) {
        loia::eprintln("Runtime resource cleanup: {}", closed.error());
    }
}

music::RuntimeFontsDatabase &RuntimeAssets::fonts_database() { return **impl_->database; }

RuntimeFontsEngine &RuntimeAssets::fonts_engine() { return **impl_->proxy_engine; }

draw::FontProvider &RuntimeAssets::font_provider() { return **impl_->provider; }

draw::CairoFontCache &RuntimeAssets::cairo_fonts() { return **impl_->cairo_fonts; }

loia::Expected<void, loia::String> RuntimeAssets::shutdown() {
    if (!impl_->owner.installed) return {};
    impl_->owner.check();
    // Release the face cache and retained files explicitly; leases keep the
    // cache directory until the last one is released.
    impl_->cairo_fonts.reset();
    (*impl_->proxy_engine)->set_engine(loia::nullopt);
    if (auto cleared = (*impl_->cache_store)->shutdown(); !cleared) {
        return cleared;
    }
    impl_->retained_fonts.clear();
    impl_->owner.installed = false;
    return {};
}

loia::Optional<loia::Arc<const RuntimeResourceLease>> RuntimeAssets::retain() {
    impl_->owner.check();
    return loia::make_arc<RuntimeResourceLease>(*impl_->cache_store);
}

loia::Expected<RuntimeFontInfo, loia::String> RuntimeAssets::add_font(loia::StrView source_path) {
    Impl &d = *impl_;
    d.owner.check();

    auto loaded_bytes = read_resource_file(source_path, ::music::k_max_font_file_bytes, "Font");
    if (!loaded_bytes) return loia::Unexpected(loia::move(loaded_bytes.error()));
    loia::Vec<loia::u8> bytes = loia::move(*loaded_bytes);

    for (const FontRecord &retained : d.retained_fonts) {
        if (retained.bytes && (*retained.bytes)->size() == bytes.size() &&
            loia::mem_cmp((*retained.bytes)->data(), bytes.data(), bytes.size()) == 0) {
            return d.reactivate_retained(retained);
        }
    }

    auto parsed_result = validate_font(bytes, source_path);
    if (!parsed_result) return loia::Unexpected(loia::move(parsed_result.error()));
    const ParsedFont &parsed = *parsed_result;

    const loia::usize retained_bytes = d.retained_resource_bytes();
    if (d.retained_fonts.size() >= ::music::k_max_retained_fonts) {
        return loia::Unexpected(loia::String("Maximum number of retained runtime fonts (32) exceeded"));
    }
    if (bytes.size() > ::music::k_max_retained_bytes || retained_bytes > ::music::k_max_retained_bytes - bytes.size()) {
        return loia::Unexpected(loia::String("Retained runtime resource bytes exceed the 256 MiB limit"));
    }

    const muse::draw::FontDataKey key(muse::draw::Font::FontFamily(muse::text_ops::from_utf8(parsed.family)), parsed.bold, parsed.italic);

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

    FontRecord record;
    record.info.id = font_id;
    record.info.family = parsed.family;
    record.info.bold = parsed.bold;
    record.info.italic = parsed.italic;
    record.info.path = retained_path;
    record.info.content_hash = content_hash_value;
    record.key = key;
    record.bytes = loia::move(shared_bytes);

    const loia::Arc<const ActiveTable> current = (*d.database)->active_table();
    auto next_active = loia::make_arc<ActiveTable>(*current);
    bool replaced = false;
    for (FontRecord &existing : *next_active) {
        if (existing.key == record.key) {
            existing = record;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        next_active->push_back(record);
    }

    loia::Vec<FontRecord> next_retained = d.retained_fonts;
    next_retained.push_back(record);

    RuntimeFontInfo result = record.info;
    auto new_engine = create_engine(**d.database);

    loia::Arc<const ActiveTable> published = loia::move(next_active);
    (*d.proxy_engine)->set_engine(loia::move(new_engine));
    (*d.database)->publish(published);
    d.retained_fonts.swap(next_retained);
    d.next_font_id = font_id + 1;
    (*d.cache_store)->font_paths.push_back(retained_path);
    cache_file_guard.commit();
    return result;
}

loia::Vec<RuntimeFontInfo> RuntimeAssets::fonts() const {
    const Impl &d = *impl_;
    d.owner.check();

    const loia::Arc<const ActiveTable> active = (*d.database)->active_table();
    loia::Vec<RuntimeFontInfo> result;
    result.reserve(active->size());
    for (const FontRecord &record : *active) {
        result.push_back(record.info);
    }
    return result;
}

loia::Expected<RuntimeSoundFontInfo, loia::String> RuntimeAssets::stage_sound_font(loia::StrView source_path, bool managed) {
    Impl &d = *impl_;
    d.owner.check();
    auto loaded_bytes = read_resource_file(source_path, ::music::k_max_sound_font_file_bytes, "SoundFont");
    if (!loaded_bytes) return loia::Unexpected(loia::move(loaded_bytes.error()));
    const loia::Vec<loia::u8> &bytes = *loaded_bytes;
    if (auto valid = validate_sound_font_header(bytes, source_path); !valid) {
        return loia::Unexpected(loia::move(valid.error()));
    }
    const auto fingerprint = content_fingerprint(bytes);
    auto &store = **d.cache_store;
    const auto basename = efs::filename(source_path);
    loia::u64 content_id = 0;
    const loia::Vec<SoundFontRecord> *batches[] = {&store.retained_sound_fonts, &store.pending_sound_fonts};
    for (const auto *records : batches) {
        for (const auto &record : *records) {
            const auto &info = record.info;
            if (record.size != bytes.size() || info.content_hash != fingerprint) continue;
            const bool same_file_name = managed == record.managed && (!managed || efs::filename(info.path) == basename);
            if (content_id && !same_file_name) continue;
            auto existing = read_resource_file(info.path, ::music::k_max_sound_font_file_bytes, "Cached SoundFont");
            // A missing former selection cannot satisfy a new request, even if
            // the caller supplied the same bytes. Rollback checks it separately.
            if (!existing || *existing != bytes) continue;
            content_id = info.content_id;
            if (same_file_name) return info;
        }
    }
    if (store.retained_sound_fonts.size() + store.pending_sound_fonts.size() >= ::music::k_max_retained_sound_fonts) {
        return loia::Unexpected(loia::String("Maximum number of retained SoundFonts (32) exceeded"));
    }
    if (d.retained_resource_bytes() > ::music::k_max_retained_bytes - bytes.size()) {
        return loia::Unexpected(loia::String("Retained runtime resource bytes exceed the 256 MiB limit"));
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

    auto file = efs::File::open(destination, efs::OpenMode::CreateNew);
    if (!file) {
        if (managed) loia::ignore = efs::remove(directory);
        return loia::Unexpected(loia::String("Failed to create retained SoundFont"));
    }
    SoundFontRecord record{{destination, fingerprint, id, content_id ? content_id : id}, bytes.size(), managed};
    auto wrote = file->write_all(bytes);
    auto closed = file->close();
    if (!wrote || !closed || (managed && !efs::set_read_only(destination, true))) {
        record.remove();
        return loia::Unexpected(loia::String("Failed to write or protect retained SoundFont"));
    }
    store.pending_sound_fonts.push_back(record);
    return record.info;
}

void RuntimeAssets::publish_sound_fonts() {
    impl_->owner.check();
    auto &store = **impl_->cache_store;
    for (auto &record : store.pending_sound_fonts) store.retained_sound_fonts.push_back(loia::move(record));
    store.pending_sound_fonts.clear();
}

void RuntimeAssets::discard_sound_fonts() {
    impl_->owner.check();
    auto &store = **impl_->cache_store;
    for (const auto &record : store.pending_sound_fonts) record.remove();
    store.pending_sound_fonts.clear();
}

void RuntimeAssets::select_sound_fonts(loia::FnRef<bool(loia::u64)> selected) {
    impl_->owner.check();
    // Retirement lives on the retained record, so A -> B -> A cancels A's
    // retirement and both count against the budget until physically removed.
    for (auto &record : (*impl_->cache_store)->retained_sound_fonts) {
        if (record.managed) record.retired = !selected(record.info.id);
    }
}

void RuntimeAssets::drain_sound_fonts(loia::FnRef<bool(loia::u64, loia::StrView)> evict) {
    impl_->owner.check();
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

} // namespace music
