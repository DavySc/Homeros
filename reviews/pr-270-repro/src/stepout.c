static int add(int a, int b)
{
	int s = a + b;
	return s;
}

int main(void)
{
	unsigned long *frame = __builtin_frame_address(0), was = *frame;
	int t = 0, bad = 0;
	for (int i = 0; i < 3; i++) {
		t += add(i, 1);
		bad |= *frame != was;
	}
	return bad ? 42 : t - 6;
}
