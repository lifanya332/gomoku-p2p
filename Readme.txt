GOMOKU P2P - Projet Reseaux 2026-2027
Amelie et Maria Clara


1. PRESENTATION

Jeu de Gomoku en reseau pair a pair, sans serveur central. Deux joueurs
posent chacun leur tour un pion sur un plateau de 15 x 15. Le premier qui
aligne 5 pions ou plus (ligne, colonne ou diagonale) gagne. Des spectateurs
peuvent suivre la partie.

Fichiers :
  peer_tcp.c   pair, version TCP
  peer_udp.c   pair, version UDP
  game.c       version locale, sans reseau (deux joueurs, un seul terminal)
  Makefile     compilation automatique


2. COMPILATION

Il faut Linux, gcc et make. Dans le dossier du projet :

  make          compile les trois programmes
  make clean    supprime les executables


3. LANCER UNE PARTIE A DEUX JOUEURS

Syntaxe :

  ./peer_tcp <port_local> <ip_adversaire> <port_adversaire> <joueur>

  port_local:         port sur lequel ce pair ecoute
  ip_adversaire:      adresse IP de l'autre joueur
  port_adversaire:    port local de l'autre joueur
  joueur:             1 (pions X, commence) ou 2 (pions O)

Exemple sur une seule machine, avec un terminal par joueur :

  Terminal 1 :  ./peer_tcp 5000 127.0.0.1 5001 1
  Terminal 2 :  ./peer_tcp 5001 127.0.0.1 5000 2

Pour la version UDP, remplacer './peer_tcp' par './peer_udp'. Les parametres
sont les memes. Les deux joueurs doivent utiliser la meme version.

Sur deux machines, remplacer 127.0.0.1 par l'adresse IP de l'autre machine
(commande "hostname -I" pour la connaitre). Les ports choisis doivent etre
autorises par le pare-feu.

IMPORTANT: Lancer les deux joueurs avant de jouer le premier coup.


4. AJOUTER DES SPECTATEURS

Le spectateur utilise le numero de joueur 0 et indique l'adresse des deux
joueurs, le joueur 1 en premier :

  ./peer_tcp <port_local> <ip_joueur1> <port_joueur1> 0 <ip_joueur2> <port_joueur2>

Chaque joueur ajoute l'adresse et le port du spectateur a la fin de sa
commande.

Exemple sur une seule machine :

  Terminal 1 (spectateur) :  ./peer_tcp 5002 127.0.0.1 5000 0 127.0.0.1 5001
  Terminal 2 (joueur 1)   :  ./peer_tcp 5000 127.0.0.1 5001 1 127.0.0.1 5002
  Terminal 3 (joueur 2)   :  ./peer_tcp 5001 127.0.0.1 5000 2 127.0.0.1 5002

Pour plusieurs spectateurs, ajouter d'autres couples "ip port" a la fin des
commandes des deux joueurs (16 spectateurs au maximum en UDP).

Lancer les spectateurs avant le premier coup : un spectateur qui ne repond
pas est ignore et la partie continue sans lui.

En UDP, les commandes sont identiques avec ./peer_udp :

  Spectateur 1 :  ./peer_udp 5002 127.0.0.1 5000 0 127.0.0.1 5001
  Spectateur 2 :  ./peer_udp 5003 127.0.0.1 5000 0 127.0.0.1 5001
  Joueur 1     :  ./peer_udp 5000 127.0.0.1 5001 1 127.0.0.1 5002 127.0.0.1 5003
  Joueur 2     :  ./peer_udp 5001 127.0.0.1 5000 2 127.0.0.1 5002 127.0.0.1 5003

Les joueurs et les spectateurs doivent tous utiliser la meme version (TCP ou
UDP).

Si un spectateur ne repond pas en UDP, le coup est renvoye 5 fois avant que le
spectateur soit ignore : la partie peut donc sembler bloquee pendant environ
12 secondes. C'est normal, elle continue ensuite.

5. JOUER

Quand c'est votre tour, le programme affiche :

  Votre tour, entrez x y :

Entrer alors la ligne (x) et la colonne (y), de 0 a 14, separees par un
espace, puis appuyer sur Entree. Exemple :

  Votre tour, entrez x y : 7 8

place un pion a la ligne 7, colonne 8. (En UDP, la saisie se fait sur la ligne
suivante.)

Si la case est occupee ou hors du plateau, le programme affiche
"Coup invalide !" et le coup peut etre saisi a nouveau.

Pendant le tour de l'adversaire, le programme affiche :

  En attente de l'autre joueur...

Il faut alors attendre son coup. Un spectateur n'a rien a saisir : les coups
s'affichent automatiquement.


6. FIN DE LA PARTIE

Le programme s'arrete apres une victoire ou un match nul. En UDP, il reste
ouvert environ 15 secondes de plus, au cas ou la derniere confirmation serait
perdue.

La partie est aussi interrompue si l'adversaire ne repond plus ou si les
plateaux des deux joueurs sont differents (divergence).

Pour quitter avant la fin : Ctrl+C.


7. PROBLEMES FREQUENTS

"Connexion impossible. Reessayez." (TCP)
  L'adversaire n'est pas encore lance, ou l'adresse ou le port est faux.
  Verifier la commande, puis entrer le coup a nouveau.

"bind: Address already in use"
  Le port local est deja utilise. Fermer l'autre programme ou choisir un
  autre port, et le modifier aussi dans les commandes des autres pairs.

"L'adversaire ne repond plus. Partie interrompue."
  L'autre joueur a quitte la partie ou le reseau est coupe. Relancer les
  deux joueurs pour commencer une nouvelle partie.