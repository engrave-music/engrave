module engrave;

import loia;
import engrave.score.dom;
import engrave.score.types;

namespace engrave {

bool is_notehead_token(loia::StrView token) {
    using engrave::score::NoteHeadGroup;
    using engrave::score::TConv;
    return TConv::try_from_xml<NoteHeadGroup>(token).has_value();
}

} // namespace engrave
