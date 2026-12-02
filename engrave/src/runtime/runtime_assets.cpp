// SPDX-License-Identifier: GPL-3.0-only
// Native runtime font services and retained asset storage.
#include "runtime_assets.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>
#include <stdexcept>
#include <system_error>

#include <base/box.h>
#include <base/fmt.h>
#include <base/optional.h>
#include <base/span.h>
#include <base/str_view.h>
#include <base/string.h>
#include <base/traits.h>
#include <base/utility.h>
#include <base/vec.h>
#include <ft2build.h>

#include "engrave/src/render/cairo_font_cache.h"
#include <engrave/fs.h>
#include FT_FREETYPE_H

#include <zlib.h>

#include "draw/internal/fontprovider.h"
#include "draw/internal/fontsdatabase.h"
#include "draw/internal/fontsengine.h"
#include "draw/types/fontstypes.h"
#include "fonts_database.h"
#include "fonts_engine_proxy.h"
#include "global/io/path.h"

namespace music {
namespace {

namespace draw = muse::draw;
namespace efs = engrave::fs;

constexpr base::u64 k_max_font_file_bytes = 64ull * 1024ull * 1024ull;
constexpr base::u64 k_max_sound_font_file_bytes = 128ull * 1024ull * 1024ull;
constexpr base::usize k_max_retained_fonts = 32;
constexpr base::usize k_max_retained_sound_fonts = 32;
constexpr base::usize k_max_retained_bytes = 256ull * 1024ull * 1024ull;

struct CacheStore {
    explicit CacheStore(base::String root) : root_(base::move(root)) {}

    void ensure_directory() {
        if (owned_) return;
        base::String base_dir = root_;
        if (base_dir.empty()) {
            auto temp = efs::temp_directory_path();
            if (!temp || temp->empty()) {
                throw std::runtime_error("Failed to resolve the temporary directory for runtime fonts");
            }
            base_dir = base::move(*temp);
        }

        std::random_device random;
        for (int attempt = 0; attempt < 64; ++attempt) {
            static std::atomic<base::u64> sequence{0};
            const base::String name =
                base::format("musescore-runtime-fonts-{}-{}-{}", random(), random(), sequence.fetch_add(1, std::memory_order_relaxed));
            const base::String candidate = efs::join(base_dir, name);

            auto created = efs::create_directory(candidate);
            if (!created.is_ok()) {
                throw std::runtime_error(
                    base::format("Failed to create runtime font cache directory '{}': {}", candidate, created.error().message).c_str());
            }
            if (!*created) {
                continue; // Never adopt a pre-existing path; try fresh randomness.
            }

            auto absolute = efs::absolute(candidate);
            if (!absolute || absolute->empty() || !efs::is_absolute(*absolute)) {
                base::ignore = efs::remove(candidate);
                throw std::runtime_error("Failed to resolve the runtime font cache directory path");
            }

            dir_ = base::move(*absolute);
            owned_ = true;
            return;
        }

        throw std::runtime_error("Failed to create a unique runtime font cache directory");
    }

    ~CacheStore() {
        if (!owned_ || dir_.empty()) {
            return;
        }
        base::ignore = efs::remove_all(dir_);
    }

    void clear() {
        if (!owned_) return;
        if (auto removed = efs::remove_all(dir_); !removed) {
            throw std::system_error(removed.error().code, "Failed to remove the owned runtime resource cache");
        }
        owned_ = false;
        dir_.clear();
    }

    void retain() { ++leases_; }

    void release() noexcept {
        if (--leases_ == 0 && shutdown_pending_) {
            try {
                clear();
            } catch (const std::exception &error) {
                std::fprintf(stderr, "Runtime resource cleanup: %s\n", error.what());
            }
        }
    }

    void shutdown() {
        shutdown_pending_ = true;
        if (leases_ == 0) clear();
    }

