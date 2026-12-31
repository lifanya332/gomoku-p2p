#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <poll.h>
#include <time.h>
#include <stdio.h>

#define SIZE 15

int board[SIZE][SIZE] = {0};

// Affichage du plateau
void displayBoard(void)
{
    printf("\n   ");

    for (int j = 0; j < SIZE; j++)
        printf("%2d ", j);

    printf("\n");

    for (int i = 0; i < SIZE; i++) {
        printf("%2d ", i);

        for (int j = 0; j < SIZE; j++) {
            if (board[i][j] == 0)
                printf(" . ");
            else if (board[i][j] == 1)
                printf(" X ");
            else
                printf(" O ");
        }

        printf("\n");
    }
}

// Verification d'un coup
int isValid(int x, int y)
{
    return x >= 0 && x < SIZE
        && y >= 0 && y < SIZE
        && board[x][y] == 0;
}

// Verification de la victoire
int checkWin(int x, int y, int player)
{
    int directions[4][2] = {
        {1, 0},
        {0, 1},
        {1, 1},
        {1, -1}
    };

    for (int d = 0; d < 4; d++) {
        int count = 1;

        for (int s = -1; s <= 1; s += 2) {
            int nx = x + s * directions[d][0];
            int ny = y + s * directions[d][1];

            while (nx >= 0 && nx < SIZE &&
                   ny >= 0 && ny < SIZE &&
                   board[nx][ny] == player) {

                count++;
                nx += s * directions[d][0];
                ny += s * directions[d][1];
            }
        }

        if (count >= 5)
            return 1;
    }

    return 0;
}

// Hachage FNV-1a 32 bits du plateau
// Des plateaux differents peuvent avoir le meme hachage : pas une authentification.
unsigned int boardHash(void)
{
    unsigned int h = 2166136261u;          // valeur initiale (offset basis)

    for (int i = 0; i < SIZE; i++)
        for (int j = 0; j < SIZE; j++) {
            h ^= (unsigned int)board[i][j]; // posição de cada casa influencia a mistura (trocar jogadas de lugar vai mudar o hash)
            h *= 16777619u;                 
        }

    return h;
}

// Creation du socket UDP
// mesmo socket para enviar e receber msgs durante toda a partida
int createUDP(int port)
{

    int sock;
    struct sockaddr_in addr = {0};

    sock = socket(AF_INET, SOCK_DGRAM, 0); // SOCK_DGRAM = UDP

    if (sock < 0) {
        perror("socket");
        exit(1);
    }

    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);
    // n tem o time_wait em que o linux fica lembrando da ultima conexão
    // porta fica livre assim que a conexão fecha

    if (bind(sock, (struct sockaddr *)&addr,
             sizeof(addr)) < 0) {
        perror("bind");
        close(sock);
        exit(1);
    }

    return sock;
}
    
// Envoi d'un message UDP - datagrama
int sendUDP(int sock, const char *message,
            struct sockaddr_in *peer)
{
    // socket, msg, quantos bytes vai enviar, opções (nenhuma), addr destino, tamanho do addr
    // como não estabelece conexão, envia o addr destino em cada msg
    ssize_t n = sendto(sock, message, strlen(message), 0,
                       (struct sockaddr *)peer,
                       sizeof(*peer));

    if (n != (ssize_t)strlen(message)) {
        perror("sendto");
        return -1;
    }

    return 0;
}
// Nombre maximal de spectateurs par joueur.
#define MAX_SPECTATORS 16
#define MAX_PEERS (MAX_SPECTATORS + 1)
#define MAX_MOVES (SIZE * SIZE)
#define RETRY_MS 2000
#define MAX_RETRIES 5
#define FINISH_MS 15000

typedef struct {
    int sender, x, y;
    unsigned int hash;
} MoveRecord;

