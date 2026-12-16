/*
 * VERSAO COMENTADA DA APLICACAO FTP DE DOWNLOAD
 *
 * Este ficheiro preserva a logica do download_app_FTP.c fornecido no ZIP.
 * Foram acrescentados comentarios em portugues de Portugal para explicar
 * as instrucoes, as estruturas, as funcoes e os passos do protocolo FTP.
 *
 * Objetivo do programa (conforme o guiao do laboratorio):
 *   - Receber um URL FTP que identifica um unico ficheiro;
 *   - Resolver o nome do servidor;
 *   - Abrir uma ligacao TCP de controlo (porto 21);
 *   - Autenticar o utilizador;
 *   - Selecionar o modo passivo e abrir uma segunda ligacao TCP de dados;
 *   - Pedir o ficheiro com RETR e grava-lo no diretorio atual;
 *   - Indicar sucesso ou a fase em que ocorreu uma falha.
 *
 * Exemplo de execucao:
 *   ./download ftp://ftp.netlab.fe.up.pt/pub/teste.txt
 *
 * Nota: esta versao e apenas comentada. Nao pretende alterar o comportamento
 * do ficheiro original. FTP tradicional nao cifra comandos, dados ou credenciais.
 */

/* Define a versão POSIX de funções disponível antes dos includes (por exemplo, getline e strndup). */
#define _POSIX_C_SOURCE 200809L

/* Cabeçalhos da biblioteca standard e de rede usados pela aplicação. */
#include <inttypes.h>
#include <ctype.h>
#include <netdb.h>
#include <stdbool.h>
#include <string.h>
#include <stdint.h>
#include <strings.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <errno.h>
#include <sys/types.h>
#include <stdio.h>
#include <stdlib.h>

/* Tamanhos e parâmetros fixos da implementação: buffer de dados de 64 KiB, controlo FTP em TCP/21, buffer de respostas e limite de comandos. */
#define DATA_BUFFER_SIZE 65536
#define FTP_CONTROL_PORT 21
#define FTP_REPLY_BUFFER 16384
#define FTP_COMMAND_MAX 8192

/* Estrutura que guarda os dados extraídos do URL FTP. Os campos de texto são alocados dinamicamente e libertados no fim. */
struct ftp_url {
/* Nome DNS ou endereço do servidor FTP. */
    char *host;
/* Nome de utilizador usado no comando FTP USER. */
    char *username;
/* Palavra-passe usada no comando FTP PASS. */
    char *password;
/* Vetor dinâmico com cada diretório do caminho remoto, dividido pelas barras do URL. */
    char **directories;
/* Número de diretórios guardados no vetor anterior. */
    size_t directory_count;
/* Nome do último componente do caminho: é o nome do ficheiro a descarregar. */
    char *filename;
/* Tipo de transferência FTP: I (binário) por omissão ou A (ASCII), se indicado no URL. */
    char transfer_type; // I binario ou A ASCII - por omissão 'I'
};

/* Liberta toda a memória dinâmica associada ao URL. É chamada tanto em caso de sucesso como em caminhos de erro. */
static void free_ftp_url(struct ftp_url *url) {
    size_t i;

/* Proteção contra ponteiro nulo: não há nada para libertar. */
    if (url == NULL) return;

/* Liberta o nome do servidor. */
    free(url->host);
/* Liberta o nome de utilizador. */
    free(url->username);
/* Liberta a palavra-passe. */
    free(url->password);

/* Liberta individualmente cada diretório que foi guardado no vetor. */
    for (i = 0; i < url->directory_count; ++i)  free(url->directories[i]);

/* Liberta o próprio vetor de diretórios. */
    free(url->directories);
/* Liberta o nome do ficheiro remoto. */
    free(url->filename);
/* Repõe a estrutura a zero para evitar ponteiros/contadores antigos ou reutilização acidental. */
    memset(url, 0, sizeof(*url));
}

