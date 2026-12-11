#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

#define MAX_SENSORES 10
#define MAX_LEITURAS 20
#define MAX_LINHA 128
#define MAX_NOME_SENSOR 16
#define MAX_NOME_FICHEIRO 256

typedef struct {
    char nome[MAX_NOME_SENSOR];
    double ganho;
    double desvio;
    double temp_min;
    double temp_max;
} CalibracaoSensor;

typedef struct {
    char sensor[MAX_NOME_SENSOR];
    int instante;
    int valor_bruto;
    double temperatura;
} Leitura;

void remover_quebra_linha(char *str);
int carregar_sensores(const char *nome_ficheiro, CalibracaoSensor sensores[], int max_sensores);
int procurar_sensor(const char *nome, const CalibracaoSensor sensores[], int num_sensores);
double converter_sensor_para_temp(CalibracaoSensor sensor, int valor_sensor);
int temperatura_eh_valida(CalibracaoSensor sensor, double temp);
int leitura_duplicada(const Leitura leituras[], int n, const char *sensor, int instante);
int ler_sequencia_valores(FILE *fp, Leitura leituras[], int max_leituras, const CalibracaoSensor sensores[], int num_sensores);
double calcular_minimo(const double valores[], int n);
double calcular_maximo(const double valores[], int n);
double calcular_media(const double valores[], int n);
double calcular_desvio_padrao(const double valores[], int n);
void apresentar_resultados(const Leitura leituras[], int n, const CalibracaoSensor sensores[], int num_sensores);

int main(int argc, char *argv[]) {
    CalibracaoSensor sensores_conhecidos[MAX_SENSORES];
    int num_sensores = carregar_sensores("sensores.csv", sensores_conhecidos, MAX_SENSORES);

    if (num_sensores <= 0) {
        return 1;
    }

    char nome_ficheiro[MAX_NOME_FICHEIRO];
    FILE *fp_dados = NULL;

    if (argc >= 2) {
        strncpy(nome_ficheiro, argv[1], MAX_NOME_FICHEIRO - 1);
        nome_ficheiro[MAX_NOME_FICHEIRO - 1] = '\0';
        fp_dados = fopen(nome_ficheiro, "r");
        if (fp_dados == NULL) {
            printf("Ficheiro não encontrado\n");
        }
    }

    while (fp_dados == NULL) {
        printf("Nome do ficheiro de dados: ");
        if (fgets(nome_ficheiro, sizeof(nome_ficheiro), stdin) == NULL) {
            return 1;
        }
        remover_quebra_linha(nome_ficheiro);

        fp_dados = fopen(nome_ficheiro, "r");
        if (fp_dados == NULL) {
            printf("Ficheiro não encontrado\n");
        }
    }

    char cabecalho[MAX_LINHA];
    if (fgets(cabecalho, sizeof(cabecalho), fp_dados) == NULL) {
        fprintf(stderr, "Erro: cabecalho invalido em %s\n", nome_ficheiro);
        fclose(fp_dados);
        return 1;
    }
    remover_quebra_linha(cabecalho);
    if (strcmp(cabecalho, "sensor,instante,valor") != 0) {
        fprintf(stderr, "Erro: cabecalho invalido em %s\n", nome_ficheiro);
        fclose(fp_dados);
        return 1;
    }

    Leitura leituras[MAX_LEITURAS];
    int total_lidos = ler_sequencia_valores(fp_dados, leituras, MAX_LEITURAS, sensores_conhecidos, num_sensores);
    fclose(fp_dados);

    if (total_lidos > 0) {
        apresentar_resultados(leituras, total_lidos, sensores_conhecidos, num_sensores);
    }

    return 0;
}

void remover_quebra_linha(char *str) {
    size_t len = strlen(str);
    while (len > 0 && (str[len - 1] == '\n' || str[len - 1] == '\r')) {
        str[--len] = '\0';
    }
}

int carregar_sensores(const char *nome_ficheiro, CalibracaoSensor sensores[], int max_sensores) {
    FILE *fp = fopen(nome_ficheiro, "r");
    if (fp == NULL) {
        fprintf(stderr, "Erro: nao foi possivel abrir o ficheiro %s\n", nome_ficheiro);
        return -1;
    }

    char linha[MAX_LINHA];
    if (fgets(linha, sizeof(linha), fp) == NULL) {
        fprintf(stderr, "Erro: ficheiro %s vazio ou sem dados\n", nome_ficheiro);
        fclose(fp);
        return -1;
    }

    remover_quebra_linha(linha);
    if (strcmp(linha, "Nome,ganho,desvio,tMin,tMax") != 0) {
        fprintf(stderr, "Erro: cabecalho invalido em %s\n", nome_ficheiro);
        fclose(fp);
        return -1;
    }

    int count = 0;
    int num_linha = 1;
    while (fgets(linha, sizeof(linha), fp) != NULL) {
        num_linha++;
        remover_quebra_linha(linha);

        if (linha[0] == '\0') {
            continue;
        }

        if (count >= max_sensores) {
            continue;
        }

        char nome[MAX_NOME_SENSOR];
        double ganho, desvio, tMin, tMax;
        char extra;

        int campos = sscanf(linha, "%15[^,],%lf,%lf,%lf,%lf %c", nome, &ganho, &desvio, &tMin, &tMax, &extra);
        if (campos != 5) {
            fprintf(stderr, "Aviso: linha %d mal formatada descartada\n", num_linha);
            continue;
        }

        strcpy(sensores[count].nome, nome);
        sensores[count].ganho = ganho;
        sensores[count].desvio = desvio;
        sensores[count].temp_min = tMin;
        sensores[count].temp_max = tMax;
        count++;
    }

    fclose(fp);

    if (count == 0) {
        fprintf(stderr, "Erro: ficheiro %s sem dados validos\n", nome_ficheiro);
        return -1;
    }

    return count;
}

