# Compiler and Flags
CXX = g++

# 1. ADD -DTAGLIB_STATIC HERE FOR TAGS(DYNAMIC I FUCKING HATE IT)
CXXFLAGS = -I. -DSFML_STATIC -DIMGUI_SFML_STATIC -DTAGLIB_STATIC -O2 -ltag

# 2. ENSURE -ltag AND -lz ARE LINKED AT THE END(for taglib link and lz)
LDFLAGS = -static -static-libgcc -static-libstdc++ \
          -lsfml-graphics-s -lsfml-window-s -lsfml-audio-s -lsfml-system-s \
          -lopenal -lflac -lvorbisenc -lvorbisfile -lvorbis -logg \
          -lopengl32 -lole32 -luuid -lfreetype -lbz2 -lharfbuzz -lgraphite2 -lrpcrt4 -ldwrite \
	  -lwinmm -lgdi32 -luser32 -lkernel32 -lavrt -lpng -lbrotlidec -lbrotlicommon \
          -ltag -lz -lcurl -mwindows -lwinhttp -lshell32 -lcomdlg32
		  
# source
SRCS = mishplay.cpp ui.cpp appstate.cpp audiofx.cpp lyrics.cpp lastfm.cpp downloader.cpp video.cpp visualizer.cpp imgui.cpp imgui_draw.cpp imgui_widgets.cpp imgui_tables.cpp imgui-SFML.cpp platform-win.cpp discordrpc.cpp nowplaying_popup.cpp
OBJS = $(SRCS:.cpp=.o) resource.o

# output dir
BUILD_DIR = builds

# msys2/unix date and time(no cr)
DATE = $(shell date +%m%d%Y)
TIME = $(shell date +%I%M%p | tr 'A-Z' 'a-z')
TARGET = $(BUILD_DIR)/mishplayer-$(DATE)-$(TIME).exe

.PHONY: all build clean setup

# def target
all: build

# main target
build: setup $(TARGET)
	@echo "--------------------------------------------------"
	@echo "Successfully compiled: $(TARGET)"
	@echo "--------------------------------------------------"

# it's THE FINAL EXECUTABLE
$(TARGET): $(OBJS)
	$(CXX) $(OBJS) -o $(TARGET) $(LDFLAGS)

# from C++ source files to Object files (.o)
%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

# then add Windows Resource file cuz (Icon)
resource.o: resource.rc
	windres resource.rc -O coff -o resource.o

# PLEEEASE MAKE SURE the builds directory exists
setup:
	@mkdir -p $(BUILD_DIR)

# oh yea this is to clean up all intermediary object files
clean:
	@rm -f *.o
	@echo "Cleaned up workspace object files!"
