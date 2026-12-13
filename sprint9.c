#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

#define MAX_NOME_SENSOR 16
#define MAX_LINHA 256
#define MAX_NOME_FICHEIRO 256

typedef struct {
    char nome[MAX_NOME_SENSOR];
    double ganho;
    double desvio;
    double t_min;
    double t_max;
} CalibracaoSensor;

typedef struct {
    char sensor[MAX_NOME_SENSOR];
    int instante;
    int valor;
    double temperatura;
} Leitura;

void remover_quebra_linha(char *str) {
    size_t len = strlen(str);
    while (len > 0 && (str[len - 1] == '\n' || str[len - 1] == '\r')) {
        str[len - 1] = '\0';
        len--;
    }
}

int linha_em_branco(const char *str) {
    for (int i = 0; str[i] != '\0'; i++) {
        if (!isspace((unsigned char)str[i])) {
            return 0;
        }
    }
    return 1;
}

int carregar_sensores(const char *nome_ficheiro, CalibracaoSensor **sensores_out) {
    FILE *fp = fopen(nome_ficheiro, "r");
    if (fp == NULL) {
        fprintf(stderr, "Erro: nao foi possivel abrir %s\n", nome_ficheiro);
        return -1;
    }

    char linha[MAX_LINHA];
    if (fgets(linha, sizeof(linha), fp) == NULL) {
        fprintf(stderr, "Erro: ficheiro de sensores vazio\n");
        fclose(fp);
        return -1;
    }

    remover_quebra_linha(linha);
    if (strcmp(linha, "Nome,ganho,desvio,tMin,tMax") != 0) {
        fprintf(stderr, "Erro: cabecalho invalido em %s\n", nome_ficheiro);
        fclose(fp);
        return -1;
    }

    CalibracaoSensor *sensores = NULL;
    int total = 0;
    int capacidade = 0;
    int num_linha = 1;

    while (fgets(linha, sizeof(linha), fp) != NULL) {
        num_linha++;
        remover_quebra_linha(linha);

        if (linha_em_branco(linha)) {
            continue;
        }

        CalibracaoSensor temp;
        char extra;
        int campos = sscanf(linha, "%15[^,],%lf,%lf,%lf,%lf %c",
                            temp.nome, &temp.ganho, &temp.desvio,
                            &temp.t_min, &temp.t_max, &extra);

        if (campos != 5) {
            fprintf(stderr, "Aviso: linha %d mal formatada em %s ignorada\n", num_linha, nome_ficheiro);
            continue;
        }

        if (total == capacidade) {
            int nova_cap = (capacidade == 0) ? 8 : capacidade * 2;
            CalibracaoSensor *novo = realloc(sensores, (size_t)nova_cap * sizeof(CalibracaoSensor));
            if (novo == NULL) {
                fprintf(stderr, "Erro: memoria insuficiente ao ler sensores\n");
                free(sensores);
                fclose(fp);
                return -1;
            }
            sensores = novo;
            capacidade = nova_cap;
        }

        sensores[total] = temp;
        total++;
    }

    fclose(fp);

    if (total == 0) {
        fprintf(stderr, "Erro: nenhum sensor valido encontrado em %s\n", nome_ficheiro);
        free(sensores);
        return -1;
    }

    CalibracaoSensor *ajustado = realloc(sensores, (size_t)total * sizeof(CalibracaoSensor));
    if (ajustado != NULL) {
        sensores = ajustado;
    }

    *sensores_out = sensores;
    return total;
}

int procurar_sensor(const char *nome, const CalibracaoSensor *sensores, int total_sensores) {
    for (int i = 0; i < total_sensores; i++) {
        if (strcmp(nome, sensores[i].nome) == 0) {
            return i;
        }
    }
    return -1;
}

double ler_temperatura(int valor_bruto, CalibracaoSensor cal) {
    return (valor_bruto / 1023.0) * cal.ganho + cal.desvio;
}

int ler_sequencia_valores(FILE *fp, Leitura **leituras_ptr, int *validas_ptr, int *capacidade_ptr,
                          const CalibracaoSensor *sensores, int total_sensores) {
    char linha[MAX_LINHA];
    char nome_sensor[MAX_NOME_SENSOR];
    int instante, valor;

    while (fgets(linha, sizeof(linha), fp) != NULL) {
        remover_quebra_linha(linha);

        if (strcmp(linha, "FIM") == 0) {
            break;
        }

        if (linha_em_branco(linha)) {
            continue;
        }

        if (sscanf(linha, "%15[^,]", nome_sensor) != 1) {
            printf("Linha inválida\n");
            continue;
        }

        int idx_sensor = procurar_sensor(nome_sensor, sensores, total_sensores);
        if (idx_sensor == -1) {
            printf("Sensor desconhecido\n");
            continue;
        }

        char extra;
        if (sscanf(linha, "%15[^,],%d,%d %c", nome_sensor, &instante, &valor, &extra) != 3) {
            printf("Linha inválida\n");
            continue;
        }

        CalibracaoSensor cal = sensores[idx_sensor];
        double temp = ler_temperatura(valor, cal);

        if (temp < cal.t_min || temp > cal.t_max) {
            printf("Valor fora da gama\n");
            continue;
        }

        if (*validas_ptr == *capacidade_ptr) {
            int nova_cap = (*capacidade_ptr == 0) ? 16 : (*capacidade_ptr) * 2;
            Leitura *novo = realloc(*leituras_ptr, (size_t)nova_cap * sizeof(Leitura));
            if (novo == NULL) {
                fprintf(stderr, "Aviso: memoria insuficiente para guardar mais leituras\n");
                return -1;
            }
            *leituras_ptr = novo;
            *capacidade_ptr = nova_cap;
        }

        strcpy((*leituras_ptr)[*validas_ptr].sensor, nome_sensor);
        (*leituras_ptr)[*validas_ptr].instante = instante;
        (*leituras_ptr)[*validas_ptr].valor = valor;
        (*leituras_ptr)[*validas_ptr].temperatura = temp;

        printf("[%s]: %.2f (t=%d)\n", nome_sensor, temp, instante);
        (*validas_ptr)++;
    }

    return 0;
}

