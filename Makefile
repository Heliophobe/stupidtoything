CC = gcc
CFLAGS = -O3 -march=native -mtune=native -flto -fopenmp -Wall -Wextra
SDL_CFLAGS = $(shell pkg-config --cflags sdl2 2>/dev/null || echo "-I/usr/include/SDL2")
SDL_LDFLAGS = $(shell pkg-config --libs sdl2 2>/dev/null || echo "-lSDL2")
LDFLAGS = $(SDL_LDFLAGS) -lm -fopenmp

TARGET = life_sim
SRC = life_sim.c

all: check-sdl $(TARGET)

check-sdl:
	@pkg-config --exists sdl2 || (echo "ERROR: SDL2 not found. Please install SDL2 development libraries:" && \
	echo "  Ubuntu/Debian: sudo apt-get install libsdl2-dev" && \
	echo "  Fedora: sudo dnf install SDL2-devel" && \
	echo "  Arch: sudo pacman -S sdl2" && exit 1)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -o $(TARGET) $(SRC) $(LDFLAGS)

clean:
	rm -f $(TARGET)

run: $(TARGET)
	./$(TARGET)

.PHONY: all clean run
