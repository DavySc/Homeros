struct fan { union { int a0; }; union { int a1; }; union { int a2; }; union { int a3; }; union { int a4; }; union { int a5; }; union { int a6; }; union { int a7; }; union { int a8; }; union { int a9; }; union { int a10; }; union { int a11; }; union { int a12; }; union { int a13; }; union { int a14; }; union { int a15; }; union { int a16; }; union { int a17; }; union { int a18; }; union { int a19; }; union { int a20; }; union { int a21; }; union { int a22; }; union { int a23; }; };
int main(void)
{
	struct fan f = {{1}};
	int t = 3;
	return f.a0 + t - 4;
}
