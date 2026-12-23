# Computer Networks Laboratory Report

**Laboratory:** Lab 2 – FTP Download Application and Network Configuration  
**Bench:** 4  
**Authors:** [Student 1] and [Student 2]  
**Course:** Computer Networks – FEUP  
**Date:** [Submission date]

## Abstract

This laboratory combined the implementation of an FTP download client in C with the configuration and analysis of a small routed network. The application implements the file-transfer use case over FTP, using TCP sockets, DNS name resolution, a persistent control connection and a separate passive-mode data connection. The network experiments progressed from ARP and ICMP on a single IPv4 subnet to Ethernet bridge separation, Linux routing, MikroTik routing and source NAT, DNS resolution and TCP connection analysis. The bench-4 addressing plan was derived from the laboratory topology by substituting **Y = 4**. Packet captures and terminal screenshots were used to validate the observable behaviour wherever records were available; protocol-level explanations are also given for the final TCP experiment.

## 1. Introduction

The work was divided into two complementary parts. Part 1 required a small application capable of retrieving one file from an FTP URL. Part 2 used three Linux workstations (Tux43, Tux44 and Tux42), a managed MikroTik switch and a MikroTik router (RC) to study addressing, Ethernet forwarding, routing, NAT, DNS and TCP.

The laboratory topology has two experimental IPv4 networks, separated at Layer 2 and interconnected by Tux44 acting as a Linux router. The MikroTik router RC provides access to the FTP server network. The management network remains `10.227.20.0/24`.

### 1.1 Bench-4 addressing plan

| Device / interface | Address | Purpose |
|---|---:|---|
| Tux43 `if_e1` | `172.16.40.1/24` | Host in LAN 40 |
| Tux44 `if_e1` | `172.16.40.254/24` | Linux router, LAN 40 side |
| Tux44 `if_e2` | `172.16.41.253/24` | Linux router, LAN 41 side |
| Tux42 `if_e1` | `172.16.41.1/24` | Host in LAN 41 |
| RC `ether2` | `172.16.41.254/24` | RC inside/LAN interface |
| RC `ether1` | `172.16.1.41/24` | RC WAN interface, following the topology's `.Y1` label |
| FTP server | `172.16.1.10` | FTP service network |
| External gateway | `172.16.1.254` | Default next hop from RC |
| DNS resolver | `10.227.20.3` | `services.netlab.fe.up.pt` |
| Management interfaces | `10.227.20.43`, `.44`, `.42` | Tux43, Tux44 and Tux42 respectively |
| RC management address | `10.227.20.49` | `.Y9` management address shown in the topology |

The guide contains an addressing inconsistency for the RC WAN interface. The Experiment 4 topology drawing labels the external address `.Y1`, which gives `172.16.1.41/24` for bench 4. The RouterOS example on page 51 instead prints `172.16.1.Y9`, and the colleague's bench-6 command (`172.16.1.69/24`) follows that example. However, the same topology assigns `.Y9` to the RC management address on `10.227.20.0/24`, which becomes `10.227.20.49` for bench 4. I therefore followed the topology's interface-specific labels: `172.16.1.41/24` on `ether1` and `10.227.20.49` on the management network. The page-51 WAN command is treated as an inconsistency in the guide, not as the address plan for the external interface. The shared networks (`172.16.1.0/24` and `10.227.20.0/24`) and DNS server address are unchanged.

![Bench-4 logical topology](assets/bench4_topology.png)

## 2. Part 1 – Development of the FTP Download Application

### 2.1 Architecture and implementation

The application is a command-line FTP client written in C. It accepts a URL of the form `ftp://[user:password@]host/path/file`, as defined by the laboratory brief and RFC 1738. When credentials are omitted, it uses anonymous access. The source code separates URL parsing, command transmission, reply parsing, connection establishment, data reception and local-file finalisation.

The main steps are:

1. Parse the URL, decode percent-escaped path components and identify the host, optional credentials, directories, file name and transfer type.
2. Resolve the host to an IPv4 address with `gethostbyname()` and create a TCP socket with `socket(AF_INET, SOCK_STREAM, 0)`.
3. Establish the FTP control connection to server TCP port 21 and read the server's initial reply.
4. Authenticate with `USER` and, when requested by the server, `PASS`; change remote directories with `CWD`.
5. Select binary (`TYPE I`, the default) or ASCII (`TYPE A`) mode. `SIZE` is queried when supported but is not mandatory for the transfer to proceed.
6. Request passive mode with `PASV`, parse the six values returned by the server, calculate the data port as `p1 × 256 + p2`, and establish a second TCP connection to the advertised endpoint.
7. Send `RETR`, receive the file bytes on the data connection, and store them in a temporary local file. After the data connection closes, the client checks the final FTP reply (`226` or `250`), verifies the size when a usable `SIZE` value was received, and renames the temporary file to its final name in the current working directory.
8. Send `QUIT` on the control connection and release resources.

