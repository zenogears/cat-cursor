# make            builds the engine
# make test       runs the checks that need no screen
# make run        starts the app from this folder
# make deb        builds the Debian package into build/
# make install    PREFIX=/usr DESTDIR=...
PREFIX  ?= /usr/local
DATA    := $(PREFIX)/share/cat-cursor
CXXFLAGS ?= -O2 -g
CXXFLAGS += -std=c++20 -Wall -Wextra -MMD
LIBS    := -lEGL -lOpenGL -lX11 -lXext -lXi -lXfixes -lXrandr -lXcursor
# cairo's development package is optional, see src/cairo.h
LIBS    += $(shell pkg-config --libs cairo 2>/dev/null || echo -l:libcairo.so.2)
OBJ     := $(patsubst src/%.cpp,build/%.o,$(wildcard src/*.cpp))

build/cat-engine: $(OBJ)
	$(CXX) $(LDFLAGS) -static-libstdc++ -static-libgcc -o $@ $^ $(LIBS) -pthread
build/%.o: src/%.cpp | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -DDATA_DIR='"$(DATA)"' -c -o $@ $<
build:
	mkdir -p build
-include $(OBJ:.o=.d)

test: build/cat-engine
	build/cat-engine --test
	python3 Languages/check.py
run: build/cat-engine
	./app/cat-cursor
clean:
	rm -rf build

install: build/cat-engine
	install -Dm755 build/cat-engine $(DESTDIR)$(PREFIX)/lib/cat-cursor/cat-engine
	install -Dm755 app/cat-cursor $(DESTDIR)$(PREFIX)/bin/cat-cursor
	install -d $(DESTDIR)$(DATA)/Sounds $(DESTDIR)$(DATA)/Languages
	install -m644 Sounds/*.wav $(DESTDIR)$(DATA)/Sounds/
	install -m644 Languages/*.json $(DESTDIR)$(DATA)/Languages/
	install -Dm644 app/cat-cursor.desktop $(DESTDIR)$(PREFIX)/share/applications/cat-cursor.desktop
	for s in 48 64 128 256; do install -Dm644 app/icons/$$s.png $(DESTDIR)$(PREFIX)/share/icons/hicolor/$${s}x$$s/apps/cat-cursor.png; done
deb:
	dpkg-buildpackage -us -uc -b $(DEBFLAGS)
	mkdir -p build && mv ../cat-cursor_*.deb build/ && rm -f ../cat-cursor_*.buildinfo ../cat-cursor_*.changes ../cat-cursor-dbgsym_*.ddeb

.PHONY: test run clean install deb
