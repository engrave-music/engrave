// SPDX-License-Identifier: GPL-3.0-only
module engrave.mnx.model;

import engrave.mnx.model.codecs;
import loia;
import loia.reflect;

namespace engrave::io::mnx::model {

loia::String write_document(const Root &root) { return loia::to_json(root); }

} // namespace engrave::io::mnx::model
