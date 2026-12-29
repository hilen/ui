HL_TEST ?= hl
REGISTRY = https://libs.hilen.dev
ifeq ($(shell uname -s),Linux)
WINDOW ?= ../window/target/package
endif
WINDOW ?= target/window-0.3.0
GPU ?= ../gpu/target/package
LIB = target/package/libhilen_ui.a

.PHONY: package check human record shots ui-tests
package: $(LIB) target/package/LICENSE.txt

target/package/LICENSE.txt: native/text/Roboto-LICENSE.txt native/text/NotoSymbols-LICENSE.txt native/text/LatinModernMath-LICENSE.txt native/text/TestEngine-LICENSE.txt
	mkdir -p $(@D)
	cat $^ > $@

target/window-0.3.0/hilen_window.h:
	mkdir -p $(@D)
	curl -fsS $(REGISTRY)/window/0.3.0/$(@F) -o $@.part
	printf '%s  %s\n' d2f229937de89cd6dc8f22d074d556a778e971eaee60b774c0de21fb0a83f546 $@.part | shasum -a 256 -c -
	mv $@.part $@

SDL = ../window/target/SDL3-3.4.18
$(SDL)/CMakeLists.txt:
	$(MAKE) -C ../window target/SDL3-3.4.18/CMakeLists.txt

target/%.o: native/%.c native/hilen_ui.h ../window/native/keyboard.h $(SDL)/CMakeLists.txt $(WINDOW)/hilen_window.h $(GPU)/hilen_gpu.h
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -std=c23 -O2 -I$(WINDOW) -I$(GPU) -I../window/native -I$(SDL)/include -c $< -o $@

target/shapes.o target/linux_paths.o: native/ramp.h
ifeq ($(shell uname -s),Linux)
CAIRO_CFLAGS ?= $(shell pkg-config --cflags cairo)
CLANG ?= clang
target/surface.o: CC = $(CLANG)
target/surface.o: native/linux_simd.h
target/linux_paths.o: native/pixels.h
target/linux.o target/linux_paths.o target/human.o: CFLAGS += $(CAIRO_CFLAGS)
target/linux.o: native/svg.h native/pixels.h
target/test-linux: tests/linux.c $(LIB) $(GPU)/libhilen_gpu.a $(WINDOW)/libhilen_window.a
	$(CC) -std=c23 -Inative -I$(GPU) -I$(WINDOW) -I$(SDL)/include $^ ../images/native/bindings.c -I../images/native -lplutosvg -lplutovg -lqrencode -lturbojpeg -lpng16 -lwebp -lwebpdemux -lwebpmux -lcairo -ldl -pthread -lm -o $@

$(LIB): target/common.o target/linux.o target/linux_paths.o target/linux_media.o target/surface.o target/human.o target/audio.o target/events.o
	mkdir -p $(@D)
	$(RM) $@
	$(AR) rcs $@ $^
	cp native/hilen_ui.h $(@D)/
else
target/%.o: native/%.m native/hilen_ui.h $(GPU)/hilen_gpu.h $(WINDOW)/hilen_window.h
	mkdir -p $(@D)
	$(CC) -O2 -fobjc-arc -I$(WINDOW) -I$(GPU) -c $< -o $@

target/macos-links-test: tests/macos_links.m target/macos_links.o
	$(CC) -fobjc-arc $^ -framework AppKit -framework Carbon -o $@

target/events.o target/macos_scroll.o: native/macos_scroll.h

$(LIB): target/common.o target/media.o target/batch.o native/macos.c native/sampling.h native/vector.h native/svg.h native/pixels.h native/atlas.h target/atlas.o target/draw_list.o target/draw_path.o target/human.o target/audio.o target/events.o target/macos_links.o target/macos_scroll.o target/shapes.o target/surface.o native/hilen_ui.h $(WINDOW)/hilen_window.h $(GPU)/hilen_gpu.h
	mkdir -p $(@D)
	$(CC) -std=c23 -O2 -I$(WINDOW) -I$(GPU) -c native/macos.c -o target/ui.o
	/usr/bin/libtool -static -o $@ target/common.o target/ui.o target/media.o target/batch.o target/atlas.o target/draw_list.o target/draw_path.o target/human.o target/audio.o target/events.o target/macos_links.o target/macos_scroll.o target/shapes.o target/surface.o
	cp native/hilen_ui.h $(@D)/
endif

