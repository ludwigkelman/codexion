
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <pthread.h>
#include <sys/time.h>
#include <unistd.h>
#include <stdint.h>

typedef enum e_scheduler {
    POLICY_NONE,
    POLICY_FIFO,
    POLICY_EDF
} t_scheduler;

typedef struct s_config {
    int         number_of_coders;
    int64_t     time_to_burnout;
    int64_t     time_to_compile;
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
    int64_t cooldown_until;

    struct Objeto *siguiente;
    pthread_mutex_t candado;
} Objeto;

typedef struct s_Grafo Grafo;

typedef struct Persona {
    int idPersona;
    char nombre[50];

    int64_t start_time;
    int64_t last_compile_time;
    int compiles_completed;

    int64_t last_compile_start;
    bool finished;

    // Datos del scheduler
    int64_t waiting_since;
    int64_t deadline;
    bool waiting;

    Objeto *objetoIzq;
    Objeto *objetoDrc;

    t_config *config;
    Grafo *grafo;


    pthread_t hilo;
} Persona;

struct s_Grafo {
    int vertices;
    Persona *personas;
    Objeto *objetos;

    // Sincronización del scheduler
    pthread_mutex_t scheduler_mutex;
    pthread_cond_t scheduler_cond;
};

int64_t get_time_ms(void)
{
    struct timeval tv;

    gettimeofday(&tv, NULL);

    return (tv.tv_sec * 1000LL) + (tv.tv_usec / 1000);
}

void smart_sleep(int64_t ms)
{
    int64_t start = get_time_ms();

    while ((get_time_ms() - start) < ms)
        usleep(500);
}

/*
** Selecciona la persona con mayor prioridad.
** Solo considera personas cuyos dos dongles están disponibles.
**
** Debe ejecutarse con scheduler_mutex bloqueado.
*/
Persona *seleccionar_persona(Grafo *grafo, t_scheduler scheduler)
{
    Persona *seleccion = NULL;

    for (int i = 0; i < grafo->vertices; i++)
    {
        Persona *actual = &grafo->personas[i];

        if (!actual->waiting)
            continue;

        if (actual->objetoIzq->isTaken ||
            actual->objetoDrc->isTaken)
            continue;

        if (seleccion == NULL)
        {
            seleccion = actual;
            continue;
        }

        if (scheduler == POLICY_FIFO)
        {
            if (actual->waiting_since < seleccion->waiting_since)
                seleccion = actual;
        }
        else if (scheduler == POLICY_EDF)
        {
            if (actual->deadline < seleccion->deadline)
                seleccion = actual;

            // Desempate: FIFO
            else if (actual->deadline == seleccion->deadline &&
                     actual->waiting_since < seleccion->waiting_since)
                seleccion = actual;
        }
    }

    return seleccion;
}

/*
** Solicita los dos dongles.
**
** POLICY_NONE:
** Competición directa entre hilos.
**
** POLICY_FIFO / POLICY_EDF:
** La adquisición está controlada por el scheduler.
*/
void solicitar_dongles(Persona *persona,
                       Objeto *primero,
                       Objeto *segundo)
{
    Grafo *grafo = persona->grafo;
    t_scheduler scheduler = persona->config->scheduler;

    // Comportamiento original: todos compiten
    if (scheduler == POLICY_NONE)
    {
        pthread_mutex_lock(&primero->candado);
        pthread_mutex_lock(&segundo->candado);

        primero->isTaken = true;
        segundo->isTaken = true;

        return;
    }

    pthread_mutex_lock(&grafo->scheduler_mutex);

    // Registrar solicitud
    persona->waiting = true;
    persona->waiting_since = get_time_ms();

    // Deadline: último fin de compilación + tiempo hasta burnout
    persona->deadline = persona->last_compile_time
                        + persona->config->time_to_burnout;

    pthread_cond_broadcast(&grafo->scheduler_cond);

    while (1)
    {
        Persona *seleccion = seleccionar_persona(
            grafo,
            scheduler
        );

        if (seleccion == persona)
        {
            /*
            ** Los dongles están disponibles.
            ** scheduler_mutex impide que otro hilo los reserve
            ** simultáneamente.
            */
            pthread_mutex_lock(&primero->candado);
            pthread_mutex_lock(&segundo->candado);

            primero->isTaken = true;
            segundo->isTaken = true;

            persona->waiting = false;

            pthread_cond_broadcast(&grafo->scheduler_cond);

            pthread_mutex_unlock(&grafo->scheduler_mutex);

            return;
        }

        pthread_cond_wait(
            &grafo->scheduler_cond,
            &grafo->scheduler_mutex
        );
    }
}

