#ifndef NATIFS_WEB_H
#define NATIFS_WEB_H

#include "valeur.h"

int natifs_web_est(const char *nom);
Valeur natifs_web_appeler(const char *nom, Valeur *args, int nb_args, int ligne);

#endif
