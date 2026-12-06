CC = gcc
CFLAGS = -Wall

programs = ss SimpleScheduler hello

all: $(programs)

ss: simpleShell.c shared.c
	$(CC) $(CFLAGS) -o $@ $^ -lrt

SimpleScheduler: simpleScheduler.c shared.c
	$(CC) $(CFLAGS) -o $@ $^ -lrt

hello: hello.c
	$(CC) $(CFLAGS) -o $@ $^ 

clean:
	rm -f $(programs)