The implementation handles partial writes, interrupted system calls, multiline FTP replies, malformed URLs and cleanup of an incomplete temporary file. It supports IPv4 and passive FTP; it is deliberately not a general-purpose FTP suite and does not implement active FTP, FTPS or IPv6. The code was compiled with the C compiler using warning checks (`gcc -Wall -Wextra -Wpedantic`).

### 2.2 Successful download and FTP exchange

The client was used to retrieve a single file from the laboratory FTP service. The expected successful control-channel exchange is a sequence of server greeting, authentication, optional directory changes, transfer-type selection, passive-mode negotiation, `RETR` acceptance (`125` or `150`) and final completion (`226` or `250`). The file contents travel on the separate passive data connection; the control connection remains available for commands and replies. The resulting file is placed in the client's current working directory.

The FTP experiment from the introductory class illustrates the same two-channel design: the server's `227 Entering Passive Mode (h1,h2,h3,h4,p1,p2)` response identifies the data endpoint, with IPv4 address `h1.h2.h3.h4` and port `p1 × 256 + p2`. In passive mode the client initiates both TCP connections. The control connection is not the connection carrying the file bytes.

The application source is included in `evidence/source/download_app_FTP.c`. The Wireshark capture for the final application download was not present in the supplied capture directory, so no frame numbers, exact file size or measured transfer rate are claimed here. The control/data-channel explanation follows the implemented client and RFC 959 rather than presenting a protocol diagram as a captured trace.

## 3. Part 2 – Network Configuration and Analysis

### 3.1 Experiment 1 – IP network, ARP and ICMP

**Objective and architecture.** Tux43 and Tux44 were connected to the same Ethernet segment, `172.16.40.0/24`. Tux43 used `172.16.40.1/24` (MAC `8c:90:2d:fd:a5:fb`) and Tux44 used `172.16.40.254/24` (MAC `ec:75:0c:c2:51:49`). The purpose was to verify basic IP connectivity and observe ARP resolution and ICMP Echo traffic.

**Configuration.** The relevant commands were `ifconfig if_e1 up`, `ifconfig if_e1 172.16.40.1/24` on Tux43 and `ifconfig if_e1 172.16.40.254/24` on Tux44. `route -n` and `arp -a` were used to inspect the routing and neighbour tables. The ARP entry for `172.16.40.254` was deleted on Tux43 before the Wireshark capture so that address resolution could be observed again.

**Results and answers.** ARP maps an IPv4 address to a link-layer MAC address on the local LAN. When Tux43 sent the first ping to Tux44, it needed the destination MAC, so it broadcast an ARP request; Tux44 replied with its MAC address. The subsequent ICMP Echo Request and Echo Reply were unicast Ethernet frames. The capture contains 76 frames, including 4 ARP packets and 40 ICMP packets (20 requests and 20 replies). The IP addresses remain `172.16.40.1` and `172.16.40.254`; the Ethernet source and destination addresses identify the two network interfaces. ARP is identified by Ethernet type `0x0806`; IPv4 by `0x0800`; within IPv4, ICMP is identified by protocol number 1. The ping frames in the capture are 98 bytes at the Ethernet layer (14-byte Ethernet header + 20-byte IPv4 header + 8-byte ICMP header + 56-byte ICMP payload; any FCS treatment depends on the capture interface). The loopback interface (`127.0.0.1`) tests the local TCP/IP stack without sending a frame through the physical network interface.

**Answers to the guide questions.**

