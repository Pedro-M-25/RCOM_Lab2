# Laboratório de Redes de Computadores — I322

Guia mínimo para preparar a rede física da sala I322 e executar `download_app_FTP.c` no `tuxY3`.

**Grupo: Y = 5**

Este README cobre apenas o necessário para a aplicação FTP funcionar na topologia da Experiência 6. Não inclui as experiências com Wireshark, SMTP/POP3 ou GNS3, porque não são necessárias para descarregar um ficheiro com a aplicação.

> **Importante:** o servidor `ftp.netlab.fe.up.pt` só está acessível na rede do laboratório I322 quando a bancada está configurada como na Experiência 6. Os comandos abaixo pressupõem que os três Tux já têm a ligação de laboratório ativa, com os endereços `10.227.20.52`, `10.227.20.53` e `10.227.20.54`. Não alteres essas interfaces nem a rota predefinida que já trazem.

---

## 1. Endereçamento para Y = 5

| Equipamento | Interface | Endereço |
|---|---|---|
| `tuxY3` | `if_e1` | `172.16.50.1/24` |
| `tuxY4` | `if_e1` | `172.16.50.254/24` |
| `tuxY4` | `if_e2` | `172.16.51.253/24` |
| `tuxY2` | `if_e1` | `172.16.51.1/24` |
| Router comercial `RC` | `ether2` | `172.16.51.254/24` |
| `tuxY2` | interface já ligada à rede de laboratório | `10.227.20.52/24` |
| `tuxY3` | interface já ligada à rede de laboratório | `10.227.20.53/24` |
| `tuxY4` | interface já ligada à rede de laboratório | `10.227.20.54/24` |
| Router comercial `RC` | `ether1` | `10.227.20.59/24` |
| Router da rede de laboratório (`RLAB`) | — | `10.227.20.254` |
| Servidor DNS NetLab | — | `10.227.20.3` |
| Servidor FTP NetLab | — | `172.16.1.10` |

As duas redes privadas são:

- `bridgeY0`: `172.16.50.0/24` — `tuxY3.if_e1` e `tuxY4.if_e1`.
- `bridgeY1`: `172.16.51.0/24` — `tuxY4.if_e2`, `tuxY2.if_e1` e `RC.ether2`.

O `tuxY4` encaminha tráfego entre as duas redes privadas. O `RC` encaminha tráfego para a rede do laboratório e aplica NAT através da `ether1`.

---

## 2. Cabos: ligar a bancada rapidamente

Usa cabos Ethernet para estas cinco ligações. O mapa seguinte usa `ether1` a `ether5` do switch como exemplo, desde que essas portas existam e estejam livres.

| Porta do switch | Ligar a | Bridge |
|---|---|---|
| `ether1` | `tuxY3` — `if_e1` | `bridgeY0` |
| `ether2` | `tuxY4` — `if_e1` | `bridgeY0` |
| `ether3` | `tuxY4` — `if_e2` | `bridgeY1` |
| `ether4` | `tuxY2` — `if_e1` | `bridgeY1` |
| `ether5` | `RC` — `ether2` | `bridgeY1` |

Além destas ligações:

- Liga `RC.ether1` a uma tomada/ponto do patch panel que dê acesso à rede de laboratório `10.227.20.0/24`.
- Mantém as ligações dos três Tux à rede de laboratório (`10.227.20.0/24`) tal como já estão montadas. São ligações separadas das interfaces `if_e1`/`if_e2` usadas na rede privada.
- **Não ligues `RC.ether1` à `bridgeY1`.** A `ether1` é o lado externo do RC; a `ether2` é o lado interno ligado à `bridgeY1`.

O guião não identifica o número físico das tomadas do patch panel para a rede de laboratório. Confirma esse ponto com o docente/técnico; não escolhas uma tomada por tentativa.

### Identificar switch e router MikroTik

Os dois equipamentos são MikroTik. Confirma a etiqueta/modelo e liga-te à consola série de cada um, separadamente. No terminal do equipamento executa:

```routeros
/system identity print
/system routerboard print
/interface ethernet print
/ip dhcp-client print
/ip firewall nat print
```

