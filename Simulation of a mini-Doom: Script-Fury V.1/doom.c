#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <math.h>
#include <stdarg.h>
#include <time.h>

#define MOVING 0
#define FIGHTING 1
#define DEAD 2

#define PASIVO 0
#define ALERTA 1
#define MUERTO 2

#define MOVEMENT_DELAY 1000000 // 1 seg
#define ATTACK_DELAY 2000000   // 2 seg

typedef struct {
    int x;
    int y;
} Coordenada;

typedef struct {
    int id;
    int hp;
    int max_hp;
    int attack_damage;
    int attack_range;
    int current_x, current_y;
    Coordenada start_coords;
    Coordenada *path;
    int path_length;
    int path_capacity;
    int current_path_index;
    int estado;
    pthread_t thread;
    pthread_mutex_t mutex;
} Heroe;

typedef struct {
    int id;
    int hp;
    int max_hp;
    int attack_damage;
    int vision_range;
    int attack_range;
    int current_x, current_y;
    Coordenada start_coords;
    int estado;
    int is_alive;
    pthread_t thread;
    pthread_mutex_t mutex;
} Monstruo;

typedef struct {
    int grid_width;
    int grid_height;
    int hero_count;
    int monster_count;
    Heroe *heroes;
    Monstruo *monstruos;
    pthread_mutex_t print_mutex; 
    pthread_mutex_t *grid_mutexes;  
    int vivos;
    pthread_mutex_t heroes_total;
} DatosJuego;

typedef struct {
    DatosJuego *juego;
    int entity_id;
} ThreadData;

int calcular_distancia_manhattan(int x1, int y1, int x2, int y2) {
    return abs(x1 - x2) + abs(y1 - y2);
}

int get_grid_index(int x, int y, int width) {
    return y * width + x;
}

int coords_validas(int x, int y, int width, int height) {
    return x >= 0 && x < width && y >= 0 && y < height;
}

void print_safe(pthread_mutex_t *mutex, const char *format, ...) {
    va_list args;
    va_start(args, format);
    pthread_mutex_lock(mutex);
    vprintf(format, args);
    fflush(stdout);
    pthread_mutex_unlock(mutex);
    va_end(args);
}

void inicializar_heroe(Heroe *h, int id) {
    h->id = id;
    h->hp = 0;
    h->max_hp = 0;
    h->attack_damage = 0;
    h->attack_range = 0;
    h->current_x = 0;
    h->current_y = 0;
    h->start_coords.x = 0;
    h->start_coords.y = 0;
    h->path = NULL;
    h->path_length = 0;
    h->path_capacity = 0;
    h->current_path_index = 0;
    h->estado = MOVING;
    pthread_mutex_init(&h->mutex, NULL);
}

void inicializar_monstruo(Monstruo *m, int id) {
    m->id = id;
    m->hp = 0;
    m->max_hp = 0;
    m->attack_damage = 0;
    m->vision_range = 0;
    m->attack_range = 0;
    m->current_x = 0;
    m->current_y = 0;
    m->start_coords.x = 0;
    m->start_coords.y = 0;
    m->estado = PASIVO;
    m->is_alive = 1;
    pthread_mutex_init(&m->mutex, NULL);
}

void agregar_coordenada_path(Heroe *h, int x, int y) {
    if (h->path_length >= h->path_capacity) {
        h->path_capacity = (h->path_capacity == 0) ? 10 : h->path_capacity * 2;
        h->path = realloc(h->path, h->path_capacity * sizeof(Coordenada));
        if (h->path == NULL) {
            fprintf(stderr, "Error al asignar memoria para path\n");
            exit(EXIT_FAILURE);
        }
    }
    h->path[h->path_length].x = x;
    h->path[h->path_length].y = y;
    h->path_length++;
}

Heroe* encontrar_heroe_mas_cercano(Monstruo *m, DatosJuego *juego) {
    Heroe *mas_cercano = NULL;
    int distancia_minima = 999999;
    
    for (int i = 0; i < juego->hero_count; i++) {
        Heroe *h = &juego->heroes[i];
        pthread_mutex_lock(&h->mutex);
        int h_estado = h->estado;
        int h_x = h->current_x;
        int h_y = h->current_y;
        pthread_mutex_unlock(&h->mutex);
        
        if (h_estado != DEAD) {
            int dist = calcular_distancia_manhattan(m->current_x, m->current_y, h_x, h_y);
            if (dist < distancia_minima) {
                distancia_minima = dist;
                mas_cercano = h;
            }
        }
    }
    
    return mas_cercano;
}

