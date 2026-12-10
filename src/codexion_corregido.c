#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <pthread.h>
#include <sys/time.h>
#include <unistd.h>
#include <stdint.h>
#include <inttypes.h>
#include <assert.h>
#include <errno.h>
#include <time.h>

#define HILOS_TOTALES 10

typedef enum Scheduler { FIFO, EDF } Scheduler;

typedef struct Tablilla {
    long tiempo_de_compilacion;
    long tiempo_de_refactorizacion;
    long tiempo_de_debuggear;
    long tiempo_para_quemarse;

    long cooldown;
    
    int numero_de_compilaciones;
    int64_t start_time;
    Scheduler scheduler;
} Tablilla;

typedef struct USB {
    int id;
    int64_t disponible_desde; /* instante a partir del cual puede volver a usarse */
} USB;

struct Programador;
typedef struct Monitor {
    int hilos_totales;
    struct Programador *programadores[HILOS_TOTALES];
    pthread_cond_t cola[HILOS_TOTALES];
    pthread_cond_t cambio_estado;
    pthread_mutex_t candado;
    pthread_t hilo_monitor;

    bool detener;
    bool burnout_detectado;
    
    uint64_t siguiente_ticket;
    Tablilla *tablilla;
} Monitor;

typedef struct Programador {
    int id;
    bool estaVivo;
    bool esAutorizado;

    bool solicitando;
    
    bool jornada_terminada; /* terminó también debug y refactor de la última vuelta */
    int compilaciones;
    
    int64_t ultima_compilacion; /* instante de INICIO de la última compilación */
    uint64_t turno_solicitud;
    
    USB *usbIzq;
    USB *usbDrc;
    
    Tablilla *tablilla;
    Monitor *monitor;
    
    pthread_t hilo;
} Programador;

static int64_t get_time_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

/*
 * Espera interrumpible.
 * Debe llamarse fuera de cualquier sección crítica: adquiere el mutex
 * del monitor y espera en la condición propia del programador.
 * Devuelve true si terminó el tiempo; false si se detuvo la simulación.
 */
static bool esperar_fase(Programador *p, int64_t duracion_ms)
{
    Monitor *m = p->monitor;
    int idx = p->id - 1;
    int64_t fin = get_time_ms() + duracion_ms;
    bool terminada = false;

    pthread_mutex_lock(&m->candado);
    while (!m->detener) {
        int64_t ahora = get_time_ms();
        if (ahora >= fin) {
            terminada = true;
            break;
        }

        /* pthread_cond_timedwait usa CLOCK_REALTIME por defecto.
           Convertimos el tiempo restante a un instante absoluto REALTIME. */
        struct timespec ts;
        clock_gettime(CLOCK_REALTIME, &ts);
        int64_t restante = fin - ahora;
        ts.tv_sec += restante / 1000;
        ts.tv_nsec += (restante % 1000) * 1000000;
        if (ts.tv_nsec >= 1000000000L) {
            ts.tv_sec++;
            ts.tv_nsec -= 1000000000L;
        }
        pthread_cond_timedwait(&m->cola[idx], &m->candado, &ts);
    }
    pthread_mutex_unlock(&m->candado);
    return terminada;
}

static void print_log_locked(Programador *p, const char *msg)
{
    int64_t t = get_time_ms() - p->tablilla->start_time;
    printf("%" PRId64 " %d %s\n", t, p->id, msg);
    fflush(stdout);
}

/* No permite imprimir nuevas acciones después de activar la parada. */
static bool print_log_si_activa(Programador *p, const char *msg)
{
    Monitor *m = p->monitor;
    bool activa;

    pthread_mutex_lock(&m->candado);
    activa = !m->detener;
    if (activa)
        print_log_locked(p, msg);
    pthread_mutex_unlock(&m->candado);
    return activa;
}

static bool checkeando_constantes(Programador *p, int64_t ahora)
{
    return ahora - p->ultima_compilacion >= p->tablilla->tiempo_para_quemarse;
}

static bool usb_disponible(USB *usb, int64_t ahora)
{
    return ahora >= usb->disponible_desde;
}

