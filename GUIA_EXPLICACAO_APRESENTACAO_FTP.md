# Explicação da aplicação FTP de download

Este documento acompanha `download_app_FTP_comentado.c` e explica a implementação original `download_app_FTP.c`, fornecida no ZIP do laboratório.

A aplicação foi pensada para o caso de uso indicado no guião: receber um URL FTP, ligar ao servidor, autenticar, mudar para o diretório remoto indicado, selecionar modo passivo, descarregar **um único ficheiro** e guardá-lo no diretório de trabalho atual. Em caso de erro, indica a fase em que falhou.

A implementação segue o protocolo FTP (RFC 959) e a estrutura de URL FTP indicada no guião (RFC 1738). Os exemplos de sockets TCP e resolução DNS fornecidos nas aulas (`clientTCP.c` e `getip.c`) ajudam a compreender as chamadas utilizadas.

---

## 1. Ideia geral: o que a aplicação faz

A aplicação é um **cliente FTP**. O utilizador fornece um URL, por exemplo:

```bash
./download ftp://ftp.netlab.fe.up.pt/pub/teste.txt
```

A aplicação interpreta esse URL e realiza, por ordem, as seguintes operações:

1. Valida e divide o URL em servidor, credenciais, diretórios e nome do ficheiro.
2. Se não forem indicadas credenciais, usa `anonymous` e `anonymous@`.
3. Resolve o nome do servidor para um endereço IPv4.
4. Abre uma ligação TCP de controlo ao porto 21.
5. Lê a mensagem inicial do servidor FTP.
6. Envia `USER` e, quando necessário, `PASS`.
7. Executa `CWD` para cada diretório remoto indicado no URL.
8. Escolhe o tipo de transferência com `TYPE I` (binário, por omissão) ou `TYPE A` (ASCII).
9. Tenta consultar o tamanho remoto com `SIZE`.
10. Envia `PASV` e interpreta o endereço IP e o porto da ligação de dados.
11. Abre uma **segunda ligação TCP**, desta vez para os dados.
12. Envia `RETR` para pedir o ficheiro.
13. Recebe os bytes pela ligação de dados e grava-os num ficheiro temporário.
14. Fecha a ligação de dados e lê a resposta final do servidor na ligação de controlo.
15. Se a transferência estiver completa e as validações passarem, renomeia o ficheiro temporário para o nome final.
16. Envia `QUIT`, fecha os sockets e liberta a memória.

A distinção essencial do FTP é que há **duas ligações TCP independentes**: uma para controlo e outra para dados. Os comandos e respostas FTP passam pela ligação de controlo; o conteúdo do ficheiro passa pela ligação de dados.

---

## 2. Exemplo concreto: interpretar o URL

Para o comando:

```text
ftp://ftp.netlab.fe.up.pt/pub/teste.txt
```

A função `parse_ftp_url()` produz, conceptualmente:

| Campo | Valor | Significado |
|---|---|---|
| `host` | `ftp.netlab.fe.up.pt` | Nome do servidor FTP |
| `username` | `anonymous` | Utilizador por omissão |
| `password` | `anonymous@` | Palavra-passe por omissão |
| `directories[0]` | `pub` | Diretório remoto a abrir com `CWD` |
| `directory_count` | `1` | Número de diretórios |
| `filename` | `teste.txt` | Ficheiro a pedir com `RETR` |
| `transfer_type` | `I` | Transferência binária por omissão |

Se o URL tiver credenciais, por exemplo:

```text
ftp://utilizador:palavra-passe@servidor/diretorio/ficheiro.bin
```

a aplicação extrai o utilizador e a palavra-passe a partir da parte anterior a `@`.

O caminho é dividido pelas barras. Os componentes intermédios são tratados como diretórios (comandos `CWD`) e o último componente como nome do ficheiro (comando `RETR`). O ficheiro local é guardado com esse último nome, no diretório onde o comando `./download` foi executado.

---

## 3. O protocolo FTP observado pela aplicação

A sequência típica, para o URL de exemplo, é semelhante a esta. As respostas concretas podem variar consoante o servidor:

| Ordem | Cliente envia | Servidor responde | Significado |
|---:|---|---|---|
| 1 | — | `220 ...` | Servidor pronto para iniciar uma sessão FTP |
| 2 | `USER anonymous` | `331 ...` | O servidor pede a palavra-passe |
| 3 | `PASS anonymous@` | `230 ...` | Autenticação bem-sucedida |
| 4 | `CWD pub` | `250 ...` | Mudança para o diretório `pub` concluída |
| 5 | `TYPE I` | `200 ...` | Tipo binário aceite |
| 6 | `SIZE teste.txt` | `213 6` (se suportado) | Tamanho remoto indicado em bytes |
| 7 | `PASV` | `227 (h1,h2,h3,h4,p1,p2)` | Servidor indica IP e porto para os dados |
| 8 | — | — | Cliente abre uma segunda ligação TCP para o IP/porto do PASV |
| 9 | `RETR teste.txt` | `150 ...` ou `125 ...` | Transferência aceite/iniciada |
| 10 | — | — | O conteúdo do ficheiro chega pela ligação TCP de dados |
| 11 | — | `226 ...` ou `250 ...` | Transferência concluída |
| 12 | `QUIT` | normalmente `221 ...` | Encerramento da sessão FTP |

### Códigos importantes para a apresentação

- **220** — serviço FTP pronto.
- **331** — nome de utilizador aceite; é necessária uma palavra-passe.
- **230** — autenticação concluída.
- **250** — ação sobre o diretório concluída com sucesso.
- **200** — comando `TYPE` aceite.
- **213** — resposta positiva a `SIZE`, com o tamanho do ficheiro.
- **227** — resposta a `PASV`, com o endpoint para a ligação de dados.
- **125/150** — resposta preliminar que indica que a transferência vai começar/está a ser aberta.
- **226/250** — conclusão positiva da operação de transferência.
- **221** — serviço a fechar a ligação de controlo após `QUIT`.

O guião usa uma sessão FTP passiva como exemplo e mostra a mesma lógica: `USER`, `PASS`, `CWD`, `TYPE I`, `SIZE`, `PASV`, ligação de dados, `RETR`, `226` e `QUIT`.

---

## 4. Como funciona o modo passivo (PASV)

Depois de enviar `PASV`, o cliente espera uma resposta parecida com:

```text
227 Entering Passive Mode (193,137,29,15,198,138)
```

Os seis números têm este significado:

- `193,137,29,15`: endereço IPv4 do servidor para a ligação de dados (`193.137.29.15`).
- `198,138`: dois bytes que codificam o porto TCP.

O porto é calculado pela fórmula:

\[
P = 256 \times p_1 + p_2
\]

Neste exemplo:

\[
P = 256 \times 198 + 138 = 50826
\]

O cliente abre então uma nova ligação TCP para `193.137.29.15:50826`.

No modo passivo, **é o cliente que inicia a ligação TCP de dados**. Isto é diferente do modo ativo, em que o servidor inicia a ligação de dados para o cliente.

A aplicação só implementa `PASV` (modo passivo clássico). Não implementa o modo ativo nem `EPSV`.

---

## 5. Explicação das funções do código

As linhas indicadas abaixo referem-se ao ficheiro original `download_app_FTP.c` fornecido no ZIP. O ficheiro `download_app_FTP_comentado.c` contém comentários diretamente junto dos blocos de código.

### 5.1. Includes e constantes — linhas 1–21

- `_POSIX_C_SOURCE 200809L` ativa declarações POSIX usadas no programa, como `getline()` e `strndup()`.
- Os `#include` dão acesso às funções de strings, memória, ficheiros, sockets, resolução de nomes, conversão IPv4 e tratamento de erros.
- `DATA_BUFFER_SIZE` define o bloco máximo passado a cada chamada de receção: 65536 bytes (64 KiB).
- `FTP_CONTROL_PORT` fixa o porto da ligação de controlo em TCP/21.
- `FTP_REPLY_BUFFER` define o espaço para guardar uma resposta FTP.
- `FTP_COMMAND_MAX` limita o tamanho de um comando FTP.

### 5.2. Estrutura `ftp_url` — linhas 23–31

