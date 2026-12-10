// SPDX-License-Identifier: GPL-3.0-only
// Reading and writing MNX documents (see docs/mnx.md).
#pragma once

#include <loia/expected.h>
#include <loia/str_view.h>
#include <loia/string.h>
#include <loia/types.h>
#include <loia/utility.h>
#include <loia/vec.h>

#include "index.h"
#include "mnx_model.h"

namespace mu::iex::mnxio::model {

// Why a text is not an MNX document: invalid JSON or a schema violation.
struct ReadError {
    loia::String message;   // formatted error with line, column and the offending text
    loia::usize offset = 0; // byte offset of the error in the input
};

// Reads an MNX document. A leading UTF-8 byte order mark is skipped. The read enforces the
// MNX schema (docs/mnx.md lists the deliberate departures); it does not check the semantic
// rules, which build_index does.
loia::Expected<Root, ReadError> read_document(loia::StrView text);

// Writes a document as compact JSON, omitting absent optional members.
loia::String write_document(const Root &root);

// A document that passed reading and indexing, with its index and the warnings found. Its
// index points into `root`: move a Document, but do not copy it or change `root`.
struct Document {
    Root root;
    Index index;
    loia::Vec<Diagnostic> warnings;

    inline Document(Root root_in, Index index_in, loia::Vec<Diagnostic> warnings_in)
        : root(loia::move(root_in)), index(loia::move(index_in)), warnings(loia::move(warnings_in)) {}

    Document(Document &&) = default;
    Document &operator=(Document &&) = default;
    Document(const Document &) = delete;
    Document &operator=(const Document &) = delete;
};

// Why a text could not be loaded: a read error, or the semantic errors build_index found,
// one per line as "<pointer>: <message>".
struct LoadError {
    loia::String message;
};

// Reads and indexes an MNX document.
loia::Expected<Document, LoadError> load_document(loia::StrView text, const IndexOptions &options = {});

} // namespace mu::iex::mnxio::model