/* Orden total: evita empates no deterministas en EDF. */
static bool tiene_precedencia(Programador *a, Programador *b)
{
    if (a->tablilla->scheduler == FIFO) {
        if (a->turno_solicitud != b->turno_solicitud)
            return a->turno_solicitud < b->turno_solicitud;
    } else {
        int64_t da = a->ultima_compilacion + a->tablilla->tiempo_para_quemarse;
        int64_t db = b->ultima_compilacion + b->tablilla->tiempo_para_quemarse;
        if (da != db)
            return da < db;
    }
    if (a->turno_solicitud != b->turno_solicitud)
        return a->turno_solicitud < b->turno_solicitud;
    return a->id < b->id;
}

/* Devuelve el solicitante con más prioridad entre quienes necesitan ESTE USB. */
static Programador *mejor_solicitante(USB *usb, Monitor *m)
{
    Programador *mejor = NULL;
    for (int i = 0; i < m->hilos_totales; ++i) {
        Programador *p = m->programadores[i];
        if (!p->solicitando || !p->estaVivo)
            continue;
        if (p->usbIzq != usb && p->usbDrc != usb)
            continue;
        if (mejor == NULL || tiene_precedencia(p, mejor))
            mejor = p;
    }
    return mejor;
}

/* Se llama siempre con monitor->candado bloqueado. */
static bool puede_reservar(Programador *p, int64_t ahora)
{
    Monitor *m = p->monitor;
    if (p->usbIzq == p->usbDrc)
        return false; /* un mismo dongle no puede ocupar las dos manos */
    if (!usb_disponible(p->usbIzq, ahora) || !usb_disponible(p->usbDrc, ahora))
        return false;
    return mejor_solicitante(p->usbIzq, m) == p
        && mejor_solicitante(p->usbDrc, m) == p;
}

/* Se llama con el mutex tomado. Registra la petición una sola vez. */
static void registrar_peticion(Programador *p)
{
    Monitor *m = p->monitor;
    if (!p->solicitando) {
        p->solicitando = true;
        p->turno_solicitud = ++m->siguiente_ticket;
    }
}

static bool pedimos_acceso(Programador *p)
{
    Monitor *m = p->monitor;
    int idx = p->id - 1;
    pthread_mutex_lock(&m->candado);
    registrar_peticion(p);
    pthread_cond_broadcast(&m->cambio_estado);

    while (!m->detener && p->estaVivo && !p->esAutorizado) {
        int64_t ahora = get_time_ms();
        if (checkeando_constantes(p, ahora))
            break;
        if (puede_reservar(p, ahora)) {
            /* Reserva atómica de ambos USB bajo el mismo mutex. */
            p->usbIzq->disponible_desde = INT64_MAX;
            p->usbDrc->disponible_desde = INT64_MAX;
            p->esAutorizado = true;
            p->solicitando = false;
            p->ultima_compilacion = ahora; /* momento de inicio, no de liberación */
            break;
        }
        pthread_cond_wait(&m->cola[idx], &m->candado);
    }

    bool concedido = p->esAutorizado && !m->detener;
    if (!concedido)
        p->solicitando = false;
    pthread_cond_broadcast(&m->cambio_estado);
    pthread_mutex_unlock(&m->candado);
    return concedido;
}

static void thunder_herd(Programador *p)
{
    Monitor *m = p->monitor;
    /* Solo los dos vecinos compiten por los dongles que acaba de liberar.
       Se despiertan ambos; el while vuelve a comprobar la condición real. */
    int izq = (p->id - 2 + m->hilos_totales) % m->hilos_totales;
    int drc = p->id % m->hilos_totales;
    pthread_cond_signal(&m->cola[izq]);
    if (drc != izq)
        pthread_cond_signal(&m->cola[drc]);
}

static void devolvemos_usbs(Programador *p)
{
    Monitor *m = p->monitor;
    pthread_mutex_lock(&m->candado);

    /* Idempotencia defensiva: solo libera si este programador los reservó. */
    if (p->esAutorizado) {
        int64_t disponibles = get_time_ms() + p->tablilla->cooldown;
        p->usbIzq->disponible_desde = disponibles;
        p->usbDrc->disponible_desde = disponibles;
        p->esAutorizado = false;
        thunder_herd(p);
        pthread_cond_broadcast(&m->cambio_estado);
    }
    pthread_mutex_unlock(&m->candado);
}