void alertar_monstruos(Monstruo *alertador, DatosJuego *juego) {
    for (int i = 0; i < juego->monster_count; i++) {
        Monstruo *m = &juego->monstruos[i];
        if (m->id == alertador->id) continue;
        
        pthread_mutex_lock(&m->mutex);
        if (m->estado == PASIVO) {
            int dist = calcular_distancia_manhattan(
                alertador->current_x, alertador->current_y,
                m->current_x, m->current_y
            );
            
            if (dist <= alertador->vision_range) {
                m->estado = ALERTA;
                pthread_mutex_unlock(&m->mutex);
                pthread_mutex_lock(&juego->print_mutex);
                printf("(Monstruo %d) Alertado por el Monstruo %d\n", m->id, alertador->id);
                pthread_mutex_unlock(&juego->print_mutex);
            } else {
                pthread_mutex_unlock(&m->mutex);
            }
        } else {
            pthread_mutex_unlock(&m->mutex);
        }
    }
}

void* thread_heroe(void *arg) {
    ThreadData *data = (ThreadData*)arg;
    DatosJuego *juego = data->juego;
    int hero_id = data->entity_id;
    Heroe *heroe = &juego->heroes[hero_id];
    
    int inicial_idx = get_grid_index(heroe->current_x, heroe->current_y, juego->grid_width);
    pthread_mutex_lock(&juego->grid_mutexes[inicial_idx]);
    
    pthread_mutex_lock(&juego->print_mutex);
    printf("{Héroe %d} Comienza en (%d, %d) - Casilla bloqueada\n", 
           heroe->id, heroe->current_x, heroe->current_y);
    pthread_mutex_unlock(&juego->print_mutex);
    
    // recorrer el path
    for (int i = 0; i < heroe->path_length; i++) {
        pthread_mutex_lock(&heroe->mutex);
        if (heroe->estado == DEAD) {
            pthread_mutex_unlock(&heroe->mutex);
            break;
        }
        pthread_mutex_unlock(&heroe->mutex);
        
        int nueva_x = heroe->path[i].x;
        int nueva_y = heroe->path[i].y;
        
        if (!coords_validas(nueva_x, nueva_y, juego->grid_width, juego->grid_height)) {
            pthread_mutex_lock(&juego->print_mutex);
            printf("{Héroe %d} ADVERTENCIA: Coordenada (%d, %d) fuera del grid\n", 
                   heroe->id, nueva_x, nueva_y);
            pthread_mutex_unlock(&juego->print_mutex);
            continue;
        }
        
        int vieja_x = heroe->current_x;
        int vieja_y = heroe->current_y;
        int viejo_idx = get_grid_index(vieja_x, vieja_y, juego->grid_width);
        int nuevo_idx = get_grid_index(nueva_x, nueva_y, juego->grid_width);
        
        if (viejo_idx != nuevo_idx) {
            // usar trylock para evitar deadlock
            int intentos = 0;
            while (pthread_mutex_trylock(&juego->grid_mutexes[nuevo_idx]) != 0) {
                intentos++;
                if (intentos > 10) {
                    usleep(MOVEMENT_DELAY + (rand() % 50000));
                    intentos = 0;
                }
                usleep(1000);
            }
            
            heroe->current_x = nueva_x;
            heroe->current_y = nueva_y;
            
            pthread_mutex_lock(&juego->print_mutex);
            printf("{Héroe %d} Se mueve de (%d, %d) a (%d, %d)\n", 
                   heroe->id, vieja_x, vieja_y, nueva_x, nueva_y);
            pthread_mutex_unlock(&juego->print_mutex);
            
            pthread_mutex_unlock(&juego->grid_mutexes[viejo_idx]);
        } else {
            heroe->current_x = nueva_x;
            heroe->current_y = nueva_y;
        }
        
        usleep(MOVEMENT_DELAY);
        
        // verificar monstruos en rango de ataque
        int hay_monstruos_en_rango = 0;
        do {
            hay_monstruos_en_rango = 0;
            
            for (int j = 0; j < juego->monster_count; j++) {
                Monstruo *m = &juego->monstruos[j];
                
                pthread_mutex_lock(&m->mutex);
                if (m->is_alive) {
                    int dist = calcular_distancia_manhattan(
                        heroe->current_x, heroe->current_y, 
                        m->current_x, m->current_y
                    );
                    
                    if (dist <= heroe->attack_range) {
                        hay_monstruos_en_rango = 1;
                        
                        int hp_antes = m->hp;
                        m->hp -= heroe->attack_damage;
                        int hp_despues = m->hp;
                        
                        if (m->hp <= 0) {
                            m->hp = 0;
                            m->is_alive = 0;
                            m->estado = MUERTO;
                            pthread_mutex_unlock(&m->mutex);
                            
                            pthread_mutex_lock(&juego->print_mutex);
                            printf("[Héroe %d] Ataca a Monstruo %d (HP: %d -> %d)\n", 
                                   heroe->id, m->id, hp_antes, hp_despues);
                            printf("(Monstruo %d) Ha muerto\n", m->id);
                            pthread_mutex_unlock(&juego->print_mutex);
                        } else {
                            pthread_mutex_unlock(&m->mutex);
                            
                            pthread_mutex_lock(&juego->print_mutex);
                            printf("[Héroe %d] Ataca a Monstruo %d (HP: %d -> %d)\n", 
                                   heroe->id, m->id, hp_antes, hp_despues);
                            pthread_mutex_unlock(&juego->print_mutex);
                        }
                        
                        usleep(ATTACK_DELAY);

                        pthread_mutex_lock(&heroe->mutex);
                        if (heroe->hp <= 0) {
                            heroe->estado = DEAD;
                            pthread_mutex_unlock(&heroe->mutex);
                            
                            pthread_mutex_lock(&juego->print_mutex);
                            printf("{Héroe %d} Ha muerto durante el combate\n", heroe->id);
                            pthread_mutex_unlock(&juego->print_mutex);
                            
                            pthread_mutex_lock(&juego->heroes_total);
                            juego->vivos--;
                            int heroes_restantes = juego->vivos;
                            pthread_mutex_unlock(&juego->heroes_total);
                            
                            pthread_mutex_lock(&juego->print_mutex);
                            printf("-- Héroes restantes: %d\n", heroes_restantes);
                            if (heroes_restantes == 0) {
                                printf("\n¡Simulación terminada! Todos los héroes han sido eliminados.\n");
                            }
                            pthread_mutex_unlock(&juego->print_mutex);
                            
                            int current_idx = get_grid_index(heroe->current_x, heroe->current_y, juego->grid_width);
                            pthread_mutex_unlock(&juego->grid_mutexes[current_idx]);
                            
                            free(data);
                            return NULL;
                        }
                        pthread_mutex_unlock(&heroe->mutex);
                        
                        break;
                    } else {
                        pthread_mutex_unlock(&m->mutex);
                    }
                } else {
                    pthread_mutex_unlock(&m->mutex);
                }
            }
            
            // ¿esta vivo el héroe?
            pthread_mutex_lock(&heroe->mutex);
            if (heroe->hp <= 0) {
                heroe->estado = DEAD;
                pthread_mutex_unlock(&heroe->mutex);
                
                pthread_mutex_lock(&juego->print_mutex);
                printf("{Héroe %d} Ha muerto\n", heroe->id);
                pthread_mutex_unlock(&juego->print_mutex);

                pthread_mutex_lock(&juego->heroes_total);
                juego->vivos--;
                int heroes_restantes = juego->vivos;
                pthread_mutex_unlock(&juego->heroes_total);

                pthread_mutex_lock(&juego->print_mutex);
                printf("-- Héroes restantes: %d\n", heroes_restantes);
                if (heroes_restantes == 0) {
                    printf("\n¡Simulación terminada! Todos los héroes han sido eliminados.\n");
                }
                pthread_mutex_unlock(&juego->print_mutex);

                int current_idx = get_grid_index(heroe->current_x, heroe->current_y, juego->grid_width);
                pthread_mutex_unlock(&juego->grid_mutexes[current_idx]);
                
                free(data);
                return NULL;
            }
            pthread_mutex_unlock(&heroe->mutex);
            
        } while (hay_monstruos_en_rango);
    }
    
    pthread_mutex_lock(&heroe->mutex);
    if (heroe->estado != DEAD) {
        pthread_mutex_unlock(&heroe->mutex);
        pthread_mutex_lock(&juego->print_mutex);
        printf("{Héroe %d} Ha llegado a su destino\n", heroe->id);
        pthread_mutex_unlock(&juego->print_mutex);

        pthread_mutex_lock(&juego->heroes_total);
        juego->vivos--;
        int heroes_restantes = juego->vivos;
        pthread_mutex_unlock(&juego->heroes_total);

        pthread_mutex_lock(&juego->print_mutex);
        printf("--- Héroes restantes: %d\n", heroes_restantes);
        if (heroes_restantes == 0) {
            printf("\n¡Simulación terminada! Todos los héroes han llegado a su destino\n");
        }
        pthread_mutex_unlock(&juego->print_mutex);
    } else {
        pthread_mutex_unlock(&heroe->mutex);
    }

    int final_idx = get_grid_index(heroe->current_x, heroe->current_y, juego->grid_width);
    pthread_mutex_unlock(&juego->grid_mutexes[final_idx]);
    
    free(data);
    return NULL;
}