1. **What are ARP packets and what are they used for?** ARP (Address Resolution Protocol) discovers the link-layer address associated with an IPv4 address on the same local link. A request asks which station owns a target IPv4 address; the owner returns an ARP reply containing its MAC address. The result can then be stored temporarily in the ARP cache.
2. **Which MAC and IP addresses appear in the ARP packets, and why?** In the first request, Tux43 (`172.16.40.1`, MAC `8c:90:2d:fd:a5:fb`) is the sender and `172.16.40.254` is the target; the Ethernet destination is the broadcast address `ff:ff:ff:ff:ff:ff`, and the target hardware address is still unknown (`00:00:00:00:00:00`). Tux44 replies from `172.16.40.254`, MAC `ec:75:0c:c2:51:49`, directly to Tux43. The later pair in the capture is the reverse resolution.
3. **Which packets does `ping` generate?** It generates ICMP Echo Request messages (Type 8, Code 0); the reachable destination answers with ICMP Echo Reply messages (Type 0, Code 0). The capture contains 20 requests and 20 replies.
4. **Which MAC and IP addresses are used by the ping packets?** The request uses IP source/destination `172.16.40.1` → `172.16.40.254` and Ethernet source/destination Tux43 MAC → Tux44 MAC. The reply reverses both pairs. ARP is needed first so that the sender can place the correct destination MAC in the Ethernet header.
5. **How can a received Ethernet frame be identified as ARP, IP or ICMP?** Inspect the Ethernet Type field: `0x0806` identifies ARP and `0x0800` identifies IPv4. ICMP is carried inside IPv4 and is identified by the IPv4 Protocol field value `1`; it is not a separate Ethernet Type.
6. **How is the length of a received frame determined?** In Wireshark, inspect the frame's `Frame length` / `frame.len` field (and compare `Captured length` / `frame.cap_len` if snap length truncation is relevant). The ICMP frames in this capture are 98 bytes: 14-byte Ethernet header + 20-byte IPv4 header + 8-byte ICMP header + 56-byte ICMP data. The capture may omit the Ethernet FCS.
7. **What is the loopback interface and why is it important?** Loopback (`lo`, IPv4 address `127.0.0.1`) sends traffic back into the same host's networking stack. It enables local protocol and application testing without a physical network transmission and is also used by local services.

**Evidence.** The original terminal screenshots for the interface addresses, routing/ARP tables, ARP-cache deletion and successful ping are included below and in the evidence folder.

![Experiment 1 – interface configuration and connectivity](assets/exp1_evidence_panel_wide.png)

### 3.2 Experiment 2 – Two independent Layer-2 bridges

**Objective and architecture.** Two independent bridges were configured on the managed switch. `bridge40` contains the switch ports connected to Tux43 and Tux44 `if_e1`; `bridge41` contains the ports connected to Tux44 `if_e2` and Tux42. Tux42 used `172.16.41.1/24` (MAC `8c:90:2d:fd:a5:98`). The two bridges form separate Ethernet broadcast domains; at this stage, no IP forwarding between the two networks was configured on Tux44.

**Configuration and tests.** The original switch bridge was cleared of the four relevant access ports, then the ports were assigned to `bridge40` or `bridge41` according to their connected host/interface. The tests included unicast pings from Tux43 to Tux44 and Tux42, followed by broadcast pings to `172.16.40.255` from Tux43 and to `172.16.41.255` from Tux42. Captures were made on the endpoints and on the relevant Tux interfaces.

**Answers to the guide questions.**

1. **How is `bridge40` configured?** Create it with `/interface bridge add name=bridge40`; remove the switch ports connected to Tux43 and Tux44 `if_e1` from the default bridge; then add those two ports to `bridge40` with `/interface bridge port add bridge=bridge40 interface=<port>`. The other two ports (Tux44 `if_e2` and Tux42) are assigned in the same way to `bridge41`. The switch performs MAC learning and forwards frames only between ports belonging to the same bridge.
2. **How many broadcast domains exist, and how is this concluded from the records?** There are **two**, one per bridge. The Tux43 broadcast capture contains 20 ICMP Echo Requests addressed to `172.16.40.255`; the corresponding Tux44-side capture sees this LAN-40 exchange, while the receiver-side captures from the other segment contain no such ICMP packets. This absence across the bridge boundary, together with the separate bridge membership, demonstrates the isolation. The supplied Tux42 capture does not contain a complete ICMP broadcast exchange for the reverse test, so no reverse-direction packet count is claimed.

![Experiment 2 – Tux42 interface and successful LAN test](assets/exp2_evidence_panel_clean.png)

The Tux43 terminal screenshot also shows an intermediate malformed command (`ping 172.16.40`); that input is not treated as evidence of a network failure. The subsequent correctly addressed ping to `172.16.40.254` receives replies with 0% packet loss. Broadcast-domain separation is assessed from the PCAPNG records rather than inferred from this unicast screenshot. The remaining Experiment-2 PCAPNG files are included in the submission archive, including the Tux43 and Tux44 captures and the receiver-side captures used to check whether the broadcast reached the opposite bridge.

### 3.3 Experiment 3 – Linux router on Tux44

**Objective and architecture.** Tux44 was configured as a router between `172.16.40.0/24` and `172.16.41.0/24`. Its interfaces were `if_e1 = 172.16.40.254/24` and `if_e2 = 172.16.41.253/24`. Tux43 and Tux42 remained end hosts in their respective subnets.

