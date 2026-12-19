# Tiny F1 26 - build with:  make        run with:  make run
# Needs Allegro 5 (macOS: brew install allegro) and pkg-config.

CXX      ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic
PKGS     := allegro-5 allegro_main-5 allegro_primitives-5 allegro_font-5 allegro_ttf-5 allegro_image-5 allegro_audio-5 allegro_acodec-5

CXXFLAGS += -Isrc $(shell pkg-config --cflags $(PKGS))
LDLIBS   += $(shell pkg-config --libs $(PKGS))

SRC    := $(shell find src -name '*.cpp')
OBJ    := $(SRC:src/%.cpp=build/%.o)
DEP    := $(OBJ:.o=.d)
TARGET := tinyf1

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CXX) $(OBJ) -o $@ $(LDLIBS)

build/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

run: $(TARGET)
	./$(TARGET)

sim: $(TARGET)
	./$(TARGET) --sim

clean:
	rm -rf build $(TARGET)

-include $(DEP)

.PHONY: all run sim clean
