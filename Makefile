PREFIX ?= $(HOME)/.local
BUILD_DIR ?= build
BUILD_TYPE ?= Release
CMAKE ?= cmake
CTEST ?= ctest
GENERATOR ?= $(shell command -v ninja >/dev/null 2>&1 && echo Ninja || echo "Unix Makefiles")

# Auto-detect user-local Qt6/libmpv SDK prefix when present (keeps CMakeLists.txt distro-agnostic)
LOCAL_SDK_DIR := $(HOME)/.local/usr
ifneq ($(wildcard $(LOCAL_SDK_DIR)/lib/x86_64-linux-gnu/cmake/Qt6),)
    CMAKE_PREFIX_ARG := -DCMAKE_PREFIX_PATH=$(LOCAL_SDK_DIR) \
        -DOPENGL_INCLUDE_DIR=$(LOCAL_SDK_DIR)/include \
        -DOPENGL_opengl_LIBRARY=/usr/lib/x86_64-linux-gnu/libOpenGL.so.0 \
        -DOPENGL_glx_LIBRARY=/usr/lib/x86_64-linux-gnu/libGLX.so.0 \
        -DOPENGL_EGL_INCLUDE_DIR=$(LOCAL_SDK_DIR)/include \
        -DX11_X11_INCLUDE_PATH=$(LOCAL_SDK_DIR)/include \
        -DX11_X11_LIB=/usr/lib/x86_64-linux-gnu/libX11.so.6
    LOCAL_LD_ENV := LD_LIBRARY_PATH="$(LOCAL_SDK_DIR)/lib/x86_64-linux-gnu:$(HOME)/.local/lib:$${LD_LIBRARY_PATH}"
endif
ifneq ($(wildcard $(LOCAL_SDK_DIR)/lib/x86_64-linux-gnu/pkgconfig/mpv.pc),)
    PKG_CONFIG_ENV := PKG_CONFIG_PATH="$(LOCAL_SDK_DIR)/lib/x86_64-linux-gnu/pkgconfig:$${PKG_CONFIG_PATH}"
    LOCAL_MPV_ARGS := -DMPV_INCLUDE_DIR=$(LOCAL_SDK_DIR)/include -DMPV_LIBRARY=$(HOME)/.local/lib/libmpv.so
endif

.PHONY: all configure test install uninstall clean package

all: configure
	$(LOCAL_LD_ENV) $(CMAKE) --build $(BUILD_DIR) -j$(shell nproc 2>/dev/null || echo 2)

configure:
	$(LOCAL_LD_ENV) $(PKG_CONFIG_ENV) $(CMAKE) -S . -B $(BUILD_DIR) -G "$(GENERATOR)" \
		-DCMAKE_BUILD_TYPE=$(BUILD_TYPE) \
		-DCMAKE_INSTALL_PREFIX=$(PREFIX) \
		$(CMAKE_PREFIX_ARG) $(LOCAL_MPV_ARGS)

test: all
	$(LOCAL_LD_ENV) $(CTEST) --test-dir $(BUILD_DIR) --output-on-failure

install: all
	$(LOCAL_LD_ENV) $(CMAKE) --install $(BUILD_DIR)
	update-desktop-database $(PREFIX)/share/applications 2>/dev/null || true

uninstall:
	rm -f $(PREFIX)/bin/pet-player
	rm -f $(PREFIX)/share/applications/io.github.alemran0.PetPlayer.desktop
	rm -f $(PREFIX)/share/metainfo/io.github.alemran0.PetPlayer.metainfo.xml
	rm -f $(PREFIX)/share/icons/hicolor/scalable/apps/io.github.alemran0.PetPlayer.svg
	rm -f $(PREFIX)/share/icons/hicolor/*/apps/io.github.alemran0.PetPlayer.png
	update-desktop-database $(PREFIX)/share/applications 2>/dev/null || true

package: all
	rm -rf $(BUILD_DIR)/deb_root
	DESTDIR="$(CURDIR)/$(BUILD_DIR)/deb_root" $(LOCAL_LD_ENV) $(CMAKE) --install $(BUILD_DIR) --prefix /usr
	mkdir -p $(BUILD_DIR)/deb_root/DEBIAN
	cp packaging/debian/control.deb $(BUILD_DIR)/deb_root/DEBIAN/control
	cp packaging/debian/postinst $(BUILD_DIR)/deb_root/DEBIAN/postinst
	cp packaging/debian/postrm $(BUILD_DIR)/deb_root/DEBIAN/postrm
	chmod 755 $(BUILD_DIR)/deb_root/DEBIAN/postinst $(BUILD_DIR)/deb_root/DEBIAN/postrm
	dpkg-deb --root-owner-group --build $(BUILD_DIR)/deb_root pet-player_1.0.0_amd64.deb

clean:
	rm -rf $(BUILD_DIR) bin
