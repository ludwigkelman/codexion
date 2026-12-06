#include <stdio.h>
#include <assert.h>
#include <stdint.h>
#include <sys/time.h>
#include <unistd.h>


# define MAX_HILOS 10

typedef struct Coder {
    int64_t timestamp;
} Coder;

typedef struct {
    int id_hilo;
    Coder *coder;       // Menor número = mayor prioridad
} NodoHilo;

void intercambiar(NodoHilo **a, NodoHilo **b) {
    assert(a != NULL);
    assert(b != NULL);
    NodoHilo *temp = *a;
    *a = *b;
    *b = temp;
}

void heap_insertar(NodoHilo *heap[], NodoHilo *nodo, int *tamano_heap) {
    assert(nodo != NULL);
    assert(heap != NULL);
    
    int i = *tamano_heap;
    heap[i] = nodo;
    *tamano_heap = *tamano_heap + 1;

    // Heapify Up: subir mientras tenga mayor prioridad (menor número) que su padre
    while (i > 0) {
        int padre = (i - 1) / 2;
        if (heap[i]->coder->timestamp < heap[padre]->coder->timestamp) {
            intercambiar(&heap[i], &heap[padre]);
            i = padre;
        } else {
            break;
        }
    }
}

NodoHilo* heap_extraer_min(NodoHilo *heap[], int *tamano_heap) {
    if (*tamano_heap == 0) return 0;

    NodoHilo *min = heap[0];
    *tamano_heap = *tamano_heap - 1;
    heap[0] = heap[*tamano_heap];

    // Heapify Down: bajar para restaurar el orden del Min-Heap
    int i = 0;
    while (1) {
        int izq = 2 * i + 1;
        int der = 2 * i + 2;
        int menor = i;

        if (izq < *tamano_heap && heap[izq]->coder->timestamp < heap[menor]->coder->timestamp) {
            menor = izq;
        }
        if (der < *tamano_heap && heap[der]->coder->timestamp < heap[menor]->coder->timestamp) {
            menor = der;
        }

        if (menor != i) {
            intercambiar(&heap[i], &heap[menor]);
            i = menor;
        } else {
            break;
        }

    }
    return min;
}

int64_t get_time_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (tv.tv_sec * 1000LL) + (tv.tv_usec / 1000);
}

int main()
{
    NodoHilo *heap[MAX_HILOS];
    NodoHilo nodos[MAX_HILOS];
    Coder coders[MAX_HILOS];

    int arr[] = {1, 5, 2, 7, 12, 965, 3, 6, 12, 73};
    int tamano_heap = 0;



    for (int i = 0; i < MAX_HILOS; i++) {
            nodos[i].id_hilo = i;

            int64_t startime = get_time_ms();
            usleep(500);
            nodos[i].coder = &coders[i];
            nodos[i].coder->timestamp = startime;
        
        heap_insertar(heap, &nodos[i], &tamano_heap);
    }
    
    for(int i = 0; i < MAX_HILOS; i++) {
        NodoHilo *nodo = heap_extraer_min(heap, &tamano_heap);
        printf("ID: %i \nPrioridad: %li\n", nodo->id_hilo, nodo->coder->timestamp);
    }
    
}