int procurar_sensor(const char *nome, const CalibracaoSensor sensores[], int num_sensores) {
    for (int i = 0; i < num_sensores; i++) {
        if (strcmp(sensores[i].nome, nome) == 0) {
            return i;
        }
    }
    return -1;
}

double converter_sensor_para_temp(CalibracaoSensor sensor, int valor_sensor) {
    return (sensor.ganho * valor_sensor) / 1023.0 + sensor.desvio;
}

int temperatura_eh_valida(CalibracaoSensor sensor, double temp) {
    return (temp >= sensor.temp_min && temp <= sensor.temp_max);
}

int leitura_duplicada(const Leitura leituras[], int n, const char *sensor, int instante) {
    for (int i = 0; i < n; i++) {
        if (strcmp(leituras[i].sensor, sensor) == 0 && leituras[i].instante == instante) {
            return 1;
        }
    }
    return 0;
}

int ler_sequencia_valores(FILE *fp, Leitura leituras[], int max_leituras, const CalibracaoSensor sensores[], int num_sensores) {
    char linha[MAX_LINHA];
    int validas = 0;
    int contagem_limite = 0;

    while (contagem_limite < max_leituras && fgets(linha, sizeof(linha), fp) != NULL) {
        remover_quebra_linha(linha);
        if (linha[0] == '\0') {
            continue;
        }

        if (strcmp(linha, "FIM") == 0) {
            break;
        }

        char nome_sensor[MAX_NOME_SENSOR];
        int instante = 0;
        int valor_bruto = 0;
        char extra;

        if (sscanf(linha, "%15[^,]", nome_sensor) != 1) {
            printf("Sensor desconhecido\n");
            continue;
        }

        int idx_sensor = procurar_sensor(nome_sensor, sensores, num_sensores);
        if (idx_sensor == -1) {
            printf("Sensor desconhecido\n");
            continue;
        }

        int campos_lidos = sscanf(linha, "%15[^,],%d,%d %c", nome_sensor, &instante, &valor_bruto, &extra);
        if (campos_lidos != 3) {
            printf("Linha inválida\n");
            continue;
        }

        if (leitura_duplicada(leituras, validas, nome_sensor, instante)) {
            continue;
        }

        CalibracaoSensor sensor_atual = sensores[idx_sensor];
        double temp = converter_sensor_para_temp(sensor_atual, valor_bruto);

        contagem_limite++;

        if (!temperatura_eh_valida(sensor_atual, temp)) {
            printf("Valor fora da gama\n");
            continue;
        }

        printf("[%s]: %.2f (t=%d)\n", nome_sensor, temp, instante);
        strcpy(leituras[validas].sensor, nome_sensor);
        leituras[validas].instante = instante;
        leituras[validas].valor_bruto = valor_bruto;
        leituras[validas].temperatura = temp;
        validas++;
    }

    return validas;
}

double calcular_minimo(const double valores[], int n) {
    double min = valores[0];
    for (int i = 1; i < n; i++) {
        if (valores[i] < min) min = valores[i];
    }
    return min;
}

double calcular_maximo(const double valores[], int n) {
    double max = valores[0];
    for (int i = 1; i < n; i++) {
        if (valores[i] > max) max = valores[i];
    }
    return max;
}

double calcular_media(const double valores[], int n) {
    double soma = 0.0;
    for (int i = 0; i < n; i++) soma += valores[i];
    return soma / n;
}

double calcular_desvio_padrao(const double valores[], int n) {
    double media = calcular_media(valores, n);
    double soma_sq = 0.0;
    for (int i = 0; i < n; i++) {
        soma_sq += (valores[i] - media) * (valores[i] - media);
    }
    return sqrt(soma_sq / n);
}

void apresentar_resultados(const Leitura leituras[], int n, const CalibracaoSensor sensores[], int num_sensores) {
    printf("\nLeituras registadas (sensor instante: valor -> temperatura):\n");
    for (int i = 0; i < n; i++) {
        printf("%s %d: %3d -> %6.2f\n",
               leituras[i].sensor,
               leituras[i].instante,
               leituras[i].valor_bruto,
               leituras[i].temperatura);
    }

    for (int s = 0; s < num_sensores; s++) {
        double temps_sensor[MAX_LEITURAS];
        int count = 0;

        for (int i = 0; i < n; i++) {
            if (strcmp(leituras[i].sensor, sensores[s].nome) == 0) {
                temps_sensor[count++] = leituras[i].temperatura;
            }
        }

        if (count > 0) {
            printf("\nSensor %s\n", sensores[s].nome);
            printf("Número de valores lidos: %d\n", count);
            printf("%-20s %8.2f\n", "Temperatura mínima:", calcular_minimo(temps_sensor, count));
            printf("%-20s %8.2f\n", "Temperatura máxima:", calcular_maximo(temps_sensor, count));
            printf("%-20s %8.2f\n", "Temperatura média:", calcular_media(temps_sensor, count));
            printf("%-20s %8.2f\n", "Desvio-padrão:", calcular_desvio_padrao(temps_sensor, count));
        }
    }
}