    CacheStore(const CacheStore &) = delete;
    CacheStore &operator=(const CacheStore &) = delete;
    CacheStore(CacheStore &&) = delete;
    CacheStore &operator=(CacheStore &&) = delete;

    const base::String &dir() {
        ensure_directory();
        return dir_;
    }

private:
    base::String root_;
    base::String dir_;
    bool owned_ = false;
    base::usize leases_ = 0;
    bool shutdown_pending_ = false;
};

struct ResourceLease {
    explicit ResourceLease(std::shared_ptr<CacheStore> cache) : cache_(base::move(cache)) { cache_->retain(); }

    ~ResourceLease() { cache_->release(); }

    ResourceLease(const ResourceLease &) = delete;
    ResourceLease &operator=(const ResourceLease &) = delete;

private:
    std::shared_ptr<CacheStore> cache_;
};

struct TempFileGuard {
    explicit TempFileGuard(base::String path) : path_(base::move(path)) {}

    ~TempFileGuard() {
        if (committed_ || path_.empty()) {
            return;
        }
        base::ignore = efs::remove(path_);
    }

    TempFileGuard(const TempFileGuard &) = delete;
    TempFileGuard &operator=(const TempFileGuard &) = delete;

    void commit() noexcept { committed_ = true; }

private:
    base::String path_;
    bool committed_ = false;
};

struct ParsedFont {
    base::String family;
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

ParsedFont validate_font(base::Span<const base::u8> bytes, base::StrView input_source_path) {
    FT_Library library = nullptr;
    const FT_Error init_error = FT_Init_FreeType(&library);
    FreeTypeLibraryGuard library_guard{library};
    if (init_error != 0) {
        throw std::runtime_error(base::format("Failed to initialize FreeType for font validation: {}", input_source_path).c_str());
    }

    FT_Face face = nullptr;
    const FT_Error face_error =
        FT_New_Memory_Face(library, reinterpret_cast<const FT_Byte *>(bytes.data()), static_cast<FT_Long>(bytes.size()), 0, &face);
    FreeTypeFaceGuard face_guard{face};
    if (face_error != 0 || !face) {
        throw std::runtime_error(base::format("FreeType could not parse the font: {}", input_source_path).c_str());
    }

    if (face->num_faces != 1) {
        throw std::runtime_error(base::format("Multi-face font files are not supported: {}", input_source_path).c_str());
    }
    if (!FT_IS_SCALABLE(face)) {
        throw std::runtime_error(base::format("Font is not scalable: {}", input_source_path).c_str());
    }
    if (FT_Select_Charmap(face, FT_ENCODING_UNICODE) != 0) {
        throw std::runtime_error(base::format("Font has no Unicode character map: {}", input_source_path).c_str());
    }
    if (!face->family_name || face->family_name[0] == '\0') {
        throw std::runtime_error(base::format("Font has no family name: {}", input_source_path).c_str());
    }

    ParsedFont parsed;
    parsed.family = face->family_name;
    parsed.bold = (face->style_flags & FT_STYLE_FLAG_BOLD) != 0;
    parsed.italic = (face->style_flags & FT_STYLE_FLAG_ITALIC) != 0;
    return parsed;
}

base::Vec<base::u8> read_resource_file(base::StrView input_source_path, base::u64 limit, base::StrView kind) {
    if (input_source_path.empty() || input_source_path.contains('\0')) {
        throw std::runtime_error(base::format("{} path is empty or contains NUL", kind).c_str());
    }

    if (!efs::is_regular_file(input_source_path)) {
        throw std::runtime_error(base::format("{} path is not a regular file: {}", kind, input_source_path).c_str());
    }

    auto size = efs::file_size(input_source_path);
    if (!size) {
        throw std::runtime_error(base::format("Failed to read {} file size: {}", kind, input_source_path).c_str());
    }
    if (*size == 0 || *size > limit) {
        throw std::runtime_error(base::format("{} file is empty or exceeds {} bytes: {}", kind, limit, input_source_path).c_str());
    }

    auto file = efs::File::open(input_source_path, efs::OpenMode::READ);
    if (!file) {
        throw std::runtime_error(base::format("Failed to open {} file: {}", kind, input_source_path).c_str());
    }

    base::Vec<base::u8> bytes(static_cast<base::usize>(*size));
    base::usize total = 0;
    while (total < bytes.size()) {
        const base::Span<base::u8> slice(bytes.data() + total, bytes.size() - total);
        auto n = file->read(slice);
        if (!n || *n == 0) {
            throw std::runtime_error(base::format("Failed to read the complete {} file: {}", kind, input_source_path).c_str());
        }
        total += *n;
    }
    base::u8 extra = 0;
    auto trailing = file->read(base::Span<base::u8>(&extra, 1));
    if (!trailing || *trailing != 0) {
        throw std::runtime_error(base::format("Failed to read the complete {} file: {}", kind, input_source_path).c_str());
    }
    return bytes;
}

// SoundFont 2/3 files are RIFF containers with form type "sfbk". The host must
// not initialise the audio engine just to validate runtime_set_soundfont, so
// this is a structural check only; the worker's engine parses the font fully.
void validate_sound_font_header(base::Span<const base::u8> bytes, base::StrView input_source_path) {
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "sfbk", 4) != 0) {
        throw std::runtime_error(base::format("Invalid SoundFont file: {}", input_source_path).c_str());
    }
}

struct SoundFontRecord {
    RuntimeSoundFontInfo info;
    base::usize size = 0;
};

base::String content_fingerprint(base::Span<const base::u8> bytes) {
    uLong crc = crc32(0L, Z_NULL, 0);
    crc = crc32(crc, reinterpret_cast<const Bytef *>(bytes.data()), static_cast<uInt>(bytes.size()));
    return base::format("crc32:{:08x}:{}", static_cast<base::u32>(crc), bytes.size());
}

base::Box<draw::FontsEngine> create_engine(music::RuntimeFontsDatabase &database) {
    auto engine = base::make_box<draw::FontsEngine>(database);
    engine->init();
    return engine;
}

} // namespace

