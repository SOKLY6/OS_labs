all: controller

controller: main.c common.c controller.c worker.c search.c common.h search.h
	cc -std=c11 -O2 -g -Wall -Wextra -Wpedantic -Werror main.c common.c controller.c worker.c search.c -lzmq -o controller

strace: controller
	strace -f -yy -s 128 -o lab1.log ./controller

sanitize:
	cc -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer main.c common.c controller.c worker.c search.c -lzmq -o controller

clean:
	rm -f controller

.PHONY: all strace sanitize clean
