CC = gcc

all: parallel_min_max process_memory psum

parallel_min_max: src/parallel_min_max.c src/find_min_max.c src/utils.c src/find_min_max.h src/utils.h
	$(CC) src/parallel_min_max.c src/find_min_max.c src/utils.c -o parallel_min_max

process_memory: src/process_memory.c
	$(CC) src/process_memory.c -o process_memory

sum.o: src/sum.c src/sum.h
	$(CC) -c src/sum.c -o sum.o

libsum.a: sum.o
	ar rcs libsum.a sum.o

psum: src/parallel_sum.c src/utils.c src/sum.h src/utils.h libsum.a
	$(CC) -pthread src/parallel_sum.c src/utils.c -L. -lsum -o psum

clean:
	rm -f parallel_min_max process_memory psum sum.o libsum.a

.PHONY: all clean