O equipamento a configurar como **switch** é aquele em que vais criar `bridgeY0` e `bridgeY1` e associar portas Ethernet às bridges. O **RC** é o router comercial que usa `ether1` para a rede de laboratório, `ether2` para a `bridgeY1`, uma rota predefinida e NAT. Não te baseies apenas na marca ou no aspeto exterior.

### Aceder à consola série

O guião indica:

1. Num Tux, usa a porta série `/dev/ttyS0` através do GTKTerm.
2. Liga `S0` ao ponto `RS232` do patch panel e este à porta `Console` do MikroTik que queres configurar.
3. Configura o GTKTerm para `115200 bps`, `8` data bits, sem paridade, `1` stop bit e sem controlo de fluxo.
4. O guião indica o utilizador `admin` e palavra-passe em branco após o reset inicial.

Fecha a sessão série de um equipamento antes de ligares a consola ao outro.

---

## 3. Reset inicial dos MikroTik (apenas uma vez, se autorizado)

O guião do laboratório inclui o reset de configuração dos dois MikroTik. O reset apaga a configuração atual do equipamento e reinicia-o.

**Só o faças se o equipamento estiver atribuído à tua bancada e o docente autorizar. Não faças reset a equipamentos partilhados nem repitas este passo em cada aula.** Se já houver uma configuração de laboratório que o docente queira preservar, não faças reset: pede a configuração correta.

Na consola do **switch**, depois de confirmares que é o switch:

```routeros
/system reset-configuration
```

Quando for pedida confirmação, responde `y` e carrega em ENTER. Aguarda pelo reinício e volta a ligar-te à consola.

Repete o procedimento na consola do **RC**, apenas se o docente também tiver indicado que deve ser reposto:

```routeros
/system reset-configuration
```

Confirma com `y` e ENTER. Aguarda pelo reinício e volta a ligar-te.

Depois do reset, o guião indica `admin` sem palavra-passe. Se não conseguires entrar, para e pede ajuda ao docente/técnico; não experimentes credenciais aleatórias.

> Não uses `/system reset-configuration` nos Tux. A configuração Linux abaixo é feita nas interfaces usadas pelo laboratório e não exige reset do sistema operativo.

---

## 4. Configurar o switch MikroTik

Liga-te à consola do **switch**. Primeiro confirma as portas disponíveis:

```routeros
/interface ethernet print
/interface bridge print
/interface bridge port print
```

O bloco seguinte pressupõe que ligaste os cinco cabos às portas `ether1`–`ether5` e que o switch foi reposto à configuração predefinida. Se usaste outras portas, substitui `ether1`–`ether5` pelas portas reais antes de executar.

```routeros
/interface bridge add name=bridgeY0
/interface bridge add name=bridgeY1

/interface bridge port remove [find interface=ether1]
/interface bridge port remove [find interface=ether2]
/interface bridge port remove [find interface=ether3]
/interface bridge port remove [find interface=ether4]
/interface bridge port remove [find interface=ether5]

/interface bridge port add bridge=bridgeY0 interface=ether1
/interface bridge port add bridge=bridgeY0 interface=ether2

/interface bridge port add bridge=bridgeY1 interface=ether3
/interface bridge port add bridge=bridgeY1 interface=ether4
/interface bridge port add bridge=bridgeY1 interface=ether5
```

Confirma:

```routeros
/interface bridge port print brief
```

O resultado deve associar `ether1` e `ether2` a `bridgeY0`, e `ether3`, `ether4` e `ether5` a `bridgeY1`.

Não é necessário atribuir endereços IP às bridges do switch para esta topologia.

---

## 5. Configurar o router comercial RC

Liga-te à consola do **RC**, não à do switch. Confirma primeiro a configuração:

```routeros
/system identity print
/interface ethernet print
/ip address print
/ip dhcp-client print
/ip route print
/ip firewall nat print
```

A configuração abaixo pressupõe um RC acabado de repor com a configuração predefinida, em que `ether2` pertence à bridge LAN e existe um cliente DHCP na `ether1`.

