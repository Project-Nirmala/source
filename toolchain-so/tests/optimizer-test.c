/* expect: 54 */

int main() { int a = 3; int s = 0; int i; for (i = 0; i < 10; i++) { s = s + a * 2; if (s > 20 && i != 5) s = s - 1; } return s; }

