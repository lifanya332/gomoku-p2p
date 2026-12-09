#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h>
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

// Creation du socket d'ecoute
// Envoi d'un message complet
int sendMessage(int sock, const char *message)
{
    size_t total = 0;
    size_t len = strlen(message);

    while (total < len) {
        ssize_t n = send(sock, message + total,
                         len - total, 0);

        if (n <= 0)
            return -1;

        total += n;
    }

    return 0;
}

// Reception d'un message
int receiveMessage(int sock, char *message, int size)
{
    int i = 0;

    while (i < size - 1) {
        ssize_t n = recv(sock, &message[i], 1, 0);

        if (n <= 0)
            return -1;

        if (message[i] == '\n') {
            message[i] = '\0';
            return 0;
        }

        i++;
    }

    return -1;
}
int createServer(int port)
{
    int sock;
    int opt = 1;
    struct sockaddr_in addr = {0};

    sock = socket(AF_INET, SOCK_STREAM, 0);

    if (sock < 0) {
        perror("socket");
        exit(1);
    }

    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR,
               &opt, sizeof(opt));

    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if (bind(sock, (struct sockaddr *)&addr,
             sizeof(addr)) < 0) {
        perror("bind");
        exit(1);
    }

    if (listen(sock, 5) < 0) {
        perror("listen");
        exit(1);
    }

    return sock;
}
// Connexion vers un autre pair
int connectPeer(const char *ip, int port)
{
    int sock;
    struct sockaddr_in addr = {0};

    sock = socket(AF_INET, SOCK_STREAM, 0);

    if (sock < 0) {
        perror("socket");
        return -1;
    }

    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);

    if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1) {
        printf("Adresse IP invalide\n");
        close(sock);
        return -1;
    }

    if (connect(sock, (struct sockaddr *)&addr,
                sizeof(addr)) < 0) {
        perror("connect");
        close(sock);
        return -1;
    }

    return sock;
}
int main(int argc, char *argv[])
{
    if (argc != 5) {
        printf("Usage: %s local_port peer_ip peer_port player\n",
               argv[0]);
        return 1;
    }

    int localPort = atoi(argv[1]);
    char *peerIP = argv[2];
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

    signal(SIGPIPE, SIG_IGN);

    int server = createServer(localPort);

    int player = 1;
    int moves = 0;
    int x, y;
    int result = 0;
    char message[128];

    printf("=== GOMOKU P2P TCP ===\n");
    printf("Vous etes le joueur %d (%c)\n",
           myPlayer, myPlayer == 1 ? 'X' : 'O');

    printf("Port local : %d\n", localPort);

    while (1) {

        displayBoard();

        if (player == myPlayer) {

            // Mon tour
            printf("Votre tour, entrez x y : ");
            fflush(stdout);

            if (scanf("%d %d", &x, &y) != 2)
                break;

            if (!isValid(x, y)) {
                printf("Coup invalide !\n");
                continue;
            }

            // Connexion vers l'autre joueur
            int sock = connectPeer(peerIP, peerPort);

            if (sock < 0) {
                printf("Connexion impossible. Reessayez.\n");
                continue;
            }

            // Preparation du message
            snprintf(message, sizeof(message),
                     "MOVE %d %d %d %d\n",
                     moves + 1, myPlayer, x, y);

            printf("Message envoye : %s", message);

            // Envoi du coup et attente de confirmation
            if (sendMessage(sock, message) < 0 ||
                receiveMessage(sock, message,
                               sizeof(message)) < 0 ||
                strcmp(message, "ACK") != 0) {

                printf("Erreur de communication\n");
                close(sock);
                result = 1;
                break;
            }

            close(sock);

        } else {

            // Tour de l'autre joueur
            printf("En attente de l'autre joueur...\n");

            int client = accept(server, NULL, NULL);

            if (client < 0) {
                perror("accept");
                result = 1;
                break;
            }

            if (receiveMessage(client, message,
                               sizeof(message)) < 0) {
                close(client);
                continue;
            }

            printf("Message recu : %s\n", message);

            int turn;
            int sender;
            char extra;

            // Verification du message
            if (sscanf(message, "MOVE %d %d %d %d %c",
                       &turn, &sender, &x, &y, &extra) != 4 ||
                turn != moves + 1 ||
                sender != player ||
                !isValid(x, y)) {

                printf("Coup refuse !\n");
                sendMessage(client, "ERROR\n");
                close(client);
                continue;
            }

            // Confirmation du coup
            if (sendMessage(client, "ACK\n") < 0) {
                close(client);
                result = 1;
                break;
            }

            close(client);
        }

        // Mise a jour du plateau local
        board[x][y] = player;
        moves++;

        // Verification de la victoire
        if (checkWin(x, y, player)) {
            displayBoard();
            printf("Joueur %d gagne !\n", player);
            break;
        }

        // Match nul
        if (moves == SIZE * SIZE) {
            displayBoard();
            printf("Match nul !\n");
            break;
        }

        // Changement de joueur
        player = 3 - player;
    }

    close(server);

    return result;
}
