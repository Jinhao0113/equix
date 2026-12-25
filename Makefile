CC      := x86_64-w64-mingw32-gcc
WINDRES := x86_64-w64-mingw32-windres
OBJDUMP := x86_64-w64-mingw32-objdump

ROOT_DIR   := $(CURDIR)
UI_DIR     := $(ROOT_DIR)/ui
NATIVE_DIR := $(ROOT_DIR)/native
BUILD_DIR  := $(NATIVE_DIR)/build
VENDOR_DIR := $(NATIVE_DIR)/vendor/webview2
DIST_DIR    := $(ROOT_DIR)/dist
RELEASE_DIR := $(ROOT_DIR)/release
VERSION     ?= 0.2.0

WV2_VER    := 1.0.2903.40
WV2_NUPKG  := $(VENDOR_DIR)/Microsoft.Web.WebView2.$(WV2_VER).nupkg
WV2_HDR    := $(VENDOR_DIR)/include/WebView2.h
WV2_LOADER := $(VENDOR_DIR)/x64/WebView2Loader.dll

CFLAGS := -std=c11 -O2 -Wall -Wextra -Wshadow -Wno-unused-parameter \
          -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -DCOBJMACROS -DCINTERFACE \
          -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 \
          -I$(NATIVE_DIR)/include \
          -I$(VENDOR_DIR)/include

LDFLAGS := -shared -static-libgcc \
           -Wl,--kill-at \
           -Wl,--enable-stdcall-fixup \
           -Wl,--subsystem,windows

LIBS := -lkernel32 -luser32 -lgdi32 -lole32 -loleaut32 -ladvapi32 -lshlwapi -lshell32 -luuid

NATIVE_SRCS := \
	$(NATIVE_DIR)/src/dllmain.c \
	$(NATIVE_DIR)/src/equix_guids.c \
	$(NATIVE_DIR)/src/equix_util.c \
	$(NATIVE_DIR)/src/equix_json.c \
	$(NATIVE_DIR)/src/equix_disp.c \
	$(NATIVE_DIR)/src/equix_mtef_ole.c \
	$(NATIVE_DIR)/src/equix_webview.c \
	$(NATIVE_DIR)/src/equix_ribbon.c \
	$(NATIVE_DIR)/src/equix_word.c \
	$(NATIVE_DIR)/src/equix_ppt.c \
	$(NATIVE_DIR)/src/equix_addin.c

NATIVE_OBJS := $(patsubst $(NATIVE_DIR)/src/%.c,$(BUILD_DIR)/%.o,$(NATIVE_SRCS))
TARGET_DLL  := $(BUILD_DIR)/Equix.dll

.PHONY: all vendor ui native test test-ui test-native test-wine dist installer release clean

all: vendor ui native dist

vendor: $(WV2_HDR) $(WV2_LOADER)

$(WV2_HDR) $(WV2_LOADER):
	@mkdir -p $(VENDOR_DIR)/include $(VENDOR_DIR)/x64
	@if [ ! -f "$(WV2_NUPKG)" ]; then \
		echo "Downloading Microsoft.Web.WebView2 $(WV2_VER)..."; \
		curl -fsSL -o "$(WV2_NUPKG)" "https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/$(WV2_VER)"; \
	fi
	@python3 -c 'import zipfile, pathlib; z=zipfile.ZipFile("$(WV2_NUPKG)"); \
		pathlib.Path("$(WV2_HDR)").write_bytes(z.read("build/native/include/WebView2.h")); \
		pathlib.Path("$(WV2_LOADER)").write_bytes(z.read("build/native/x64/WebView2Loader.dll"))'
	@echo "WebView2 vendor files extracted to $(VENDOR_DIR)"

ui:
	cd $(UI_DIR) && npm run build

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: $(NATIVE_DIR)/src/%.c $(WV2_HDR) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET_DLL): $(NATIVE_OBJS) $(NATIVE_DIR)/equix.def
	$(CC) $(LDFLAGS) -o $@ $(NATIVE_OBJS) $(NATIVE_DIR)/equix.def $(LIBS)
	@echo "Built $(TARGET_DLL)"

native: vendor $(TARGET_DLL)

