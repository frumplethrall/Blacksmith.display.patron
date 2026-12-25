# Standalone Blacksmith Patron: display.patron
# Builds strictly against an installed Blacksmith SDK (zero Blacksmith repo access).

BLACKSMITH_SDK      ?= $(HOME)/Library/Application Support/Blacksmith/SDK
PATRONS_INSTALL_DIR ?= $(HOME)/Library/Application Support/Blacksmith/Patrons
DESTDIR             ?=
RELEASE_DIR         ?= $(abspath $(CURDIR)/../..)/Release Build

_BS_SP              := $(subst ,, )
include $(subst $(_BS_SP),\$(_BS_SP),$(BLACKSMITH_SDK))/share/blacksmith-sdk.mk

PATRON_NAME     := display
PATRON_TITLE    := Blacksmith Display & DXGI Patron
PATRON_VERSION  := 0.2.0.1
PATRON_PROVIDES := driver.display, driver.dxgi, guest.rpc.dxgi
PATRON_REQUIRES := 

BUILD      := build
OBJ        := $(BUILD)/obj
GEN        := $(BUILD)/gen
BUNDLE     := $(BUILD)/$(PATRON_NAME).patron
BUNDLE_BIN := $(BUNDLE)/Contents/MacOS/$(PATRON_NAME)

WINE_GEN_PE_C   := $(GEN)/dxgi_wine_pe.c
WINE_GEN_HOST_H := $(GEN)/dxgi_wine_host.h
WINE_GEN_HOST_C := $(GEN)/dxgi_wine_host.c
WINE_GEN_ALL    := $(WINE_GEN_PE_C) $(WINE_GEN_HOST_H) $(WINE_GEN_HOST_C)

WINE_DIR        := $(BUILD)/wine
WINE_PE_DIR     := wine/dxgi_pe
WINE_PE_SRCS    := $(WINE_PE_DIR)/dxgi_pe_exports.c $(WINE_PE_DIR)/dxgi_pe_output.c \
                   $(WINE_PE_DIR)/dxgi_pe_adapter.c $(WINE_PE_DIR)/dxgi_pe_swapchain.c \
                   $(WINE_PE_DIR)/dxgi_pe_factory.c
WINE_PE_DEF     := $(WINE_PE_DIR)/dxgi.def
WINE_EC_OBJS    := $(OBJ)/pe_ec_dxgi_rpc.o $(OBJ)/pe_ec_bridge.o $(patsubst $(WINE_PE_DIR)/%.c,$(OBJ)/pe_ec_%.o,$(WINE_PE_SRCS))
WINE_X64_OBJS   := $(OBJ)/pe_x64_dxgi_rpc.o $(OBJ)/pe_x64_bridge.o $(patsubst $(WINE_PE_DIR)/%.c,$(OBJ)/pe_x64_%.o,$(WINE_PE_SRCS))
WINE_I386_OBJS  := $(OBJ)/pe_i386_dxgi_rpc.o $(OBJ)/pe_i386_bridge.o $(patsubst $(WINE_PE_DIR)/%.c,$(OBJ)/pe_i386_%.o,$(WINE_PE_SRCS))
WINE_EC_DLL     := $(WINE_DIR)/arm64ec/dxgi.dll
WINE_X64_DLL    := $(WINE_DIR)/x64/dxgi.dll
WINE_I386_DLL   := $(WINE_DIR)/i386/dxgi.dll
WINE_PE_DLLS    := $(strip $(if $(BS_PE_EC_CC),$(WINE_EC_DLL)) $(if $(BS_PE_X64_CC),$(WINE_X64_DLL)) $(if $(BS_PE_I386_CC),$(WINE_I386_DLL)))

C_SRCS     := src/p_display_core.c src/p_display_kit_dxgi.c src/p_display_kit_dxgi_sc.c src/p_display_kit_dxgi_rpc.c src/p_display_selftest.c
OBJS       := $(patsubst src/%.c,$(OBJ)/%.o,$(C_SRCS)) $(OBJ)/dxgi_wine_host.o
ENTRY_OBJ  := $(OBJ)/p_entry_$(PATRON_NAME).o
LOCAL_INC  := -Iinclude -Isrc -I$(GEN)

.PHONY: all audit test install release clean

all: $(BUNDLE_BIN)

$(OBJ) $(GEN) $(BUILD):
	@mkdir -p $@

$(WINE_GEN_ALL): wine_bridge.conf | $(GEN)
	"$(BS_SDK_WINEGEN)" wine_bridge.conf --out-dir $(GEN)

$(OBJ)/%.o: src/%.c $(WINE_GEN_HOST_H) | $(OBJ)
	$(BS_CC) $(BS_PATRON_CFLAGS) $(LOCAL_INC) -MMD -MP -c $< -o $@

$(OBJ)/dxgi_wine_host.o: $(WINE_GEN_HOST_C) $(WINE_GEN_HOST_H) | $(OBJ)
	$(BS_CC) $(BS_PATRON_CFLAGS) $(LOCAL_INC) -c $< -o $@

$(GEN)/dxgi_wine_pe_int.c: $(WINE_GEN_PE_C) | $(GEN)
	@sed 's/__declspec(dllexport)//g' $< > $@

$(OBJ)/pe_ec_dxgi_rpc.o: $(GEN)/dxgi_wine_pe_int.c | $(OBJ)
	"$(BS_PE_EC_CC)" $(BS_PE_CFLAGS) -c $< -o $@
$(OBJ)/pe_ec_bridge.o: $(BS_SDK_WINE_BRIDGE_C_MK) | $(OBJ)
	"$(BS_PE_EC_CC)" $(BS_PE_CFLAGS) -c "$<" -o $@
$(OBJ)/pe_ec_%.o: $(WINE_PE_DIR)/%.c $(WINE_PE_DIR)/dxgi_pe_internal.h | $(OBJ)
	"$(BS_PE_EC_CC)" $(BS_PE_CFLAGS) -I$(WINE_PE_DIR) -c $< -o $@
$(WINE_EC_DLL): $(WINE_EC_OBJS) $(WINE_PE_DEF) | $(BUILD)
	@mkdir -p $(dir $@)
	"$(BS_PE_EC_CC)" $(BS_PE_EC_LDFLAGS) -Wl,--out-implib,$(WINE_DIR)/arm64ec/libdxgi.dll.a $(WINE_EC_OBJS) $(WINE_PE_DEF) -o $@

$(OBJ)/pe_x64_dxgi_rpc.o: $(GEN)/dxgi_wine_pe_int.c | $(OBJ)
	"$(BS_PE_X64_CC)" $(BS_PE_CFLAGS) -c $< -o $@
$(OBJ)/pe_x64_bridge.o: $(BS_SDK_WINE_BRIDGE_C_MK) | $(OBJ)
	"$(BS_PE_X64_CC)" $(BS_PE_CFLAGS) -c "$<" -o $@
$(OBJ)/pe_x64_%.o: $(WINE_PE_DIR)/%.c $(WINE_PE_DIR)/dxgi_pe_internal.h | $(OBJ)
	"$(BS_PE_X64_CC)" $(BS_PE_CFLAGS) -I$(WINE_PE_DIR) -c $< -o $@
$(WINE_X64_DLL): $(WINE_X64_OBJS) $(WINE_PE_DEF) | $(BUILD)
	@mkdir -p $(dir $@)
	"$(BS_PE_X64_CC)" $(BS_PE_X64_LDFLAGS) -Wl,--out-implib,$(WINE_DIR)/x64/libdxgi.dll.a $(WINE_X64_OBJS) $(WINE_PE_DEF) -o $@

$(OBJ)/pe_i386_dxgi_rpc.o: $(GEN)/dxgi_wine_pe_int.c | $(OBJ)
	"$(BS_PE_I386_CC)" $(BS_PE_CFLAGS) -c $< -o $@
$(OBJ)/pe_i386_bridge.o: $(BS_SDK_WINE_BRIDGE_C_MK) | $(OBJ)
	"$(BS_PE_I386_CC)" $(BS_PE_CFLAGS) -c "$<" -o $@
$(OBJ)/pe_i386_%.o: $(WINE_PE_DIR)/%.c $(WINE_PE_DIR)/dxgi_pe_internal.h | $(OBJ)
	"$(BS_PE_I386_CC)" $(BS_PE_CFLAGS) -I$(WINE_PE_DIR) -c $< -o $@
$(WINE_I386_DLL): $(WINE_I386_OBJS) $(WINE_PE_DEF) | $(BUILD)
	@mkdir -p $(dir $@)
	"$(BS_PE_I386_CC)" $(BS_PE_I386_LDFLAGS) -Wl,--out-implib,$(WINE_DIR)/i386/libdxgi.dll.a $(WINE_I386_OBJS) $(WINE_PE_DEF) -o $@

$(ENTRY_OBJ): $(BS_SDK_ENTRY_C_MK) | $(OBJ)
	$(BS_CC) $(BS_PATRON_CFLAGS) -DBS_PATRON_ENTRY_FN=p_$(PATRON_NAME)_get_contract_v1 \
		-DBS_PATRON_META_STEM='"$(PATRON_NAME)"' -DBS_PATRON_META_TITLE='"$(PATRON_TITLE)"' \
		-c "$<" -o $@

$(BUNDLE_BIN): $(OBJS) $(ENTRY_OBJ) $(BS_SDK_HOST_LIB_MK) $(WINE_PE_DLLS) wine/display_wine.conf display.test | $(BUILD)
	$(BS_CC) $(BS_PATRON_LDFLAGS) -o $(OBJ)/$(PATRON_NAME).bin $(OBJS) $(ENTRY_OBJ) "$(BS_SDK_HOST_LIB)"
	"$(BS_SDK_PACK)" --name "$(PATRON_NAME)" --bin "$(OBJ)/$(PATRON_NAME).bin" --out "$(BUNDLE)" \
		--title "$(PATRON_TITLE)" --version "$(PATRON_VERSION)" \
		--min-sdk "$(BS_PATRON_MIN_SDK)" \
		--provides "$(PATRON_PROVIDES)" --requires "$(PATRON_REQUIRES)" \
		--test display.test \
		$(if $(WINE_PE_DLLS),--wine-dir "$(WINE_DIR)" --wine-conf "wine/display_wine.conf")
	@rm -f "$(OBJ)/$(PATRON_NAME).bin"

