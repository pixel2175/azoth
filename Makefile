# Thin wrapper around meson and ninja.
# Extra setup options: make MESONFLAGS=...
BUILDDIR = build
PREFIX = /usr/local

all: $(BUILDDIR)/build.ninja
	ninja -C $(BUILDDIR)

$(BUILDDIR)/build.ninja:
	meson setup $(BUILDDIR) --prefix=$(PREFIX) $(MESONFLAGS)

install: all
	ninja -C $(BUILDDIR) install

uninstall: $(BUILDDIR)/build.ninja
	ninja -C $(BUILDDIR) uninstall

clean:
	rm -rf $(BUILDDIR)

.PHONY: all install uninstall clean
