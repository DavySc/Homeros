int shared(int v) { return v + 1; }
int twice(int v);
int use(void) { return shared(2) + twice(3); }
