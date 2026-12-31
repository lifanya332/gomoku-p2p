# Protocole du Gomoku P2P

## 1. Vue d'ensemble

La partie se joue entre deux pairs symétriques. Chaque pair exécute le même programme et joue les deux rôles : il reçoit les coups de l'adversaire (rôle serveur) et lui envoie les siens (rôle client). Il n'existe aucun serveur central.

Chaque pair est lancé avec les mêmes paramètres :

```
./peer_tcp <port_local> <ip_pair> <port_pair> <joueur> [<ip_spectateur> <port_spectateur> ...]
./peer_udp <port_local> <ip_pair> <port_pair> <joueur> [<ip_spectateur> <port_spectateur> ...]
```

`<joueur>` vaut 1 (pions X) ou 2 (pions O). Le joueur 1 commence. Les deux joueurs reçoivent la même liste de spectateurs (au plus 16 en UDP).

Un spectateur est lancé avec `<joueur>` = 0 et les adresses des deux joueurs :

```
./peer_tcp <port_local> <ip_joueur1> <port_joueur1> 0 <ip_joueur2> <port_joueur2>
./peer_udp <port_local> <ip_joueur1> <port_joueur1> 0 <ip_joueur2> <port_joueur2>
```

Chaque pair conserve son propre état local :

- le plateau 15 × 15 (0 = vide, 1 = X, 2 = O) ;
- le nombre de coups déjà joués (`moves`) ;
- le joueur dont c'est le tour (`player`).

Aucun pair ne fait confiance à l'autre : chaque coup reçu est vérifié avant d'être appliqué au plateau local.

## 2. Format des messages

Les messages sont du texte ASCII. Les champs sont séparés par un espace, et un message fait au plus 127 octets.

| Message | Sens | Signification |
|---|---|---|
| `MOVE <tour> <joueur> <x> <y>` | joueur actif → spectateurs, puis adversaire | Annonce d'un coup |
| `ACK <hash>` (TCP) / `ACK <tour> <hash>` (UDP) | adversaire ou spectateur → joueur actif | Coup reçu, vérifié et appliqué ; `<hash>` est le hachage du plateau du récepteur après le coup |
| `ERROR` (TCP) / `ERROR <tour>` (UDP) | adversaire ou spectateur → joueur actif | Coup refusé |
| `DIVERGENCE <tour>` | joueur → adversaire (UDP) et spectateurs (TCP et UDP) | Le plateau de l'adversaire diffère ou il a refusé le coup : la partie est interrompue partout |
| `ABANDON <tour>` | joueur → adversaire (UDP) et spectateurs (TCP et UDP) | L'adversaire ne répond plus (problème réseau, pas une divergence) : la partie est interrompue |
| `EXCLU <tour>` | joueur → spectateur | Le spectateur ne suit plus la partie (absent, refus ou plateau différent) : il s'arrête, la partie continue |

En TCP, `DIVERGENCE`, `ABANDON` et `EXCLU` se terminent aussi par `\n` et sont envoyés sur une connexion dédiée, sans réponse attendue.

Les champs de `MOVE` :