void* thread_monstruo(void *arg) {
    ThreadData *data = (ThreadData*)arg;
    DatosJuego *juego = data->juego;
    int monster_id = data->entity_id;
    Monstruo *monstruo = &juego->monstruos[monster_id];
    
    int inicial_idx = get_grid_index(monstruo->current_x, monstruo->current_y, juego->grid_width);
    pthread_mutex_lock(&juego->grid_mutexes[inicial_idx]);
    
    pthread_mutex_lock(&juego->print_mutex);
    printf("(Monstruo %d) Comienza en (%d, %d) - Casilla bloqueada\n", 
           monstruo->id, monstruo->current_x, monstruo->current_y);
    pthread_mutex_unlock(&juego->print_mutex);
    
    while (1) {

        pthread_mutex_lock(&juego->heroes_total);
        int heroes_vivos = juego->vivos;
        pthread_mutex_unlock(&juego->heroes_total);
        
        if (heroes_vivos == 0) {
            // No hay héroes vivos, terminar el thread
            pthread_mutex_lock(&monstruo->mutex);
            pthread_mutex_unlock(&monstruo->mutex);
            
            int current_idx = get_grid_index(monstruo->current_x, monstruo->current_y, juego->grid_width);
            pthread_mutex_unlock(&juego->grid_mutexes[current_idx]);
            
            free(data);
            return NULL;
        }
        
        pthread_mutex_lock(&monstruo->mutex);
        
        if (!monstruo->is_alive) {
            pthread_mutex_unlock(&monstruo->mutex);
            
            int current_idx = get_grid_index(monstruo->current_x, monstruo->current_y, juego->grid_width);
            pthread_mutex_unlock(&juego->grid_mutexes[current_idx]);
            break;
        }
        
        // estado pasivo
        if (monstruo->estado == PASIVO) {
            pthread_mutex_unlock(&monstruo->mutex);
            
            int heroe_detectado = 0;
            for (int i = 0; i < juego->hero_count; i++) {
                Heroe *h = &juego->heroes[i];
                
                pthread_mutex_lock(&h->mutex);
                int h_estado = h->estado;
                int h_x = h->current_x;
                int h_y = h->current_y;
                pthread_mutex_unlock(&h->mutex);
                
                if (h_estado != DEAD) {
                    int dist = calcular_distancia_manhattan(
                        monstruo->current_x, monstruo->current_y, h_x, h_y
                    );
                    
                    if (dist <= monstruo->vision_range) {
                        pthread_mutex_lock(&monstruo->mutex);
                        monstruo->estado = ALERTA;
                        pthread_mutex_unlock(&monstruo->mutex);
                        
                        pthread_mutex_lock(&juego->print_mutex);
                        printf("(Monstruo %d) Detecta a Héroe %d en su rango de visión\n", 
                               monstruo->id, h->id);
                        pthread_mutex_unlock(&juego->print_mutex);
                        
                        alertar_monstruos(monstruo, juego);
                        heroe_detectado = 1;
                        break;
                    }
                }
            }
            
            if (!heroe_detectado) {
                usleep(MOVEMENT_DELAY);
            }
        }
        // estado alerta
        else if (monstruo->estado == ALERTA) {
            pthread_mutex_unlock(&monstruo->mutex);
            
            Heroe *objetivo = encontrar_heroe_mas_cercano(monstruo, juego);
            
            // si no hay héroes vivos, volver a PASIVO
            if (objetivo == NULL) {
                pthread_mutex_lock(&monstruo->mutex);
                monstruo->estado = PASIVO;
                pthread_mutex_unlock(&monstruo->mutex);
                
                pthread_mutex_lock(&juego->print_mutex);
                printf("(Monstruo %d) No hay héroes vivos, vuelve a estado PASIVO\n", monstruo->id);
                pthread_mutex_unlock(&juego->print_mutex);
                
                usleep(MOVEMENT_DELAY);
                continue;
            }
            
            pthread_mutex_lock(&objetivo->mutex);
            int obj_x = objetivo->current_x;
            int obj_y = objetivo->current_y;
            int obj_estado = objetivo->estado;
            pthread_mutex_unlock(&objetivo->mutex);
            
            if (obj_estado == DEAD) {
                usleep(MOVEMENT_DELAY);
                continue;
            }
            
            int dist = calcular_distancia_manhattan(
                monstruo->current_x, monstruo->current_y, obj_x, obj_y
            );
            
            // si puede atacar se queda quieto y ataca
            if (dist <= monstruo->attack_range) {
                pthread_mutex_lock(&objetivo->mutex);
                int hp_antes = objetivo->hp;
                objetivo->hp -= monstruo->attack_damage;
                int hp_despues = objetivo->hp;
                
                if (objetivo->hp <= 0) {
                    objetivo->hp = 0;
                    objetivo->estado = DEAD;
                    pthread_mutex_unlock(&objetivo->mutex);
                    
                    pthread_mutex_lock(&juego->print_mutex);
                    printf("(Monstruo %d) Ataca a Héroe %d (HP: %d -> %d)\n", 
                           monstruo->id, objetivo->id, hp_antes, hp_despues);
                    printf("{Héroe %d} Ha sido derrotado\n", objetivo->id);
                    pthread_mutex_unlock(&juego->print_mutex);
                } else {
                    pthread_mutex_unlock(&objetivo->mutex);
                    
                    pthread_mutex_lock(&juego->print_mutex);
                    printf("(Monstruo %d) Ataca a Héroe %d (HP: %d -> %d)\n", 
                           monstruo->id, objetivo->id, hp_antes, hp_despues);
                    pthread_mutex_unlock(&juego->print_mutex);
                }
                
                usleep(ATTACK_DELAY);
            }
            // si no esta en rango de ataque se mueve
            else {
                int pasado_x = monstruo->current_x;
                int pasado_y = monstruo->current_y;
                int futuro_x = pasado_x;
                int futuro_y = pasado_y;
                
                if (pasado_x < obj_x) {
                    futuro_x++;
                } else if (pasado_x > obj_x) {
                    futuro_x--;
                } else if (pasado_y < obj_y) {
                    futuro_y++;
                } else if (pasado_y > obj_y) {
                    futuro_y--;
                }
                
                if (coords_validas(futuro_x, futuro_y, juego->grid_width, juego->grid_height)) {
                    int viejo_idx = get_grid_index(pasado_x, pasado_y, juego->grid_width);
                    int nuevo_idx = get_grid_index(futuro_x, futuro_y, juego->grid_width);
                    
                    if (viejo_idx != nuevo_idx) {
                        // usar trylock para evitar deadlock
                        int intentos = 0;
                        while (pthread_mutex_trylock(&juego->grid_mutexes[nuevo_idx]) != 0) {
                            intentos++;
                            if (intentos > 10) {
                                usleep(MOVEMENT_DELAY + (rand() % 100000));
                                intentos = 0;
                            }
                            usleep(2000);
                        }

                        monstruo->current_x = futuro_x;
                        monstruo->current_y = futuro_y;
                        
                        pthread_mutex_lock(&juego->print_mutex);
                        printf("(Monstruo %d) Se mueve hacia Héroe %d: (%d,%d) -> (%d,%d)\n", 
                               monstruo->id, objetivo->id, pasado_x, pasado_y, futuro_x, futuro_y);
                        pthread_mutex_unlock(&juego->print_mutex);
                        
                        pthread_mutex_unlock(&juego->grid_mutexes[viejo_idx]);
                    }
                }
                
                usleep(MOVEMENT_DELAY);
            }
        } else {
            pthread_mutex_unlock(&monstruo->mutex);
        }
    }
    
    free(data);
    return NULL;
}

