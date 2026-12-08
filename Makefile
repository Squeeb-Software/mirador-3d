# Mirador 3D - build for Debian GNU/Linux
# Copyright (C) 2026 librelifecode - SPDX-License-Identifier: GPL-3.0-or-later
# Build deps:  sudo apt install build-essential pkg-config libsdl3-dev

APP      := mirador
VERSION  := 1.0.0~beta2
CXX      ?= g++
CXXFLAGS ?= -O2 -g0
CXXFLAGS += -std=c++17 -pthread -Wall -Wextra -Wno-unused-parameter -fno-math-errno
CPPFLAGS += $(shell pkg-config --cflags sdl3) -DMIRADOR_VERSION='"$(VERSION)"'
LDLIBS   += $(shell pkg-config --libs sdl3) -pthread

SRC := $(wildcard src/*.cpp)
OBJ := $(patsubst src/%.cpp,build/obj/%.o,$(SRC))

PREFIX  ?= /usr/local
DESTDIR ?=

.PHONY: all clean run install uninstall deb

all: $(APP)

$(APP): $(OBJ)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

build/obj/%.o: src/%.cpp $(wildcard src/*.h) Makefile | build/obj
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c -o $@ $<

build/obj:
	mkdir -p $@

run: $(APP)
	./$(APP)

build/mirador.png: $(APP)
	./$(APP) --icon $@ 256

install: $(APP) build/mirador.png
	install -Dm755 $(APP) "$(DESTDIR)$(PREFIX)/bin/$(APP)"
	install -Dm644 packaging/mirador.desktop "$(DESTDIR)$(PREFIX)/share/applications/mirador.desktop"
	install -Dm644 build/mirador.png "$(DESTDIR)$(PREFIX)/share/icons/hicolor/256x256/apps/mirador.png"

uninstall:
	rm -f "$(DESTDIR)$(PREFIX)/bin/$(APP)" "$(DESTDIR)$(PREFIX)/share/applications/mirador.desktop" \
	      "$(DESTDIR)$(PREFIX)/share/icons/hicolor/256x256/apps/mirador.png"

# Build a .deb package:  make deb  ->  build/mirador-3d_$(VERSION)_<arch>.deb
deb: $(APP) build/mirador.png
	rm -rf build/deb
	$(MAKE) install DESTDIR="$(CURDIR)/build/deb" PREFIX=/usr
	strip build/deb/usr/bin/$(APP)
	install -Dm644 packaging/copyright build/deb/usr/share/doc/mirador-3d/copyright
	mkdir -p build/deb/DEBIAN
	sed -e 's/@VERSION@/$(VERSION)/' -e "s/@ARCH@/$$(dpkg --print-architecture)/" \
	    -e "s/@SIZE@/$$(du -sk build/deb/usr | cut -f1)/" packaging/control.in > build/deb/DEBIAN/control
	dpkg-deb --root-owner-group --build build/deb build/mirador-3d_$(VERSION)_$$(dpkg --print-architecture).deb

clean:
	rm -rf build $(APP)
