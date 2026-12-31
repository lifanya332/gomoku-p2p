import re
import sys

SIZE = 15

def main(path):
    data = open(path, "rb").read()
    # Les messages "MOVE tour joueur x y" apparaissent en clair dans la capture.
    moves = re.findall(rb"MOVE (\d+) (\d+) (\d+) (\d+)", data)
    seen = {}
    for turn, player, x, y in moves:
        t = int(turn)
        if t not in seen:                 # ignore les doublons (retransmissions UDP)
            seen[t] = (int(player), int(x), int(y))

    board = [["." for _ in range(SIZE)] for _ in range(SIZE)]
    print("=== Partie reconstituee a partir du seul trafic capture ===\n")
    print("Coups interceptes :")
    for t in sorted(seen):
        player, x, y = seen[t]
        mark = "X" if player == 1 else "O"
        board[x][y] = mark
        print("  tour %2d : joueur %d (%s) joue en (%d,%d)" % (t, player, mark, x, y))

    print("\nPlateau reconstitue par l'attaquant :\n")
    print("     " + " ".join("%2d" % j for j in range(SIZE)))
    for i in range(SIZE):
        print("  %2d " % i + " ".join(" %s" % board[i][j] for j in range(SIZE)))
    print("\n(L'attaquant connait maintenant tout l'etat de la partie,")
    print(" sans avoir envoye un seul paquet.)")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print("Usage: %s capture.pcapng" % sys.argv[0])
        sys.exit(1)
    main(sys.argv[1])
