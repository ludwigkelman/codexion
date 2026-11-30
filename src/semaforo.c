#include <pthread.h>
#include <stdbool.h> 
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>

/*
typedef struct s_philo {
    int id;
    int meals_eaten;
    int last_meal_ms;
    pthread_t *fork_left;
    pthread_t *fork_right;
    t_table *table;             // Referencia a los datos compartidos
} t_philo;

typedef struct s_my_sem {
    int value;                  // Contador de recursos disponibles
    pthread_mutex_t lock;       // Protege el acceso atómico a 'value'
    pthread_cond_t wait_queue;  // Cola interna del SO para hilos internos
} t_my_mem;

typedef struct s_table {
    int num_philos;
    long time_to_die;
    long time_to_eat;
    long time_to_sleep;
    bool simulation_end;
    pthread_mutex_t *forks;     // Array dinámico de N mútex (tenedores)
    pthread_mutex_t write_lock; // Mutex para imprimir logs sin mezclarse
    t_my_mem *butler;           // Semáforo contador (valor inicial: N - 1)
    t_philo *philo;             // Array de N filósofos
} t_table;
*/

/*
Implementa un programa con dos hilos que compartan una bandera de estado protegida por un monitor. 
El hilo esperar debe bloquearse sin consumir CPU hasta que el hilo avisar complete una tarea simulada (por ejemplo, sleep(2)) y cambie el estado a listo. 
El programa debe funcionar correctamente incluso si el hilo avisar termina antes de que el hilo esperar comience a aguardar la señal.
*/

