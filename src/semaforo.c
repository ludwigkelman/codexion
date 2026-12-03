#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <pthread.h>
#include <sys/time.h>
#include <unistd.h>
#include <stdint.h>
#include <inttypes.h> // Para PRId64 (portabilidad en printf de int64_t)

// encendido 1, apagado 0
/*
Estado inicial	¿Cómo está el sistema justo antes de entrar?
Precondiciones	¿Qué debe cumplirse para que pueda ejecutarse correctamente?
Estado modificado	¿Qué variables o recursos puede alterar?
Postcondiciones	¿Qué garantías ofrece al terminar?
Invariantes: ¿Qué propiedades deben mantenerse siempre, incluso mientras la función está ejecutándose? 
 *
*/
#define TOTAL_THREADS 10

/*
typedef struct {
    int id_hilo;
    int prioridad;       // Menor número = mayor prioridad
    int turno_despertar; // 0 = esperando, 1 = le toca ejecutar
} NodoHilo;
*/

/* ! Sobre INVARIANTES: Si esta propiedad dejase de cumplirse 
 * ¿podría producirse un comportamiento incorrecto?
 * 
 * ¿Necesita esta función conocer el estado de [insertart struct]?
 */ 


/*
 * OBJETIVO: Crear un programa concurrente que permita a diferentes Coders hacer uso de recursos compartidos
 * 
 * 1. N Coders (caso base 1) estan sentados en un hub circular. En el medio hay un Quantum Compiler
 * 
 * 2. Los Coders compilan, debugean o refactorizan alternativamente. No pueden hacer más de una acción a la vez
 *
 * 3. Hay USB dongles (Dongles) en la mesa. Hay tantos Dongles como Coders
 * 
 * 4. El Coder necesita dos Dongles para compilar
 * 
 * 5. Cuando acaban de compilar dejan los Dongles en la mesa y empiezan a debuggear y luego a refactorizar.
 * 
 * 6. La simulación termina cuando un Coder se quema (Burnout) porque no ha compilado a tiempo
 * 
 * 7. Todos los Coders tienen que compilar regularmente y no quemarse (Burnout)
 * 
 * 8. Los Coders no se comunican entre sí
 * 
 * 9. Los Coders no saben si alguno se va a quemar
 * 
 * ***************************** INVARIANTES **************************************
 * 
 * Un Dongle nunca puede pertenecer simultáneamente a dos Coders
 * 
 * Un Coder solo puede compilar si posee dos Dongles
 * 
 * Una solicitud concedida no puede peermanecer en el heap de solicitudes pendientes
 * 
 * Un Coder no puede recibir dos concesiones simultáneas
 * 
 * Toda modificación del estado compartido protegido debe respetar el protocolo del mutex
 * 
 * Una simulación terminada no debe conceder nuevas solicitudes
 * 
 * Cada recurso adquirido debe liberarse exactamente una vez
 * 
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
    pthread_cond_t cond[TOTAL_THREADS];
    // pthread_cond_t cond;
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


/*
 * FUNCIÓN: get_time_ms
 * PROPOSITO: obtener el tiempo en milisegundos (1000)
 *
 * INPUT:
 * - ninguno
 *
 * OUTPUT:
 * - devolver milisegundos
 *
 * ESTADO INICIAL:
 * - 
 *
 * PRECONDICIONES:
 * - 
 *
 * INVARIANTES:
 * -
 *
 * OPERACIONES:
 * 1.
 * 2.
 * 3.
 *
 * ESTADO MODIFICADO:
 * - 
 *
 * POSTCONDITIONS:
 * - 
 *
 * ERROR CASES:
 * - 
 *
 * EDGE CASES:
 * - 
 *
 * SYNCHRONIZATION:
 * - Mutex ownership:
 * - Shared resources:
 * - Condition variables:
 *
 * TESTS:
 * - Normal case:
 * - Boundary case:
 * - Error case:
 */

int64_t get_time_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (tv.tv_sec * 1000LL) + (tv.tv_usec / 1000);
}

