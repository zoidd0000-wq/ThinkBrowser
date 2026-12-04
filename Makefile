CXX := g++
WINDRES := windres
CXXFLAGS := -std=c++20 -O3 -DNDEBUG -Wall -Wextra -Wno-missing-field-initializers -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -DNOMINMAX -Isrc -Ithird_party -MMD -MP
LDFLAGS := -mwindows -static -static-libgcc -static-libstdc++ -ld3d11 -ldxgi -ld3dcompiler -ldwrite -lole32 -luuid -luser32 -lgdi32

BUILD_DIR := build
TARGET := $(BUILD_DIR)/think.exe
SRCS := src/main.cpp src/window.cpp src/tabs.cpp src/net.cpp src/ui.cpp src/gfx.cpp
OBJS := $(patsubst src/%.cpp,$(BUILD_DIR)/%.o,$(SRCS)) $(BUILD_DIR)/resource.o
DEPS := $(patsubst src/%.cpp,$(BUILD_DIR)/%.d,$(SRCS))

all: $(TARGET)

$(BUILD_DIR):
	cmd /c "if not exist $(BUILD_DIR) mkdir $(BUILD_DIR)"

$(TARGET): $(OBJS) | $(BUILD_DIR)
	$(CXX) $(OBJS) -o $@ $(LDFLAGS)

$(BUILD_DIR)/%.o: src/%.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/resource.o: assets/resource.rc assets/intervar.ttf assets/WebView2Loader.dll | $(BUILD_DIR)
	$(WINDRES) $< --include-dir=assets -O coff -o $@

-include $(DEPS)

clean:
	cmd /c "if exist $(BUILD_DIR) rmdir /s /q $(BUILD_DIR)"

.PHONY: all clean