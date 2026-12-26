struct rec { int a; int b; };
typedef int alias;
struct bits { unsigned x : 3; unsigned y : 5; };
int main(void)
{
	struct rec r = {1, 2};
	alias t = 3;
	int arr[4] = {1, 2, 3, 4};
	struct bits bf = {5, 17};
	int *p = &r.a;
	return r.a + t + arr[0] + bf.x + *p - 12;
}
