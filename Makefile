HL_TEST ?= hl
REGISTRY = https://libs.hilen.dev
ifeq ($(shell uname -s),Linux)
WINDOW ?= ../window/target/package
GPU ?= ../gpu/target/package
endif
WINDOW ?= target/window-0.3.0
GPU ?= target/gpu-0.3.0
LIB = target/package/libhilen_ui.a

.PHONY: package check human record shots ports
package: $(LIB) target/package/LICENSE.txt

target/package/LICENSE.txt: native/text/Roboto-LICENSE.txt native/text/NotoSymbols-LICENSE.txt native/text/LatinModernMath-LICENSE.txt native/text/TestEngine-LICENSE.txt
	mkdir -p $(@D)
	cat $^ > $@

target/window-0.3.0/hilen_window.h:
	mkdir -p $(@D)
	curl -fsS $(REGISTRY)/window/0.3.0/$(@F) -o $@.part
	printf '%s  %s\n' d2f229937de89cd6dc8f22d074d556a778e971eaee60b774c0de21fb0a83f546 $@.part | shasum -a 256 -c -
	mv $@.part $@

target/gpu-0.3.0/hilen_gpu.h:
	mkdir -p $(@D)
	curl -fsS $(REGISTRY)/gpu/0.3.0/$(@F) -o $@.part
	printf '%s  %s\n' 4b9b526b1df2a961e0ebd15baa532f7e4b2339a998c884394bf75ad76e0f9008 $@.part | shasum -a 256 -c -
	mv $@.part $@

SDL = ../window/target/SDL3-3.4.18
$(SDL)/CMakeLists.txt:
	$(MAKE) -C ../window target/SDL3-3.4.18/CMakeLists.txt

target/%.o: native/%.c native/hilen_ui.h ../window/native/keyboard.h $(SDL)/CMakeLists.txt $(WINDOW)/hilen_window.h $(GPU)/hilen_gpu.h
	mkdir -p $(@D)
	$(CC) $(CFLAGS) -std=c23 -O2 -I$(WINDOW) -I$(GPU) -I../window/native -I$(SDL)/include -c $< -o $@

