/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 */
#pragma once

// Zero-include companion macro header for `engrave.score.*` modules.
// Include inside `module;` GMF (or before `import engrave.score.*;`).

#define DECLARE_CLASSOF(Type)                                                                                 \
public:                                                                                                       \
    constexpr ::engrave::score::ElementType declared_item_type() const noexcept { return Type; }              \
    static constexpr bool classof(const ::engrave::score::ElementType type) noexcept { return type == Type; } \
    static inline bool classof(const ::engrave::score::EngravingObject *item) noexcept { return item->type() == Type; }

#define DECLARE_LAYOUTDATA_METHODS(Class)                                                                                               \
    inline const LayoutData *ldata() const { return static_cast<const Class::LayoutData *>(::engrave::score::EngravingItem::ldata()); } \
    inline LayoutData *mutldata() { return static_cast<Class::LayoutData *>(::engrave::score::EngravingItem::mutldata()); }

#define M_PROPERTY(a, b, c)                         \
    a b##_value{};                                  \
public:                                             \
    inline const a &b() const { return b##_value; } \
    inline void c(const a &val) {                   \
        before_write();                             \
        b##_value = val;                            \
    }                                               \
private:

#define M_PROPERTY2(a, b, c, d)                     \
    a b##_value{d};                                 \
public:                                             \
    inline const a &b() const { return b##_value; } \
    inline void c(const a &val) {                   \
        before_write();                             \
        b##_value = val;                            \
    }                                               \
private:
