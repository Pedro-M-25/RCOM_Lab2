# Laboratório de Redes de Computadores — I322

Guia operacional mínimo para configurar os três Tux e executar a aplicação FTP na sala I322.

**Grupo: Y = 5**

> **Importante — o que este README automatiza:** os três blocos Linux configuram as interfaces privadas, o encaminhamento no `tuxY4`, as rotas e o DNS necessário no `tuxY3`. Não configuram o switch MikroTik nem o router comercial RC. Esses dois equipamentos têm de estar previamente configurados (pelo docente/técnico ou através da respetiva consola MikroTik), porque são equipamentos independentes e os comandos executados num Tux não criam bridges nem regras NAT neles.

---

## 1. Ligar os cabos

Usa cabos Ethernet para fazer estas ligações:

| Switch MikroTik | Ligar a | Rede/bridge |
|---|---|---|
| `ether1` | `tuxY3` — `if_e1` | `bridgeY0` |
| `ether2` | `tuxY4` — `if_e1` | `bridgeY0` |
| `ether3` | `tuxY4` — `if_e2` | `bridgeY1` |
| `ether4` | `tuxY2` — `if_e1` | `bridgeY1` |
| `ether5` | `RC` — `ether2` | `bridgeY1` |

Além destas ligações:

- Liga `RC.ether1` ao ponto do patch panel que dá acesso à rede de laboratório `10.227.20.0/24`.
- Mantém as ligações dos três Tux à rede de laboratório. Essas ligações fornecem os endereços `10.227.20.52`, `10.227.20.53` e `10.227.20.54` e **não** são as interfaces privadas `if_e1`/`if_e2` da tabela.
- Não ligues `RC.ether1` à `bridgeY1`.

O mapa `ether1`–`ether5` é uma proposta de portas. Confirma que existem e estão livres. Se usares outras portas, só muda a associação das portas nas bridges do switch; os endereços IP e os blocos dos Tux não mudam.

## 2. Pré-requisitos nos MikroTik

Antes de executar os blocos Linux, confirma que o switch e o RC já estão configurados para esta topologia.

### Switch MikroTik

As portas devem estar distribuídas assim:

- `bridgeY0`: porta ligada ao `tuxY3.if_e1` e porta ligada ao `tuxY4.if_e1`.
- `bridgeY1`: porta ligada ao `tuxY4.if_e2`, porta ligada ao `tuxY2.if_e1` e porta ligada ao `RC.ether2`.

No mapa proposto acima, `ether1` e `ether2` pertencem a `bridgeY0`; `ether3`, `ether4` e `ether5` pertencem a `bridgeY1`.

### Router comercial RC

O RC deve ter esta configuração:

| Interface/rota | Configuração |
|---|---|
| `ether1` | `10.227.20.59/24`, ligada à rede de laboratório |
| `ether2` | `172.16.51.254/24`, ligada à `bridgeY1` |
| Rota predefinida | `0.0.0.0/0` via `10.227.20.254` |
| Rota de retorno | `172.16.50.0/24` via `172.16.51.253` |
| NAT | `masquerade` ativo na saída por `ether1` |

**Não faças reset aos MikroTik só para executar a aplicação.** O reset indicado no guião apaga a configuração do equipamento e só deve ser feito uma vez, com autorização do docente e quando os equipamentos estejam atribuídos à tua bancada. Se switch e RC não tiverem a configuração acima, pede ao docente/técnico para os preparar ou configura-os nas respetivas consolas MikroTik antes de continuar.

---

## 3. Endereçamento para Y = 5

