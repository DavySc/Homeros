#include <stdio.h>
int unused_one(int x)
{
	int y = x * 3;
	return y + 1;
}
int unused_two(int x)
{
	int y = x * 5;
	return y + 2;
}
int add(int a, int b)
{
	int s = a + b;
	return s;
}
int main(void)
{
	printf("%d\n", add(1, 2));
	return 0;
}