void liberar_heroe(Heroe *h) {
    if (h->path != NULL) {
        free(h->path);
        h->path = NULL;
    }
    pthread_mutex_destroy(&h->mutex);
}

void liberar_monstruo(Monstruo *m) {
    pthread_mutex_destroy(&m->mutex);
}

void liberar_juego(DatosJuego *juego) {
    if (juego->heroes != NULL) {
        for (int i = 0; i < juego->hero_count; i++) {
            liberar_heroe(&juego->heroes[i]);
        }
        free(juego->heroes);
        juego->heroes = NULL;
    }
    
    if (juego->monstruos != NULL) {
        for (int i = 0; i < juego->monster_count; i++) {
            liberar_monstruo(&juego->monstruos[i]);
        }
        free(juego->monstruos);
        juego->monstruos = NULL;
    }

    if (juego->grid_mutexes != NULL) {
        int grid_size = juego->grid_width * juego->grid_height;
        for (int i = 0; i < grid_size; i++) {
            pthread_mutex_destroy(&juego->grid_mutexes[i]);
        }
        free(juego->grid_mutexes);
        juego->grid_mutexes = NULL;
    }
    
    pthread_mutex_destroy(&juego->print_mutex);
    pthread_mutex_destroy(&juego->heroes_total); 
}

