#ifndef NATIFS_SON_H
#define NATIFS_SON_H

#include "valeur.h"

int natifs_son_est(const char *nom);
Valeur natifs_son_appeler(const char *nom, Valeur *args, int nb_args, int ligne);
/* Laisse finir les sons deja lances, sauf ceux joues en boucle. */
void natifs_son_finir(void);

#endif