Agrupa os dados interpretados a partir do URL: servidor, credenciais, lista de diretórios, nome do ficheiro e tipo de transferência. Em vez de manter o URL como uma única string, a aplicação separa os elementos de que precisa para executar os comandos FTP.

### 5.3. Libertação de memória — `free_ftp_url()` — linhas 33–47

A aplicação reserva memória dinamicamente para as strings e para o vetor de diretórios. Esta função liberta cada uma dessas reservas e limpa a estrutura. É importante chamá-la nos vários caminhos de saída para evitar fugas de memória.

### 5.4. Descodificação `%HH` — linhas 49–93

`is_hex_digit()` verifica se um carácter é hexadecimal e `hex_value()` converte-o para um valor entre 0 e 15.

`decode_url_component()` converte escapes percentuais do URL. Por exemplo, `%20` passa a espaço. Também rejeita NUL, CR, LF e caracteres de controlo. Isto é especialmente importante porque os comandos FTP são terminados por `\r\n`: aceitar CR/LF vindos do URL poderia permitir inserir comandos adicionais na ligação de controlo.

### 5.5. Vetor de diretórios — `append_directory()` — linhas 95–105

Usa `realloc()` para aumentar o vetor de ponteiros e acrescentar mais um diretório. Assim, um caminho com vários diretórios pode ser representado componente a componente.

### 5.6. Análise do URL — `parse_ftp_url()` — linhas 108–281

É uma das funções centrais. Faz as seguintes operações:

1. Inicializa a estrutura e define `I` como tipo binário por omissão.
2. Verifica o prefixo `ftp://`.
3. Separa a parte do servidor (`authority`) do caminho, encontrando a primeira `/`.
4. Procura credenciais opcionais no formato `user:password@host`.
5. Se não existirem credenciais, define `anonymous` e `anonymous@`.
6. Valida o nome do servidor. A implementação não aceita um porto personalizado no URL: usa sempre TCP/21.
7. Divide o caminho pelas barras: os componentes intermédios são diretórios e o último é o nome do ficheiro.
8. Aceita o sufixo opcional `;type=a` ou `;type=i` no último componente. Rejeita `;type=d`, porque a aplicação descarrega um ficheiro e não faz listagens de diretórios.
9. Descodifica os componentes com `decode_url_component()`.
10. Valida o último componente para garantir que existe um nome de ficheiro.

A função não abre sockets nem comunica com o servidor. Limita-se a validar e preparar os dados da operação.

### 5.7. Envio fiável de bytes — `send_all()` — linhas 283–307

Uma chamada a `send()` não garante que todos os bytes pedidos sejam enviados de uma só vez. Por isso, a função mantém um contador e volta a chamar `send()` até enviar o comprimento total.

Se a chamada for interrompida por um sinal (`EINTR`), tenta novamente. Se ocorrer outro erro, devolve `-1`. Quando disponível, `MSG_NOSIGNAL` evita que o processo termine devido a `SIGPIPE` se o peer fechar a ligação.

Isto é relevante porque TCP é um fluxo de bytes; não se deve assumir que uma chamada de envio corresponde a uma mensagem completa.

### 5.8. Construção dos comandos — `send_ftp_command()` — linhas 309–337

Recebe o verbo FTP e um argumento opcional, constrói a linha com a terminação obrigatória `\r\n` e envia-a com `send_all()`.

Exemplos:

- `send_ftp_command(..., "USER", "anonymous", false)` envia `USER anonymous\r\n`.
- `send_ftp_command(..., "PASV", NULL, false)` envia `PASV\r\n`.
- Para `PASS`, o parâmetro `hide_argument=true` impede que a palavra-passe apareça na saída do programa.

**Atenção:** esconder a palavra-passe no terminal não a cifra. FTP tradicional transmite os comandos e as credenciais sem encriptação.

### 5.9. Leitura de respostas — `read_ftp_reply()` — linhas 339–397

Lê respostas completas usando `getline()`. Valida os três algarismos iniciais e o carácter seguinte:

- Código seguido de espaço: resposta de uma linha, por exemplo `220 Service ready`.
- Código seguido de hífen: início de uma resposta multilinha, por exemplo `220-Welcome...`; a leitura só termina quando volta a aparecer o mesmo código seguido de espaço.