void leer_configuracion(const char *nombre_archivo, DatosJuego *juego) {
    FILE *archivo = fopen(nombre_archivo, "r");
    char linea[512];
    
    if (archivo == NULL) {
        perror("Error al abrir el archivo de configuración");
        exit(EXIT_FAILURE);
    }
    
    juego->hero_count = 0;
    juego->monster_count = 0;
    juego->heroes = NULL;
    juego->monstruos = NULL;
    juego->grid_mutexes = NULL;
    
    int heroes_capacity = 0;
    int monsters_capacity = 0;

    // 1.-) contar héroes y monstruos
    while (fgets(linea, sizeof(linea), archivo)) {
        if (strncmp(linea, "MONSTER_COUNT", 13) == 0) {
            sscanf(linea, "MONSTER_COUNT %d", &juego->monster_count);
        }
        else if (strstr(linea, "HERO_") && strstr(linea, "_HP")) {
            int hero_num = 0;
            
            if (sscanf(linea, "HERO_%d_HP", &hero_num) == 1) {
                if (hero_num > juego->hero_count) {
                    juego->hero_count = hero_num;
                }
            }
            else if (strncmp(linea, "HERO_HP", 7) == 0) {
                if (juego->hero_count == 0) {
                    juego->hero_count = 1;
                }
            }
        }
    }
    
    // memoria
    heroes_capacity = juego->hero_count;
    monsters_capacity = juego->monster_count;
    
    if (heroes_capacity > 0) {
        juego->heroes = malloc(heroes_capacity * sizeof(Heroe));
        for (int i = 0; i < heroes_capacity; i++) {
            inicializar_heroe(&juego->heroes[i], i + 1);
        }
    }
    
    if (monsters_capacity > 0) {
        juego->monstruos = malloc(monsters_capacity * sizeof(Monstruo));
        for (int i = 0; i < monsters_capacity; i++) {
            inicializar_monstruo(&juego->monstruos[i], i + 1);
        }
    }
    
    rewind(archivo);

    // 2.-) leer datos de las entidades
    while (fgets(linea, sizeof(linea), archivo)) {
        if (linea[0] == '\n' || linea[0] == '#') continue;
        
        if (strncmp(linea, "GRID_SIZE", 9) == 0) {
            sscanf(linea, "GRID_SIZE %d %d", &juego->grid_width, &juego->grid_height);
        }
        
        else if (strstr(linea, "HERO_") && strstr(linea, "_HP") && !strstr(linea, "MONSTER_")) {
            int hero_num = 1;
            int hp;
            
            if (sscanf(linea, "HERO_%d_HP %d", &hero_num, &hp) == 2) {
                int idx = hero_num - 1;
                if (idx >= 0 && idx < heroes_capacity) {
                    juego->heroes[idx].hp = hp;
                    juego->heroes[idx].max_hp = hp;
                }
            }
            else if (sscanf(linea, "HERO_HP %d", &hp) == 1) {
                int idx = 0;
                if (idx < heroes_capacity) {
                    juego->heroes[idx].hp = hp;
                    juego->heroes[idx].max_hp = hp;
                }
            }
        }
        
        else if (strstr(linea, "HERO_") && strstr(linea, "_ATTACK_DAMAGE")) {
            int hero_num = 1;
            int damage;
            
            if (sscanf(linea, "HERO_%d_ATTACK_DAMAGE %d", &hero_num, &damage) == 2) {
                int idx = hero_num - 1;
                if (idx >= 0 && idx < heroes_capacity) {
                    juego->heroes[idx].attack_damage = damage;
                }
            }
            else if (sscanf(linea, "HERO_ATTACK_DAMAGE %d", &damage) == 1) {
                int idx = 0;
                if (idx < heroes_capacity) {
                    juego->heroes[idx].attack_damage = damage;
                }
            }
        }
        
        else if (strstr(linea, "HERO_") && strstr(linea, "_ATTACK_RANGE")) {
            int hero_num = 1;
            int range;
            
            if (sscanf(linea, "HERO_%d_ATTACK_RANGE %d", &hero_num, &range) == 2) {
                int idx = hero_num - 1;
                if (idx >= 0 && idx < heroes_capacity) {
                    juego->heroes[idx].attack_range = range;
                }
            }
            else if (sscanf(linea, "HERO_ATTACK_RANGE %d", &range) == 1) {
                int idx = 0;
                if (idx < heroes_capacity) {
                    juego->heroes[idx].attack_range = range;
                }
            }
        }
        
        else if (strstr(linea, "HERO_") && strstr(linea, "_START")) {
            int hero_num = 1;
            int x, y;
            
            if (sscanf(linea, "HERO_%d_START %d %d", &hero_num, &x, &y) == 3) {
                int idx = hero_num - 1;
                if (idx >= 0 && idx < heroes_capacity) {
                    juego->heroes[idx].start_coords.x = x;
                    juego->heroes[idx].start_coords.y = y;
                    juego->heroes[idx].current_x = x;
                    juego->heroes[idx].current_y = y;
                }
            }
            else if (sscanf(linea, "HERO_START %d %d", &x, &y) == 2) {
                int idx = 0;
                if (idx < heroes_capacity) {
                    juego->heroes[idx].start_coords.x = x;
                    juego->heroes[idx].start_coords.y = y;
                    juego->heroes[idx].current_x = x;
                    juego->heroes[idx].current_y = y;
                }
            }
        }
        
        else if (strstr(linea, "HERO_") && strstr(linea, "_PATH")) {
            int hero_num = 1;
            int idx = 0;
            
            if (sscanf(linea, "HERO_%d_PATH", &hero_num) == 1) {
                idx = hero_num - 1;
            }
            else if (strncmp(linea, "HERO_PATH", 9) == 0) {
                idx = 0;
            } else {
                continue;
            }
            
            if (idx >= 0 && idx < heroes_capacity) {
                char *p = strchr(linea, '(');
                while (p != NULL) {
                    int x, y;
                    if (sscanf(p, "(%d,%d)", &x, &y) == 2) {
                        agregar_coordenada_path(&juego->heroes[idx], x, y);
                    }
                    p = strchr(p + 1, '(');
                }
                
                while (fgets(linea, sizeof(linea), archivo)) {
                    if (linea[0] != '(') {
                        fseek(archivo, -(long)strlen(linea), SEEK_CUR);
                        break;
                    }
                    p = linea;
                    while (*p) {
                        if (*p == '(') {
                            int x, y;
                            if (sscanf(p, "(%d,%d)", &x, &y) == 2) {
                                agregar_coordenada_path(&juego->heroes[idx], x, y);
                            }
                        }
                        p++;
                    }
                }
            }
        }
        
        else if (strstr(linea, "_HP") && strstr(linea, "MONSTER_")) {
            int monster_num, hp;
            sscanf(linea, "MONSTER_%d_HP %d", &monster_num, &hp);
            int idx = monster_num - 1;
            if (idx >= 0 && idx < monsters_capacity) {
                juego->monstruos[idx].hp = hp;
                juego->monstruos[idx].max_hp = hp;
            }
        }
        else if (strstr(linea, "_ATTACK_DAMAGE") && strstr(linea, "MONSTER_")) {
            int monster_num, damage;
            sscanf(linea, "MONSTER_%d_ATTACK_DAMAGE %d", &monster_num, &damage);
            int idx = monster_num - 1;
            if (idx >= 0 && idx < monsters_capacity) {
                juego->monstruos[idx].attack_damage = damage;
            }
        }
        else if (strstr(linea, "_VISION_RANGE") && strstr(linea, "MONSTER_")) {
            int monster_num, vision;
            sscanf(linea, "MONSTER_%d_VISION_RANGE %d", &monster_num, &vision);
            int idx = monster_num - 1;
            if (idx >= 0 && idx < monsters_capacity) {
                juego->monstruos[idx].vision_range = vision;
            }
        }
        else if (strstr(linea, "_ATTACK_RANGE") && strstr(linea, "MONSTER_")) {
            int monster_num, range;
            sscanf(linea, "MONSTER_%d_ATTACK_RANGE %d", &monster_num, &range);
            int idx = monster_num - 1;
            if (idx >= 0 && idx < monsters_capacity) {
                juego->monstruos[idx].attack_range = range;
            }
        }
        else if (strstr(linea, "_COORDS") && strstr(linea, "MONSTER_")) {
            int monster_num, x, y;
            sscanf(linea, "MONSTER_%d_COORDS %d %d", &monster_num, &x, &y);
            int idx = monster_num - 1;
            if (idx >= 0 && idx < monsters_capacity) {
                juego->monstruos[idx].start_coords.x = x;
                juego->monstruos[idx].start_coords.y = y;
                juego->monstruos[idx].current_x = x;
                juego->monstruos[idx].current_y = y;
            }
        }
    }
    
    fclose(archivo);
    
    int grid_size = juego->grid_width * juego->grid_height;
    juego->grid_mutexes = malloc(grid_size * sizeof(pthread_mutex_t));
    if (juego->grid_mutexes == NULL) {
        fprintf(stderr, "Error al asignar memoria para grid_mutexes\n");
        exit(EXIT_FAILURE);
    }
    
    for (int i = 0; i < grid_size; i++) {
        pthread_mutex_init(&juego->grid_mutexes[i], NULL);
    }
    
    printf("Configuración cargada\n");
    printf("Mutex iniciados (casillas): %d\n\n", grid_size);
}