static void *jornada_laboral(void *arg)
{
    Programador *p = arg;
    Monitor *m = p->monitor;

    for (int i = 0; i < p->tablilla->numero_de_compilaciones; ++i) {
        if (!pedimos_acceso(p))
            break;

        /* Si la parada llega justo después de conceder los USB, los soltamos. */
        if (!print_log_si_activa(p, "has taken a dongle")
            || !print_log_si_activa(p, "has taken a dongle")
            || !print_log_si_activa(p, "is compiling")) {
            devolvemos_usbs(p);
            break;
        }

        if (!esperar_fase(p, p->tablilla->tiempo_de_compilacion)) {
            devolvemos_usbs(p);
            break;
        }

        /* Comprobar la parada y contabilizar la compilación bajo el mismo mutex. */
        pthread_mutex_lock(&m->candado);
        if (m->detener) {
            pthread_mutex_unlock(&m->candado);
            devolvemos_usbs(p);
            break;
        }
        p->compilaciones++;
        pthread_mutex_unlock(&m->candado);

        /* Los USB se liberan incluso si el monitor detiene la simulación ahora. */
        devolvemos_usbs(p);

        if (!print_log_si_activa(p, "is debugging"))
            break;
        if (!esperar_fase(p, p->tablilla->tiempo_de_debuggear))
            break;

        if (!print_log_si_activa(p, "is refactoring"))
            break;
        if (!esperar_fase(p, p->tablilla->tiempo_de_refactorizacion))
            break;
    }

    pthread_mutex_lock(&m->candado);
    if (!m->detener
        && p->compilaciones == p->tablilla->numero_de_compilaciones)
        p->jornada_terminada = true;
    pthread_cond_broadcast(&m->cambio_estado);
    pthread_mutex_unlock(&m->candado);
    return NULL;
}

/* Monitor independiente: vigila deadlines y finalización global. */
static void *vigilar_simulacion(void *arg)
{
    Monitor *m = arg;
    pthread_mutex_lock(&m->candado);
    while (!m->detener) {
        int64_t ahora = get_time_ms();
        int64_t proximo_deadline = INT64_MAX;
        bool todos_terminaron = true;

        for (int i = 0; i < m->hilos_totales; ++i) {
            Programador *p = m->programadores[i];
            if (!p->jornada_terminada)
                todos_terminaron = false;
            if (p->jornada_terminada
                || p->compilaciones >= p->tablilla->numero_de_compilaciones)
                continue;
            int64_t deadline = p->ultima_compilacion + p->tablilla->tiempo_para_quemarse;
            if (ahora >= deadline) {
                p->estaVivo = false;
                m->burnout_detectado = true;
                m->detener = true;
                print_log_locked(p, "burned out");
                break;
            }
            if (deadline < proximo_deadline)
                proximo_deadline = deadline;
        }
        /* El monitor también debe despertar cuando termina algún cooldown.
           Si no, los hilos podrían dormir hasta el siguiente burnout. */
        for (int i = 0; i < m->hilos_totales; ++i) {
            USB *u = m->programadores[i]->usbDrc;
            if (u->disponible_desde != INT64_MAX
                && u->disponible_desde > ahora
                && u->disponible_desde < proximo_deadline)
                proximo_deadline = u->disponible_desde;
        }
        if (m->detener)
            break;
        if (todos_terminaron) {
            m->detener = true;
            break;
        }
        for (int i = 0; i < m->hilos_totales; ++i)
            pthread_cond_broadcast(&m->cola[i]);

        /* Timed wait: no polling continuo; despierta cerca del deadline. */
        if (proximo_deadline == INT64_MAX) {
            pthread_cond_wait(&m->cambio_estado, &m->candado);
        } else {
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            int64_t espera = proximo_deadline - get_time_ms();
            if (espera < 1)
                espera = 1;
            ts.tv_sec += espera / 1000;
            ts.tv_nsec += (espera % 1000) * 1000000;
            if (ts.tv_nsec >= 1000000000L) {
                ts.tv_sec++;
                ts.tv_nsec -= 1000000000L;
            }
            pthread_cond_timedwait(&m->cambio_estado, &m->candado, &ts);
        }
    }
    for (int i = 0; i < m->hilos_totales; ++i)
        pthread_cond_broadcast(&m->cola[i]);
    pthread_mutex_unlock(&m->candado);
    return NULL;
}

