# Fast Life Simulation

A high-performance ecosystem simulation written in C, optimized for L1 cache performance with multi-threading support. Simulates a complete food chain with multiple species of plants, herbivores, and predators.

## Features

- **Ultra-fast performance**: Struct-of-Arrays (SoA) data layout for optimal cache utilization
- **Spatial partitioning**: Grid-based spatial hashing for O(1) neighbor queries
- **Multi-threading**: OpenMP parallelization support
- **Real-time rendering**: 1920x1080 window with SDL2
- **Complex ecosystem**: 6 species with unique behaviors and interactions

## Species

### Plants
- **Grass** (Green): Fast-growing, low nutrition, preferred by rabbits
- **Shrubs** (Dark Green): Slow-growing, high nutrition, preferred by deer

### Herbivores
- **Rabbits** (White): Fast, fragile, eat grass, reproduce quickly
- **Deer** (Brown): Slower, sturdy, prefer shrubs, selective eaters

### Predators
- **Foxes** (Orange): Fast hunters that prey on rabbits
- **Wolves** (Gray): Powerful pack hunters that prey on deer

## Performance Optimizations

1. **Struct-of-Arrays (SoA)**: All entity data is stored in separate contiguous arrays for better cache locality
2. **Spatial Grid**: 64x64 pixel grid cells for fast neighbor lookups without iterating all entities
3. **Fast RNG**: Custom xorshift PRNG for minimal overhead
4. **Batch Rendering**: Entities rendered by type to minimize state changes
5. **OpenMP**: Parallelization ready for multi-core systems
6. **Compiler Optimizations**: -O3, -march=native, -mtune=native, link-time optimization

## Build Requirements

- GCC with OpenMP support
- SDL2 development libraries
- Linux/Unix system

### Installing Dependencies

**Ubuntu/Debian:**
```bash
sudo apt-get install libsdl2-dev gcc
```

**Fedora:**
```bash
sudo dnf install SDL2-devel gcc
```

**Arch Linux:**
```bash
sudo pacman -S sdl2 gcc
```

## Building

```bash
make
```

## Running

```bash
make run
# or
./life_sim
```

## Controls

- **ESC**: Quit simulation
- **R**: Reset simulation with new random entities
- **SPACE**: Pause/unpause simulation

## Statistics

The simulation prints real-time statistics to the console every second:
- FPS (Frames per second)
- Total entity count
- Population count for each species

## Configuration

You can modify these constants in `life_sim.c`:

```c
#define WIDTH 1920          // Window width
#define HEIGHT 1080         // Window height
#define MAX_ENTITIES 50000  // Maximum entity limit
#define GRID_SIZE 64        // Spatial grid cell size
```

Species configurations (speed, energy, reproduction rates, etc.) can be adjusted in the `init_species_configs()` function.

## Architecture

### Data Structure
The simulation uses a Struct-of-Arrays pattern where each property (position, velocity, energy, etc.) is stored in a separate array. This ensures that when updating positions, all position data is contiguous in memory, maximizing cache efficiency.

### Spatial Partitioning
A grid-based spatial hash divides the world into cells. Each entity is assigned to a cell based on its position. When searching for nearby entities (food, prey), only neighboring cells are checked, reducing search complexity from O(n²) to approximately O(1).

### Simulation Loop
1. Rebuild spatial grid
2. Update all entities:
   - Plants: Grow, reproduce when mature
   - Herbivores: Seek food, eat, move, reproduce
   - Predators: Hunt prey, eat, move, reproduce
3. Remove dead entities (energy <= 0)
4. Render all entities

## Performance Notes

On a modern CPU, this simulation should easily run at 60 FPS with thousands of entities. The Struct-of-Arrays layout ensures that most entity data fits in L1/L2 cache during updates.

The spatial grid dramatically reduces the computational cost of entity interactions from O(n²) to O(n), allowing for much larger populations.

## License

MIT License