**Configuration.** Both interfaces were enabled and addressed. IPv4 forwarding was enabled with `sysctl net.ipv4.ip_forward=1`; `net.ipv4.icmp_echo_ignore_broadcasts` was set to 0; and the forwarding chain was configured with `iptables -P FORWARD ACCEPT` followed by `iptables -F FORWARD`. Static routes were added so that Tux43 reached `172.16.41.0/24` through `172.16.40.254`, while Tux42 reached `172.16.40.0/24` through `172.16.41.253`. Traffic to the FTP network was directed towards RC (`172.16.41.254`) from Tux42 and, from Tux43, towards Tux44 as the next hop.

**Answers to the guide questions.**

1. **Which routes exist on the Tux computers, and what do they mean?** Tux43 has directly connected routes for `172.16.40.0/24` and the management network `10.227.20.0/24`; it reaches `172.16.41.0/24` and `172.16.1.0/24` through Tux44 (`172.16.40.254`). Tux42 has directly connected routes for `172.16.41.0/24` and `10.227.20.0/24`; it reaches `172.16.40.0/24` through Tux44 (`172.16.41.253`) and `172.16.1.0/24` through RC (`172.16.41.254`). Tux44 has directly connected routes for both experimental LANs, `172.16.40.0/24` on `if_e1` and `172.16.41.0/24` on `if_e2`. Its screenshot also shows two routes to `172.16.1.0/24`, via `172.16.41.1` and via `172.16.41.254`; the latter is the intended route through RC, while the former is a residual/incorrect entry. The default route on the Tux hosts uses the laboratory management gateway `10.227.20.254` on `if_mng`.
2. **What information does a routing-table entry contain?** The `route -n` columns are destination, gateway, genmask, flags, metric, reference count, use count and outgoing interface. The destination and mask identify the matching network; the gateway identifies the next hop (`0.0.0.0` means directly connected); flags indicate properties such as route-up (`U`) and gateway (`G`); the interface identifies where the packet is sent.
3. **Which ARP messages and MAC addresses are observed, and why?** On LAN 40, Tux43 resolves Tux44 `if_e1`: request `172.16.40.1` / `8c:90:2d:fd:a5:fb` → target `172.16.40.254`, sent to Ethernet broadcast; reply from Tux44 `if_e1` `ec:75:0c:c2:51:49` to Tux43. On LAN 41, Tux44 resolves Tux42: request from `172.16.41.253` / `ec:75:0c:c2:3c:b0` for `172.16.41.1`; reply from Tux42 MAC `8c:90:2d:fd:a5:98`. The reciprocal request/reply pairs also appear after the ARP caches are cleared. Each ARP exchange resolves only the next hop on its own Ethernet segment.
4. **Which ICMP packets are observed, and why?** The three experiment-3 captures show 14 Echo Requests (Type 8) from Tux43 to Tux42 and 14 Echo Replies (Type 0) in the reverse direction. They are the request/reply messages generated by the `ping` test.
5. **Which IP and MAC addresses are associated with the ICMP packets, and why?** The IP endpoints remain `172.16.40.1` and `172.16.41.1` end-to-end. On LAN 40, frames use Tux43 MAC `8c:90:2d:fd:a5:fb` and Tux44 `if_e1` MAC `ec:75:0c:c2:51:49`; on LAN 41, they use Tux44 `if_e2` MAC `ec:75:0c:c2:3c:b0` and Tux42 MAC `8c:90:2d:fd:a5:98`. The router replaces the Ethernet header at each hop but does not change the source/destination IP addresses of these ordinary forwarded Echo packets. The request TTL decreases from 64 to 63 at Tux44.

The Tux44 routing screenshot contains an additional route to `172.16.1.0/24` via `172.16.41.1` as well as the intended route via RC `172.16.41.254`. This duplicate/residual entry is recorded rather than hidden; the intended next hop to the FTP network is RC, and the extra route should be removed before relying on that table.

![Experiment 3 – Tux44 interface configuration](assets/exp3_tux44_interfaces_clean.png)

The terminal records of the three workstations also show their static routes. Tux43 uses Tux44 as the gateway for LAN 41 and the FTP network; Tux42 uses Tux44 for LAN 40 and RC for the FTP network. The Tux44 table contains the duplicate route discussed above.

![Tux43 routing table](assets/route43_detail.png)

![Tux42 routing table](assets/route42_terminal.png)

![Tux44 routing table, including the duplicate route](assets/route44_crop.png)

### 3.4 Experiment 4 – MikroTik router, ICMP Redirect and NAT

