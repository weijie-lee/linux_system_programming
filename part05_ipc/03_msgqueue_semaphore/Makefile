CC = gcc
CFLAGS = -Wall -Wextra -std=c11 -O0 -g
LDFLAGS = -lrt -lpthread

SRCS = $(wildcard *.c)
BINS = $(SRCS:.c=)

.PHONY: all clean

all: $(BINS)

%: %.c
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

clean:
	rm -f $(BINS)
