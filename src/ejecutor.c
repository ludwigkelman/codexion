#include <stdlib.h>
#include <stdio.h>

/* Antes reprimía mis conductas sexuales, las juzgaba y las escondía en favor de lo correcto
   Ahora su energía es motor de cambio. La incomodidad latente es una oportunidad de autocontrol y de fuerza

   Domina tus pensamientos. Haz las inspiraciones. Enfrentate a los miedos y sal herido
*/

typedef struct Object {
    int destiny;
    // static int idObj;
    char nameObj[50];

    struct Object *next;

    //mutex
} Object;

typedef struct Person {
    int idPerson;
    char namePerson[50];

    Object *leftObj;
    Object *rightObj;

    //thread
} Person;


typedef struct System {
    int numVertex;
    Person *listPerson;
    Object *listObjetos;
    /*El nombre del objeto cambia si hago uso de dos punteros **listaAdy*/
} System;

Object *createObj(const char name[50], int destiny) {
    Object *newObj = malloc(sizeof(Object));
    if(!newObj) {return NULL;}
    newObj->destiny = destiny;
    newObj->next = NULL;

    // name
    return newObj;
}


System *createSystem(int vertex) {
    if (vertex < 2) {return NULL;}

    System *system = malloc(sizeof(System));
    if (!system) {return NULL;}
    for (int i = 0; i < vertex; i++) {
        //init
    }

    for (int i = 0; i < vertex; i++) {
        /*
        si empieza con idx_ al escribir idx estoy creando un grupo semantico. Esto es importante por el autocompletado
        */
        int leftIdx = i; 
        int rightIdx = (i - 1 + vertex) % vertex;
        
        /* Mejor o peor*/
        Person *person = &system->listPerson[i];
        
        person->rightObj = &system->listObjetos[rightIdx];
        person->leftObj = &system->listObjetos[leftIdx]; 
    }
}