**Objective and architecture.** RC was connected to LAN 41 through `ether2 = 172.16.41.254/24` and to the external FTP network through `ether1`. The Experiment 4 topology assigns `.Y1` to the external interface, giving the bench-4 WAN address `172.16.1.41/24`. The RouterOS example on page 51 instead prints `.Y9`, but `.Y9` is the RC management address on `10.227.20.0/24` in the topology; the discrepancy is resolved in favour of the interface-specific topology drawing. The external next hop is `172.16.1.254`, and the FTP server is `172.16.1.10`.

**Configuration.** The RC needs a default route via `172.16.1.254` and a route back to LAN 40 via Tux44 (`172.16.41.253`). The default configuration places `ether2` in the bridge and may have a DHCP client on `ether1`; these defaults are removed before the static interfaces are configured. Following the guide, the default NAT rule is disabled and a `srcnat` masquerade rule tied to `ether1` is added, so NAT can be tested explicitly. The corresponding configuration principle is:

```routeros
/interface bridge port remove [find interface=ether2]
/ip dhcp-client remove [find]
/ip address add address=172.16.1.41/24 interface=ether1
/ip address add address=172.16.41.254/24 interface=ether2
/ip route add dst-address=0.0.0.0/0 gateway=172.16.1.254
/ip route add dst-address=172.16.40.0/24 gateway=172.16.41.253
/ip firewall nat disable 0
/ip firewall nat add chain=srcnat out-interface=ether1 action=masquerade
```

**ICMP Redirect and routes.** On Tux42, the route to `172.16.40.0/24` was first directed through RC (`172.16.41.254`) and acceptance of redirects was disabled to examine the initial path. The ping and capture show RC sending ICMP Redirect Type 5, Code 1 (Host Redirect) to Tux42, identifying Tux44 (`172.16.41.253`) as the better next hop for Tux43. In the first traceroute, the path is Tux42 → RC → Tux44 → Tux43. The terminal screenshot then shows a manual `route del` and `route add` changing Tux42's route to use Tux44 directly; the subsequent traceroute is therefore Tux42 → Tux44 → Tux43. This second path is the result of the manual route change, not evidence that the earlier Redirect alone changed the route. When redirect acceptance is enabled and no better static route has been installed, Linux can learn the suggested gateway for the destination.

**Answers to the guide questions.**

1. **How is a static route configured on the commercial router?** In RouterOS use `/ip route add dst-address=<network/prefix> gateway=<next-hop>`. In this topology RC needs a route to LAN 40 via Tux44 (`/ip route add dst-address=172.16.40.0/24 gateway=172.16.41.253`) and a default route via the external gateway (`/ip route add dst-address=0.0.0.0/0 gateway=172.16.1.254`).
2. **What paths do packets follow with and without ICMP Redirect acceptance, and why?** With `accept_redirects=0` and Tux42 routing `172.16.40.0/24` via RC (`172.16.41.254`), packets follow Tux42 → RC → Tux44 → Tux43. RC forwards them back onto LAN 41 through Tux44 and sends ICMP Redirect Type 5, Code 1, advertising Tux44 (`172.16.41.253`) as the better next hop; Tux42 ignores that advice while redirect acceptance is disabled. With redirect acceptance enabled and no explicit route via Tux44, Linux can learn the better next hop, so subsequent traffic is expected to follow Tux42 → Tux44 → Tux43. The terminal screenshot also shows that this shorter path was tested after a manual route deletion/addition; therefore the capture proves the Redirect and the manually configured path, but does not independently prove automatic route installation.
3. **How is NAT configured on the MikroTik router?** Disable the default NAT rule, then add a source-NAT masquerade rule on the WAN interface: `/ip firewall nat disable 0` and `/ip firewall nat add chain=srcnat out-interface=ether1 action=masquerade`.
4. **What does NAT do?** Source NAT rewrites the private source IP address of outgoing packets to the router's WAN address. Connection tracking stores the translation so that reply packets can be mapped back to the original internal host. Masquerade is a source-NAT form that uses the address configured on the outgoing interface.
5. **What happens when Tux43 pings the FTP server with NAT disabled, and why?** The Echo Request can be routed towards `172.16.1.10`, but it retains source `172.16.40.1`. The external network has no route back to the private LAN `172.16.40.0/24`, so the Echo Reply cannot return to Tux43 and the ping fails. With masquerade enabled, the server replies to RC's WAN address and RC reverses the translation.

**NAT outcome.** NAT changes address visibility and enables the return path in this topology; it does not replace the need for correct routing between the internal networks.

![Experiment 4 – ICMP Redirect, ping and traceroute evidence](assets/exp4_evidence_panel_clean.png)

### 3.5 Experiment 5 – DNS configuration and packet analysis