Remove `ether2` da bridge predefinida, para a usar como interface da rede `172.16.51.0/24`:

```routeros
/interface bridge port remove [find interface=ether2]
```

Remove o cliente DHCP da `ether1`, porque neste laboratório será usado o endereço estático `10.227.20.59/24`:

```routeros
/ip dhcp-client remove [find interface=ether1]
```

Atribui os endereços IP definidos pela topologia da Experiência 6:

```routeros
/ip address add address=10.227.20.59/24 interface=ether1
/ip address add address=172.16.51.254/24 interface=ether2
```

Adiciona a rota predefinida para o router da rede de laboratório e a rota de retorno para `bridgeY0` através do `tuxY4`:

```routeros
/ip route add dst-address=0.0.0.0/0 gateway=10.227.20.254
/ip route add dst-address=172.16.50.0/24 gateway=172.16.51.253
```

### NAT

O guião do laboratório indica desativar a regra NAT predefinida e adicionar uma regra `masquerade` na interface externa `ether1`.

Primeiro verifica:

```routeros
/ip firewall nat print
```

Depois de um reset predefinido, a regra `0` deverá ser a regra `masquerade` predefinida. **Só se confirmares que a regra `0` é essa regra predefinida** executa:

```routeros
/ip firewall nat disable 0
/ip firewall nat add chain=srcnat action=masquerade out-interface=ether1
```

Confirma a configuração:

```routeros
/ip address print
/ip route print
/ip firewall nat print
/interface bridge port print
```

Deves ver `10.227.20.59/24` em `ether1`, `172.16.51.254/24` em `ether2`, uma rota predefinida via `10.227.20.254`, uma rota para `172.16.50.0/24` via `172.16.51.253` e a nova regra `masquerade` ativa.

**Não executes às cegas os comandos `add` uma segunda vez:** isso pode criar endereços ou rotas duplicados. Se o RC não estiver na configuração inicial descrita, confirma a configuração com o docente antes de remover ou adicionar entradas.

---

## 6. Configurar o tuxY3

Abre um terminal no computador que corresponde ao `tuxY3`. Confirma as interfaces antes de alterar alguma coisa:

```bash
hostname
ifconfig
route -n
```

Confirma que o Tux já tem a interface de laboratório com `10.227.20.53` e que essa interface continua ativa. **Não alteres essa interface nem a rota predefinida.**

Configura a interface privada `if_e1`:

```bash
sudo ifconfig if_e1 up
sudo ifconfig if_e1 172.16.50.1/24
```

Verifica as rotas:

```bash
route -n
```

Se ainda não existirem, adiciona as duas rotas necessárias para chegar à rede Y1 e ao servidor FTP:

```bash
sudo route add -net 172.16.51.0/24 gw 172.16.50.254
sudo route add -net 172.16.1.0/24 gw 172.16.50.254
```

Se uma dessas rotas já aparecer em `route -n` com o gateway indicado, não voltes a adicioná-la.

---

## 7. Configurar o tuxY4 (router Linux)

Abre um terminal no `tuxY4`. Confirma primeiro as interfaces e as rotas:

```bash
hostname
ifconfig
route -n
```

Confirma que a interface de laboratório tem `10.227.20.54`. Não a alteres nem modifiques a rota predefinida.

Configura as duas interfaces privadas:

```bash
sudo ifconfig if_e1 up
sudo ifconfig if_e1 172.16.50.254/24

sudo ifconfig if_e2 up
sudo ifconfig if_e2 172.16.51.253/24
```

Ativa o encaminhamento IP, desativa o `icmp_echo_ignore_broadcasts` e configura a cadeia `FORWARD` como indicado no guião:

```bash
sudo sysctl net.ipv4.ip_forward=1
sudo sysctl net.ipv4.icmp_echo_ignore_broadcasts=0

sudo iptables -P FORWARD ACCEPT
sudo iptables -F FORWARD
```

Verifica as rotas:

```bash
route -n
```

Se ainda não existir, adiciona a rota para a rede do servidor FTP através do RC:

```bash
sudo route add -net 172.16.1.0/24 gw 172.16.51.254
```

