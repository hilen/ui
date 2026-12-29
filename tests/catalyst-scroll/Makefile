SDK := $(shell xcrun --sdk macosx --show-sdk-path)
APP := ../../target/ScrollReference.app

.PHONY: all
all: $(APP)/Contents/MacOS/ScrollReference

$(APP)/Contents/MacOS/ScrollReference: main.m Info.plist
	mkdir -p $(APP)/Contents/MacOS
	cp Info.plist $(APP)/Contents/Info.plist
	xcrun --sdk macosx clang -target arm64-apple-ios18.0-macabi -isysroot "$(SDK)" -iframework "$(SDK)/System/iOSSupport/System/Library/Frameworks" -fobjc-arc -framework UIKit -framework QuartzCore -framework CoreGraphics main.m -o $@
	codesign --force --sign - "$(APP)"
