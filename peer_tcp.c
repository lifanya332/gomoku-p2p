#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h>
#include <stdio.h>
#include <sys/time.h>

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
// c 32 bits são aprox 4 bilhoes de valores possiveis -> quase impossível de dois tabuleiros diferentes terem a mesma hash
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

// Envoi d'un message complet
int sendMessage(int sock, const char *message)
{
    size_t total = 0;
    size_t len = strlen(message);

    while (total < len) {
        // send não envia td de uma vez, pode repartir e cada retorno de send é
        // quantos bytes conseguiu enviar

        // sock é a conexão TCP por onde enviar a mensagem
        // message + total é c ponteiros, ent aponta para o início da msg + até que parte enviou
        // len - total é o quanto falta para enviar
        ssize_t n = send(sock, message + total,
                         len - total, 0);

        if (n <= 0)
            return -1; // erro

        total += n;
    }

    return 0;
}

// Reception d'un message
int receiveMessage(int sock, char *message, int size)
{
    int i = 0;

    while (i < size - 1) {
        ssize_t n = recv(sock, &message[i], 1, 0); // lê 1 byte por vez

        if (n <= 0)
            return -1;

        if (message[i] == '\n') { // fim de mensagem
            message[i] = '\0'; // troca pra fim de string para decodificar
            return 0;
        }

        i++;
    }

    return -1;
}

// Creation du socket d'ecoute
int createServer(int port) // lado servidor
{
    int sock;
    int opt = 1;
    struct sockaddr_in addr = {0};

    // cria socket IPv4 TCP
    // AF_INET -> define que o addr é IPv4
    // tipo SOCK_STREAM é tipo TCP
    // 0 é o protocolo (padrão para o SOCK_STREAM é TCP)
    sock = socket(AF_INET, SOCK_STREAM, 0);

    if (sock < 0) { // se deu erro socket retorna -1, se correto retorna o número do socket
        perror("socket");
        exit(1);
    }

    // abrir mesma porta mesmo fechando o programa, para usar mesmo addr
    // passa o socket que vai configurar, SOL_SOCKET é opção do socket em geral
    // SO_REUSEADDR para reusar a porta logo depois de fechar
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR,
               &opt, sizeof(opt));

    addr.sin_family = AF_INET; // addr ipv4
    addr.sin_addr.s_addr = INADDR_ANY; //qualquer ip dessa máquina -> aceita conexões vindas de qualquer interface nessa máquina (wifi, cabo, 127.0.0.1)
    addr.sin_port = htons(port); // a porta na ordem da rede (htons diexa na forma que o pc entende)

    // bind "prende" o socket à porta usada, isso em todas as interfaces da rede
    if (bind(sock, (struct sockaddr *)&addr,
             sizeof(addr)) < 0) {
        perror("bind");
        exit(1);
    }

    // listen começa a aceitar conexões com fila de até 5 pendentes
    // recusa as que chegarem depois se tiver ja 5 esperando
    if (listen(sock, 5) < 0) {
        perror("listen");
        exit(1);
    }

    return sock; 

}

// Connexion vers un autre pair
int connectPeer(const char *ip, int port) // lado cliente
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

    // converte o ip texto em binário
    if (inet_pton(AF_INET, ip, &addr.sin_addr) != 1) {
        printf("Adresse IP invalide\n");
        close(sock);
        return -1;
    }

    // chama connect para o outro par
    if (connect(sock, (struct sockaddr *)&addr,
                sizeof(addr)) < 0) {
        perror("connect");
        close(sock);
        return -1;
    }

    return sock;
}

// Envoi du coup a un spectateur et verification de son ACK
int notifySpectator(const char *ip, int port, const char *move,
                    unsigned int expected)
{
    int sock = connectPeer(ip, port);
    if (sock < 0)
        return -1;

    struct timeval timeout = { .tv_sec = 5, .tv_usec = 0 };
    if (setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO,
                   &timeout, sizeof(timeout)) < 0 ||
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO,
                   &timeout, sizeof(timeout)) < 0) {
        close(sock);
        return -1;
    }

    char reply[128], extra;
    unsigned int received;
    int ok = sendMessage(sock, move) == 0 &&
             receiveMessage(sock, reply, sizeof(reply)) == 0 &&
             sscanf(reply, "ACK %u %c", &received, &extra) == 1 &&
             received == expected;

    close(sock);
    return ok ? 0 : -1;
}

// Envoi d'un message de controle (EXCLU, ABANDON, DIVERGENCE) a un spectateur
// Meilleur effort : pas de reponse attendue, un echec est ignore
void notifyControl(const char *ip, int port, const char *type, int turn)
{
    int sock = connectPeer(ip, port);
    if (sock < 0)
        return;

    struct timeval timeout = { .tv_sec = 5, .tv_usec = 0 };
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

    char msg[128];
    snprintf(msg, sizeof(msg), "%s %d\n", type, turn);
    sendMessage(sock, msg);
    close(sock);
}