| Equipamento | Interface | Endereço |
|---|---|---|
| `tuxY3` | `if_e1` | `172.16.50.1/24` |
| `tuxY4` | `if_e1` | `172.16.50.254/24` |
| `tuxY4` | `if_e2` | `172.16.51.253/24` |
| `tuxY2` | `if_e1` | `172.16.51.1/24` |
| `RC` | `ether2` | `172.16.51.254/24` |
| `tuxY2` | interface da rede de laboratório | `10.227.20.52/24` |
| `tuxY3` | interface da rede de laboratório | `10.227.20.53/24` |
| `tuxY4` | interface da rede de laboratório | `10.227.20.54/24` |
| `RC` | `ether1` | `10.227.20.59/24` |
| RLAB | — | `10.227.20.254` |
| DNS NetLab | — | `10.227.20.3` |
| Servidor FTP NetLab | — | `172.16.1.10` |

**Não alteres nos Tux a interface que já está ligada à rede `10.227.20.0/24`, nem a respetiva rota predefinida.** Os blocos seguintes só configuram `if_e1` e, no `tuxY4`, também `if_e2`.

---

## 4. Bloco de comandos — tuxY3

Abre um terminal no **tuxY3** e cola o bloco completo. Configura a interface privada, adiciona as rotas para a rede Y1 e para o servidor FTP e mostra a configuração no final.

```bash
sudo ifconfig if_e1 up
sudo ifconfig if_e1 172.16.50.1/24

sudo route add -net 172.16.51.0/24 gw 172.16.50.254
sudo route add -net 172.16.1.0/24 gw 172.16.50.254

ifconfig
route -n
```

As rotas são adicionadas uma vez. Se surgir a mensagem `File exists`, consulta `route -n`: não voltes a adicionar a mesma rota se ela já existir com o gateway indicado.

### DNS no tuxY3 (necessário para usar o nome do servidor FTP)

O guião indica editar `/etc/resolv.conf` e colocar o endereço do servidor DNS. Executa:

```bash
sudo nano /etc/resolv.conf
```

Deixa o ficheiro com esta linha:

```text
nameserver 10.227.20.3
```

Guarda com `Ctrl+O`, ENTER, e sai com `Ctrl+X`. Confirma com:

```bash
cat /etc/resolv.conf
```

---

## 5. Bloco de comandos — tuxY4 (router Linux)

Abre um terminal no **tuxY4** e cola o bloco completo. Este computador encaminha tráfego entre `172.16.50.0/24` e `172.16.51.0/24`.

```bash
sudo ifconfig if_e1 up
sudo ifconfig if_e1 172.16.50.254/24

sudo ifconfig if_e2 up
sudo ifconfig if_e2 172.16.51.253/24

sudo sysctl net.ipv4.ip_forward=1
sudo sysctl net.ipv4.icmp_echo_ignore_broadcasts=0

sudo iptables -P FORWARD ACCEPT
sudo iptables -F FORWARD

sudo route add -net 172.16.1.0/24 gw 172.16.51.254

ifconfig
route -n
sysctl net.ipv4.ip_forward
```

No resultado de `sysctl net.ipv4.ip_forward`, confirma que aparece `net.ipv4.ip_forward = 1`.

---

## 6. Bloco de comandos — tuxY2

Abre um terminal no **tuxY2** e cola o bloco completo.

```bash
sudo ifconfig if_e1 up
sudo ifconfig if_e1 172.16.51.1/24

sudo route add -net 172.16.50.0/24 gw 172.16.51.253
sudo route add -net 172.16.1.0/24 gw 172.16.51.254

ifconfig
route -n
```

O DNS no `tuxY2` e no `tuxY4` só é necessário se também fores fazer nesses computadores as experiências que dependem de resolução de nomes. Para executar a aplicação no `tuxY3`, basta configurar o DNS nesse computador.

---

## 7. Verificar a rede no tuxY3

Depois de os três blocos terem sido executados e de os MikroTik estarem configurados, testa a conectividade a partir do **tuxY3**:

```bash
ping -c 4 172.16.50.254
ping -c 4 172.16.51.253
ping -c 4 172.16.51.1
ping -c 4 172.16.51.254
```

Testa a resolução DNS:

```bash
getent hosts ftp.netlab.fe.up.pt
```