- `<tour>` : numéro du coup dans la partie (1, 2, 3… jusqu'à 225) ;
- `<joueur>` : 1 ou 2, le joueur qui joue ce coup ;
- `<x>` `<y>` : la ligne et la colonne de la case, de 0 à 14.

Exemple : `MOVE 3 1 7 8` signifie « troisième coup de la partie, joué par le joueur 1, case ligne 7, colonne 8 ».

Le champ `<hash>` de l'`ACK` est un entier non signé de 32 bits, écrit en décimal. Il est calculé avec la fonction FNV-1a sur les 225 cases du plateau, parcourues ligne par ligne (valeur initiale 2166136261, multiplicateur 16777619). Exemple en UDP : `ACK 3 133617759`.

Délimitation des messages :

- **TCP** est un flux d'octets sans frontières de messages. Chaque message se termine donc par `\n`, et le récepteur lit jusqu'à ce caractère.
- **UDP** conserve les frontières : un datagramme contient exactement un message, sans `\n`. Un datagramme de plus de 127 octets est rejeté (détection avec `MSG_TRUNC`).

Pourquoi `ACK` et `ERROR` contiennent le numéro de tour en UDP mais pas en TCP :

- **TCP** : chaque coup utilise sa propre connexion, ouverte pour ce coup et fermée juste après la réponse. Une réponse reçue sur cette connexion ne peut donc concerner que le coup qui vient d'y être envoyé. De plus, TCP livre les octets dans l'ordre et sans doublon : une ancienne réponse ne peut pas arriver sur une nouvelle connexion. Le numéro de tour serait redondant.
- **UDP** : un seul socket sert pendant toute la partie, et tous les messages y passent. Un datagramme peut être perdu, dupliqué (retransmission) ou arriver en retard et dans le désordre. Sans numéro, l'émetteur ne pourrait pas distinguer la réponse au coup en attente d'une réponse à un coup précédent. Par exemple, un ancien `ACK` arrivé en retard pourrait confirmer à tort un coup qui a été perdu, et un ancien `ERROR` pourrait interrompre une partie normale. Avec le numéro, l'émetteur n'accepte que `ACK <tour>` ou `ERROR <tour>` correspondant à son coup en attente, et ignore les autres.

## 3. Vérifications à la réception des messages

### Vérifications à la réception d'un `MOVE`

Un coup n'est appliqué que si toutes les conditions suivantes sont respectées :

1. **Origine** : en TCP, l'adresse IP de la connexion acceptée est celle de l'adversaire ; en UDP, l'adresse IP et le port source sont ceux de l'adversaire. Pour un spectateur, l'origine est le joueur dont c'est le tour. Sinon le message est ignoré (TCP : connexion fermée).
2. **Format exact** : exactement quatre entiers après `MOVE`, sans caractère supplémentaire.
3. **Ordre** : `<tour>` = `moves + 1` (le coup attendu). En UDP, un coup ancien ou futur est ignoré sans réponse (voir section 5) ; en TCP, il est refusé.
4. **Tour de jeu** : `<joueur>` est bien le joueur dont c'est le tour, et ce n'est pas le pair local.
5. **Case** : `<x>` et `<y>` sont entre 0 et 14, et la case est vide sur le plateau local.

Si toutes les conditions sont respectées, le pair applique le coup, calcule le hachage de son plateau, répond `ACK` avec ce hachage, puis vérifie la victoire ou le match nul. Sinon, il répond `ERROR` et n'applique rien.

### Vérifications à la réception d'un `ACK`

Le joueur qui a envoyé le coup vérifie à son tour la réponse :

1. **Format exact** : `ACK <hash>` (TCP) ou `ACK <tour> <hash>` (UDP), sans caractère supplémentaire. En TCP, toute autre réponse (`ERROR` compris) interrompt la partie.
2. **Tour** (UDP) : `<tour>` est celui du coup en attente. Un `ACK` d'un autre tour est ignoré.
3. **Hachage** : `<hash>` est identique au hachage de son propre plateau, calculé avec son coup appliqué. Si c'est le cas, le coup est confirmé et les deux plateaux sont très probablement identiques (une collision de hachage reste possible, mais très improbable). Sinon, une divergence est détectée et la partie est interrompue (en UDP, l'adversaire est prévenu par `DIVERGENCE <tour>`). Si le hachage différent vient d'un spectateur, seul ce spectateur est exclu (section 6).

## 4. Déroulement d'un tour en TCP

En TCP, chaque coup utilise une nouvelle connexion, fermée après la réponse.

Exemple : le joueur 1 (A) joue le 3ᵉ coup de la partie, sur la case (7, 8).

| Instant | Joueur actif (A) | Adversaire (B) |
|---|---|---|
| t1 | Saisit `7 8` et vérifie que la case est valide et vide | Attend une connexion (`accept()`) |
| t2 | Se connecte à B (`connect()`, poignée de main TCP) | Accepte la connexion et vérifie que l'IP est celle de A |
| t3 | Place son coup sur son plateau, calcule le hachage attendu, puis envoie `MOVE 3 1 7 8\n` | Attend le message |
| t4 | Attend la réponse | Reçoit le message et effectue les cinq vérifications |
| t5 | Attend la réponse | Applique le coup, calcule le hachage de son plateau, envoie `ACK <hash>\n` et ferme la connexion (`close()`) |
| t6 | Reçoit `ACK <hash>` et ferme la connexion (`close()`) | Vérifie victoire / match nul |
| t7 | Compare `<hash>` au hachage attendu : identiques, le coup est confirmé | Devient le joueur actif |
| t8 | Vérifie victoire / match nul | Saisit son coup (le tour suivant commence) |
| t9 | Devient l'adversaire et attend une connexion | Se connecte à A pour envoyer son coup |

Cas d'erreur :

