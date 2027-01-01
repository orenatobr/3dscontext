# Host tests for the portable core (no devkitPro needed): `make -C tests test`
CC ?= cc
CFLAGS ?= -std=c11 -O1 -g -Wall -Wextra -Wpedantic -D_DEFAULT_SOURCE -fsanitize=address,undefined -fno-sanitize-recover=undefined -I../source/core -I.

test_core: test_core.c ../source/core/*.c ../source/core/*.h
	$(CC) $(CFLAGS) test_core.c ../source/core/*.c -o $@

ctx_cli: ../tools/ctx_cli.c ../source/core/homelayout.c ../source/core/smdh.c ../source/core/homelayout.h
	$(CC) $(CFLAGS) ../tools/ctx_cli.c ../source/core/homelayout.c ../source/core/smdh.c -o $@

.PHONY: test sweep clean
test: test_core sweep
	python3 -I test_probe_diff.py
	./test_core

# The C editor against a layout written by a separate script, every result checked by a separate parser.
sweep: ctx_cli
	mkdir -p .work/fixture .work/out
	python3 -I make_fixture.py .work/fixture
	./sweep.sh ./ctx_cli .work/fixture .work/out

clean:
	rm -f test_core ctx_cli
	rm -rf .work test_core.dSYM ctx_cli.dSYM