audit: all
	@test -f $(BUNDLE_BIN) || { echo "[FAIL] missing $(BUNDLE_BIN)"; exit 1; }
	@test -f $(BUNDLE)/Contents/Info.plist || { echo "[FAIL] missing Info.plist"; exit 1; }
	@test -f $(BUNDLE)/Contents/Resources/manifest.conf || { echo "[FAIL] missing manifest.conf"; exit 1; }
	@test -f $(BUNDLE)/Contents/Resources/display.test || { echo "[FAIL] missing display.test"; exit 1; }
	@grep -qE '^provides[[:space:]]*=.*driver\.display' $(BUNDLE)/Contents/Resources/manifest.conf || { echo "[FAIL] missing driver.display"; exit 1; }
	@grep -qE '^provides[[:space:]]*=.*driver\.dxgi' $(BUNDLE)/Contents/Resources/manifest.conf || { echo "[FAIL] missing driver.dxgi"; exit 1; }
	@grep -qE '^provides[[:space:]]*=.*guest\.rpc\.dxgi' $(BUNDLE)/Contents/Resources/manifest.conf || { echo "[FAIL] missing guest.rpc.dxgi"; exit 1; }
	@grep -qx 'version = $(PATRON_VERSION)' $(BUNDLE)/Contents/Resources/manifest.conf || { echo "[FAIL] manifest version != $(PATRON_VERSION)"; exit 1; }
	@grep -qx 'min_sdk_version = $(BS_PATRON_MIN_SDK)' $(BUNDLE)/Contents/Resources/manifest.conf || { echo "[FAIL] manifest min_sdk_version != $(BS_PATRON_MIN_SDK)"; exit 1; }
	@[ "$$(plutil -extract BSFullVersion raw $(BUNDLE)/Contents/Info.plist 2>/dev/null)" = "$(PATRON_VERSION)" ] || { echo "[FAIL] Info.plist BSFullVersion != $(PATRON_VERSION)"; exit 1; }
	@otool -hv $(BUNDLE_BIN) | grep -q 'BUNDLE' || { echo "[FAIL] $(BUNDLE_BIN) is not MH_BUNDLE"; exit 1; }
	@exp=$$(nm -gU $(BUNDLE_BIN) | awk '{print $$3}' | sort); \
	  [ "$$exp" = "_bs_forge_plugin_get_abi_v1" ] || { echo "[FAIL] bad exports: $$exp"; exit 1; }
	@bad_fw=$$(otool -L $(BUNDLE_BIN) | tail -n +2 | grep -E '/System/Library/Frameworks/' || true); \
	  [ -z "$$bad_fw" ] || { echo "[FAIL] forbidden Apple framework: $$bad_fw"; exit 1; }
	@bad_dep=$$(otool -L $(BUNDLE_BIN) | tail -n +2 | grep -vE '^[[:space:]]*(/usr/lib/|@rpath/|@loader_path/)' || true); \
	  [ -z "$$bad_dep" ] || { echo "[FAIL] unexpected dylib dep: $$bad_dep"; exit 1; }
	@otool -L $(BUNDLE_BIN) | tail -n +2 | awk '{print $$1}' | grep -qx '@rpath/blacksmith.bsmith' || { echo "[FAIL] missing @rpath/blacksmith.bsmith dep"; exit 1; }
	@bad_dylib=$$(otool -L $(BUNDLE_BIN) | tail -n +2 | awk '{print $$1}' | grep '\.dylib$$' | grep -vE '^(/System/|/usr/lib/)' || true); \
	  [ -z "$$bad_dylib" ] || { echo "[FAIL] legacy non-system .dylib dep (must use .bsmith): $$bad_dylib"; exit 1; }
	@if nm -u $(BUNDLE_BIN) | grep -E '_bs_(core|host|ingress|window|surface_window|anvil|tongs|cast|smelter)_|_core_(sync|resource|shader|cmd|polish|display)_'; then \
	  echo "[FAIL] forbidden direct Blacksmith internal symbol import!"; exit 1; \
	fi
	@if nm -m $(OBJS) $(ENTRY_OBJ) | grep -E '__DATA,__(data|bss|common)' | grep -v '__DATA,__const' | grep -v 'non-external ltmp'; then \
	  echo "[FAIL] Rule-6 mutable global detected!"; exit 1; \
	fi
	@if nm -u $(OBJS) | grep -E '[[:space:]]_(getenv|malloc|calloc|realloc|free|memcpy|memmove|memset|memcmp|pthread_mutex_|os_unfair_lock_)'; then \
	  echo "[FAIL] forbidden raw libc/OS symbol in display.patron!"; exit 1; \
	fi
	@if grep -qE '^[[:space:]]*static[[:space:]]+inline\b' include/p_display_contract.h src/p_display_internal.h src/p_display_kit_dxgi_internal.h $(WINE_GEN_HOST_H) $(WINE_PE_DIR)/dxgi_pe_internal.h; then \
	  echo "[FAIL] static inline forbidden in pure-C23 headers"; exit 1; \
	fi
	@if [ -n "$(WINE_PE_DLLS)" ]; then \
	  grep -q '^wine_fallback_cap_dll = driver\.dxgi : dxgi\.dll' $(BUNDLE)/Contents/Resources/manifest.conf || { echo "[FAIL] missing wine_fallback_cap_dll driver.dxgi"; exit 1; }; \
	  ro="$$(dirname "$(BS_PE_EC_CC)")/llvm-readobj"; \
	  for a in arm64ec x64 i386; do \
	    dll="$(BUNDLE)/Contents/Resources/wine/$$a/dxgi.dll"; \
	    test -s "$$dll" || { echo "[FAIL] missing bundled wine/$$a/dxgi.dll"; exit 1; }; \
	    for sym in CreateDXGIFactory CreateDXGIFactory1 CreateDXGIFactory2 DXGIDeclareAdapterRemovalSupport DXGIGetDebugInterface1; do \
	      "$$ro" --coff-exports "$$dll" | grep -qE "Name:[[:space:]]*$$sym$$" || { echo "[FAIL] $$a dxgi.dll missing $$sym"; exit 1; }; \
	    done; \
	    if "$$ro" --coff-exports "$$dll" | grep -qE 'Name:[[:space:]]*DxgiRpc'; then echo "[FAIL] $$a leaked DxgiRpc*"; exit 1; fi; \
	    if "$$ro" --coff-imports "$$dll" | grep -iqE 'Name:[[:space:]]*(user32|vulkan-1)\.dll'; then echo "[FAIL] $$a forbidden user32/vulkan-1 import"; exit 1; fi; \
	  done; \
	  for nm_p in "$$(dirname "$(BS_PE_EC_CC)")/arm64ec-w64-mingw32-nm:$(WINE_EC_OBJS)" "$$(dirname "$(BS_PE_I386_CC)")/i686-w64-mingw32-nm:$(WINE_I386_OBJS)"; do \
	    nmb="$${nm_p%%:*}"; objs="$${nm_p#*:}"; \
	    bad=$$("$$nmb" -u $$objs | grep -E '(^|[[:space:]])_?(memcpy|memmove|memset|memcmp|malloc|calloc|realloc|free)$$' || true); \
	    [ -z "$$bad" ] || { echo "[FAIL] forbidden PE CRT reloc: $$bad"; exit 1; }; \
	  done; \
	fi
	@codesign --verify --deep --strict $(BUNDLE) || { echo "[FAIL] codesign verify failed"; exit 1; }
	@python3 "$(BS_SDK_SOURCE_AUDIT)" --check-source blacksmith-source.json --patron-manifest "$(BUNDLE)/Contents/Resources/manifest.conf" --version-header "$(BS_SDK_INCDIR)/bs_abi_version.h"
	@echo "[PASS] $(PATRON_NAME).patron standalone SDK audit clean (MH_BUNDLE + 3-arch dxgi.dll + display.test, 1 export, 0 frameworks, 0 globals, 0 raw libc/CRT relocs, codesign OK)"

