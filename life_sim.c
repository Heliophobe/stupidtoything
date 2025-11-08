/*
 * Fast Life Simulation - Optimized for L1 cache performance
 * Species: Grass, Shrubs, Rabbits, Deer, Foxes, Wolves
 */

#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <time.h>
#include <omp.h>

// Configuration
#define WIDTH 1920
#define HEIGHT 1080
#define MAX_ENTITIES 50000
#define GRID_SIZE 64
#define GRID_CELLS ((WIDTH / GRID_SIZE) * (HEIGHT / GRID_SIZE))

// Entity types
typedef enum {
    TYPE_NONE = 0,
    TYPE_GRASS,
    TYPE_SHRUB,
    TYPE_RABBIT,
    TYPE_DEER,
    TYPE_FOX,
    TYPE_WOLF
} EntityType;

// Struct-of-Arrays for cache efficiency
typedef struct {
    uint8_t type[MAX_ENTITIES];      // Entity type
    float x[MAX_ENTITIES];           // X position
    float y[MAX_ENTITIES];           // Y position
    float vx[MAX_ENTITIES];          // X velocity
    float vy[MAX_ENTITIES];          // Y velocity
    float energy[MAX_ENTITIES];      // Energy level
    uint16_t age[MAX_ENTITIES];      // Age in ticks
    uint16_t reproduce_cd[MAX_ENTITIES]; // Reproduction cooldown
} EntityArray;

// Species configuration
typedef struct {
    uint32_t color;
    float speed;
    float max_energy;
    float energy_decay;
    float reproduce_cost;
    uint16_t reproduce_cooldown;
    float view_range;
} SpeciesConfig;

// Global state
static EntityArray entities;
static uint32_t entity_count = 0;
static uint16_t spatial_grid[GRID_CELLS][256]; // Max 256 entities per cell
static uint8_t grid_counts[GRID_CELLS];
static SpeciesConfig species_configs[7];

// Fast random number generator (xorshift)
static uint64_t rng_state = 12345;

static inline uint32_t fast_rand(void) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return (uint32_t)rng_state;
}

static inline float fast_randf(void) {
    return (fast_rand() & 0xFFFFFF) / (float)0xFFFFFF;
}

// Initialize species configurations
static void init_species_configs(void) {
    // Grass: Green, stationary, low energy
    species_configs[TYPE_GRASS] = (SpeciesConfig){
        .color = 0x00FF00FF,
        .speed = 0.0f,
        .max_energy = 50.0f,
        .energy_decay = -0.5f, // Grows!
        .reproduce_cost = 30.0f,
        .reproduce_cooldown = 200,
        .view_range = 0.0f
    };

    // Shrub: Dark green, stationary, high energy
    species_configs[TYPE_SHRUB] = (SpeciesConfig){
        .color = 0x228B22FF,
        .speed = 0.0f,
        .max_energy = 100.0f,
        .energy_decay = -0.2f, // Grows slowly
        .reproduce_cost = 60.0f,
        .reproduce_cooldown = 400,
        .view_range = 0.0f
    };

    // Rabbit: White, fast, eats grass
    species_configs[TYPE_RABBIT] = (SpeciesConfig){
        .color = 0xFFFFFFFF,
        .speed = 2.5f,
        .max_energy = 100.0f,
        .energy_decay = 0.08f,
        .reproduce_cost = 50.0f,
        .reproduce_cooldown = 150,
        .view_range = 80.0f
    };

    // Deer: Brown, medium speed, prefers shrubs
    species_configs[TYPE_DEER] = (SpeciesConfig){
        .color = 0x8B4513FF,
        .speed = 1.8f,
        .max_energy = 150.0f,
        .energy_decay = 0.06f,
        .reproduce_cost = 80.0f,
        .reproduce_cooldown = 250,
        .view_range = 100.0f
    };

    // Fox: Orange, hunts rabbits
    species_configs[TYPE_FOX] = (SpeciesConfig){
        .color = 0xFF8C00FF,
        .speed = 2.8f,
        .max_energy = 120.0f,
        .energy_decay = 0.12f,
        .reproduce_cost = 70.0f,
        .reproduce_cooldown = 300,
        .view_range = 120.0f
    };

    // Wolf: Gray, hunts deer, pack behavior
    species_configs[TYPE_WOLF] = (SpeciesConfig){
        .color = 0x808080FF,
        .speed = 2.2f,
        .max_energy = 180.0f,
        .energy_decay = 0.10f,
        .reproduce_cost = 100.0f,
        .reproduce_cooldown = 400,
        .view_range = 150.0f
    };
}

