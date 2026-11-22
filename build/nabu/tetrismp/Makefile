# Override any of the above settings in your own make.local file

TOP=../../..

# case here has to match the directory name
PROGS=tetrismp.com
NABUS=000001.nabu

all:: $(PROGS) $(NABUS)

include ../Make.rules

SRC_DIR=$(TOP)/tetrismp

%.com: $(SRC_DIR)/tetrismp.c
	$(ZCC) $(CFLAGS) $(CPPFLAGS) -o $@ $^

000001.nabu: $(SRC_DIR)/tetrismp.c
	$(ZCC) $(NABUCFLAGS) $(CPPFLAGS) -o $@ $^
world:: clean all

clean::
	rm -f *.com *.lis *.COM *.NABU *.nabu *.map

