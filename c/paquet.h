#ifndef PAQUET_H
#define PAQUET_H

#include <stddef.h>

/* Programme autonome : une copie de l'interpreteur suivie des scripts. */

#define PAQUET_SYSTEME "bibliotheque:"

/* Vrai si l'executable en cours contient un programme. */
int paquet_charger(void);
int paquet_actif(void);
int paquet_protege(void);
const char *paquet_nom(void);

/* Copie du script range sous ce nom, ou NULL. */
char *paquet_lire(const char *cle);

/* Cree l'executable 'sortie' a partir du script. Quitte en cas d'erreur. */
void paquet_construire(const char *script, const char *sortie, int protege);

#endif
