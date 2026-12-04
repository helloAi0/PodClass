// scope_exit.hpp - RAII guard that runs a cleanup function when it leaves scope.
//
// RAII ("Resource Acquisition Is Initialization"): tie a resource's lifetime to
// an object's lifetime. The destructor runs on *every* exit path - normal
// return, early return, or exception - so cleanup can't be forgotten.
//
//   auto cleanup = podclass::ScopeExit([&] { std::filesystem::remove(tmp); });
//   ... work that may throw or return early ...
//   cleanup.dismiss();   // keep the file after all (e.g. upload succeeded)
#pragma once

#include <type_traits>
#include <utility>

namespace podclass {

template <typename F>
class [[nodiscard]] ScopeExit {
    static_assert(std::is_invocable_v<F&>, "ScopeExit needs a callable taking no arguments");

public:
    explicit ScopeExit(F fn) noexcept(std::is_nothrow_move_constructible_v<F>)
        : fn_(std::move(fn)) {}

    // Destructors must not throw: an exception escaping during stack unwinding
    // calls std::terminate. So any exception from the cleanup is swallowed.
    ~ScopeExit() {
        if (active_) {
            try {
                fn_();
            } catch (...) {  // NOLINT(bugprone-empty-catch)
            }
        }
    }

    // Copying would run the cleanup twice, so it's forbidden. Moving is also
    // disabled: guaranteed copy elision (C++17) lets us return one from a
    // function without it.
    ScopeExit(const ScopeExit&) = delete;
    ScopeExit& operator=(const ScopeExit&) = delete;
    ScopeExit(ScopeExit&&) = delete;
    ScopeExit& operator=(ScopeExit&&) = delete;

    // Cancel the cleanup, e.g. after a transaction committed.
    void dismiss() noexcept { active_ = false; }

private:
    F fn_;
    bool active_{true};
};

}  // namespace podclass
