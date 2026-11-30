// SPDX-License-Identifier: GPL-3.0-only
// Reading and writing MNX documents (see docs/mnx.md).
#pragma once

#include <cstddef>
#include <expected>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "index.h"
#include "mnx_model.h"

namespace mu::iex::mnxio::model {

// Why a text is not an MNX document: invalid JSON or a schema violation.
struct ReadError {
    std::string message;    // formatted error with line, column and the offending text
    std::size_t offset = 0; // byte offset of the error in the input
};

// Reads an MNX document. A leading UTF-8 byte order mark is skipped. The read enforces the
// MNX schema (docs/mnx.md lists the deliberate departures); it does not check the semantic
// rules, which build_index does.
std::expected<Root, ReadError> read_document(std::string_view text);

// Writes a document as compact JSON, omitting absent optional members.
std::string write_document(const Root &root);

// A document that passed reading and indexing, with its index and the warnings found. Its
// index points into `root`: move a Document, but do not copy it or change `root`.
struct Document {
    Root root;
    Index index;
    std::vector<Diagnostic> warnings;

    Document(Root root_in, Index index_in, std::vector<Diagnostic> warnings_in)
        : root(std::move(root_in)), index(std::move(index_in)), warnings(std::move(warnings_in)) {}

    Document(Document &&) = default;
    Document &operator=(Document &&) = default;
    Document(const Document &) = delete;
    Document &operator=(const Document &) = delete;
};

// Why a text could not be loaded: a read error, or the semantic errors build_index found,
// one per line as "<pointer>: <message>".
struct LoadError {
    std::string message;
};

// Reads and indexes an MNX document.
std::expected<Document, LoadError> load_document(std::string_view text, const IndexOptions &options = {});

} // namespace mu::iex::mnxio::model
