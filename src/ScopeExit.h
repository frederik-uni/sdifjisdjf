#pragma once
#include <type_traits>
#include <utility>
namespace phonevr {
// Non-transferable guard: cleanup runs once, including during unwinding.
template<class F> class ScopeExit {
    static_assert(std::is_nothrow_invocable_v<F&>);
    F fn;
    bool active=true;
public:
    explicit ScopeExit(F f) noexcept(std::is_nothrow_move_constructible_v<F>):fn(std::move(f)){}
    ScopeExit(const ScopeExit&)=delete;
    ScopeExit& operator=(const ScopeExit&)=delete;
    ~ScopeExit() noexcept { run(); }
    void run() noexcept { if(std::exchange(active,false)) fn(); }
};
template<class F> ScopeExit(F)->ScopeExit<F>;
}