/*
 * FUNCIÓN: smart_sleep
 * PROPOSITO: dormir el hilo un rango determinado. Permite simular operaciones de consumo
 *
 * INPUT:
 * - milisegundos (duración de espera expresada en milisegundos) 
 *
 * OUTPUT:
 * - ninguno
 *
 * ESTADO INICIAL:
 * - El hilo que invoca la función esta ejecutando un ciclo de vida
 *
 * PRECONDICIONES:
 * - ms debe ser un valor no negativo. El reloj debe estar disponible
 *
 * INVARIANTES:
 * - El instante incial [start] permanece constante durante la espera
 * - La condición de salida [(get_time_ms() - start) < ms] depende del tiempo transcurrido, no del número de iteraciones
 *
 * OPERACIONES:
 * 1. Registrar instante inicial
 * 2. Consultar repetidamente el tiempo transcurrido
 * 3. Suspender (dormir) temporalmente el hilo
 * 4. Finalizar cuando el intervalo haya transcurrido
 *
 * ESTADO MODIFICADO:
 * - 
 *
 * POSTCONDITIONS:
 * - 
 *
 * ERROR CASES:
 * - 
 *
 * EDGE CASES:
 * - 
 *
 * SYNCHRONIZATION:
 * - Mutex ownership:
 * - Shared resources:
 * - Condition variables:
 *
 * TESTS:
 * - Normal case:
 * - Boundary case:
 * - Error case:
 */

void smart_sleep(int64_t ms) {
    int64_t start = get_time_ms();
    while ((get_time_ms() - start) < ms) {
        usleep(500);
    }
}

/*
 * FUNCIÓN: print_log
 * PROPOSITO: Registrar los eventos de los Coders evitando que los mensajes se mezclen y garantizando la coherencia del estado de simulación
 *
 * INPUT:
 * - mensaje: descripción del evento
 * - coder: Coder que genera el evento
 *  -es_bornout: indica si el evento representa un burnout 
 *
 * OUTPUT:
 * - Ninguno
 *
 * ESTADO INICIAL:
 * - El Coder y Watcher están inicializados, y el hilo invocador puede acceder a sus estructuras
 *
 * PRECONDICIONES:
 * - el Coder debe de estar instanciado
 * - el mensaje apunta a una cadena terminada en nulo
 * - es_burnout pertenece al conjunto {0, 1}
 *
 * INVARIANTES:
 * - El acceso al estado compartido protegido por el mutex está sincronizado
 * - La simulación no vuelve a activarse mediante esta función una vez terminada
 *
 * OPERACIONES:
 * 1. Excluir la acción
 * 2. Comprobar la situación de la simulación
 * 3. Calcular la franja temporal
 * 4. Mostrar el mensaje junto a la franja temporal
 * 5. Actualizar el estado de la simulación 
 * 6. Devolver el mutex
 * 
 * ESTADO MODIFICADO:
 * - El estado de la salida del programa: se escribe un mensaje por stdout
 * - table->simulación_terminada: puede pasar de 0 a 1 si es_burnout vale 1 y la simulación todavía está activa
 *
 * POSTCONDITIONS:
 * - Si la simulación estaba activa, el mensaje se imprime
 * - Si es_burnout == 1 y la simulación estaba activa, simulación_terminada queda establecida a 1
 *
 * ERROR CASES:
 * - 
 *
 * EDGE CASES:
 * - 
 *
 * SYNCHRONIZATION:
 * - Mutex ownership:
 * - Shared resources:
 * - Condition variables:
 *
 * TESTS:
 * - Normal case:
 * - Boundary case:
 * - Error case:
 */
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

/*
 * FUNCIÓN: print_taken_dongle, print_compiling, print_debugging, print_burned_out, print_refactoring
 * PROPÓSITO: Ajustar el mensaje para cada acción del coder, delegando su impresión en print_log
 *
 * INPUT:
 * - coder: Coder que realiza la acción
 *
 * OUTPUT:
 * - stdout con e
 *
 * ESTADO INICIAL:
 * - Coder y Watcher instanciados
 *
 * PRECONDICIONES:
 * - el Coder debe de estar instanciado
 * - el mensaje apunta a una cadena terminada en nulo
 * - es_burnout pertenece al conjunto {0, 1}
 * 
 * INVARIANTES:
 * - No modifican directamente el estado del Coder ni de los dongles
 * - La sincronización del registro queda delegada en print_log
 *
 * OPERACIONES:
 * -
 * 
 * ESTADO MODIFICADO:
 * - stdout: puede imprimirse un mensaje
 * - table->simulación_terminada: puede pasar de 0 a 1 en el caso de print_burned_out
 *
 * POSTCONDICIONES:
 * - Si la simulación estaba activa, el mensaje se imprime
 * - Si es_burnout == 1 y la simulación estaba activa, simulación_terminada queda establecida a 1
 *
 */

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

