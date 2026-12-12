all: controller

controller: main.c common.c controller.c worker.c search.c common.h search.h
	cc -std=c11 -O2 -g -Wall -Wextra -Wpedantic -Werror main.c common.c controller.c worker.c search.c -lzmq -o controller

strace_lab1: controller
	strace -f -yy -s 128 -o lab1.log ./controller

strace_lab_current: controller
	strace -f -yy -s 128 \
		-e trace=execve,clone,clone3,fork,vfork,wait4,kill,exit,exit_group,socket,socketpair,bind,listen,connect,accept,accept4,sendto,recvfrom,sendmsg,recvmsg,getsockopt,setsockopt,shutdown,read,write,writev,close,fcntl,poll,ppoll,epoll_create,epoll_create1,epoll_ctl,epoll_wait,epoll_pwait,eventfd,eventfd2,futex,mkdir,mkdirat,unlink,unlinkat,rmdir,rt_sigaction,rt_sigprocmask,rt_sigreturn \
		-o lab6_7_8.log ./controller

sanitize:
	cc -std=c11 -O1 -g -Wall -Wextra -Wpedantic -Werror -fsanitize=address,undefined -fno-omit-frame-pointer main.c common.c controller.c worker.c search.c -lzmq -o controller

clean:
	rm -f controller

.PHONY: all strace_lab1 strace_lab_current sanitize clean
