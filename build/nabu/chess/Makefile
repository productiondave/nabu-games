# Override any of the above settings in your own make.local file

TOP=../../..

# case here has to match the directory name
PROGS=chess.com
NABUS=000001.nabu

all:: $(PROGS) $(NABUS)

include ../Make.rules

SRC_DIR=$(TOP)/chess

%.com: $(SRC_DIR)/chess.c
	$(ZCC) $(CFLAGS) -Cs--disable-warning -Cs346 $(CPPFLAGS) -o $@ $^

000001.nabu: $(SRC_DIR)/chess.c
	$(ZCC) $(NABUCFLAGS) -Cs--disable-warning -Cs346 $(CPPFLAGS) -o $@ $^
world:: clean all

clean::
	rm -f *.com *.lis *.COM *.NABU *.nabu *.map

