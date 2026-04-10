CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -O0 -g

.PHONY: all clean

all: main static_lib_demo symbol_visibility

main: main.c math_utils.c math_utils.h
	$(CC) $(CFLAGS) -o main main.c math_utils.c

static_lib_demo: static_lib_demo.c
	$(CC) $(CFLAGS) -o static_lib_demo static_lib_demo.c

symbol_visibility: symbol_visibility.c
	$(CC) $(CFLAGS) -o symbol_visibility symbol_visibility.c

clean:
	rm -f main static_lib_demo symbol_visibility *.o *.s *.i