- **Connexion impossible au premier coup** (adversaire pas encore lancé) : A affiche un message et peut ressaisir son coup. Rien n'a été envoyé, donc les plateaux restent identiques.
- **Connexion impossible après le début de la partie** : l'adversaire a quitté le jeu (fin de partie ou divergence détectée de son côté). Le pair affiche « L'adversaire ne répond plus », envoie `ABANDON <tour>` aux spectateurs et interrompt la partie.
- **`ERROR`, ou pas de réponse après l'envoi** : A ne peut pas savoir avec certitude si B a appliqué le coup. Continuer pourrait faire diverger les plateaux, donc la partie est interrompue avec un message clair.
- **Hachage différent** : B a appliqué le coup, mais son plateau n'est pas identique à celui de A. A affiche « Divergence détectée », envoie `DIVERGENCE <tour>` aux spectateurs et interrompt la partie. B s'en aperçoit à son coup suivant, car la connexion vers A est alors impossible.
- **Message invalide reçu par B** : B répond `ERROR`, ferme la connexion et attend à nouveau. Son plateau n'est pas modifié.

## 5. Déroulement d'un tour en UDP

UDP ne garantit ni la livraison ni l'ordre : la fiabilité est assurée par le protocole applicatif. Un seul socket sert à envoyer et à recevoir pendant toute la partie.

Même exemple : le joueur 1 (A) joue le 3ᵉ coup, sur la case (7, 8).

| Instant | Joueur actif (A) | Adversaire (B) |
|---|---|---|
| t1 | Saisit `7 8` et vérifie que la case est valide et vide | Surveille le socket (`poll()`) |
| t2 | Envoie `MOVE 3 1 7 8` | Surveille le socket |
| t3 | Applique le coup sur son plateau, mémorise le hachage attendu, vérifie victoire / match nul, passe en attente d'`ACK` (coup en attente : tour 3) | Reçoit le datagramme, vérifie l'adresse et le port source, puis effectue les vérifications |
| t4 | Attend l'`ACK` (retransmission si rien après 2 s) | Applique le coup, calcule et mémorise le hachage de son plateau, envoie `ACK 3 <hash>`, vérifie victoire / match nul |
| t5 | Reçoit `ACK 3 <hash>` : le tour est celui en attente et le hachage est identique au sien, le coup est confirmé | Devient le joueur actif |
| t6 | Devient l'adversaire et surveille le socket | Saisit son coup (le tour suivant commence) |

Exemple avec perte de l'`ACK` :

| Instant | Joueur actif (A) | Adversaire (B) |
|---|---|---|
| t1 | Envoie `MOVE 3 1 7 8` et applique le coup | Surveille le socket |
| t2 | Attend l'`ACK` | Reçoit, vérifie, applique le coup et envoie `ACK 3 <hash>`, qui se perd |
| t3 | Aucun `ACK` après 2 s : renvoie `MOVE 3 1 7 8` | Devient le joueur actif |
| t4 | Attend l'`ACK` | Reconnaît un doublon du dernier coup reçu : ne l'applique pas une deuxième fois et renvoie `ACK 3 <hash>` avec le hachage mémorisé à t2 |
| t5 | Reçoit `ACK 3 <hash>` : coup confirmé | Continue son tour normalement |

Règles de fiabilité :

