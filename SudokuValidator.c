#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <pthread.h>
#include <string.h>
#include <sys/syscall.h>
#include <omp.h>

// Aqui se guarda el sudoku completo
int sudoku[9][9];

int filas_validas = 1;
int columnas_validas = 1;
int subarreglos_validos = 1;

// Esta funcion abre el archivo y pasa los numeros a la matriz
void cargar_sudoku(const char *ruta) {
    int fd;
    struct stat st;
    char *data;
    int k = 0;

    fd = open(ruta, O_RDONLY);
    if (fd < 0) {
        perror("Error al abrir el archivo");
        exit(1);
    }

    if (fstat(fd, &st) < 0) {
        perror("Error con fstat");
        close(fd);
        exit(1);
    }

    data = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (data == MAP_FAILED) {
        perror("Error con mmap");
        close(fd);
        exit(1);
    }

    // Este for recorre el contenido y llena la grilla 9x9
    for (int i = 0; i < st.st_size && k < 81; i++) {
        if (data[i] >= '0' && data[i] <= '9') {
            sudoku[k / 9][k % 9] = data[i] - '0';
            k++;
        }
    }

    if (k != 81) {
        fprintf(stderr, "El archivo no contiene 81 digitos validos para el sudoku.\n");
        munmap(data, st.st_size);
        close(fd);
        exit(1);
    }

    munmap(data, st.st_size);
    close(fd);
}

// Esto solo imprime el sudoku ya cargado
void imprimir_sudoku() {
    printf("Este es el sudoku que se leyo del archivo:\n");
    for (int i = 0; i < 9; i++) {
        for (int j = 0; j < 9; j++) {
            printf("%d ", sudoku[i][j]);
        }
        printf("\n");
    }
    printf("\n");
}

// Revisa que una fila tenga numeros del 1 al 9 sin repetir
int verificar_fila(int fila) {
    int vistos[10] = {0};

    for (int j = 0; j < 9; j++) {
        int num = sudoku[fila][j];
        if (num < 1 || num > 9 || vistos[num]) {
            return 0;
        }
        vistos[num] = 1;
    }

    return 1;
}

// Revisa que una columna tenga numeros del 1 al 9 sin repetir
int verificar_columna(int col) {
    int vistos[10] = {0};

    for (int i = 0; i < 9; i++) {
        int num = sudoku[i][col];
        if (num < 1 || num > 9 || vistos[num]) {
            return 0;
        }
        vistos[num] = 1;
    }

    return 1;
}

// Revisa un bloque de 3x3 dentro del sudoku
int verificar_subarreglo(int fila_inicio, int col_inicio) {
    int vistos[10] = {0};

    for (int i = fila_inicio; i < fila_inicio + 3; i++) {
        for (int j = col_inicio; j < col_inicio + 3; j++) {
            int num = sudoku[i][j];
            if (num < 1 || num > 9 || vistos[num]) {
                return 0;
            }
            vistos[num] = 1;
        }
    }

    return 1;
}

// Aqui se revisan todas las filas con OpenMP
void revisar_filas() {
    omp_set_nested(1);
    omp_set_num_threads(9);
    #pragma omp parallel for schedule(dynamic)
    for (int i = 0; i < 9; i++) {
        if (!verificar_fila(i)) {
            #pragma omp critical
            {
                filas_validas = 0;
            }
        }
    }
}

// Aqui se revisan todas las columnas con OpenMP
void revisar_columnas() {
    omp_set_nested(1);
    omp_set_num_threads(9);
    #pragma omp parallel for schedule(dynamic)
    for (int j = 0; j < 9; j++) {
        if (!verificar_columna(j)) {
            #pragma omp critical
            {
                columnas_validas = 0;
            }
        }
    }
}

// Aqui se revisan todos los subarreglos de 3x3
void revisar_subarreglos() {
    omp_set_nested(1);
    omp_set_num_threads(9);
    #pragma omp parallel for schedule(dynamic)
    for (int idx = 0; idx < 9; idx++) {
        int fila = (idx / 3) * 3;
        int col = (idx % 3) * 3;

        if (!verificar_subarreglo(fila, col)) {
            #pragma omp critical
            {
                subarreglos_validos = 0;
            }
        }
    }
}

// Este hilo se encarga de revisar las columnas
void *thread_revisar_columnas(void *arg) {
    printf("Se creo un hilo para revisar las columnas. TID: %ld\n", syscall(SYS_gettid));
    revisar_columnas();
    pthread_exit(NULL);
}

// Esta funcion crea un hijo para ejecutar el comando ps
void ejecutar_ps(pid_t pid_padre) {
    pid_t hijo = fork();

    if (hijo < 0) {
        perror("Error en fork");
        exit(1);
    }

    if (hijo == 0) {
        char pid_str[20];
        sprintf(pid_str, "%d", pid_padre);
        execlp("ps", "ps", "-p", pid_str, "-lLf", NULL);
        perror("Error en execlp");
        exit(1);
    } else {
        waitpid(hijo, NULL, 0);
    }
}

// Aqui empieza la ejecucion principal del programa
int main(int argc, char *argv[]) {
    pthread_t th;
    pid_t pid_padre;

    if (argc != 2) {
        return 1;
    }

    omp_set_num_threads(1);
    omp_set_nested(1);

    cargar_sudoku(argv[1]);
    imprimir_sudoku();

    printf("Primero se revisaran los subarreglos de 3x3...\n");
    revisar_subarreglos();

    pid_padre = getpid();
    printf("\nAhora se mostrara el primer reporte del proceso con ps:\n");
    ejecutar_ps(pid_padre);

    if (pthread_create(&th, NULL, thread_revisar_columnas, NULL) != 0) {
        perror("Error al crear pthread");
        return 1;
    }

    pthread_join(th, NULL);
    printf("El hilo principal continuo despues del join. TID: %ld\n", syscall(SYS_gettid));

    revisar_filas();

    printf("\nResultado final de la validacion:\n");
    printf("Las filas son validas: %s\n", filas_validas ? "Si" : "No");
    printf("Las columnas son validas: %s\n", columnas_validas ? "Si" : "No");
    printf("Los subarreglos son validos: %s\n", subarreglos_validos ? "Si" : "No");

    if (filas_validas && columnas_validas && subarreglos_validos) {
        printf("El sudoku si es valido.\n");
    } else {
        printf("El sudoku no es valido.\n");
    }

    printf("\nPor ultimo, se mostrara el segundo reporte del proceso con ps:\n");
    ejecutar_ps(pid_padre);

    return 0;
}