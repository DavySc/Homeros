int shared(int v);
int twice(int v) { return shared(v) + shared(v); }