- **Retransmission** : sans `ACK <tour>` après 2 s, A renvoie le même `MOVE`, uniquement aux pairs qui n'ont pas encore confirmé. Après 5 retransmissions sans réponse de l'adversaire, A affiche « L'adversaire ne répond plus », envoie `ABANDON <tour>` à tous les pairs actifs et interrompt la partie. Ce n'est pas une divergence, mais un problème réseau : d'où un message distinct de `DIVERGENCE`.
- **Doublon** : si B reçoit à nouveau un coup qu'il a déjà appliqué (son `ACK` s'est perdu), il ne l'applique pas une deuxième fois et renvoie `ACK <tour> <hash>` avec le hachage mémorisé au moment où ce coup a été appliqué. Chaque pair garde l'historique des coups (joueur, case, hachage) pour répondre au doublon de n'importe quel tour. S'il recalculait le hachage, un coup joué entre-temps par B le modifierait et provoquerait une fausse divergence.
- **Hachage différent** : l'`ACK <tour> <hash>` de l'adversaire contient un hachage différent de celui de A. A affiche « Divergence détectée », envoie `DIVERGENCE <tour>` à tous les pairs actifs et interrompt la partie. À la réception de `DIVERGENCE`, B interrompt aussi la partie. Si ce message se perd, B s'arrête plus tard, faute de confirmation après ses retransmissions.
- **Message ancien ou futur** : un `MOVE` dont le tour est déjà passé et qui n'est pas un doublon est ignoré, sans réponse. Un `MOVE` d'un tour futur (arrivé trop tôt) est aussi ignoré : la retransmission le fera revenir au bon moment.
- **Fin de partie reçue** : `DIVERGENCE <tour>` et `ABANDON <tour>` ne sont acceptés que s'ils viennent de l'adversaire (un spectateur ne peut pas arrêter la partie) et si `<tour>` est proche du tour courant (`moves - 1` à `moves + 1`), pour ignorer un vieux message arrivé en retard.
- **`ACK` ou `ERROR` d'un autre tour** : ignoré, pour qu'une vieille réponse ne soit pas prise pour la réponse au coup en cours.
- **`ERROR <tour>` du coup en attente** : B a reçu le coup et l'a refusé. A a déjà appliqué ce coup sur son plateau : la cohérence n'est donc plus garantie. A affiche « Coup refusé », envoie `DIVERGENCE <tour>` et interrompt la partie par précaution.
- **Attente finale** : après le dernier coup, chaque pair reste encore 15 s à l'écoute, pour renvoyer un `ACK` si l'adversaire retransmet le dernier coup.

## 6. Spectateurs

Un spectateur reçoit tous les coups des deux joueurs et les vérifie comme un adversaire (section 3), mais n'en joue aucun. Il garde son propre plateau et affiche la partie.

### Ordre d'envoi

Le joueur actif envoie son coup **d'abord aux spectateurs, puis à l'adversaire**. Ainsi, l'adversaire ne peut pas jouer le coup suivant avant que les spectateurs aient reçu celui-ci, et les spectateurs reçoivent les coups dans l'ordre.

- **TCP** : le joueur ouvre une connexion vers chaque spectateur, envoie `MOVE` et attend `ACK <hash>` (délai maximal de 5 s), puis envoie le coup à l'adversaire.
- **UDP** : le joueur envoie `MOVE` à tous les spectateurs et attend un `ACK <tour> <hash>` de chacun (avec retransmission). Quand tous ont confirmé, ou ont été exclus, il envoie le coup à l'adversaire.

### Meilleur effort

La partie se joue entre les deux joueurs : un spectateur ne doit jamais pouvoir l'arrêter. Un spectateur qui ne suit plus est donc **exclu**, et la partie continue :

