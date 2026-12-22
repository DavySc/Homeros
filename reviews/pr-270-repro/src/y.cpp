#include "t.hpp"
#include <cstdio>
int main(int argc, char **)
{
	Box<int> b{argc};
	std::printf("%d\n", b.get() + ns::twice(3));
	return 0;
}
