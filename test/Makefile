# Host tests: pebble-fctx renders, pebble-frame-cache checks.
#   make -C test          both; fctx renders are compared with golden/hashes.txt
#   make -C test frame-cache   the frame cache alone
#   make -C test golden   accept the current output as the new goldens
#   make -C test bench    time fills (FCTX=path/to/fctx.c to time another copy)
#   make -C test fixtures recompile the test fonts in fixtures/ (needs node)
#   make -C test docs     copy the goldens the docs site shows to docs/pebble-fctx/images
# On a mismatch, compare test/out/<name>.png with test/golden/<name>.png.

CC ?= cc
CFLAGS ?= -std=gnu11 -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-pointer-arith -fsanitize=address,undefined -fno-sanitize-recover=undefined
SRC = ../pebble-fctx/src/c/fctx.c ../pebble-fctx/src/c/ffont.c ../pebble-fctx/src/c/fpath.c stub/pebble.c render.c
DEPS = $(SRC) recipes.c ../pebble-fctx/include/fctx.h ../pebble-fctx/include/ffont.h ../pebble-fctx/include/fpath.h stub/pebble.h
OUT = out
VARIANTS = color color8x8 bw

FLAGS_color = -DPBL_COLOR
FLAGS_color8x8 = -DPBL_COLOR # render.c turns 8x8 on for this variant
FLAGS_bw = -DPBL_BW

check: $(OUT)/hashes.txt frame-cache
	@diff -u golden/hashes.txt $(OUT)/hashes.txt \
		|| { echo "images differ: compare test/$(OUT)/<name>.png with test/golden/<name>.png"; exit 1; }
	@echo "ok: $$(wc -l < $(OUT)/hashes.txt | tr -d ' ') images match"

CACHE = ../pebble-frame-cache
frame-cache: $(OUT)/frame_cache_color $(OUT)/frame_cache_bw
	@for t in $^; do ./$$t || exit 1; done

$(OUT)/frame_cache_%: frame_cache.c $(CACHE)/src/c/frame_cache.c $(CACHE)/include/frame_cache.h stub/pebble.c stub/pebble.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(FLAGS_$*) -Istub -I$(CACHE)/include $(filter %.c,$^) -o $@ -lm

golden: $(OUT)/hashes.txt
	rm -f golden/*.png
	mkdir -p golden
	cp $(OUT)/*.png $(OUT)/hashes.txt golden/

$(OUT)/hashes.txt: $(VARIANTS:%=$(OUT)/render_%) ../fctx-test/resources/nunito.ffont ../fctx-test/resources/test.fpath $(wildcard fixtures/*.ffont fixtures/*.fpath)
	rm -f $(OUT)/*.png
	for v in $(VARIANTS); do ./$(OUT)/render_$$v $(OUT) $$v || exit 1; done > $@.tmp
	mv $@.tmp $@

$(OUT)/render_%: $(DEPS)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(FLAGS_$*) -Istub -I../pebble-fctx/include $(SRC) -o $@ -lz -lm

FCTX ?= ../pebble-fctx/src/c/fctx.c
bench: $(VARIANTS:%=bench-%)

bench-%:
	@mkdir -p $(OUT)
	@$(CC) -std=gnu11 -O2 -Wno-pointer-arith $(FLAGS_$*) -Istub -I../pebble-fctx/include \
		$(FCTX) ../pebble-fctx/src/c/ffont.c stub/pebble.c bench.c -o $(OUT)/bench_$* -lm
	@echo "$*:" && ./$(OUT)/bench_$*

COMPILER = node ../pebble-fctx-compiler/fctx-compiler.js
fixtures:
	$(COMPILER) fixtures/kern.svg -o fixtures --no-merge -n kern-nomerge
	$(COMPILER) fixtures/kern.svg -o fixtures
	$(COMPILER) fixtures/heart.svg -o fixtures

# The recipe images (also the strips on the home pages), from the accepted goldens.
docs:
	rm -rf ../docs/pebble-fctx/images
	mkdir -p ../docs/pebble-fctx/images
	cp $(foreach s,color-rect color-round color-emery color-gabbro bw-rect,golden/$(s)-recipe-*.png) ../docs/pebble-fctx/images/

clean:
	rm -rf $(OUT)

.PHONY: check frame-cache golden bench fixtures docs clean
