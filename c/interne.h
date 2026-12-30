#ifndef INTERNE_H
#define INTERNE_H

/* Partage entre interpreteur.c et machine.c, a ne pas utiliser ailleurs. */

#include "environnement.h"
#include "noeuds.h"
#include "valeur.h"

typedef enum { STATUT_NORMAL, STATUT_ARRETE, STATUT_CONTINUE, STATUT_RETOURNE, STATUT_SAUT } Statut;
typedef struct { Statut statut; Valeur valeur; } Resultat;

Valeur appliquer(Operateur op, Valeur g, Valeur d, int ligne);
Valeur oppose(Valeur v, int ligne);
Valeur lire_index(Valeur conteneur, Valeur index, int ligne);
void ecrire_index(Valeur conteneur, Valeur index, Valeur valeur, int ligne);
void exiger_cle(Valeur cle, int ligne);
Valeur membre_de(Valeur cible, Noeud *n);
void ecrire_membre(Valeur cible, Valeur v, Noeud *n);
void afficher_valeur(Valeur v);
_Noreturn void nom_inconnu(const char *quoi, const char *nom, Environnement *env, int ligne);
/* Appel d'une fonction trouvee par son nom : g_racines[base] est reserve, les
   arguments suivent. env sert aux suggestions en cas de nom inconnu. */
int appel_cherche_nom(Noeud *n);
int appel_inconnu(Noeud *n);
typedef enum {
    COEUR_LONGUEUR, COEUR_ENTIER, COEUR_NOMBRE, COEUR_TEXTE, COEUR_AJOUTE, COEUR_RETIRE, COEUR_CONTIENT,
    COEUR_CLES, COEUR_VALEURS, COEUR_OBTENIR,
} NatifCoeur;
int appel_coeur(Noeud *n);
Noeud *fonction_enveloppe(Noeud *f);
Valeur appeler_enveloppe(FonctionVal *f, Noeud *natif, int base, int ligne);
Valeur appeler_nom(Noeud *n, Valeur *cible, int base, Environnement *env);
/* g_racines[base] : cible ; appel_membre_preparer remplit base + 1 et base + 2,
   les arguments commencent a base + 3. */
void appel_membre_preparer(Noeud *n, int base);
Valeur appeler_membre_pret(Noeud *n, int base);
Valeur cles_de(Valeur dico, int ligne);

/* --- machine.c --- */
typedef struct Code Code;

/* Code du bloc, compile a la premiere demande ; NULL si le bloc utilise une
   construction que seul interpreteur.c sait executer. */
Code *machine_code_fonction(Noeud *fonction);
Code *machine_code_boucle(Noeud *boucle);

/* Execute avec les registres a partir de g_racines[base] ; les nb_args
   premiers sont deja remplis. */
/* Appels en cours dans la machine. */
extern int g_nb_cadres;
/* Suite d'un bloc deja commence, registres en place. */
Resultat machine_reprendre(Code *code, Environnement *env, int base, int debut);
int essayer(Code *code, Environnement *env, int base, int debut, Resultat *r, Valeur *message);
Resultat machine_executer(Code *code, Environnement *env, int base, int nb_args, int ligne);

#endif
