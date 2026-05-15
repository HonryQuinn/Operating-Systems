# Tarea 2 Sistemas Operativos
## Simulación de un mini-Doom: Script-Fury V.1 

## Características Principales
- **Múltiples threads concurrentes**: Cada héroe y monstruo ejecuta en su propio thread
- **Sistema de grid con mutexes**: Cada casilla del mapa tiene su propio mutex para evitar colisiones
- **Estados de comportamiento**: 
  - Héroes: MOVING, FIGHTING, DEAD
  - Monstruos: PASIVO, ALERTA, MUERTO
- **Sistema de combate**: Ataques basados en rangos y daño configurable
- **Detección y alertas**: Los monstruos detectan héroes y alertan a otros monstruos cercanos
- **Soporte para N héroes**: Cada uno con su ruta independiente

## Compilación
```bash
gcc doom.c -o doom -lpthread -lm
```

## Ejecución
La configuración a probar debe residir en el mismo directorio que el archivo ejecutable.
```bash
./doom ejemplo.txt
```

**Ejemplo**:
```bash
./doom config.txt
```

## Funcionamiento del Código

### Estructura de Datos Principal
- **DatosJuego**: Contiene el estado global del juego
- **Heroe**: Estructura con HP, daño, rango de ataque y path a seguir
- **Monstruo**: Estructura con HP, daño, rango de visión y ataque

### Lógica de Threads

#### Thread Héroe
1. Bloquea la casilla inicial con `grid_mutex`
2. Recorre su path predefinido casilla por casilla
3. En cada movimiento:
   - Adquiere el mutex de la nueva casilla con `trylock` (evita deadlock)
   - Libera el mutex de la casilla anterior
   - Verifica si hay monstruos en rango de ataque
   - Ataca hasta eliminar todos los monstruos en rango
4. Termina cuando:
   - Completa su ruta
   - Su HP llega a 0 (muere)

#### Thread Monstruo
1. Bloquea la casilla inicial con `grid_mutex`
2. Loop infinito con dos estados:
   - **PASIVO**: Espera hasta detectar un héroe en su rango de visión
   - **ALERTA**: Persigue al héroe más cercano y ataca si está en rango
3. Termina cuando:
   - Su HP llega a 0 (muere)
   - No quedan héroes vivos

### Mecanismos de Sincronización

1. **grid_mutexes[]**: Array de mutexes, uno por cada casilla del grid
   - Previene que dos entidades ocupen la misma casilla simultáneamente
   - Usa `pthread_mutex_trylock()` con reintentos para evitar deadlocks

2. **print_mutex**: Serializa la salida por consola

3. **heroes_total**: Protege el contador de héroes vivos

4. **Mutexes individuales**: Cada héroe y monstruo tiene su propio mutex para proteger sus atributos

### Prevención de Deadlocks
- Uso de `pthread_mutex_trylock()` con estrategia de reintento
- Backoff exponencial: espera aleatoria cuando no puede adquirir un mutex
- Las entidades liberan sus mutexes antes de intentar adquirir otros

## Delays de Simulación
- **MOVEMENT_DELAY**: 1 segundo (1,000,000 µs)
- **ATTACK_DELAY**: 2 segundos (2,000,000 µs)

## Condiciones de Término
La simulación termina cuando:
1. **Todos los héroes llegan a su destino**: Victoria de los héroes
2. **Todos los héroes mueren**: Victoria de los monstruos
3. **Todos los monstruos mueren**: Los héroes completan su camino

## Notas de Implementación
- Distancia calculada mediante **Distancia de Manhattan**: `|x1-x2| + |y1-y2|`
- Memoria dinámica liberada correctamente al finalizar

#END
