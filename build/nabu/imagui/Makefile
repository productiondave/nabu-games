# Override any of the above settings in your own make.local file

TOP=../../..

# case here has to match the directory name
PROGS=imagui.com
NABUS=000001.nabu

all:: $(PROGS) $(NABUS) publish

include ../Make.rules

SRC_DIR=$(TOP)/imagui

%.com: $(SRC_DIR)/imagui.c
	$(ZCC) $(CFLAGS) $(CPPFLAGS) -o $@ $^

000001.nabu: $(SRC_DIR)/imagui.c
	$(ZCC) $(NABUCFLAGS) $(CPPFLAGS) -o $@ $^

world:: clean all

publish:
	cp -f 000001.nabu "$(LOCALSOURCEDIR)/headless.nabu"
	cp -f 000001.nabu "$(STOREDIR)/imagui.nabu"

clean::
	rm -f *.com *.lis *.COM *.NABU *.nabu *.map

