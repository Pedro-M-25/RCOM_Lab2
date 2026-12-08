/*
 * Redes de Computadores - Trabalho Laboratorial 2
 * Parte 1 - Development of the FTP Download Application
 *
 * Cliente FTP simples (RFC 959), com URLs no formato (RFC 1738):
 *   ftp://[user:password@]host/url-path
 *
 * Funcionalidades implementadas:
 *   - Resolução IPv4 do nome do servidor com gethostbyname().
 *   - Ligação TCP de controlo ao porto FTP 21.
 *   - Autenticação USER/PASS (anonymous/anonymous@ por omissão).
 *   - Interpretação dos componentes do url-path: CWD sequenciais, TYPE e RETR.
 *   - SIZE informativo (quando suportado pelo servidor), como no exemplo do guião.
 *   - Suporte de ;type=a/i; sem sufixo usa TYPE I, como no guião do laboratório.
 *   - Transferência em modo passivo (PASV), com uma segunda ligação TCP.
 *   - Gravação do ficheiro no diretório de trabalho atual.
 *   - Tratamento de respostas FTP simples e multilinha e indicação da fase
 *     em que ocorre uma falha.
 *
 * Compilação em Linux:
 *   gcc -Wall -Wextra -Wpedantic -std=c11 -O2 ftp_download.c -o download
 *
 * Utilização:
 *   ./download ftp://ftp.netlab.fe.up.pt/pub/teste.txt
 *   ./download ftp://rcom:rcom@ftp.netlab.fe.up.pt/var/ftp/pub/teste.txt
 *
 * Nota: o ficheiro local é gravado com o nome do último componente do URL,
 * no diretório de trabalho atual (CWD). Se já existir, é substituído.
 */

#define _POSIX_C_SOURCE 200809L

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <netdb.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#define FTP_CONTROL_PORT 21
#define FTP_REPLY_BUFFER 16384
#define FTP_COMMAND_MAX 8192
#define DATA_BUFFER_SIZE 65536

struct ftp_url {
    char *host;
    char *username;
    char *password;
    char **directories;
    size_t directory_count;
    char *filename;
    char transfer_type; /* 'I' (binário) ou 'A' (ASCII); por omissão, 'I'. */
};

static void free_ftp_url(struct ftp_url *url)
{
    size_t i;

    if (url == NULL)
        return;

    free(url->host);
    free(url->username);
    free(url->password);
    for (i = 0; i < url->directory_count; ++i)
        free(url->directories[i]);
    free(url->directories);
    free(url->filename);
    memset(url, 0, sizeof(*url));
}

static int is_hex_digit(char c)
{
    return isdigit((unsigned char)c) ||
           (c >= 'a' && c <= 'f') ||
           (c >= 'A' && c <= 'F');
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    return c - 'A' + 10;
}

/* Decodifica %HH sem converter '+' em espaço. */
static char *decode_url_component(const char *source, size_t length)
{
    char *decoded;
    size_t i;
    size_t out = 0;

    decoded = malloc(length + 1);
    if (decoded == NULL)
        return NULL;

    for (i = 0; i < length; ++i) {
        unsigned char value = (unsigned char)source[i];

        if (source[i] == '%') {
            if (i + 2 >= length ||
                !is_hex_digit(source[i + 1]) ||
                !is_hex_digit(source[i + 2])) {
                free(decoded);
                return NULL;
            }
            value = (unsigned char)((hex_value(source[i + 1]) << 4) |
                                    hex_value(source[i + 2]));
            i += 2;
        }

        /* NUL e caracteres de controlo não podem integrar comandos FTP. */
        if (value == '\0' || value == '\r' || value == '\n' || value < 0x20) {
            free(decoded);
            return NULL;
        }

        decoded[out++] = (char)value;
    }

    decoded[out] = '\0';
    return decoded;
}

static int append_directory(struct ftp_url *url, char *directory)
{
    char **new_directories;

    new_directories = realloc(url->directories,
                              (url->directory_count + 1) * sizeof(char *));
    if (new_directories == NULL)
        return -1;

    url->directories = new_directories;
    url->directories[url->directory_count++] = directory;
    return 0;
}

