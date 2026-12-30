# Preuves des tests réseau — Gomoku P2P

## Scénario 1 : coup TCP hors limites

Le joueur destinataire a reçu le message de test `MOVE 1 1 99 99`. Les coordonnées sont hors du plateau 15 × 15. Le terminal a affiché `Coup refusé !` et l'émetteur a reçu `ERROR`. Le suivi du flux TCP montre ces deux messages.

Ce test démontre le rejet du coup hors limites dans le scénario réalisé, pas une protection générale contre toutes les injections. La poursuite d'une partie complète après le rejet reste à vérifier.

## Fichiers

- [Capture du test TCP invalide](tcp_invalid_move.pcapng)
- [Terminal émetteur](01_attacker_sends_invalid_move.webp)
- [Terminal destinataire](02_receiver_rejects_invalid_move.webp)
- [Paquets TCP dans Wireshark](03_wireshark_tcp_packets.webp)
- [Suivi du flux TCP](04_wireshark_tcp_stream.webp)
- [Test MOVE/ACK TCP](tcp_move_ack.pcapng)
- [Test MOVE/ACK UDP](udp_move_ack.pcapng)
- [Test spectateur UDP](udp_spectator_failure.pcapng)

Les trois dernières captures sont des tests complémentaires distincts du scénario 1. Le [dossier complet compressé](gomoku-evidence-update.zip) conserve l'organisation originale des preuves et les notices en français.
