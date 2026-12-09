Mario Kart 64 HD PS2 (build freshollie de 2 de novembro de 2026)

Todos os créditos vão para anthoo582 (port original para PS2) e freshollie (implementações de widescreen e HD mode, correções/melhorias de rendering, suporte para rumble).


Github Principal:

- https://github.com/anthoo582/mario-kart-64-ps2/ (anthoo582)

Versão HD/widescreen/rumble: (-ESTA BUILD-)

- https://github.com/anthoo582/mario-kart-64-ps2/pull/11 (freshollie, pull request: 02/11/2026)

Notas:

- A alternância de resolução in-game não está implementada, portanto os jogos arrancam com a resolução indicada no nome do ficheiro; escolhe a melhor para ti.
- O mesmo se aplica às versões 4x3 e/ou 16x9.
- Os menus são sempre em 4x3.
- O progressive scan só funciona com cabos component ou conversores de sinal HD-HDMI.
- O modo 60 fps está presente em todas as builds e é ativado/desativado pressionando o analógico direito (R3); a lógica do jogo continua a operar a 30 fps.
- Menos resolução significa gráficos piores mas melhor framerate; certamente é possível fazer mais otimizações para contornar isto.
- Os ficheiros ELF foram gerados primeiro e podem ser convertidos de volta... mas já existem demasiados ficheiros.

Detalhes das resoluções internas:

====================================================================================================
 MARIO KART 64 PS2 - RESOLUÇÕES INTERNAS DE RENDERING (sintetizador_gs.c)
====================================================================================================
 MODO       | SINAL PS2 GS             | RESOLUÇÃO RENDER  | TOTAL DE PIXELS     | MÉTODO RENDER
------------+--------------------------+-------------------+---------------------+------------------
 240p       | GS_MODE_NTSC (Non-Int)   | 320 x 224         | 71,680 px           | Single-pass
 480i       | GS_MODE_NTSC (Interlaced)| 704 x 452         | 318,208 px          | Single-pass
 480p       | GS_MODE_DTV_480P (Prog)  | 704 x 452         | 318,208 px          | Single-pass
 720p       | GS_MODE_DTV_720P (Prog)  | 1280 x 720        | 921,600 px          | 3-band hires
 1080i      | GS_MODE_DTV_1080I (Int)  | 1920 x 540 /field | 1,036,800 px /field | 3-band hires
====================================================================================================

NOTAS:
- 240p não foi testado porque a HDTV onde testei é demasiado moderna para o reconhecer [0.1.1]. Este modo é mais indicado para CRTs e deve corresponder à resolução original da N64.
- 480i/480p fazem render a 704x452 porque 704 é um múltiplo de 64 (largura de página do PS2 GS), cabendo ainda dentro dos 4 MB de VRAM da PS2.
- 1080i faz render a 1920x540 por field a 60Hz (alternando linhas pares/ímpares) para formar um frame de 1920x1080.
- 720p e 1080i usam multi-pass rendering em 3 bandas (hires = 1) para se manterem dentro do limite de 4 MB de VRAM da PS2.
- 576i e 576p a 50Hz foram testados e não funcionaram corretamente, e 60Hz com estas resoluções não é suportado na PS2, o que reduz a sua utilidade.
- 1920x1080i e 1280x720 podem ser compilados para ecrã inteiro 4x3 ou pillarboxed, mas ambos parecem redundantes para a maioria dos casos, exceto para poupar alguns recursos com pillarboxing.

Controlos:

======================================================================
 MARIO KART 64 PS2 - CONTROLOS
======================================================================
 N64       | DUALSHOCK 2                        | Função
-----------+------------------------------------+---------------------
 A         | ✕ (Cruz)                           | Acelerar
 B         | □ (Quadrado)                       | Travar
 Z         | L1, L2 e ○ (Círculo)               | Usar itens
 R         | R1 e R2                            | Saltar/Derrapar
 L         | Select                             | Alternar volume BGM
 Start     | Start                              | Menu de Pausa
 Joystick  | Analógico esquerdo e D-Pad         | Conduzir o Kart
 C ⏶      | △ Triângulo/Analógico Direito ⏶    | Distância da Câmara
 C ⏵      | Analógico Direito ⏵                | Diferentes HUDs
 C ⏴      | Analógico Direito ⏴                | Não usado/mapeado
 C ⏷      | Analógico Direito ⏷                | Usar itens (igual ao Z)
======================================================================

Atalho específico da PS2:

R3: Ativar/desativar 60 FPS (Toggle)

Multitap:

================================================================================
 MARIO KART 64 PS2 - MULTITAP
================================================================================
Cada jogador permanece fixo à sua porta, mesmo que outro comando seja desligado:

 MULTITAP        | JOGADOR 1 | JOGADOR 2 | JOGADOR 3 | JOGADOR 4
-----------------+-----------+-----------+-----------+----------
 Na porta 1      | 1-A       | 1-B       | 1-C       | 1-D
 Só na porta 2   | Porta 1   | 2-A       | 2-B       | 2-C
 Sem multitap    | Porta 1   | Porta 2   | —         | —
================================================================================

NOTAS:
- O multitap é detetado no boot e verificado novamente uma vez por segundo.
- Usa os módulos XSIO2MAN, XPADMAN, XMTAPMAN, XMCMAN e XMCSERV da BIOS;
  se a BIOS não os incluir, o jogo carrega SIO2MAN e PADMAN e funciona com dois comandos.