O DNS do laboratório deverá resolver o nome do servidor. O endereço do servidor FTP indicado no guião é `172.16.1.10`.

Podes testar a conectividade IP com:

```bash
ping -c 4 172.16.1.10
```

O servidor pode não responder a ICMP; a ausência de resposta ao `ping`, por si só, não prova que o serviço FTP esteja indisponível. O teste decisivo é executar a aplicação.

Se os testes às interfaces privadas falharem, confirma os cabos, as bridges do switch, as rotas e o NAT do RC. Os blocos nos Tux não substituem a configuração dos MikroTik.

---

## 8. Compilar e executar a aplicação FTP

No **tuxY3**, entra na pasta onde está o código `download_app_FTP.c`. Por exemplo, se estiver na pasta do repositório:

```bash
cd ~/rcom-lab
ls
```

Confirma que `download_app_FTP.c` está nessa pasta. Compila:

```bash
gcc -Wall -Wextra -O2 -o download download_app_FTP.c
```

Executa primeiro o ficheiro pequeno de teste do servidor NetLab:

```bash
./download ftp://ftp.netlab.fe.up.pt/pub/teste.txt
```

### Como utilizar a aplicação

- A aplicação recebe **um único argumento**: o URL FTP completo.
- O URL tem de começar por `ftp://` e incluir o caminho remoto do ficheiro.
- Se não forem indicadas credenciais no URL, a aplicação usa `anonymous` e `anonymous@`.
- A aplicação utiliza o modo passivo FTP (`PASV`).
- O ficheiro é guardado no diretório atual do terminal, com o nome do último componente do URL.
- A aplicação mostra o progresso/fases e indica a fase em que ocorreu um erro.

Confirma que o ficheiro foi descarregado:

```bash
ls -l teste.txt
wc -c teste.txt
cat teste.txt
```

O ficheiro anónimo `/pub/teste.txt` tem aproximadamente 6 bytes, segundo as instruções dos servidores FTP fornecidas com o laboratório.

Para descarregar outro ficheiro anónimo, substitui o caminho no URL. Por exemplo:

```bash
./download ftp://ftp.netlab.fe.up.pt/pipe.txt
```

Para autenticação com utilizador e palavra-passe, a forma é:

```bash
./download 'ftp://UTILIZADOR:PASSWORD@ftp.netlab.fe.up.pt/caminho/ficheiro'
```

Usa apenas as credenciais e o caminho confirmados pelo docente. O modo autenticado apresenta uma árvore de ficheiros diferente do modo anónimo.

---

## 9. Notas importantes

- Os blocos Tux são para executar nos computadores identificados como `tuxY3`, `tuxY4` e `tuxY2`, respetivamente.
- Não executes os três blocos no mesmo computador.
- Não faças reset aos Tux.
- Os comandos `ifconfig`, `route add`, `sysctl` e `iptables` alteram a configuração ativa dos Tux. Depois de reiniciar um Tux, confirma e, se necessário, repete o respetivo bloco.
- Não repitas `route add` se a rota já existir corretamente; consulta `route -n`.
- O reset MikroTik apaga a configuração do equipamento e não faz parte da rotina de cada utilização.
- Os ficheiros RouterOS fornecidos na pasta `config_script_templates` são templates para GNS3; não os importes para os equipamentos físicos da I322.

## Referências do material do laboratório

- *Guião do laboratório em português de Portugal*: Experiência 3 (router Linux e `iptables`), Experiência 4 (router comercial, rotas e NAT), Experiência 5 (DNS), Experiência 6 (aplicação FTP), configuração Linux (páginas 46–47), reset MikroTik (páginas 48–49), bridges (página 50) e RouterOS (página 51).
- Instruções dos servidores FTP NetLab fornecidas com o enunciado: servidor `ftp.netlab.fe.up.pt`, DNS `10.227.20.3` e ficheiro de teste anónimo `/pub/teste.txt`.
- Código `download_app_FTP.c` fornecido no ZIP do laboratório.