/*
** Libera los dongles y notifica al scheduler.
*/
void liberar_dongles(Persona *persona,
                     Objeto *primero,
                     Objeto *segundo)
{
    Grafo *grafo = persona->grafo;
    t_scheduler scheduler = persona->config->scheduler;

    if (scheduler == POLICY_NONE)
    {
        primero->isTaken = false;
        segundo->isTaken = false;

        pthread_mutex_unlock(&segundo->candado);
        pthread_mutex_unlock(&primero->candado);

        persona->last_compile_time = get_time_ms();

        return;
    }

    pthread_mutex_lock(&grafo->scheduler_mutex);

    persona->last_compile_time = get_time_ms();

    primero->isTaken = false;
    segundo->isTaken = false;

    pthread_mutex_unlock(&segundo->candado);
    pthread_mutex_unlock(&primero->candado);

    pthread_cond_broadcast(&grafo->scheduler_cond);

    pthread_mutex_unlock(&grafo->scheduler_mutex);
}

void *ciclo_vida(void *arg)
{
    Persona *persona = (Persona *)arg;
    t_config *cfg = persona->config;

    Objeto *primero = (persona->idPersona % 2 == 0)
                      ? persona->objetoDrc
                      : persona->objetoIzq;

    Objeto *segundo = (persona->idPersona % 2 == 0)
                      ? persona->objetoIzq
                      : persona->objetoDrc;

    while (persona->compiles_completed <
           cfg->number_of_compiles_required)
    {
        solicitar_dongles(persona, primero, segundo);

        printf("%ld %d has taken a dongle\n",
            get_time_ms() - persona->start_time,
            persona->idPersona);

        printf("%ld %d has taken a dongle\n",
            get_time_ms() - persona->start_time,
            persona->idPersona);

        printf("%ld %d is compiling\n",
            get_time_ms() - persona->start_time,
            persona->idPersona);

        smart_sleep(cfg->time_to_compile);

        liberar_dongles(persona, primero, segundo);

        persona->compiles_completed++;

        if (persona->compiles_completed ==
            cfg->number_of_compiles_required)
        {
            printf("%ld %d has finished compiling\n",
                get_time_ms() - persona->start_time,
                persona->idPersona);
            break;
        }

        printf("%ld %d is debugging\n",
            get_time_ms() - persona->start_time,
            persona->idPersona);

        smart_sleep(cfg->time_to_debug);

        printf("%ld %d is refactoring\n",
            get_time_ms() - persona->start_time,
            persona->idPersona);

        smart_sleep(cfg->time_to_refactor);
    }

    return NULL;
}

