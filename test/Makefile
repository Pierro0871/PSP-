CFLAGS = -O1 -g -w -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize=shift,alignment -Ipsp -I.
SRC = $(wildcard ../src/*.c)
all: banc
	rm -rf racine vide images && mkdir -p images racine/MUSIC racine/PSP/GAME/PROBE/maps vide/PSP/GAME/PROBE/maps
	cp -r musique/* racine/MUSIC/ && cp ../maps/DEMO_LONDRES.pmp racine/PSP/GAME/PROBE/maps/ && cp ../voix.bin racine/PSP/GAME/PROBE/
	mkdir -p racine/TELECHARGEMENTS/sous racine/PSP/GAME/JEU && cp "musique/Essai MP3/01 fort.mp3" racine/TELECHARGEMENTS/sous/ailleurs.mp3 && cp "musique/Essai MP3/01 fort.mp3" racine/racine.mp3 && cp racine/racine.mp3 racine/PSP/GAME/JEU/bruitage.mp3
	printf '\357\273\277#EXTM3U\r\nC:\\Musique\\Essai MP3\\02 faible.mp3\r\nabsent.mp3\r\n../MUSIC/Essai FLAC/01 pochette.flac\r\n' > racine/TELECHARGEMENTS/route.m3u8
	printf '\357\273\277[ti:Essai]\r\n[00:02.00]Premi\303\250re ligne\r\n[00:08.50][00:20.00]Deuxi\303\250me ligne, assez longue pour tenir sur deux rangs au moins\r\n[00:14.00]Troisi\303\250me <00:15.00>ligne\r\n[00:17.00]\r\n[00:24]Derni\303\250re ligne\r\n' > 'racine/MUSIC/Essai MP3/01 fort.lrc'
	head -c 3000 /dev/urandom > vide/PSP/GAME/PROBE/probe.cfg && head -c 3000 /dev/urandom > vide/PSP/GAME/PROBE/maps/abime.pmp
	./banc 1 racine && ./banc 2 racine && ./banc 4 racine && ./banc 5 racine && ./banc 7 racine && ./banc 3 vide && ./banc 3 racine
banc: host.c $(SRC) $(wildcard ../src/*.h) psp/stub.h
	gcc $(CFLAGS) -Dmain=psp_main -c ../src/main.c -o main.o
	gcc $(CFLAGS) host.c main.o $(filter-out ../src/main.c,$(SRC)) -o banc -lm -lpthread
