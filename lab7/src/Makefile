CC = gcc
TARGETS = tcpclient tcpserver udpclient udpserver

all: $(TARGETS)

tcpclient: tcpclient.c
	$(CC) tcpclient.c -o tcpclient

tcpserver: tcpserver.c
	$(CC) tcpserver.c -o tcpserver

udpclient: udpclient.c
	$(CC) udpclient.c -o udpclient

udpserver: udpserver.c
	$(CC) udpserver.c -o udpserver

clean:
	rm -f $(TARGETS)

.PHONY: all clean