A função mostra as linhas recebidas e devolve o código numérico ao chamador. Esta lógica é importante porque a saudação FTP pode ser multilinha, como mostra o exemplo do guião.

### 5.10. Interpretação de `SIZE` — `parse_size_reply()` — linhas 399–417

Confirma que a resposta começa por `213 `, converte o número decimal e verifica que não existem caracteres inesperados depois dele. O tamanho é guardado num `uint64_t`, permitindo representar ficheiros grandes.

### 5.11. Ligação IPv4/TCP — `connect_ipv4()` — linhas 419–439

Esta função implementa o essencial do exemplo de sockets TCP da aula:

1. `socket(AF_INET, SOCK_STREAM, 0)` cria um socket IPv4 orientado a fluxo, ou seja, TCP.
2. `sockaddr_in` guarda família, endereço e porto de destino.
3. `htons(port)` converte o porto para a ordem de bytes de rede.
4. `connect()` inicia a ligação TCP.
5. Se a ligação falhar, fecha o socket e preserva o valor de `errno`.

Recebe um endereço IP já convertido e o porto pretendido; não faz resolução DNS.

### 5.12. DNS e ligação de controlo — `connect_control_server()` — linhas 441–477

`gethostbyname()` resolve o nome do servidor para endereços IPv4. A função valida que a resposta corresponde a IPv4 e percorre os endereços que o sistema devolveu, tentando estabelecer uma ligação TCP para o porto 21 através de `connect_ipv4()`.

Isto relaciona diretamente a aplicação com o exemplo `getip.c` fornecido nas aulas: transformar um nome de host num endereço IP.

### 5.13. Interpretação de PASV — `parse_pasv_reply()` — linhas 479–502

Extrai os seis números da resposta `227`, valida que cada um está entre 0 e 255, constrói o endereço IPv4 e calcula o porto através de `p1 * 256 + p2`. Devolve o endereço e o porto que serão usados para abrir a ligação TCP de dados.

### 5.14. Encerramento e mensagens de erro — linhas 504–515

- `best_effort_quit()` tenta enviar `QUIT` e ler a resposta final, normalmente `221`. É uma tentativa de encerramento mesmo quando ocorreu um erro.
- `phase_error()` imprime o nome da fase e a descrição do erro. Isto cumpre o requisito do guião de identificar a fase em que a operação falhou.

### 5.15. Função `main()` — linhas 517–784

A função `main()` coordena todas as funções anteriores. A sequência é:

**A. Preparação**

- Declara os sockets, buffers, ficheiros, contadores e indicadores de estado.
- Verifica se foi fornecido exatamente um argumento.
- Chama `parse_ftp_url()`.
- Define o nome local a partir do último componente do URL.
- Cria um nome temporário com o PID do processo, por exemplo `.teste.txt.part.1234`.

**B. Ligação de controlo e saudação**

- Chama `connect_control_server()` para resolver o DNS e ligar ao servidor no porto 21.
- Usa `dup()` e `fdopen()` para criar um fluxo `FILE*` de leitura sobre uma cópia do descritor do socket; assim pode usar `getline()` para ler as respostas. O descritor original continua a ser usado por `send()` para enviar comandos.
- Espera pela resposta `220`. Também trata o caso de receber primeiro `120` e depois `220`.

**C. Autenticação e seleção do recurso**

- Envia `USER`; se receber `331`, envia `PASS` e exige `230`.
- Se `USER` já devolver `230`, considera o utilizador autenticado sem enviar `PASS`.
- Envia um `CWD` por cada diretório do caminho e espera `250`.
- Envia `TYPE I` ou `TYPE A` e espera `200`.
- Envia `SIZE`. Se receber `213`, guarda o tamanho esperado. Se o servidor não suportar `SIZE`, emite um aviso e continua.

**D. Ligação de dados e pedido do ficheiro**

- Envia `PASV`, espera `227` e interpreta o endereço e porto.
- Chama `connect_ipv4()` para abrir a segunda ligação TCP.
- Envia `RETR` e aceita `125` ou `150` como respostas preliminares.

