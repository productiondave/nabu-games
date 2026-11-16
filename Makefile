TOP=.

SUBDIRS=\
	build/nabu \
	build/retro

all::

world:: clean all

include $(TOP)/Make.rules
include $(TOP)/Make.default
-include $(TOP)/Make.local
