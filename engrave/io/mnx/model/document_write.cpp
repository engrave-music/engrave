// SPDX-License-Identifier: GPL-3.0-only
module engrave.io.mnx.model;

import engrave.io.mnx.model.codecs;
import loia;
import loia.reflect;

namespace engrave::io::mnx::model {

loia::String write_document(const Root &root) { return loia::to_json(root); }

} // namespace engrave::io::mnx::model