/*
 * Interpreta a sintaxe usada no guião:
 *   ftp://[user:password@]host/<url-path>
 * Os componentes de diretório tornam-se comandos CWD. O componente final é
 * o nome do ficheiro. Também reconhece o sufixo RFC 1738 ;type=a/i.
 * O tipo d (listagem de diretório) fica fora do caso de uso: um único ficheiro.
 * Sem sufixo, usa TYPE I, conforme o exemplo binário do guião do laboratório.
 */
static int parse_ftp_url(const char *text, struct ftp_url *url,
                         char *error, size_t error_size)
{
    const char *authority;
    const char *path_separator;
    const char *path;
    char *authority_copy = NULL;
    char *host_part;
    char *at_sign;
    char *colon;
    const char *component;

    memset(url, 0, sizeof(*url));
    url->transfer_type = 'I';

    if (text == NULL || strncasecmp(text, "ftp://", 6) != 0) {
        snprintf(error, error_size, "o URL tem de começar por ftp://");
        return -1;
    }

    authority = text + 6;
    path_separator = strchr(authority, '/');
    if (path_separator == NULL) {
        snprintf(error, error_size, "falta / e o caminho do ficheiro no URL");
        return -1;
    }

    if (path_separator == authority) {
        snprintf(error, error_size, "nome do servidor em falta no URL");
        return -1;
    }

    authority_copy = strndup(authority, (size_t)(path_separator - authority));
    if (authority_copy == NULL) {
        snprintf(error, error_size, "memória insuficiente ao interpretar o URL");
        return -1;
    }

    at_sign = strchr(authority_copy, '@');
    if (at_sign != NULL) {
        *at_sign = '\0';
        colon = strchr(authority_copy, ':');
        if (colon == NULL) {
            snprintf(error, error_size,
                     "as credenciais devem ter o formato user:password@");
            free(authority_copy);
            return -1;
        }
        *colon = '\0';

        url->username = decode_url_component(authority_copy,
                                               strlen(authority_copy));
        url->password = decode_url_component(colon + 1, strlen(colon + 1));
        host_part = at_sign + 1;

        if (url->username == NULL || url->password == NULL ||
            url->username[0] == '\0' || host_part[0] == '\0') {
            snprintf(error, error_size, "credenciais ou nome do servidor inválidos");
            free(authority_copy);
            free_ftp_url(url);
            return -1;
        }
    } else {
        url->username = strdup("anonymous");
        url->password = strdup("anonymous@");
        host_part = authority_copy;
    }

    /* O guião fornece host sem porto explícito; o cliente usa TCP/21. */
    if (host_part[0] == '\0' || strchr(host_part, ':') != NULL ||
        strchr(host_part, ' ') != NULL) {
        snprintf(error, error_size,
                 "nome do servidor inválido (este cliente usa o porto FTP 21)");
        free(authority_copy);
        free_ftp_url(url);
        return -1;
    }

    url->host = strdup(host_part);
    free(authority_copy);
    authority_copy = NULL;
    if (url->host == NULL || url->username == NULL || url->password == NULL) {
        snprintf(error, error_size, "memória insuficiente ao interpretar o URL");
        free_ftp_url(url);
        return -1;
    }

    path = path_separator + 1;
    if (path[0] == '\0') {
        snprintf(error, error_size, "o URL não identifica um ficheiro");
        free_ftp_url(url);
        return -1;
    }

    component = path;
    for (;;) {
        const char *separator = strchr(component, '/');
        size_t component_length = separator != NULL
                                      ? (size_t)(separator - component)
                                      : strlen(component);

        if (separator == NULL) {
            const char *type_marker = strstr(component, ";type=");

            if (type_marker != NULL) {
                char type_code;

                /* O marcador ;type= tem de terminar o último componente. */
                if (type_marker[6] == '\0' || type_marker[7] != '\0') {
                    snprintf(error, error_size,
                             "sufixo FTP inválido: use ;type=a ou ;type=i");
                    free_ftp_url(url);
                    return -1;
                }

                type_code = (char)toupper((unsigned char)type_marker[6]);
                if (type_code == 'D') {
                    snprintf(error, error_size,
                             ";type=d representa uma listagem de diretório, não um único ficheiro");
                    free_ftp_url(url);
                    return -1;
                }
                if (type_code != 'A' && type_code != 'I') {
                    snprintf(error, error_size,
                             "tipo FTP inválido: só são suportados ;type=a e ;type=i");
                    free_ftp_url(url);
                    return -1;
                }

                url->transfer_type = type_code;
                component_length = (size_t)(type_marker - component);
            } else if (memchr(component, ';', component_length) != NULL) {
                snprintf(error, error_size,
                         "o carácter ';' no nome deve ser codificado como %%3B (ou usar ;type=a/i)");
                free_ftp_url(url);
                return -1;
            }
        } else if (memchr(component, ';', component_length) != NULL) {
            snprintf(error, error_size,
                     "o carácter ';' num diretório deve ser codificado como %%3B");
            free_ftp_url(url);
            return -1;
        }

        {
            char *decoded = decode_url_component(component, component_length);

            if (decoded == NULL) {
                snprintf(error, error_size,
                         "caminho inválido: sequência %%HH mal formada ou carácter de controlo");
                free_ftp_url(url);
                return -1;
            }

            if (separator == NULL) {
                url->filename = decoded;
                break;
            }

            if (append_directory(url, decoded) != 0) {
                free(decoded);
                snprintf(error, error_size,
                         "memória insuficiente ao interpretar o caminho");
                free_ftp_url(url);
                return -1;
            }
        }

        component = separator + 1;
    }

    if (url->filename == NULL || url->filename[0] == '\0' ||
        strcmp(url->filename, ".") == 0 ||
        strcmp(url->filename, "..") == 0 ||
        strchr(url->filename, '/') != NULL ||
        strchr(url->filename, '\\') != NULL) {
        snprintf(error, error_size, "o último componente do URL não é um nome de ficheiro válido");
        free_ftp_url(url);
        return -1;
    }

    return 0;
}

