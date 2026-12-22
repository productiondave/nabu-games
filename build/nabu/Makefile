
TOP=../..

# Name each subdir to build before making the filesystem
SUBDIRS=\
	tetris \
	tetrismp \
	chess \
	othello \
	snake \
	invaders \
	imagui

.PHONY: c.dsk all store

# make 'all' be the default build target...
all::

include Make.rules

# ...but don't try to make the disk image until after the subdirs are done!
all:: copy

# make sure all subdirs are built before we make the disk image
copy: $(ALL_DIRS)
	find . -name "*.COM" | while read f; do \
		n=$$(basename "$$f"); \
		cp -fv "$$f" "$(STOREDIR)/$$n"; \
	done

clean::
	rm -f c.dsk

RELEASE_GAMES=\
	chess \
	invaders \
	othello \
	snake \
	tetris \
	tetrismp

RELEASE_FILES=$(foreach g,$(RELEASE_GAMES),$(g)/$(shell echo $(g) | tr a-z A-Z).COM $(g)/000001.NABU)

release: $(ALL_DIRS)
	@if [ -e $(GIT_TAG) ]; then echo "\n\n** ERROR: you have not tagged this commit!\n\n"; exit 1; fi
	tar -c -z -v -f nabu-games-$(GIT_TAG).tgz $(RELEASE_FILES)
	zip -r -v nabu-games-$(GIT_TAG).zip $(RELEASE_FILES)