// Get grid cell index
static inline int get_grid_idx(float x, float y) {
    int gx = (int)(x / GRID_SIZE);
    int gy = (int)(y / GRID_SIZE);
    if (gx < 0) gx = 0;
    if (gy < 0) gy = 0;
    if (gx >= WIDTH / GRID_SIZE) gx = WIDTH / GRID_SIZE - 1;
    if (gy >= HEIGHT / GRID_SIZE) gy = HEIGHT / GRID_SIZE - 1;
    return gy * (WIDTH / GRID_SIZE) + gx;
}

// Rebuild spatial grid (parallelized)
static void rebuild_grid(void) {
    memset(grid_counts, 0, sizeof(grid_counts));

    // Parallel grid construction with atomic operations
    #pragma omp parallel for schedule(static, 256)
    for (uint32_t i = 0; i < entity_count; i++) {
        int idx = get_grid_idx(entities.x[i], entities.y[i]);

        // Atomic increment to avoid race conditions
        uint8_t pos;
        #pragma omp atomic capture
        pos = grid_counts[idx]++;

        if (pos < 255) {
            spatial_grid[idx][pos] = i;
        }
    }
}

// Add entity
static uint32_t add_entity(EntityType type, float x, float y) {
    if (entity_count >= MAX_ENTITIES) return MAX_ENTITIES;

    uint32_t idx = entity_count++;
    entities.type[idx] = type;
    entities.x[idx] = x;
    entities.y[idx] = y;
    entities.vx[idx] = 0.0f;
    entities.vy[idx] = 0.0f;
    entities.energy[idx] = species_configs[type].max_energy * 0.5f;
    entities.age[idx] = 0;
    entities.reproduce_cd[idx] = species_configs[type].reproduce_cooldown;

    return idx;
}

// Remove entity (swap with last)
static void remove_entity(uint32_t idx) {
    if (idx >= entity_count) return;

    entity_count--;
    if (idx != entity_count) {
        entities.type[idx] = entities.type[entity_count];
        entities.x[idx] = entities.x[entity_count];
        entities.y[idx] = entities.y[entity_count];
        entities.vx[idx] = entities.vx[entity_count];
        entities.vy[idx] = entities.vy[entity_count];
        entities.energy[idx] = entities.energy[entity_count];
        entities.age[idx] = entities.age[entity_count];
        entities.reproduce_cd[idx] = entities.reproduce_cd[entity_count];
    }
}

// Find nearest entity of type in range
static int find_nearest(uint32_t idx, EntityType target_type, float range) {
    float x = entities.x[idx];
    float y = entities.y[idx];
    float range_sq = range * range;
    float nearest_dist_sq = range_sq;
    int nearest = -1;

    // Check current and neighboring grid cells
    int gx = (int)(x / GRID_SIZE);
    int gy = (int)(y / GRID_SIZE);
    int grid_w = WIDTH / GRID_SIZE;
    int grid_h = HEIGHT / GRID_SIZE;

    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            int cx = gx + dx;
            int cy = gy + dy;
            if (cx < 0 || cy < 0 || cx >= grid_w || cy >= grid_h) continue;

            int cell_idx = cy * grid_w + cx;
            uint8_t count = grid_counts[cell_idx];

            for (uint8_t i = 0; i < count; i++) {
                uint32_t other = spatial_grid[cell_idx][i];
                if (other == idx || entities.type[other] != target_type) continue;

                float dx = entities.x[other] - x;
                float dy = entities.y[other] - y;
                float dist_sq = dx * dx + dy * dy;

                if (dist_sq < nearest_dist_sq) {
                    nearest_dist_sq = dist_sq;
                    nearest = other;
                }
            }
        }
    }

    return nearest;
}