**Objective and configuration.** The resolver on Tux43, Tux44 and Tux42 was set to `10.227.20.3` (`services.netlab.fe.up.pt`) by writing `nameserver 10.227.20.3` to `/etc/resolv.conf`. Name resolution was tested with a previously unused Internet hostname, followed by packet capture.

**Answers to the guide questions.**

1. **How is the DNS service configured on a computer?** Configure the system resolver by adding the DNS server address to `/etc/resolv.conf`, for example `nameserver 10.227.20.3`. In the laboratory this was applied with `echo "nameserver 10.227.20.3" | sudo tee /etc/resolv.conf` on Tux43, Tux44 and Tux42.
2. **Which packets does DNS exchange and what information do they carry?** A client sends a DNS query (normally UDP from an ephemeral source port to destination port 53) containing a 16-bit transaction ID, query flags, QNAME, QTYPE (A, AAAA or PTR, for example) and QCLASS (IN). The response comes from server port 53 to the client's source port; it repeats the ID, sets the response flag, includes response flags/RCODE and carries answer resource records (name, type, class, TTL and data). In the supplied trace the observed client is `10.227.20.42` (Tux42), not Tux43 despite the filename. It queries A records for `google.com` and `www.iana.org`, an AAAA record for `www.iana.org`, and a PTR record for `232.24.18.104.in-addr.arpa`. The reverse query receives RCODE 3 (`NXDOMAIN`), meaning the requested reverse name has no record. The saved exchanges use UDP port 53; DNS can also use TCP port 53 in cases such as truncated or larger responses.

### 3.6 Experiment 6 – TCP connections and FTP transfer

**Objective and execution.** The FTP client was compiled and executed from Tux43 to download a file from the NetLab FTP service. The transfer was repeated while a second download was started from Tux42, allowing the two concurrent TCP data flows to share the available path. The application uses passive mode, so the client opens one TCP control connection to server port 21 and a second TCP data connection to the passive endpoint returned by `PASV`.

**TCP connections and phases.** For one ordinary passive FTP download, two TCP connections are expected: the control connection (FTP commands and replies) and the data connection (file bytes). Each connection has connection establishment (three-way handshake: SYN, SYN/ACK, ACK), data transfer, and termination (normally FIN/ACK exchanges). The control connection carries `USER`, `PASS`, `CWD`, `TYPE`, `SIZE`, `PASV`, `RETR`, the replies and `QUIT`; the file itself is carried on the data connection.

**ARQ and congestion control.** TCP provides reliable, ordered delivery using sequence numbers, acknowledgements, retransmission timers and retransmission of missing data. Relevant visible header fields include Sequence Number, Acknowledgment Number, flags (SYN, ACK, FIN, RST), advertised receive window and options such as MSS and window scaling. Duplicate ACKs and retransmissions can indicate loss or reordering. Congestion control is sender-side behaviour: TCP adjusts its congestion window according to acknowledgements, loss signals and the selected congestion-control algorithm. The congestion window is not a fixed TCP header field; it is inferred from packet timing, outstanding data and Wireshark's TCP/IO graph or related statistics. Starting a second transfer while the first is running introduces competition for the bottleneck capacity; each flow's instantaneous goodput can change as the senders share the available bandwidth and react to congestion.

**Answers to the guide questions.**

1. **How many TCP connections does one passive FTP download open?** Two: one persistent control connection and one separate data connection for the single file transfer. A new data connection is opened for each data operation; DNS name resolution is not an FTP TCP connection and normally uses UDP.
2. **Which connection carries FTP control information?** The control connection to the server's TCP port 21 carries the FTP commands and replies (`USER`, `PASS`, `CWD`, `TYPE`, `PASV`, `RETR`, `150`, `226` and `QUIT`). The file bytes are carried only by the data connection.
3. **What are the phases of a TCP connection?** Establishment (three-way handshake: SYN, SYN/ACK, ACK), bidirectional data transfer, and termination (normally FIN/ACK exchanges in each direction; an abort can instead use RST).
4. **How does TCP ARQ work, which fields matter, and what would be visible in a trace?** TCP numbers bytes with the Sequence Number; the Acknowledgment Number indicates the next byte expected and cumulatively acknowledges earlier bytes. The receiver acknowledges correctly received data, buffers out-of-order segments and discards duplicates. The sender retransmits unacknowledged data after a timeout or, in supported recovery algorithms, after three duplicate ACKs (fast retransmit). Wireshark fields of interest are sequence number, acknowledgement number, ACK flag, advertised window, SACK option blocks, duplicate ACK and retransmission indications. The supplied materials contain no Experiment-6 PCAP, so no particular retransmission or sequence-number event can be claimed as observed.
5. **How does TCP congestion control work, and how should data-rate evolution be interpreted?** The sender limits in-flight data by the smaller of the congestion window (`cwnd`) and the receiver-advertised window. Slow start grows `cwnd` exponentially (approximately doubling each RTT); congestion avoidance increases it additively (about one MSS per RTT). Loss is treated as a congestion signal: a timeout causes a stronger reduction and restart of slow start, while three duplicate ACKs can trigger fast retransmit and a reduction of the congestion window. The expected goodput is therefore an initial ramp-up followed by slower growth, with a decrease when loss/congestion is detected; a saw-tooth pattern is typical of the Reno model in the lecture slides. `cwnd` is not a TCP header field; it is inferred from outstanding bytes, ACK timing and Wireshark TCP/IO statistics. Since no Experiment-6 capture was supplied, the actual measured curve cannot be verified or assigned numerical values.
6. **Does a second TCP data connection affect the first connection's data rate? How?** When both flows share a bottleneck, they compete for the same capacity and each flow's instantaneous throughput will generally be reduced or fluctuate as both congestion-control algorithms adapt. The split need not be exactly 50/50; it depends on RTT, congestion-control implementation, packet loss and the available capacity. If the path is not saturated, the effect may be small. The experiment is intended to show this variation in Wireshark's TCP/IO graph, but no measured per-flow rates are available in the supplied records.

