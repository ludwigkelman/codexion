#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <pthread.h>
#include <sys/time.h>
#include <unistd.h>
#include <stdint.h>

// encnedido 1, apagado 0
#define TOTAL_THREADS 3

/*
typedef struct {
    int id_hilo;
    int prioridad;       // Menor número = mayor prioridad
    int turno_despertar; // 0 = esperando, 1 = le toca ejecutar
} NodoHilo;
*/

typedef struct Table {
    long time_to_bornout;
    long time_to_compile;
    long time_to_debug;
    long time_to_refactor;
    long coldown;

    int number_of_compiles_required;
    
    long start_time;
    long simulacion_terminada;
} Table;

typedef struct Dongle {
    int idDongle;
    int disponible;

    Table *table;
} Dongle;

typedef struct Watcher {
    int total_threads;

    // Heap *heap
    //pthread_cond_t cond[TOTAL_THREADS];
    pthread_cond_t cond;
    pthread_mutex_t mutex;
} Watcher; 

typedef struct Coder {
    int idCoder;

    // int granted;

    Dongle *dongleLeft;
    Dongle *dongleRight;

    Watcher *watch;

    Table *table;
    pthread_t thread;
} Coder;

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

#include <stdio.h>
#include <inttypes.h> // Para PRId64 (portabilidad en printf de int64_t)

// Función interna protegida por mutex
static void print_log(Coder *coder, const char *mensaje, int es_burnout) {
    Watcher *watch = coder->watch;
    Table *table = coder->table;

    pthread_mutex_lock(&watch->mutex);

    if (!table->simulacion_terminada) {
        int64_t timestamp = get_time_ms() - table->start_time;
        printf("%" PRId64 " %d %s\n", timestamp, coder->idCoder, mensaje);

        if (es_burnout) {
            table->simulacion_terminada = 1;
        }
    }

    pthread_mutex_unlock(&watch->mutex);
}

// --- TUS 5 FUNCIONES ESPECÍFICAS ---

void print_taken_dongle(Coder *coder) {
    print_log(coder, "has taken a dongle", 0);
}

void print_compiling(Coder *coder) {
    print_log(coder, "is compiling", 0);
}

void print_debugging(Coder *coder) {
    print_log(coder, "is debugging", 0);
}

void print_refactoring(Coder *coder) {
    print_log(coder, "is refactoring", 0);
}

void print_burned_out(Coder *coder) {
    print_log(coder, "burned out", 1);
}

// si una variable puede estar siendo escuchada o modificada por otro hilo tiene que ser protegida

// lock -> while (!condicion) wait -> cambiar estado -> unlock -> (trabajar fuera)
void coger_dongle(Coder *s) {
    Watcher *watch = s->watch;
    Dongle *dongleLeft = s->dongleLeft;
    Dongle *dongleRight = s->dongleRight;

    pthread_mutex_lock(&watch->mutex);

    // insertar en heap (watcher, coder)

    // ! while (!s->granted)
    while((!dongleLeft->disponible || !dongleRight->disponible) && !s->table->simulacion_terminada) {
        //pthread_cond_wait(&watch->cond[s->idCoder], &watch->mutex);
        pthread_cond_wait(&watch->cond, &watch->mutex);
    }

    if (!s->table->simulacion_terminada) {
        dongleLeft->disponible = 0;
        dongleRight->disponible = 0;

        int64_t timestamp = get_time_ms() - s->table->start_time;
        printf("%" PRId64 " %d has taken a dongle\n", timestamp, s->idCoder);
        printf("%" PRId64 " %d has taken a dongle\n", timestamp, s->idCoder);
    }

    pthread_mutex_unlock(&watch->mutex);
}

