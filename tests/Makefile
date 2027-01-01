# Host tests for the portable core (no devkitPro needed): `make -C tests test`
CC ?= cc
CFLAGS ?= -std=c11 -O1 -g -Wall -Wextra -Wpedantic -D_DEFAULT_SOURCE -fsanitize=address,undefined -fno-sanitize-recover=undefined -I../source/core -I.

test_core: test_core.c ../source/core/*.c ../source/core/*.h
	$(CC) $(CFLAGS) test_core.c ../source/core/*.c -o $@

ctx_cli: ../tools/ctx_cli.c ../source/core/homelayout.c ../source/core/smdh.c ../source/core/homelayout.h
	$(CC) $(CFLAGS) ../tools/ctx_cli.c ../source/core/homelayout.c ../source/core/smdh.c -o $@

.PHONY: test sweep clean daemon-heap
test: test_core sweep daemon-heap
	python3 -I test_probe_diff.py
	python3 -I test_fb_to_png.py
	./test_core

# The service must never ask for linear memory: the kernel refuses it to a system module and the process panics
# at start (seen on a console, see source/daemon/main.c).
daemon-heap:
	@! grep -n "MEMOP_ALLOC_LINEAR\|linearAlloc\|linearMemAlign" ../source/daemon/*.c ../source/sysmod.c && echo "daemon-heap: no linear allocation in the service"

# The C editor against a layout written by a separate script, every result checked by a separate parser.
sweep: ctx_cli
	mkdir -p .work/fixture .work/out
	python3 -I make_fixture.py .work/fixture
	./sweep.sh ./ctx_cli .work/fixture .work/out

clean:
	rm -f test_core ctx_cli
	rm -rf .work test_core.dSYM ctx_cli.dSYM
