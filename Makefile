UPSTREAM ?= https://github.com/Vxiddev/Arc.git
.PHONY: all test
all: Arc/.integrated
	cp package.c Arc/src/package.c
	cp package.h Arc/include/package.h
	$(MAKE) -C Arc dev
	cp Arc/arc ./arc

Arc/.integrated:
	test -d Arc || git clone --depth=1 $(UPSTREAM) Arc
	git -C Arc apply ../integration.patch
	touch $@

test: all
	sh packages.sh