test: audit
	$(BS_CC) $(BS_HOST_CFLAGS) -Iinclude tests/test_p_display.c $(OBJS) $(BS_HOST_LDFLAGS) -o $(BUILD)/test_p_display
	$(BS_CC) $(BS_HOST_CFLAGS) -Iinclude tests/test_p_display_dxgi_gpu.c $(BS_HOST_LDFLAGS) -o $(BUILD)/test_p_display_dxgi_gpu
	@if [ -n "$(WINE_PE_DLLS)" ]; then \
	  mkdir -p $(BUILD)/tests && \
	  "$(BS_PE_EC_CC)" -O2 -std=c23 -Wall -Wextra -Werror tests/win32/test_dxgi_pe_smoke.c $(WINE_DIR)/arm64ec/libdxgi.dll.a -ldxguid -o $(BUILD)/tests/test_dxgi_smoke_ec.exe && \
	  "$(BS_PE_X64_CC)" -O2 -std=c23 -Wall -Wextra -Werror tests/win32/test_dxgi_pe_smoke.c $(WINE_DIR)/x64/libdxgi.dll.a -ldxguid -o $(BUILD)/tests/test_dxgi_smoke_x64.exe && \
	  "$(BS_PE_I386_CC)" -O2 -std=c23 -Wall -Wextra -Werror tests/win32/test_dxgi_pe_smoke.c $(WINE_DIR)/i386/libdxgi.dll.a -ldxguid -o $(BUILD)/tests/test_dxgi_smoke_i386.exe && \
	  echo "[PASS] 3-arch Win32 PE smoke exes linked cleanly against dxgi.dll import libs"; \
	fi
	MTL_DEBUG_LAYER=1 $(BUILD)/test_p_display
	MTL_DEBUG_LAYER=1 BS_CORE_STRICT=1 $(BUILD)/test_p_display_dxgi_gpu

install: all
	@mkdir -p "$(DESTDIR)$(PATRONS_INSTALL_DIR)"
	@rm -rf "$(DESTDIR)$(PATRONS_INSTALL_DIR)/$(PATRON_NAME).patron"
	@cp -R "$(BUNDLE)" "$(DESTDIR)$(PATRONS_INSTALL_DIR)/"
	@echo "[OK] Installed $(PATRON_NAME).patron -> $(DESTDIR)$(PATRONS_INSTALL_DIR)/"

release: audit
	@mkdir -p "$(RELEASE_DIR)/Patrons" "$(BUILD)/release"
	@rm -rf "$(RELEASE_DIR)/Patrons/$(PATRON_NAME).patron" "$(BUILD)/release/$(PATRON_NAME).patron.zip" "$(BUILD)/release/blacksmith-source.json"
	@cp -R "$(BUNDLE)" "$(RELEASE_DIR)/Patrons/"
	@codesign --verify --deep --strict "$(RELEASE_DIR)/Patrons/$(PATRON_NAME).patron" || { echo "[FAIL] codesign verify failed on released $(PATRON_NAME).patron"; exit 1; }
	@/usr/bin/ditto -c -k --keepParent "$(BUNDLE)" "$(BUILD)/release/$(PATRON_NAME).patron.zip"
	@python3 "$(BS_SDK_SOURCE_AUDIT)" --stamp-release \
		--source blacksmith-source.json \
		--out "$(BUILD)/release/blacksmith-source.json" \
		--tag "v$(PATRON_VERSION)" \
		--version "$(PATRON_VERSION)" \
		--asset "patron=$(BUILD)/release/$(PATRON_NAME).patron.zip"
	@echo "[OK] Staged $(PATRON_NAME).patron release -> $(RELEASE_DIR)/Patrons/$(PATRON_NAME).patron & $(BUILD)/release/$(PATRON_NAME).patron.zip"

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d)
