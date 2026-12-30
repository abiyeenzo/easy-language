#ifndef NATIFS_JSON_H
#define NATIFS_JSON_H

#include "valeur.h"

int natifs_json_est(const char *nom);
Valeur natifs_json_appeler(const char *nom, Valeur *args, int nb_args, int ligne);

#endif
