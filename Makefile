CFLAGS = -O2 -Wall -Wextra
# sudo apt install gcc-mipsel-linux-gnu
CROSS = mipsel-linux-gnu-
FW = /lib/firmware/rtl_bt/rtl8761bu_fw.bin
# MIPS16 de base et appels indirects, comme le firmware Realtek.
# Rien après les sauts (-fno-delayed-branch) : Unicorn y perd certaines écritures.
PUCE = -Os -mips2 -mips16 -mabi=32 -EL -msoft-float -mno-abicalls -fno-pic -G0 \
       -mlong-calls -ffreestanding -fno-builtin -fno-tree-loop-distribute-patterns \
       -fno-delayed-branch -fno-stack-protector -fno-asynchronous-unwind-tables -Wall -Wextra $(PUCE_EXTRA)

JEU = puce/tetris.c puce/ecran.c puce/moteur.c
ENTETES = puce/tetris.h puce/ecran.h puce/moteur.h pc/cle.h pc/simu.h
tetris: pc/main.c pc/cle.c pc/simu.c $(JEU) $(ENTETES)
	$(CC) $(CFLAGS) -o $@ pc/main.c pc/cle.c pc/simu.c $(JEU)
test: tests/test_moteur.c tests/ref.c tests/test.c tests/test_cle.c pc/cle.c pc/simu.c $(JEU) $(ENTETES)
	$(CC) -g -Wall -Wextra -fsanitize=address,undefined -o tests/test tests/test.c && ./tests/test
	$(CC) -g -Wall -Wextra -fsanitize=address,undefined -o tests/test_cle tests/test_cle.c pc/simu.c $(JEU) && ./tests/test_cle
	$(CC) -g -Wall -Wextra -fsanitize=address,undefined -o tests/test_moteur tests/test_moteur.c && ./tests/test_moteur
# Fabrique build/rtl8761bu_fw.bin. N'installe et n'envoie rien.
firmware: $(JEU) $(ENTETES) puce/crochet.c puce/entree.S puce/lien.ld outils/construire.py
	mkdir -p build
	$(CROSS)gcc $(PUCE) -c puce/tetris.c -o build/tetris.o
	$(CROSS)gcc $(PUCE) -c puce/ecran.c -o build/ecran.o
	$(CROSS)gcc $(PUCE) -c puce/moteur.c -o build/moteur.o
	$(CROSS)gcc $(PUCE) -c puce/crochet.c -o build/crochet.o
	$(CROSS)gcc $(PUCE) -c puce/entree.S -o build/entree.o
	$(CROSS)ld -EL -T puce/lien.ld -o build/image.elf build/entree.o build/crochet.o build/moteur.o build/ecran.o build/tetris.o
	$(CROSS)objcopy -O binary -j .image build/image.elf build/image.bin
	python3 outils/construire.py $(FW) build/image.bin 80111610 build/rtl8761bu_fw.bin
# Émule le firmware construit : pip install unicorn ; ROM = image mémoire de la puce
emule: firmware
	$(CC) -O2 -shared -fPIC -o build/ref.so tests/ref.c $(JEU)
	$(PYTHON) tests/emuler.py build $(ROM)
PYTHON = python3
ROM = rom/mem.bin
clean:
	rm -rf tetris tests/test tests/test_cle tests/test_moteur build
.PHONY: test clean firmware emule