// Update plants
static void update_plants(uint32_t idx) {
    EntityType type = entities.type[idx];
    SpeciesConfig *cfg = &species_configs[type];

    // Plants grow (negative energy decay)
    entities.energy[idx] -= cfg->energy_decay;
    if (entities.energy[idx] > cfg->max_energy) {
        entities.energy[idx] = cfg->max_energy;
    }

    // Reproduce when full energy
    if (entities.energy[idx] >= cfg->max_energy &&
        entities.reproduce_cd[idx] == 0) {
        float angle = fast_randf() * 2.0f * M_PI;
        float dist = 5.0f + fast_randf() * 20.0f;
        float nx = entities.x[idx] + cosf(angle) * dist;
        float ny = entities.y[idx] + sinf(angle) * dist;

        if (nx > 0 && nx < WIDTH && ny > 0 && ny < HEIGHT) {
            add_entity(type, nx, ny);
            entities.energy[idx] -= cfg->reproduce_cost;
            entities.reproduce_cd[idx] = cfg->reproduce_cooldown;
        }
    }

    if (entities.reproduce_cd[idx] > 0) {
        entities.reproduce_cd[idx]--;
    }

    entities.age[idx]++;
}

// Update herbivores
static void update_herbivore(uint32_t idx) {
    EntityType type = entities.type[idx];
    SpeciesConfig *cfg = &species_configs[type];

    // Energy decay
    entities.energy[idx] -= cfg->energy_decay;

    // Look for food
    EntityType food_type = (type == TYPE_RABBIT) ? TYPE_GRASS : TYPE_SHRUB;
    int food = find_nearest(idx, food_type, cfg->view_range);

    if (food >= 0) {
        // Move towards food
        float dx = entities.x[food] - entities.x[idx];
        float dy = entities.y[food] - entities.y[idx];
        float dist = sqrtf(dx * dx + dy * dy);

        if (dist < 5.0f) {
            // Eat!
            float eaten = fminf(entities.energy[food], 40.0f);
            entities.energy[food] -= eaten;
            entities.energy[idx] += eaten * 0.7f; // 70% efficiency

            if (entities.energy[food] <= 0.0f) {
                remove_entity(food);
            }
        } else {
            entities.vx[idx] = (dx / dist) * cfg->speed;
            entities.vy[idx] = (dy / dist) * cfg->speed;
        }
    } else {
        // Random walk
        entities.vx[idx] += (fast_randf() - 0.5f) * 0.5f;
        entities.vy[idx] += (fast_randf() - 0.5f) * 0.5f;
        float speed = sqrtf(entities.vx[idx] * entities.vx[idx] +
                           entities.vy[idx] * entities.vy[idx]);
        if (speed > cfg->speed) {
            entities.vx[idx] = (entities.vx[idx] / speed) * cfg->speed;
            entities.vy[idx] = (entities.vy[idx] / speed) * cfg->speed;
        }
    }

    // Update position
    entities.x[idx] += entities.vx[idx];
    entities.y[idx] += entities.vy[idx];

    // Wrap around edges
    if (entities.x[idx] < 0) entities.x[idx] = WIDTH;
    if (entities.x[idx] >= WIDTH) entities.x[idx] = 0;
    if (entities.y[idx] < 0) entities.y[idx] = HEIGHT;
    if (entities.y[idx] >= HEIGHT) entities.y[idx] = 0;

    // Reproduce
    if (entities.energy[idx] > cfg->max_energy * 0.8f &&
        entities.reproduce_cd[idx] == 0) {
        add_entity(type, entities.x[idx], entities.y[idx]);
        entities.energy[idx] -= cfg->reproduce_cost;
        entities.reproduce_cd[idx] = cfg->reproduce_cooldown;
    }

    if (entities.reproduce_cd[idx] > 0) {
        entities.reproduce_cd[idx]--;
    }

    entities.age[idx]++;
}

