all: benchmark

benchmark: benchmark.c allocator.c allocator.h
	cc -std=c11 -O2 -Wall -Wextra -Wpedantic benchmark.c allocator.c -o benchmark

clean:
	rm -f benchmark

.PHONY: all clean