int main(int argc, char *argv[]) {
    srand(time(NULL)); 
    
    if (argc != 2) {
        fprintf(stderr, "Uso: %s <archivo_configuracion>\n", argv[0]);
        return EXIT_FAILURE;
    }
    
    DatosJuego juego;
    pthread_mutex_init(&juego.print_mutex, NULL);
    pthread_mutex_init(&juego.heroes_total, NULL);

    leer_configuracion(argv[1], &juego);

    juego.vivos = juego.hero_count;
    
    printf("=== Bienvenido a Script-Fury V.1 ===\n");
    printf("Grid: %dx%d\n", juego.grid_width, juego.grid_height);
    printf("Total de Héroes: %d\n", juego.hero_count);
    printf("Total de Monstruos: %d\n\n", juego.monster_count);
    
    for (int i = 0; i < juego.hero_count; i++) {
        ThreadData *data = malloc(sizeof(ThreadData));
        data->juego = &juego;
        data->entity_id = i;
        pthread_create(&juego.heroes[i].thread, NULL, thread_heroe, data);
    }
    
    for (int i = 0; i < juego.monster_count; i++) {
        ThreadData *data = malloc(sizeof(ThreadData));
        data->juego = &juego;
        data->entity_id = i;
        pthread_create(&juego.monstruos[i].thread, NULL, thread_monstruo, data);
    }
    
    for (int i = 0; i < juego.hero_count; i++) {
        pthread_join(juego.heroes[i].thread, NULL);
    }
    
    for (int i = 0; i < juego.monster_count; i++) {
        pthread_join(juego.monstruos[i].thread, NULL);
    }
    
    printf("\nFin de la aventura.\n");
    
    liberar_juego(&juego);
    
    return EXIT_SUCCESS;
}