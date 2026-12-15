module engrave;

import loia;
import engrave.score.dom;
import engrave.score.types;

namespace engrave {

bool is_notehead_token(loia::StrView token) {
    using engrave::score::NoteHeadGroup;
    using engrave::score::TConv;
    // from_xml falls back on an unknown name, so only a token that prints back is one.
    const auto group = TConv::from_xml(token, NoteHeadGroup::HEAD_INVALID);
    return group != NoteHeadGroup::HEAD_INVALID && TConv::to_xml(group) == token;
}

} // namespace engrave
