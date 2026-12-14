CC      ?= gcc
CFLAGS  = -std=c99 -Wall -Wextra -pedantic -O2
CORE    = request.c pqueue.c heap.c leftist.c history.c vehicle.c dispatch.c storage.c benchmark.c

all: dispatch test_pq

dispatch: main.c input.c $(CORE) *.h
	$(CC) $(CFLAGS) -o $@ main.c input.c $(CORE)

test_pq: tests/test_pq.c $(CORE) *.h
	$(CC) $(CFLAGS) -o $@ tests/test_pq.c $(CORE)

test: all
	./test_pq
	sh tests/run_sessions.sh

clean:
	rm -f dispatch test_pq tests/*.out

.PHONY: all test clean