static int send_all(int socket_fd, const char *buffer, size_t length)
{
    size_t sent = 0;

    while (sent < length) {
        ssize_t result = send(socket_fd, buffer + sent, length - sent,
#ifdef MSG_NOSIGNAL
                              MSG_NOSIGNAL
#else
                              0
#endif
        );

        if (result < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (result == 0) {
            errno = EPIPE;
            return -1;
        }
        sent += (size_t)result;
    }

    return 0;
}

static int send_ftp_command(int socket_fd, const char *command,
                            const char *argument, bool hide_argument)
{
    char *line;
    size_t needed;
    int result;

    needed = strlen(command) + (argument != NULL ? strlen(argument) : 0) + 3;
    if (needed > FTP_COMMAND_MAX) {
        fprintf(stderr, "Comando FTP demasiado longo.\n");
        return -1;
    }

    line = malloc(needed + 1);
    if (line == NULL) {
        fprintf(stderr, "Memória insuficiente ao preparar comando FTP.\n");
        return -1;
    }

    if (argument != NULL)
        snprintf(line, needed + 1, "%s %s\r\n", command, argument);
    else
        snprintf(line, needed + 1, "%s\r\n", command);

    if (argument != NULL && hide_argument)
        printf("> %s [credencial ocultada]\n", command);
    else if (argument != NULL)
        printf("> %s %s\n", command, argument);
    else
        printf("> %s\n", command);
    fflush(stdout);

    result = send_all(socket_fd, line, strlen(line));
    free(line);
    return result;
}

/* Lê uma resposta FTP completa, incluindo respostas multilinha (xyz- ... xyz ). */
static int read_ftp_reply(FILE *control_input, int *reply_code,
                          char *reply_text, size_t reply_text_size)
{
    char *line = NULL;
    size_t line_capacity = 0;
    ssize_t line_length;
    int code = 0;
    char terminator;
    bool first_line = true;

    if (reply_text_size > 0)
        reply_text[0] = '\0';

    for (;;) {
        line_length = getline(&line, &line_capacity, control_input);
        if (line_length < 0) {
            if (ferror(control_input))
                perror("Erro ao ler resposta FTP");
            else
                fprintf(stderr, "O servidor fechou a ligação de controlo inesperadamente.\n");
            free(line);
            return -1;
        }

        printf("< %s", line);
        if (line_length == 0 || line[line_length - 1] != '\n')
            putchar('\n');

        if (reply_text_size > 0) {
            size_t current = strlen(reply_text);
            size_t available = reply_text_size - current - 1;
            if (available > 0) {
                size_t copy_length = (size_t)line_length < available
                                         ? (size_t)line_length
                                         : available;
                memcpy(reply_text + current, line, copy_length);
                reply_text[current + copy_length] = '\0';
            }
        }

        if (first_line) {
            if (line_length < 4 ||
                !isdigit((unsigned char)line[0]) ||
                !isdigit((unsigned char)line[1]) ||
                !isdigit((unsigned char)line[2]) ||
                (line[3] != ' ' && line[3] != '-')) {
                fprintf(stderr, "Resposta FTP mal formada.\n");
                free(line);
                return -1;
            }

            code = (line[0] - '0') * 100 +
                   (line[1] - '0') * 10 +
                   (line[2] - '0');
            terminator = line[3];
            first_line = false;

            if (terminator == ' ') {
                *reply_code = code;
                free(line);
                return 0;
            }
        } else if (line_length >= 4 &&
                   line[0] == (char)('0' + code / 100) &&
                   line[1] == (char)('0' + (code / 10) % 10) &&
                   line[2] == (char)('0' + code % 10) &&
                   line[3] == ' ') {
            *reply_code = code;
            free(line);
            return 0;
        }
    }
}

/* Interpreta a resposta RFC 3659: 213 <tamanho-em-octetos>. */
static int parse_size_reply(const char *reply, uint64_t *file_size)
{
    const char *number;
    char *end = NULL;
    uintmax_t value;

    if (reply == NULL || strncmp(reply, "213 ", 4) != 0)
        return -1;

    number = reply + 4;
    errno = 0;
    value = strtoumax(number, &end, 10);
    if (errno != 0 || end == number || value > UINT64_MAX)
        return -1;

    while (*end == ' ' || *end == '\t')
        ++end;
    if (*end != '\r' && *end != '\n' && *end != '\0')
        return -1;

    *file_size = (uint64_t)value;
    return 0;
}

static int connect_ipv4(struct in_addr address, unsigned short port)
{
    int socket_fd;
    struct sockaddr_in server_address;

    socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_fd < 0)
        return -1;

    memset(&server_address, 0, sizeof(server_address));
    server_address.sin_family = AF_INET;
    server_address.sin_addr = address;
    server_address.sin_port = htons(port);

    if (connect(socket_fd, (struct sockaddr *)&server_address,
                sizeof(server_address)) < 0) {
        int saved_errno = errno;
        close(socket_fd);
        errno = saved_errno;
        return -1;
    }

    return socket_fd;
}

