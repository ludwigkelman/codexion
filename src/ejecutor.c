#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <pthread.h>
#include <sys/time.h>
#include <unistd.h>
#include <stdint.h>
#include <inttypes.h> // Para PRId64 (portabilidad en printf de int64_t)
#include <assert.h>
#include <errno.h>

# define HILOS_TOTALES 10

// El programador pregunta al monitor. El monitor busca cual es el que tiene prioridad. 
// Luego comprueba si este tiene sus USB disponibles. Finalmente, autoriza al programador

typedef struct Monitor {
    int hilos_totales;

    struct Programador *programadores[HILOS_TOTALES];
    pthread_cond_t cola[HILOS_TOTALES];
    pthread_mutex_t candado;
} Monitor;

typedef struct Tablilla {
    long tiempo_de_compilación;
    long tiempo_de_refactorización;
    long tiempo_de_debuggear;
    long tiempo_para_quemarse;
    long cooldown;

    int numero_de_compilaciones;
    long start_time;
} Tablilla;

typedef struct USB {
    int id;
    int estaDisponible;

    Tablilla *tablilla;
} USB;


typedef struct Programador {
    int id;

    int estaVivo;
    int esAutorizado;
    long ultima_compilación;

    USB *usbIzq;
    USB *usbDrc;

    Tablilla *tablilla;
    Monitor *monitor;
    pthread_t hilo;
} Programador;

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

static void print_log(Programador *programador, const char *mensaje) {
    assert(programador != NULL);

    Monitor *monitor = programador->monitor;
    Tablilla *tablilla = programador->tablilla;

    assert(monitor != NULL);
    assert(tablilla != NULL);

    int res = pthread_mutex_lock(&monitor->candado);
    if (res == EDEADLK) {
        printf("¡Error! Este hilo ya tenía el mutex bloqueado.\n");
        return ;
    }
    int64_t timestamp = get_time_ms() - tablilla->start_time;
    printf("%" PRId64 " %d %s\n", timestamp, programador->id, mensaje);

    pthread_mutex_unlock(&monitor->candado);
}

void print_taken_dongle(Programador *programador) {
    print_log(programador, "has taken a dongle");
}

void print_left_dongle(Programador *programador) {
    print_log(programador, "has left a dongle");
}

void print_compiling(Programador *programador) {
    print_log(programador, "is compiling");
}

void print_debugging(Programador *programador) {
    print_log(programador, "is debugging");
}

void print_refactoring(Programador *programador) {
    print_log(programador, "is refactoring");
}

void print_burned_out(Programador *programador) {
    print_log(programador, "burned out");
}


int checkeando_constantes(Programador *programador) {
    assert(programador->tablilla != NULL);
    return ((get_time_ms() - programador->ultima_compilación > programador->tablilla->tiempo_para_quemarse));
}

int mirar_la_mesa(Programador *programador) {
    return programador->usbDrc->estaDisponible && programador->usbIzq->estaDisponible;
}

void dar_usbs(Monitor *monitor, int indice) {
    monitor->programadores[indice]->usbDrc->estaDisponible = 0;
    monitor->programadores[indice]->usbIzq->estaDisponible = 0;
}

void levantando_acta(Monitor *monitor, Programador *programador) {
    if(checkeando_constantes(programador)) {
        programador->estaVivo = 0;
        return ;
    }

    if(!mirar_la_mesa(programador)) {
        return ;
    }

    int indice_esperado = programador->id;
    for(int i = 0; i < monitor->hilos_totales; i++) {   
        if(monitor->programadores[i]->esAutorizado) {
            if (monitor->programadores[i]->ultima_compilación < programador->ultima_compilación) {
            indice_esperado = i;
            }
        }
    }

    if (indice_esperado == programador->id) {
        programador->esAutorizado = 1;
    }
}

void pedimos_acceso(Programador *programaor) {
    assert(programador != NULL);
    assert(programador->monitor != NULL);
    pthread_mutex_lock(&programador->monitor->candado);

    levantando_acta(programador->monitor, programador);

    // dormir
    while(!programador->esAutorizado && programador->estaVivo) {
        pthread_cond_wait(&programador->monitor->cola[programador->id - 1], &programador->monitor->candado);

        levantando_acta(programador->monitor, programador);
    }
    
    if(programador->estaVivo) {
        dar_usbs(programador->monitor, programador->id - 1);
    }
    pthread_mutex_unlock(&programador->monitor->candado);

}

void thunder_herd(Programador *programador) {
    for (int i = 0; i < programador->monitor->hilos_totales; i++) {
        if(i + 1 != programador->id) {
            pthread_cond_signal(&programador->monitor->cola[i]);
        }
    }
}

