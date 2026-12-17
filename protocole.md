# Protocole du Gomoku P2P

## 1. Vue d'ensemble

La partie se joue entre deux pairs symétriques. Chaque pair exécute le même programme et joue les deux rôles : il reçoit les coups de l'adversaire (rôle serveur) et lui envoie les siens (rôle client). Il n'existe aucun serveur central.

Chaque pair est lancé avec les mêmes paramètres :

```
./peer_tcp <port_local> <ip_pair> <port_pair> <joueur>
./peer_udp <port_local> <ip_pair> <port_pair> <joueur>
```

`<joueur>` vaut 1 (pions X) ou 2 (pions O). Le joueur 1 commence.

Chaque pair conserve son propre état local :

- le plateau 15 × 15 (0 = vide, 1 = X, 2 = O) ;
- le nombre de coups déjà joués (`moves`) ;
- le joueur dont c'est le tour (`player`).

Aucun pair ne fait confiance à l'autre : chaque coup reçu est vérifié avant d'être appliqué au plateau local.

## 2. Format des messages

Les messages sont du texte ASCII. Les champs sont séparés par un espace, et un message fait au plus 127 octets.

| Message | Sens | Signification |
|---|---|---|
| `MOVE <tour> <joueur> <x> <y>` | joueur actif → adversaire | Annonce d'un coup |
| `ACK` (TCP) / `ACK <tour>` (UDP) | adversaire → joueur actif | Coup reçu, vérifié et appliqué |
| `ERROR` (TCP) / `ERROR <tour>` (UDP) | adversaire → joueur actif | Coup refusé |

Les champs de `MOVE` :