// lock -> cambiar estado -> signal -> broadcast -> unlock
void soltar_dongle(Coder *s) {
    Watcher *watch = s->watch;
    Dongle *dongleLeft = s->dongleLeft;
    Dongle *dongleRight = s->dongleRight;

    // es necesario bloquear tanto en uno como en otro porque estamos cambiando una variable que puede estar siendo modificada en todo el proceso
    pthread_mutex_lock(&watch->mutex);

    dongleLeft->disponible = 1;
    dongleRight->disponible = 1;
    // s->granted = 0;

    // Coder *next_coder = examinar_primer_coder(watch); // no es un pop
    // ahora hermanos, actuad
    pthread_cond_broadcast(&watch->cond);
    /*
    if ((!next_coder->dongleLeft->disponible && !next_coder->dongleRight->disponible) 
            && !s->table->simulacion_terminada) {
        eliminar_primer_coder_de_lista(watch);
        next_coder->granted = 1;
        pthread_cond_signal(&watch->cond[next_coder->idCoder]);

    }
    */
    pthread_mutex_unlock(&watch->mutex);
}


void* ciclo_vida(void *arg) {
    Coder *coder = (Coder *)arg;
    Watcher *watch = coder->watch;

    // watcher vigila
    
    for (int i = 0; i < coder->table->number_of_compiles_required; i++) { 
        coger_dongle(coder);

        print_compiling(coder);
        smart_sleep(coder->table->time_to_compile);

        soltar_dongle(coder);

        print_debugging(coder);
        smart_sleep(coder->table->time_to_debug);

        print_refactoring(coder);
        smart_sleep(coder->table->time_to_refactor);
    }

    return NULL;
}

void wake_up_watcher(Watcher *s, int total_hilos) {
    s->total_threads = total_hilos;
    // s->tamano_heap = 0;
    pthread_mutex_init(&s->mutex, NULL);
    pthread_cond_init(&s->cond, NULL); 
    /*
    for(int i = 0; i < total_hilos; i++) {
        //pthread_cond_init(&s->cond[i], NULL); 
    }
    */
}




void sleep_watcher(Watcher *s) {
    pthread_mutex_destroy(&s->mutex);
    pthread_cond_destroy(&s->cond);
    /*
    for(int i = 0; i < s->total_threads; i++) {
        pthread_cond_destroy(&s->cond[i]);
    }
    */
}


int main() {
    // instanciar
    int total_hilos = TOTAL_THREADS;
    Watcher watch;

    wake_up_watcher(&watch, total_hilos);

    Coder *coders;
    Dongle *dongles;
    Table table = {
        .time_to_bornout = 1000,
        .time_to_compile = 100,
        .time_to_debug = 100,
        .time_to_refactor = 100,
        .coldown = 50,
        .number_of_compiles_required = 5,
        .start_time = 0,              // Se inicializa justo antes de crear los hilos
        .simulacion_terminada = 0,
    };

    coders = malloc(total_hilos * sizeof(Coder));
    dongles = malloc(total_hilos * sizeof(Dongle));

    
    for (int i = 0; i < total_hilos; i++) {
        coders[i].idCoder = i;
        coders[i].table = &table;
        coders[i].watch = &watch;
        // empiezan estando inhabilitados porque es el watcher el que va a conceder el permiso
        // coders[i].granted = 0;

        dongles[i].idDongle = i;
        dongles[i].table = &table;
        // 0 no es disponible - 1 si es disponible
        dongles[i].disponible = 1;
    }

    // asignar los dongles a cada uno de los coders
    for (int i = 0; i < total_hilos; i++) {
        int idLeft = (i - 1 + total_hilos) % total_hilos;
        int idRight = i;

        coders[i].dongleLeft = &dongles[idLeft];
        coders[i].dongleRight = &dongles[idRight];
    }    

    // iniciar hilos y mutex
    // Fijamos el tiempo 0 justo antes de arrancar los hilos
    table.start_time = get_time_ms(); 
    
    for (int i = 0; i < total_hilos; i++) {
        pthread_create(&coders[i].thread, NULL, ciclo_vida, &coders[i]);
    }

    // destruir
    for (int i = 0; i < total_hilos; i++) {
        pthread_join(coders[i].thread, NULL);
    }

    sleep_watcher(&watch);

    free(dongles);
    free(coders);
}