struct RuntimeAssets::Impl {
    RuntimeFontsOwner owner;
    std::shared_ptr<CacheStore> cache_store;
    base::Optional<base::Box<RuntimeFontsDatabase>> database;
    base::Optional<base::Box<draw::CairoFontCache>> cairo_fonts;
    base::Optional<base::Box<RuntimeFontsEngine>> proxy_engine;
    base::Optional<base::Box<draw::FontProvider>> provider;
    int next_font_id = 1;
    base::Vec<FontRecord> retained_fonts;
    base::Vec<SoundFontRecord> retained_sound_fonts;

    base::usize retained_resource_bytes() const {
        base::usize result = 0;
        for (const auto &font : retained_fonts) result += font.bytes ? font.bytes->size() : 0;
        for (const auto &font : retained_sound_fonts) result += font.size;
        return result;
    }

    RuntimeFontInfo reactivate_retained(const FontRecord &retained);
};

RuntimeFontInfo RuntimeAssets::Impl::reactivate_retained(const FontRecord &retained) {
    RuntimeFontInfo result = retained.info;

    const std::shared_ptr<const ActiveTable> current = (*database)->active_table();
    base::usize index = current->size();
    bool already_active = false;
    for (base::usize i = 0; i < current->size(); ++i) {
        if ((*current)[i].key == retained.key) {
            index = i;
            already_active = (*current)[i].info.id == retained.info.id;
            break;
        }
    }

    if (already_active) {
        return result;
    }

    auto next = std::make_shared<ActiveTable>(*current);
    if (index < next->size()) {
        (*next)[index] = retained;
    } else {
        next->push_back(retained);
    }

    auto new_engine = create_engine(**database);

    std::shared_ptr<const ActiveTable> published = base::move(next);
    (*proxy_engine)->set_engine(base::move(new_engine));
    (*database)->publish(published);
    return result;
}

