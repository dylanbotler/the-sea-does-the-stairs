GBDK ?= $(HOME)/tools/gbdk/gbdk
docs/stairs.gb: src/main.c src/art.py
	python3 src/art.py src/art.h
	mkdir -p build
	$(GBDK)/bin/lcc -Wl-j -Wm-ynSEASTAIRS -o build/stairs.gb src/main.c
	cp build/stairs.gb docs/stairs.gb