| Situation | Réaction du joueur |
|---|---|
| Spectateur absent (TCP : connexion impossible ou pas de réponse en 5 s ; UDP : pas d'`ACK` après 5 retransmissions) | Exclu, la partie continue |
| `ERROR` reçu d'un spectateur | Exclu, la partie continue |
| Hachage du spectateur différent | Exclu, la partie continue (les deux joueurs restent cohérents entre eux) |

À l'exclusion, le joueur envoie `EXCLU <tour>` au spectateur : s'il est encore lancé, il affiche « Vous ne suivez plus la partie » et s'arrête, au lieu d'attendre des coups qui ne viendront plus. Le joueur ne lui envoie plus rien. Chaque joueur tient sa propre liste de spectateurs actifs.

Si la partie est interrompue (divergence ou adversaire qui ne répond plus), les spectateurs encore actifs reçoivent `DIVERGENCE <tour>` ou `ABANDON <tour>` et s'arrêtent aussi. En TCP, un spectateur accepte ces messages de contrôle venant de l'un ou l'autre joueur ; un `MOVE`, seulement du joueur dont c'est le tour.

## 7. Fin de partie

Chaque pair détecte lui-même la fin de la partie sur son plateau local, avec les mêmes règles :

- **Victoire** : 5 pions alignés ou plus (horizontale, verticale ou diagonale) ;
- **Match nul** : les 225 cases sont occupées ;
- **Interruption** : erreur de communication, absence de confirmation, divergence détectée, ou adversaire qui ne répond plus (TCP : connexion impossible après le début de la partie).

Aucun message « fin de partie » n'est échangé pour une victoire ou un match nul. Comme les plateaux sont identiques, tous les pairs (spectateurs compris) arrivent à la même conclusion. Les seuls messages liés à un arrêt sont :

- `DIVERGENCE <tour>` : une divergence a été détectée (UDP : adversaire et spectateurs ; TCP : spectateurs) ;
- `ABANDON <tour>` : l'adversaire ne répond plus (UDP : adversaire et spectateurs ; TCP : spectateurs) ;
- `EXCLU <tour>` : un spectateur est retiré de la partie, qui continue.

## 8. Maintien de la cohérence des états locaux

### Principe

Il n'existe pas de copie « officielle » du plateau : chaque pair possède la sienne. Pour que les deux copies restent identiques, les deux pairs doivent appliquer **les mêmes coups, dans le même ordre, une seule fois chacun**. Un pair ne modifie son plateau qu'à deux occasions : lorsqu'il joue lui-même un coup valide, ou lorsqu'il reçoit un coup qui a passé toutes les vérifications.

La cohérence repose sur deux niveaux :

1. **Prévenir** les mises à jour incorrectes ou dans le désordre ;
2. **Détecter** une divergence si elle se produit malgré tout, et réagir.

### Mécanismes de prévention

| Garantie | Mécanisme |
|---|---|
| Uniquement des coups légitimes | Les cinq vérifications (origine, format, tour, joueur, case). Un coup refusé ne modifie pas le plateau. |
| Même ordre | Numéro de tour : seul le coup `moves + 1` est accepté. Un coup ancien ou futur n'est pas appliqué. Les spectateurs reçoivent chaque coup avant l'adversaire. |
| Une seule application | Détection des doublons (UDP) : un coup retransmis déjà appliqué provoque seulement un nouvel `ACK`. |
| Aucun coup perdu | TCP garantit la livraison et l'`ACK` confirme l'application. En UDP : `ACK <tour>` et retransmission toutes les 2 s. |
| Un seul écrivain à la fois | Alternance des tours : seul le joueur actif envoie un coup, et le clavier n'est lu que pendant son tour. |
| Même conclusion | Les deux pairs appliquent les mêmes règles de fin de partie (`checkWin`, 225 cases) sur des plateaux identiques. Aucun message de fin n'est nécessaire. |

### Limite : la fenêtre d'incertitude

Le joueur actif applique son coup sur son plateau **avant** de recevoir l'`ACK`. Entre l'envoi et la confirmation, les deux copies peuvent donc être temporairement différentes. Si la confirmation n'arrive jamais, l'émetteur ne peut pas savoir si l'adversaire a appliqué le coup.

### Détection d'une divergence et réaction

La règle choisie est : **en cas de doute, la partie est interrompue**, plutôt que de continuer avec des plateaux peut-être différents.

- **`ERROR <tour>` en réponse au coup en attente (UDP)** : l'adversaire a refusé le coup. Ce refus peut venir d'une divergence, mais ne la prouve pas à lui seul : il peut aussi venir d'un bug, d'un pair malveillant ou d'un message falsifié. Par précaution, le pair affiche « Coup refusé » et arrête la partie.
- **`ERROR` ou absence de réponse (TCP), aucune confirmation après 5 retransmissions (UDP)** : la cohérence n'est plus garantie, la partie est interrompue avec un message clair.
- **Hachage du plateau dans l'`ACK` (TCP et UDP)** : `ERROR` ne révèle une divergence que si un coup tombe sur une case différente entre les deux copies. Le hachage, lui, résume le plateau complet. À chaque coup, l'émetteur compare le hachage reçu à celui de son propre plateau : une différence, même sur une case qui n'est pas jouée, est détectée dès ce coup, sauf collision de hachage (environ 1 chance sur 4 milliards), et la partie est interrompue.

Limites de cette détection :

- Seul l'émetteur du coup compare les hachages. En UDP, il prévient l'adversaire avec `DIVERGENCE <tour>` ; en TCP, l'adversaire s'en aperçoit à son coup suivant, car la connexion devient impossible.
- Le hachage détecte les divergences accidentelles, mais il n'est pas authentifié : n'importe qui peut calculer le hachage d'un plateau, et donc forger un `ACK` avec un hachage correct. Il assure la cohérence, pas l'authenticité.
- Un spectateur dont le plateau diverge est exclu sans arrêter la partie : la cohérence qui compte est celle des deux joueurs.
- Deux hachages différents prouvent que les plateaux sont différents, mais deux hachages identiques ne prouvent pas absolument qu'ils sont identiques : le hachage n'a que 32 bits, donc une collision est possible, même si elle est très improbable.

## 9. Extensions prévues

- **Authentification des messages (optionnelle)** : ajouter à chaque message une signature HMAC calculée avec un secret partagé par les deux joueurs, pour empêcher la falsification des coups et des `ACK`.
