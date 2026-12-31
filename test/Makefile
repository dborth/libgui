# Host-side tests for the platform-agnostic geometry. No console toolchain needed.
CXX ?= g++
CXXFLAGS ?= -std=c++11 -O2 -Wall -Wextra

all: out geometry_test paint_test layout_test controller_test translator_test touch_test scroll_test
	./geometry_test
	./paint_test
	./layout_test
	./controller_test
	./translator_test fixtures/translator.mo
	./touch_test
	./scroll_test

controller_test: test_controller.cpp Raster.h ../source/controllerdraw.cpp ../source/controllerlayout.cpp ../source/libgui/GuiGeometry.cpp ../source/libgui/GuiPaint.cpp ../source/libgui/GuiTheme.cpp ../source/libgui/GuiGlyph.h ../source/theme.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_controller.cpp ../source/controllerdraw.cpp ../source/controllerlayout.cpp ../source/libgui/GuiGeometry.cpp ../source/libgui/GuiPaint.cpp ../source/libgui/GuiTheme.cpp ../source/theme.cpp

# Touch: the contact tracker and gesture recognizer, and the InputController's pointer and A button as they follow them.
# Scrolling by touch: the arithmetic, and GuiScrollTouch driven through the real controller. Both use the real
# InputController (not host_stubs.cpp; Platform.h needs the FreeType headers), and are built with the address and
# undefined-behaviour sanitizers.
touch_test: test_touch.cpp ../source/drivers/TouchGesture.cpp ../source/drivers/TouchGesture.h ../source/drivers/InputTouch.h ../source/drivers/InputController.cpp ../source/drivers/InputController.h
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -I../source $(FT_CFLAGS) -o $@ test_touch.cpp ../source/drivers/TouchGesture.cpp ../source/drivers/InputController.cpp

scroll_test: test_scroll.cpp ../source/libgui/GuiScroll.h ../source/libgui/GuiScrollTouch.cpp ../source/libgui/GuiScrollTouch.h ../source/drivers/TouchGesture.cpp ../source/drivers/InputController.cpp
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -I../source $(FT_CFLAGS) -o $@ test_scroll.cpp ../source/libgui/GuiScrollTouch.cpp ../source/drivers/TouchGesture.cpp ../source/drivers/InputController.cpp

# Also runs the real container and window classes (needs FreeType headers; see below)
elements: elements_test ui_test text_test popover_test imagedata_test
	./elements_test
	./ui_test
	./text_test
	./popover_test
	./imagedata_test

out:
	mkdir -p out

geometry_test: test_geometry.cpp Raster.h ../source/libgui/GuiGeometry.cpp ../source/libgui/GuiGeometry.h
	$(CXX) $(CXXFLAGS) -o $@ test_geometry.cpp ../source/libgui/GuiGeometry.cpp

paint_test: test_paint.cpp ../source/libgui/GuiPaint.cpp ../source/libgui/GuiTheme.cpp ../source/libgui/GuiGeometry.cpp ../source/libgui/GuiPaint.h ../source/libgui/GuiTheme.h ../source/theme.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_paint.cpp ../source/libgui/GuiPaint.cpp ../source/libgui/GuiTheme.cpp ../source/libgui/GuiGeometry.cpp ../source/theme.cpp

layout_test: test_layout.cpp ../source/libgui/GuiLayoutSolver.cpp ../source/libgui/GuiLayoutSolver.h
	$(CXX) $(CXXFLAGS) -o $@ test_layout.cpp ../source/libgui/GuiLayoutSolver.cpp ../source/libgui/GuiGeometry.cpp

# The real container, builder and window classes on the host. Needs FreeType headers (Gui.h includes
# the text renderer). The core includes no application or asset headers, so nothing else is needed.
# test_ui is built with AddressSanitizer so teardown-order mistakes fail loudly.
FT_CFLAGS ?= $(shell pkg-config --cflags freetype2 2>/dev/null || echo -I/usr/include/freetype2)
# Mutex.cpp is the real RAII wrapper; with platform == nullptr (host_stubs.cpp) it is a harmless no-op,
# which is all GuiMeshCache's lock needs in these single-threaded tests.
# theme.cpp is the template application's GuiThemeInit(): the core defines no look of its own
HOST_SRC = host_stubs.cpp ../source/theme.cpp ../source/drivers/Mutex.cpp $(addprefix ../source/libgui/, GuiLayout.cpp GuiWindow.cpp GuiElement.cpp GuiLayoutSolver.cpp \
	GuiGeometry.cpp GuiUi.cpp GuiButton.cpp GuiShape.cpp GuiPaint.cpp GuiTheme.cpp GuiText.cpp \
	GuiGlyph.cpp GuiMeshCache.cpp GuiSound.cpp GuiPopover.cpp GuiTooltip.cpp GuiTextTranslator.cpp)

