REGISTRY = https://libs.hilen.dev
WINDOW ?= target/window-0.2.0
GPU ?= target/gpu-0.2.0
LIB = target/package/libhilen_ui.a

.PHONY: package check
package: $(LIB)

target/window-0.2.0/hilen_window.h:
	mkdir -p $(@D)
	curl -fsS $(REGISTRY)/window/0.2.0/$(@F) -o $@.part
	printf '%s  %s\n' 9409e2ba37183db71d3786a8666e373f806b7f00b582273c592f39089b2651e3 $@.part | shasum -a 256 -c -
	mv $@.part $@

target/gpu-0.2.0/hilen_gpu.h:
	mkdir -p $(@D)
	curl -fsS $(REGISTRY)/gpu/0.2.0/$(@F) -o $@.part
	printf '%s  %s\n' 4b9b526b1df2a961e0ebd15baa532f7e4b2339a998c884394bf75ad76e0f9008 $@.part | shasum -a 256 -c -
	mv $@.part $@

$(LIB): native/macos.c native/hilen_ui.h $(WINDOW)/hilen_window.h $(GPU)/hilen_gpu.h
	mkdir -p $(@D)
	$(CC) -std=c23 -O2 -I$(WINDOW) -I$(GPU) -c $< -o target/ui.o
	$(AR) rcs $@ target/ui.o
	cp native/hilen_ui.h $(@D)/

check: package
	hl -Itests/views -Inative -Ltarget/package tests/views
	tests/views/target/views