**E. Receção e gravação**

- Abre um ficheiro temporário com `fopen(..., "wb")`. O modo `wb` significa escrita binária.
- Chama `recv()` repetidamente no socket de dados. Cada chamada pode devolver uma quantidade variável de bytes; zero significa fim da ligação.
- Grava cada bloco com `fwrite()` e atualiza `total_bytes`.
- Fecha a ligação de dados, faz `fflush()` e fecha o ficheiro.

**F. Validação e conclusão**

- Lê a resposta final `226` ou `250` na ligação de controlo.
- Se `SIZE` estava disponível e o tipo é binário, compara o tamanho esperado com os bytes recebidos.
- Usa `rename()` para passar o ficheiro temporário ao nome definitivo apenas depois de a transferência e as validações terminarem.
- Mostra sucesso, total de bytes e nome do ficheiro.

**G. Limpeza**

O rótulo `cleanup` concentra a libertação de recursos. Fecha ficheiros e sockets ainda abertos, remove o ficheiro temporário se a operação falhou, tenta enviar `QUIT`, liberta a estrutura do URL e devolve o código de saída.

O uso de `goto cleanup` evita repetir blocos longos de libertação em cada erro. Todos os caminhos de falha convergem num único local de limpeza.

---

## 6. Conceitos de Redes que deves saber explicar

### Cliente-servidor

O programa é o cliente: inicia a comunicação e pede um serviço. O servidor FTP aguarda ligações e responde aos comandos enviados pelo cliente.

### DNS

O utilizador fornece `ftp.netlab.fe.up.pt`, não necessariamente o IP. `gethostbyname()` pede ao sistema a resolução do nome e devolve endereços IPv4. O cliente utiliza depois o endereço numérico para abrir o socket.

### Socket e TCP

Um socket é o ponto de comunicação usado pelo programa. `AF_INET` indica IPv4 e `SOCK_STREAM` indica TCP. `connect()` estabelece a ligação. TCP fornece um fluxo de bytes fiável e ordenado; a aplicação não implementa o mecanismo ARQ nem o controlo de congestão. Esses mecanismos pertencem ao TCP do sistema operativo e podem ser observados com Wireshark.

### Duas ligações FTP

- **Controlo:** TCP/21; transporta `USER`, `PASS`, `CWD`, `TYPE`, `SIZE`, `PASV`, `RETR`, `QUIT` e as respostas do servidor.
- **Dados:** TCP para o IP/porto anunciado pelo servidor em `PASV`; transporta os bytes do ficheiro.

### CRLF

Os comandos FTP são terminados por carriage return e line feed, representados em C por `\r\n`. Por isso, `send_ftp_command()` acrescenta esses dois caracteres ao comando.

### TCP não preserva fronteiras de mensagens

Uma chamada `send()` pode enviar apenas parte dos bytes e uma chamada `recv()` pode receber uma parte variável do fluxo. `send_all()` repete envios até completar o comando; o ciclo com `recv()` repete receções até obter zero, que indica fim da ligação de dados.

### Modo binário

`TYPE I` e `fopen(..., "wb")` são coerentes com a transferência de ficheiros binários. Assim, os bytes recebidos são gravados sem conversões de texto. O tamanho recebido só é comparado com o resultado de `SIZE` quando o tipo é `I`.

---

## 7. Decisões de implementação que podes justificar

1. **Separar a análise do URL da comunicação FTP:** `parse_ftp_url()` valida e prepara os dados antes de abrir sockets.
2. **Usar funções pequenas:** cada função tem uma tarefa delimitada (descodificar, enviar, ler resposta, ligar, interpretar PASV, etc.).
3. **Tratar envios parciais:** `send_all()` não assume que uma chamada `send()` envia tudo.
4. **Suportar respostas multilinha:** `read_ftp_reply()` reconhece o formato com hífen e o terminador com espaço.
5. **Usar modo passivo:** o cliente abre a ligação de dados para o endereço/porto indicado pelo servidor, comportamento adequado à topologia descrita no laboratório.
6. **Gravar primeiro num temporário:** se a transferência falhar, o nome definitivo não fica associado a um ficheiro incompleto.
7. **Verificar o tamanho quando possível:** `SIZE` permite comparar os bytes recebidos com o tamanho informado pelo servidor.
8. **Concentrar a limpeza:** `cleanup` fecha recursos e apaga o temporário em caso de falha.
9. **Indicar a fase do erro:** ajuda a perceber se o problema ocorreu no DNS, na autenticação, no PASV, na ligação de dados ou na gravação local.