Confirma que o encaminhamento está ativo:

```bash
sysctl net.ipv4.ip_forward
```

O resultado deve incluir:

```text
net.ipv4.ip_forward = 1
```

---

## 8. Configurar o tuxY2

Abre um terminal no `tuxY2`. Confirma as interfaces e as rotas:

```bash
hostname
ifconfig
route -n
```

Confirma que a interface de laboratório tem `10.227.20.52`. Não a alteres nem modifiques a rota predefinida.

Configura a interface privada `if_e1`:

```bash
sudo ifconfig if_e1 up
sudo ifconfig if_e1 172.16.51.1/24
```

Verifica as rotas:

```bash
route -n
```

Se ainda não existirem, adiciona as rotas para a rede Y0 e para o servidor FTP:

```bash
sudo route add -net 172.16.50.0/24 gw 172.16.51.253
sudo route add -net 172.16.1.0/24 gw 172.16.51.254
```

Se uma dessas rotas já aparecer com o gateway indicado, não voltes a adicioná-la.

---

## 9. Configurar o DNS nos três Tux

O guião indica usar o servidor DNS `services.netlab.fe.up.pt`, endereço `10.227.20.3`.

Em **cada um dos três Tux** (`tuxY2`, `tuxY3` e `tuxY4`), abre:

```bash
sudo nano /etc/resolv.conf
```

Apaga o conteúdo antigo e deixa esta linha:

```text
nameserver 10.227.20.3
```

Guarda com `Ctrl+O`, ENTER, e sai com `Ctrl+X`.

Confirma:

```bash
cat /etc/resolv.conf
```

A configuração deverá mostrar `nameserver 10.227.20.3`.

---

## 10. Testar a rede antes de executar a aplicação

Executa os testes seguintes no `tuxY3`:

```bash
ping -c 4 172.16.50.254
ping -c 4 172.16.51.253
ping -c 4 172.16.51.1
ping -c 4 172.16.51.254
```

Estes testes verificam o acesso ao `tuxY4`, à interface E2 do router Linux, ao `tuxY2` e à interface interna do RC.

Testa a resolução de nomes, como indicado na Experiência 5:

```bash
ping -c 4 ftp.netlab.fe.up.pt
```

O nome deverá ser resolvido. O servidor pode não responder a ICMP; por isso, a ausência de respostas ao `ping` não prova, por si só, que o serviço FTP esteja indisponível.

Podes também confirmar as rotas no `tuxY3`:

```bash
route -n
```

Se algum teste falhar, verifica primeiro as ligações, os endereços com `ifconfig`, as rotas com `route -n` e a configuração DNS com `cat /etc/resolv.conf`. Não alteres a rota predefinida das interfaces de laboratório.

---

## 11. Compilar e executar a aplicação FTP

Este procedimento pressupõe que `download_app_FTP.c` está na pasta do repositório, no `tuxY3`.

Entra na pasta onde está o código e confirma que o ficheiro existe:

```bash
ls
```

Compila:

```bash
gcc -o download download_app_FTP.c
```

Se o comando `gcc` não existir, pede ao docente/técnico para disponibilizar o compilador no Tux. Não é necessário instalar uma biblioteca FTP: a aplicação usa sockets TCP e as bibliotecas normais de C.

Executa o primeiro teste com o ficheiro pequeno do servidor NetLab, em modo anónimo:

```bash
./download ftp://ftp.netlab.fe.up.pt/pub/teste.txt
```

A aplicação aceita um único argumento: o URL FTP completo. Quando não são indicadas credenciais no URL, o código usa automaticamente o utilizador `anonymous` e a palavra-passe `anonymous@`.

### Como usar a aplicação

- O URL tem de começar por `ftp://`.
- Depois do servidor, indica o caminho remoto completo, incluindo o nome do ficheiro.
- A aplicação utiliza o modo passivo FTP (`PASV`).
- O ficheiro é guardado no **diretório atual do terminal**, com o nome do último componente do URL.
- A aplicação apresenta as fases da transferência e, em caso de erro, indica a fase em que falhou.