void apresentar_resultados(const Leitura *leituras, int total_leituras,
                           const CalibracaoSensor *sensores, int total_sensores) {
    printf("\nLeituras registadas (sensor instante: valor -> temperatura):\n");
    for (int i = 0; i < total_leituras; i++) {
        printf("%s %d: %d -> %6.2f\n",
               leituras[i].sensor,
               leituras[i].instante,
               leituras[i].valor,
               leituras[i].temperatura);
    }

    for (int s = 0; s < total_sensores; s++) {
        int count = 0;
        double min_t = 0.0, max_t = 0.0, soma = 0.0;

        for (int i = 0; i < total_leituras; i++) {
            if (strcmp(leituras[i].sensor, sensores[s].nome) == 0) {
                double t = leituras[i].temperatura;
                if (count == 0) {
                    min_t = t;
                    max_t = t;
                } else {
                    if (t < min_t) min_t = t;
                    if (t > max_t) max_t = t;
                }
                soma += t;
                count++;
            }
        }

        if (count == 0) {
            continue;
        }

        double media = soma / count;
        double soma_quadrados = 0.0;
        for (int i = 0; i < total_leituras; i++) {
            if (strcmp(leituras[i].sensor, sensores[s].nome) == 0) {
                double diff = leituras[i].temperatura - media;
                soma_quadrados += diff * diff;
            }
        }
        double desvio = sqrt(soma_quadrados / count);

        printf("\nSensor %s\n", sensores[s].nome);
        printf("Número de valores lidos: %d\n", count);
        printf("Temperatura mínima: %6.2f\n", min_t);
        printf("Temperatura máxima: %6.2f\n", max_t);
        printf("Temperatura média:  %6.2f\n", media);
        printf("Desvio-padrão:      %6.2f\n", desvio);
    }
}

int main(int argc, char *argv[]) {
    CalibracaoSensor *sensores = NULL;
    int total_sensores = carregar_sensores("sensores.csv", &sensores);
    if (total_sensores <= 0) {
        return 1;
    }

    Leitura *leituras = NULL;
    int total_leituras = 0;
    int capacidade_leituras = 0;
    int ficheiros_validos_abertos = 0;

    for (int i = 1; i < argc; i++) {
        FILE *fp = fopen(argv[i], "r");
        if (fp == NULL) {
            fprintf(stderr, "Aviso: nao foi possivel abrir %s\n", argv[i]);
            continue;
        }

        char linha[MAX_LINHA];
        if (fgets(linha, sizeof(linha), fp) == NULL) {
            fprintf(stderr, "Aviso: ficheiro %s vazio\n", argv[i]);
            fclose(fp);
            continue;
        }

        remover_quebra_linha(linha);
        if (strcmp(linha, "sensor,instante,valor") != 0) {
            fprintf(stderr, "Aviso: cabecalho invalido em %s\n", argv[i]);
            fclose(fp);
            continue;
        }

        ficheiros_validos_abertos++;
        int status = ler_sequencia_valores(fp, &leituras, &total_leituras, &capacidade_leituras,
                                           sensores, total_sensores);
        fclose(fp);

        if (status == -1) {
            break;
        }
    }

    if (ficheiros_validos_abertos == 0) {
        FILE *fp_dados = NULL;
        char nome_ficheiro[MAX_NOME_FICHEIRO];

        while (fp_dados == NULL) {
            printf("Nome do ficheiro de dados: ");
            if (fgets(nome_ficheiro, sizeof(nome_ficheiro), stdin) == NULL) {
                free(sensores);
                return 1;
            }
            remover_quebra_linha(nome_ficheiro);
            fp_dados = fopen(nome_ficheiro, "r");
            if (fp_dados == NULL) {
                printf("Ficheiro não encontrado\n");
            }
        }

        char linha[MAX_LINHA];
        if (fgets(linha, sizeof(linha), fp_dados) == NULL) {
            fprintf(stderr, "Erro: ficheiro de dados vazio\n");
            fclose(fp_dados);
            free(sensores);
            return 1;
        }

        remover_quebra_linha(linha);
        if (strcmp(linha, "sensor,instante,valor") != 0) {
            fprintf(stderr, "Erro: cabecalho invalido em %s\n", nome_ficheiro);
            fclose(fp_dados);
            free(sensores);
            return 1;
        }

        ler_sequencia_valores(fp_dados, &leituras, &total_leituras, &capacidade_leituras,
                              sensores, total_sensores);
        fclose(fp_dados);
    }

    if (total_leituras > 0) {
        Leitura *ajustado = realloc(leituras, (size_t)total_leituras * sizeof(Leitura));
        if (ajustado != NULL) {
            leituras = ajustado;
        }
    }

    apresentar_resultados(leituras, total_leituras, sensores, total_sensores);

    free(leituras);
    free(sensores);
    return 0;
}