$(BUILD_DIR)/test_native_units.exe: $(NATIVE_DIR)/tests/test_native_units.c \
	$(NATIVE_DIR)/src/equix_util.c $(NATIVE_DIR)/src/equix_json.c \
	$(NATIVE_DIR)/src/equix_mtef_ole.c $(NATIVE_DIR)/src/equix_ribbon.c \
	$(NATIVE_DIR)/src/equix_guids.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DEQUIX_UNIT_TEST -static-libgcc -o $@ $^ $(LIBS)

$(BUILD_DIR)/test_com_harness.exe: $(NATIVE_DIR)/tests/test_com_harness.c \
	$(NATIVE_DIR)/src/equix_guids.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -municode -static-libgcc -o $@ $^ $(LIBS)

test-ui:
	cd $(UI_DIR) && npm test

test-native: native $(BUILD_DIR)/test_native_units.exe $(BUILD_DIR)/test_com_harness.exe
	@echo "Verifying PE exports/imports..."
	@file $(TARGET_DLL)
	@$(OBJDUMP) -p $(TARGET_DLL) | grep -E "DLL Name:|Dll(CanUnloadNow|GetClassObject|RegisterServer|UnregisterServer)"

test: test-ui test-native

dist: ui native
	@rm -rf $(DIST_DIR)
	@mkdir -p $(DIST_DIR)/ui $(DIST_DIR)/scripts
	@cp $(TARGET_DLL) $(DIST_DIR)/Equix.dll
	@cp $(WV2_LOADER) $(DIST_DIR)/WebView2Loader.dll
	@cp -r $(UI_DIR)/dist/* $(DIST_DIR)/ui/
	@cp $(ROOT_DIR)/scripts/install-windows.bat $(DIST_DIR)/scripts/ 2>/dev/null || true
	@cp $(ROOT_DIR)/scripts/uninstall-windows.bat $(DIST_DIR)/scripts/ 2>/dev/null || true
	@cp $(ROOT_DIR)/scripts/install-offix.sh $(DIST_DIR)/scripts/ 2>/dev/null || true
	@cp $(ROOT_DIR)/scripts/uninstall-offix.sh $(DIST_DIR)/scripts/ 2>/dev/null || true
	@echo "Packaged Equix distribution in $(DIST_DIR)"

PAYLOAD_ZIP := $(BUILD_DIR)/equix_payload.zip
SETUP_RES   := $(BUILD_DIR)/equix_setup_res.o
SETUP_EXE   := $(BUILD_DIR)/Equix-Setup-v$(VERSION)-x64.exe

installer: dist
	@rm -f $(PAYLOAD_ZIP)
	@cd $(DIST_DIR) && zip -0 -q -r $(PAYLOAD_ZIP) .
	$(WINDRES) -I $(BUILD_DIR) $(NATIVE_DIR)/installer/equix_setup.rc -o $(SETUP_RES)
	$(CC) -std=c11 -O2 -Wall -Wextra -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN \
		-D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 \
		-DEQUIX_VERSION_W=L\"$(VERSION)\" \
		-mwindows -municode -static-libgcc \
		-o $(SETUP_EXE) $(NATIVE_DIR)/installer/equix_setup.c $(SETUP_RES) \
		-lkernel32 -luser32 -lole32 -ladvapi32 -lshell32 -lshlwapi
	@echo "Built installer $(SETUP_EXE)"

release: dist installer
	@rm -rf $(RELEASE_DIR)
	@mkdir -p $(RELEASE_DIR)
	@cp $(SETUP_EXE) $(RELEASE_DIR)/Equix-Setup-v$(VERSION)-x64.exe
	@cd $(DIST_DIR) && zip -9 -q -r $(RELEASE_DIR)/Equix-v$(VERSION)-windows-x64.zip .
	@tar -czf $(RELEASE_DIR)/Equix-v$(VERSION)-offix-linux.tar.gz -C $(DIST_DIR) .
	@cd $(RELEASE_DIR) && sha256sum Equix-* > SHA256SUMS.txt
	@echo "Release artifacts ready in $(RELEASE_DIR):"
	@ls -lh $(RELEASE_DIR)

clean:
	rm -rf $(BUILD_DIR) $(UI_DIR)/dist $(DIST_DIR) $(RELEASE_DIR)