elements_test: test_layout_elements.cpp $(HOST_SRC)
	$(CXX) $(CXXFLAGS) -I../source $(FT_CFLAGS) -o $@ test_layout_elements.cpp $(HOST_SRC)

CONTROLLER_SRC = $(addprefix ../source/, controllerdemo.cpp controllerview.cpp controllerdraw.cpp controllerlayout.cpp)

popover_test: test_popover.cpp $(HOST_SRC)
	$(CXX) $(CXXFLAGS) -I../source $(FT_CFLAGS) -o $@ test_popover.cpp $(HOST_SRC)

# GuiImageData against a fake renderer, with PNGs built in memory (needs libpng; it brings its own fake platform, so it
# does not use host_stubs.cpp)
imagedata_test: test_imagedata.cpp ../source/libgui/GuiImageData.cpp ../source/libgui/GuiImageData.h ../source/drivers/Mutex.cpp
	$(CXX) $(CXXFLAGS) -I../source $(FT_CFLAGS) -o $@ test_imagedata.cpp ../source/libgui/GuiImageData.cpp ../source/drivers/Mutex.cpp -lpng -lz

ui_test: test_ui.cpp ../source/layoutdemo.cpp ../source/layoutdemo.h $(CONTROLLER_SRC) ../source/controllerdemo.h ../source/controllerview.h $(HOST_SRC)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -I../source $(FT_CFLAGS) -o $@ test_ui.cpp ../source/layoutdemo.cpp $(CONTROLLER_SRC) $(HOST_SRC)

# GuiText on its own: storage, cut-off, wrapping. Also built with AddressSanitizer, since it owns its memory.
text_test: test_text.cpp $(HOST_SRC)
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -I../source $(FT_CFLAGS) -o $@ test_text.cpp $(HOST_SRC)

# The real translator, against a catalog that msgfmt (GNU gettext) builds from fixtures/translator.lang, the way the
# application's own .lang files are built. It brings its own copy of nothing: no host_stubs.cpp. Built with the address
# and undefined-behaviour sanitizers, because the catalogs it damages on purpose are exact-size heap blocks.
# (the same way the applications' Makefiles do it: a charset header is put in front, which newer msgfmt insists on)
fixtures/translator.mo: fixtures/translator.lang
	{ grep -q 'charset=' $< || printf 'msgid ""\nmsgstr "Content-Type: text/plain; charset=UTF-8\\n"\n\n'; tr -d '\r' < $<; } | msgfmt --no-hash -o $@ -

translator_test: test_translator.cpp ../source/libgui/GuiTextTranslator.cpp ../source/libgui/GuiTextTranslator.h fixtures/translator.mo
	$(CXX) $(CXXFLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer -I../source -o $@ test_translator.cpp ../source/libgui/GuiTextTranslator.cpp -pthread

# The same, with ThreadSanitizer (the two sanitizers cannot be combined): the translator is read by other threads while
# a language is loaded
translator_tsan: test_translator.cpp ../source/libgui/GuiTextTranslator.cpp ../source/libgui/GuiTextTranslator.h fixtures/translator.mo
	$(CXX) $(CXXFLAGS) -fsanitize=thread -I../source -o translator_tsan test_translator.cpp ../source/libgui/GuiTextTranslator.cpp -pthread
	./translator_tsan fixtures/translator.mo

# Checks a real application's catalogs against their .lang sources: make verify-lang LANG_DIR=../../fceugx/data/lang
verify-lang: translator_test
	@set -e; tmp=$$(mktemp -d); for f in $(LANG_DIR)/*.lang; do b=$$(basename $$f .lang); \
		{ grep -q 'charset=' $$f || printf 'msgid ""\nmsgstr "Content-Type: text/plain; charset=UTF-8\\n"\n\n'; tr -d '\r' < $$f; } | msgfmt --no-hash -o $$tmp/$$b.mo -; [ -f $$tmp/$$b.mo ] || { echo "$$f: no translations, so msgfmt writes no catalog"; continue; }; ./translator_test --verify $$f $$tmp/$$b.mo; done; rm -rf $$tmp

clean:
	rm -rf touch_test scroll_test translator_test translator_tsan fixtures/translator.mo geometry_test paint_test layout_test controller_test popover_test elements_test ui_test text_test imagedata_test out

.PHONY: all elements clean verify-lang translator_tsan