/*
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>

#define MAX_HILOS 64

// 1. Nodo del Min-Heap: representa un hilo esperando
typedef struct {
    int id_hilo;
    int prioridad;       // Menor número = mayor prioridad
    int turno_despertar; // 0 = esperando, 1 = le toca ejecutar
} NodoHilo;

// 2. Estructura del Semáforo con Min-Heap integrado
typedef struct {
    int valor;
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    NodoHilo *heap[MAX_HILOS]; // Array de punteros a nodos en espera
    int tamano_heap;
} SemaforoPrio;

// Argumentos para pasar a cada hilo trabajador
typedef struct {
    SemaforoPrio *sem;
    int id;
    int prioridad;
} ArgsHilo;

// --- FUNCIONES AUXILIARES DEL MIN-HEAP ---

void intercambiar(NodoHilo **a, NodoHilo **b) {
    NodoHilo *temp = *a;
    *a = *b;
    *b = temp;
}

void heap_insertar(SemaforoPrio *s, NodoHilo *nodo) {
    int i = s->tamano_heap;
    s->heap[i] = nodo;
    s->tamano_heap++;

    // Heapify Up: subir mientras tenga mayor prioridad (menor número) que su padre
    while (i > 0) {
        int padre = (i - 1) / 2;
        if (s->heap[i]->prioridad < s->heap[padre]->prioridad) {
            intercambiar(&s->heap[i], &s->heap[padre]);
            i = padre;
        } else {
            break;
        }
    }
}

NodoHilo* heap_extraer_min(SemaforoPrio *s) {
    if (s->tamano_heap == 0) return NULL;

    NodoHilo *min = s->heap[0];
    s->tamano_heap--;
    s->heap[0] = s->heap[s->tamano_heap];

    // Heapify Down: bajar para restaurar el orden del Min-Heap
    int i = 0;
    while (1) {
        int izq = 2 * i + 1;
        int der = 2 * i + 2;
        int menor = i;

        if (izq < s->tamano_heap && s->heap[izq]->prioridad < s->heap[menor]->prioridad) {
            menor = izq;
        }
        if (der < s->tamano_heap && s->heap[der]->prioridad < s->heap[menor]->prioridad) {
            menor = der;
        }

        if (menor != i) {
            intercambiar(&s->heap[i], &s->heap[menor]);
            i = menor;
        } else {
            break;
        }

    }
    return min;
}

// --- FUNCIONES DEL SEMÁFORO PERSONALIZADO ---

void mi_sem_init(SemaforoPrio *s, int valor_inicial) {
    s->valor = valor_inicial;
    s->tamano_heap = 0;
    pthread_mutex_init(&s->mutex, NULL);
    pthread_cond_init(&s->cond, NULL);
}

void mi_sem_destroy(SemaforoPrio *s) {
    pthread_mutex_destroy(&s->mutex);
    pthread_cond_destroy(&s->cond);
}

void mi_sem_wait(SemaforoPrio *s, int id_hilo, int prioridad) {
    pthread_mutex_lock(&s->mutex);

    // Si hay recursos libres y nadie esperando antes, entra directo
    if (s->valor > 0 && s->tamano_heap == 0) {
        s->valor--;
        pthread_mutex_unlock(&s->mutex);
        return;
    }

    // Si no, se encola en el Min-Heap usando su propia memoria local (stack)
    NodoHilo mi_nodo = {
        .id_hilo = id_hilo,
        .prioridad = prioridad,
        .turno_despertar = 0
    };

    heap_insertar(s, &mi_nodo);

    // Espera hasta que mi_sem_post extraiga exactamente este nodo
    while (!mi_nodo.turno_despertar) {
        pthread_cond_wait(&s->cond, &s->mutex);
    }

    pthread_mutex_unlock(&s->mutex);
}

void mi_sem_post(SemaforoPrio *s) {
    pthread_mutex_lock(&s->mutex);

    if (s->tamano_heap > 0) {
        // Saca al hilo más urgente y le cede el turno directamente
        NodoHilo *siguiente = heap_extraer_min(s);
        siguiente->turno_despertar = 1;
        pthread_cond_broadcast(&s->cond);
    } else {
        // Nadie esperando: devuelve el recurso al contador
        s->valor++;
    }

    pthread_mutex_unlock(&s->mutex);
}

// --- SIMULACIÓN DE IMPRESORA ---

void* tarea_impresion(void* arg) {
    ArgsHilo *datos = (ArgsHilo *)arg;

    mi_sem_wait(datos->sem, datos->id, datos->prioridad);

    // Sección crítica (uso de la impresora)
    printf("[Hilo %d - Prio %d] Imprimiendo...\n", datos->id, datos->prioridad);
    sleep(1); // Simula tiempo de impresión

    mi_sem_post(datos->sem);
    return NULL;
}

int main(void) {
    SemaforoPrio sem;
    mi_sem_init(&sem, 1);

    int prioridades[6] = {5, 8, 2, 10, 1, 4};
    pthread_t hilos[6];
    ArgsHilo args[6];

    for (int i = 0; i < 6; i++) {
        args[i].sem = &sem;
        args[i].id = i + 1;
        args[i].prioridad = prioridades[i];

        pthread_create(&hilos[i], NULL, tarea_impresion, &args[i]);
        usleep(10000); // 10 ms para garantizar el orden de llegada al semáforo
    }

    for (int i = 0; i < 6; i++) {
        pthread_join(hilos[i], NULL);
    }

    mi_sem_destroy(&sem);
    return 0;
}

*/
#define TOTAL_THREADS 2
typedef struct Table {
    long time_to_bornout;
    long time_to_compile;
    long time_to_debug;
    long time_to_refactor;
    long coldown;
    int number_of_compiles_required;
} Table;

typedef struct Dongle {
    int idDongle;
    int disponible;
    // registro de llamadas == heap
    Table *table;
} Dongle;

typedef struct Coder {
    int idCoder;

    Dongle *dongleLeft;
    Dongle *dongleRight;

    Watcher *watch;

    Table *table;
    pthread_t thread;
} Coder;

typedef struct Watcher {
    int total_threads;

    pthread_cond_t cond;
    pthread_mutex_t mutex;
} Watcher; 

void watcher_vigila(Coder *s) {
    pthread_mutex_lock(&s->mutex); // bloqueamos el dongle o el watcher ?

    // Si hay recursos libres y nadie esperando antes, entra directo
    if (s->valor > 0 && s->tamano_heap == 0) {
        s->valor--;
        pthread_mutex_unlock(&s->mutex);
        return;
    }

    while (!mi_nodo.turno_despertar) {
        pthread_cond_wait(&s->cond, &s->mutex);
    }

    pthread_mutex_unlock(&s->mutex);
}


