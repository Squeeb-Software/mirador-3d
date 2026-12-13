# Mirador 3D - build for Debian GNU/Linux
# Copyright (C) 2026 librelifecode - SPDX-License-Identifier: GPL-3.0-or-later
# Build deps:  sudo apt install build-essential pkg-config libsdl3-dev libsdl3-image-dev
# (without libsdl3-image-dev it still builds, but can only import BMP textures)

APP      := mirador
VERSION  := 1.1.0
CXX      ?= g++
CXXFLAGS ?= -O2 -g0
CXXFLAGS += -std=c++17 -pthread -Wall -Wextra -Wno-unused-parameter -fno-math-errno
CPPFLAGS += $(shell pkg-config --cflags sdl3) -DMIRADOR_VERSION='"$(VERSION)"'
LDLIBS   += $(shell pkg-config --libs sdl3) -pthread

# SDL3_image adds PNG/JPG/WebP/... texture import (dpkg-shlibdeps picks up the runtime library)
ifeq ($(shell pkg-config --exists sdl3-image && echo yes),yes)
CPPFLAGS += $(shell pkg-config --cflags sdl3-image) -DHAVE_SDL_IMAGE
LDLIBS   += $(shell pkg-config --libs sdl3-image)
endif

SRC := $(wildcard src/*.cpp)
OBJ := $(patsubst src/%.cpp,build/obj/%.o,$(SRC))

PREFIX  ?= /usr/local
DESTDIR ?=

.PHONY: all clean run install uninstall deb apt-repo version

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
	install -Dm644 packaging/mirador-3d.xml "$(DESTDIR)$(PREFIX)/share/mime/packages/mirador-3d.xml"
	install -Dm644 packaging/mirador.1 "$(DESTDIR)$(PREFIX)/share/man/man1/mirador.1"

uninstall:
	rm -f "$(DESTDIR)$(PREFIX)/bin/$(APP)" "$(DESTDIR)$(PREFIX)/share/applications/mirador.desktop" \
	      "$(DESTDIR)$(PREFIX)/share/icons/hicolor/256x256/apps/mirador.png" \
	      "$(DESTDIR)$(PREFIX)/share/mime/packages/mirador-3d.xml" \
	      "$(DESTDIR)$(PREFIX)/share/man/man1/mirador.1"

# Build a .deb package:  make deb  ->  build/mirador-3d_$(VERSION)_<arch>.deb
# Needs dpkg-dev (part of build-essential).
ARCH := $(shell dpkg --print-architecture 2>/dev/null)
DEB  := build/mirador-3d_$(VERSION)_$(ARCH).deb
DOC  := build/deb/usr/share/doc/mirador-3d

deb: $(DEB)

$(DEB): $(APP) build/mirador.png packaging/control.in packaging/copyright packaging/changelog \
        packaging/mirador.1 packaging/mirador.desktop packaging/mirador-3d.xml
	rm -rf build/deb
	$(MAKE) --no-print-directory install DESTDIR="$(CURDIR)/build/deb" PREFIX=/usr
	strip --strip-unneeded --remove-section=.comment --remove-section=.note build/deb/usr/bin/$(APP)
	gzip -9n build/deb/usr/share/man/man1/mirador.1
	install -Dm644 packaging/copyright $(DOC)/copyright
	gzip -9nc packaging/changelog > $(DOC)/changelog.gz
	chmod 644 $(DOC)/changelog.gz
	mkdir -p build/deb/DEBIAN build/shlibs/debian
	printf 'Source: mirador-3d\n\nPackage: mirador-3d\nArchitecture: any\n' > build/shlibs/debian/control
	cd build/shlibs && dpkg-shlibdeps -O ../deb/usr/bin/$(APP) | sed -n 's/^shlibs:Depends=//p' > ../depends
	test -s build/depends
	sed -e 's/@VERSION@/$(VERSION)/' -e 's/@ARCH@/$(ARCH)/' -e "s/@DEPENDS@/$$(cat build/depends)/" \
	    -e "s/@SIZE@/$$(du -sk --apparent-size build/deb/usr | cut -f1)/" packaging/control.in > build/deb/DEBIAN/control
	cd build/deb && find usr -type f -print0 | sort -z | xargs -0 md5sum > DEBIAN/md5sums
	dpkg-deb --root-owner-group -Zxz --build build/deb $@

# Stage a signed APT repository from every .deb in build/ (see packaging/apt-repo.sh)
apt-repo: $(DEB)
	packaging/apt-repo.sh build public

version:
	@echo $(VERSION)

clean:
	rm -rf build public $(APP)