The simultaneous-transfer exercise is described at protocol level. No Experiment-6 PCAP was present in the supplied evidence folder, therefore no exact segment count, throughput curve, retransmission count or numerical comparison is asserted.

## 4. Conclusions

The laboratory connected application-level protocol implementation with practical network configuration. The FTP client demonstrates how a program uses DNS, TCP sockets and the FTP control/data model to retrieve a file. The network experiments show why ARP is needed before IPv4 unicast communication on an Ethernet LAN, how bridges define broadcast domains, and how a router forwards packets between IP subnets while replacing the link-layer header and decrementing TTL. The MikroTik experiment extended this analysis to static routing, ICMP Redirect and source NAT. DNS captures exposed the query/response structure and the meaning of a negative response. Finally, the FTP and concurrent-transfer exercise linked the application protocol to TCP reliability and congestion control. Taken together, the results show that successful end-to-end communication depends on the consistent configuration of addressing, routing, name resolution and transport connections.

## 5. References

1. M. Ricardo, F. B. Teixeira and E. N. Almeida, *Lab. 2 – Redes de Computadores: Trabalho laboratorial*, FEUP, laboratory guide supplied with the course.
2. J. Postel and J. Reynolds, “File Transfer Protocol (FTP),” RFC 959, October 1985. https://www.rfc-editor.org/rfc/rfc959
3. T. Berners-Lee, L. Masinter and M. McCahill, “Uniform Resource Locators (URL),” RFC 1738, December 1994. https://www.rfc-editor.org/rfc/rfc1738
4. J. Postel, “Internet Protocol,” RFC 791, September 1981. https://www.rfc-editor.org/rfc/rfc791
5. J. Postel, “Transmission Control Protocol,” RFC 793, September 1981. https://www.rfc-editor.org/rfc/rfc793
6. D. C. Plummer, “An Ethernet Address Resolution Protocol,” RFC 826, November 1982. https://www.rfc-editor.org/rfc/rfc826
7. J. Postel, “Internet Control Message Protocol,” RFC 792, September 1981. https://www.rfc-editor.org/rfc/rfc792
8. P. Mockapetris, “Domain Names – Concepts and Facilities,” RFC 1034, November 1987; and “Domain Names – Implementation and Specification,” RFC 1035, November 1987. https://www.rfc-editor.org/rfc/rfc1034 and https://www.rfc-editor.org/rfc/rfc1035
9. B. Hall, *Beej's Guide to Network Programming – Using Internet Sockets*, supplied reference.
10. MikroTik, *RouterOS Documentation*: Console, Bridging and Switching, and NAT. https://help.mikrotik.com/docs/
11. The Linux Documentation Project, *Linux Network Administrators Guide* and *Linux Networking-HOWTO*. https://tldp.org/LDP/nag2/ and https://tldp.org/HOWTO/NET3-4-HOWTO.html
12. Source code and configuration templates supplied with the laboratory: `download_app_FTP.c`, `clientTCP.c`, `getip.c`, and the MikroTik RouterOS scripts in `config_script_templates/`.

## Appendix A – Main bench-4 configuration commands

The commands below show the bench-4 values. They are the relevant commands used across the experiments; the laboratory switch port identifiers are deliberately represented by placeholders because the supplied screenshots do not unambiguously identify the physical port number for every workstation.

### Tux43

