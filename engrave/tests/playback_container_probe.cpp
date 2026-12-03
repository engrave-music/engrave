// SPDX-License-Identifier: GPL-3.0-only
#include <exception>
#include <iostream>
#include <stdexcept>

#include <loia/dyn.h>
#include <loia/flat_set.h>
#include <loia/hash_map.h>
#include <loia/traits.h>
#include <loia/vec.h>

namespace {
void check(bool value) {
    if (!value) throw std::runtime_error("container probe failed");
}

struct MoveWitness {
    inline static int moves = 0;
    const MoveWitness *self = this;
    MoveWitness() = default;
    MoveWitness(const MoveWitness &) = delete;

    MoveWitness(MoveWitness &&other) noexcept : self(this) {
        check(other.self == &other);
        ++moves;
    }

    ~MoveWitness() {
        if (self != this) std::terminate();
    }
};

struct ValueTrait {
    struct VTable {
        int (*value)(const void *);

        template <class T>
            requires requires(const T &c) {
                { c.value() } -> loia::ConvertibleTo<int>;
            }
        static consteval VTable make() noexcept {
            return {[](const void *p) -> int { return static_cast<const T *>(p)->value(); }};
        }
    };

    struct Interface {
        int value(this const auto &self) { return self.vtable()->value(self.data()); }
    };
};

struct Value {
    int value() const { return 42; }
};
} // namespace

int main() {
    static_assert(!loia::is_trivially_copyable_v<MoveWitness>);
    static_assert(!loia::is_trivially_relocatable_v<MoveWitness>);
    loia::Vec<MoveWitness> values;
    values.emplace_back();
    values.reserve(64);
    check(MoveWitness::moves > 0 && values.front().self == &values.front());

    loia::FlatMap<int, int> flat;
    flat.emplace(2, 20);
    flat.emplace(1, 10);
    check(flat.begin()->first == 1 && flat.at(2) == 20);

    loia::FlatSet<int> ordered;
    ordered.insert(5);
    ordered.insert(1);
    ordered.insert(3);
    ordered.insert(1);
    check(ordered.size() == 3 && *ordered.begin() == 1 && ordered.contains(3));

    loia::HashMap<int, int> hashed;
    hashed.emplace(7, 70);
    check(hashed.contains(7) && hashed.at(7) == 70);

    loia::HashSet<int> seen;
    seen.insert(3);
    check(seen.contains(3));

    loia::Box<loia::Dyn<ValueTrait>> boxed = loia::make_box<loia::Dyn<ValueTrait>, Value>();
    check(boxed->value() == 42);
    std::cout << "cxx=" << __cplusplus << " move_calls=" << MoveWitness::moves << " loia_containers=ok dyn=42\n";
}