/*
 * FUNCIÓN: coger_dongle
 * PROPÓSITO: 
 *
 * INPUT:
 * - 
 *
 * OUTPUT:
 * - 
 *
 * ESTADO INICIAL:
 * - 
 *
 * PRECONDICIONES:
 * - 
 *
 * INVARIANTES:
 * - 
 *
 * OPERACIONES:
 * 1. 
 *
 * ESTADO MODIFICADO:
 * - 
 *
 * POSTCONDICIONES:
 * - 
 */
void coger_dongle(Coder *coder) {
    Watcher *watch = coder->watch;
    Dongle *dongleLeft = coder->dongleLeft;
    Dongle *dongleRight = coder->dongleRight;

    pthread_mutex_lock(&watch->mutex);

    // insertar en heap (watcher, coder)

    // ! while (!coder->granted)
    while((!dongleLeft->disponible || !dongleRight->disponible) && !coder->table->simulacion_terminada) {
        pthread_cond_wait(&watch->cond[coder->idCoder], &watch->mutex);
        // pthread_cond_wait(&watch->cond, &watch->mutex);
    }

    if (!coder->table->simulacion_terminada) {
        dongleLeft->disponible = 0;
        dongleRight->disponible = 0;

        int64_t timestamp = get_time_ms() - coder->table->start_time;
        printf("%" PRId64 " %d has taken a dongle\n", timestamp, coder->idCoder);
        printf("%" PRId64 " %d has taken a dongle\n", timestamp, coder->idCoder);
    }

    pthread_mutex_unlock(&watch->mutex);
}


// lock -> cambiar estado -> signal -> broadcast -> unlock
/*
 * FUNCIÓN: soltar_dongle
 * PROPÓSITO: Devolver los dos dongles para que los demás coders puedan acceder a ellos
 *
 * INPUT:
 * - coder: Coder que realiza el evento
 *
 * OUTPUT:
 * - ninguno
 *
 * ESTADO INICIAL:
 * - Coder y Watcher instanciados
 *
 * PRECONDICIONES:
 * - Watcher y Coder deben de estar instanciados
 * - Los dongles->disponible deben de estar instanciados en 0 (no deben de estar disponibles para los demás coders)
 * - Coder debe disponer de dos dongles (a ambos lados)
 * 
 * 
 * 1. INVARIANTES:
 * - Los demás coders son despertados por una llamada general
 * - El estado de los dongles pasa a ser disponible
 *
 * OPERACIONES:
 * -
 * 
 * ESTADO MODIFICADO:
 * - 
 *
 * POSTCONDICIONES:
 * - dongles->disponible pasa a tener valor 1
 * - Todos los hilos son despertados 
 * 
 */
void soltar_dongle(Coder *coder) {
    Watcher *watch = coder->watch;
    Dongle *dongleLeft = coder->dongleLeft;
    Dongle *dongleRight = coder->dongleRight;

    pthread_mutex_lock(&watch->mutex);

    dongleLeft->disponible = 1;
    dongleRight->disponible = 1;
    // coder->granted = 0;

    // Coder *next_coder = examinar_primer_coder(watch); // no es un pop
    for (int i = 0; i < watch->total_threads; i++) { // Thundering Herd
        pthread_cond_signal(&watch->cond[i]);
    }

    //pthread_cond_broadcast(&watch->cond);
    
    
    /*
    if ((!next_coder->dongleLeft->disponible && !next_coder->dongleRight->disponible) 
            && !coder->table->simulacion_terminada) {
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
    // pthread_cond_init(&s->cond, NULL);
    for(int i = 0; i < total_hilos; i++) {
        pthread_cond_init(&s->cond[i], NULL); 
    }
}




void sleep_watcher(Watcher *s) {
    pthread_mutex_destroy(&s->mutex);
    // pthread_cond_destroy(&s->cond);
    for(int i = 0; i < s->total_threads; i++) {
        pthread_cond_destroy(&s->cond[i]);
    }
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