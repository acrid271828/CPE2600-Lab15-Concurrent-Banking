CFLAGS=-c -g -Wall -Werror
CC=gcc

all: Server Client

Server: Server.o
	$(CC) -o Server Server.o

Client: Client.o
	$(CC) -o Client Client.o

clean:
	rm -f *.o Client Server

%.o: %.c
	$(CC) $(CFLAGS) -o $@ $<