PREFIX ?= /usr/local
DEST = $(DESTDIR)$(PREFIX)

all:
	cmake -S putty -B build -DCMAKE_BUILD_TYPE=Release
	cmake --build build -j $(shell nproc)

install:
	install -Dm755 build/rhinossh $(DEST)/bin/rhinossh
	install -Dm755 build/rhinossh-pscp $(DEST)/bin/rhinossh-pscp
	install -Dm644 rhinossh.desktop $(DEST)/share/applications/rhinossh.desktop
	install -Dm644 rhinossh.png $(DEST)/share/icons/hicolor/256x256/apps/rhinossh.png

uninstall:
	rm -f $(DEST)/bin/rhinossh $(DEST)/bin/rhinossh-pscp \
		$(DEST)/share/applications/rhinossh.desktop \
		$(DEST)/share/icons/hicolor/256x256/apps/rhinossh.png

clean:
	rm -rf build

.PHONY: all install uninstall clean