// Update predators
static void update_predator(uint32_t idx) {
    EntityType type = entities.type[idx];
    SpeciesConfig *cfg = &species_configs[type];

    // Energy decay
    entities.energy[idx] -= cfg->energy_decay;

    // Look for prey
    EntityType prey_type = (type == TYPE_FOX) ? TYPE_RABBIT : TYPE_DEER;
    int prey = find_nearest(idx, prey_type, cfg->view_range);

    if (prey >= 0) {
        // Chase prey
        float dx = entities.x[prey] - entities.x[idx];
        float dy = entities.y[prey] - entities.y[idx];
        float dist = sqrtf(dx * dx + dy * dy);

        if (dist < 8.0f) {
            // Hunt!
            entities.energy[idx] += entities.energy[prey] * 0.5f; // 50% efficiency
            if (entities.energy[idx] > cfg->max_energy) {
                entities.energy[idx] = cfg->max_energy;
            }
            remove_entity(prey);
        } else {
            entities.vx[idx] = (dx / dist) * cfg->speed;
            entities.vy[idx] = (dy / dist) * cfg->speed;
        }
    } else {
        // Random walk
        entities.vx[idx] += (fast_randf() - 0.5f) * 0.3f;
        entities.vy[idx] += (fast_randf() - 0.5f) * 0.3f;
        float speed = sqrtf(entities.vx[idx] * entities.vx[idx] +
                           entities.vy[idx] * entities.vy[idx]);
        if (speed > cfg->speed * 0.5f) {
            entities.vx[idx] = (entities.vx[idx] / speed) * cfg->speed * 0.5f;
            entities.vy[idx] = (entities.vy[idx] / speed) * cfg->speed * 0.5f;
        }
    }

    // Update position
    entities.x[idx] += entities.vx[idx];
    entities.y[idx] += entities.vy[idx];

    // Wrap around edges
    if (entities.x[idx] < 0) entities.x[idx] = WIDTH;
    if (entities.x[idx] >= WIDTH) entities.x[idx] = 0;
    if (entities.y[idx] < 0) entities.y[idx] = HEIGHT;
    if (entities.y[idx] >= HEIGHT) entities.y[idx] = 0;

    // Reproduce
    if (entities.energy[idx] > cfg->max_energy * 0.9f &&
        entities.reproduce_cd[idx] == 0) {
        add_entity(type, entities.x[idx], entities.y[idx]);
        entities.energy[idx] -= cfg->reproduce_cost;
        entities.reproduce_cd[idx] = cfg->reproduce_cooldown;
    }

    if (entities.reproduce_cd[idx] > 0) {
        entities.reproduce_cd[idx]--;
    }

    entities.age[idx]++;
}

// Main simulation update
static void update_simulation(void) {
    rebuild_grid();

    // Update all entities (can't parallelize due to entity removal)
    uint32_t i = 0;
    while (i < entity_count) {
        EntityType type = entities.type[i];

        // Death from starvation
        if (entities.energy[i] <= 0.0f) {
            remove_entity(i);
            continue;
        }

        switch (type) {
            case TYPE_GRASS:
            case TYPE_SHRUB:
                update_plants(i);
                break;
            case TYPE_RABBIT:
            case TYPE_DEER:
                update_herbivore(i);
                break;
            case TYPE_FOX:
            case TYPE_WOLF:
                update_predator(i);
                break;
            default:
                break;
        }

        i++;
    }
}

// Render simulation
static void render(SDL_Renderer *renderer) {
    SDL_SetRenderDrawColor(renderer, 10, 10, 20, 255);
    SDL_RenderClear(renderer);

    // Draw entities as pixels (batched by type for cache efficiency)
    for (EntityType type = TYPE_GRASS; type <= TYPE_WOLF; type++) {
        uint32_t color = species_configs[type].color;
        SDL_SetRenderDrawColor(renderer,
            (color >> 24) & 0xFF,
            (color >> 16) & 0xFF,
            (color >> 8) & 0xFF,
            255);

        for (uint32_t i = 0; i < entity_count; i++) {
            if (entities.type[i] == type) {
                int x = (int)entities.x[i];
                int y = (int)entities.y[i];

                // Draw 2x2 pixel for visibility
                SDL_RenderDrawPoint(renderer, x, y);
                SDL_RenderDrawPoint(renderer, x+1, y);
                SDL_RenderDrawPoint(renderer, x, y+1);
                SDL_RenderDrawPoint(renderer, x+1, y+1);
            }
        }
    }

    SDL_RenderPresent(renderer);
}

