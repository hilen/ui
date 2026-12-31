HL_TEST ?= $(if $(HILEN_TEST_COMPILER),$(HILEN_TEST_COMPILER),hl)
UI_TESTS ?= tests/ui
SHOTS ?= target/shots
LIBS = window gpu typeset draw camera editor latex formula scene diff web audio/playback video/export gpu/painter
HILEN_GRAPHICS_RUNTIME ?= $(CURDIR)/target/runtime
export HILEN_GRAPHICS_RUNTIME

.PHONY: package dependencies runtime ui-tests human record shots check fmt visible-ui-tests
package: dependencies
	"$(HL_TEST)" build -O0 --lib .
	mkdir -p target/package
	cp ui.hllib target/package/
	cat native/text/*-LICENSE.txt > target/package/LICENSE.txt

dependencies:
	$(MAKE) -C ../images images
	"$(HL_TEST)" build -O0 --lib ../images
	$(MAKE) -C ../typeset typeset
	$(MAKE) -C ../video video HILEN_TEST_COMPILER="$(HL_TEST)"
	set -e; for lib in $(LIBS); do "$(HL_TEST)" build -O0 --lib ../$$lib; done

runtime:
	$(MAKE) -C ../window package BUILD_TYPE=Debug CFLAGS=-O0
	$(MAKE) -C ../gpu package OPT=-O0 BUILD_TYPE=Debug
	mkdir -p target/runtime
	cp ../window/target/package/libhilen_window.a ../gpu/target/package/libhilen_gpu.a target/runtime/

ui-tests: package runtime
	"$(HL_TEST)" test $(UI_TESTS)

fmt:
	"$(HL_TEST)" fmt

check: fmt package runtime
	"$(HL_TEST)" test tests/views
	"$(HL_TEST)" test tests/human
	"$(HL_TEST)" test tests/shots
	"$(HL_TEST)" test tests/ui

human record: package runtime
	@test -n "$(TEST)" || { echo "Set TEST to a test name"; exit 1; }
	$(if $(filter human,$@),UI_TEST_HUMAN,UI_TEST_RECORD_COLORS)=1 "$(HL_TEST)" run $(UI_TESTS) "$(TEST)"

shots: package runtime
	UI_TEST_SHOTS="$(SHOTS)" $(if $(TEST),"$(HL_TEST)" run $(UI_TESTS) "$(TEST)","$(HL_TEST)" test $(UI_TESTS))

visible-ui-tests: package runtime
	UI_TEST_VISIBLE=1 "$(HL_TEST)" test $(UI_TESTS)
