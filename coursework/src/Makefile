CXX = c++
CXXFLAGS = -std=c++17 -O2 -g -Wall -Wextra -Wpedantic -Werror

all: benchmark allocator_tests
benchmark: benchmark.cpp allocator.cpp allocator.h arena.h
	$(CXX) $(CXXFLAGS) benchmark.cpp allocator.cpp $(LDFLAGS) -o $@
allocator_tests: ../tests/allocator_tests.cpp allocator.cpp allocator.h arena.h
	$(CXX) $(CXXFLAGS) -I. ../tests/allocator_tests.cpp allocator.cpp $(LDFLAGS) -o $@
test: allocator_tests
	./allocator_tests
sanitize:
	$(MAKE) allocator_tests CXXFLAGS='-std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer' LDFLAGS='-fsanitize=address,undefined' -B
	./allocator_tests
clean:
	rm -f benchmark allocator_tests
.PHONY: all test sanitize clean