// Initialize simulation with random entities
static void init_simulation(void) {
    entity_count = 0;

    // Add plants
    for (int i = 0; i < 3000; i++) {
        add_entity(TYPE_GRASS, fast_randf() * WIDTH, fast_randf() * HEIGHT);
    }
    for (int i = 0; i < 500; i++) {
        add_entity(TYPE_SHRUB, fast_randf() * WIDTH, fast_randf() * HEIGHT);
    }

    // Add herbivores
    for (int i = 0; i < 200; i++) {
        add_entity(TYPE_RABBIT, fast_randf() * WIDTH, fast_randf() * HEIGHT);
    }
    for (int i = 0; i < 80; i++) {
        add_entity(TYPE_DEER, fast_randf() * WIDTH, fast_randf() * HEIGHT);
    }

    // Add predators
    for (int i = 0; i < 30; i++) {
        add_entity(TYPE_FOX, fast_randf() * WIDTH, fast_randf() * HEIGHT);
    }
    for (int i = 0; i < 15; i++) {
        add_entity(TYPE_WOLF, fast_randf() * WIDTH, fast_randf() * HEIGHT);
    }

    printf("Simulation initialized with %u entities\n", entity_count);
}

int main(int argc, char *argv[]) {
    rng_state = time(NULL);
    init_species_configs();
    init_simulation();

    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window *window = SDL_CreateWindow(
        "Fast Life Simulation",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        WIDTH, HEIGHT,
        SDL_WINDOW_SHOWN
    );

    if (!window) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_Renderer *renderer = SDL_CreateRenderer(window, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);

    if (!renderer) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    printf("Starting simulation...\n");
    printf("Controls: ESC to quit, R to reset, SPACE to pause\n");

    int running = 1;
    int paused = 0;
    uint64_t frame_count = 0;
    uint32_t last_time = SDL_GetTicks();

    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                running = 0;
            } else if (event.type == SDL_KEYDOWN) {
                if (event.key.keysym.sym == SDLK_ESCAPE) {
                    running = 0;
                } else if (event.key.keysym.sym == SDLK_r) {
                    init_simulation();
                } else if (event.key.keysym.sym == SDLK_SPACE) {
                    paused = !paused;
                }
            }
        }

        if (!paused) {
            update_simulation();
        }

        render(renderer);
        frame_count++;

        // Print stats every second
        uint32_t current_time = SDL_GetTicks();
        if (current_time - last_time >= 1000) {
            uint32_t grass = 0, shrub = 0, rabbit = 0, deer = 0, fox = 0, wolf = 0;

            // Parallel statistics gathering with reduction
            #pragma omp parallel for reduction(+:grass,shrub,rabbit,deer,fox,wolf) schedule(static, 512)
            for (uint32_t i = 0; i < entity_count; i++) {
                switch (entities.type[i]) {
                    case TYPE_GRASS: grass++; break;
                    case TYPE_SHRUB: shrub++; break;
                    case TYPE_RABBIT: rabbit++; break;
                    case TYPE_DEER: deer++; break;
                    case TYPE_FOX: fox++; break;
                    case TYPE_WOLF: wolf++; break;
                    default: break;
                }
            }

            printf("Frame %lu | FPS: %u | Total: %u | Grass: %u | Shrub: %u | "
                   "Rabbit: %u | Deer: %u | Fox: %u | Wolf: %u\n",
                   frame_count, (uint32_t)((frame_count * 1000) / current_time),
                   entity_count, grass, shrub, rabbit, deer, fox, wolf);

            last_time = current_time;
        }
    }

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
