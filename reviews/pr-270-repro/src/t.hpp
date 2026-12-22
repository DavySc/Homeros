template <class T> struct Box {
	T v;
	T get() const
	{
		return v;
	}
};
namespace ns { int twice(int x); }