// Horloge monotone pour les retransmissions.
static int64_t nowMs(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static int parsePort(const char *text)
{
    char *end;
    errno = 0;
    long port = strtol(text, &end, 10);
    if (errno || end == text || *end || port < 1 || port > 65535)
        return -1;
    return (int)port;
}

static int samePeer(const struct sockaddr_in *a,
                    const struct sockaddr_in *b)
{
    return a->sin_addr.s_addr == b->sin_addr.s_addr &&
           a->sin_port == b->sin_port;
}

// Reception d'un datagramme et identification du pair source.
static int receiveUDP(int sock, char *message, int size,
                      struct sockaddr_in peers[], int count)
{
    struct sockaddr_in sender = {0};
    socklen_t len = sizeof(sender);
    ssize_t n = recvfrom(sock, message, size - 1, MSG_TRUNC,
                         (struct sockaddr *)&sender, &len);

    if (n <= 0 || n >= size || memchr(message, '\0', (size_t)n))
        return -1;

    message[n] = '\0';
    for (int i = 0; i < count; i++)
        if (samePeer(&sender, &peers[i]))
            return i;

    return -1;
}

static void sendAck(int sock, struct sockaddr_in *peer,
                    int turn, unsigned int hash)
{
    char msg[128];
    snprintf(msg, sizeof(msg), "ACK %d %u", turn, hash);
    sendUDP(sock, msg, peer);
}

// Message de fin de partie (DIVERGENCE ou ABANDON) envoye a tous les pairs actifs
static void notifyEnd(int sock, struct sockaddr_in peers[], const int active[],
                      int count, const char *type, int turn)
{
    char msg[128];
    snprintf(msg, sizeof(msg), "%s %d", type, turn);
    for (int i = 0; i < count; i++)
        if (active[i])
            sendUDP(sock, msg, &peers[i]);
}

// Meilleur effort : un spectateur en echec est ignore et la partie continue.
// Il recoit EXCLU pour que son programme s'arrete au lieu d'attendre.
static void dropSpectator(int sock, struct sockaddr_in peers[], int active[],
                          int awaiting[], int *pending, int i, int turn)
{
    char msg[128], ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &peers[i].sin_addr, ip, sizeof(ip));
    printf("Spectateur %s:%d ignore, la partie continue.\n",
           ip, ntohs(peers[i].sin_port));

    snprintf(msg, sizeof(msg), "EXCLU %d", turn);
    sendUDP(sock, msg, &peers[i]);

    active[i] = 0;
    if (awaiting[i]) {
        awaiting[i] = 0;
        (*pending)--;
    }
}

static int gameFinished(int x, int y, int player, int moves)
{
    if (checkWin(x, y, player)) {
        printf("Joueur %d gagne !\n", player);
        return 1;
    }
    if (moves == MAX_MOVES) {
        printf("Match nul !\n");
        return 1;
    }
    return 0;
}

static void showTurn(int player, int myPlayer)
{
    if (myPlayer == 0)
        printf("Spectateur : en attente du joueur %d...\n", player);
    else if (player == myPlayer)
        printf("Votre tour, entrez x y :\n");
    else
        printf("En attente de l'autre joueur...\n");
}

