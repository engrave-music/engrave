// SPDX-License-Identifier: GPL-3.0-only
export module engrave.iex.guitarpro:gp67_builder;

import loia;
import muse.global;
import engrave.engraving.types;
import engrave.engraving.dom;
import :gtp_model;

namespace engrave::io::guitarpro {

/// Builds the GP6/GP7 DOM model from a `score.gpif` XML payload. The XML parsing lives behind
/// `struct Impl` (partition `:gp67_xml`), the only place that sees `loia.xml`.
struct GP67DomBuilder {
    enum class Version { GP6, GP7 };
    enum class BuildStatus { OK, MALFORMED_XML, NO_ROOT_ELEMENT };

    explicit GP67DomBuilder(Version version);
    ~GP67DomBuilder();
    GP67DomBuilder(const GP67DomBuilder &) = delete;
    GP67DomBuilder &operator=(const GP67DomBuilder &) = delete;

    BuildStatus build_from_gpif(const loia::Vec<loia::u8> &data);
    loia::Box<GPDomModel> get_gp_dom_model();

    struct Impl;

private:
    loia::Box<Impl> impl_;
};
} // namespace engrave::io::guitarpro
