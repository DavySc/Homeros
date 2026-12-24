#include "t.hpp"
namespace ns {
int twice(int x)
{
	Box<int> b{x};
	return b.get() * 2;
}
}