int main(int argc, char *argv[])
{
    if (argc < 5 || (argc - 5) % 2 != 0 ||
        (argc - 5) / 2 > MAX_SPECTATORS) {
        printf("Usage joueur : %s local_port peer_ip peer_port 1|2 [spectateur_ip port ...]\n",
               argv[0]);
        printf("Usage spectateur : %s local_port joueur1_ip port1 0 joueur2_ip port2\n",
               argv[0]);
        return 1;
    }

    if (strcmp(argv[4], "0") != 0 && strcmp(argv[4], "1") != 0 &&
        strcmp(argv[4], "2") != 0) {
        printf("Joueur invalide\n");
        return 1;
    }

    int myPlayer = atoi(argv[4]);
    int localPort = parsePort(argv[1]);
    if (localPort < 0 || (myPlayer == 0 && argc != 7)) {
        printf("Configuration invalide\n");
        return 1;
    }

    // Joueur : peers[0] = adversaire, peers[1..] = spectateurs.
    // Spectateur : peers[0] = joueur 1, peers[1] = joueur 2.
    struct sockaddr_in peers[MAX_PEERS] = {0};
    int count = 1 + (argc - 5) / 2;

    for (int i = 0; i < count; i++) {
        int arg = i == 0 ? 2 : 5 + 2 * (i - 1);
        int p = parsePort(argv[arg + 1]);
        peers[i].sin_family = AF_INET;
        if (p < 0 || inet_pton(AF_INET, argv[arg],
                               &peers[i].sin_addr) != 1) {
            printf("Adresse de pair invalide\n");
            return 1;
        }
        peers[i].sin_port = htons(p);

        for (int j = 0; j < i; j++) {
            if (samePeer(&peers[i], &peers[j])) {
                printf("Adresse de pair en double\n");
                return 1;
            }
        }
    }

    int sock = createUDP(localPort);
    setvbuf(stdin, NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IOLBF, 0);

    int player = 1, moves = 0, finished = 0, result = 0;
    int pendingTurn = 0;
    unsigned int pendingHash = 0;
    // Un ACK distinct par destinataire.
    int awaiting[MAX_PEERS] = {0};
    int pending = 0, spectatorPhase = 0, retries = 0;
    // Pairs encore actifs : un spectateur ignore ne recoit plus rien.
    int active[MAX_PEERS];
    for (int i = 0; i < MAX_PEERS; i++)
        active[i] = 1;
    int64_t sentTime = 0, finishTime = 0;
    char message[128], outgoing[128], input[128];

    // Historique des coups : ACK d'un doublon avec le hash du tour original.
    MoveRecord history[MAX_MOVES + 1] = {0};

    printf("=== GOMOKU P2P UDP ===\n");
    if (myPlayer == 0)
        printf("Mode spectateur\n");
    else
        printf("Vous etes le joueur %d (%c)\n",
               myPlayer, myPlayer == 1 ? 'X' : 'O');

    displayBoard();
    showTurn(player, myPlayer);

    while (1) {
        struct pollfd fds[2] = {
            { .fd = sock, .events = POLLIN },
            { .fd = (!finished && !pending && player == myPlayer)
                    ? STDIN_FILENO : -1, .events = POLLIN }
        };

        int ret = poll(fds, 2, 200);
        if (ret < 0) {
            if (errno == EINTR)
                continue;
            perror("poll");
            result = 1;
            break;
        }

        if (fds[0].revents & POLLIN) {
            int source = receiveUDP(sock, message, sizeof(message),
                                    peers, count);

            if (source >= 0) {
                printf("Message recu : %s\n", message);
                int turn, sender, rx, ry;
                unsigned int hash;
                char extra;

                if (sscanf(message, "ACK %d %u %c",
                           &turn, &hash, &extra) == 2) {
                    if (pending && turn == pendingTurn && awaiting[source]) {
                        if (hash != pendingHash) {
                            if (source != 0) {
                                // Divergence chez un spectateur seulement :
                                // les deux joueurs restent coherents.
                                printf("Divergence chez un spectateur au tour %d.\n",
                                       turn);
                                dropSpectator(sock, peers, active, awaiting,
                                              &pending, source, turn);
                                continue;
                            }
                            printf("Divergence detectee au tour %d. Partie interrompue.\n",
                                   turn);
                            notifyEnd(sock, peers, active, count,
                                      "DIVERGENCE", turn);
                            result = 1;
                            break;
                        }

                        awaiting[source] = 0;
                        pending--;
                        printf("ACK confirme : pair %d, tour %d\n",
                               source, turn);
                        if (pending == 0 && !spectatorPhase) {
                            printf("Coup confirme par tous les pairs !\n");
                            if (!finished)
                                showTurn(player, myPlayer);
                        }
                    }
                } else if (sscanf(message, "ERROR %d %c",
                                  &turn, &extra) == 1) {
                    if (pending && turn == pendingTurn && awaiting[source]) {
                        if (source != 0) {
                            // Coup refuse par un spectateur : il est ignore.
                            printf("Coup refuse par un spectateur au tour %d.\n",
                                   turn);
                            dropSpectator(sock, peers, active, awaiting,
                                          &pending, source, turn);
                            continue;
                        }
                        printf("Coup refuse au tour %d. Partie interrompue.\n",
                               turn);
                        notifyEnd(sock, peers, active, count,
                                  "DIVERGENCE", turn);
                        result = 1;
                        break;
                    }
                } else if (sscanf(message, "DIVERGENCE %d %c",
                                  &turn, &extra) == 1) {
                    // Ignore les avis manifestement anciens ou hors partie.
                    // Un joueur n'accepte la fin que de son adversaire :
                    // un spectateur ne peut pas arreter la partie.
                    if ((myPlayer == 0 || source == 0) &&
                        turn >= 1 && turn >= moves - 1 &&
                        turn <= moves + 1) {
                        printf("Divergence signalee au tour %d. Partie interrompue.\n",
                               turn);
                        result = 1;
                        break;
                    }
                } else if (sscanf(message, "ABANDON %d %c",
                                  &turn, &extra) == 1) {
                    // Un joueur ne recoit plus de confirmation : fin de partie.
                    if ((myPlayer == 0 || source == 0) &&
                        turn >= 1 && turn >= moves - 1 &&
                        turn <= moves + 1) {
                        printf("Un joueur ne repond plus (tour %d). Partie interrompue.\n",
                               turn);
                        result = 1;
                        break;
                    }
                } else if (sscanf(message, "EXCLU %d %c",
                                  &turn, &extra) == 1) {
                    // Seul un spectateur peut etre exclu.
                    if (myPlayer == 0 && turn >= 1 &&
                        turn >= moves - 1 && turn <= moves + 1) {
                        printf("Vous ne suivez plus la partie (tour %d). Fin du mode spectateur.\n",
                               turn);
                        result = 1;
                        break;
                    }
                } else if (sscanf(message, "MOVE %d %d %d %d %c",
                                  &turn, &sender, &rx, &ry, &extra) == 4) {
                    // Le joueur annonce doit correspondre a l'endpoint UDP.
                    int validSource = myPlayer == 0
                        ? sender == source + 1
                        : source == 0 && sender == 3 - myPlayer;

                    if (!validSource || turn < 1 || turn > MAX_MOVES)
                        continue;

                    if (turn <= moves) {
                        // Doublon : renvoyer le hash de CE tour, sans rejouer.
                        MoveRecord old = history[turn];
                        if (old.sender == sender && old.x == rx && old.y == ry)
                            sendAck(sock, &peers[source], turn, old.hash);
                        else
                            printf("Message ancien ou contradictoire ignore (tour %d)\n",
                                   turn);
                    } else if (turn > moves + 1) {
                        // Un message du futur peut arriver trop tot.
                        // La retransmission le fera revenir au bon moment.
                        printf("Message futur ignore (tour %d)\n", turn);
                    } else if (!finished && sender == player &&
                               !spectatorPhase && isValid(rx, ry)) {
                        board[rx][ry] = sender;
                        moves++;
                        unsigned int h = boardHash();
                        history[turn] = (MoveRecord){sender, rx, ry, h};

                        sendAck(sock, &peers[source], turn, h);
                        displayBoard();

                        player = 3 - player;
                        if (gameFinished(rx, ry, sender, moves)) {
                            finished = 1;
                            finishTime = nowMs();
                        } else if (!pending) {
                            showTurn(player, myPlayer);
                        }
                        // Si notre ACK precedent est perdu, on continue
                        // a le demander : un MOVE ne remplace pas le hash.
                    } else {
                        snprintf(message, sizeof(message), "ERROR %d", turn);
                        sendUDP(sock, message, &peers[source]);
                        printf("Coup refuse !\n");
                    }
                }
            }
        }

        // Le spectateur n'a jamais acces a la saisie.
        if (!finished && !pending && player == myPlayer &&
            (fds[1].revents & (POLLIN | POLLHUP))) {
            int x, y;
            char extra;
            if (fgets(input, sizeof(input), stdin) == NULL)
                break;

            if (sscanf(input, "%d %d %c", &x, &y, &extra) != 2 ||
                !isValid(x, y)) {
                printf("Coup invalide ! Reessayez :\n");
                continue;
            }

            board[x][y] = myPlayer;
            moves++;
            pendingTurn = moves;
            pendingHash = boardHash();
            history[moves] = (MoveRecord){myPlayer, x, y, pendingHash};

            snprintf(outgoing, sizeof(outgoing), "MOVE %d %d %d %d",
                     moves, myPlayer, x, y);

            memset(awaiting, 0, sizeof(awaiting));
            // Phase spectateurs seulement s'il en reste au moins un actif.
            spectatorPhase = 0;
            for (int i = 1; i < count; i++)
                if (active[i])
                    spectatorPhase = 1;
            int first = spectatorPhase ? 1 : 0;
            pending = 0;
            for (int i = first; i < count; i++) {
                if (!active[i])
                    continue;
                awaiting[i] = 1;
                pending++;
                // Un echec vers un spectateur sera traite par les retransmissions.
                if (sendUDP(sock, outgoing, &peers[i]) < 0 && i == 0)
                    result = 1;
            }
            if (result) {
                printf("Erreur d'envoi. Partie interrompue.\n");
                notifyEnd(sock, peers, active, count, "ABANDON", moves);
                break;
            }

            printf("Message envoye : %s\n", outgoing);
            retries = 0;
            sentTime = nowMs();

            displayBoard();
            player = 3 - player;
            if (gameFinished(x, y, myPlayer, moves)) {
                finished = 1;
                finishTime = nowMs();
            } else {
                printf("En attente des confirmations...\n");
            }
        }

        // Retransmission uniquement vers les pairs sans ACK.
        if (pending && nowMs() - sentTime >= RETRY_MS) {
            if (retries >= MAX_RETRIES && spectatorPhase) {
                // Meilleur effort : les spectateurs muets sont ignores,
                // le coup part ensuite vers l'adversaire.
                for (int i = 1; i < count; i++)
                    if (awaiting[i])
                        dropSpectator(sock, peers, active, awaiting,
                                      &pending, i, pendingTurn);
            } else if (retries >= MAX_RETRIES) {
                // Probleme reseau, pas une divergence : message ABANDON.
                printf("L'adversaire ne repond plus. Partie interrompue.\n");
                notifyEnd(sock, peers, active, count, "ABANDON", pendingTurn);
                result = 1;
                break;
            } else {
                printf("Retransmission : %s\n", outgoing);
                for (int i = 0; i < count; i++)
                    if (awaiting[i])
                        sendUDP(sock, outgoing, &peers[i]);

                retries++;
                sentTime = nowMs();
            }
        }

        // Le joueur adverse ne recoit le coup qu'apres confirmation
        // de tous les spectateurs actifs (ou leur exclusion).
        if (spectatorPhase && pending == 0) {
            spectatorPhase = 0;
            awaiting[0] = 1;
            pending = 1;
            retries = 0;
            sentTime = nowMs();
            if (sendUDP(sock, outgoing, &peers[0]) < 0) {
                result = 1;
                break;
            }
        }

        // La derniere confirmation peut aussi etre perdue.
        if (finished && !pending && nowMs() - finishTime >= FINISH_MS)
            break;
    }

    close(sock);
    return result;
}
