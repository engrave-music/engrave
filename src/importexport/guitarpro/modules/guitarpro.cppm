// SPDX-License-Identifier: GPL-3.0-only
export module engrave.iex.guitarpro;

// Public surface: `import_gtp`, `gp_max_track_number`, and `GuitarPro3` (exported from `:importgtp`).
// `:continuous`, `:gtp_model`, `:gp67_builder`, and `:bend_import` contain no exported declarations
// themselves, but are interface partitions referenced by `:importgtp`.
// Pure implementation partitions (`:converter`, `:drumset`, `:importptb`, `:utils`, and `:gp67_xml`
// which isolates loia.xml) live solely in `iex_guitarpro_impl` and are never visible to external importers.
export import :continuous;
export import :gtp_model;
export import :gp67_builder;
export import :bend_import;
export import :importgtp;