void watcher_avisa(Coder *s) {
    pthread_mutex_lock(&s->mutex);

    if (s->tamano_heap > 0) {
        // Saca al hilo más urgente y le cede el turno directamente
        NodoHilo *siguiente = heap_extraer_min(s);
        siguiente->turno_despertar = 1;
        pthread_cond_broadcast(&s->cond);
    } else {
        // Nadie esperando: devuelve el recurso al contador
        s->valor++;
    }

    pthread_mutex_unlock(&s->mutex);
}


void* ciclo_vida(void *arg) {
    Coder *coder = (Coder *)arg;

    // watcher vigila
    Dongle *primero = (coder->idCoder % 2 == 0) ? coder->dongleRight : coder->dongleLeft;
    Dongle *segundo = (coder->idCoder % 2 == 0) ? coder->dongleLeft : coder->dongleRight;

    for (int i = 0; i < 10; i++) { // 10 es el número total de compilados
        // cuando un coder pide un dongle como los dos piden el mismo el que no lo haya cogido se queda suspendido
        pthread_mutex_lock(primero->mutex);
        pthread_mutex_lock(segundo->mutex);

        // pasan a no estar disponibles
        primero->disponible = 1;
        segundo->disponible = 1;


        while(coder->)

        // compilado - debugear -refactorizar
        printf("Hello\n %i", coder->idCoder);


        // pasan a estar disponibles
        primero->disponible = 0;
        segundo->disponible = 0;

        pthread_mutex_unlock(segundo->mutex);
        pthread_mutex_unlock(primero->mutex);
    }
    printf("Hello")

    // watcher avisa

}

void wake_up_watcher(Watcher *s, int total_hilos) {
    s->total_hilos = total_hilos;
    // s->tamano_heap = 0;
    pthread_mutex_init(&s->mutex, NULL);
    pthread_cond_init(&s->cond, NULL);
}

void sleep_watcher(Watcher *s) {
    pthread_mutex_destroy(&s->mutex);
    pthread_cond_destroy(&s->cond);
}



int main() {
    // instanciar
    int total_hilos = 10;
    Watcher watch;

    wake_up_watcher(&watcher, total_hilos);

    Coder *coders;
    Dongle *dongles;
    Table table = {
        .time_to_bornout = 1000,
        .time_to_compile = 100,
        .time_to_debug = 100,
        .time_to_refactor = 100,
        .coldown = 50,
        .number_of_compiles_required = 5,
    };

    coders = malloc(TOTAL_THREADS * sizeof(Coder));
    dongles = malloc(TOTAL_THREADS * sizeof(Dongle));

    
    for (int i = 0; i < TOTAL_THREADS; i++) {
        coders[i].idCoder = i;
        coders[i].table = &table;

        dongles[i].idDongle = i;
        dongles[i].table = &table;
        // 0 no es disponible - 1 si es disponible
        dongles[i].disponible = 0;
    }

    // asignar los dongles a cada uno de los coders
    for (int i = 0; i < TOTAL_THREADS; i++) {
        int idLeft = (i - 1 + TOTAL_THREADS) % TOTAL_THREADS;
        int idRight = i;

        coders[i].dongleLeft = &dongles[idLeft];
        coders[i].dongleRight = &dongles[idRight];
    }    

    // iniciar hilos y mutex
    for (int i = 0; i < TOTAL_THREADS; i++) {
        pthread_mutex_init(&dongles[i].mutex, NULL);
    }

    for (int i = 0; i < TOTAL_THREADS; i++) {
        pthread_create(&coders[i].thread, NULL, ciclo_vida, &coders[i]);
    }

    // destruir
    for (int i = 0; i < TOTAL_THREADS; i++) {
        pthread_join(coders[i].thread, NULL);
        pthread_mutex_destroy(&dongles[i].mutex);
    }


    sleep_watcher(&watcher)
}