// Fin de partie : previent les spectateurs encore actifs
void notifySpectators(int argc, char *argv[], const int active[],
                      const char *type, int turn)
{
    for (int i = 5; i < argc; i += 2)
        if (active[(i - 5) / 2])
            notifyControl(argv[i], atoi(argv[i + 1]), type, turn);
}

int main(int argc, char *argv[])
{
    if (argc < 5 || (argc - 5) % 2 != 0) {
        printf("Usage: %s local_port peer_ip peer_port player [ip port ...]\n",
               argv[0]);
        return 1;
    }

    // extraídos da linha de comando
    int localPort = atoi(argv[1]);
    char *peerIP = argv[2]; // ip do outro jogador
    int peerPort = atoi(argv[3]); // porta do outro nó
    int myPlayer = atoi(argv[4]);

    // valida jogada
    if ((strcmp(argv[4], "0") != 0 && strcmp(argv[4], "1") != 0 &&
         strcmp(argv[4], "2") != 0) || (myPlayer == 0 && argc != 7)) {
        printf("Joueur invalide\n");
        return 1;
    }

    if (localPort < 1 || localPort > 65535 ||
        peerPort < 1 || peerPort > 65535) {
        printf("Port invalide\n");
        return 1;
    }

    struct in_addr validIP;
    if (inet_pton(AF_INET, peerIP, &validIP) != 1)
        return 1;
    for (int i = 5; i < argc; i += 2) {
        int p = atoi(argv[i + 1]);
        if (p < 1 || p > 65535 ||
            inet_pton(AF_INET, argv[i], &validIP) != 1) {
            printf("Adresse de pair invalide\n");
            return 1;
        }
    }

    // se conexão é fechada pelo outro par durante um send
    // sem isso linux fecha o programa
    // com isso send so retorna o erro
    signal(SIGPIPE, SIG_IGN);

    // abre a porta e escuta uma vez no início
    // server tem o numero do sock que foi retornado na função
    int server = createServer(localPort);

    int player = 1;
    int moves = 0;
    int x, y;
    int result = 0;
    char message[128];

    // Spectateurs encore actifs : un spectateur ignore ne recoit plus rien
    int nbSpectators = (argc - 5) / 2;
    int active[nbSpectators + 1];
    for (int i = 0; i <= nbSpectators; i++)
        active[i] = 1;

    printf("=== GOMOKU P2P TCP ===\n");
    if (myPlayer == 0)
        printf("Mode spectateur\n");
    else
        printf("Vous etes le joueur %d (%c)\n",
               myPlayer, myPlayer == 1 ? 'X' : 'O');

    printf("Port local : %d\n", localPort);

    while (1) {

        displayBoard();

        if (player == myPlayer) {

            // Mon tour
            printf("Votre tour, entrez x y : ");
            fflush(stdout);

            char input[128];
            char extra;

            if (fgets(input, sizeof(input), stdin) == NULL)
                break;                       // fin de l'entree (Ctrl+D)
            
            if (sscanf(input, "%d %d %c", &x, &y, &extra) != 2 ||
                !isValid(x, y)) {
                printf("Coup invalide !\n");
                continue;
            }

            // Connexion vers l'autre joueur
            int sock = connectPeer(peerIP, peerPort);
            

            if (sock < 0) {
                // Partie deja commencee : l'adversaire a quitte (fin ou divergence)
                if (moves > 0) {
                    printf("L'adversaire ne repond plus. Partie interrompue.\n");
                    notifySpectators(argc, argv, active, "ABANDON", moves + 1);
                    result = 1;
                    break;
                }
                // Debut de partie : l'adversaire n'est peut-etre pas encore lance
                printf("Connexion impossible. Reessayez.\n");
                continue;
            }
            
            /*============ CODE QUI RESOUDRE LE PROBLEME DE CONNEXTION MUTE===========
                // agr se passar 5 segundos (por byte) sem chegar nenhum byte o recv devolve erro
                // se n receber o ack termina a partida
                struct timeval timeout = { .tv_sec = 5, .tv_usec = 0 };
                setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO,
                            &timeout, sizeof(timeout));
            */

            // Hachage attendu : plateau avec mon coup applique
            board[x][y] = myPlayer;
            unsigned int expected = boardHash();

            // Preparation du message
            snprintf(message, sizeof(message),
                     "MOVE %d %d %d %d\n", // MOVE <turno> <jogador> <x> <y>
                     moves + 1, myPlayer, x, y);

            printf("Message envoye : %s", message);

            // Tous les spectateurs recoivent le coup avant l'adversaire.
            // Meilleur effort : un spectateur en echec est ignore,
            // la partie continue entre les deux joueurs.
            for (int i = 5; i < argc; i += 2) {
                int s = (i - 5) / 2;
                if (!active[s])
                    continue;
                if (notifySpectator(argv[i], atoi(argv[i + 1]),
                                    message, expected) < 0) {
                    printf("Spectateur %s:%s ignore, la partie continue.\n",
                           argv[i], argv[i + 1]);
                    active[s] = 0;
                    // EXCLU : le spectateur s'arrete au lieu d'attendre
                    notifyControl(argv[i], atoi(argv[i + 1]),
                                  "EXCLU", moves + 1);
                }
            }

            unsigned int received;

            // Envoi du coup et attente de confirmation
            if (sendMessage(sock, message) < 0 ||
                receiveMessage(sock, message,
                               sizeof(message)) < 0 ||
                sscanf(message, "ACK %u %c", &received, &extra) != 1) {

                printf("Erreur de communication\n");
                close(sock);
                notifySpectators(argc, argv, active, "ABANDON", moves + 1);
                result = 1;
                break;
            }

            close(sock); // apos receber confirmação fecha socket

            // Comparaison des plateaux
            // usa hash recebida no ack
            if (received != expected) {
                printf("Divergence detectee : les plateaux ne sont plus identiques.\n");
                printf("Partie interrompue.\n");
                notifySpectators(argc, argv, active, "DIVERGENCE", moves + 1);
                result = 1;
                break;
            }

        } else {

            // Tour de l'autre joueur
            printf("En attente de l'autre joueur...\n");

            struct sockaddr_in from;
            socklen_t len = sizeof(from);
             // trava o programa até alguém se conectar
            // accept não reaproveita socket do servidor, cria um novo só para a quela conexão e chama de sock
            int client = accept(server, (struct sockaddr *)&from, &len);

            if (client < 0) {
                perror("accept");
                result = 1;
                break;
            }

            // verifica se é o ip do jogador e não uma conexão qualquer 
            // |-> Verification de l'adresse de l'expediteur
            struct in_addr expected;
            const char *sourceIP =
                (myPlayer == 0 && player == 2) ? argv[5] : peerIP;
            inet_pton(AF_INET, sourceIP, &expected);

            // Spectateur : un message de controle (EXCLU, ABANDON, DIVERGENCE)
            // peut venir de l'un ou l'autre joueur
            int fromOther = 0;
            if (myPlayer == 0) {
                struct in_addr other;
                inet_pton(AF_INET, player == 2 ? peerIP : argv[5], &other);
                fromOther = from.sin_addr.s_addr == other.s_addr;
            }

            if (from.sin_addr.s_addr != expected.s_addr && !fromOther) {
                printf("Connexion refusee : %s n'est pas l'adversaire\n",
                       inet_ntoa(from.sin_addr));
                close(client);
                continue;
            }

            /*============ CODE QUI RESOUDRE LE PROBLEME DE CONNEXTION MUTE===========
                // Limite de temps pour recevoir le message
                struct timeval timeout = { .tv_sec = 5, .tv_usec = 0 };
                setsockopt(client, SOL_SOCKET, SO_RCVTIMEO,
                            &timeout, sizeof(timeout));
            */

            if (receiveMessage(client, message,
                               sizeof(message)) < 0) {
                close(client); // libera recurso e encerra conexão de forma mais limpa
                continue;
            }

            printf("Message recu : %s\n", message);

            int turn;
            int sender;
            char extra;

            // Messages de controle recus par un spectateur : fin du suivi
            if (myPlayer == 0) {
                if (sscanf(message, "EXCLU %d %c", &turn, &extra) == 1) {
                    printf("Vous ne suivez plus la partie (tour %d). Fin du mode spectateur.\n",
                           turn);
                    close(client);
                    result = 1;
                    break;
                }
                if (sscanf(message, "ABANDON %d %c", &turn, &extra) == 1) {
                    printf("Un joueur ne repond plus (tour %d). Partie interrompue.\n",
                           turn);
                    close(client);
                    result = 1;
                    break;
                }
                if (sscanf(message, "DIVERGENCE %d %c", &turn, &extra) == 1) {
                    printf("Divergence signalee au tour %d. Partie interrompue.\n",
                           turn);
                    close(client);
                    result = 1;
                    break;
                }
            }

            // Verification du message
            // (un MOVE doit venir du joueur dont c'est le tour)
            if (from.sin_addr.s_addr != expected.s_addr ||
                sscanf(message, "MOVE %d %d %d %d %c",
                       &turn, &sender, &x, &y, &extra) != 4 ||
                turn != moves + 1 ||
                sender != player ||
                !isValid(x, y)) {

                printf("Coup refuse !\n");
                sendMessage(client, "ERROR\n");
                close(client);
                continue;
            }

            // Confirmation du coup avec le hachage du plateau
            board[x][y] = player;          // applique le coup pour calculer le hachage
            
            snprintf(message, sizeof(message),
                     "ACK %u\n", boardHash());
            if (sendMessage(client, message) < 0) {
                close(client);
                result = 1;
                break;
            }

            close(client);
        }

        // Mise a jour du plateau local (déja fait au moment du hashage)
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

    close(server); // encerra socket do servidor

    return result;
}
