# Build against the installed Hyprland's headers (rebuild after each Hyprland update).
#   make            → ostrobar-capture.so
#   make clean
CXXFLAGS ?= -O2
CXXFLAGS += -shared -fPIC --no-gnu-unique -std=c++2b -Wall -Wno-unused-parameter
PKGS      = hyprland pixman-1 libdrm pangocairo libinput libudev wayland-server xkbcommon

ostrobar-capture.so: main.cpp
	$(CXX) $(CXXFLAGS) main.cpp -o $@ `pkg-config --cflags $(PKGS)`

clean:
	rm -f ostrobar-capture.so

.PHONY: clean
