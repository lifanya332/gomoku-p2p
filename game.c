/*
    jogo local Gomoku
    1: jogador X
    2: jogador O
    0: vazia
*/
#include <stdio.h>

#define SIZE 15

int board[SIZE][SIZE] = {0}; // global para ser acessada como parâmetro por todas as funções

// Affichage du plateau
void displayBoard(void)
{
    printf("\n   ");

    for (int j = 0; j < SIZE; j++)
        printf("%2d ", j); // posições do tabuleiro colunas

    printf("\n");

    for (int i = 0; i < SIZE; i++) {
        printf("%2d ", i); // posições do tabuleiro linhas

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
    // verificação dos && importa para se X for inválido nem verificar a posição board[x]
    return x >= 0 && x < SIZE
        && y >= 0 && y < SIZE
        && board[x][y] == 0;
}

// Verification de la victoire
int checkWin(int x, int y, int player)
{
    int directions[4][2] = {
        {1, 0}, // vertical -> desce
        {0, 1}, // horizontal -> anda colunas
        {1, 1}, // diagonal direita
        {1, -1} // diagonal esquerda
    };

    for (int d = 0; d < 4; d++) { // vai verificar as 4 direções
        int count = 1;

        // 1°-1 roda para trás e 1 para frente (multiplicar por s inverte o sentido para olhar as duas direções)
        // anda para frente e para trás em todas as 4 direções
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

int main(void)
{
    int player = 1;
    int x, y;
    int moves = 0;

    while (1) {
        displayBoard();

        printf("\nJoueur %d (%c), entrez x y : ",
               player, player == 1 ? 'X' : 'O');

        if (scanf("%d %d", &x, &y) != 2)
            return 0;

        if (!isValid(x, y)) {
            printf("Coup invalide !\n");
            continue;
        }

        board[x][y] = player;
        moves++;

        if (checkWin(x, y, player)) {
            displayBoard();
            printf("Joueur %d gagne !\n", player);
            break;
        }

        if (moves == SIZE * SIZE) {
            displayBoard();
            printf("Match nul !\n");
            break;
        }

        player = 3 - player;
    }

    return 0;
}
