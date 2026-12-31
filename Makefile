CC = gcc
CFLAGS = -Wall -Wextra

all : peer_tcp peer_udp game

peer_tcp: peer_tcp.c
	$(CC) $(CFLAGS) -o peer_tcp peer_tcp.c

peer_udp: peer_udp.c
	$(CC) $(CFLAGS) -o peer_udp peer_udp.c

game: game.c
	$(CC) $(CFLAGS) -o game game.c

clean:
	rm -f peer_tcp peer_udp game
	vou 
.PHONY: all clean