/* Verifica se um carácter representa um algarismo hexadecimal válido (0-9, a-f ou A-F). É necessário para descodificar %HH nos URLs. */
static int is_hex_digit(char c) {
    return isdigit((unsigned char)c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

/* Converte um algarismo hexadecimal no valor numérico correspondente, entre 0 e 15. */
static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return c - 'A' + 10;
}

/* Descodifica um componente do URL. Exemplo: %20 passa a espaço e %2F passa a barra. O parâmetro length evita depender de uma terminação NUL na origem. */
static char *decode_url_component(const char *source, size_t length) {
    char *decoded;
    size_t i;
    size_t out = 0;

/* Reserva memória suficiente para o pior caso: cada carácter de entrada produz um carácter de saída, mais o terminador NUL. */
    decoded = malloc(length + 1);
/* Sem memória, a função comunica falha devolvendo NULL. */
    if (decoded == NULL) return NULL;

/* Percorre o componente recebido carácter a carácter. */
    for (i = 0; i < length; ++i) {
/* Lê o carácter atual como unsigned char para usar corretamente as funções de classificação de caracteres. */
        unsigned char value = (unsigned char)source[i];

/* O carácter % inicia uma sequência de escape hexadecimal do URL. */
        if (source[i] == '%') {
/* Uma sequência % tem de ter exatamente dois algarismos hexadecimais seguintes; se não tiver, o URL é inválido. */
            if (i + 2 >= length ||
                !is_hex_digit(source[i + 1]) ||
                !is_hex_digit(source[i + 2])) {
                free(decoded);
                return NULL;
            }
/* Junta os dois valores hexadecimais num byte: primeiro nibble deslocado 4 bits, combinado com o segundo através de OR. */
            value = (unsigned char)((hex_value(source[i + 1]) << 4) | hex_value(source[i + 2]));
/* Salta os dois caracteres hexadecimais já consumidos. */
            i += 2;

        }

/* Proteção importante: rejeita NUL, CR, LF e caracteres de controlo. CR/LF não podem ser injectados em comandos FTP terminados por CRLF. */
        // check- nao podem integrar comandos FTP
        if (value == '\0' || value == '\r' || value == '\n' || value < 0x20) {
            free(decoded);
            return NULL;
        }

/* Acrescenta o carácter descodificado ao resultado. */
        decoded[out++] = (char)value;
    }

/* Termina a string C com NUL. */
    decoded[out] = '\0';
/* Devolve a string descodificada; quem a recebe passa a ser responsável por libertá-la. */
    return decoded;
}

/* Acrescenta um diretório ao vetor dinâmico existente. */
static int append_directory(struct ftp_url *url, char *directory) {
    char **new_directories;

/* Reajusta o tamanho do vetor para guardar mais um ponteiro. realloc pode mover o bloco de memória. */
    new_directories = realloc(url->directories, (url->directory_count + 1) * sizeof(char *));

/* Se realloc falhar, não altera o vetor original e devolve erro. */
    if (new_directories == NULL) return -1;

/* Atualiza o ponteiro para o vetor redimensionado. */
    url->directories = new_directories;
/* Guarda o novo diretório na próxima posição e incrementa o contador. */
    url->directories[url->directory_count++] = directory;
    return 0;
}


/* Interpreta o URL ftp://... e preenche a estrutura ftp_url. Devolve 0 em sucesso e -1 em erro, preenchendo a mensagem error. */
static int parse_ftp_url(const char *text, struct ftp_url *url, char *error, size_t error_size){
    const char *authority;
    const char *path_separator;
    const char *path;
    char *authority_copy = NULL;
    char *host_part;
    char *at_sign;
    char *colon;
    const char *component;

/* Inicializa toda a estrutura, evitando campos sem valor definido. */
    memset(url, 0, sizeof(*url));
/* O tipo binário é o valor por omissão, adequado para imagens, ISO, executáveis e qualquer conteúdo que deva ser preservado byte a byte. */
    url->transfer_type = 'I';

/* Verifica o esquema ftp:// sem distinguir maiúsculas/minúsculas. */
    if (text == NULL || strncasecmp(text, "ftp://", 6) != 0) {
        snprintf(error, error_size, "o URL tem de começar por ftp://");
        return -1;
    }

/* A authority começa imediatamente depois de ftp://; inclui credenciais opcionais e o nome do servidor. */
    authority = text + 6;
/* A primeira barra separa a authority do caminho remoto. */
    path_separator = strchr(authority, '/');
    if (path_separator == NULL) {
        snprintf(error, error_size, "falta / e o caminho do ficheiro no URL");
        return -1;
    }

/* Não pode haver uma barra imediatamente após ftp://: isso significaria que falta o nome do servidor. */
    if (path_separator == authority) {
        snprintf(error, error_size, "nome do servidor em falta no URL");
        return -1;
    }

/* Copia apenas a authority para uma string própria, terminada por NUL, para poder dividir os campos sem alterar argv. */
    authority_copy = strndup(authority, (size_t)(path_separator - authority));
    if (authority_copy == NULL) {
        snprintf(error, error_size, "memória insuficiente ao interpretar o URL");
        return -1;
    }

/* Procura @, que separa as credenciais do nome do servidor no formato user:password@host. */
    at_sign = strchr(authority_copy, '@');
    if (at_sign != NULL) {
/* Substitui @ por NUL para terminar temporariamente a parte das credenciais. */
        *at_sign = '\0';
/* Procura : entre o utilizador e a palavra-passe. */
        colon = strchr(authority_copy, ':');
        if (colon == NULL) {
/* Sem dois pontos não existe o formato esperado user:password@host. */
            snprintf(error, error_size, "as credenciais devem ter o formato user:password@");
            free(authority_copy);
            return -1;
        }
/* Termina a string do utilizador no primeiro dois-pontos. */
        *colon = '\0';

/* Descodifica o nome de utilizador, incluindo eventuais escapes %HH. */
        url->username = decode_url_component(authority_copy, strlen(authority_copy));
/* Descodifica a palavra-passe. */
        url->password = decode_url_component(colon + 1, strlen(colon + 1));
/* A parte após @ é o nome do servidor. */
        host_part = at_sign + 1;

        if (url->username == NULL || url->password == NULL ||
            url->username[0] == '\0' || host_part[0] == '\0') {
            snprintf(error, error_size, "credenciais ou nome do servidor inválidos");
            free(authority_copy);
            free_ftp_url(url);
            return -1;
        }
    }
/* Se não existirem credenciais no URL, a aplicação usa autenticação anónima. */
    else {
/* Utilizador anónimo por omissão. */
        url->username = strdup("anonymous");
/* Palavra-passe anónima por omissão; corresponde ao comportamento configurado nesta aplicação. */
        url->password = strdup("anonymous@");
        host_part = authority_copy;
    }

/* Valida o servidor: não aceita nome vazio, dois-pontos (não suporta porto personalizado) nem espaços. */
    if (host_part[0] == '\0' || strchr(host_part, ':') != NULL ||
        strchr(host_part, ' ') != NULL) {
/* A implementação liga sempre ao porto padrão FTP 21; por isso não aceita host:porto. */
        snprintf(error, error_size, "nome do servidor inválido (este cliente usa o porto FTP 21)");
        free(authority_copy);
        free_ftp_url(url);
        return -1;
    }

/* Guarda uma cópia do nome do servidor na estrutura. */
    url->host = strdup(host_part);
/* Liberta a cópia temporária da authority, já que host e credenciais foram extraídos. */
    free(authority_copy);
    authority_copy = NULL;
/* Confirma que as alocações necessárias foram bem-sucedidas. */
    if (url->host == NULL || url->username == NULL || url->password == NULL) {
        snprintf(error, error_size, "memória insuficiente ao interpretar o URL");
        free_ftp_url(url);
        return -1;
    }

/* O caminho remoto começa depois da barra que separou a authority. */
    path = path_separator + 1;
/* O URL tem de identificar um ficheiro; não basta indicar o servidor. */
    if (path[0] == '\0') {
        snprintf(error, error_size, "o URL não identifica um ficheiro");
        free_ftp_url(url);
        return -1;
    }

/* Começa a decompor o caminho em componentes separados por /. Cada componente intermédio será um diretório e o último será o ficheiro. */
    component = path;
    for (;;) {
/* Procura a próxima barra, que marca o fim do componente atual. */
        const char *separator = strchr(component, '/');
/* Calcula o comprimento do componente sem incluir a barra separadora. */
        size_t component_length = separator != NULL ? (size_t)(separator - component) : strlen(component);

/* Se não existir outra barra, estamos no último componente: o nome do ficheiro. */
        if (separator == NULL) {
/* Procura o sufixo opcional ;type= no último componente, previsto na sintaxe FTP URL. */
            const char *type_marker = strstr(component, ";type=");

            if (type_marker != NULL) {
                char type_code;

/* O marcador ;type= tem de ser seguido apenas por uma letra de tipo, no fim do URL. */
                // marcador tem de terminar o último componente
                if (type_marker[6] == '\0' || type_marker[7] != '\0') {
                    snprintf(error, error_size, "sufixo FTP inválido: use ;type=a ou ;type=i");
                    free_ftp_url(url);
                    return -1;
                }

/* Normaliza a letra do tipo para maiúscula, aceitando a ou i em qualquer capitalização. */
                type_code = (char)toupper((unsigned char)type_marker[6]);
/* O tipo D seria uma listagem de diretório; a aplicação só descarrega um ficheiro e rejeita esse modo. */
                if (type_code == 'D') {
                    snprintf(error, error_size, ";type=d representa uma listagem de diretório, não um único ficheiro");
                    free_ftp_url(url);
                    return -1;
                }

/* Só são suportados os tipos A (ASCII) e I (Image/binário). */
                if (type_code != 'A' && type_code != 'I') {
                    snprintf(error, error_size, "tipo FTP inválido: só são suportados ;type=a e ;type=i");
                    free_ftp_url(url);
                    return -1;
                }

/* Guarda o tipo selecionado na estrutura, que mais tarde será enviado no comando TYPE. */
                url->transfer_type = type_code;
                component_length = (size_t)(type_marker - component);
            }
            
/* Sem ;type= válido, um ponto e vírgula no nome tem de estar codificado como %3B para não ser confundido com parâmetros do URL. */
            else if (memchr(component, ';', component_length) != NULL) {
                snprintf(error, error_size, "o carácter ';' no nome deve ser codificado como %%3B (ou usar ;type=a/i)");
                free_ftp_url(url);
                return -1;
            }
        }
        
/* Aplica a mesma proteção a nomes de diretório: ; literal tem de ser codificado. */
        else if (memchr(component, ';', component_length) != NULL) {
            snprintf(error, error_size, "o carácter ';' num diretório deve ser codificado como %%3B");
            free_ftp_url(url);
            return -1;
        }

/* Descodifica agora o componente do caminho que acabou de ser isolado. */
        {
            char *decoded = decode_url_component(component, component_length);

/* Se a descodificação falhar, o URL não é seguro ou está mal formado. */
            if (decoded == NULL) {
                snprintf(error, error_size, "caminho inválido: sequência %%HH mal formada ou carácter de controlo");
                free_ftp_url(url);
                return -1;
            }

/* Último componente: guarda-o como nome do ficheiro e termina o ciclo. */
            if (separator == NULL) {
                url->filename = decoded;
                break;
            }

/* Componentes anteriores são diretórios; acrescenta cada um ao vetor dinâmico. */
            if (append_directory(url, decoded) != 0) {
/* Se não for possível acrescentar, liberta o componente que ainda não ficou associado à estrutura. */
                free(decoded);
                snprintf(error, error_size, "memória insuficiente ao interpretar o caminho");
                free_ftp_url(url);
                return -1;
            }
        }

/* Avança para o carácter imediatamente depois da barra, para tratar o componente seguinte. */
        component = separator + 1;
    }

/* Valida finalmente o nome local/remoto do ficheiro: não pode estar vazio, ser . ou .., nem conter barras. */
    if (url->filename == NULL || url->filename[0] == '\0' ||
        strcmp(url->filename, ".") == 0 ||
        strcmp(url->filename, "..") == 0 ||
        strchr(url->filename, '/') != NULL ||
        strchr(url->filename, '\\') != NULL) {
/* Produz mensagem clara para um último componente inválido. */
        snprintf(error, error_size, "o último componente do URL não é um nome de ficheiro válido");
        free_ftp_url(url);
        return -1;
    }

/* A interpretação terminou com sucesso. */
    return 0;
}

/* Envia todos os bytes de um buffer para um socket. send() pode enviar apenas uma parte, por isso é necessário repetir. */
static int send_all(int socket_fd, const char *buffer, size_t length) {
/* Contador dos bytes já enviados. */
    size_t sent = 0;

/* Continua enquanto ainda houver bytes por enviar. */
    while (sent < length) {
/* send() escreve no socket TCP a partir da posição ainda não enviada. */
        ssize_t result = send(socket_fd, buffer + sent, length - sent,
/* Quando disponível, MSG_NOSIGNAL evita que o processo receba SIGPIPE se o outro lado fechar a ligação. */
#ifdef MSG_NOSIGNAL
        MSG_NOSIGNAL
#else
        0
#endif
);

/* Erro de envio: EINTR significa que uma chamada foi interrompida por um sinal, pelo que se tenta novamente. */
        if (result < 0) {
            if (errno == EINTR) continue;
/* Qualquer outro erro é devolvido ao chamador. */
            return -1;
        }
/* Um envio de zero bytes, sem progresso, é tratado como ligação quebrada. */
        if (result == 0) {
/* Define errno como EPIPE para indicar que o canal deixou de aceitar dados. */
            errno = EPIPE;
            return -1;
        }
/* Acumula o número efetivamente enviado; isto trata envios parciais de TCP. */
        sent += (size_t)result;
    }

/* Zero indica que todo o comando foi enviado. */
    return 0;
}

/* Constrói e envia um comando FTP. command é o verbo (USER, PASS, CWD, ...); argument é opcional; hide_argument evita mostrar a palavra-passe no terminal. */
static int send_ftp_command(int socket_fd, const char *command, const char *argument, bool hide_argument) {
    char *line;
    size_t needed;
    int result;

/* Calcula espaço para comando, espaço separador opcional, argumento e CRLF. */
    needed = strlen(command) + (argument != NULL ? strlen(argument) : 0) + 3;
/* Impõe o limite máximo definido para um comando, evitando uma linha excessivamente grande. */
    if (needed > FTP_COMMAND_MAX) {
        fprintf(stderr, "Comando FTP demasiado longo.\n");
        return -1;
    }

/* Reserva memória para a linha a transmitir, incluindo o NUL final da string C. */
    line = malloc(needed + 1);
    if (line == NULL) {
        fprintf(stderr, "Memória insuficiente ao preparar comando FTP.\n");
        return -1;
    }

/* Com argumento, o formato FTP é VERBO espaço ARGUMENTO CRLF. */
    if (argument != NULL) snprintf(line, needed + 1, "%s %s\r\n", command, argument);
/* Sem argumento, envia apenas VERBO CRLF (por exemplo, PASV ou QUIT). */
    else  snprintf(line, needed + 1, "%s\r\n", command);

/* Quando se trata de PASS, mostra que enviou o comando mas oculta o valor da palavra-passe no ecrã. */
    if (argument != NULL && hide_argument) printf("> %s [credencial ocultada]\n", command);
/* Nos outros comandos com argumento, mostra o comando e o argumento para facilitar a demonstração. */
    else if (argument != NULL)  printf("> %s %s\n", command, argument);
    else printf("> %s\n", command);
/* Garante que as mensagens de diagnóstico são mostradas imediatamente. */
    fflush(stdout);

/* Envia a linha completa através da função robusta send_all. */
    result = send_all(socket_fd, line, strlen(line));
/* A memória da linha deixa de ser necessária depois de enviada. */
    free(line);
    return result;
}

/* Lê uma resposta FTP completa; também suporta respostas multilinha como 220-... terminadas por 220 ... . */
// le resposta FTP completa incluindo respostas multilinha
/* control_input é um FILE* associado ao socket de controlo; reply_code recebe o código numérico e reply_text guarda texto limitado. */
static int read_ftp_reply(FILE *control_input, int *reply_code, char *reply_text, size_t reply_text_size) {
/* getline aloca/redimensiona esta linha dinamicamente. */
    char *line = NULL;
/* Capacidade atual do buffer gerido por getline. */
    size_t line_capacity = 0;
    ssize_t line_length;
/* Código FTP que será extraído da primeira linha. */
    int code = 0;
/* Guarda se a primeira linha usa espaço (resposta simples) ou hífen (resposta multilinha). */
    char terminator;
/* Indica se ainda estamos a analisar a primeira linha da resposta. */
    bool first_line = true;

/* Inicializa a string onde será guardada uma cópia limitada da resposta. */
    if (reply_text_size > 0) reply_text[0] = '\0';

/* Lê linhas até reconhecer o fim da resposta FTP. */
    for (;;) {
/* getline lê uma linha inteira da ligação de controlo, incluindo a quebra de linha quando presente. */
        line_length = getline(&line, &line_capacity, control_input);
/* Fim ou erro de leitura: o servidor pode ter fechado a ligação ou pode ter ocorrido um erro de I/O. */
        if (line_length < 0) {
            if (ferror(control_input)) perror("Erro ao ler resposta FTP");
            else fprintf(stderr, "O servidor fechou a ligação de controlo inesperadamente.\n");
            free(line);
            return -1;
        }

/* Mostra no terminal as respostas recebidas do servidor, prefixadas por <. */
        printf("< %s", line);
        if (line_length == 0 || line[line_length - 1] != '\n') putchar('\n');

/* Copia a resposta para o buffer fornecido, sem ultrapassar o tamanho máximo. */
        if (reply_text_size > 0) {
            size_t current = strlen(reply_text);
            size_t available = reply_text_size - current - 1;
            if (available > 0) {
                size_t copy_length = (size_t)line_length < available ? (size_t)line_length : available;
                memcpy(reply_text + current, line, copy_length);
                reply_text[current + copy_length] = '\0';
            }
        }

/* A primeira linha tem regras próprias: tem de começar com três algarismos e um espaço ou hífen. */
        if (first_line) {

/* Valida os três algarismos do código e o carácter separador; se não cumprir, a resposta está mal formada. */
            if (line_length < 4 || !isdigit((unsigned char)line[0]) || !isdigit((unsigned char)line[1]) || !isdigit((unsigned char)line[2]) || (line[3] != ' ' && line[3] != '-')) {
                fprintf(stderr, "Resposta FTP mal formada.\n");
                free(line);
                return -1;
            }

/* Converte os três algarismos ASCII num inteiro: por exemplo, '2''2''0' passa a 220. */
            code = (line[0] - '0') * 100 + (line[1] - '0') * 10 + (line[2] - '0');
/* O quarto carácter determina se a resposta é simples (' ') ou multilinha ('-'). */
            terminator = line[3];
            first_line = false;

/* Espaço após o código significa que a resposta termina nesta linha. */
            if (terminator == ' ') {
/* Entrega o código ao chamador. */
                *reply_code = code;
                free(line);
                return 0;
            }
        }
        
/* Numa resposta multilinha, termina quando aparece novamente o mesmo código seguido de espaço (ex.: 220 ...). */
        else if (line_length >= 4 && line[0] == (char)('0' + code / 100) && line[1] == (char)('0' + (code / 10) % 10) && line[2] == (char)('0' + code % 10) && line[3] == ' ') {
            *reply_code = code;
            free(line);
            return 0;
        }
    }
}

/* Interpreta o tamanho devolvido pelo comando FTP SIZE, cujo sucesso é normalmente indicado por 213 número. */
static int parse_size_reply(const char *reply, uint64_t *file_size) {
    const char *number;
    char *end = NULL;
    uintmax_t value;

/* Só aceita respostas iniciadas por 213 e espaço. */
    if (reply == NULL || strncmp(reply, "213 ", 4) != 0) return -1;

/* O texto numérico começa imediatamente depois de '213 '. */
    number = reply + 4;
/* Limpa errno antes de converter o número para detetar overflow/erro. */
    errno = 0;
/* Converte o tamanho decimal para um inteiro sem sinal de largura máxima. */
    value = strtoumax(number, &end, 10);
    if (errno != 0 || end == number || value > UINT64_MAX) return -1;

/* Ignora espaços ou tabulações depois do número. */
    while (*end == ' ' || *end == '\t') ++end;

/* Depois do número só são permitidos CR, LF ou fim da string. */
    if (*end != '\r' && *end != '\n' && *end != '\0')  return -1;

/* Guarda o tamanho convertido no uint64_t usado pelo programa. */
    *file_size = (uint64_t)value;
    return 0;
}

/* Cria uma ligação TCP IPv4 para um endereço já resolvido e um porto indicado. */
static int connect_ipv4(struct in_addr address, unsigned short port) {
    int socket_fd;
    struct sockaddr_in server_address;

/* AF_INET significa IPv4; SOCK_STREAM significa socket TCP orientado a fluxo. */
    socket_fd = socket(AF_INET, SOCK_STREAM, 0);
/* Se socket falhar, devolve -1. */
    if (socket_fd < 0) return -1;

/* Limpa a estrutura sockaddr_in para evitar campos não inicializados. */
    memset(&server_address, 0, sizeof(server_address));
/* Define a família de endereços IPv4. */
    server_address.sin_family = AF_INET;
/* Copia o endereço IPv4 (já em ordem de bytes de rede). */
    server_address.sin_addr = address;
/* htons converte o porto para network byte order, a ordem de bytes usada nos cabeçalhos de rede. */
    server_address.sin_port = htons(port);

/* connect inicia o estabelecimento TCP com o endereço e porto definidos. */
    if (connect(socket_fd, (struct sockaddr *)&server_address, sizeof(server_address)) < 0) {
/* Guarda errno porque close() pode alterar o seu valor. */
        int saved_errno = errno;
/* Fecha o socket que não conseguiu estabelecer ligação. */
        close(socket_fd);
/* Restaura o erro original para que o chamador saiba a causa do connect falhado. */
        errno = saved_errno;
        return -1;
    }

/* Devolve o descritor do socket ligado; o número é não negativo. */
    return socket_fd;
}

/* Resolve o nome DNS do servidor e tenta ligar ao porto FTP 21. Só aceita endereços IPv4. */
static int connect_control_server(const char *hostname, struct in_addr *server_ip) {
    struct hostent *host_entry;
    char address_text[INET_ADDRSTRLEN];
    char **address_item;
    int last_errno = ECONNREFUSED;

/* gethostbyname consulta a resolução de nomes configurada no sistema (normalmente via DNS). */
    host_entry = gethostbyname(hostname);
    if (host_entry == NULL) {
/* Se a resolução falhar, a aplicação não consegue obter um endereço para contactar o servidor. */
        fprintf(stderr, "gethostbyname(%s) falhou; verifique a resolução DNS.\n", hostname);
        return -1;
    }

/* Confirma que a resposta DNS contém endereços IPv4 do tamanho esperado. */
    if (host_entry->h_addrtype != AF_INET ||
        host_entry->h_length != (int)sizeof(struct in_addr)) {
        fprintf(stderr, "O servidor não disponibilizou um endereço IPv4.\n");
        return -1;
    }

/* Percorre todos os endereços IPv4 que a resolução devolveu, em vez de assumir que só existe um. */
    for (address_item = host_entry->h_addr_list; address_item != NULL && *address_item != NULL; ++address_item) {
        struct in_addr current_address;
        int socket_fd;

/* Copia os bytes do endereço para uma struct in_addr. */
        memcpy(&current_address, *address_item, sizeof(current_address));
/* inet_ntop converte o endereço binário para texto legível, apenas para o mostrar. */
        if (inet_ntop(AF_INET, &current_address, address_text, sizeof(address_text)) != NULL) printf("Endereço IPv4 de %s: %s\n", hostname, address_text);

/* Tenta abrir a ligação TCP de controlo para o porto 21. */
        socket_fd = connect_ipv4(current_address, FTP_CONTROL_PORT);
        if (socket_fd >= 0) {
/* Guarda o endereço do servidor que funcionou e devolve o socket. */
            *server_ip = current_address;
            return socket_fd;
        }
/* Guarda o último erro para o reportar se todos os endereços falharem. */
        last_errno = errno;
    }

    errno = last_errno;
    perror("Ligação TCP de controlo (porto 21)");
    return -1;
}

/* Interpreta a resposta 227 do PASV. O servidor envia quatro octetos do IP e dois octetos do porto. */
static int parse_pasv_reply(const char *reply, struct in_addr *data_ip, unsigned short *data_port) {
    const char *opening_parenthesis = strchr(reply, '(');
    unsigned int h1, h2, h3, h4, p1, p2;
    int consumed = 0;
    char address_text[INET_ADDRSTRLEN];
    unsigned int port_value;

/* Procura seis números separados por vírgulas entre parênteses e confirma o parêntese final. */
    if (opening_parenthesis == NULL || sscanf(opening_parenthesis + 1, "%u,%u,%u,%u,%u,%u%n", &h1, &h2, &h3, &h4, &p1, &p2, &consumed) != 6 || opening_parenthesis[1 + consumed] != ')') {
        return -1;
    }

/* Cada número do formato PASV tem de caber num octeto: 0 a 255. */
    if (h1 > 255 || h2 > 255 || h3 > 255 || h4 > 255 || p1 > 255 || p2 > 255) {
        return -1;
    }

/* Calcula o porto: p1 * 256 + p2. Exemplo: (198,138) significa 198*256+138 = 50826. */
    port_value = p1 * 256U + p2;
/* O porto TCP tem de estar entre 1 e 65535. */
    if (port_value == 0 || port_value > 65535U) return -1;

/* Monta o endereço IPv4 em formato decimal pontuado. */
    snprintf(address_text, sizeof(address_text), "%u.%u.%u.%u", h1, h2, h3, h4);
/* inet_pton converte o endereço textual para a representação binária usada por connect(). */
    if (inet_pton(AF_INET, address_text, data_ip) != 1) return -1;

/* Guarda o porto passivo, já convertido para o tipo unsigned short. */
    *data_port = (unsigned short)port_value;
    return 0;
}

/* Tenta terminar a sessão FTP enviando QUIT. É uma tentativa de cortesia durante a limpeza, inclusive em caso de erro. */
static void best_effort_quit(int control_socket, FILE *control_input) {
    char reply[FTP_REPLY_BUFFER];
    int code;

/* Se não houver socket de controlo ou fluxo de leitura, não é possível enviar/ler QUIT. */
    if (control_socket < 0 || control_input == NULL) return;

/* Envia QUIT e, se enviado, tenta ler a resposta final (normalmente 221). O resultado é deliberadamente ignorado. */
    if (send_ftp_command(control_socket, "QUIT", NULL, false) == 0) (void)read_ftp_reply(control_input, &code, reply, sizeof(reply));
}

/* Uniformiza as mensagens de erro, indicando a fase e o detalhe que falhou. */
static void phase_error(const char *phase, const char *detail) {
    fprintf(stderr, "\nFALHA na fase [%s]: %s\n", phase, detail);
}

/* Ponto de entrada da aplicação: recebe um único argumento na linha de comandos, o URL FTP. */
int main(int argc, char *argv[]) {
/* Estrutura onde será guardado o URL analisado. */
    struct ftp_url url;
/* Recebe o endereço IPv4 usado na ligação de controlo (nesta versão fica guardado, mas não é reutilizado mais à frente). */
    struct in_addr control_server_ip;
/* Endereço IP e porto que o servidor indicar para a ligação de dados em modo passivo. */
    struct in_addr passive_ip;
    unsigned short passive_port = 0;
/* Descritor da ligação TCP de controlo; -1 significa ainda não aberto ou já fechado. */
    int control_socket = -1;
/* Descritor da ligação TCP de dados; é uma segunda ligação independente. */
    int data_socket = -1;
/* Fluxo stdio para ler as respostas FTP da ligação de controlo. */
    FILE *control_input = NULL;
/* Fluxo stdio para escrever o ficheiro recebido. */
    FILE *output_file = NULL;
/* Buffer de resposta do servidor FTP. */
    char reply[FTP_REPLY_BUFFER];
/* Buffer para mensagens internas de erro. */
    char parse_error[256];
/* Nome final do ficheiro no computador local. */
    char local_filename[FTP_COMMAND_MAX];
/* Nome temporário criado antes do ficheiro final, para não deixar um ficheiro incompleto com o nome definitivo. */
    char temporary_filename[FTP_COMMAND_MAX + 64];
/* Buffer de receção dos dados enviados pelo servidor, com 64 KiB. */
    char data_buffer[DATA_BUFFER_SIZE];
/* Código da última resposta FTP lida. */
    int reply_code = 0;
/* Índice usado para percorrer os diretórios do URL. */
    size_t i;
/* Total de bytes realmente recebidos na ligação de dados. */
    uint64_t total_bytes = 0;
/* Tamanho anunciado pelo servidor através de SIZE, se estiver disponível. */
    uint64_t expected_bytes = 0;
/* Indica se SIZE forneceu um tamanho utilizável. */
    bool expected_size_known = false;
/* Indica se foi criado um ficheiro temporário que poderá ter de ser apagado. */
    bool temporary_file_created = false;
/* Só passa a verdadeiro depois de a transferência e validações terminarem com sucesso. */
    bool transfer_completed = false;
/* Nome da fase atual; permite identificar em que etapa ocorreu uma falha. */
    const char *phase = "interpretação do URL";
/* A aplicação começa por assumir falha; só altera para sucesso no fim de todo o processo. */
    int exit_status = EXIT_FAILURE;

/* Inicializa a estrutura do URL antes de a preencher. */
    memset(&url, 0, sizeof(url));

/* A aplicação exige exatamente um argumento: o URL FTP. */
    if (argc != 2) {
/* Mostra a sintaxe aceita: credenciais opcionais, servidor, diretórios e nome do ficheiro. */
        fprintf(stderr, "Utilização: %s ftp://[user:password@]host/caminho/ficheiro\n", argv[0]);
        return EXIT_FAILURE;
    }

/* Analisa e valida o URL. Se não for válido, apresenta erro e termina antes de criar ligações. */
    if (parse_ftp_url(argv[1], &url, parse_error, sizeof(parse_error)) != 0) {
        phase_error(phase, parse_error);
        return EXIT_FAILURE;
    }

/* O ficheiro é guardado localmente apenas com o último componente do URL, no diretório de trabalho atual. */
    if (snprintf(local_filename, sizeof(local_filename), "%s", url.filename) >= (int)sizeof(local_filename)) {
        phase_error("preparação do ficheiro local", "nome do ficheiro demasiado longo");
        free_ftp_url(&url);
        return EXIT_FAILURE;
    }
/* Cria um nome temporário oculto com o PID do processo, para distinguir execuções e proteger contra downloads parciais. */
    if (snprintf(temporary_filename, sizeof(temporary_filename), ".%s.part.%ld", local_filename, (long)getpid()) >= (int)sizeof(temporary_filename)) {
        phase_error("preparação do ficheiro local", "nome temporário demasiado longo");
        free_ftp_url(&url);
        return EXIT_FAILURE;
    }

/* Mostra os principais dados interpretados, sem mostrar a palavra-passe. */
    printf("Servidor FTP: %s\n", url.host);
    printf("Utilizador: %s\n", url.username);
    printf("Ficheiro local: %s (diretório de trabalho atual)\n", local_filename);

/* A partir daqui começa a comunicação de rede: resolução DNS e ligação TCP de controlo. */
    phase = "resolução DNS e ligação TCP de controlo";
/* Resolve o hostname e abre o socket TCP para o porto 21. */
    control_socket = connect_control_server(url.host, &control_server_ip);
    if (control_socket < 0) {
        phase_error(phase, "não foi possível estabelecer a ligação TCP ao servidor");
        goto cleanup;
    }

/* dup cria outro descritor para o mesmo socket; fdopen permite ler respostas com getline/stdio, enquanto send() usa o descritor original. */
    control_input = fdopen(dup(control_socket), "r");
    if (control_input == NULL) {
        perror("fdopen");
        phase_error(phase, "não foi possível preparar a leitura das respostas FTP");
        goto cleanup;
    }

/* Lê a saudação inicial do servidor FTP. */
    phase = "resposta inicial do servidor FTP";
    if (read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0) {
        phase_error(phase, "não foi possível ler a resposta inicial do servidor");
        goto cleanup;
    }
/* Alguns servidores podem responder primeiro 120 (serviço a preparar) e só depois 220 (serviço pronto). */
    if (reply_code == 120) {
        if (read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0) {
            phase_error(phase, "não foi possível ler a resposta 220 após a resposta 120");
            goto cleanup;
        }
    }
/* A sessão só continua se a saudação final for 220 Service ready. */
    if (reply_code != 220) {
        phase_error(phase, "era esperada a resposta FTP 220 Service ready");
        goto cleanup;
    }

/* Fase de autenticação: o cliente envia USER e, se necessário, PASS. */
    phase = "autenticação FTP (USER/PASS)";
/* Envia USER com o nome de utilizador e lê a resposta correspondente. */
    if (send_ftp_command(control_socket, "USER", url.username, false) != 0 ||
        read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0) {
        phase_error(phase, "erro ao trocar comandos/respostas USER");
        goto cleanup;
    }

/* 331 significa que o servidor pede a palavra-passe; 230 significaria que o utilizador já ficou autenticado sem PASS. */
    if (reply_code == 331) {
/* Envia PASS. O argumento é ocultado no terminal, mas atenção: FTP tradicional transmite credenciais sem encriptação. */
        if (send_ftp_command(control_socket, "PASS", url.password, true) != 0 ||
            read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0 ||
/* A autenticação com palavra-passe só é considerada bem-sucedida se a resposta for 230. */
            reply_code != 230) {
            phase_error(phase, "autenticação recusada (era esperada a resposta 230)");
            goto cleanup;
        }
    }
/* Aceita também a resposta 230 diretamente após USER, caso o servidor não exija PASS. */
    else if (reply_code != 230) {
        snprintf(parse_error, sizeof(parse_error), "USER devolveu %d; eram esperadas as respostas 230 ou 331", reply_code);
        phase_error(phase, parse_error);
        goto cleanup;
    }

/* Muda sucessivamente para cada diretório do caminho remoto usando CWD. */
    phase = "alteração do diretório remoto (CWD)";
/* Percorre os diretórios na ordem em que aparecem no URL. */
    for (i = 0; i < url.directory_count; ++i) {
/* Envia CWD para o diretório atual e aguarda resposta. */
        if (send_ftp_command(control_socket, "CWD", url.directories[i], false) != 0 ||
            read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0 ||
/* 250 é a resposta positiva esperada para uma alteração de diretório. */
            reply_code != 250) {
            snprintf(parse_error, sizeof(parse_error), "não foi possível executar CWD para o componente %zu", i + 1);
            phase_error(phase, parse_error);
            goto cleanup;
        }
    }

/* Seleciona o tipo de representação dos dados FTP. */
    phase = "seleção do tipo de transferência";
    {
/* Transforma o carácter I/A numa string terminada em NUL, necessária para enviar como argumento. */
        char type_argument[2] = { url.transfer_type, '\0' };

/* Envia TYPE I (binário) ou TYPE A (ASCII) e exige confirmação 200. */
        if (send_ftp_command(control_socket, "TYPE", type_argument, false) != 0 || read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0 || reply_code != 200) {
            phase_error(phase, "o servidor não aceitou o tipo de transferência solicitado");
            goto cleanup;
        }
    }

/* SIZE é uma consulta informativa: tenta saber quantos bytes o servidor diz que o ficheiro tem. */
    phase = "consulta informativa do tamanho remoto (SIZE)";
/* Envia SIZE com o nome do ficheiro no diretório remoto atual e lê a resposta. */
    if (send_ftp_command(control_socket, "SIZE", url.filename, false) != 0 || read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0) {
        phase_error(phase, "erro ao consultar o tamanho remoto do ficheiro");
        goto cleanup;
    }

/* 213 indica que o servidor conseguiu devolver o tamanho. */
    if (reply_code == 213) {
/* Valida e converte o número devolvido. */
        if (parse_size_reply(reply, &expected_bytes) != 0) {
            phase_error(phase, "resposta 213 do comando SIZE mal formada");
            goto cleanup;
        }
/* Regista que o tamanho esperado é conhecido. */
        expected_size_known = true;
        printf("Tamanho indicado pelo servidor: %" PRIu64 " bytes\n", expected_bytes);
    }
/* Se SIZE não for suportado, a aplicação avisa, mas não aborta a transferência. */
    else {
        printf("Aviso: SIZE não disponível (resposta FTP %d); o download vai continuar.\n", reply_code);
    }

/* Negocia modo passivo. Neste modo, o cliente abre a ligação TCP de dados ao endereço/porto indicado pelo servidor. */
    phase = "negociação do modo passivo (PASV)";
/* Envia PASV e espera 227 Entering Passive Mode. */
    if (send_ftp_command(control_socket, "PASV", NULL, false) != 0 || read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0 || reply_code != 227) {
        phase_error(phase, "era esperada a resposta 227 Entering Passive Mode");
        goto cleanup;
    }

/* Extrai da resposta 227 o IP do servidor de dados e o porto calculado a partir dos dois últimos números. */
    if (parse_pasv_reply(reply, &passive_ip, &passive_port) != 0) {
        phase_error(phase, "não foi possível interpretar o endereço/porto da resposta 227");
        goto cleanup;
    }

/* Converte o IP passivo para texto, apenas para apresentar ao utilizador. */
    {
        char passive_address_text[INET_ADDRSTRLEN];
        if (inet_ntop(AF_INET, &passive_ip, passive_address_text, sizeof(passive_address_text)) != NULL) {
            printf("Ligação de dados passiva: %s:%hu\n", passive_address_text, passive_port);
        }
    }

/* Abre a segunda ligação TCP, agora para a transferência do ficheiro. */
    phase = "estabelecimento da ligação TCP de dados";
/* Ao contrário da ligação de controlo (porto 21), esta ligação usa o porto dinâmico anunciado no PASV. */
    data_socket = connect_ipv4(passive_ip, passive_port);
    if (data_socket < 0) {
        perror("Ligação TCP de dados em modo passivo");
        phase_error(phase, "não foi possível ligar ao endereço/porto indicado pelo PASV");
        goto cleanup;
    }

/* Pede o ficheiro através do comando FTP RETR (retrieve/obter). */
    phase = "pedido de transferência (RETR)";
/* Envia RETR com o nome do ficheiro e lê a resposta preliminar. */
    if (send_ftp_command(control_socket, "RETR", url.filename, false) != 0 ||
        read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0 ||
/* 125 ou 150 indicam que o servidor aceitou/iniciou a abertura da ligação de dados para a transferência. */
        (reply_code != 125 && reply_code != 150)) {
        snprintf(parse_error, sizeof(parse_error), "RETR não foi aceite; resposta recebida: %d (esperada 125 ou 150)", reply_code);
        phase_error(phase, parse_error);
        goto cleanup;
    }

/* A transferência propriamente dita ocorre agora no socket de dados, não na ligação de controlo. */
    phase = "receção e gravação dos dados";
/* Cria primeiro um ficheiro temporário em modo wb: escrita binária, criando/truncando o temporário. */
    output_file = fopen(temporary_filename, "wb");
    if (output_file == NULL) {
        perror("Não foi possível criar o ficheiro temporário local");
        phase_error(phase, "não foi possível criar o ficheiro no diretório de trabalho atual");
        goto cleanup;
    }
/* Regista que o temporário existe, para o apagar se a transferência falhar. */
    temporary_file_created = true;

/* Lê repetidamente até o servidor fechar a ligação de dados (recv devolve zero). TCP é um fluxo de bytes, não mensagens. */
    for (;;) {
/* recv tenta receber até 64 KiB; pode devolver menos, mais tarde volta a ser chamado. */
        ssize_t received = recv(data_socket, data_buffer, sizeof(data_buffer), 0);

/* Zero significa fim do fluxo: o outro extremo encerrou ordenadamente a ligação de dados. */
        if (received == 0) break;

/* Um valor negativo significa erro de receção. */
        if (received < 0) {
/* Se recv foi interrompido por um sinal (EINTR), tenta novamente. */
            if (errno == EINTR) continue;
            perror("recv (ligação de dados)");
            phase_error(phase, "erro durante a receção dos dados FTP");
            goto cleanup;
        }

/* Escreve no ficheiro exatamente os bytes recebidos; fwrite pode ser verificado para detetar escrita incompleta. */
        if (fwrite(data_buffer, 1, (size_t)received, output_file) !=
            (size_t)received) {
            perror("fwrite");
            phase_error(phase, "erro ao escrever os dados no ficheiro local");
            goto cleanup;
        }
/* Atualiza o total de bytes realmente recebidos. */
        total_bytes += (uint64_t)received;
    }

/* Fecha a ligação TCP de dados depois de receber EOF. */
    if (close(data_socket) < 0) {
        data_socket = -1;
        perror("close (ligação de dados)");
        phase_error(phase, "erro ao fechar a ligação de dados");
        goto cleanup;
    }
/* Marca o descritor como fechado para a limpeza não o fechar novamente. */
    data_socket = -1;

/* Força a passagem dos dados que ainda possam estar em buffer da biblioteca para o ficheiro. */
    if (fflush(output_file) != 0) {
        perror("fflush");
        phase_error(phase, "erro ao finalizar a gravação do ficheiro local");
        goto cleanup;
    }
/* Fecha o ficheiro e verifica se houve erro ao finalizar a escrita. */
    if (fclose(output_file) != 0) {
        output_file = NULL;
        perror("fclose");
        phase_error(phase, "erro ao fechar o ficheiro local");
        goto cleanup;
    }
    output_file = NULL;

/* Depois do fim da ligação de dados, lê a resposta final do canal de controlo. */
    phase = "confirmação final da transferência FTP";
/* 226 (ou 250) confirma que o servidor concluiu com sucesso a operação FTP. */
    if (read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0 || (reply_code != 226 && reply_code != 250)) {
        snprintf(parse_error, sizeof(parse_error), "era esperada a resposta final 226 ou 250; recebida %d", reply_code);
        phase_error(phase, parse_error);
        goto cleanup;
    }

/* Se o servidor informou SIZE e o modo é binário, compara o tamanho esperado com os bytes recebidos. Em ASCII, a representação pode alterar o número de bytes. */
    if (expected_size_known && url.transfer_type == 'I' && total_bytes != expected_bytes) {
        snprintf(parse_error, sizeof(parse_error), "tamanho recebido (%" PRIu64 " bytes) diferente do SIZE (%" PRIu64 " bytes)", total_bytes, expected_bytes);
        phase_error("validação do tamanho transferido", parse_error);
        goto cleanup;
    }

/* Só depois de confirmar a transferência, renomeia o temporário para o nome final. O rename no mesmo diretório evita deixar um ficheiro final parcial. */
    if (rename(temporary_filename, local_filename) != 0) {
        perror("rename (ficheiro temporário para nome final)");
        phase_error("gravação do ficheiro local", "não foi possível colocar o ficheiro no nome final");
        goto cleanup;
    }
/* O temporário já passou a ficheiro definitivo; a limpeza não o deve apagar. */
    temporary_file_created = false;
/* Marca a transferência como concluída. */
    transfer_completed = true;
/* Apresenta a mensagem de sucesso. */
    printf("\nTransferência concluída com sucesso.\n");
/* Mostra o total de bytes recebidos. */
    printf("Bytes recebidos: %" PRIu64 "\n", total_bytes);
/* Indica o nome do ficheiro guardado no diretório de trabalho atual. */
    printf("Ficheiro guardado em: %s\n", local_filename);
/* Altera o código de saída para sucesso (0). */
    exit_status = EXIT_SUCCESS;

/* Ponto comum de limpeza: todos os caminhos de erro que usaram goto cleanup passam por aqui para libertar recursos. */
cleanup:
/* Fecha o ficheiro se ainda estiver aberto. */
    if (output_file != NULL) fclose(output_file);
/* Fecha a ligação de dados se ainda estiver aberta. */
    if (data_socket >= 0) close(data_socket);

/* Se a transferência não terminou e existia temporário, remove-o para não deixar um ficheiro incompleto. */
    if (!transfer_completed && temporary_file_created) {
        if (unlink(temporary_filename) == 0) fprintf(stderr, "Ficheiro parcial removido: %s\n", temporary_filename);
    }

/* Tenta enviar QUIT e ler a resposta de despedida antes de fechar a ligação de controlo. */
    if (control_socket >= 0 && control_input != NULL) best_effort_quit(control_socket, control_input);

/* Fecha o fluxo FILE* associado ao descritor duplicado. */
    if (control_input != NULL) fclose(control_input);
/* Fecha o descritor original do socket de controlo. */
    if (control_socket >= 0) close(control_socket);

/* Liberta todas as strings e diretórios extraídos do URL. */
    free_ftp_url(&url);
/* Devolve EXIT_SUCCESS (0) ou EXIT_FAILURE (valor diferente de zero). */
    return exit_status;
}



