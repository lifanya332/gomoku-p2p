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
// Creation du socket UDP
int createUDP(int port)
{
    int sock;
    struct sockaddr_in addr = {0};

    sock = socket(AF_INET, SOCK_DGRAM, 0);

    if (sock < 0) {
        perror("socket");
        exit(1);
    }

    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if (bind(sock, (struct sockaddr *)&addr,
             sizeof(addr)) < 0) {
        perror("bind");
        close(sock);
        exit(1);
    }

    return sock;
}
// Envoi d'un message UDP
int sendUDP(int sock, const char *message,
            struct sockaddr_in *peer)
{
    ssize_t n = sendto(sock, message, strlen(message), 0,
                       (struct sockaddr *)peer,
                       sizeof(*peer));

    if (n != (ssize_t)strlen(message)) {
        perror("sendto");
        return -1;
    }

    return 0;
}
// Reception d'un message UDP
int receiveUDP(int sock, char *message, int size,
               struct sockaddr_in *peer)
{
    struct sockaddr_in sender = {0};
    socklen_t len = sizeof(sender);

    ssize_t n = recvfrom(sock, message, size - 1,
                         MSG_TRUNC,
                         (struct sockaddr *)&sender,
                         &len);

    if (n <= 0 || n >= size)
        return -1;

    // Verification de l'adresse de l'expediteur
  if (sender.sin_addr.s_addr != peer->sin_addr.s_addr ||
        sender.sin_port != peer->sin_port)
        return -1;

    message[n] = '\0';

    return 0;
}
int main(int argc, char *argv[])
{
    if (argc != 5) {
        printf("Usage: %s local_port peer_ip peer_port player\n",
               argv[0]);
        return 1;
    }

    int localPort = atoi(argv[1]);
    int peerPort = atoi(argv[3]);
    int myPlayer = atoi(argv[4]);

    if (myPlayer != 1 && myPlayer != 2) {
        printf("Joueur invalide\n");
        return 1;
    }

    if (localPort < 1 || localPort > 65535 ||
        peerPort < 1 || peerPort > 65535) {
        printf("Port invalide\n");
        return 1;
    }

    struct sockaddr_in peer = {0};

    peer.sin_family = AF_INET;
    peer.sin_port = htons(peerPort);

    if (inet_pton(AF_INET, argv[2], &peer.sin_addr) != 1) {
        printf("Adresse IP invalide\n");
        return 1;
    }

    int sock = createUDP(localPort);

    int player = 1;
    int moves = 0;
    int x, y;

    int pending = 0;
    int pendingTurn = 0;
    int retries = 0;
    int finished = 0;

    int lastTurn = 0;
    int lastX = -1;
    int lastY = -1;

    int result = 0;

    time_t sentTime = 0;
    time_t finishTime = 0;

    char message[128];
    char outgoing[128];
    char input[128];

    printf("=== GOMOKU P2P UDP ===\n");
    printf("Vous etes le joueur %d (%c)\n",
           myPlayer, myPlayer == 1 ? 'X' : 'O');

    displayBoard();

    if (player == myPlayer)
        printf("Votre tour, entrez x y :\n");
    else
        printf("En attente de l'autre joueur...\n");

    while (1) {

        struct pollfd fds[2];

        // Surveillance du socket
        fds[0].fd = sock;
        fds[0].events = POLLIN;

        // Surveillance du clavier
        fds[1].fd =
            (!finished && !pending &&
             player == myPlayer) ? STDIN_FILENO : -1;

        fds[1].events = POLLIN;

        int ret = poll(fds, 2, 200);

        if (ret < 0) {
            perror("poll");
            result = 1;
            break;
        }

        // Reception d'un message
        if (fds[0].revents & POLLIN) {

            if (receiveUDP(sock, message,
                           sizeof(message), &peer) == 0) {

                printf("Message recu : %s\n", message);

                int turn, sender, rx, ry;
                char extra;

                // Reception d'une confirmation
                if (sscanf(message, "ACK %d %c",
                           &turn, &extra) == 1) {

                    if (pending && turn == pendingTurn) {
                        pending = 0;
                        printf("Coup confirme !\n");
                    }

                }

                // Reception d'un coup
                else if (sscanf(message,
                                "MOVE %d %d %d %d %c",
                                &turn, &sender,
                                &rx, &ry, &extra) == 4) {

                    // Detection d'un message duplique
                    if (turn == lastTurn &&
                        sender == 3 - myPlayer &&
                        rx == lastX && ry == lastY) {

                        snprintf(message, sizeof(message),
                                 "ACK %d", turn);

                        sendUDP(sock, message, &peer);
                    }

                    // Verification du nouveau coup
                    else if (!finished &&
                             sender == player &&
                             sender != myPlayer &&
                             turn == moves + 1 &&
                             isValid(rx, ry)) {

                        // Le coup suivant confirme le precedent
                        pending = 0;

                        board[rx][ry] = sender;
                        moves++;

                        lastTurn = turn;
                        lastX = rx;
                        lastY = ry;

                        snprintf(message, sizeof(message),
                                 "ACK %d", turn);

                        sendUDP(sock, message, &peer);

                        displayBoard();

                        if (checkWin(rx, ry, sender)) {
                            printf("Joueur %d gagne !\n",
                                   sender);

                            finished = 1;
                            finishTime = time(NULL);
                        }

                        else if (moves == SIZE * SIZE) {
                            printf("Match nul !\n");

                            finished = 1;
                            finishTime = time(NULL);
                        }

                        else {
                            player = 3 - player;
                            printf("Votre tour, entrez x y :\n");
                        }
                    }

                    else {
                        printf("Coup refuse !\n");
                        sendUDP(sock, "ERROR", &peer);
                    }
                }
            }
        }

        // Saisie du joueur local
        if (!finished && !pending &&
            player == myPlayer &&
            (fds[1].revents & POLLIN)) {

            char extra;

            if (fgets(input, sizeof(input), stdin) == NULL)
                break;

            if (sscanf(input, "%d %d %c",
                       &x, &y, &extra) != 2 ||
                !isValid(x, y)) {

                printf("Coup invalide ! Reessayez :\n");
                continue;
            }

            snprintf(outgoing, sizeof(outgoing),
                     "MOVE %d %d %d %d",
                     moves + 1, myPlayer, x, y);

            if (sendUDP(sock, outgoing, &peer) < 0) {
                result = 1;
                break;
            }

            printf("Message envoye : %s\n", outgoing);

            board[x][y] = myPlayer;
            moves++;

            pending = 1;
            pendingTurn = moves;
            retries = 0;
            sentTime = time(NULL);

            displayBoard();

            if (checkWin(x, y, myPlayer)) {
                printf("Joueur %d gagne !\n", myPlayer);

                finished = 1;
                finishTime = time(NULL);
            }

            else if (moves == SIZE * SIZE) {
                printf("Match nul !\n");

                finished = 1;
                finishTime = time(NULL);
            }

            else {
                player = 3 - player;
                printf("En attente de l'autre joueur...\n");
            }
        }

        // Retransmission en cas de perte du message
        if (pending && time(NULL) - sentTime >= 2) {

            if (retries >= 5) {
                printf("Erreur : aucune confirmation recue.\n");
                printf("La partie est interrompue.\n");

                result = 1;
                break;
            }

            printf("Retransmission : %s\n", outgoing);

            sendUDP(sock, outgoing, &peer);

            retries++;
            sentTime = time(NULL);
        }

        // Attente finale pour confirmer les derniers messages
        if (finished && !pending &&
            time(NULL) - finishTime >= 15) {
            break;
        }
    }

    close(sock);

    return result;
}  
