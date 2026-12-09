# RCOM_Lab2
Repositório do segundo laboratório de RCOM

## Guião da Rede


# Laboratório de Redes de Computadores

Este README descreve uma sequência de preparação da bancada 5 para testar, nos equipamentos físicos do laboratório, a aplicação `download_app_FTP.c` desenvolvida em C para transferir um ficheiro do servidor FTP `ftp.netlab.fe.up.pt`.

O procedimento segue o **Guião do laboratório em português de Portugal**, sobretudo as Experiências 1 a 6 e os exemplos de configuração das páginas 46 a 51. Os comandos foram adaptados substituindo `Y = 5`.

> **Atenção antes de começar**
>
> - Faz este procedimento apenas na **bancada 5** e com autorização do docente/responsável do laboratório. O reset apaga configurações existentes dos equipamentos dessa bancada.
> - Não faças reset ao router `RLAB` nem alteres equipamentos partilhados da rede do laboratório. O router a configurar aqui é o router comercial da bancada, identificado como `RC` no guião.
> - Não limpes nem alteres a interface de gestão dos computadores ligada à rede `10.227.20.0/24`. Essa rede é apresentada no esquema do laboratório e é necessária para os serviços do laboratório, incluindo o DNS. Os comandos abaixo limpam apenas as interfaces experimentais `if_e1` e `if_e2`.
> - O guião não indica os números físicos das portas do switch que correspondem a cada cabo. Esses números têm de ser identificados na própria bancada; não os adivinhes. O README marca esses pontos como `etherX`.
> - O guião não inclui o código-fonte da tua aplicação `download`. Tens de copiar o teu ficheiro-fonte para o `tuxY3` e substituir `download.c` pelo nome real do teu ficheiro, se for diferente.

---

## 1. Chegar à sala e identificar a bancada

A sala indicada para o laboratório é a **I322**. No campus da FEUP, o edifício **I** corresponde a **Electrotecnia**; pela codificação usada nas salas da FEUP, `I322` corresponde ao edifício I, piso 3, sala 22. A planta oficial do campus ajuda a localizar o edifício I:

- [Planta do campus da FEUP](https://www.up.pt/feup/en/about-feup/life-in-campus/campus-map/)
- [Localização da FEUP](https://sigarra.up.pt/feup/pt/web_base.gera_pagina?p_pagina=%2Alocaliza%C3%A7%C3%A3o)

Já na sala, dirige-te à **bancada 5** e confirma com o docente/responsável quais os computadores `tuxY2`, `tuxY3`, `tuxY4`, o switch e o router `RC` atribuídos a essa bancada.

## 2. Endereçamento da bancada 5

No guião, `Y` representa o número da bancada. Para esta bancada, substitui `Y` por `5`:

| Equipamento / interface experimental | Endereço IPv4 | Rede |
|---|---:|---|
| `tuxY3` — `if_e1` | `172.16.50.1/24` | `172.16.50.0/24` |
| `tuxY4` — `if_e1` | `172.16.50.254/24` | `172.16.50.0/24` |
| `tuxY4` — `if_e2` | `172.16.51.253/24` | `172.16.51.0/24` |
| `tuxY2` — `if_e1` | `172.16.51.1/24` | `172.16.51.0/24` |
| Router `RC` — lado LAN (interface ligada à bridgeY1) | `172.16.51.254/24` | `172.16.51.0/24` |
| Router `RC` — `ether1` (lado do laboratório/servidor) | `172.16.1.59/24` | `172.16.1.0/24` |
| Servidor FTP | `172.16.1.10` | `172.16.1.0/24` |
| Servidor DNS | `10.227.20.3` | Rede de serviços do laboratório `10.227.20.0/24` |

A topologia experimental tem duas bridges no switch:

- `bridgeY0`: liga `tuxY3.if_e1` a `tuxY4.if_e1` (rede `172.16.50.0/24`).
- `bridgeY1`: liga `tuxY4.if_e2`, `tuxY2.if_e1` e o lado LAN do router `RC` (rede `172.16.51.0/24`).

O `tuxY4` funciona como router Linux entre as duas redes `172.16.50.0/24` e `172.16.51.0/24`. O router `RC` encaminha tráfego para `172.16.1.0/24` e faz NAT para o acesso ao servidor FTP.

## 3. Cablagem antes de configurar

Confirma a cablagem com o esquema do laboratório e com o responsável. A ligação lógica deve ficar assim:

| Cabo | Lado do computador/router | Bridge / destino |
|---|---|---|
| 1 | `tuxY3`, porta física E1 (`if_e1`) | Uma porta do switch em `bridgeY0` |
| 2 | `tuxY4`, porta física E1 (`if_e1`) | Outra porta do switch em `bridgeY0` |
| 3 | `tuxY4`, porta física E2 (`if_e2`) | Uma porta do switch em `bridgeY1` |
| 4 | `tuxY2`, porta física E1 (`if_e1`) | Uma porta do switch em `bridgeY1` |
| 5 | Router `RC`, `ether2` | Uma porta do switch em `bridgeY1` |
| 6 | Router `RC`, `ether1` | Tomada/patch panel do laboratório indicada para a bancada 5 (`P5.24`, conforme a indicação `PY.24` do guião) |

Não ligues `ether1` do router `RC` a uma porta de `bridgeY1`: `ether1` é o lado WAN do router e `ether2` é o lado LAN usado na rede `172.16.51.0/24`.

## 4. Abrir a consola série dos equipamentos MikroTik

O guião indica que a consola série é aberta a partir de um dos computadores Linux (`tux`):

1. Liga a porta série `S0` do computador ao conector `RS232` do patch panel.
2. Liga o patch panel à porta `Console` do equipamento MikroTik que vais configurar.
3. Abre o GTKTerm.
4. Seleciona `/dev/ttyS0` e velocidade **115200 bps**.
5. Inicia sessão com utilizador `admin` e palavra-passe vazia (carrega em Enter quando for pedida).

Se o GTKTerm não estiver aberto, experimenta iniciar a aplicação com:

```bash
gtkterm
```

A seleção da porta e da velocidade pode ser feita na janela de configuração do GTKTerm. Confirma que estás ligado à consola do equipamento certo antes de introduzires comandos.

## 5. Reset do switch MikroTik

> O reset apaga a configuração anterior do switch. Confirma que estás ligado ao switch da bancada 5.

Na consola do switch, executa:

```routeros
/system reset-configuration
```

Quando aparecer a confirmação:

```text
y
```

Carrega em `Enter` quando o equipamento pedir. Aguarda que o switch reinicie e volta a ligar-te à consola, se necessário.

### 5.1. Identificar as portas físicas do switch

Na consola do switch, executa:

```routeros
/interface ethernet print
/interface bridge print
/interface bridge port print
```

Identifica que porta `etherN` corresponde a cada cabo da tabela da secção 3. Podes fazê-lo observando a indicação de ligação ativa (`R`/running) enquanto ligas ou desligas **um cabo de cada vez**, ou seguindo as etiquetas do patch panel. Regista os nomes reais antes de continuar.

Usa esta tabela para preencher os nomes encontrados:

| Ligação | Nome real da porta no switch |
|---|---|
| `tuxY3.if_e1` | `etherX` |
| `tuxY4.if_e1` | `etherY` |
| `tuxY4.if_e2` | `etherZ` |
| `tuxY2.if_e1` | `etherW` |
| `RC.ether2` | `etherV` |

**Não copies os comandos seguintes sem substituir `etherX`, `etherY`, `etherZ`, `etherW` e `etherV` pelos nomes reais.** O guião não fornece os números dessas portas físicas.

### 5.2. Criar as duas bridges no switch

Na consola do switch, cria as bridges:

```routeros
/interface bridge add name=bridgeY0
/interface bridge add name=bridgeY1
/interface bridge print
```

Remove cada uma das cinco portas experimentais da bridge predefinida, caso ainda esteja lá. Substitui os nomes de exemplo pelos nomes que registaste:

```routeros
/interface bridge port remove [find interface=etherX]
/interface bridge port remove [find interface=etherY]
/interface bridge port remove [find interface=etherZ]
/interface bridge port remove [find interface=etherW]
/interface bridge port remove [find interface=etherV]
```

Adiciona as portas à bridge correta:

```routeros
/interface bridge port add bridge=bridgeY0 interface=etherX comment="tuxY3 E1"
/interface bridge port add bridge=bridgeY0 interface=etherY comment="tuxY4 E1"
/interface bridge port add bridge=bridgeY1 interface=etherZ comment="tuxY4 E2"
/interface bridge port add bridge=bridgeY1 interface=etherW comment="tuxY2 E1"
/interface bridge port add bridge=bridgeY1 interface=etherV comment="RC ether2"
```

Confirma o resultado:

```routeros
/interface bridge print
/interface bridge port print brief
```

Deves ver duas bridges, com duas portas em `bridgeY0` e três portas em `bridgeY1`.

## 6. Reset e configuração do router comercial `RC`

Volta a ligar a consola série ao router `RC` (não ao switch), mantendo `/dev/ttyS0` e **115200 bps**. Inicia sessão com `admin` e palavra-passe vazia.

Executa o reset:

```routeros
/system reset-configuration
```

Confirma com `y` e `Enter`. Depois do reinício, volta a abrir a consola do router.

### 6.1. Confirmar a bridge LAN do router

O guião liga `ether2` do `RC` a uma porta da `bridgeY1` do switch. No router, a configuração predefinida MikroTik normalmente coloca `ether2` numa bridge LAN chamada `bridge`. Confirma:

```routeros
/interface bridge print
/interface bridge port print
```

Se existir a bridge `bridge` e `ether2` já estiver dentro dela, usa `bridge` nos comandos seguintes. Se a bridge existir mas `ether2` não estiver listado, adiciona-o:

```routeros
/interface bridge port add bridge=bridge interface=ether2
```

Se não existir nenhuma bridge, cria uma e adiciona `ether2`:

```routeros
/interface bridge add name=bridgeY1
/interface bridge port add bridge=bridgeY1 interface=ether2
/interface list member add list=LAN interface=bridgeY1
```

Neste último caso, usa `bridgeY1` em vez de `bridge` no comando para atribuir o endereço LAN mais abaixo. A última linha coloca a nova bridge na lista `LAN` usada pelas regras de firewall predefinidas.

### 6.2. Atribuir endereços e rotas

Os comandos seguintes assumem a bridge LAN chamada `bridge`, que é o nome habitual após o reset indicado no guião. Se na secção anterior tiveste de criar `bridgeY1`, substitui `interface=bridge` por `interface=bridgeY1`.

Remove endereços antigos e clientes DHCP para evitar que a configuração de outra utilização interfira com esta bancada:

```routeros
/ip dhcp-client remove [find]
/ip dhcp-server remove [find]
/ip dhcp-server network remove [find]
/ip pool remove [find]
/ip address remove [find]
```

Atribui os endereços do router da bancada 5:

```routeros
/ip address add address=172.16.1.59/24 interface=ether1
/ip address add address=172.16.51.254/24 interface=bridge
```

Adiciona a rota predefinida para a rede do laboratório e a rota de retorno para a rede `172.16.50.0/24`:

```routeros
/ip route add dst-address=0.0.0.0/0 gateway=172.16.1.254
/ip route add dst-address=172.16.50.0/24 gateway=172.16.51.253
```

Confirma endereços e rotas:

```routeros
/ip address print
/ip route print
```

### 6.3. Configurar NAT

Para manter o acesso ao servidor FTP através do router, configura uma regra `masquerade` na interface WAN `ether1`. Primeiro remove as regras NAT anteriores e depois cria a regra indicada no guião:

```routeros
/ip firewall nat remove [find]
/ip firewall nat add chain=srcnat action=masquerade out-interface=ether1
/ip firewall nat print
```

Confirma também que o router consegue alcançar o gateway e o servidor FTP:

```routeros
/ping 172.16.1.254 count=3
/ping 172.16.1.10 count=3
```

Se algum destes testes falhar, confirma o cabo de `ether1` e que o endereço do lado WAN foi atribuído corretamente. Não avances para o teste da aplicação enquanto o router não conseguir alcançar a rede `172.16.1.0/24`.

## 7. Configurar os computadores Linux

Os comandos seguintes são executados num terminal Linux de cada computador. Abre uma sessão com permissões de administrador:

```bash
sudo -i
```

Se já estiveres a trabalhar como `root`, não precisas de executar `sudo -i`.

Antes de alterar interfaces, confirma os nomes existentes:

```bash
ifconfig -a
ip -br address
```

O guião chama às interfaces experimentais `if_e1` e `if_e2`. Se esses nomes não aparecerem, **não substituas por `eth0`, `eth1` ou outro nome por adivinhação**: pede ao responsável da sala que confirme o mapeamento das interfaces físicas.

> Os comandos `ip addr flush` abaixo removem os endereços IP da interface experimental indicada. Não os executes noutra interface. Em particular, não os executes na interface que tem o endereço de gestão `10.227.20.x`.

### 7.1. Configurar `tuxY3`

No computador `tuxY3`:

```bash
ip addr flush dev if_e1
ifconfig if_e1 172.16.50.1 netmask 255.255.255.0 up

route del -net 172.16.51.0/24 2>/dev/null || true
route del -net 172.16.1.0/24 2>/dev/null || true
route add -net 172.16.51.0/24 gw 172.16.50.254
route add -net 172.16.1.0/24 gw 172.16.50.254

ifconfig if_e1
route -n
```

O `tuxY3` envia tráfego para `172.16.51.0/24` e `172.16.1.0/24` através do `tuxY4`, cujo endereço na primeira rede é `172.16.50.254`.

### 7.2. Configurar `tuxY4` — router Linux

No computador `tuxY4`:

```bash
ip addr flush dev if_e1
ip addr flush dev if_e2

ifconfig if_e1 172.16.50.254 netmask 255.255.255.0 up
ifconfig if_e2 172.16.51.253 netmask 255.255.255.0 up

sysctl -w net.ipv4.ip_forward=1
sysctl -w net.ipv4.icmp_echo_ignore_broadcasts=0

iptables -P FORWARD ACCEPT
iptables -F FORWARD

route del -net 172.16.1.0/24 2>/dev/null || true
route add -net 172.16.1.0/24 gw 172.16.51.254

ifconfig if_e1
ifconfig if_e2
sysctl net.ipv4.ip_forward
route -n
iptables -L FORWARD
```

O `tuxY4` encaminha pacotes entre as redes `172.16.50.0/24` e `172.16.51.0/24`. A rota para `172.16.1.0/24` aponta para o router `RC`, em `172.16.51.254`.

### 7.3. Configurar `tuxY2`

No computador `tuxY2`:

```bash
ip addr flush dev if_e1
ifconfig if_e1 172.16.51.1 netmask 255.255.255.0 up

route del -net 172.16.50.0/24 2>/dev/null || true
route del -net 172.16.1.0/24 2>/dev/null || true
route add -net 172.16.50.0/24 gw 172.16.51.253
route add -net 172.16.1.0/24 gw 172.16.51.254

ifconfig if_e1
route -n
```

## 8. Configurar DNS nos três computadores

O guião indica o servidor DNS `services.netlab.fe.up.pt`, com endereço `10.227.20.3`. Executa os comandos seguintes em `tuxY3`, `tuxY4` e `tuxY2` (num terminal com permissões de administrador):

```bash
cp -a /etc/resolv.conf /etc/resolv.conf.antes-bancada5
printf 'nameserver 10.227.20.3\n' > /etc/resolv.conf
cat /etc/resolv.conf
```

Este passo pressupõe que a interface de gestão de cada computador continua ligada à rede `10.227.20.0/24`. Não alteres nem limpes essa interface.

No `tuxY3`, testa a resolução do nome:

```bash
getent hosts ftp.netlab.fe.up.pt
ping -c 3 ftp.netlab.fe.up.pt
```

Se `getent` não devolver um endereço, testa primeiro a conectividade com o DNS:

```bash
ping -c 3 10.227.20.3
```

Se não houver resposta, confirma com o responsável do laboratório se a rede de serviços `10.227.20.0/24` está disponível na bancada. Não tentes resolver isso alterando interfaces que não sejam as interfaces experimentais `if_e1`/`if_e2`.

## 9. Verificar a conectividade antes de executar a aplicação

Depois de configurares switch, router e os três computadores, executa os testes seguintes.

### 9.1. A partir de `tuxY3`

```bash
ping -c 3 172.16.50.254
ping -c 3 172.16.51.253
ping -c 3 172.16.51.1
ping -c 3 172.16.51.254
ping -c 3 172.16.1.10
```

O objetivo é confirmar que o `tuxY3` chega ao `tuxY4`, ao lado direito do `tuxY4`, ao `tuxY2`, ao router `RC` e ao servidor FTP.

Consulta também as rotas e a tabela ARP:

```bash
route -n
arp -a
```

### 9.2. Verificar o router Linux `tuxY4`

No `tuxY4`:

```bash
sysctl net.ipv4.ip_forward
route -n
```

O primeiro comando deve mostrar `net.ipv4.ip_forward = 1`.

### 9.3. Verificar o router MikroTik `RC`

Na consola do `RC`:

```routeros
/ip address print
/ip route print
/ip firewall nat print
/ping 172.16.1.10 count=3
```

A regra NAT deve indicar `masquerade` com saída por `ether1`.

## 10. Copiar, compilar e executar a tua aplicação

O guião prevê que a aplicação `download` seja compilada e executada no `tuxY3`. Copia primeiro para o `tuxY3` o código-fonte que desenvolveste em casa. Podes fazê-lo pelo método autorizado na aula (por exemplo, suporte USB ou transferência de ficheiros permitida pelo laboratório).

No `tuxY3`, entra na pasta onde colocaste o código:

```bash
cd ~/download
pwd
ls -l
```

Ajusta o comando seguinte ao nome real do teu ficheiro C. Se o ficheiro se chamar `download.c`, compila assim:

```bash
gcc -Wall -Wextra -O2 -o download download.c
```

Se a aplicação estiver dividida por vários ficheiros `.c`, indica todos os ficheiros necessários no mesmo comando, por exemplo:

```bash
gcc -Wall -Wextra -O2 -o download main.c ftp.c
```

Substitui `main.c` e `ftp.c` pelos nomes reais dos ficheiros do teu projeto. Se o projeto já tiver um `Makefile`, consulta-o e usa o comando de compilação definido nele, normalmente:

```bash
make
```

Confirma que o executável foi criado:

```bash
ls -l download
file download
```

### 10.1. Testar resolução de nomes (opcional, mas recomendado)

Se também tiveres o exemplo `getip.c` fornecido nos recursos do laboratório, compila-o e testa o DNS:

```bash
gcc -Wall -Wextra -O2 -o getip getip.c
./getip ftp.netlab.fe.up.pt
```

O programa deverá apresentar o nome do servidor e o respetivo endereço IP.

### 10.2. Executar a transferência FTP

O guião apresenta a utilização da aplicação com a sintaxe `download ftp://ftp.netlab.fe.up.pt/pub/...`. Para testar com um ficheiro pequeno indicado nos recursos do servidor de demonstração, experimenta:

```bash
./download ftp://ftp.netlab.fe.up.pt/pub/teste.txt
```

Executa o comando na pasta onde queres guardar o ficheiro. Segundo o caso de uso descrito no guião, o ficheiro descarregado é guardado no diretório de trabalho atual (`CWD`). Confirma o resultado:

```bash
pwd
ls -lh teste.txt
```

Se o servidor não disponibilizar esse caminho nessa sessão, usa o caminho existente no diretório público do servidor que o docente indicar. Não alteres a sintaxe da URL nem acrescentes credenciais que não tenham sido fornecidas para esse servidor.

## 11. Capturar o tráfego com Wireshark

Para observar o funcionamento da aplicação, o guião pede uma captura na interface `tuxY3.if_e1`:

1. Abre o Wireshark no `tuxY3`.
2. Escolhe a interface `if_e1` (a interface experimental com `172.16.50.1`).
3. Inicia a captura.
4. Num terminal do `tuxY3`, executa novamente:

   ```bash
   ./download ftp://ftp.netlab.fe.up.pt/pub/teste.txt
   ```

5. Quando a transferência terminar, pára a captura e guarda o ficheiro `.pcapng`.

Como filtro de visualização podes usar:

```text
ftp || ftp-data || tcp
```

Na captura, procura observar:

- a ligação TCP de controlo FTP;
- os comandos e respostas FTP;
- a negociação do modo passivo (`PASV`);
- a ligação TCP de dados;
- o início, transferência e fecho das ligações TCP.

O guião também propõe repetir uma transferência em `tuxY3` e iniciar outra em `tuxY2` a meio da primeira, para observar a variação do débito das ligações TCP.

## 12. Diagnóstico rápido

| Sintoma | O que verificar |
|---|---|
| `if_e1` ou `if_e2` não existe | Executa `ifconfig -a`; confirma os nomes das interfaces com o responsável. Não adivinhes nomes. |
| `ping 172.16.50.254` falha | Confirma o cabo `tuxY3 E1`/`tuxY4 E1`, os endereços IP e a pertença das duas portas à `bridgeY0`. |
| `ping 172.16.51.253` falha | Confirma o cabo `tuxY4 E2`, a configuração de `if_e2` e a pertença da porta à `bridgeY1`. |
| `tuxY3` chega a `tuxY4`, mas não chega a `tuxY2` | Confirma `net.ipv4.ip_forward=1` e as regras `iptables` no `tuxY4`; confirma as rotas no `tuxY3` e `tuxY2`. |
| O `tuxY3` chega ao `RC`, mas não a `172.16.1.10` | Confirma `ether1`, o endereço `172.16.1.59/24`, a rota predefinida `172.16.1.254` e o estado do servidor FTP. |
| O endereço IP responde, mas o nome FTP não resolve | Confirma `/etc/resolv.conf`, testa `ping 10.227.20.3` e confirma que a interface de gestão `10.227.20.x` continua ativa. |
| A ligação FTP começa, mas o ficheiro não é transferido | Confirma que a aplicação implementa o modo passivo FTP e que a regra `masquerade` do `RC` está ativa. A transferência usa uma ligação TCP de dados separada da ligação de controlo. |
| `route add` indica que a rota já existe | Consulta `route -n`; remove a rota antiga para essa rede e volta a adicioná-la com o gateway indicado neste README. |

## 13. Notas importantes sobre os ficheiros fornecidos

- Os scripts `GNS3-mikrotik-router-configuration.rsc` e `GNS3-mikrotik-switch-configuration.rsc` são modelos para a configuração no **GNS3**. Não os importes automaticamente para os equipamentos físicos da sala: usam uma configuração de laboratório virtual própria, incluindo endereços `192.168.88.x`.
- O exemplo `clientTCP.c` é um cliente TCP genérico apontado para `192.168.28.96:6000`; não é a aplicação FTP `download`.
- O exemplo `getip.c` serve para testar a resolução de nomes, não para descarregar ficheiros.
- O guia do laboratório descreve a aplicação `download` como cliente FTP em modo passivo, usando uma ligação TCP de controlo e uma ligação TCP de dados.

## 14. Referências usadas

- **Guião do laboratório em português de Portugal**: Experiências 1–6 (páginas 7–21); exemplos de configuração de rede Linux (páginas 46–47); reset do switch e do router MikroTik (páginas 48–49); gestão de bridges (página 50); configuração do router MikroTik e NAT (página 51).
- [Planta do campus da FEUP](https://www.up.pt/feup/en/about-feup/life-in-campus/campus-map/).
- [Página de localização da FEUP no SIGARRA](https://sigarra.up.pt/feup/pt/web_base.gera_pagina?p_pagina=%2Alocaliza%C3%A7%C3%A3o).

---

## Checklist de execução na sala

- [ ] Estou na sala I322 e na bancada 5.
- [ ] Confirmei que os equipamentos a configurar pertencem à bancada 5.
- [ ] Registei os números reais das portas físicas do switch.
- [ ] Fiz reset ao switch e configurei `bridgeY0` e `bridgeY1`.
- [ ] Fiz reset ao router `RC` e configurei IPs, rotas e NAT.
- [ ] Configurei `tuxY3`, `tuxY4` e `tuxY2` sem alterar as interfaces de gestão `10.227.20.x`.
- [ ] Configurei o DNS `10.227.20.3` nos três computadores.
- [ ] Confirmei os pings até ao servidor `172.16.1.10`.
- [ ] Copiei e compilei a minha aplicação no `tuxY3`.
- [ ] Executei `./download ftp://ftp.netlab.fe.up.pt/pub/teste.txt`.
- [ ] Confirmei que o ficheiro foi guardado e, se necessário, guardei a captura do Wireshark.


