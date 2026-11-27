CXX = g++
CPPFLAGS += $(shell pkg-config --cflags libzmq)
CXXFLAGS = -std=c++17 -O2 -g -Wall -Wextra -Wpedantic -Werror
LDLIBS += $(shell pkg-config --libs libzmq)
SOURCES = main.cpp common.cpp controller.cpp worker.cpp search.cpp

all: controller
controller: $(SOURCES) common.h search.h
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

test: controller
	python3 ../tests/integration.py ./controller

test-failures: controller
	python3 ../tests/failures.py ./controller

strace: controller
	strace -f -yy -s 128 -o lab1.log ./controller

sanitize:
	$(MAKE) controller CXXFLAGS='-std=c++17 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer' LDFLAGS='-fsanitize=address,undefined' -B

clean:
	rm -f controller
.PHONY: all test test-failures strace sanitize clean