RuntimeAssets::RuntimeAssets(base::StrView cache_root) : impl_(base::make_box<Impl>()) {
    if (!cache_root.empty()) {
        base::ignore = efs::create_directories(cache_root);
    }
    impl_->cache_store = std::make_shared<CacheStore>(base::String(cache_root));
    impl_->database = base::make_box<RuntimeFontsDatabase>(std::make_shared<ActiveTable>());
    impl_->cairo_fonts = base::make_box<draw::CairoFontCache>(**impl_->database);
    impl_->proxy_engine = base::make_box<RuntimeFontsEngine>(impl_->owner, impl_->cache_store, create_engine(**impl_->database));
    impl_->provider = base::make_box<draw::FontProvider>(**impl_->database, **impl_->proxy_engine);
}

RuntimeAssets::~RuntimeAssets() {
    if (!impl_->owner.installed) return;
    try {
        shutdown();
    } catch (const std::exception &error) {
        std::fprintf(stderr, "Runtime resource cleanup: %s\n", error.what());
    }
}

music::RuntimeFontsDatabase &RuntimeAssets::fonts_database() { return **impl_->database; }

RuntimeFontsEngine &RuntimeAssets::fonts_engine() { return **impl_->proxy_engine; }

draw::FontProvider &RuntimeAssets::font_provider() { return **impl_->provider; }

draw::CairoFontCache &RuntimeAssets::cairo_fonts() { return **impl_->cairo_fonts; }

void RuntimeAssets::shutdown() {
    if (!impl_->owner.installed) return;
    impl_->owner.check();
    // Release the face cache and retained files explicitly; leases keep the
    // cache directory until the last one is released.
    impl_->cairo_fonts.reset();
    (*impl_->proxy_engine)->set_engine(base::nullopt);
    impl_->cache_store->shutdown();
    impl_->retained_fonts.clear();
    impl_->retained_sound_fonts.clear();
    impl_->owner.installed = false;
}

std::shared_ptr<const void> RuntimeAssets::retain() {
    impl_->owner.check();
    return std::make_shared<ResourceLease>(impl_->cache_store);
}

