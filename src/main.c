#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <pthread.h>
#include <sys/time.h>
#include <unistd.h>
#include <stdint.h>

typedef enum e_scheduler {
    POLICY_FIFO,
    POLICY_EDF
} t_scheduler;

typedef struct s_config {
    int         number_of_coders;
    int64_t     time_to_burnout;
    int64_t     time_to_compile;+
    
    
    
    
    
    
    
    
    int64_t     time_to_debug;
    int64_t     time_to_refactor;
    int         number_of_compiles_required;
    int64_t     dongle_cooldown;
    t_scheduler scheduler;
} t_config;

typedef struct Objeto {
    int idObjeto;
    char nombre[50];
    bool isTaken;

    struct Objeto *siguiente;
    pthread_mutex_t candado;
} Objeto;

typedef struct Persona {
    int idPersona;
    char nombre[50];
    int64_t start_time;      // Añadido para coincidir con ciclo_vida

    Objeto *objetoIzq;
    Objeto *objetoDrc;
    t_config *config;        // Añadido para coincidir con ciclo_vida

    pthread_t hilo;
} Persona;

typedef struct Grafo {
    int vertices;
    Persona *personas;
    Objeto *objetos;
} Grafo;

int64_t get_time_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (tv.tv_sec * 1000LL) + (tv.tv_usec / 1000);
}

void smart_sleep(int64_t ms) {
    int64_t start = get_time_ms();
    while ((get_time_ms() - start) < ms) {
        usleep(500);
    }
}

void *ciclo_vida(void *arg) {
    Persona *persona = (Persona *)arg;
    t_config *cfg = persona->config;

    // Evita deadlock: los IDs pares bloquean primero el derecho y los impares el izquierdo
    Objeto *primero = (persona->idPersona % 2 == 0) ? persona->objetoDrc : persona->objetoIzq;
    Objeto *segundo = (persona->idPersona % 2 == 0) ? persona->objetoIzq : persona->objetoDrc;

    while (1) {
        pthread_mutex_lock(&primero->candado);
        pthread_mutex_lock(&segundo->candado);

        if (!primero->isTaken && !segundo->isTaken) {x
            primero->isTaken = true;
            printf("%ld %d has taken a dongle\n", get_time_ms() - persona->start_time, persona->idPersona);

            segundo->isTaken = true;
            printf("%ld %d has taken a dongle\n", get_time_ms() - persona->start_time, persona->idPersona);

            printf("%ld %d is compiling\n", get_time_ms() - persona->start_time, persona->idPersona);
            smart_sleep(cfg->time_to_compile);

            primero->isTaken = false;
            segundo->isTaken = false;
            pthread_mutex_unlock(&segundo->candado);
            pthread_mutex_unlock(&primero->candado);

            printf("%ld %d is debugging\n", get_time_ms() - persona->start_time, persona->idPersona);
            smart_sleep(cfg->time_to_debug);

            printf("%ld %d is refactoring\n", get_time_ms() - persona->start_time, persona->idPersona);
            smart_sleep(cfg->time_to_refactor);
        } else {
            pthread_mutex_unlock(&segundo->candado);
            pthread_mutex_unlock(&primero->candado);
            usleep(500);
        }
    }
    return NULL;
}


Grafo *crearGrafo(int vertices, const char *nombrePersona[], const char *nombreObjeto[], t_config *config) {
    Grafo *grafo = malloc(sizeof(Grafo));
    if(!grafo) { return NULL; }
    
    grafo->personas = malloc(vertices * sizeof(Persona));
    grafo->objetos = malloc(vertices * sizeof(Objeto));
    grafo->vertices = vertices;

    int64_t inicio_simulacion = get_time_ms(); // Tiempo común de arranque

    for(int i = 0; i < vertices; i++) {
        grafo->objetos[i].idObjeto = i + 1;
        grafo->objetos[i].isTaken = false;
        strncpy(grafo->objetos[i].nombre, nombreObjeto[i], 49);
        grafo->objetos[i].nombre[49] = '\0';

        grafo->personas[i].idPersona = i + 1;
        strncpy(grafo->personas[i].nombre, nombrePersona[i], 49);
        grafo->personas[i].nombre[49] = '\0';

        grafo->personas[i].config = config;             // Corregido: '.' en lugar de '->'
        grafo->personas[i].start_time = inicio_simulacion; // Inicializado
    }

    for(int i = 0; i < vertices; i++) {
        int idxIzquierdo = (i - 1 + vertices) % vertices;
        int idxDerecho = i;

        grafo->personas[i].objetoIzq = &grafo->objetos[idxIzquierdo];
        grafo->personas[i].objetoDrc = &grafo->objetos[idxDerecho];
    }

    for(int i = 0; i < vertices; i++) {
        pthread_mutex_init(&grafo->objetos[i].candado, NULL);
    }

    // Se inician todos los hilos después de tener todos los mutex inicializados
    for(int i = 0; i < vertices; i++) {
        pthread_create(&grafo->personas[i].hilo, NULL, ciclo_vida, &grafo->personas[i]);
    }

    for(int i = 0; i < vertices; i++) {
        pthread_join(grafo->personas[i].hilo, NULL);
        pthread_mutex_destroy(&grafo->objetos[i].candado);
    }

    return grafo;
}

int main() {
    const char *personas[10] = {
        "Ana", "Carlos", "Elena", "Javier", "Lucía",
        "Mateo", "Sofía", "Diego", "Valeria", "Hugo"
    };

    const char *objetos[10] = {
        "Mesa", "Silla", "Lámpara", "Libro", "Reloj",
        "Teclado", "Mochila", "Taza", "Llave", "Teléfono"
    };

    t_config config = {
        .number_of_coders = 4,
        .time_to_burnout = 800,
        .time_to_compile = 200,
        .time_to_debug = 200,
        .time_to_refactor = 200,
        .number_of_compiles_required = 5,
        .dongle_cooldown = 50,
        .scheduler = POLICY_FIFO
    };

    Grafo *grafo = crearGrafo(config.number_of_coders, personas, objetos, &config);    
    (void)grafo;

    return 0;
}
