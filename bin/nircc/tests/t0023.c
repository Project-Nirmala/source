struct s {
	union {
		int v4;
	} xa;
};

#define v4 xa.v4
#define id(x) (x)
#define two(x) id(x)

int main(void)
{
	struct s a;

	a.v4 = 7;
	return two(a.v4) - 7;
}