- `<tour>` : numéro du coup dans la partie (1, 2, 3… jusqu'à 225) ;
- `<joueur>` : 1 ou 2, le joueur qui joue ce coup ;
- `<x>` `<y>` : la ligne et la colonne de la case, de 0 à 14.

Exemple : `MOVE 3 1 7 8` signifie « troisième coup de la partie, joué par le joueur 1, case ligne 7, colonne 8 ».

Délimitation des messages :

- **TCP** est un flux d'octets sans frontières de messages. Chaque message se termine donc par `\n`, et le récepteur lit jusqu'à ce caractère.
- **UDP** conserve les frontières : un datagramme contient exactement un message, sans `\n`. Un datagramme de plus de 127 octets est rejeté (détection avec `MSG_TRUNC`).

Pourquoi `ACK` et `ERROR` contiennent le numéro de tour en UDP mais pas en TCP :

- **TCP** : chaque coup utilise sa propre connexion, ouverte pour ce coup et fermée juste après la réponse. Une réponse reçue sur cette connexion ne peut donc concerner que le coup qui vient d'y être envoyé. De plus, TCP livre les octets dans l'ordre et sans doublon : une ancienne réponse ne peut pas arriver sur une nouvelle connexion. Le numéro de tour serait redondant.
- **UDP** : un seul socket sert pendant toute la partie, et tous les messages y passent. Un datagramme peut être perdu, dupliqué (retransmission) ou arriver en retard et dans le désordre. Sans numéro, l'émetteur ne pourrait pas distinguer la réponse au coup en attente d'une réponse à un coup précédent. Par exemple, un ancien `ACK` arrivé en retard pourrait confirmer à tort un coup qui a été perdu, et un ancien `ERROR` pourrait interrompre une partie normale. Avec le numéro, l'émetteur n'accepte que `ACK <tour>` ou `ERROR <tour>` correspondant à son coup en attente, et ignore les autres.

## 3. Vérifications à la réception d'un `MOVE`

Un coup n'est appliqué que si toutes les conditions suivantes sont respectées :

1. **Origine** : en TCP, l'adresse IP de la connexion acceptée est celle de l'adversaire ; en UDP, l'adresse IP et le port source sont ceux de l'adversaire. Sinon le message est ignoré (TCP : connexion fermée).
2. **Format exact** : exactement quatre entiers après `MOVE`, sans caractère supplémentaire.
3. **Ordre** : `<tour>` = `moves + 1` (le coup attendu, ni ancien ni futur).
4. **Tour de jeu** : `<joueur>` est bien le joueur dont c'est le tour, et ce n'est pas le pair local.
5. **Case** : `<x>` et `<y>` sont entre 0 et 14, et la case est vide sur le plateau local.

Si toutes les conditions sont respectées, le pair applique le coup, répond `ACK`, puis vérifie la victoire ou le match nul. Sinon, il répond `ERROR` et n'applique rien.

## 4. Déroulement d'un tour en TCP

En TCP, chaque coup utilise une nouvelle connexion, fermée après la réponse.

Exemple : le joueur 1 (A) joue le 3ᵉ coup de la partie, sur la case (7, 8).

| Instant | Joueur actif (A) | Adversaire (B) |
|---|---|---|
| t1 | Saisit `7 8` et vérifie que la case est valide et vide | Attend une connexion (`accept()`) |
| t2 | Se connecte à B (`connect()`, poignée de main TCP) | Accepte la connexion et vérifie que l'IP est celle de A |
| t3 | Envoie `MOVE 3 1 7 8\n` | Attend le message |
| t4 | Attend la réponse | Reçoit le message et effectue les cinq vérifications |
| t5 | Attend la réponse | Envoie `ACK\n` et ferme la connexion (`close()`) |
| t6 | Reçoit `ACK` et ferme la connexion (`close()`) | Applique le coup sur son plateau |
| t7 | Applique le coup sur son plateau | Vérifie victoire / match nul |
| t8 | Vérifie victoire / match nul | Devient le joueur actif |
| t9 | Devient l'adversaire et attend une connexion | Saisit son coup (le tour suivant commence) |

Cas d'erreur :

- **Connexion impossible** (adversaire pas encore lancé) : A affiche un message et peut ressaisir son coup. Rien n'a été envoyé, donc les plateaux restent identiques.
- **`ERROR`, ou pas de réponse après l'envoi** : A ne peut pas savoir avec certitude si B a appliqué le coup. Continuer pourrait faire diverger les plateaux, donc la partie est interrompue avec un message clair.
- **Message invalide reçu par B** : B répond `ERROR`, ferme la connexion et attend à nouveau. Son plateau n'est pas modifié.

## 5. Déroulement d'un tour en UDP

UDP ne garantit ni la livraison ni l'ordre : la fiabilité est assurée par le protocole applicatif. Un seul socket sert à envoyer et à recevoir pendant toute la partie.

Même exemple : le joueur 1 (A) joue le 3ᵉ coup, sur la case (7, 8).

| Instant | Joueur actif (A) | Adversaire (B) |
|---|---|---|
| t1 | Saisit `7 8` et vérifie que la case est valide et vide | Surveille le socket (`poll()`) |
| t2 | Envoie `MOVE 3 1 7 8` | Surveille le socket |
| t3 | Applique le coup sur son plateau, vérifie victoire / match nul, passe en attente d'`ACK` (coup en attente : tour 3) | Reçoit le datagramme, vérifie l'adresse et le port source, puis effectue les vérifications |
| t4 | Attend l'`ACK` (retransmission si rien après 2 s) | Applique le coup, envoie `ACK 3`, vérifie victoire / match nul |
| t5 | Reçoit `ACK 3`, qui correspond au tour en attente : coup confirmé | Devient le joueur actif |
| t6 | Devient l'adversaire et surveille le socket | Saisit son coup (le tour suivant commence) |

Exemple avec perte de l'`ACK` :

| Instant | Joueur actif (A) | Adversaire (B) |
|---|---|---|
| t1 | Envoie `MOVE 3 1 7 8` et applique le coup | Surveille le socket |
| t2 | Attend l'`ACK` | Reçoit, vérifie, applique le coup et envoie `ACK 3`, qui se perd |
| t3 | Aucun `ACK` après 2 s : renvoie `MOVE 3 1 7 8` | Devient le joueur actif |
| t4 | Attend l'`ACK` | Reconnaît un doublon du dernier coup reçu : ne l'applique pas une deuxième fois et renvoie `ACK 3` |
| t5 | Reçoit `ACK 3` : coup confirmé | Continue son tour normalement |

Règles de fiabilité :

- **Retransmission** : sans `ACK <tour>` après 2 s, A renvoie le même `MOVE`. Après 5 retransmissions sans réponse, la partie est interrompue.
- **Doublon** : si B reçoit à nouveau le dernier coup qu'il a appliqué (son `ACK` s'est perdu), il ne l'applique pas une deuxième fois et renvoie simplement `ACK <tour>`.
- **ACK implicite** : si A reçoit le coup suivant de B, cela prouve que B a reçu le coup de A, même si l'`ACK` s'est perdu.
- **Message ancien** : un `MOVE` dont le tour est déjà passé (arrivé en retard ou dans le désordre) est ignoré, sans réponse.
- **`ACK` ou `ERROR` d'un autre tour** : ignoré, pour qu'une vieille réponse ne soit pas prise pour la réponse au coup en cours.
- **`ERROR <tour>` du coup en attente** : B a reçu le coup et l'a refusé, donc les deux plateaux ne sont plus identiques. A affiche « Divergence détectée » et interrompt la partie.
- **Attente finale** : après le dernier coup, chaque pair reste encore 15 s à l'écoute, pour renvoyer un `ACK` si l'adversaire retransmet le dernier coup.

