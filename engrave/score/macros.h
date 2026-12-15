/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 */
#pragma once

// Zero-include companion macro header for `engrave.engraving.*` modules.
// Include inside `module;` GMF (or before `import engrave.engraving.*;`).

#define DECLARE_CLASSOF(Type)                                                                                 \
public:                                                                                                       \
    constexpr ::engrave::score::ElementType declared_item_type() const noexcept { return Type; }              \
    static constexpr bool classof(const ::engrave::score::ElementType type) noexcept { return type == Type; } \
    static inline bool classof(const ::engrave::score::EngravingObject *item) noexcept { return item->type() == Type; }

#define DECLARE_LAYOUTDATA_METHODS(Class)                                                                                               \
    inline const LayoutData *ldata() const { return static_cast<const Class::LayoutData *>(::engrave::score::EngravingItem::ldata()); } \
    inline LayoutData *mutldata() { return static_cast<Class::LayoutData *>(::engrave::score::EngravingItem::mutldata()); }

#define M_PROPERTY(a, b, c)                          \
    a b##_value{};                                   \
public:                                              \
    inline const a &b() const { return b##_value; }  \
    inline void c(const a &val) { b##_value = val; } \
private:

#define M_PROPERTY2(a, b, c, d)                      \
    a b##_value{d};                                  \
public:                                              \
    inline const a &b() const { return b##_value; }  \
    inline void c(const a &val) { b##_value = val; } \
private:

#ifdef MUE_ENABLE_ENGRAVING_LD_ACCESS
#define LD_CONDITION(val)                                                                                       \
    if (!val) {                                                                                                 \
        LOGE_T("LD_ACCESS")() << "BAD ACCESS to: " << #val << ", file: " << __FILE__ << ", line: " << __LINE__; \
    }
#else
#define LD_CONDITION(val) ::loia::ignore = sizeof(bool(val))
#endif

#define LD_INDEPENDENT

#define LAYOUT_CALL_CLEAR()
#define LAYOUT_CALL_BEGIN(name, info)
#define LAYOUT_CALL_END()
#define LAYOUT_CALL() \
    if (0) ::engrave::base::logger::Stream()
#define LAYOUT_ITEM_INFO(item) ""
#define LAYOUT_CALL_PRINT()