```bash
sudo ifconfig if_e1 up
sudo ifconfig if_e1 172.16.40.1/24
sudo route add -net 172.16.41.0/24 gw 172.16.40.254
sudo route add -net 172.16.1.0/24 gw 172.16.40.254
echo "nameserver 10.227.20.3" | sudo tee /etc/resolv.conf
ifconfig if_e1
route -n
arp -a
```

### Tux44 – Linux router

```bash
sudo ifconfig if_e1 up
sudo ifconfig if_e1 172.16.40.254/24
sudo ifconfig if_e2 up
sudo ifconfig if_e2 172.16.41.253/24
sudo sysctl net.ipv4.ip_forward=1
sudo sysctl net.ipv4.icmp_echo_ignore_broadcasts=0
sudo iptables -P FORWARD ACCEPT
sudo iptables -F FORWARD
sudo route add -net 172.16.1.0/24 gw 172.16.41.254
echo "nameserver 10.227.20.3" | sudo tee /etc/resolv.conf
ifconfig
route -n
```

### Tux42

```bash
sudo ifconfig if_e1 up
sudo ifconfig if_e1 172.16.41.1/24
sudo route add -net 172.16.40.0/24 gw 172.16.41.253
sudo route add -net 172.16.1.0/24 gw 172.16.41.254
echo "nameserver 10.227.20.3" | sudo tee /etc/resolv.conf
ifconfig if_e1
route -n
```

### MikroTik switch and RC

```routeros
# Switch: create two independent bridges and assign the correct access ports
/interface bridge add name=bridge40
/interface bridge add name=bridge41
/interface bridge port remove [find interface=<port-connected-to-Tux43>]
/interface bridge port remove [find interface=<port-connected-to-Tux44-if_e1>]
/interface bridge port remove [find interface=<port-connected-to-Tux44-if_e2>]
/interface bridge port remove [find interface=<port-connected-to-Tux42>]
/interface bridge port add bridge=bridge40 interface=<port-connected-to-Tux43>
/interface bridge port add bridge=bridge40 interface=<port-connected-to-Tux44-if_e1>
/interface bridge port add bridge=bridge41 interface=<port-connected-to-Tux44-if_e2>
/interface bridge port add bridge=bridge41 interface=<port-connected-to-Tux42>

# RC: remove the default bridge/DHCP settings before using ether2 and a static WAN address
/interface bridge port remove [find interface=ether2]
/ip dhcp-client remove [find]
/ip address add address=172.16.1.41/24 interface=ether1
/ip address add address=172.16.41.254/24 interface=ether2
/ip route add dst-address=0.0.0.0/0 gateway=172.16.1.254
/ip route add dst-address=172.16.40.0/24 gateway=172.16.41.253
/ip firewall nat disable 0
/ip firewall nat add chain=srcnat out-interface=ether1 action=masquerade
/ip address print
/ip route print
/ip firewall nat print
```

### FTP application

```bash
gcc -Wall -Wextra -Wpedantic -o download_app_FTP download_app_FTP.c
./download_app_FTP ftp://ftp.netlab.fe.up.pt/pub/teste.txt
```

## Appendix B – Supplied capture inventory

| Experiment | Supplied record(s) | Use in analysis |
|---|---|---|
| 1 | `exp1_ttux43_arp_icmp.pcapng` | ARP and ICMP counts, addressing, Ethernet frame length |
| 2 | `exp2_broadcast_tux42.pcapng`, `exp2_broadcast_tux43.pcapng`, `exp2_broadcast_tux43_rececao.pcapng`, `exp2_broadcast_tux44.pcapng`, `exp2_broadcast_tux44_rececao.pcapng` | Broadcast-domain separation; destination-segment observations |
| 3 | `exp3_tux43_if_e1.pcapng`, `exp3_tux44_if_e1.pcapng`, `exp3_tux44_if_e2.pcapng` | ARP, ICMP forwarding, MAC rewrite and TTL decrement |
| 4 | `exp4_icmp_redirect_accept_tux42.pcapng`, `exp4_icmp_redirect_rc_tux42.pcapng` | ICMP Redirect Type 5 Code 1, ping and traceroute path |
| 5 | `exp5_dns_tux43.pcapng` | DNS requests/responses; source address shows client `10.227.20.42` |
| 6 | No PCAP file supplied in the `exp_6` folder | Qualitative TCP/FTP interpretation only; no numerical capture claims |

The ZIP submission bundle contains the original supplied PCAPs, the source code, the RouterOS templates, every original terminal screenshot supplied in the capture folders, and the cleaned figures used in the report. The README image references are relative to the `assets/` directory; original screenshots are preserved under `evidence/screenshots/` for full-size inspection.