Grafo *crearGrafo(int vertices,
                  const char *nombrePersona[],
                  const char *nombreObjeto[],
                  t_config *config)
{
    Grafo *grafo = malloc(sizeof(Grafo));

    if (!grafo)
        return NULL;

    grafo->personas = malloc(vertices * sizeof(Persona));
    grafo->objetos = malloc(vertices * sizeof(Objeto));

    if (!grafo->personas || !grafo->objetos)
        return NULL;

    grafo->vertices = vertices;

    pthread_mutex_init(&grafo->scheduler_mutex, NULL);
    pthread_cond_init(&grafo->scheduler_cond, NULL);

    int64_t inicio_simulacion = get_time_ms();

    for (int i = 0; i < vertices; i++)
    {
        grafo->objetos[i].idObjeto = i + 1;
        grafo->objetos[i].isTaken = false;

        strncpy(grafo->objetos[i].nombre, nombreObjeto[i], 49);
        grafo->objetos[i].nombre[49] = '\0';

        grafo->personas[i].idPersona = i + 1;

        strncpy(grafo->personas[i].nombre, nombrePersona[i], 49);
        grafo->personas[i].nombre[49] = '\0';

        grafo->personas[i].config = config;
        grafo->personas[i].grafo = grafo;

        grafo->personas[i].start_time = inicio_simulacion;
        grafo->personas[i].last_compile_time = inicio_simulacion;

        grafo->personas[i].waiting = false;
        grafo->personas[i].waiting_since = 0;
        grafo->personas[i].deadline = 0;

        grafo->personas[i].compiles_completed = 0;
    }

    for (int i = 0; i < vertices; i++)
    {
        int idxIzquierdo = (i - 1 + vertices) % vertices;
        int idxDerecho = i;

        grafo->personas[i].objetoIzq =
            &grafo->objetos[idxIzquierdo];

        grafo->personas[i].objetoDrc =
            &grafo->objetos[idxDerecho];
    }

    for (int i = 0; i < vertices; i++)
        pthread_mutex_init(&grafo->objetos[i].candado, NULL);

    for (int i = 0; i < vertices; i++)
    {
        pthread_create(
            &grafo->personas[i].hilo,
            NULL,
            ciclo_vida,
            &grafo->personas[i]
        );
    }

    for (int i = 0; i < vertices; i++)
        pthread_join(grafo->personas[i].hilo, NULL);

    return grafo;
}

int main(void) {
    const char *personas[50] = {
        "Ana", "Carlos", "Elena", "Javier", "Lucía",
        "Mateo", "Sofía", "Diego", "Valeria", "Hugo",
        "Paula", "Daniel", "Alba", "Alejandro", "Martina",
        "Pablo", "Julia", "Álvaro", "Emma", "Adrián",
        "Carmen", "David", "Sara", "Mario", "Noa",
        "Marcos", "Clara", "Lucas", "Irene", "Manuel",
        "Nerea", "Nicolás", "Laura", "Sergio", "Marta",
        "Jorge", "Andrea", "Alberto", "Natalia", "Rubén",
        "Rocío", "Óscar", "Beatriz", "Víctor", "Inés",
        "Raúl", "Alicia", "Iván", "Celia", "Gonzalo"
    };

    const char *objetos[50] = {
        "Mesa", "Silla", "Lámpara", "Libro", "Reloj",
        "Teclado", "Mochila", "Taza", "Llave", "Teléfono",
        "Monitor", "Ratón", "Cuaderno", "Bolígrafo", "Cargador",
        "Auriculares", "Cable", "Botella", "Gafas", "Carpeta",
        "Estuche", "Calculadora", "Regla", "Tijeras", "Grapadora",
        "Libreta", "Altavoz", "Cámara", "Micrófono", "Disco",
        "Memoria", "Adaptador", "Enchufe", "Linterna", "Brújula",
        "Mapa", "Termo", "Paraguas", "Cartera", "Moneda",
        "Candado", "Imán", "Pincel", "Lupa", "Cronómetro",
        "agenda", "Sobre", "Sello", "Clip", "Post-it"
    };

    t_config config = {
        .number_of_coders = 3,
        .time_to_burnout = 800,
        .time_to_compile = 200,
        .time_to_debug = 200,
        .time_to_refactor = 200,
        .number_of_compiles_required = 5,
        .dongle_cooldown = 50,
        .scheduler = POLICY_FIFO
    };

    Grafo *grafo = crearGrafo(
        config.number_of_coders,
        personas,
        objetos,
        &config
    );

    (void)grafo;

    return 0;
}