/* Resolução DNS IPv4 intencionalmente feita com gethostbyname(), como no guião. */
static int connect_control_server(const char *hostname, struct in_addr *server_ip)
{
    struct hostent *host_entry;
    char address_text[INET_ADDRSTRLEN];
    char **address_item;
    int last_errno = ECONNREFUSED;

    host_entry = gethostbyname(hostname);
    if (host_entry == NULL) {
        fprintf(stderr, "gethostbyname(%s) falhou; verifique a resolução DNS.\n", hostname);
        return -1;
    }

    if (host_entry->h_addrtype != AF_INET ||
        host_entry->h_length != (int)sizeof(struct in_addr)) {
        fprintf(stderr, "O servidor não disponibilizou um endereço IPv4.\n");
        return -1;
    }

    for (address_item = host_entry->h_addr_list;
         address_item != NULL && *address_item != NULL;
         ++address_item) {
        struct in_addr current_address;
        int socket_fd;

        memcpy(&current_address, *address_item, sizeof(current_address));
        if (inet_ntop(AF_INET, &current_address, address_text,
                      sizeof(address_text)) != NULL)
            printf("Endereço IPv4 de %s: %s\n", hostname, address_text);

        socket_fd = connect_ipv4(current_address, FTP_CONTROL_PORT);
        if (socket_fd >= 0) {
            *server_ip = current_address;
            return socket_fd;
        }
        last_errno = errno;
    }

    errno = last_errno;
    perror("Ligação TCP de controlo (porto 21)");
    return -1;
}

