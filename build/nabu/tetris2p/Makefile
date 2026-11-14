# Override any of the above settings in your own make.local file

TOP=../../..

# case here has to match the directory name
PROGS=tetris2p.com
NABUS=000001.nabu

all:: $(PROGS) $(NABUS)

include ../Make.rules

SRC_DIR=$(TOP)/tetris2p

%.com: $(SRC_DIR)/tetris2p.c
	$(ZCC) $(CFLAGS) $(CPPFLAGS) -o $@ $^

000001.nabu: $(SRC_DIR)/tetris2p.c
	$(ZCC) $(NABUCFLAGS) $(CPPFLAGS) -o $@ $^
world:: clean all

clean::
	rm -f *.com *.lis *.COM *.NABU *.nabu *.map