---

## 8. Limitações reais desta implementação

Estas são características do código existente; não significam necessariamente que o trabalho esteja errado face ao âmbito do laboratório.

- **IPv4 apenas:** usa `gethostbyname()`, `AF_INET` e `sockaddr_in`; não implementa IPv6.
- **Porto de controlo fixo:** usa TCP/21; o parser rejeita `host:porto`.
- **Modo passivo clássico apenas:** implementa `PASV`, não modo ativo nem `EPSV`.
- **Um ficheiro por execução:** não lista diretórios nem descarrega diretórios inteiros. Rejeita explicitamente `;type=d`.
- **Sem encriptação:** FTP tradicional envia credenciais, comandos e dados sem cifragem. `hide_argument` só oculta a palavra-passe na saída do terminal.
- **Dependência da resposta PASV:** usa o IP e porto que o servidor anuncia. Um servidor atrás de NAT mal configurado pode anunciar um IP privado/inacessível e impedir a ligação de dados.
- **Sem timeouts explícitos:** uma operação de rede pode ficar bloqueada enquanto o sistema aguarda uma resposta.
- **Resolução DNS com `gethostbyname()`:** é a função usada nos exemplos disponibilizados nas aulas, mas é uma interface antiga e limitada a IPv4.
- **Ficheiro local com o mesmo nome:** o ficheiro é guardado no diretório atual e `rename()` pode substituir um ficheiro existente com o mesmo nome, consoante as regras do sistema.
- **Sem retoma de transferência:** não há implementação de `REST` nem de continuação de downloads interrompidos.

---

## 9. Perguntas prováveis do professor e respostas curtas

### Quantas ligações TCP abre a aplicação?

Duas: uma ligação de controlo ao porto 21 e uma ligação de dados ao IP/porto anunciado na resposta `227` ao comando `PASV`.

### Onde circulam os comandos FTP?

Na ligação de controlo. É aí que circulam `USER`, `PASS`, `CWD`, `TYPE`, `SIZE`, `PASV`, `RETR`, `QUIT` e as respostas do servidor.

### Onde circula o conteúdo do ficheiro?

Na ligação TCP de dados, depois de o cliente estabelecer a ligação passiva e enviar `RETR`.

### Porque é que a aplicação usa PASV?

Porque no modo passivo é o cliente que inicia a ligação TCP de dados para um porto anunciado pelo servidor. Isto é conveniente em cenários em que o cliente está atrás de NAT/firewall, embora o servidor também tenha de anunciar um endereço e porto acessíveis.

### Como é calculado o porto PASV?

A resposta fornece dois valores `p1` e `p2`; o porto é `256 * p1 + p2`.

### Porque é que existe `send_all()`?

Porque `send()` pode enviar menos bytes do que os pedidos. A função repete a chamada até enviar a linha de comando toda ou até ocorrer um erro.

### Porque é que existe um ciclo `recv()`?

Porque o ficheiro pode ser maior do que o buffer e TCP é um fluxo de bytes. A aplicação recebe blocos sucessivos até `recv()` devolver zero, que indica o fim da ligação de dados.

### O que significa 150 e 226?

150 é uma resposta preliminar que indica que o servidor está a abrir/iniciar a transferência. 226 confirma que a transferência terminou com sucesso.

### Porque é que a aplicação usa `TYPE I`?

Para transferir em modo binário e preservar os bytes do ficheiro, o que é essencial para ficheiros como imagens ISO, executáveis e outros conteúdos não textuais.

### Para que serve SIZE?

Tenta obter o tamanho remoto. Quando o servidor responde `213`, a aplicação compara-o com o número de bytes recebido, no modo binário. Se SIZE não estiver disponível, avisa e continua.

### O que acontece se a transferência falhar a meio?