static int parse_pasv_reply(const char *reply, struct in_addr *data_ip,
                            unsigned short *data_port)
{
    const char *opening_parenthesis = strchr(reply, '(');
    unsigned int h1, h2, h3, h4, p1, p2;
    int consumed = 0;
    char address_text[INET_ADDRSTRLEN];
    unsigned int port_value;

    if (opening_parenthesis == NULL ||
        sscanf(opening_parenthesis + 1, "%u,%u,%u,%u,%u,%u%n",
               &h1, &h2, &h3, &h4, &p1, &p2, &consumed) != 6 ||
        opening_parenthesis[1 + consumed] != ')') {
        return -1;
    }

    if (h1 > 255 || h2 > 255 || h3 > 255 || h4 > 255 ||
        p1 > 255 || p2 > 255) {
        return -1;
    }

    port_value = p1 * 256U + p2;
    if (port_value == 0 || port_value > 65535U)
        return -1;

    snprintf(address_text, sizeof(address_text), "%u.%u.%u.%u",
             h1, h2, h3, h4);
    if (inet_pton(AF_INET, address_text, data_ip) != 1)
        return -1;

    *data_port = (unsigned short)port_value;
    return 0;
}

static void best_effort_quit(int control_socket, FILE *control_input)
{
    char reply[FTP_REPLY_BUFFER];
    int code;

    if (control_socket < 0 || control_input == NULL)
        return;

    if (send_ftp_command(control_socket, "QUIT", NULL, false) == 0)
        (void)read_ftp_reply(control_input, &code, reply, sizeof(reply));
}

static void phase_error(const char *phase, const char *detail)
{
    fprintf(stderr, "\nFALHA na fase [%s]: %s\n", phase, detail);
}

