// SPDX-License-Identifier: GPL-3.0-only
module engrave.mnx.model;

import engrave.mnx.model.codecs;
import loia;
import loia.reflect;

namespace mu::iex::mnxio::model {

loia::String write_document(const Root &root) { return loia::to_json(root); }

} // namespace mu::iex::mnxio::model