static int inicializar_monitor(Monitor *m, Tablilla *t)
{
    m->hilos_totales = HILOS_TOTALES;
    m->detener = false;
    m->burnout_detectado = false;
    m->siguiente_ticket = 0;
    m->tablilla = t;
    if (pthread_mutex_init(&m->candado, NULL) != 0)
        return -1;
    if (pthread_cond_init(&m->cambio_estado, NULL) != 0)
        return -1;
    for (int i = 0; i < m->hilos_totales; ++i) {
        if (pthread_cond_init(&m->cola[i], NULL) != 0)
            return -1;
    }
    return 0;
}

static void destruir_monitor(Monitor *m)
{
    for (int i = 0; i < m->hilos_totales; ++i)
        pthread_cond_destroy(&m->cola[i]);
    pthread_cond_destroy(&m->cambio_estado);
    pthread_mutex_destroy(&m->candado);
}

int main(void)
{
    Tablilla t = {
        .tiempo_de_compilacion = 100,
        .tiempo_de_debuggear = 100,
        .tiempo_de_refactorizacion = 100,
        .tiempo_para_quemarse = 1000,
        .cooldown = 10,
        .numero_de_compilaciones = HILOS_TOTALES,
        .start_time = get_time_ms(),
        .scheduler = FIFO
    };
    Monitor m;
    USB usb[HILOS_TOTALES];
    Programador p[HILOS_TOTALES];

    if (inicializar_monitor(&m, &t) != 0) {
        fprintf(stderr, "No se pudo inicializar el monitor\n");
        return EXIT_FAILURE;
    }
    for (int i = 0; i < HILOS_TOTALES; ++i) {
        usb[i].id = i;
        usb[i].disponible_desde = t.start_time;
        p[i] = (Programador){
            .id = i + 1,
            .estaVivo = true,
            .esAutorizado = false,
            .solicitando = false,
            .jornada_terminada = false,
            .compilaciones = 0,
            .ultima_compilacion = t.start_time,
            .turno_solicitud = 0,
            .tablilla = &t,
            .monitor = &m
        };
        m.programadores[i] = &p[i];
    }
    for (int i = 0; i < HILOS_TOTALES; ++i) {
        p[i].usbDrc = &usb[i];
        p[i].usbIzq = &usb[(i - 1 + HILOS_TOTALES) % HILOS_TOTALES];
    }

    if (pthread_create(&m.hilo_monitor, NULL, vigilar_simulacion, &m) != 0) {
        fprintf(stderr, "No se pudo crear el hilo monitor\n");
        destruir_monitor(&m);
        return EXIT_FAILURE;
    }
    int creados = 0;
    for (int i = 0; i < HILOS_TOTALES; ++i) {
        if (pthread_create(&p[i].hilo, NULL, jornada_laboral, &p[i]) != 0)
            break;
        creados++;
    }
    if (creados != HILOS_TOTALES) {
        pthread_mutex_lock(&m.candado);
        m.detener = true;
        pthread_cond_broadcast(&m.cambio_estado);
        for (int i = 0; i < HILOS_TOTALES; ++i)
            pthread_cond_broadcast(&m.cola[i]);
        pthread_mutex_unlock(&m.candado);
    }
    for (int i = 0; i < creados; ++i)
        pthread_join(p[i].hilo, NULL);
    pthread_mutex_lock(&m.candado);
    m.detener = true;
    pthread_cond_broadcast(&m.cambio_estado);
    pthread_mutex_unlock(&m.candado);
    pthread_join(m.hilo_monitor, NULL);
    destruir_monitor(&m);
    return EXIT_SUCCESS;
}