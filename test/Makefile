CFLAGS = -O1 -g -w -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize=shift,alignment -Ipsp -I.
SRC = $(wildcard ../src/*.c)
all: banc
	rm -rf racine vide images && mkdir -p images racine/MUSIC racine/PSP/GAME/PROBE/maps vide/PSP/GAME/PROBE/maps
	cp -r musique/* racine/MUSIC/ && cp ../maps/DEMO_LONDRES.pmp racine/PSP/GAME/PROBE/maps/
	head -c 3000 /dev/urandom > vide/PSP/GAME/PROBE/probe.cfg && head -c 3000 /dev/urandom > vide/PSP/GAME/PROBE/maps/abime.pmp
	./banc 1 racine && ./banc 2 racine && ./banc 3 vide && ./banc 3 racine
banc: host.c $(SRC) $(wildcard ../src/*.h) psp/stub.h
	gcc $(CFLAGS) -Dmain=psp_main -c ../src/main.c -o main.o
	gcc $(CFLAGS) host.c main.o $(filter-out ../src/main.c,$(SRC)) -o banc -lm -lpthread