int main(int argc, char *argv[])
{
    struct ftp_url url;
    struct in_addr control_server_ip;
    struct in_addr passive_ip;
    unsigned short passive_port = 0;
    int control_socket = -1;
    int data_socket = -1;
    FILE *control_input = NULL;
    FILE *output_file = NULL;
    char reply[FTP_REPLY_BUFFER];
    char parse_error[256];
    char local_filename[FTP_COMMAND_MAX];
    char temporary_filename[FTP_COMMAND_MAX + 64];
    char data_buffer[DATA_BUFFER_SIZE];
    int reply_code = 0;
    size_t i;
    uint64_t total_bytes = 0;
    uint64_t expected_bytes = 0;
    bool expected_size_known = false;
    bool temporary_file_created = false;
    bool transfer_completed = false;
    const char *phase = "interpretação do URL";
    int exit_status = EXIT_FAILURE;

    memset(&url, 0, sizeof(url));

    if (argc != 2) {
        fprintf(stderr,
                "Utilização: %s ftp://[user:password@]host/caminho/ficheiro\n",
                argv[0]);
        return EXIT_FAILURE;
    }

    if (parse_ftp_url(argv[1], &url, parse_error, sizeof(parse_error)) != 0) {
        phase_error(phase, parse_error);
        return EXIT_FAILURE;
    }

    if (snprintf(local_filename, sizeof(local_filename), "%s",
                 url.filename) >= (int)sizeof(local_filename)) {
        phase_error("preparação do ficheiro local", "nome do ficheiro demasiado longo");
        free_ftp_url(&url);
        return EXIT_FAILURE;
    }
    if (snprintf(temporary_filename, sizeof(temporary_filename),
                 ".%s.part.%ld", local_filename, (long)getpid()) >=
        (int)sizeof(temporary_filename)) {
        phase_error("preparação do ficheiro local", "nome temporário demasiado longo");
        free_ftp_url(&url);
        return EXIT_FAILURE;
    }

    printf("Servidor FTP: %s\n", url.host);
    printf("Utilizador: %s\n", url.username);
    printf("Ficheiro local: %s (diretório de trabalho atual)\n", local_filename);

    phase = "resolução DNS e ligação TCP de controlo";
    control_socket = connect_control_server(url.host, &control_server_ip);
    if (control_socket < 0) {
        phase_error(phase, "não foi possível estabelecer a ligação TCP ao servidor");
        goto cleanup;
    }

    control_input = fdopen(dup(control_socket), "r");
    if (control_input == NULL) {
        perror("fdopen");
        phase_error(phase, "não foi possível preparar a leitura das respostas FTP");
        goto cleanup;
    }

    phase = "resposta inicial do servidor FTP";
    if (read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0) {
        phase_error(phase, "não foi possível ler a resposta inicial do servidor");
        goto cleanup;
    }
    if (reply_code == 120) {
        /* 120: serviço não disponível de imediato; aguardar a resposta 220. */
        if (read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0) {
            phase_error(phase, "não foi possível ler a resposta 220 após a resposta 120");
            goto cleanup;
        }
    }
    if (reply_code != 220) {
        phase_error(phase, "era esperada a resposta FTP 220 Service ready");
        goto cleanup;
    }

    phase = "autenticação FTP (USER/PASS)";
    if (send_ftp_command(control_socket, "USER", url.username, false) != 0 ||
        read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0) {
        phase_error(phase, "erro ao trocar comandos/respostas USER");
        goto cleanup;
    }

    if (reply_code == 331) {
        if (send_ftp_command(control_socket, "PASS", url.password, true) != 0 ||
            read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0 ||
            reply_code != 230) {
            phase_error(phase, "autenticação recusada (era esperada a resposta 230)");
            goto cleanup;
        }
    } else if (reply_code != 230) {
        snprintf(parse_error, sizeof(parse_error),
                 "USER devolveu %d; eram esperadas as respostas 230 ou 331",
                 reply_code);
        phase_error(phase, parse_error);
        goto cleanup;
    }

    phase = "alteração do diretório remoto (CWD)";
    for (i = 0; i < url.directory_count; ++i) {
        if (send_ftp_command(control_socket, "CWD", url.directories[i], false) != 0 ||
            read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0 ||
            reply_code != 250) {
            snprintf(parse_error, sizeof(parse_error),
                     "não foi possível executar CWD para o componente %zu",
                     i + 1);
            phase_error(phase, parse_error);
            goto cleanup;
        }
    }

    phase = "seleção do tipo de transferência";
    {
        char type_argument[2] = { url.transfer_type, '\0' };

        if (send_ftp_command(control_socket, "TYPE", type_argument, false) != 0 ||
            read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0 ||
            reply_code != 200) {
            phase_error(phase, "o servidor não aceitou o tipo de transferência solicitado");
            goto cleanup;
        }
    }

    /* SIZE é apresentado no exemplo da página 44 do guião. É informativo:
       alguns servidores não implementam esta extensão (RFC 3659), pelo que
       uma resposta diferente de 213 não impede o download por RETR. */
    phase = "consulta informativa do tamanho remoto (SIZE)";
    if (send_ftp_command(control_socket, "SIZE", url.filename, false) != 0 ||
        read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0) {
        phase_error(phase, "erro ao consultar o tamanho remoto do ficheiro");
        goto cleanup;
    }
    if (reply_code == 213) {
        if (parse_size_reply(reply, &expected_bytes) != 0) {
            phase_error(phase, "resposta 213 do comando SIZE mal formada");
            goto cleanup;
        }
        expected_size_known = true;
        printf("Tamanho indicado pelo servidor: %" PRIu64 " bytes\n",
               expected_bytes);
    } else {
        printf("Aviso: SIZE não disponível (resposta FTP %d); o download vai continuar.\n",
               reply_code);
    }

    phase = "negociação do modo passivo (PASV)";
    if (send_ftp_command(control_socket, "PASV", NULL, false) != 0 ||
        read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0 ||
        reply_code != 227) {
        phase_error(phase, "era esperada a resposta 227 Entering Passive Mode");
        goto cleanup;
    }

    if (parse_pasv_reply(reply, &passive_ip, &passive_port) != 0) {
        phase_error(phase, "não foi possível interpretar o endereço/porto da resposta 227");
        goto cleanup;
    }

    {
        char passive_address_text[INET_ADDRSTRLEN];
        if (inet_ntop(AF_INET, &passive_ip, passive_address_text,
                      sizeof(passive_address_text)) != NULL) {
            printf("Ligação de dados passiva: %s:%hu\n",
                   passive_address_text, passive_port);
        }
    }

    phase = "estabelecimento da ligação TCP de dados";
    data_socket = connect_ipv4(passive_ip, passive_port);
    if (data_socket < 0) {
        perror("Ligação TCP de dados em modo passivo");
        phase_error(phase, "não foi possível ligar ao endereço/porto indicado pelo PASV");
        goto cleanup;
    }

    phase = "pedido de transferência (RETR)";
    if (send_ftp_command(control_socket, "RETR", url.filename, false) != 0 ||
        read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0 ||
        (reply_code != 125 && reply_code != 150)) {
        snprintf(parse_error, sizeof(parse_error),
                 "RETR não foi aceite; resposta recebida: %d (esperada 125 ou 150)",
                 reply_code);
        phase_error(phase, parse_error);
        goto cleanup;
    }

    phase = "receção e gravação dos dados";
    output_file = fopen(temporary_filename, "wb");
    if (output_file == NULL) {
        perror("Não foi possível criar o ficheiro temporário local");
        phase_error(phase, "não foi possível criar o ficheiro no diretório de trabalho atual");
        goto cleanup;
    }
    temporary_file_created = true;

    for (;;) {
        ssize_t received = recv(data_socket, data_buffer, sizeof(data_buffer), 0);

        if (received == 0)
            break;
        if (received < 0) {
            if (errno == EINTR)
                continue;
            perror("recv (ligação de dados)");
            phase_error(phase, "erro durante a receção dos dados FTP");
            goto cleanup;
        }

        if (fwrite(data_buffer, 1, (size_t)received, output_file) !=
            (size_t)received) {
            perror("fwrite");
            phase_error(phase, "erro ao escrever os dados no ficheiro local");
            goto cleanup;
        }
        total_bytes += (uint64_t)received;
    }

    if (close(data_socket) < 0) {
        data_socket = -1;
        perror("close (ligação de dados)");
        phase_error(phase, "erro ao fechar a ligação de dados");
        goto cleanup;
    }
    data_socket = -1;

    if (fflush(output_file) != 0) {
        perror("fflush");
        phase_error(phase, "erro ao finalizar a gravação do ficheiro local");
        goto cleanup;
    }
    if (fclose(output_file) != 0) {
        output_file = NULL;
        perror("fclose");
        phase_error(phase, "erro ao fechar o ficheiro local");
        goto cleanup;
    }
    output_file = NULL;

    phase = "confirmação final da transferência FTP";
    if (read_ftp_reply(control_input, &reply_code, reply, sizeof(reply)) != 0 ||
        (reply_code != 226 && reply_code != 250)) {
        snprintf(parse_error, sizeof(parse_error),
                 "era esperada a resposta final 226 ou 250; recebida %d",
                 reply_code);
        phase_error(phase, parse_error);
        goto cleanup;
    }

    if (expected_size_known && url.transfer_type == 'I' &&
        total_bytes != expected_bytes) {
        snprintf(parse_error, sizeof(parse_error),
                 "tamanho recebido (%" PRIu64 " bytes) diferente do SIZE (%" PRIu64 " bytes)",
                 total_bytes, expected_bytes);
        phase_error("validação do tamanho transferido", parse_error);
        goto cleanup;
    }

    if (rename(temporary_filename, local_filename) != 0) {
        perror("rename (ficheiro temporário para nome final)");
        phase_error("gravação do ficheiro local",
                    "não foi possível colocar o ficheiro no nome final");
        goto cleanup;
    }
    temporary_file_created = false;
    transfer_completed = true;
    printf("\nTransferência concluída com sucesso.\n");
    printf("Bytes recebidos: %" PRIu64 "\n", total_bytes);
    printf("Ficheiro guardado em: %s\n", local_filename);
    exit_status = EXIT_SUCCESS;

cleanup:
    if (output_file != NULL)
        fclose(output_file);
    if (data_socket >= 0)
        close(data_socket);

    if (!transfer_completed && temporary_file_created) {
        if (unlink(temporary_filename) == 0)
            fprintf(stderr, "Ficheiro parcial removido: %s\n", temporary_filename);
    }

    if (control_socket >= 0 && control_input != NULL)
        best_effort_quit(control_socket, control_input);

    if (control_input != NULL)
        fclose(control_input);
    if (control_socket >= 0)
        close(control_socket);

    free_ftp_url(&url);
    return exit_status;
}
