#include <cstdio>
struct Base { int id; virtual ~Base() {} };
struct Derived : Base { static int count; double w; int &ref; Derived(int &r) : w(1.5), ref(r) { id = 7; } int m(int k) { int local = k + id; return local + (int)w + ref; } };
int Derived::count = 3;
enum class Color : unsigned char { Red = 1, Green = 200 };
namespace ns { struct In { int v; }; }
template <typename T> struct Box { T item; };
int main() {
  int x = 5; int &rx = x; const int &crx = x; int &&rr = 9;
  Derived d(x); Base *bp = &d; Color col = Color::Green; ns::In in{4}; Box<int> box{11}; bool flag = true; char16_t c16 = u'z'; wchar_t wc = L'w';
  int (Derived::*pm)(int) = &Derived::m; int Derived::*pd = &Derived::id; decltype(nullptr) np = nullptr;
  auto lam = [x](int y) { return x + y; };
  int r = d.m(2) + rx + crx + rr + bp->id + (int)col + in.v + box.item + flag + c16 + wc + lam(1) + (d.*pm)(1) + d.*pd + (np == nullptr);
  std::printf("%d\n", r);
  return 0;
}