target/release/libui_text.a: Cargo.toml Cargo.lock native/text/Cargo.toml native/text/src/*.rs native/text/src/*/*.rs native/text/src/math/layout/*.rs native/text/*.ttf native/text/*.otf
	cargo build --locked --release -p ui-text

TEXT_SYMBOLS = hl_pcm_data hl_video_open hl_video_retain hl_video_drop hl_video_decoder hl_video_info hl_video_frame hl_picture_pack hl_picture_unpack hl_qr_image hl_qr_matches hl_editor_wrap hl_editor_new hl_editor_drop hl_editor_text hl_editor_info hl_editor_action hl_editor_scope hl_runs_room hl_math_ratio hl_math_new hl_math_field hl_math_drop hl_runs_glyph hl_md_new hl_md_size hl_md_field hl_md_text hl_md_drop hl_syntax_new hl_syntax_parse hl_syntax_part hl_syntax_drop hl_typeset hl_svg_parse hl_svg_render hl_svg_drop hl_runs_new hl_runs_add hl_runs_drop hl_font_fallback hl_system_fallback hl_font_info hl_emoji_fallback
target/shapes.o target/linux_paths.o: native/ramp.h
target/common.o: native/typeset.h
ifeq ($(shell uname -s),Linux)
TEXT_SYMBOLS += hl_frames_new hl_frames_drop hl_frames_count hl_frame_delay hl_frame_image hl_canvas_jpeg hl_jpeg_decode
CAIRO_CFLAGS ?= $(shell pkg-config --cflags cairo)
CLANG ?= clang
target/surface.o: CC = $(CLANG)
target/surface.o: native/linux_simd.h
target/linux_paths.o: native/pixels.h
target/typeset.o: target/release/libui_text.a Makefile
	$(LD) -r --force-group-allocation --gc-sections $(foreach symbol,$(TEXT_SYMBOLS),-u $(symbol)) $< -o $@.part
	objcopy $(foreach symbol,$(TEXT_SYMBOLS),-G $(symbol)) $@.part $@

target/linux.o target/linux_paths.o target/human.o: CFLAGS += $(CAIRO_CFLAGS)
target/linux.o: native/typeset.h native/svg.h native/pixels.h
target/test-linux: tests/linux.c $(LIB) $(GPU)/libhilen_gpu.a $(WINDOW)/libhilen_window.a
	$(CC) -std=c23 -Inative -I$(GPU) -I$(WINDOW) -I$(SDL)/include $^ -lcairo -ldl -pthread -lm -o $@

$(LIB): target/common.o target/linux.o target/linux_paths.o target/linux_media.o target/surface.o target/typeset.o target/human.o target/audio.o target/events.o
	mkdir -p $(@D)
	$(AR) rcs $@ $^
	cp native/hilen_ui.h $(@D)/
else
target/typeset.o: target/release/libui_text.a Makefile
	$(CC) -r -nostdlib $(foreach symbol,$(TEXT_SYMBOLS),-Wl,-u,_$(symbol),-exported_symbol,_$(symbol)) $< -o $@

target/%.o: native/%.m native/hilen_ui.h $(GPU)/hilen_gpu.h $(WINDOW)/hilen_window.h
	mkdir -p $(@D)
	$(CC) -O2 -fobjc-arc -I$(WINDOW) -I$(GPU) -c $< -o $@

$(LIB): target/common.o target/media.o target/batch.o native/macos.c native/sampling.h native/vector.h native/svg.h native/pixels.h target/typeset.o native/typeset.h target/human.o target/audio.o target/events.o target/shapes.o target/surface.o native/hilen_ui.h $(WINDOW)/hilen_window.h $(GPU)/hilen_gpu.h
	mkdir -p $(@D)
	$(CC) -std=c23 -O2 -I$(WINDOW) -I$(GPU) -c native/macos.c -o target/ui.o
	/usr/bin/libtool -static -o $@ target/common.o target/ui.o target/media.o target/batch.o target/human.o target/audio.o target/events.o target/shapes.o target/surface.o target/typeset.o
	cp native/hilen_ui.h $(@D)/
endif

PORTS ?= tests/ports

ports: package
	$(HL_TEST) test $(PORTS)

.PHONY: fmt
fmt:
	$(HL_TEST) fmt

check: fmt package
	$(HL_TEST) test tests/views
	$(HL_TEST) test tests/human
	$(HL_TEST) test tests/shots
	$(HL_TEST) test tests/ports

human record: package
	@test -n "$(TEST)" || { echo "Set TEST to a test name"; exit 1; }
	$(if $(filter human,$@),UI_TEST_HUMAN,UI_TEST_RECORD_COLORS)=1 $(HL_TEST) run $(PORTS) "$(TEST)"

SHOTS ?= target/shots
shots: package
	UI_TEST_SHOTS="$(SHOTS)" $(if $(TEST),$(HL_TEST) run $(PORTS) "$(TEST)",$(HL_TEST) test $(PORTS))

.PHONY: visible-ports
visible-ports: package
	@set -e; \
	image=$$($(HL_TEST) test --build-only --test-name accent_card_test $(PORTS)); \
	dir=$$(dirname "$${image#* }"); \
	packages=$$(head -c 2048 "$$dir/inputs" | grep -Eo '/[^:]+/hilen/packages/[0-9]+' | head -1); \
	test -n "$$packages"; \
	sed -nE 's/^    case [0-9]+: (h_fn[0-9]+_([a-z0-9_]+))\(\); return 0;$$/    {"\2", \1},/p' "$$dir/program.c" > target/suite_cases.h; \
	count=$$($(HL_TEST) test $(PORTS) --list | tail -1 | cut -d' ' -f1); \
	test "$$count" -gt 0 && test "$$count" -eq "$$(wc -l < target/suite_cases.h)" || exit 1; \
	$(CC) -std=c23 -pthread -Wl,-dead_strip -I"$$dir" -Itarget -Inative -I$(WINDOW) -I$(GPU) \
		native/suite.c "$$dir/gpu.o" "$$dir/window.o" "$$dir/std/libhilen.a" \
		-Ltarget/package -L"$$packages"/window/0.3.0 \
		-L"$$packages"/gpu/0.3.0 \
		-lhilen_gpu -lhilen_ui -lhilen_window -lm -o target/visible-ports

.PHONY: package-ios package-ios-simulator
package-ios:
	$(MAKE) ios-archive IOS_TARGET=ios IOS_SDK=iphoneos RUST_TARGET=aarch64-apple-ios
package-ios-simulator:
	$(MAKE) ios-archive IOS_TARGET=ios-simulator IOS_SDK=iphonesimulator IOS_SUFFIX=-simulator RUST_TARGET=aarch64-apple-ios-sim

ifdef IOS_TARGET
IOS_DIR = target/$(IOS_TARGET)
IOS_CC = xcrun --sdk $(IOS_SDK) clang -target arm64-apple-ios16.0$(IOS_SUFFIX)
IOS_FLAGS = -O2 -I../window/target/$(IOS_TARGET) -I../gpu/target/$(IOS_TARGET) -I../window/native -I$(SDL)/include
IOS_HEADERS = $(wildcard native/*.h) ../window/target/$(IOS_TARGET)/hilen_window.h ../gpu/target/$(IOS_TARGET)/hilen_gpu.h Makefile
IOS_OBJECTS = $(addprefix $(IOS_DIR)/,common.o macos.o ios.o media.o batch.o human.o audio.o events.o shapes.o surface.o typeset.o)
.PHONY: ios-archive
ios-archive: $(IOS_DIR)/libhilen_ui.a target/package/LICENSE.txt
	cp target/package/LICENSE.txt $(IOS_DIR)/

$(IOS_DIR)/%.o: native/%.c $(IOS_HEADERS)
	mkdir -p $(@D)
	$(IOS_CC) $(IOS_FLAGS) -std=c23 -c $< -o $@

$(IOS_DIR)/%.o: native/%.m $(IOS_HEADERS)
	mkdir -p $(@D)
	$(IOS_CC) $(IOS_FLAGS) -fobjc-arc -c $< -o $@

$(IOS_DIR)/typeset.o: Cargo.toml Cargo.lock native/text/Cargo.toml $(shell find native/text/src -name '*.rs') native/text/*.ttf native/text/*.otf Makefile
	mkdir -p $(@D)
	IPHONEOS_DEPLOYMENT_TARGET=16.0 cargo build --locked --release -p ui-text --target $(RUST_TARGET)
	$(IOS_CC) -r -nostdlib $(foreach symbol,$(TEXT_SYMBOLS),-Wl,-u,_$(symbol),-exported_symbol,_$(symbol)) target/$(RUST_TARGET)/release/libui_text.a -o $@

$(IOS_DIR)/libhilen_ui.a: $(IOS_OBJECTS)
	/usr/bin/libtool -static -o $@ $^
	cp native/hilen_ui.h $(@D)/
endif