## 6. Fin de partie

Chaque pair détecte lui-même la fin de la partie sur son plateau local, avec les mêmes règles :

- **Victoire** : 5 pions alignés ou plus (horizontale, verticale ou diagonale) ;
- **Match nul** : les 225 cases sont occupées ;
- **Interruption** : erreur de communication, absence de confirmation ou divergence détectée.

Aucun message « fin de partie » n'est échangé. Comme les deux plateaux sont identiques, les deux pairs arrivent à la même conclusion.

## 7. Maintien de la cohérence des états locaux

### Principe

Il n'existe pas de copie « officielle » du plateau : chaque pair possède la sienne. Pour que les deux copies restent identiques, les deux pairs doivent appliquer **les mêmes coups, dans le même ordre, une seule fois chacun**. Un pair ne modifie son plateau qu'à deux occasions : lorsqu'il joue lui-même un coup valide, ou lorsqu'il reçoit un coup qui a passé toutes les vérifications.

La cohérence repose sur deux niveaux :

1. **Prévenir** les mises à jour incorrectes ou dans le désordre ;
2. **Détecter** une divergence si elle se produit malgré tout, et réagir.

### Mécanismes de prévention

| Garantie | Mécanisme |
|---|---|
| Uniquement des coups légitimes | Les cinq vérifications (origine, format, tour, joueur, case). Un coup refusé ne modifie pas le plateau. |
| Même ordre | Numéro de tour : seul le coup `moves + 1` est accepté. Un coup futur est refusé, un coup ancien est ignoré. |
| Une seule application | Détection des doublons (UDP) : un coup retransmis déjà appliqué provoque seulement un nouvel `ACK`. |
| Aucun coup perdu | TCP garantit la livraison et l'`ACK` confirme l'application. En UDP : `ACK <tour>` et retransmission toutes les 2 s. |
| Un seul écrivain à la fois | Alternance des tours : seul le joueur actif envoie un coup, et le clavier n'est lu que pendant son tour. |
| Même conclusion | Les deux pairs appliquent les mêmes règles de fin de partie (`checkWin`, 225 cases) sur des plateaux identiques. Aucun message de fin n'est nécessaire. |

### Limite : la fenêtre d'incertitude

Le joueur actif applique son coup sur son plateau **avant** de recevoir l'`ACK`. Entre l'envoi et la confirmation, les deux copies peuvent donc être temporairement différentes. Si la confirmation n'arrive jamais, l'émetteur ne peut pas savoir si l'adversaire a appliqué le coup.

### Détection d'une divergence et réaction

La règle choisie est : **en cas de doute, la partie est interrompue**, plutôt que de continuer avec des plateaux peut-être différents.

- **`ERROR <tour>` en réponse au coup en attente (UDP)** : l'adversaire a reçu le coup et l'a refusé. C'est la preuve que les plateaux divergent : le pair affiche « Divergence détectée » et arrête la partie.
- **`ERROR` ou absence de réponse (TCP), aucune confirmation après 5 retransmissions (UDP)** : la cohérence n'est plus garantie, la partie est interrompue avec un message clair.
- **Hachage du plateau (extension prévue)** : `ERROR` ne révèle une divergence que si un coup tombe sur une case différente entre les deux copies. En ajoutant à l'`ACK` un hachage du plateau complet, l'émetteur peut le comparer au sien à chaque tour et détecter immédiatement n'importe quelle différence.

## 8. Extensions prévues (mis a jour ce document aprés)

- **Hachage du plateau** : ajouter dans l'`ACK` un hachage du plateau après le coup (par exemple `ACK <tour> <hash>`). L'émetteur le compare à son propre hachage pour détecter une divergence.
- **Plusieurs pairs / spectateurs** : diffuser chaque `MOVE` confirmé aux spectateurs, qui reçoivent les coups mais n'en envoient pas.