No exemplo acima, o ficheiro local será `teste.txt` na pasta onde executaste `./download`.

Confirma que foi recebido:

```bash
ls -l teste.txt
wc -c teste.txt
cat teste.txt
```

O ficheiro `pub/teste.txt` do modo anónimo tem aproximadamente 6 bytes, segundo as instruções do servidor fornecidas para o laboratório.

Para outros ficheiros anónimos, os exemplos fornecidos são:

```bash
./download ftp://ftp.netlab.fe.up.pt/pipe.txt
./download ftp://ftp.netlab.fe.up.pt/pub/teste.txt
```

A aplicação também aceita credenciais no URL, com o formato abaixo. Substitui os campos pelos dados efetivamente fornecidos pelo docente; não uses credenciais inventadas:

```bash
./download 'ftp://UTILIZADOR:PASSWORD@ftp.netlab.fe.up.pt/caminho/ficheiro'
```

No modo autenticado, o servidor disponibiliza uma árvore de ficheiros diferente da árvore anónima. Usa o caminho e as credenciais confirmados pelo docente.

---

## 12. Problemas frequentes

### A interface privada não aparece ou não tem link

No Tux:

```bash
ifconfig
```

No switch:

```routeros
/interface ethernet print
/interface ethernet monitor ether1 once
```

Confirma que o cabo está na porta prevista e que a interface apresenta ligação. Repete `monitor` para a porta correspondente.

### O ping entre redes privadas falha

Confirma:

- A associação das portas do switch a `bridgeY0` e `bridgeY1`.
- Os endereços das interfaces com `ifconfig`.
- As rotas com `route -n`.
- O encaminhamento no `tuxY4` com `sysctl net.ipv4.ip_forward`.
- A regra NAT e as rotas do RC com `/ip route print` e `/ip firewall nat print`.

### O nome FTP não é resolvido

Nos Tux:

```bash
cat /etc/resolv.conf
ping -c 4 10.227.20.3
ping -c 4 ftp.netlab.fe.up.pt
```

O DNS do laboratório é `10.227.20.3`. Confirma também que a interface de laboratório do Tux continua ligada à rede `10.227.20.0/24`.

### A aplicação liga ao servidor mas falha na transferência

A ligação FTP de controlo usa TCP/21, mas o modo passivo abre uma segunda ligação TCP para o endereço e porto devolvidos pelo servidor. Por isso, não basta que o porto 21 esteja acessível: o encaminhamento e o NAT têm de permitir também a ligação de dados passiva.

Lê a fase indicada pela mensagem `FALHA na fase [...]` da aplicação. Verifica a configuração da rede antes de alterar o código.

---

## 13. Notas importantes

- Os endereços e comandos deste README usam `Y = 5`.
- O guião não fixa os números físicos das portas do switch nem as tomadas do patch panel. `ether1`–`ether5` é o mapa proposto neste README; confirma que essas portas existem e estão livres antes de ligar os cabos.
- Os comandos `ifconfig`, `route add`, `sysctl` e `iptables` configuram a sessão atual dos Tux. Depois de reiniciares um Tux, confirma e, se necessário, repete a configuração.
- O reset MikroTik é destrutivo e só deve ser feito uma vez, numa bancada atribuída e com autorização.
- Os ficheiros `GNS3-mikrotik-*.rsc` fornecidos no ZIP são templates para GNS3. Não os importes para os equipamentos físicos da I322.
- Para simplesmente executar a aplicação não precisas de iniciar o GNS3 nem o Wireshark.

## Referências do material do laboratório

- *Guião do laboratório em português de Portugal*: topologia e Experiência 4 (páginas 14–17), DNS (página 18), TCP/aplicação (páginas 19–21), configuração Linux (páginas 46–47), reset MikroTik (páginas 48–49), bridges (página 50) e RouterOS (página 51).
- Instruções dos servidores FTP NetLab fornecidas com o enunciado: servidor `ftp.netlab.fe.up.pt`, DNS `10.227.20.3`, teste anónimo `/pub/teste.txt` e modo passivo.
- Código `download_app_FTP.c` fornecido no ZIP do laboratório.
