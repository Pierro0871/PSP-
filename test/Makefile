CFLAGS = -O1 -g -w -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize=shift,alignment -Ipsp -I.
SRC = $(wildcard ../src/*.c)
# un essai bloque echoue au lieu de tourner des heures
B = timeout 1500 ./banc
all: banc
	rm -rf racine vide images chaos essai10 essai11 photos && mkdir -p images racine/MUSIC racine/PSP/GAME/PROBE/maps vide/PSP/GAME/PROBE/maps
	cp -r musique/* racine/MUSIC/ && cp ../maps/DEMO_LONDRES.pmp racine/PSP/GAME/PROBE/maps/ && cp ../voix.bin racine/PSP/GAME/PROBE/
	mkdir -p racine/TELECHARGEMENTS/sous racine/PSP/GAME/JEU && cp "musique/Essai MP3/01 fort.mp3" racine/TELECHARGEMENTS/sous/ailleurs.mp3 && cp "musique/Essai MP3/01 fort.mp3" racine/racine.mp3 && cp racine/racine.mp3 racine/PSP/GAME/JEU/bruitage.mp3
	printf '\357\273\277#EXTM3U\r\nC:\\Musique\\Essai MP3\\02 faible.mp3\r\nabsent.mp3\r\n../MUSIC/Essai FLAC/01 pochette.flac\r\n' > racine/TELECHARGEMENTS/route.m3u8
	printf '\357\273\277[ti:Essai]\r\n[00:02.00]Premi\303\250re ligne\r\n[00:08.50][00:20.00]Deuxi\303\250me ligne, assez longue pour tenir sur deux rangs au moins\r\n[00:14.00]Troisi\303\250me <00:15.00>ligne\r\n[00:17.00]\r\n[00:24]Derni\303\250re ligne\r\n' > 'racine/MUSIC/Essai MP3/01 fort.lrc'
	head -c 3000 /dev/urandom > vide/PSP/GAME/PROBE/probe.cfg && head -c 3000 /dev/urandom > vide/PSP/GAME/PROBE/maps/abime.pmp
	rm -rf essai10 && cp -r racine essai10 && python3 carte_essai.py essai10.json && python3 photos_essai.py photos && python3 ../tools/make_map.py --osm essai10.json --centre 46.795,4.47 --rayon 4 --nom ESSAI --sortie essai10/PSP/GAME/PROBE/maps --satellite 4 --satellite-dossier photos && rm -r essai10.json photos && cp -r essai10 essai11
	$(B) 1 racine && $(B) 2 racine && $(B) 4 racine && $(B) 5 racine && $(B) 7 racine && $(B) 9 racine && $(B) 10 essai10 && $(B) 11 essai11 && $(B) 3 vide && $(B) 3 racine
	rm -rf chaos && cp -r racine chaos && cp essai10/PSP/GAME/PROBE/maps/ESSAI.* chaos/PSP/GAME/PROBE/maps/ && GRAINE=1 ACTIONS=600 $(B) 8 chaos
banc: host.c $(SRC) $(wildcard ../src/*.h) psp/stub.h
	gcc $(CFLAGS) -Dmain=psp_main -c ../src/main.c -o main.o
	gcc $(CFLAGS) host.c main.o $(filter-out ../src/main.c,$(SRC)) -o banc -lm -lpthread
