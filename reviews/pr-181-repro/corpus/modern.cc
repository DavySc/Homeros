/** @brief A doxygen comment
 *  @param x the thing */
/// \file triple slash
//! bang
module;
#include <vector>
export module m.part:impl;
import std;
template <typename T> concept Small = requires(T t) { { t.size() } -> std::convertible_to<int>; } && sizeof(T) < 8;
namespace a::b::inline c { struct S; }
enum class E : unsigned char { A, B = 2 };
class Base { public: virtual ~Base() = default; virtual void f() const noexcept = 0; protected: int m_x = 0; private: friend class D; };
class D final : public Base, private virtual Other<int> {
  public:
    explicit D(int x) : Base(), m_y{x} {}
    D(D &&) noexcept = delete;
    void f() const noexcept override { auto [p, q] = std::pair{1, 2.0f}; }
    template <Small U, auto N = 3> static constexpr auto g(U &&u) -> decltype(auto) { return std::forward<U>(u); }
    auto operator<=>(const D &) const = default;
    explicit operator bool() const { return m_y != nullptr; }
    friend std::ostream &operator<<(std::ostream &o, const D &d) { return o << d.m_y; }
  private:
    int *m_y, MAX_SIZE;
};
constexpr long double operator""_km(long double v) { return v * 1000; }
static const char *lua = R"lua(
local x = { 1, 2 }
function f(a) return a .. "s" end
)lua";
static const char *plain = R"(no "lang" here)";
static const char *c = R"c(int main(void) { return 0; })c";
static const char *sql = R"sql(select 1)sql";
Task<int> co() { co_await std::suspend_always{}; co_yield 1; co_return 2; }
int main(int argc, char **argv) try {
    auto l = [&, x = 1]<typename T>(T a) mutable noexcept -> int { return a + x; };
    for (auto &&[k, v] : std::map<int, int>{}) { if (k <=> v == 0) [[likely]] continue; }
    if constexpr (sizeof(int) == 4) { static_assert(true, "msg"); }
    int *p = new (std::nothrow) int[3]{1, 2, 3}; delete[] p;
    std::vector<std::vector<int>> vv = {{1}, {2, 3}};
    char8_t u = u8'a'; wchar_t w = L'b'; auto s = u"str"s; auto n = 0b1010'1010 + 0x1p3 + 1'000'000ull;
    this_thread::sleep_for(1s); throw std::runtime_error("x");
    return static_cast<int>(reinterpret_cast<std::uintptr_t>(nullptr)) + alignof(int) + typeid(l).hash_code();
} catch (const std::exception &e) { return 1; } catch (...) { return 2; }
#if defined(__cplusplus) && __has_include(<version>)
#define FOO(x, ...) do { bar(x __VA_OPT__(,) __VA_ARGS__); } while (0)
#endif
extern "C" { void c_fn(int); }
using Vec = std::vector<int>; typedef struct { int a; } T2;
template <> struct std::hash<D> { size_t operator()(const D &) const { return 0; } };
int class_ = 0; int *new_ptr; struct old_c { int class; int new; int template; };