void devolvemos_usbs(Programador *programador) {
    assert(programador != NULL);
    assert(programador->monitor != NULL);

    int res = pthread_mutex_lock(&programador->monitor->candado);
    if (res == EDEADLK) {
        printf("¡Error! Este hilo ya tenía el mutex bloqueado.\n");
        return ;
    }

    Monitor *monitor = programador->monitor;
    int indice = programador->id - 1;

    monitor->programadores[indice]->usbIzq->estaDisponible = 1;
    monitor->programadores[indice]->usbDrc->estaDisponible = 1;

    monitor->programadores[indice]->esAutorizado = 0;

    // coldown usbs
    // smart_sleep(programador->tablilla->cooldown);
            // actualizamos ultima compilación.
    programador->ultima_compilación = get_time_ms();
    
    thunder_herd(programador);

    pthread_mutex_unlock(&programador->monitor->candado);
}

void *jornada_laboral(void *arg) {
    Programador *laburador = (Programador *)arg;
    
    for(int i = 0; i < laburador->tablilla->numero_de_compilaciones; i++) {
            pedimos_acceso(laburador);

            if(!laburador->estaVivo) {
                break ;
            }
            print_taken_dongle(laburador);
            print_taken_dongle(laburador);

            print_compiling(laburador);
            smart_sleep(laburador->tablilla->tiempo_de_compilación);

            devolvemos_usbs(laburador);

            print_debugging(laburador);
            smart_sleep(laburador->tablilla->tiempo_de_debuggear);

            print_refactoring(laburador);
            smart_sleep(laburador->tablilla->tiempo_de_refactorización);

    }
    return NULL;
}

void madrugon_para_ir_a_currar(Monitor *monitor, pthread_mutexattr_t *attr) {
    monitor->hilos_totales = HILOS_TOTALES;
    pthread_mutex_init(&monitor->candado, attr);
    for(int i = 0; i < monitor->hilos_totales; i++) {
        pthread_cond_init(&monitor->cola[i], NULL);
    }
}


void ya_acabo_la_jornada(Monitor *monitor) {
    pthread_mutex_destroy(&monitor->candado);
    for(int i = 0; i < monitor->hilos_totales; i++) {
        pthread_cond_destroy(&monitor->cola[i]);
    }
}

int main(void) {
    Tablilla tablilla = {
        .tiempo_de_compilación = 100,
        .tiempo_de_debuggear = 100,
        .tiempo_de_refactorización = 100,
        .cooldown = 10,
        .numero_de_compilaciones = HILOS_TOTALES,
        .tiempo_para_quemarse = 1000,
        .start_time = get_time_ms()
    };

    Monitor monitor;

    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK);


    madrugon_para_ir_a_currar(&monitor, &attr);
    USB usb[HILOS_TOTALES];
    Programador programador[HILOS_TOTALES];

    //instanciado valores
    for(int i = 0; i < HILOS_TOTALES; i++) {
        usb[i].id = i;
        usb[i].estaDisponible = 1;
        usb[i].tablilla = &tablilla;

        programador[i].id = i + 1;
        programador[i].esAutorizado = 0;
        programador[i].tablilla = &tablilla;
        programador[i].monitor = &monitor;
        programador[i].ultima_compilación = tablilla.start_time;
        programador[i].estaVivo = 1;

        monitor.programadores[i] = &programador[i];
    }

    for(int i = 0; i < HILOS_TOTALES; i++) {
        int izq = (i - 1 + HILOS_TOTALES) % HILOS_TOTALES;
        int drc = i;

        programador[i].usbDrc = &usb[drc];
        programador[i].usbIzq = &usb[izq];
    }

    for(int i = 0; i < HILOS_TOTALES; i++) {
        pthread_create(&programador[i].hilo, NULL, jornada_laboral, &programador[i]);
    }

    for(int i = 0; i < HILOS_TOTALES; i++) {
        pthread_join(programador[i].hilo, NULL);
    }

    ya_acabo_la_jornada(&monitor);
}

/*
[ ] Unificar nombres de tipos, variables y campos en todo el código (Tablilla vs Table, tablilla vs table, candado vs mutex, usbIzq/usbDrc vs usb_izq/usb_drc, estaDisponible/disponible, y devolvemos_usbs).

[ ] Corregir accesos a punteros y variables dentro de dar_usbs y devolvemos_usbs (monitor->candado y referencias a programador / programador->id).

[ ] Fijar la inicialización y actualización de ultima_compilación (misma base de tiempo y momento exacto en que se actualiza).

[ ] Definir y ajustar el criterio de levantando_acta según ultima_compilación y la disponibilidad de ambos USB (mirar_la_mesa), asegurando qué ocurre cuando nadie cumple o quién recibe esAutorizado = 1.

[ ] Revisar el uso de monitor->candado alrededor de levantando_acta, pthread_cond_wait y mirar_la_mesa para evitar bloqueos inconsistentes o re-bloqueos del mismo mutex.

[ ] Implementar el despertar colectivo sobre cola[i] (pthread_cond_broadcast) al devolver los USB y definir cómo reevalúan su condición los hilos que despiertan.

[ ] Actualizar el mensaje en print_taken_dongle a "dongle cogido" y verificar las dos llamadas tras pedimos_acceso.

[ ] Compilar y probar el comportamiento de jornada_laboral con varios hilos y comprobar que los USB quedan bien marcados al tomarse y liberarse.
*/
