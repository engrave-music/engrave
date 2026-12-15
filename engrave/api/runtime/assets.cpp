module engrave.api.internal;

import loia;
import engrave.fs;
import engrave.api.internal.audio;

namespace engrave {
EngineState::Asset &EngineState::remember_asset(AssetKind kind, loia::u64 content, loia::StrView source, loia::StrView path,
                                                loia::StrView fingerprint, bool startup, bool pinned, EngineSoundFont soundfont) {
    for (auto &asset : registry) {
        if (asset.info.kind != kind || asset.content != content) continue;
        asset.pinned |= pinned;
        return asset;
    }
    loia::String stem(fs::stem(source));
    loia::String name = stem;
    for (int suffix = 2;
         name == "default" || loia::any_of(registry.begin(), registry.end(), [&](const Asset &item) { return item.info.name == name; });
         ++suffix)
        name = loia::format("{}#{}", stem, suffix);
    AssetInfo info{{next_asset_id++}, kind,  loia::move(name),  loia::String(source), loia::String(fingerprint),
                   startup,           false, loia::String(path)};
    registry.push_back({loia::move(info), content, pinned, loia::move(soundfont)});
    return registry.back();
}

namespace {
loia::String path_key(loia::StrView path) {
    auto key = fs::lexically_normal(fs::absolute(path).value_or(loia::String(path)));
#if defined(_WIN32)
    for (char &c : key) c = loia::to_ascii_lower(c);
#endif
    return key;
}
} // namespace

const EngineState::Asset *EngineState::find_asset(const AssetRef &ref, bool selected_only) const {
    const auto *id = loia::get_if<AssetId>(&ref);
    const auto *name = loia::get_if<loia::String>(&ref);
    const auto key = name ? path_key(*name) : loia::String{};
    const Asset *best = nullptr;
    int rank = 6;
    for (const auto &asset : registry) {
        const auto &info = asset.info;
        if (info.kind != AssetKind::SOUNDFONT) continue;
        if (selected_only &&
            !loia::any_of(soundfonts().begin(), soundfonts().end(), [&](const auto &f) { return f.content_id == asset.content; }))
            continue;
        if (id) {
            if (*id == info.id) return &asset;
            continue;
        }
        if (*name == "default" && info.is_default) return &asset;
        const int match = path_key(info.source_path) == key       ? 1 :
                          path_key(info.retained_path) == key     ? 2 :
                          fs::filename(info.source_path) == *name ? 3 :
                          info.name == *name                      ? 4 :
                          fs::stem(info.source_path) == *name     ? 5 :
                                                                    6;
        if (match < rank) {
            best = &asset;
            rank = match;
        }
    }
    return best;
}

Result<int> EngineState::soundfont_index(const AssetRef &ref) const {
    const auto *name = loia::get_if<loia::String>(&ref);
    const auto &fonts = soundfonts();
    if (name && *name != "default") {
        const auto key = path_key(*name);
        for (loia::usize i = 0; i < fonts.size(); ++i)
            if (path_key(fonts[i].source) == key) return static_cast<int>(i);
        for (loia::usize i = 0; i < fonts.size(); ++i)
            if (path_key(fonts[i].path) == key) return static_cast<int>(i);
        for (loia::usize i = 0; i < fonts.size(); ++i)
            if (fs::filename(fonts[i].source) == *name) return static_cast<int>(i);
        for (loia::usize i = 0; i < fonts.size(); ++i)
            if (fs::stem(fonts[i].source) == *name) return static_cast<int>(i);
    }
    if (const auto *asset = find_asset(ref, true)) {
        for (loia::usize i = 0; i < fonts.size(); ++i)
            if (fonts[i].content_id == asset->content) return static_cast<int>(i);
    }
    return loia::Unexpected(Error{.code = ErrorCode::NOT_FOUND,
                                  .message = name ? loia::format("SoundFont '{}' is not in the configured SoundFont list", *name) :
                                                    loia::String("unknown SoundFont"),
                                  .reason = name && *name == "default" ? Reason::ASSET_NO_DEFAULT : Reason::ASSET_UNKNOWN});
}
} // namespace engrave
