#ifndef NATIFS_DESSIN_H
#define NATIFS_DESSIN_H

#include "valeur.h"

int natifs_dessin_est(const char *nom);
Valeur natifs_dessin_appeler(const char *nom, Valeur *args, int nb_args, int ligne);

#endif