target/atlas.o target/draw_list.o: native/atlas.h
target/draw_list.o target/draw_path.o: native/draw_list.h

UI_TESTS ?= tests/ui

ui-tests: package
	$(HL_TEST) test $(UI_TESTS)

.PHONY: fmt
fmt:
	$(HL_TEST) fmt

.PHONY: clang-format-config
clang-format-config:
	git submodule update --init -- tooling
	$(MAKE) -f tooling/clang-format.mk clang-format-config

check: fmt package
	$(HL_TEST) test tests/views
	$(HL_TEST) test tests/human
	$(HL_TEST) test tests/shots
	$(HL_TEST) test tests/ui

human record: package
	@test -n "$(TEST)" || { echo "Set TEST to a test name"; exit 1; }
	$(if $(filter human,$@),UI_TEST_HUMAN,UI_TEST_RECORD_COLORS)=1 $(HL_TEST) run $(UI_TESTS) "$(TEST)"

SHOTS ?= target/shots
shots: package
	UI_TEST_SHOTS="$(SHOTS)" $(if $(TEST),$(HL_TEST) run $(UI_TESTS) "$(TEST)",$(HL_TEST) test $(UI_TESTS))

.PHONY: visible-ui-tests
visible-ui-tests: package
	@set -e; \
	image=$$($(HL_TEST) test --build-only --test-name accent_card_test $(UI_TESTS)); \
	dir=$$(dirname "$${image#* }"); \
	packages=$$(head -c 2048 "$$dir/inputs" | grep -Eo '/[^:]+/hilen/packages/[0-9]+' | head -1); \
	test -n "$$packages"; \
	sed -nE 's/^    case [0-9]+: (h_fn[0-9]+_([a-z0-9_]+))\(\); return 0;$$/    {"\2", \1},/p' "$$dir/program.c" > target/suite_cases.h; \
	count=$$($(HL_TEST) test $(UI_TESTS) --list | tail -1 | cut -d' ' -f1); \
	test "$$count" -gt 0 && test "$$count" -eq "$$(wc -l < target/suite_cases.h)" || exit 1; \
	$(CC) -std=c23 -pthread -Wl,-dead_strip -I"$$dir" -Itarget -Inative -I$(WINDOW) -I$(GPU) \
		native/suite.c "$$dir/gpu.o" "$$dir/window.o" "$$dir/std/libhilen.a" \
		-Ltarget/package -L"$$packages"/window/0.3.0 \
		-L$(GPU) \
		-lhilen_gpu -lhilen_ui -lhilen_window -lm -o target/visible-ui-tests

.PHONY: package-ios package-ios-simulator
package-ios:
	$(MAKE) ios-archive IOS_TARGET=ios IOS_SDK=iphoneos
package-ios-simulator:
	$(MAKE) ios-archive IOS_TARGET=ios-simulator IOS_SDK=iphonesimulator IOS_SUFFIX=-simulator

ifdef IOS_TARGET
IOS_DIR = target/$(IOS_TARGET)
IOS_CC = xcrun --sdk $(IOS_SDK) clang -target arm64-apple-ios16.0$(IOS_SUFFIX)
IOS_FLAGS = -O2 -I../window/target/$(IOS_TARGET) -I../gpu/target/$(IOS_TARGET) -I../window/native -I$(SDL)/include
IOS_HEADERS = $(wildcard native/*.h) ../window/target/$(IOS_TARGET)/hilen_window.h ../gpu/target/$(IOS_TARGET)/hilen_gpu.h Makefile
IOS_OBJECTS = $(addprefix $(IOS_DIR)/,common.o macos.o ios.o media.o batch.o human.o audio.o events.o shapes.o surface.o)
.PHONY: ios-archive
ios-archive: $(IOS_DIR)/libhilen_ui.a target/package/LICENSE.txt
	cp target/package/LICENSE.txt $(IOS_DIR)/

$(IOS_DIR)/%.o: native/%.c $(IOS_HEADERS)
	mkdir -p $(@D)
	$(IOS_CC) $(IOS_FLAGS) -std=c23 -c $< -o $@

$(IOS_DIR)/%.o: native/%.m $(IOS_HEADERS)
	mkdir -p $(@D)
	$(IOS_CC) $(IOS_FLAGS) -fobjc-arc -c $< -o $@

$(IOS_DIR)/libhilen_ui.a: $(IOS_OBJECTS)
	/usr/bin/libtool -static -o $@ $^
	cp native/hilen_ui.h $(@D)/
endif