RuntimeFontInfo RuntimeAssets::add_font(base::StrView source_path) {
    Impl &d = *impl_;
    d.owner.check();

    base::Vec<base::u8> bytes = read_resource_file(source_path, ::music::k_max_font_file_bytes, "Font");

    for (const FontRecord &retained : d.retained_fonts) {
        if (retained.bytes && retained.bytes->size() == bytes.size() &&
            std::memcmp(retained.bytes->const_data(), bytes.data(), bytes.size()) == 0) {
            return d.reactivate_retained(retained);
        }
    }

    const ParsedFont parsed = validate_font(bytes, source_path);

    const base::usize retained_bytes = d.retained_resource_bytes();
    if (d.retained_fonts.size() >= ::music::k_max_retained_fonts) {
        throw std::runtime_error("Maximum number of retained runtime fonts (32) exceeded");
    }
    if (bytes.size() > ::music::k_max_retained_bytes || retained_bytes > ::music::k_max_retained_bytes - bytes.size()) {
        throw std::runtime_error("Retained runtime resource bytes exceed the 256 MiB limit");
    }

    const muse::draw::FontDataKey key(muse::draw::Font::FontFamily(muse::String::from_utf8(parsed.family)), parsed.bold, parsed.italic);

    // Non-cryptographic content identity only; this is not a security hash.
    const base::String content_hash_value = content_fingerprint(bytes);

    const int font_id = d.next_font_id;
    static std::atomic<base::u64> file_sequence{0};
    const base::String file_name = base::format("font_{}_{}.ttf", font_id, file_sequence.fetch_add(1, std::memory_order_relaxed));
    const base::String destination = efs::join(d.cache_store->dir(), file_name);
    TempFileGuard cache_file_guard(destination);

    if (auto wrote = efs::write_file_bytes(destination, bytes); !wrote) {
        throw std::runtime_error(base::format("Failed to write cached runtime font: {}", destination).c_str());
    }

    auto absolute_destination = efs::absolute(destination);
    if (!absolute_destination || absolute_destination->empty() || !efs::is_absolute(*absolute_destination)) {
        throw std::runtime_error("Failed to resolve the cached runtime font path");
    }
    const base::String retained_path = base::move(*absolute_destination);

    std::shared_ptr<const muse::ByteArray> shared_bytes = std::make_shared<muse::ByteArray>(bytes.data(), bytes.size());

    FontRecord record;
    record.info.id = font_id;
    record.info.family = parsed.family;
    record.info.bold = parsed.bold;
    record.info.italic = parsed.italic;
    record.info.path = retained_path;
    record.info.content_hash = content_hash_value;
    record.key = key;
    record.bytes = base::move(shared_bytes);

    const std::shared_ptr<const ActiveTable> current = (*d.database)->active_table();
    auto next_active = std::make_shared<ActiveTable>(*current);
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

    base::Vec<FontRecord> next_retained = d.retained_fonts;
    next_retained.push_back(record);

    RuntimeFontInfo result = record.info;
    auto new_engine = create_engine(**d.database);

    std::shared_ptr<const ActiveTable> published = base::move(next_active);
    (*d.proxy_engine)->set_engine(base::move(new_engine));
    (*d.database)->publish(published);
    d.retained_fonts.swap(next_retained);
    d.next_font_id = font_id + 1;
    cache_file_guard.commit();
    return result;
}

base::Vec<RuntimeFontInfo> RuntimeAssets::fonts() const {
    const Impl &d = *impl_;
    d.owner.check();

    const std::shared_ptr<const ActiveTable> active = (*d.database)->active_table();
    base::Vec<RuntimeFontInfo> result;
    result.reserve(active->size());
    for (const FontRecord &record : *active) {
        result.push_back(record.info);
    }
    return result;
}

RuntimeSoundFontInfo RuntimeAssets::freeze_sound_font(base::StrView source_path) {
    Impl &d = *impl_;
    d.owner.check();
    const auto bytes = read_resource_file(source_path, ::music::k_max_sound_font_file_bytes, "SoundFont");
    validate_sound_font_header(bytes, source_path);
    const auto fingerprint = content_fingerprint(bytes);
    for (const auto &retained : d.retained_sound_fonts) {
        if (retained.size == bytes.size() && retained.info.content_hash == fingerprint &&
            read_resource_file(retained.info.path, ::music::k_max_sound_font_file_bytes, "Cached SoundFont") == bytes) {
            return retained.info; // Exact byte comparison; the fingerprint is only a prefilter.
        }
    }
    if (d.retained_sound_fonts.size() >= ::music::k_max_retained_sound_fonts) {
        throw std::runtime_error("Maximum number of retained SoundFonts (32) exceeded");
    }
    if (d.retained_resource_bytes() > ::music::k_max_retained_bytes - bytes.size()) {
        throw std::runtime_error("Retained runtime resource bytes exceed the 256 MiB limit");
    }
    const base::String destination = efs::join(d.cache_store->dir(), base::format("soundfont_{}.sf2", d.retained_sound_fonts.size()));
    TempFileGuard guard(destination);
    if (auto wrote = efs::write_file_bytes(destination, bytes); !wrote) {
        throw std::runtime_error("Failed to write retained SoundFont");
    }
    RuntimeSoundFontInfo result{destination, fingerprint};
    auto next = d.retained_sound_fonts;
    next.push_back({result, bytes.size()});
    d.retained_sound_fonts.swap(next);
    guard.commit();
    return result;
}

} // namespace music
