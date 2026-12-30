#ifndef MEMOIRE_H
#define MEMOIRE_H

#include "valeur.h"

/* Ramasse-miettes a marquage et balayage. Il ne passe qu'entre deux
   instructions (memoire_point_sur) : un natif peut donc allouer librement
   sans que ses valeurs intermediaires disparaissent. En contrepartie, toute
   valeur gardee dans une variable C pendant qu'on execute du code du
   script doit etre deposee sur la pile des racines. */

void *memoire_allouer(size_t taille);
void *memoire_reallouer(void *p, size_t taille);
char *memoire_dupliquer(const char *s);

/* Petits blocs, ranges par taille et reutilises sans repasser par malloc. La
   taille est a redonner en rendant le bloc. */
void *memoire_bloc(size_t taille);
void memoire_rendre(void *p, size_t taille);
void *memoire_agrandir(void *p, size_t avant, size_t apres);

void *memoire_objet(TypeObjet type, size_t taille);
/* Declare la croissance (ou la reduction) des tableaux internes d'un objet. */
void memoire_compter(long long octets);
/* Confie au ramasse-miettes un environnement capture par une fermeture. */
void memoire_suivre_environnement(Environnement *env);

extern Valeur *g_racines;
extern int g_nb_racines;
#define RACINES_MAX (1 << 20)
void memoire_pile_racines_pleine(void);
static inline void racine_pousser(Valeur v) {
    if (g_nb_racines >= RACINES_MAX) memoire_pile_racines_pleine();
    g_racines[g_nb_racines++] = v;
}
/* Racine conservee jusqu'a la fin du programme (gestionnaires de clic). */
void memoire_racine_permanente(Valeur v);

extern size_t g_memoire_utilisee, g_memoire_seuil;
/* Au-dela, une erreur est levee (0 : pas de limite). */
#define MEMOIRE_PROTEGEE ((size_t)512 << 20)
extern size_t g_memoire_max;
/* Les tampons de travail ne sont pas comptes par le ramasse-miettes : leur
   taille est bornee ici, avant de les reserver. */
size_t memoire_tampon_max(void);
void memoire_exiger_tampon(size_t octets, int ligne);
void memoire_ramasser(void);
static inline void memoire_point_sur(void) {
    if (g_memoire_utilisee > g_memoire_seuil) memoire_ramasser();
}

void memoire_initialiser(void);

/* Utilises par environnement.c pour enumerer ses racines. */
void memoire_marquer(Valeur v);
void memoire_marquer_environnement(Environnement *env);

#endif
