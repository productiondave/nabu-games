# Override any of the above settings in your own make.local file

TOP=../../..

# case here has to match the directory name
PROGS=othello.com
NABUS=000001.nabu

all:: $(PROGS) $(NABUS)

include ../Make.rules

SRC_DIR=$(TOP)/othello

%.com: $(SRC_DIR)/othello.c
	$(ZCC) $(CFLAGS) $(CPPFLAGS) -o $@ $^

000001.nabu: $(SRC_DIR)/othello.c
	$(ZCC) $(NABUCFLAGS) $(CPPFLAGS) -o $@ $^
world:: clean all

clean::
	rm -f *.com *.lis *.COM *.NABU *.nabu *.map