O programa fecha os recursos e remove o ficheiro temporário. O nome final só é criado depois da transferência, da resposta final do servidor e das verificações.

### A aplicação implementa o ARQ ou o controlo de congestão do TCP?

Não. A aplicação utiliza sockets TCP. A fiabilidade, os ACK, as retransmissões e o controlo de congestão são implementados pela pilha TCP do sistema operativo e podem ser analisados no Wireshark.

### A palavra-passe está protegida?

Não na rede. A aplicação oculta a palavra-passe na saída do terminal, mas FTP tradicional não cifra os comandos. A palavra-passe pode ser observada numa captura da ligação de controlo.

---

## 10. Guião oral curto para apresentar a implementação

> A aplicação implementa um cliente FTP em C para descarregar um único ficheiro a partir de um URL. Começa por validar e decompor o URL, obtendo o servidor, as credenciais, os diretórios e o nome do ficheiro. Se não forem indicadas credenciais, utiliza acesso anónimo.
>
> De seguida resolve o nome do servidor através de `gethostbyname()` e estabelece uma ligação TCP IPv4 ao porto 21, que é a ligação de controlo FTP. Lê a resposta inicial, autentica com `USER` e, se o servidor pedir, `PASS`. Depois muda para os diretórios remotos com `CWD`, escolhe o tipo de transferência com `TYPE I` e tenta obter o tamanho com `SIZE`.
>
> Para transferir os dados, envia `PASV`. A resposta `227` contém o endereço IP e dois valores que permitem calcular o porto passivo. O cliente abre então uma segunda ligação TCP para esse endereço e porto. Pela ligação de controlo envia `RETR`, enquanto os bytes do ficheiro chegam pela ligação de dados.
>
> A receção é feita em blocos com `recv()` e cada bloco é escrito num ficheiro temporário em modo binário. Quando a ligação de dados termina, a aplicação confirma a resposta final do servidor e, quando possível, compara o tamanho recebido com o indicado por `SIZE`. Só depois renomeia o temporário para o nome final. No fim fecha as ligações e liberta a memória.
>
> No Wireshark consigo observar as duas ligações TCP: a de controlo, com os comandos e respostas FTP, e a de dados, com o conteúdo do ficheiro. Os mecanismos ARQ e controlo de congestão não são implementados pela aplicação; são fornecidos pelo TCP do sistema operativo.

---

## 11. Compilar e executar

No computador Linux da sala I322, na pasta onde está `download_app_FTP.c`:

```bash
gcc -Wall -Wextra -O2 -o download download_app_FTP.c
```

Exemplo de download anónimo:

```bash
./download ftp://ftp.netlab.fe.up.pt/pub/teste.txt
```

O ficheiro `teste.txt` fica no diretório de trabalho atual. Pode confirmar-se com:

```bash
pwd
ls -lh teste.txt
wc -c teste.txt
```

Para utilizar credenciais explicitamente indicadas pelo docente:

```bash
./download 'ftp://UTILIZADOR:PASSWORD@ftp.netlab.fe.up.pt/caminho/ficheiro'
```

As credenciais devem ser as fornecidas para o laboratório; não devem ser publicadas no repositório Git.

---

## 12. Relação com os materiais do laboratório

- **Guião do laboratório:** especifica que a aplicação descarrega um único ficheiro, implementa FTP (RFC 959), usa a sintaxe de URL indicada (RFC 1738), e deve usar `gethostbyname`, sockets, ligação de controlo, modo passivo e ligação de dados.
- **Exemplo `getip.c`:** demonstra `gethostbyname()` e a estrutura `hostent` para obter o IP de um nome.
- **Exemplo `clientTCP.c`:** demonstra `socket(AF_INET, SOCK_STREAM, 0)`, `sockaddr_in`, `htons()`, `connect()` e envio sobre TCP.
- **Experiência 6:** pede para observar no Wireshark as ligações TCP de controlo e dados, as respetivas fases, os dados de controlo FTP, o ARQ e o controlo de congestão; também pede uma segunda transferência simultânea para analisar a variação do débito.

Este documento explica o código fornecido; não altera a implementação original nem substitui as experiências e observações exigidas no laboratório.
