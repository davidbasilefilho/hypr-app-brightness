# g++ marks some symbols as unique, which keeps a plugin from unloading
ifeq ($(CXX),g++)
    EXTRA_FLAGS = -fno-gnu-unique
else
    EXTRA_FLAGS =
endif

CXXFLAGS ?= -O2
CXXFLAGS += -shared -fPIC -std=c++26 -Wall -Wextra
# Hyprland's headers count as system ones, so warnings are only about this plugin
INCLUDES = $(patsubst -I%,-isystem %,$(shell pkg-config --cflags pixman-1 libdrm hyprland))

TARGET = hypr-app-brightness.so

all: $(TARGET)

$(TARGET): main.cpp
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $(EXTRA_FLAGS) $(INCLUDES) $< -o $@

# Hyprland's own API returns C++ types from C functions. A clang-tidy without clang has no stddef.h, so it takes g++'s.
lint:
	@clang-tidy --quiet --warnings-as-errors='*' main.cpp -- -std=c++26 -Wall -Wextra -Wno-return-type-c-linkage \
		$(INCLUDES) -idirafter $(shell g++ -print-file-name=include)

clean:
	rm -f ./$(TARGET)

.PHONY: all lint clean
