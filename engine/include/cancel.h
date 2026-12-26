#ifndef CANCEL_H
#define CANCEL_H

/*
 * cancel.h : un drapeau "on arrete tout" partage entre plusieurs threads.
 *
 * - Le thread principal (celui qui lit stdin) LEVE le drapeau quand
 *   l'interface envoie la commande "cancel".
 * - Le thread qui travaille REGARDE le drapeau regulierement (entre deux
 *   fichiers) et s'arrete proprement s'il est leve.
 *
 * Pourquoi pas un simple int ? Si deux threads lisent et ecrivent la meme
 * variable sans protection, c'est une "data race" : en C le comportement
 * est indefini (le compilateur peut par exemple garder l'ancienne valeur
 * en registre et ne jamais voir le changement). Les fonctions ci-dessous
 * passent donc par des operations atomiques.
 *
 * On peut initialiser le drapeau directement :  CancelFlag flag = { 0 };
 * (c'est ce que fait tests/test_thread_manager.c avec { 1 }).
 */
typedef struct {
    volatile long requested; /* 0 = on continue, 1 = annulation demandee */
} CancelFlag;

/* Remet le drapeau a 0 (avant de lancer un nouveau travail). */
void cancel_flag_reset(CancelFlag *flag);

/* Leve le drapeau : demande l'arret du travail en cours. */
void cancel_flag_request(CancelFlag *flag);

/* Rend 1 si l'annulation a ete demandee, 0 sinon.
 * Un pointeur NULL veut dire "ce travail ne peut pas etre annule" : rend 0. */
int cancel_flag_is_set(const CancelFlag *flag);

#endif
