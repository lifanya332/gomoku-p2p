## Scénario d'attaque 1 — Injection d'un coup TCP hors limites

**Statut : Terminé — test d'injection et rejet observé.**

Un pair de test a envoyé directement au joueur 2 le message `MOVE 1 1 99 99` sur TCP. Les coordonnées (99, 99) sont hors du plateau 15 × 15. Le joueur 2 a affiché `Coup refusé !` et l'émetteur a reçu `ERROR`.

**Preuves disponibles :**
- capture du terminal émetteur ;
- capture du terminal du joueur 2 ;
- capture Wireshark des paquets TCP ;
- suivi TCP montrant `MOVE 1 1 99 99` puis `ERROR` ;
- capture originale `tcp_invalid_move.pcapng`.

**Conclusion :** le contrôle des coordonnées côté réception a rejeté ce coup hors limites dans le test réalisé.

**Limite :** ce test ne prouve pas une protection contre toutes les formes d'injection, l'usurpation d'identité ou les attaques réseau. La poursuite d'une partie complète après le rejet doit être vérifiée séparément avant de l'affirmer.
