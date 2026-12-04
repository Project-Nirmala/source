#!/bin/sh
# niras test-suite.  Usage: sh tests/run.sh
# Differential tests need GNU as + binutils + python3; without them only the
# self-contained tests run.
cd "$(dirname "$0")/.." || exit 1
make -s niras || exit 1
pass=0; fail=0
ok()  { pass=$((pass + 1)); echo "ok   $1"; }
bad() { fail=$((fail + 1)); echo "FAIL $1"; }

# 1. self-contained: the feature tests must assemble and be valid ELF
for f in tests/asm/*.s; do
	if ./niras "$f" -o /tmp/niras-t.$$.o 2>/dev/null &&
	   readelf -h /tmp/niras-t.$$.o >/dev/null 2>&1; then ok "assemble $f"; else bad "assemble $f"; fi
done
rm -f /tmp/niras-t.$$.o

# 2. error handling
printf 'foo %%bogus\n' > /tmp/niras-e.$$.s
if ./niras /tmp/niras-e.$$.s -o /tmp/niras-e.$$.o 2>/dev/null; then bad "rejects bad input"; else ok "rejects bad input"; fi
rm -f /tmp/niras-e.$$.*

if command -v as >/dev/null 2>&1 && command -v readelf >/dev/null 2>&1; then
	# 3. byte-for-byte against GNU as
	for f in tests/asm/*.s; do
		if bash tests/cmp.sh "$f" >/dev/null 2>&1; then ok "gas-identical $f"; else bad "gas-identical $f"; fi
	done
	if command -v python3 >/dev/null 2>&1; then
		for m in "" --32; do
			if python3 tests/fuzz.py $m ./niras 2>&1 | tail -1 | grep -q IDENTICAL; then
				ok "instruction fuzz ${m:---64}"; else bad "instruction fuzz ${m:---64}"; fi
		done
	fi
else
	echo "skip differential tests (GNU as / readelf not found)"
fi
echo "pass=$pass fail=$fail"
[ "$fail" -eq 0 ]
