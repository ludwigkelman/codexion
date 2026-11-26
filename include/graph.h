#ifndef GRAPH_H
#define GRAPH_H

#include <pthread.h>

typedef struct s_usb {
    int id;
    pthread_mutex_t mutex;
} t_usb;

typedef struct s_coder {
    int id;
    pthread_t thread;
    t_usb *left_usb;
    t_usb *right_usb;
} t_coder;

typedef struct s_graph {
    int n;
    t_coder *list_coders;
    t_usb *list_usbs;
} t_graph;

t_graph *create_graph(int n);
void print_graph(t_graph *graph);

#endif